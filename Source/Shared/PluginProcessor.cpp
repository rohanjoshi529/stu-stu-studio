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
    const juce::Identifier nameProp     { "trackName" };
    const juce::Identifier colourProp   { "trackColour" };
    const juce::Identifier trackIdProp  { "trackId" };
    const juce::Identifier channelProp  { "linkChannel" };
    const juce::Identifier busProp      { "isBus" };
    const juce::Identifier targetProp   { "targetPreset" };
    const juce::Identifier customProp   { "targetCustomLufs" };
    const juce::Identifier stageCameraProp  { "stageCamera" };
    const juce::Identifier screenshotScaleProp  { "screenshotScale" };    // 1 or 2 (added in 1.1)
    const juce::Identifier screenshotFooterProp { "screenshotFooter" };   // (added in 1.1)
    const juce::Identifier stageDepthProp   { "stageDepthMode" };
    const juce::Identifier stageTrailsProp  { "stageTrails" };
    const juce::Identifier stagePanelProp   { "stageSidePanel" };
    const juce::Identifier stageHiddenProp  { "stageHiddenTracks" };
    const juce::Identifier stageSourceProp  { "stageDepthSource" };
    const juce::Identifier stageSpanProp    { "stageDepthRangeDb" };
    const juce::Identifier stageLowPowerProp { "stageLowPower" };
    const juce::Identifier historySecondsProp { "historySeconds" };   // (added in 1.2)
    const juce::Identifier stageMotionProp    { "stageMotion" };      // 0 fast .. 1 calm (added in 1.2)
    const juce::Identifier freezeOnStopProp   { "freezeOnStop" };     // (added in 1.2)

    const char* cameraName (stage::CameraPreset p)
    {
        return p == stage::CameraPreset::top ? "top" : (p == stage::CameraPreset::free ? "free" : "front");
    }

    juce::String hiddenToText (const std::set<stage::TrackId>& hidden)
    {
        juce::StringArray ids;

        for (const auto& id : hidden)
            ids.add (juce::String::toHexString (id.data(), (int) id.size(), 0));

        return ids.joinIntoString (",");
    }

    std::set<stage::TrackId> hiddenFromText (const juce::String& text)
    {
        std::set<stage::TrackId> hidden;

        for (const auto& hex : juce::StringArray::fromTokens (text, ",", ""))
        {
            if (hex.length() != 32)
                continue;

            stage::TrackId id {};

            for (int i = 0; i < 16; ++i)
                id[(size_t) i] = (std::uint8_t) hex.substring (i * 2, i * 2 + 2).getHexValue32();

            hidden.insert (id);
        }

        return hidden;
    }

    juce::Identifier ceilingProp (mix::TargetPreset p)
    {
        // e.g. "ceilingStreaming"
        return juce::Identifier ("ceiling" + juce::String (mix::presetStateName (p)).substring (0, 1).toUpperCase()
                                           + juce::String (mix::presetStateName (p)).substring (1));
    }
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

    trackIdSinceMs = link::nowMs();
    lastAudioMs = lastBypassedMs = trackIdSinceMs;
    startTimerHz (link::publishRateHz);
}

StuProcessor::~StuProcessor()
{
    stopTimer();
    trackLink.release();   // disappear from the Master straight away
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
    // All measuring memory is fixed-size and lives inside the chain, so nothing
    // needs allocating here or on the audio thread.
    chain.prepare (sampleRate, getTotalNumInputChannels(), getTotalNumOutputChannels(),
                   volumeParam->load(), panParam->load() / 100.0f);
}

bool StuProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // Stereo tracks (stereo in/out) and mono tracks (mono in, mono or stereo out).
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono();
    const auto stereo = juce::AudioChannelSet::stereo();

    if (out != mono && out != stereo)
        return false;

    return in == out || (in == mono && out == stereo);
}

void StuProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    // Real-time audio thread: no allocation, locks, logging or file/network I/O here.
    juce::ScopedNoDenormals noDenormals;

    const bool trackMode = mode.load (std::memory_order_relaxed) == static_cast<int> (PluginMode::track);

    chain.setParameters (volumeParam->load (std::memory_order_relaxed),
                         panParam->load (std::memory_order_relaxed) / 100.0f);

    // Track mode: Volume/Pan (untouched at 0 dB / centre), then measure.
    // Master mode: audio passes through unchanged and is measured.
    chain.process (buffer, trackMode);
    audioBlocks.fetch_add (1, std::memory_order_relaxed);   // "audio is running" (lock-free counter)

    // Master mode: remember where the DAW's playhead is, for the history's timeline (bars).
    // Only reads the position the DAW hands us and stores a few numbers; the audio is not
    // touched and the transport is never controlled.
    if (! trackMode)
    {
        const auto* host = getPlayHead();
        const auto position = host != nullptr ? host->getPosition() : juce::Optional<juce::AudioPlayHead::PositionInfo>();

        if (position.hasValue())
        {
            const auto ppq = position->getPpqPosition();
            const auto barStart = position->getPpqPositionOfLastBarStart();
            const auto signature = position->getTimeSignature();
            phPlaying.store (position->getIsPlaying(), std::memory_order_relaxed);
            phSeconds.store (position->getTimeInSeconds().orFallback (0.0), std::memory_order_relaxed);
            phHasBars.store (ppq.hasValue() && barStart.hasValue(), std::memory_order_relaxed);
            phPpq.store (ppq.orFallback (0.0), std::memory_order_relaxed);
            phBarStartPpq.store (barStart.orFallback (0.0), std::memory_order_relaxed);
            phNumerator.store (signature.hasValue() ? signature->numerator : 4, std::memory_order_relaxed);
            phDenominator.store (signature.hasValue() ? signature->denominator : 4, std::memory_order_relaxed);
        }

        phValid.store (position.hasValue(), std::memory_order_relaxed);
        phBlocks.fetch_add (1, std::memory_order_relaxed);
    }
}

void StuProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    bypassedBlocks.fetch_add (1, std::memory_order_relaxed);
    AudioProcessor::processBlockBypassed (buffer, midi);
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
void StuProcessor::updateTrackProperties (const TrackProperties& properties)
{
    {
        const juce::ScopedLock sl (identityLock);

        if (properties.name.has_value() && properties.name->trim().isNotEmpty())
        {
            identity.name = properties.name->trim();
            identity.nameFromHost = true;
        }

        if (properties.colourARGB.has_value() && juce::Colour (*properties.colourARGB).getAlpha() > 0)
        {
            identity.colour = juce::Colour (*properties.colourARGB);
            identity.colourFromHost = true;
        }
    }

    ++identityVersion;
}

TrackIdentity StuProcessor::getTrackIdentity() const
{
    const juce::ScopedLock sl (identityLock);
    return identity;
}

void StuProcessor::setUserTrackName (const juce::String& newName)
{
    {
        const juce::ScopedLock sl (identityLock);

        if (identity.nameFromHost || identity.name == newName.trim())
            return;

        identity.name = newName.trim().substring (0, 64);
    }

    ++identityVersion;
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void StuProcessor::setUserTrackColour (juce::Colour newColour)
{
    {
        const juce::ScopedLock sl (identityLock);

        if (identity.colourFromHost || identity.colour == newColour)
            return;

        identity.colour = newColour;
    }

    ++identityVersion;
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

//==============================================================================
// The link: 30 times a second on the message thread (never the audio thread).
void StuProcessor::timerCallback()
{
    const auto now = link::nowMs();
    const int ch = channel.load();
    ++ticksSinceStart;

    if (getMode() != PluginMode::master && history.isAllocated())
        history.setLengthSeconds (0);   // Track mode: give the memory back

    if (getMode() == PluginMode::master)
    {
        recordHistory (now);
        trackLink.release();
        linkReader.writeMasterHeartbeat (ch, now);
        linkMasterRoute.store (0);
        linkSharedOk.store (linkReader.isSharedMemoryAvailable (ch));
        linkTableFull.store (false);
        return;
    }

    trackLink.setChannel (ch);

    // Give the DAW a moment to restore the saved state (and so the saved ID) first.
    if (ticksSinceStart < 4)
        return;

    publishTrack (now);

    float volumeDb = 0.0f, pan = 0.0f;
    if (trackLink.takeCommand (volumeDb, pan))
        applyCommand (volumeDb, pan);

    linkMasterRoute.store ((int) trackLink.findMaster (now));
    linkSharedOk.store (trackLink.isSharedMemoryAvailable());
    linkTableFull.store (trackLink.isTableFull());
}

//==============================================================================
// Master mode: pause and slow motion (message thread).
ReplaySettings StuProcessor::getReplaySettings() const noexcept
{
    return { historySeconds.load(), motion.load(), freezeOnStop.load() };
}

void StuProcessor::setReplaySettings (const ReplaySettings& wanted)
{
    ReplaySettings r = wanted;
    r.historySeconds = juce::jlimit (history::HistoryRecorder::minSeconds, history::HistoryRecorder::maxSeconds, r.historySeconds);
    r.motion = juce::jlimit (0.0f, 1.0f, r.motion);

    if (r == getReplaySettings())
        return;

    historySeconds.store (r.historySeconds);
    motion.store (r.motion);
    freezeOnStop.store (r.freezeOnStop);

    if (history.isAllocated())
        history.setLengthSeconds (r.historySeconds);   // a new buffer (the recording starts again)

    stateChanged();
}

history::Playhead StuProcessor::getPlayhead() const noexcept
{
    history::Playhead p;
    const auto now = link::nowMs();
    const auto blocks = phBlocks.load (std::memory_order_relaxed);

    if (blocks != phLastBlocks)
    {
        phLastBlocks = blocks;
        phLastBlockMs = now;
    }

    // The DAW stopped calling us (some do when stopped): no position, not playing.
    if (! phValid.load (std::memory_order_relaxed) || now - phLastBlockMs > 300)
        return p;

    p.valid = true;
    p.playing = phPlaying.load (std::memory_order_relaxed);
    p.seconds = phSeconds.load (std::memory_order_relaxed);
    p.hasBars = phHasBars.load (std::memory_order_relaxed);

    if (p.hasBars)
        history::barAndBeat (phPpq.load (std::memory_order_relaxed), phBarStartPpq.load (std::memory_order_relaxed),
                             phNumerator.load (std::memory_order_relaxed), phDenominator.load (std::memory_order_relaxed),
                             p.bar, p.beat);

    return p;
}

void StuProcessor::recordHistory (std::uint64_t now)
{
    if (! history.isAllocated() || history.getLengthSeconds() != historySeconds.load())
    {
        history.setLengthSeconds (historySeconds.load());   // a project loaded with another length
        historyTracks.reserve (2 * link::slotsPerChannel);
    }

    // The open Master window records (with its Hold values); otherwise we do, so the
    // history keeps going while the window is closed.
    if (now - lastViewRecordMs < 100)
        return;

    linkReader.collect (channel.load(), now, historyTracks);
    history.record (now, historyTracks, nullptr, getMeters().read(), getPlayhead());
}

std::uint32_t StuProcessor::computeActivityFlags (std::uint64_t now)
{
    const auto audio = audioBlocks.load (std::memory_order_relaxed);
    const auto bypassed = bypassedBlocks.load (std::memory_order_relaxed);

    if (audio != lastAudioBlocks)        { lastAudioBlocks = audio; lastAudioMs = now; }
    if (bypassed != lastBypassedBlocks)  { lastBypassedBlocks = bypassed; lastBypassedMs = now; }

    if (now - lastAudioMs <= link::staleAfterMs)
        return 0;

    return now - lastBypassedMs <= link::staleAfterMs ? link::flagBypassed : link::flagNoAudio;
}

void StuProcessor::publishTrack (std::uint64_t now)
{
    link::TrackData d {};
    const auto meters = getMeters().read();
    const auto identityNow = getTrackIdentity();

    {
        const juce::ScopedLock sl (identityLock);
        std::memcpy (d.id, trackId.getRawData(), sizeof (d.id));
        d.idSinceMs = trackIdSinceMs;
    }

    identityNow.name.copyToUTF8 (d.name, sizeof (d.name));
    d.colourARGB = identityNow.colour.getARGB();
    d.flags = computeActivityFlags (now) | (meters.clipped ? link::flagClipped : 0u)
                                         | (bus.load() ? link::flagBus : 0u);

    d.shortTermLufs  = meters.shortTermLufs;
    d.momentaryLufs  = meters.momentaryLufs;
    d.integratedLufs = meters.integratedLufs;

    for (int c = 0; c < 2; ++c)
    {
        d.peakDb[c] = meters.peakDb[c];
        d.peakHoldDb[c] = meters.peakHoldDb[c];
        d.rmsDb[c] = meters.rmsDb[c];
        d.displayPeakDb[c] = meters.displayPeakDb[c];
        d.displayRmsDb[c] = meters.displayRmsDb[c];
    }

    d.pan = meters.pan;
    d.width = meters.width;
    d.correlation = meters.correlation;
    d.displayShortTermLufs = meters.displayShortTermLufs;
    d.displayMomentaryLufs = meters.displayMomentaryLufs;
    d.displayPan = meters.displayPan;
    d.displayWidth = meters.displayWidth;
    d.displayCorrelation = meters.displayCorrelation;

    d.volumeDb = volumeParam->load();
    d.panSetting = panParam->load() / 100.0f;
    d.publishCounter = ++publishCounter;
    d.timestampMs = now;

    // Every half second, check whether a duplicated track copied our ID.
    if (ticksSinceStart % 15 == 0 && trackLink.shouldRegenerateId (d, now))
    {
        regenerateTrackId (now);
        const juce::ScopedLock sl (identityLock);
        std::memcpy (d.id, trackId.getRawData(), sizeof (d.id));
        d.idSinceMs = trackIdSinceMs;
    }

    trackLink.publish (d, now);
}

void StuProcessor::applyCommand (float volumeDb, float pan)
{
    // Exactly like moving the knob: the DAW sees a normal parameter change.
    const auto setParam = [this] (const juce::ParameterID& id, float value)
    {
        if (auto* p = parameters.getParameter (id.getParamID()))
        {
            const auto normalised = p->convertTo0to1 (p->getNormalisableRange().snapToLegalValue (value));
            p->beginChangeGesture();
            p->setValueNotifyingHost (normalised);
            p->endChangeGesture();
        }
    };

    if (std::isfinite (volumeDb))
        setParam (ParamIDs::volume, juce::jlimit (TrackGainPan::minVolumeDb, TrackGainPan::maxVolumeDb, volumeDb));

    if (std::isfinite (pan))
        setParam (ParamIDs::pan, juce::jlimit (-100.0f, 100.0f, pan * 100.0f));
}

void StuProcessor::regenerateTrackId (std::uint64_t now)
{
    {
        const juce::ScopedLock sl (identityLock);
        trackId = juce::Uuid();
        trackIdSinceMs = now;
    }

    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

juce::Uuid StuProcessor::getTrackId() const
{
    const juce::ScopedLock sl (identityLock);
    return trackId;
}

void StuProcessor::setChannel (int newChannel)
{
    newChannel = juce::jlimit (1, link::numChannels, newChannel);

    if (channel.exchange (newChannel) == newChannel)
        return;

    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
    sendChangeMessage();
}

void StuProcessor::stateChanged()
{
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
    sendChangeMessage();
}

void StuProcessor::setBus (bool shouldBeBus)
{
    if (bus.exchange (shouldBeBus) != shouldBeBus)
        stateChanged();
}

void StuProcessor::setScreenshotSettings (const ScreenshotSettings& s)
{
    const bool changedDouble = screenshotDouble.exchange (s.doubleSize) != s.doubleSize;
    const bool changedFooter = screenshotFooter.exchange (s.footer) != s.footer;

    if (changedDouble || changedFooter)
        stateChanged();
}

void StuProcessor::setTargetPreset (mix::TargetPreset p)
{
    if (targetPreset.exchange ((int) p) != (int) p)
        stateChanged();
}

void StuProcessor::setCustomTargetLufs (float lufs)
{
    lufs = juce::jlimit (mix::minTargetLufs, mix::maxTargetLufs, lufs);

    if (! juce::exactlyEqual (customTargetLufs.exchange (lufs), lufs))
        stateChanged();
}

void StuProcessor::setCeilingDbtp (float dbtp)
{
    dbtp = juce::jlimit (mix::minCeilingDbtp, mix::maxCeilingDbtp, dbtp);

    if (! juce::exactlyEqual (ceilings[(size_t) targetPreset.load()].exchange (dbtp), dbtp))
        stateChanged();
}

StageState StuProcessor::getStageState() const
{
    const juce::ScopedLock sl (stageLock);
    return stageState;
}

void StuProcessor::setStageState (const StageState& newState)
{
    {
        const juce::ScopedLock sl (stageLock);

        if (newState == stageState)
            return;

        stageState = newState;
    }

    // Saved with the project; no change message (the view that changed it is up to date).
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

tools::MixToolsState StuProcessor::getMixTools() const
{
    const juce::ScopedLock sl (stageLock);
    return mixTools;
}

void StuProcessor::setMixTools (const tools::MixToolsState& newState)
{
    {
        const juce::ScopedLock sl (stageLock);

        if (newState == mixTools)
            return;

        mixTools = newState;
    }

    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

LinkStatus StuProcessor::getLinkStatus() const noexcept
{
    LinkStatus s;
    s.masterRoute = (link::Route) linkMasterRoute.load();
    s.sharedMemoryOk = linkSharedOk.load();
    s.tableFull = linkTableFull.load();
    return s;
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

    state.setProperty (trackIdProp, getTrackId().toDashedString(), nullptr);
    state.setProperty (channelProp, channel.load(), nullptr);
    state.setProperty (busProp, bus.load(), nullptr);
    state.setProperty (targetProp, mix::presetStateName (getTargetPreset()), nullptr);
    state.setProperty (customProp, customTargetLufs.load(), nullptr);

    for (int i = 0; i < mix::numTargetPresets; ++i)
        state.setProperty (ceilingProp (mix::presetFromIndex (i)), ceilings[(size_t) i].load(), nullptr);

    {
        const auto st = getStageState();
        state.setProperty (stageCameraProp, cameraName (st.camera), nullptr);
        state.setProperty (stageDepthProp, st.depth == stage::DepthMode::absolute ? "absolute" : "relative", nullptr);
        state.setProperty (stageTrailsProp, st.trails, nullptr);
        state.setProperty (stagePanelProp, st.sidePanelOpen, nullptr);
        state.setProperty (stageHiddenProp, hiddenToText (st.hidden), nullptr);
        state.setProperty (stageSourceProp, st.depthSource == stage::DepthSource::rms ? "rms"
                                              : (st.depthSource == stage::DepthSource::peak ? "peak" : "shortTermLufs"), nullptr);
        state.setProperty (stageSpanProp, st.depthSpanDb, nullptr);
        state.setProperty (stageLowPowerProp, st.lowPower, nullptr);
    }

    {
        const auto r = getReplaySettings();
        state.setProperty (historySecondsProp, r.historySeconds, nullptr);
        state.setProperty (stageMotionProp, r.motion, nullptr);
        state.setProperty (freezeOnStopProp, r.freezeOnStop, nullptr);
    }

    state.setProperty (screenshotScaleProp, screenshotDouble.load() ? 2 : 1, nullptr);
    state.setProperty (screenshotFooterProp, screenshotFooter.load(), nullptr);

    // Mixing tools: one <MixTools> child (targets, snapshots, ...).
    state.removeChild (state.getChildWithName (tools::xml::root), nullptr);

    if (const auto toolsXml = tools::toXml (getMixTools()))
        state.appendChild (juce::ValueTree::fromXml (*toolsXml), nullptr);

    const auto id = getTrackIdentity();
    state.setProperty (nameProp, id.name, nullptr);
    state.setProperty (colourProp, id.colour.isTransparent() ? juce::String() : id.colour.toDisplayString (true), nullptr);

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
    channel.store (juce::jlimit (1, link::numChannels, static_cast<int> (state.getProperty (channelProp, 1))));
    screenshotDouble.store (static_cast<int> (state.getProperty (screenshotScaleProp, 1)) == 2);
    screenshotFooter.store (static_cast<bool> (state.getProperty (screenshotFooterProp, true)));
    bus.store (static_cast<bool> (state.getProperty (busProp, false)));

    {
        ReplaySettings r;
        r.historySeconds = juce::jlimit (history::HistoryRecorder::minSeconds, history::HistoryRecorder::maxSeconds,
                                         static_cast<int> (state.getProperty (historySecondsProp, history::HistoryRecorder::defaultSeconds)));
        r.motion = juce::jlimit (0.0f, 1.0f, static_cast<float> (state.getProperty (stageMotionProp, 0.0f)));
        r.freezeOnStop = static_cast<bool> (state.getProperty (freezeOnStopProp, false));
        motion.store (r.motion);
        freezeOnStop.store (r.freezeOnStop);

        // The buffer itself is resized on the message thread (the timer), never here:
        // a DAW may load the state from another thread.
        historySeconds.store (r.historySeconds);
    }

    {
        StageState st;
        const auto camera = state.getProperty (stageCameraProp, "front").toString();
        st.camera = camera == "top" ? stage::CameraPreset::top : (camera == "free" ? stage::CameraPreset::free : stage::CameraPreset::front);
        st.depth = state.getProperty (stageDepthProp, "relative").toString() == "absolute" ? stage::DepthMode::absolute
                                                                                             : stage::DepthMode::relative;
        st.trails = static_cast<bool> (state.getProperty (stageTrailsProp, false));
        st.sidePanelOpen = static_cast<bool> (state.getProperty (stagePanelProp, true));
        st.hidden = hiddenFromText (state.getProperty (stageHiddenProp, "").toString());
        const auto source = state.getProperty (stageSourceProp, "shortTermLufs").toString();
        st.depthSource = source == "rms" ? stage::DepthSource::rms
                                         : (source == "peak" ? stage::DepthSource::peak : stage::DepthSource::shortTermLufs);
        st.depthSpanDb = juce::jlimit (6.0f, 60.0f, static_cast<float> (state.getProperty (stageSpanProp, stage::defaultDepthSpanDb)));
        st.lowPower = static_cast<bool> (state.getProperty (stageLowPowerProp, false));

        const auto toolsTree = state.getChildWithName (tools::xml::root);
        const auto toolsXml = toolsTree.isValid() ? toolsTree.createXml() : nullptr;
        auto mt = tools::fromXml (toolsXml.get());
        state.removeChild (toolsTree, nullptr);   // not part of the parameter state

        const juce::ScopedLock sl (stageLock);
        stageState = st;
        mixTools = std::move (mt);
    }

    {
        const auto presetText = state.getProperty (targetProp, "streaming").toString();
        int preset = 0;

        for (int i = 0; i < mix::numTargetPresets; ++i)
            if (presetText == mix::presetStateName (mix::presetFromIndex (i)))
                preset = i;

        targetPreset.store (preset);
        customTargetLufs.store (juce::jlimit (mix::minTargetLufs, mix::maxTargetLufs,
                                              static_cast<float> (state.getProperty (customProp, mix::defaultCustomLufs))));

        for (int i = 0; i < mix::numTargetPresets; ++i)
            ceilings[(size_t) i].store (juce::jlimit (mix::minCeilingDbtp, mix::maxCeilingDbtp,
                                                      static_cast<float> (state.getProperty (ceilingProp (mix::presetFromIndex (i)),
                                                                                             mix::defaultCeilingDbtp))));
    }

    {
        // The DAW's own name/colour (if it sends them) always win over saved ones.
        const juce::ScopedLock sl (identityLock);

        if (! identity.nameFromHost)
            identity.name = state.getProperty (nameProp, "").toString().substring (0, 64);

        const auto colourText = state.getProperty (colourProp, "").toString();

        if (! identity.colourFromHost)
            identity.colour = colourText.isNotEmpty() ? juce::Colour::fromString (colourText) : juce::Colour();

        // The saved track ID (if a duplicate of it is live, the link will notice and pick a new one).
        const juce::Uuid savedId (state.getProperty (trackIdProp, "").toString());

        if (! savedId.isNull() && savedId != trackId)
        {
            trackId = savedId;
            trackIdSinceMs = link::nowMs();
        }
    }

    ++identityVersion;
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
