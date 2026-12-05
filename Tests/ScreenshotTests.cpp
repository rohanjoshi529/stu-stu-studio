// Screenshots (Master mode, 1.1): file names, folders, the footer, putting the OpenGL picture
// together with the rest of the window, the clipboard bitmap, saving, the settings in the
// project, the C key, and the whole thing from the editor at several window sizes.
#include <juce_audio_utils/juce_audio_utils.h>
#include "Shared/PluginProcessor.h"
#include "Shared/PluginEditor.h"
#include "Shared/Screenshot.h"
#include "Shared/WindowSizing.h"
#include "Master/MixTools.h"
#include "Master/Stage/StageView.h"

using namespace stu;

namespace
{
    juce::uint32 read32 (const juce::MemoryBlock& m, size_t at)
    {
        juce::uint32 v = 0;
        std::memcpy (&v, static_cast<const char*> (m.getData()) + at, 4);
        return juce::ByteOrder::swapIfBigEndian (v);
    }

    juce::uint16 read16 (const juce::MemoryBlock& m, size_t at)
    {
        juce::uint16 v = 0;
        std::memcpy (&v, static_cast<const char*> (m.getData()) + at, 2);
        return juce::ByteOrder::swapIfBigEndian (v);
    }

    juce::Image solid (int w, int h, juce::Colour c)
    {
        juce::Image im (juce::Image::ARGB, w, h, false, juce::SoftwareImageType());
        im.clear (im.getBounds(), c);
        return im;
    }

    bool near (juce::Colour a, juce::Colour b, int tol = 3)
    {
        return std::abs ((int) a.getRed() - (int) b.getRed()) <= tol
            && std::abs ((int) a.getGreen() - (int) b.getGreen()) <= tol
            && std::abs ((int) a.getBlue() - (int) b.getBlue()) <= tol;
    }

    void forEachChild (juce::Component& c, const std::function<void (juce::Component&)>& f)
    {
        for (auto* child : c.getChildren())
        {
            f (*child);
            forEachChild (*child, f);
        }
    }
}

class ScreenshotTests final : public juce::UnitTest
{
public:
    ScreenshotTests() : juce::UnitTest ("Screenshots", "Stu-Stu-Studio plug-in") {}

    void runTest() override
    {
        const juce::Time t (2026, 11, 5, 14, 32, 10, 0, true);   // months count from 0: 5 December 2026

        beginTest ("File name, unique names and folders");
        {
            expectEquals (shot::fileNameFor (t), juce::String ("Stu-Stu-Studio 2026-12-05 14-32-10.png"));

            juce::TemporaryFile tempDir;
            const auto folder = tempDir.getFile();
            expect (folder.createDirectory().wasOk());
            expectEquals (shot::uniqueFileFor (folder, t).getFileName(), juce::String ("Stu-Stu-Studio 2026-12-05 14-32-10.png"));
            expect (folder.getChildFile ("Stu-Stu-Studio 2026-12-05 14-32-10.png").replaceWithText ("x"));
            expectEquals (shot::uniqueFileFor (folder, t).getFileName(), juce::String ("Stu-Stu-Studio 2026-12-05 14-32-10 (2).png"));
            expect (folder.getChildFile ("Stu-Stu-Studio 2026-12-05 14-32-10 (2).png").replaceWithText ("x"));
            expectEquals (shot::uniqueFileFor (folder, t).getFileName(), juce::String ("Stu-Stu-Studio 2026-12-05 14-32-10 (3).png"));
            folder.deleteRecursively();

            const auto def = shot::defaultFolder();
            expectEquals (def.getFileName(), juce::String ("Stu-Stu-Studio"));
            expect (def.getParentDirectory() == juce::File::getSpecialLocation (juce::File::userPicturesDirectory));
            expect (shot::folderFor ({}) == def);
            expect (shot::folderFor ("not/absolute") == def);
            expect (shot::folderFor (folder.getFullPathName()) == folder);
        }

        beginTest ("Footer text");
        {
            expectEquals (shot::footerBrand(), juce::String::fromUTF8 ("Stu-Stu-Studio \xc2\xb7 Designed by R.J."));

            shot::FooterInfo info;
            info.time = t;
            info.integratedLufs = -14.04f;
            info.truePeakDb = -1.26f;
            const auto details = shot::footerDetails (info);
            expect (details.contains ("14:32:10"), details);
            expect (details.contains ("Integrated -14.0 LUFS"), details);
            expect (details.contains ("True peak -1.3 dBTP"), details);

            info.integratedLufs = -100.0f;   // nothing measured yet
            info.truePeakDb = -100.0f;
            expect (shot::footerDetails (info).contains ("-- LUFS"));
            expect (shot::footerDetails (info).contains ("-- dBTP"));

            expectEquals (shot::footerHeightFor (1.0f), 26);
            expectEquals (shot::footerHeightFor (2.0f), 52);
            expectEquals (shot::footerHeightFor (0.1f), 12);
        }

        beginTest ("OpenGL pixels come bottom-up and are turned the right way");
        {
            shot::GLPixels px;
            px.width = 2;
            px.height = 2;
            px.rgba = { 255, 0, 0, 255,   0, 255, 0, 255,      // bottom row: red, green
                        0, 0, 255, 255,   255, 255, 255, 255 }; // top row: blue, white
            const auto im = shot::imageFromGLPixels (px);
            expect (im.isValid() && im.getWidth() == 2 && im.getHeight() == 2);
            expect (im.getPixelAt (0, 0) == juce::Colour (0, 0, 255));
            expect (im.getPixelAt (1, 0) == juce::Colours::white);
            expect (im.getPixelAt (0, 1) == juce::Colour (255, 0, 0));
            expect (im.getPixelAt (1, 1) == juce::Colour (0, 255, 0));

            px.rgba.pop_back();
            expect (! shot::imageFromGLPixels (px).isValid());
        }

        beginTest ("Putting it together: the 3D picture goes exactly into the stage area; the footer goes below");
        {
            const auto window = solid (200, 100, juce::Colours::red);
            const auto stage = solid (60, 40, juce::Colours::blue);   // 2x picture shrunk into a 30x20 area works too
            const juce::Rectangle<int> area (20, 30, 30, 20);
            shot::FooterInfo info;
            info.time = t;

            const auto noFooter = shot::compose (window, stage, area, false, info, 1.0f);
            expectEquals (noFooter.getWidth(), 200);
            expectEquals (noFooter.getHeight(), 100);
            expect (near (noFooter.getPixelAt (25, 35), juce::Colours::blue));
            expect (near (noFooter.getPixelAt (49, 49), juce::Colours::blue));
            expect (near (noFooter.getPixelAt (19, 35), juce::Colours::red));
            expect (near (noFooter.getPixelAt (50, 35), juce::Colours::red));
            expect (near (noFooter.getPixelAt (25, 50), juce::Colours::red));

            const auto withFooter = shot::compose (window, stage, area, true, info, 1.5f);
            expectEquals (withFooter.getHeight(), 100 + shot::footerHeightFor (1.5f));
            expect (! near (withFooter.getPixelAt (199, 120), juce::Colours::red));   // the footer strip

            // No 3D picture (no OpenGL): the window is used as it is.
            const auto plain = shot::compose (window, {}, area, false, info, 1.0f);
            expect (near (plain.getPixelAt (25, 35), juce::Colours::red));

            // A stage area partly outside the window is clipped, not a crash.
            const auto clipped = shot::compose (window, stage, { 180, 90, 50, 50 }, false, info, 1.0f);
            expectEquals (clipped.getWidth(), 200);
        }

        beginTest ("Clipboard bitmap (Windows DIB): header and pixel order");
        {
            auto im = solid (3, 2, juce::Colours::black);
            im.setPixelAt (0, 0, juce::Colour (10, 20, 30));   // top-left
            im.setPixelAt (2, 1, juce::Colour (40, 50, 60));   // bottom-right
            const auto dib = shot::makeClipboardDib (im);
            expectEquals ((int) dib.getSize(), 40 + 3 * 2 * 4);
            expectEquals ((int) read32 (dib, 0), 40);
            expectEquals ((int) read32 (dib, 4), 3);
            expectEquals ((int) read32 (dib, 8), 2);     // positive: bottom row first
            expectEquals ((int) read16 (dib, 12), 1);
            expectEquals ((int) read16 (dib, 14), 32);
            expectEquals ((int) read32 (dib, 16), 0);    // BI_RGB
            expectEquals ((int) read32 (dib, 20), 24);

            const auto* b = static_cast<const juce::uint8*> (dib.getData()) + 40;
            // First stored row = the bottom row; its last pixel is (40, 50, 60) as B, G, R, A.
            expect (b[8] == 60 && b[9] == 50 && b[10] == 40 && b[11] == 255);
            // Second stored row = the top row; its first pixel is (10, 20, 30).
            expect (b[12] == 30 && b[13] == 20 && b[14] == 10 && b[15] == 255);

            expect (shot::makeClipboardDib ({}).isEmpty());
        }

        beginTest ("Saving: PNG in the folder (made if needed), readable, the right size");
        {
            juce::TemporaryFile tempDir;
            const auto folder = tempDir.getFile().getChildFile ("new folder");
            const auto im = solid (64, 48, juce::Colours::orange);
            const auto r = shot::save (im, folder, t);
            expect (r.saved, r.error);
            expect (r.file.existsAsFile());
            expect (r.file.getParentDirectory() == folder);
            expect (! r.dib.isEmpty() && ! r.png.isEmpty());

            const auto back = juce::ImageFileFormat::loadFrom (r.file);
            expect (back.isValid() && back.getWidth() == 64 && back.getHeight() == 48);
            expect (near (back.getPixelAt (10, 10), juce::Colours::orange));

            // A second one in the same second gets " (2)".
            const auto r2 = shot::save (im, folder, t);
            expect (r2.saved && r2.file != r.file && r2.file.getFileName().contains ("(2)"));

            // A folder that can't be made: a clear message, nothing saved.
            const auto blocker = tempDir.getFile().getChildFile ("a file");
            expect (blocker.replaceWithText ("x"));
            const auto bad = shot::save (im, blocker.getChildFile ("sub"), t);
            expect (! bad.saved && bad.error.isNotEmpty());

            tempDir.getFile().deleteRecursively();
        }

        beginTest ("Screenshot settings are saved with the project; old projects get the defaults");
        {
            StuProcessor a;
            expect (! a.getScreenshotSettings().doubleSize);
            expect (a.getScreenshotSettings().footer);

            a.setScreenshotSettings ({ true, false });
            juce::MemoryBlock data;
            a.getStateInformation (data);

            StuProcessor b;
            b.setStateInformation (data.getData(), (int) data.getSize());
            expect (b.getScreenshotSettings().doubleSize);
            expect (! b.getScreenshotSettings().footer);

            // A 1.0 project has neither property.
            auto xml = juce::AudioProcessor::getXmlFromBinary (data.getData(), (int) data.getSize());
            expect (xml != nullptr);
            xml->removeAttribute ("screenshotScale");
            xml->removeAttribute ("screenshotFooter");
            juce::MemoryBlock old;
            juce::AudioProcessor::copyXmlToBinary (*xml, old);
            StuProcessor c;
            c.setScreenshotSettings ({ true, false });
            c.setStateInformation (old.getData(), (int) old.getSize());
            expect (! c.getScreenshotSettings().doubleSize);
            expect (c.getScreenshotSettings().footer);
        }

        beginTest ("The C key: screenshot in Master mode; plain key only");
        {
            using tools::Shortcut;
            expect (tools::shortcutFor ('c', false, false, false, false) == Shortcut::screenshot);
            expect (tools::shortcutFor ('C', false, false, false, false) == Shortcut::screenshot);
            expect (tools::shortcutFor ('c', true, false, false, false) == Shortcut::none);   // Ctrl+C = the DAW's copy
            expect (tools::shortcutFor ('c', false, true, false, false) == Shortcut::none);
            expect (tools::shortcutFor ('c', false, false, true, false) == Shortcut::none);
            expect (tools::shortcutFor ('c', false, false, false, true) == Shortcut::none);

            StuProcessor p;
            p.setMode (PluginMode::track);
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            auto* stu = dynamic_cast<StuEditor*> (editor.get());
            expect (stu != nullptr);
            expect (! editor->keyPressed (juce::KeyPress ('c')), "Track mode: C must go to the DAW");
            expect (! stu->takeScreenshot(), "no screenshots in Track mode");

            bool cameraShown = false;
            forEachChild (*editor, [&] (juce::Component& c)
            {
                if (auto* b = dynamic_cast<juce::Button*> (&c); b != nullptr && b->getTooltip().startsWith ("Screenshot"))
                    cameraShown = cameraShown || b->isVisible();
            });
            expect (! cameraShown, "the camera button is for Master mode only");
        }

        // The whole thing, from the editor, at several sizes and both resolutions.
        // (On the build machines there's no OpenGL 3.2, so the 3D view isn't drawn by OpenGL there;
        // with STU_TEST_ON_DESKTOP=1 the window is put on screen and the OpenGL picture is used.)
        const bool onDesktop = juce::SystemStats::getEnvironmentVariable ("STU_TEST_ON_DESKTOP", {}) == "1";

        for (float factor : { 1.0f, 2.0f })
        {
            beginTest ("Editor screenshot at " + juce::String (factor, 0) + "x: every window size, the footer, the message"
                       + (onDesktop ? " (on screen)" : ""));

            StuProcessor p;
            p.setMode (PluginMode::master);
            p.setScreenshotSettings ({ factor > 1.5f, true });
            std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
            auto* stu = dynamic_cast<StuEditor*> (editor.get());
            expect (stu != nullptr);

            // STU_TEST_SCREENSHOT_DIR keeps the pictures (to look at them); otherwise a temporary folder.
            const auto keepIn = juce::SystemStats::getEnvironmentVariable ("STU_TEST_SCREENSHOT_DIR", {});
            juce::TemporaryFile tempDir;
            const auto folder = keepIn.isNotEmpty() ? juce::File (keepIn).getChildFile (juce::String (factor, 0) + "x") : tempDir.getFile();
            folder.deleteRecursively();
            stu->screenshotFolderForTests = folder.getFullPathName();

            if (onDesktop)
            {
                editor->addToDesktop (juce::ComponentPeer::windowHasTitleBar);
                editor->setVisible (true);
            }

            // The camera button is there in Master mode.
            juce::Button* camera = nullptr;
            forEachChild (*editor, [&] (juce::Component& c)
            {
                if (auto* b = dynamic_cast<juce::Button*> (&c); b != nullptr && b->getTooltip().startsWith ("Screenshot"))
                    camera = b;
            });
            expect (camera != nullptr && camera->isVisible(), "no camera button in Master mode");

            const auto def = sizing::defaultSize (PluginMode::master);
            std::vector<juce::Point<int>> sizes { { def.x / 2, def.y / 2 }, def, { def.x * 2, def.y * 2 }, { 2300, 1300 } };

            for (size_t i = 0; i < sizes.size(); ++i)
            {
                const auto size = sizing::clampSize (sizes[i], PluginMode::master, { 0, 0, 8000, 8000 });
                editor->setSize (size.x, size.y);

                if (onDesktop)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (600);   // let OpenGL draw a frame

                // The last picture with the Settings tab open (also shows its screenshot rows).
                if (i == sizes.size() - 1)
                    forEachChild (*editor, [] (juce::Component& c)
                    {
                        if (auto* b = dynamic_cast<juce::TextButton*> (&c); b != nullptr && b->getButtonText() == "Settings" && b->onClick)
                            b->onClick();
                    });

                std::optional<shot::SaveResult> result;
                stu->onScreenshotSaved = [&] (const shot::SaveResult& r, bool) { result = r; };

                // Alternate the button and the C key.
                if (i % 2 == 0)
                    camera->triggerClick();
                else
                    expect (editor->keyPressed (juce::KeyPress ('c')), "C wasn't taken in Master mode");

                for (int wait = 0; wait < 200 && ! result.has_value(); ++wait)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

                const auto what = juce::String (size.x) + "x" + juce::String (size.y);
                expect (result.has_value(), what + ": no screenshot after 10 s");

                if (! result.has_value())
                    continue;

                expect (result->saved, what + ": " + result->error);
                expect (result->file.getParentDirectory() == folder);
                expect (result->file.getFileName().startsWith ("Stu-Stu-Studio 2"));
                expect (result->file.hasFileExtension ("png"));

                const float scale = juce::Component::getApproximateScaleFactorForComponent (editor.get()) * factor;
                const float footerScale = scale * juce::jmax (0.8f, sizing::uiScaleFor (PluginMode::master, size));
                const int expectW = juce::roundToInt ((float) size.x * scale);
                const int expectH = juce::roundToInt ((float) size.y * scale) + shot::footerHeightFor (footerScale);

                const auto back = juce::ImageFileFormat::loadFrom (result->file);
                expect (back.isValid(), what + ": the PNG can't be read back");
                expectWithinAbsoluteError (back.getWidth(), expectW, 1, what + " width");
                expectWithinAbsoluteError (back.getHeight(), expectH, 1, what + " height");

                // The picture isn't empty: the header (top) isn't the same colour as everything.
                if (back.isValid())
                    expect (back.getPixelAt (back.getWidth() / 2, 2) != back.getPixelAt (back.getWidth() / 2, back.getHeight() / 2)
                            || back.getPixelAt (4, 4) != back.getPixelAt (back.getWidth() - 4, back.getHeight() - 4),
                            what + ": the picture looks blank");

                expect (stu->getScreenshotToast().isVisible(), what + ": no message shown");
                expect (stu->getScreenshotToast().getText().startsWith (juce::String::fromUTF8 ("Saved \xe2\x80\x93 click to open folder")),
                        stu->getScreenshotToast().getText());
                expect (stu->getScreenshotToast().getFile() == result->file);

                // The message sits in the header: never over the 3D view.
                if (auto* stage = [&]() -> stage::StageView* {
                        stage::StageView* s = nullptr;
                        forEachChild (*editor, [&] (juce::Component& c) { if (s == nullptr) s = dynamic_cast<stage::StageView*> (&c); });
                        return s; }())
                {
                    const auto stageArea = editor->getLocalArea (stage, stage->getLocalBounds());
                    expect (! stu->getScreenshotToast().getBounds().intersects (stageArea), what + ": the message covers the 3D view");
                }
            }

            // The off-screen folder setting is per computer; nothing else was written.
            expectEquals (folder.getNumberOfChildFiles (juce::File::findFiles, "*.png"), (int) sizes.size());

            // Only the 3D view's own pixels when OpenGL drew it.
            if (onDesktop)
                logMessage ("on screen: OpenGL " + juce::String (stu->lastScreenshotHadOpenGLForTests ? "used" : "NOT used"));

            // Closing the window while a screenshot is still being made doesn't crash.
            expect (stu->takeScreenshot());
            editor.reset();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (500);

            if (keepIn.isEmpty())
                folder.deleteRecursively();
        }
    }
};

static ScreenshotTests screenshotTests;
