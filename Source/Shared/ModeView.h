#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Master/MixTools.h"
#include "Shared/Meters/MeterReadings.h"

namespace stu::stage { class StageView; }

namespace stu
{
    /** Base for the body of the window in each mode (Track/TrackView, Master/MasterView).
        The editor tells it the current UI scale; it lays itself out to fit any size. */
    class ModeView : public juce::Component
    {
    public:
        void setUiScale (float newScale)
        {
            if (! juce::approximatelyEqual (uiScale, newScale))
            {
                uiScale = newScale;
                resized();
                repaint();
            }
        }

        /** The About box covers (true) or uncovers (false) the window. Master mode pauses
            its OpenGL view meanwhile (an OpenGL view can't be covered by other drawing). */
        virtual void setCoveredByOverlay (bool) {}

        /** A keyboard shortcut (only when the plug-in window has the keyboard).
            Return false if this mode doesn't use it: the key then goes back to the DAW. */
        virtual bool handleShortcut (tools::Shortcut) { return false; }

        /** Screenshots: the OpenGL 3D view to read back (nullptr = this mode has none). */
        virtual stage::StageView* getStageForScreenshot() { return nullptr; }

        /** Screenshots: the Master readings on screen (paused / replayed ones while not live) and a
            note for the footer (e.g. "Replay: bar 17"). False = use the live readings. */
        virtual bool getShownMasterReadings (MeterValues&, juce::String& note) { juce::ignoreUnused (note); return false; }

    protected:
        /** A base size (at the default window size) multiplied by the UI scale. */
        float px (float base) const noexcept   { return base * uiScale; }
        int ipx (float base) const noexcept    { return juce::roundToInt (base * uiScale); }

        float uiScale = 1.0f;
    };
}
