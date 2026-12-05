#include "StageView.h"
#include "Shared/Theme.h"

using namespace juce::gl;

namespace stu::stage
{
namespace
{
    constexpr double openGLStartTimeoutMs = 5000.0;   // no OpenGL after this long while showing = not available
}

StageView::StageView()
{
    setOpaque (true);
    setWantsKeyboardFocus (true);   // a click gives the plug-in window the keyboard (for the shortcuts)
    rig.jumpTo (presetCamera (preset, 1.5f));

    context.setOpenGLVersionRequired (juce::OpenGLContext::openGL3_2);
    context.setRenderer (this);
    context.setComponentPaintingEnabled (false);   // we draw everything ourselves (labels included)
    context.setContinuousRepainting (false);
    context.attachTo (*this);

    startTimerHz (4);
}

StageView::~StageView()
{
    frameTimer.stopTimer();
    stopTimer();
    cancelPendingUpdate();
    context.detach();
}

juce::String StageView::getOpenGLProblem() const
{
    const juce::ScopedLock sl (lock);
    return problem;
}

//==============================================================================
void StageView::setSnapshot (const StageSnapshot& s)
{
    const juce::ScopedLock sl (lock);
    shared = s;
}

void StageView::setUiScale (float s)
{
    {
        const juce::ScopedLock sl (lock);
        uiScale = s;
    }

    layOutButtons();
    repaint();
}

void StageView::setCameraPreset (CameraPreset p, bool animate)
{
    preset = p;
    userMovedCamera = false;

    {
        const juce::ScopedLock sl (lock);
        const auto target = presetCamera (p, aspect());
        animate ? rig.glideTo (target) : rig.jumpTo (target);
    }

    layOutButtons();
}

void StageView::setOptions (const Options& o)
{
    depthMode = o.depth;
    depthSource = o.source;
    trails = o.trails && ! o.lowPower;

    {
        const juce::ScopedLock sl (lock);
        showFps = o.showFps;
        lowPowerFrame = o.lowPower;
    }

    if (lowPower != o.lowPower)
    {
        lowPower = o.lowPower;
        updateRendering();
    }

    layOutButtons();
}

void StageView::setMotion (float calmAmount)
{
    const juce::ScopedLock sl (lock);
    motionTau = history::motionTimeConstant (calmAmount);
}

void StageView::setPaused (bool shouldPause)
{
    paused = shouldPause;
    updateRendering();
}

void StageView::requestCapture (std::function<void (juce::Image)> callback)
{
    const juce::ScopedLock sl (lock);
    captureCallback = std::move (callback);
}

bool StageView::requestScreenshot (float factor, std::function<void (shot::GLPixels)> callback)
{
    if (failed.load() || ! contextReady.load() || paused || ! isShowing() || framesRendered.load() == 0)
        return false;

    {
        const juce::ScopedLock sl (lock);
        screenshotCallback = std::move (callback);
        screenshotFactor = juce::jlimit (1.0f, 4.0f, factor);
    }

    context.triggerRepaint();   // also in low-power mode: draw the frame now
    return true;
}

void StageView::flash()
{
    {
        const juce::ScopedLock sl (lock);
        flashStartMs = juce::Time::getMillisecondCounterHiRes();
    }

    if (context.isAttached())
        context.triggerRepaint();   // (low-power mode then carries on at 30 fps: enough for the fade)
}

//==============================================================================
void StageView::updateRendering()
{
    // Render continuously (up to the screen's refresh rate, normally 60 fps) only while visible.
    const bool run = isShowing() && ! paused && ! failed.load();
    context.setContinuousRepainting (run && ! lowPower);

    if (run && lowPower)
    {
        frameTimer.context = &context;

        if (! frameTimer.isTimerRunning())
            frameTimer.startTimerHz (30);
    }
    else
    {
        frameTimer.stopTimer();
    }

    if (run && showingSinceMs <= 0.0)
        showingSinceMs = juce::Time::getMillisecondCounterHiRes();
    else if (! run)
        showingSinceMs = 0.0;
}

void StageView::timerCallback()
{
    updateRendering();

    // OpenGL never started (no suitable driver): show the message instead of a black box.
    if (! failed.load() && ! contextReady.load() && showingSinceMs > 0.0
        && juce::Time::getMillisecondCounterHiRes() - showingSinceMs > openGLStartTimeoutMs)
    {
        {
            const juce::ScopedLock sl (lock);
            problem = "OpenGL 3.2 could not be started on this computer (graphics driver).";
        }

        failed.store (true);
        handleAsyncUpdate();
    }
}

void StageView::handleAsyncUpdate()
{
    // Called after OpenGL failed: stop it and paint the message with normal 2D drawing.
    if (failed.load() && context.isAttached())
        context.detach();

    repaint();
}

//==============================================================================
void StageView::resized()
{
    {
        const juce::ScopedLock sl (lock);
        width = (float) getWidth();
        height = (float) getHeight();

        if (! userMovedCamera)   // keep the preset framing the stage when the window's shape changes
            rig.jumpTo (presetCamera (preset, aspect()));
    }

    layOutButtons();
}

void StageView::layOutButtons()
{
    const juce::ScopedLock sl (lock);
    const float s = uiScale;
    const float h = 24.0f * s, gap = 4.0f * s, margin = 8.0f * s;
    const auto font = Theme::font (style.buttonPx * s, true);

    std::vector<OverlayButton> list;
    const auto add = [&] (int id, const juce::String& text, bool active)
    {
        OverlayButton b;
        b.id = id;
        b.text = text;
        b.active = active;
        b.hover = id == hoverButton;
        b.bounds = { 0.0f, margin, juce::GlyphArrangement::getStringWidth (font, text) + 18.0f * s, h };
        list.push_back (b);
    };

    add (buttonFront, "Front", ! userMovedCamera && preset == CameraPreset::front);
    add (buttonTop,   "Top",   ! userMovedCamera && preset == CameraPreset::top);
    add (buttonFree,  "Free 3D", userMovedCamera || preset == CameraPreset::free);
    add (buttonTrails, "Trails", trails);
    add (buttonDepth, depthMode == DepthMode::relative ? juce::String ("Relative dB")
                                                       : (depthSource == DepthSource::shortTermLufs ? "Absolute LUFS" : "Absolute dBFS"), false);
    add (buttonFps,   "fps", showFps);

    // Camera presets on the left, options on the right (wrapping to a second row if narrow).
    float x = margin;

    for (size_t i = 0; i < 3; ++i)
    {
        list[i].bounds.setX (x);
        x += list[i].bounds.getWidth() + gap;
    }

    const float leftEnd = x;
    float right = (float) getWidth() - margin;
    float y = margin;

    for (size_t i = list.size(); i-- > 3;)
    {
        right -= list[i].bounds.getWidth();

        if (right < leftEnd + gap)
        {
            right = (float) getWidth() - margin - list[i].bounds.getWidth();
            y += h + gap;
        }

        list[i].bounds.setPosition (right, y);
        right -= gap;
    }

    buttons = std::move (list);
}

int StageView::buttonAt (juce::Point<float> p) const
{
    const juce::ScopedLock sl (lock);

    for (const auto& b : buttons)
        if (b.bounds.contains (p))
            return b.id;

    return 0;
}

const StageTrack* StageView::pickTrack (juce::Point<float> p) const
{
    const juce::ScopedLock sl (lock);
    const auto ray = rayThroughPixel (rig.current(), p.x, p.y, (float) getWidth(), (float) getHeight());
    const StageTrack* best = nullptr;
    float bestT = 1.0e9f;

    for (const auto& t : shared.tracks)
    {
        // A little larger than the sphere, so small ones are easy to hit.
        const float hit = raySphere (ray, t.position, juce::jmax (t.radius * t.stretch, 0.25f));

        if (hit > 0.0f && hit < bestT)
        {
            bestT = hit;
            best = &t;
        }
    }

    return best;
}

const StageTrack* StageView::pickTarget (juce::Point<float> p) const
{
    const juce::ScopedLock sl (lock);
    const auto ray = rayThroughPixel (rig.current(), p.x, p.y, (float) getWidth(), (float) getHeight());
    const StageTrack* best = nullptr;
    float bestT = 1.0e9f;

    for (const auto& t : shared.tracks)
    {
        if (! t.hasTarget)
            continue;

        const float hit = raySphere (ray, t.targetPosition, juce::jmax (t.targetRadius * t.stretch, 0.3f));

        if (hit > 0.0f && hit < bestT)
        {
            bestT = hit;
            best = &t;
        }
    }

    return best;
}

bool StageView::getTargetScreenPosition (const TrackId& id, juce::Point<float>& p) const
{
    const juce::ScopedLock sl (lock);
    const float w = (float) getWidth(), h = (float) getHeight();
    const auto cam = rig.current();
    const auto viewProj = cam.projection (w / juce::jmax (1.0f, h)) * cam.view();

    for (const auto& t : shared.tracks)
        if (t.hasTarget && t.id == id)
        {
            const auto s = project (t.targetPosition, viewProj, w, h);
            p = { s.x, s.y };
            return s.visible;
        }

    return false;
}

bool StageView::getHoveredTrack (TrackId& id) const
{
    if (! hasHovered || ! isMouseOver())
        return false;

    id = hovered;
    return true;
}

void StageView::dragTargetTo (juce::Point<float> p)
{
    tools::Target target;
    bool found = false;

    {
        const juce::ScopedLock sl (lock);
        const auto ray = rayThroughPixel (rig.current(), p.x, p.y, (float) getWidth(), (float) getHeight());

        for (auto& t : shared.tracks)
        {
            if (! t.hasTarget || t.id != dragTargetId)
                continue;

            Vec3 hit;

            if (! rayPlaneY (ray, t.targetPosition.y, hit))
                return;

            const auto& g = shared.geometry;
            const float pan = std::round (xToPan (hit.x, g) * 100.0f) / 100.0f;   // whole pan points
            const float depth = zToLoudness (hit.z, shared.range, g);
            // The level change is the depth change (LUFS, RMS and peak all move with gain).
            float lufs = 0.0f;

            if (t.lufs > -99.0f && t.depthNoMono > -99.0f)
                lufs = t.lufs + (depth - t.depthNoMono);
            else
                lufs = shared.depthMode == DepthMode::relative ? depth + juce::jmax (-70.0f, shared.referenceLufs) : depth;

            target.pan = pan;
            target.lufs = std::round (lufs * 10.0f) / 10.0f;

            // Move the ghost now (the next update from the Master agrees with this).
            t.targetPosition.x = panToX (pan, g);
            t.targetPosition.z = hit.z;
            ++shared.serial;
            found = true;
        }
    }

    if (found && onTargetDragged)
        onTargetDragged (dragTargetId, target);
}

juce::String StageView::getTooltip()
{
    const auto p = getMouseXYRelative().toFloat();

    switch (buttonAt (p))
    {
        case buttonFront:  return "Front view (key 1): look at the stage like an audience. Left/right = pan, near/far = loudness.";
        case buttonTop:    return "Top view (key 2): look straight down - a flat map of pan against loudness, with exact numbers.";
        case buttonFree:   return "Free 3D view (key 3). Drag on the stage to turn it, use the mouse wheel to zoom.";
        case buttonTrails: return isLowPower() ? juce::String ("Trails are switched off while Low power is on (see Settings).")
                                               : juce::String ("Trails: each sphere leaves a fading line showing where it moved in the last 3 seconds.");
        case buttonDepth:  return "Relative: the loudest track is at the front (0 dB) and the others sit behind it by how much quieter "
                                  "they are. Absolute: front/back shows the real level. Click to switch.";
        case buttonFps:    return "Show how many frames per second the 3D view draws.";
        default: break;
    }

    if (failed.load())
        return {};

    if (const auto* t = pickTrack (p))
        return t->name + ": click to highlight it, double-click to zoom in on it, right-click (or press T) to set a target, "
                         "drag its target ghost to move the target.";

    return "The 3D stage. Drag to turn it, mouse wheel to zoom, Front / Top to go back to a preset view. Press ? for help.";
}

//==============================================================================
void StageView::mouseMove (const juce::MouseEvent& e)
{
    const int b = buttonAt (e.position);

    if (const auto* t = b == 0 ? pickTrack (e.position) : nullptr)
    {
        hasHovered = true;
        hovered = t->id;
    }
    else
    {
        hasHovered = false;
    }

    if (b == 0 && pickTarget (e.position) != nullptr)
    {
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        return;
    }

    if (b != hoverButton)
    {
        hoverButton = b;
        layOutButtons();
    }

    setMouseCursor (b != 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void StageView::mouseExit (const juce::MouseEvent&)
{
    hasHovered = false;

    if (hoverButton != 0)
    {
        hoverButton = 0;
        layOutButtons();
    }
}

void StageView::mouseDown (const juce::MouseEvent& e)
{
    pressedButton = buttonAt (e.position);
    lastDrag = e.position;
    dragged = false;
    draggingTarget = false;

    if (pressedButton != 0 || failed.load())
        return;

    if (e.mods.isPopupMenu())
    {
        const auto* t = pickTarget (e.position);

        if (t == nullptr)
            t = pickTrack (e.position);

        const TrackId id = t != nullptr ? t->id : TrackId {};

        if (onTrackMenu)
            onTrackMenu (t != nullptr ? &id : nullptr);

        dragged = true;   // no click / orbit for this press
        return;
    }

    if (const auto* t = pickTarget (e.position))
    {
        draggingTarget = true;
        dragTargetId = t->id;
    }
}

void StageView::mouseDrag (const juce::MouseEvent& e)
{
    if (pressedButton != 0 || failed.load() || e.mods.isPopupMenu())
        return;

    if (draggingTarget)
    {
        dragged = true;
        dragTargetTo (e.position);
        return;
    }

    if (! dragged && e.getDistanceFromDragStart() < 3)
        return;

    dragged = true;
    const auto delta = e.position - lastDrag;
    lastDrag = e.position;
    const float perPixel = 0.009f / juce::jmax (0.5f, uiScale);

    {
        const juce::ScopedLock sl (lock);
        rig.orbit (-delta.x * perPixel, delta.y * perPixel);
    }

    if (! userMovedCamera)
    {
        userMovedCamera = true;
        layOutButtons();

        if (onCameraPresetChosen)
            onCameraPresetChosen (CameraPreset::free);
    }
}

void StageView::mouseUp (const juce::MouseEvent& e)
{
    const bool wasDraggingTarget = draggingTarget;
    draggingTarget = false;

    if (dragged || failed.load() || e.mods.isPopupMenu())
        return;

    if (wasDraggingTarget)
        return;

    if (pressedButton != 0 && pressedButton == buttonAt (e.position))
    {
        switch (pressedButton)
        {
            case buttonFront: setCameraPreset (CameraPreset::front, true); if (onCameraPresetChosen) onCameraPresetChosen (CameraPreset::front); break;
            case buttonTop:   setCameraPreset (CameraPreset::top, true);   if (onCameraPresetChosen) onCameraPresetChosen (CameraPreset::top);   break;
            case buttonFree:  setCameraPreset (CameraPreset::free, true);  if (onCameraPresetChosen) onCameraPresetChosen (CameraPreset::free);  break;
            case buttonTrails: if (onTrailsToggled) onTrailsToggled(); break;
            case buttonDepth:  if (onDepthModeToggled) onDepthModeToggled(); break;
            case buttonFps:    if (onFpsToggled) onFpsToggled(); break;
            default: break;
        }

        return;
    }

    if (pressedButton == 0 && onTrackClicked && e.getNumberOfClicks() == 1)
    {
        const auto* t = pickTrack (e.position);
        onTrackClicked (t != nullptr ? &t->id : nullptr);
    }
}

void StageView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (buttonAt (e.position) != 0 || failed.load())
        return;

    // Focus: glide towards the sphere that was double-clicked.
    Vec3 focus;
    bool found = false;

    if (const auto* t = pickTrack (e.position))
    {
        focus = t->position;
        found = true;
    }

    if (! found)
        return;

    {
        const juce::ScopedLock sl (lock);
        auto target = rig.current();
        target.target = focus;
        target.distance = juce::jmin (target.distance * 0.6f, 7.0f);
        target.fovY = 0.72f;

        if (target.pitch > 1.2f)   // from the top view, tilt a little so the column is visible
            target.pitch = 0.6f;

        rig.glideTo (target);
    }

    userMovedCamera = true;
    layOutButtons();

    if (onCameraPresetChosen)
        onCameraPresetChosen (CameraPreset::free);
}

void StageView::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    if (failed.load())
        return;

    {
        const juce::ScopedLock sl (lock);
        rig.zoom (std::exp (-wheel.deltaY * 1.5f));
    }

    if (! userMovedCamera)
    {
        userMovedCamera = true;
        layOutButtons();

        if (onCameraPresetChosen)
            onCameraPresetChosen (CameraPreset::free);
    }
}

//==============================================================================
void StageView::paint (juce::Graphics& g)
{
    // Only seen when OpenGL isn't drawing (not available, or not started yet).
    g.fillAll (style.background);

    if (! failed.load())
        return;

    const float s = uiScale;
    auto area = getLocalBounds().toFloat().reduced (24.0f * s);
    g.setColour (Colours::accent2);
    g.setFont (Theme::font (17.0f * s, true));
    g.drawFittedText ("The 3D view can't start", area.removeFromTop (30.0f * s).toNearestInt(), juce::Justification::centred, 1);
    g.setColour (Colours::text);
    g.setFont (Theme::font (13.0f * s));
    g.drawFittedText (getOpenGLProblem() + "\n\nEverything else (the track list, loudness, targets) still works. "
                      "Updating the graphics driver usually fixes this.",
                      area.removeFromTop (110.0f * s).toNearestInt(), juce::Justification::centredTop, 6);
}

//==============================================================================
void StageView::newOpenGLContextCreated()
{
    juce::String error;

    if (simulateMissingOpenGL.load())
        error = "This computer's graphics driver offers OpenGL 1.1; the 3D view needs OpenGL 3.2 or newer. (simulated)";
    else if (renderer.create (context, error))
    {
        contextReady.store (true);
        return;
    }

    {
        const juce::ScopedLock sl (lock);
        problem = error;
    }

    failed.store (true);
    triggerAsyncUpdate();
}

void StageView::openGLContextClosing()
{
    renderer.release();
    contextReady.store (false);
}

void StageView::renderOpenGL()
{
    if (failed.load() || ! contextReady.load())
        return;

    const double nowMs = juce::Time::getMillisecondCounterHiRes();
    const float dt = lastFrameMs > 0.0 ? (float) juce::jlimit (0.0, 0.1, (nowMs - lastFrameMs) * 0.001) : 0.0f;
    lastFrameMs = nowMs;

    FrameInfo frame;
    float tau = 0.0f;
    std::function<void (juce::Image)> capture;
    std::function<void (shot::GLPixels)> screenshot;
    float factor = 1.0f;

    {
        const juce::ScopedLock sl (lock);

        if (drawn.serial != shared.serial)
            drawn = shared;

        rig.advance (dt);
        frame.camera = rig.current();
        frame.width = width;
        frame.height = height;
        frame.uiScale = uiScale;
        frame.buttons = buttons;

        if (showFps)
            frame.fpsText = fpsText;

        frame.lowPower = lowPowerFrame;
        tau = motionTau;

        capture = std::move (captureCallback);
        captureCallback = nullptr;
        screenshot = std::move (screenshotCallback);
        screenshotCallback = nullptr;
        factor = screenshotFactor;

        const double sinceFlash = nowMs - flashStartMs;
        if (sinceFlash >= 0.0 && sinceFlash < flashMs)
            frame.flashAlpha = 0.55f * (float) (1.0 - sinceFlash / flashMs);
    }

    frame.renderScale = (float) context.getRenderingScale();
    lastRendered = tau > 0.0f ? &calmed (dt, tau) : &drawn;
    renderer.render (context, *lastRendered, frame);

    // Frames per second (shown when "fps" is switched on).
    ++framesInWindow;

    if (nowMs - fpsWindowStartMs >= 500.0)
    {
        const double fps = framesInWindow * 1000.0 / juce::jmax (1.0, nowMs - fpsWindowStartMs);
        const auto text = juce::String (juce::roundToInt (fps)) + " fps";
        framesInWindow = 0;
        fpsWindowStartMs = nowMs;
        const juce::ScopedLock sl (lock);
        fpsText = text;
    }

    framesRendered.fetch_add (1);

    if (capture != nullptr)
    {
        const int w = juce::roundToInt (frame.width * frame.renderScale);
        const int h = juce::roundToInt (frame.height * frame.renderScale);
        std::vector<juce::uint8> pixels ((size_t) (w * h * 4));
        glPixelStorei (GL_PACK_ALIGNMENT, 1);
        glReadPixels (0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

        juce::Image image (juce::Image::ARGB, juce::jmax (1, w), juce::jmax (1, h), false);
        {
            const juce::Image::BitmapData bitmap (image, juce::Image::BitmapData::writeOnly);

            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                {
                    const auto* p = &pixels[(size_t) (((h - 1 - y) * w + x) * 4)];
                    bitmap.setPixelColour (x, y, juce::Colour (p[0], p[1], p[2], (juce::uint8) 255));
                }
        }

        juce::MessageManager::callAsync ([capture, image] { capture (image); });
    }

    if (screenshot != nullptr)
    {
        auto pixels = std::make_shared<shot::GLPixels> (readScreenshotPixels (frame, factor));
        juce::MessageManager::callAsync ([screenshot, pixels] { screenshot (std::move (*pixels)); });
    }
}

const StageSnapshot& StageView::calmed (float dt, float tau)
{
    // OpenGL thread. A copy of the latest snapshot whose spheres glide towards where the
    // numbers put them; everything drawn from a sphere's position (labels, target lines) follows.
    if (calmSerial != drawn.serial || calm.tracks.size() != drawn.tracks.size())
    {
        calm = drawn;
        calmSerial = drawn.serial;

        for (auto it = calmStates.begin(); it != calmStates.end();)
        {
            const bool present = std::any_of (drawn.tracks.begin(), drawn.tracks.end(), [&] (const StageTrack& t) { return t.id == it->first; });
            it = present ? std::next (it) : calmStates.erase (it);
        }
    }

    const float k = history::smoothingStep (dt, tau);

    for (size_t i = 0; i < calm.tracks.size() && i < drawn.tracks.size(); ++i)
    {
        const auto& target = drawn.tracks[i];
        auto& out = calm.tracks[i];
        auto [it, isNew] = calmStates.try_emplace (target.id);
        auto& st = it->second;

        if (isNew)
            st = { target.position, target.radius, target.stretch, target.columnHeight, target.peakHoldHeight };

        st.position = st.position + (target.position - st.position) * k;
        st.radius += (target.radius - st.radius) * k;
        st.stretch += (target.stretch - st.stretch) * k;
        st.column += (target.columnHeight - st.column) * k;
        st.peak += (target.peakHoldHeight - st.peak) * k;

        out.position = st.position;
        out.radius = st.radius;
        out.stretch = st.stretch;
        out.columnHeight = st.column;
        out.peakHoldHeight = st.peak;
    }

    for (auto& ghost : calm.ghosts)
        for (const auto& t : calm.tracks)
            if (t.id == ghost.id)
                ghost.currentPosition = t.position;

    return calm;
}

shot::GLPixels StageView::readScreenshotPixels (const FrameInfo& frame, float factor)
{
    // OpenGL thread. The frame was just drawn into the window's buffer: read it as is (1x),
    // or draw it once more into an offscreen buffer at a higher resolution (2x).
    const auto readBound = [] (int w, int h)
    {
        shot::GLPixels px;
        px.width = juce::jmax (1, w);
        px.height = juce::jmax (1, h);
        px.rgba.resize ((size_t) px.width * (size_t) px.height * 4);
        glPixelStorei (GL_PACK_ALIGNMENT, 1);
        glReadPixels (0, 0, px.width, px.height, GL_RGBA, GL_UNSIGNED_BYTE, px.rgba.data());
        return px;
    };

    const int w1 = juce::roundToInt (frame.width * frame.renderScale);
    const int h1 = juce::roundToInt (frame.height * frame.renderScale);

    if (factor > 1.01f)
    {
        FrameInfo big = frame;
        big.renderScale = frame.renderScale * factor;
        big.flashAlpha = 0.0f;
        const int w2 = juce::roundToInt (frame.width * big.renderScale);
        const int h2 = juce::roundToInt (frame.height * big.renderScale);

        GLint maxSize = 0, maxViewport[2] = { 0, 0 };
        glGetIntegerv (GL_MAX_TEXTURE_SIZE, &maxSize);
        glGetIntegerv (GL_MAX_VIEWPORT_DIMS, maxViewport);
        const int limit = juce::jmin ((int) maxSize, (int) maxViewport[0], (int) maxViewport[1]);

        if (w2 > 0 && h2 > 0 && w2 <= limit && h2 <= limit)
        {
            juce::OpenGLFrameBuffer offscreen;

            if (offscreen.initialise (context, w2, h2))
            {
                offscreen.makeCurrentRenderingTarget();
                big.targetFrameBuffer = offscreen.getFrameBufferID();
                renderer.render (context, lastRendered != nullptr ? *lastRendered : drawn, big);
                offscreen.makeCurrentRenderingTarget();   // the 2D text pass may have changed the binding
                auto px = readBound (w2, h2);
                offscreen.releaseAsRenderingTarget();
                return px;
            }
        }
        // Too big for this graphics card: fall back to the window's own resolution.
    }

    return readBound (w1, h1);
}
}
