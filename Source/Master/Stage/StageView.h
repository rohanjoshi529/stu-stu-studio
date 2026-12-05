#pragma once

#include <juce_opengl/juce_opengl.h>
#include "StageRenderer.h"
#include "Shared/Screenshot.h"
#include "Master/History.h"

namespace stu::stage
{
    /** The 3D stage component. It owns the OpenGL context (OpenGL 3.2 core) and the
        camera, and handles the mouse: drag to orbit, scroll to zoom, double-click a
        sphere to focus it, click the buttons drawn on top for camera presets and options.

        It only draws what it is given (setSnapshot, from the Master's timer on the
        message thread); it never touches the audio thread. It renders at the screen's
        real pixel resolution, up to 60 frames per second, only while it is showing.
        If OpenGL 3.2 isn't available it shows a message instead. */
    class StageView final : public juce::Component,
                            private juce::OpenGLRenderer,
                            private juce::Timer,
                            public juce::TooltipClient,
                            private juce::AsyncUpdater
    {
    public:
        /** The tooltip for whatever is under the mouse (an overlay button, a sphere, or the stage). */
        juce::String getTooltip() override;

        StageView();
        ~StageView() override;

        //== Data and options (message thread) ===================================
        void setSnapshot (const StageSnapshot&);
        void setUiScale (float s);
        void setCameraPreset (CameraPreset, bool animate);
        CameraPreset getCameraPreset() const noexcept   { return preset; }
        struct Options
        {
            DepthMode depth = DepthMode::relative;
            DepthSource source = DepthSource::shortTermLufs;
            bool trails = false;
            bool showFps = false;
            bool lowPower = false;   // 30 frames per second, no glow (trails are switched off by the Master)
        };

        void setOptions (const Options&);
        bool isLowPower() const noexcept   { return lowPower; }
        void setPaused (bool shouldPause);   // e.g. while the About box covers the window
        /** Calm motion (1.2): 0 = Fast (spheres follow the numbers exactly, as before) .. 1 = Calm
            (extra smoothing of the spheres' movement). Only the drawing; the numbers stay exact. */
        void setMotion (float calmAmount);
        /** Tests: the latest snapshot handed to the view. */
        StageSnapshot getSnapshotForTests()   { const juce::ScopedLock sl (lock); return shared; }

        std::function<void (CameraPreset)> onCameraPresetChosen;
        std::function<void()> onTrailsToggled, onDepthModeToggled, onFpsToggled;
        std::function<void (const TrackId*)> onTrackClicked;   // nullptr = clicked empty space
        /** Right-click: on a sphere (or its target ghost), or on empty space (nullptr). */
        std::function<void (const TrackId*)> onTrackMenu;
        /** A target ghost is being dragged to a new place (absolute LUFS + pan). */
        std::function<void (const TrackId&, tools::Target)> onTargetDragged;

        /** Testing: where a track's target ghost is on screen. */
        bool getTargetScreenPosition (const TrackId&, juce::Point<float>&) const;

        /** The track under the mouse (for the T shortcut). */
        bool getHoveredTrack (TrackId&) const;

        bool hasOpenGLProblem() const noexcept           { return failed.load(); }
        juce::String getOpenGLProblem() const;

        /** For testing / screenshots: the next rendered frame, at full pixel resolution. */
        void requestCapture (std::function<void (juce::Image)>);

        /** Screenshot: reads the next frame back from OpenGL on the OpenGL thread and hands the
            raw pixels to `callback` on the message thread. `factor` 2 renders that frame a second
            time, offscreen, at twice the window's real pixel resolution (if the graphics card
            can't, it falls back to 1x). Returns false if the 3D view isn't drawing (hidden,
            paused or without OpenGL): then take the picture without it. */
        bool requestScreenshot (float factor, std::function<void (shot::GLPixels)> callback);

        /** Screenshot feedback: a short white flash over the 3D view. */
        void flash();
        static constexpr double flashMs = 220.0;
        bool hasRenderedAFrame() const noexcept          { return framesRendered.load() > 0; }

        //== Component ============================================================
        void paint (juce::Graphics&) override;
        void resized() override;
        void visibilityChanged() override                { updateRendering(); }
        void parentHierarchyChanged() override           { updateRendering(); }
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

        /** Testing only: behave as if this computer had no OpenGL 3.2 (shows the message). */
        static inline std::atomic<bool> simulateMissingOpenGL { false };

        enum ButtonId { buttonFront = 1, buttonTop, buttonFree, buttonTrails = 10, buttonDepth, buttonFps };

    private:
        void newOpenGLContextCreated() override;
        void renderOpenGL() override;
        void openGLContextClosing() override;
        void timerCallback() override;
        void handleAsyncUpdate() override;

        void updateRendering();
        shot::GLPixels readScreenshotPixels (const FrameInfo&, float factor);   // OpenGL thread
        void layOutButtons();
        int buttonAt (juce::Point<float>) const;
        const StageTrack* pickTrack (juce::Point<float>) const;
        const StageTrack* pickTarget (juce::Point<float>) const;
        void dragTargetTo (juce::Point<float>);
        float aspect() const noexcept   { return (float) juce::jmax (1, getWidth()) / (float) juce::jmax (1, getHeight()); }

        StageStyle style;
        StageRenderer renderer { style };
        juce::OpenGLContext context;

        // Shared between the message thread and the OpenGL thread (guarded by `lock`).
        juce::CriticalSection lock;
        StageSnapshot shared;
        CameraRig rig;
        std::vector<OverlayButton> buttons;
        float width = 0, height = 0, uiScale = 1.0f;
        bool showFps = false;
        bool lowPowerFrame = false;   // copy of lowPower for the OpenGL thread
        std::function<void (juce::Image)> captureCallback;
        std::function<void (shot::GLPixels)> screenshotCallback;
        float screenshotFactor = 1.0f;
        double flashStartMs = -1.0e9;
        juce::String problem;

        float motionTau = 0.0f;       // seconds (0 = no extra smoothing)

        // OpenGL thread only.
        StageSnapshot drawn;
        const StageSnapshot& calmed (float dt, float tau);   // `drawn` with smoothed sphere movement
        struct CalmState { Vec3 position; float radius = 0, stretch = 1, column = 0, peak = 0; };
        StageSnapshot calm;
        std::uint64_t calmSerial = 0;
        std::map<TrackId, CalmState> calmStates;
        const StageSnapshot* lastRendered = nullptr;
        double lastFrameMs = 0, fpsWindowStartMs = 0;
        int framesInWindow = 0;
        juce::String fpsText;

        // Message thread only.
        CameraPreset preset = CameraPreset::front;
        bool userMovedCamera = false;
        DepthMode depthMode = DepthMode::relative;
        DepthSource depthSource = DepthSource::shortTermLufs;
        bool trails = false, paused = false, lowPower = false;

        /** Low-power mode: asks for a frame 30x per second instead of drawing continuously. */
        struct FrameTimer final : juce::Timer
        {
            juce::OpenGLContext* context = nullptr;
            void timerCallback() override   { if (context != nullptr) context->triggerRepaint(); }
        };
        FrameTimer frameTimer;
        juce::Point<float> lastDrag;
        bool dragged = false;
        int pressedButton = 0, hoverButton = 0;
        bool draggingTarget = false;
        TrackId dragTargetId {};
        bool hasHovered = false;
        TrackId hovered {};
        double showingSinceMs = 0;

        std::atomic<bool> failed { false }, contextReady { false };
        std::atomic<int> framesRendered { 0 };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StageView)
    };
}
