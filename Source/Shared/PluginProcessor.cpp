#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace stu
{
namespace
{
    const juce::Identifier stateType    { "StuStuStudio" };
    const juce::Identifier modeProp     { "mode" };
    const juce::Identifier trackWProp   { "trackEditorWidth" };
    const juce::Identifier trackHProp   { "trackEditorHeight" };
    const juce::Identifier masterWProp  { "masterEditorWidth" };
    const juce::Identifier masterHProp  { "masterEditorHeight" };
    const juce::Identifier versionProp  { "stateVersion" };
    constexpr int stateVersion = 1;

    juce::String volumeToText (float db, int)
    {
        if (db <= TrackGainPan::minVolumeDb)
            return "-inf dB";

        return juce::String (db, 1) + " dB";
    }

    float textToVolume (const juce::String& text)
    {
        if (text.containsIgnoreCase ("inf"))
            return TrackGainPan::minVolumeDb;

        return juce::jlimit (TrackGainPan::minVolumeDb, TrackGainPan::maxVolumeDb,
                             text.retainCharacters ("-+.0123456789").getFloatValue());
    }

    juce::String panToText (float pan, int)
    {
        const int percent = juce::roundToInt (pan);

        if (percent == 0)  return "C";
        return percent < 0 ? "L" + juce::String (-percent) : "R" + juce::String (percent);
    }

    float textToPan (const juce::String& text)
    {
        const auto t = text.trim().toUpperCase();

        if (t.isEmpty() || t == "C")
            return 0.0f;

        const float amount = std::abs (t.retainCharacters ("-.0123456789").getFloatValue());

        if (t.startsWith ("L"))  return -juce::jmin (100.0f, amount);
        if (t.startsWith ("R"))  return  juce::jmin (100.0f, amount);
        return juce::jlimit (-100.0f, 100.0f, t.retainCharacters ("-.0123456789").getFloatValue());
    }
}

//==============================================================================
StuProcessor::StuProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, stateType, createParameterLayout())
{
    volumeParam = parameters.getRawParameterValue (ParamIDs::volume.getParamID());
    panParam    = parameters.getRawParameterValue (ParamIDs::pan.getParamID());
}

juce::AudioProcessorValueTreeState::ParameterLayout StuProcessor::createParameterLayout()
{
    using namespace juce;

    NormalisableRange<float> volumeRange (TrackGainPan::minVolumeDb, TrackGainPan::maxVolumeDb, 0.01f);
    volumeRange.setSkewForCentre (-12.0f);

    auto volume = std::make_unique<AudioParameterFloat> (
        ParamIDs::volume, "Volume", volumeRange, 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB")
                                       .withStringFromValueFunction (volumeToText)
                                       .withValueFromStringFunction (textToVolume));

    auto pan = std::make_unique<AudioParameterFloat> (
        ParamIDs::pan, "Pan", NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction (panToText)
                                       .withValueFromStringFunction (textToPan));

    AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::move (volume), std::move (pan));
    return layout;
}

//==============================================================================
void StuProcessor::prepareToPlay (double sampleRate, int)
{
    gainPan.setTargets (volumeParam->load(), panParam->load() / 100.0f);
    gainPan.prepare (sampleRate);
    lastProcessedMode = mode.load();
}

bool StuProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainInputChannelSet()  == layouts.getMainOutputChannelSet();
}

void StuProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    // Real-time audio thread: no allocation, locks, logging or file/network I/O here.
    juce::ScopedNoDenormals noDenormals;

    const int currentMode = mode.load (std::memory_order_relaxed);

    if (currentMode == static_cast<int> (PluginMode::track))
    {
        gainPan.setTargets (volumeParam->load (std::memory_order_relaxed),
                            panParam->load (std::memory_order_relaxed) / 100.0f);

        if (lastProcessedMode != currentMode)
            gainPan.snapToTargets();

        gainPan.process (buffer);   // leaves the buffer untouched at 0 dB / centre
    }

    // Master mode: audio passes through completely unchanged.
    lastProcessedMode = currentMode;
}

//==============================================================================
juce::AudioProcessorEditor* StuProcessor::createEditor()
{
    return new StuEditor (*this);
}

//==============================================================================
void StuProcessor::setMode (PluginMode newMode)
{
    if (mode.exchange (static_cast<int> (newMode)) == static_cast<int> (newMode))
        return;

    // Let the host know the project has changed so the mode gets saved.
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
    sendChangeMessage();
}

juce::Point<int> StuProcessor::getSavedEditorSize (PluginMode m) const noexcept
{
    return m == PluginMode::master ? juce::Point<int> { masterWidth.load(), masterHeight.load() }
                                   : juce::Point<int> { trackWidth.load(),  trackHeight.load() };
}

void StuProcessor::setSavedEditorSize (PluginMode m, juce::Point<int> size) noexcept
{
    auto& w = m == PluginMode::master ? masterWidth  : trackWidth;
    auto& h = m == PluginMode::master ? masterHeight : trackHeight;
    w.store (size.x);
    h.store (size.y);
}

//==============================================================================
void StuProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = parameters.copyState();
    state.setProperty (versionProp, stateVersion, nullptr);
    state.setProperty (modeProp,    toStateString (getMode()), nullptr);
    state.setProperty (trackWProp,  trackWidth.load(),   nullptr);
    state.setProperty (trackHProp,  trackHeight.load(),  nullptr);
    state.setProperty (masterWProp, masterWidth.load(),  nullptr);
    state.setProperty (masterHProp, masterHeight.load(), nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void StuProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);

    if (xml == nullptr || ! xml->hasTagName (stateType))
        return;

    auto state = juce::ValueTree::fromXml (*xml);

    if (! state.isValid())
        return;

    const auto readSize = [&state] (const juce::Identifier& id)
    {
        return juce::jlimit (0, 16384, static_cast<int> (state.getProperty (id, 0)));
    };

    trackWidth.store   (readSize (trackWProp));
    trackHeight.store  (readSize (trackHProp));
    masterWidth.store  (readSize (masterWProp));
    masterHeight.store (readSize (masterHProp));
    mode.store (static_cast<int> (modeFromStateString (state.getProperty (modeProp, "track").toString())));

    parameters.replaceState (state);

    sendChangeMessage();   // asynchronous: the editor (if open) updates on the message thread
}
}

//==============================================================================
// This creates new instances of the plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new stu::StuProcessor();
}
