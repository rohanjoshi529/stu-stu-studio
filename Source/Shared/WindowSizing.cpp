#include "WindowSizing.h"
#include "Branding.h"

namespace stu::sizing
{
juce::Point<int> defaultSize (PluginMode m)
{
    return m == PluginMode::master ? juce::Point<int> { 1200, 800 } : juce::Point<int> { 380, 240 };
}

juce::Point<int> minimumSize (PluginMode m)
{
    return m == PluginMode::master ? juce::Point<int> { 640, 400 } : juce::Point<int> { 300, 180 };
}

juce::Rectangle<int> usableScreenArea (const juce::Component& c)
{
    const auto& displays = juce::Desktop::getInstance().getDisplays();
    const bool onScreen = c.isShowing() && c.getWidth() > 0 && c.getHeight() > 0;

    const auto* display = onScreen ? displays.getDisplayForRect (c.getScreenBounds())
                                   : displays.getPrimaryDisplay();

    if (display == nullptr)
        return { 0, 0, 1280, 720 };   // no screen info (e.g. a headless test host)

    // Screen coordinates are in "logical" pixels (Windows display scaling already
    // applied). Some hosts also scale the plug-in itself; work out that extra
    // factor by measuring how big our component is on screen.
    float screenUnitsPerLocalUnit = 1.0f;

    if (onScreen)
    {
        const auto a = c.localPointToGlobal (juce::Point<float> (0.0f, 0.0f));
        const auto b = c.localPointToGlobal (juce::Point<float> (100.0f, 0.0f));
        const float measured = a.getDistanceFrom (b) / 100.0f;

        if (measured > 0.1f && measured < 10.0f)
            screenUnitsPerLocalUnit = measured;
    }

    const auto user = display->userBounds;
    return juce::Rectangle<float> (user.getX() / screenUnitsPerLocalUnit,
                                   user.getY() / screenUnitsPerLocalUnit,
                                   user.getWidth() / screenUnitsPerLocalUnit,
                                   user.getHeight() / screenUnitsPerLocalUnit).toNearestInt();
}

juce::Point<int> clampSize (juce::Point<int> size, PluginMode m, juce::Rectangle<int> screenArea)
{
    const auto minSize = minimumSize (m);
    const int maxW = juce::jmax (minSize.x, screenArea.getWidth());
    const int maxH = juce::jmax (minSize.y, screenArea.getHeight());

    return { juce::jlimit (minSize.x, maxW, size.x),
             juce::jlimit (minSize.y, maxH, size.y) };
}

float uiScaleFor (PluginMode m, juce::Point<int> size)
{
    const auto def = defaultSize (m);
    float ratio = juce::jmin ((float) size.x / (float) def.x, (float) size.y / (float) def.y);

    // In Master mode a bigger window should mostly mean a bigger 3D view, so the
    // text grows more gently than the window does.
    if (m == PluginMode::master)
        ratio = std::pow (juce::jmax (0.01f, ratio), 0.6f);

    return juce::jlimit (0.7f, 3.0f, ratio);
}

//==============================================================================
namespace
{
    juce::String keyFor (PluginMode m, const char* what)
    {
        return "last" + toString (m) + what;
    }
}

LastSizeStore::LastSizeStore()
{
    juce::PropertiesFile::Options options;
    options.applicationName      = branding::pluginName;
    options.folderName           = branding::pluginName;   // e.g. %APPDATA%\Stu-Stu-Studio on Windows
    options.filenameSuffix       = "settings";
    options.osxLibrarySubFolder  = "Application Support";
    options.storageFormat        = juce::PropertiesFile::storeAsXML;
    options.millisecondsBeforeSaving = 1000;

    file = std::make_unique<juce::PropertiesFile> (options);
}

LastSizeStore::~LastSizeStore()
{
    if (file != nullptr)
        file->saveIfNeeded();
}

juce::Point<int> LastSizeStore::get (PluginMode m) const
{
    const auto def = defaultSize (m);

    if (file == nullptr)
        return def;

    const int w = file->getIntValue (keyFor (m, "Width"),  0);
    const int h = file->getIntValue (keyFor (m, "Height"), 0);

    if (w <= 0 || h <= 0 || w > 16384 || h > 16384)
        return def;

    return { w, h };
}

void LastSizeStore::set (PluginMode m, juce::Point<int> size)
{
    if (file == nullptr || get (m) == size)
        return;

    file->setValue (keyFor (m, "Width"),  size.x);
    file->setValue (keyFor (m, "Height"), size.y);
}

juce::String LastSizeStore::getScreenshotFolder() const
{
    return file != nullptr ? file->getValue ("screenshotFolder") : juce::String();
}

void LastSizeStore::setScreenshotFolder (const juce::String& folder)
{
    if (file != nullptr && getScreenshotFolder() != folder)
    {
        file->setValue ("screenshotFolder", folder);
        file->saveIfNeeded();
    }
}
}
