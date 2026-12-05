#include "StageRenderer.h"
#include "Shared/Theme.h"
#include "Shared/Format.h"

using namespace juce::gl;

namespace stu::stage
{
namespace
{
    //==========================================================================
    // Shaders (GLSL 1.50 = OpenGL 3.2 core). Every shape is a rectangle ("quad");
    // the vertex shader turns it to face the camera, stand upright, or lie on the
    // floor, and the fragment shader draws the shape inside it.
    const char* vertexShader = R"(
        #version 150
        in vec2 corner;      // -1..+1 corner of the quad
        in vec3 centre;      // where the quad is (stage units)
        in vec2 halfSize;    // half width / height (stage units)
        in vec4 colour;      // straight (not premultiplied) colour + opacity
        in vec3 info;        // x = shape kind, y = orientation, z = extra parameter

        uniform mat4 viewProj;
        uniform vec3 camRight, camUp, camRightFlat;

        out vec2 uv;
        out vec4 vColour;
        out vec3 vInfo;

        void main()
        {
            vec3 right = camRight, up = camUp;            // 0: faces the camera
            if (info.y > 0.5 && info.y < 1.5) { right = camRightFlat; up = vec3 (0.0, 1.0, 0.0); }   // 1: upright
            if (info.y > 1.5)                 { right = vec3 (1.0, 0.0, 0.0); up = vec3 (0.0, 0.0, -1.0); } // 2: on the floor

            vec3 p = centre + right * (corner.x * halfSize.x) + up * (corner.y * halfSize.y);
            gl_Position = viewProj * vec4 (p, 1.0);
            uv = corner;
            vColour = colour;
            vInfo = info;
        }
    )";

    const char* fragmentShader = R"(
        #version 150
        in vec2 uv;
        in vec4 vColour;
        in vec3 vInfo;
        out vec4 fragColour;

        uniform float specular;
        uniform float gridGlow;

        // Output is premultiplied: rgb already multiplied by opacity. An alpha lower
        // than the opacity makes the shape partly "add light" (a glow).
        vec4 shade (vec3 rgb, float amount, float cover) { return vec4 (rgb * amount, cover); }

        // A thin line across one coordinate; `widthPx` is its core width in pixels.
        vec4 line (float across, float along, float widthPx)
        {
            float pxPerUnit = 1.0 / max (fwidth (across), 1.0e-5);
            float d = abs (across) * pxPerUnit;
            float core = 1.0 - smoothstep (widthPx * 0.5 - 0.5, widthPx * 0.5 + 0.5, d);
            float halo = gridGlow * exp (-d / max (2.0, widthPx * 3.0));
            float ends = 1.0 - smoothstep (0.92, 1.0, abs (along));
            float a = max (core, halo) * ends * vColour.a;
            return shade (vColour.rgb, a, core * ends * vColour.a);
        }

        void main()
        {
            int kind = int (vInfo.x + 0.5);
            float param = vInfo.z;
            float r2 = dot (uv, uv);
            float r = sqrt (r2);

            if (kind == 0) { fragColour = line (uv.y, uv.x, param); return; }
            if (kind == 1) { fragColour = line (uv.x, uv.y, param); return; }

            if (kind == 2 || kind == 3)   // sphere (solid, or wireframe for buses)
            {
                float aa = max (fwidth (r), 1.0e-4);
                float edge = 1.0 - smoothstep (1.0 - aa * 1.5, 1.0, r);
                if (edge <= 0.0) discard;

                vec3 n = vec3 (uv, sqrt (max (0.0, 1.0 - r2)));
                vec3 L = normalize (vec3 (-0.45, 0.65, 0.65));
                float diff = max (dot (n, L), 0.0);
                float spec = pow (max (dot (reflect (-L, n), vec3 (0.0, 0.0, 1.0)), 0.0), 28.0) * specular;
                float rim = pow (1.0 - n.z, 2.0);
                vec3 rgb = vColour.rgb * (0.30 + 0.80 * diff) + vec3 (spec) + vColour.rgb * rim * 0.7;

                if (kind == 2)
                {
                    float a = edge * vColour.a;
                    fragColour = vec4 (rgb * a, a);
                    return;
                }

                // Wireframe: latitude / longitude lines plus the outline.
                float lat = asin (clamp (n.y, -1.0, 1.0)) / 3.14159 * param;
                float lon = atan (n.x, n.z) / 3.14159 * param;
                float dLat = abs (fract (lat + 0.5) - 0.5) / max (fwidth (lat), 1.0e-4);
                float dLon = abs (fract (lon + 0.5) - 0.5) / max (fwidth (lon), 1.0e-4);
                float wire = 1.0 - smoothstep (0.6, 1.6, min (dLat, dLon));
                float outline = 1.0 - smoothstep (aa * 2.0, aa * 3.5, 1.0 - r);
                float a = edge * vColour.a * (0.10 + 0.90 * max (wire, outline));
                fragColour = vec4 (rgb * a, a);
                return;
            }

            if (kind == 4)   // soft glow (adds light)
            {
                float g = pow (max (0.0, 1.0 - r), 2.4) * vColour.a;
                fragColour = shade (vColour.rgb, g, 0.0);
                return;
            }

            if (kind == 5)   // ring (clip warning / highlight)
            {
                float pxPerUnit = 1.0 / max (fwidth (r), 1.0e-5);
                float d = abs (r - 0.82) * pxPerUnit;
                float core = 1.0 - smoothstep (param * 0.5 - 0.6, param * 0.5 + 0.6, d);
                float halo = 0.45 * exp (-d / max (2.0, param * 2.5));
                float a = max (core, halo) * vColour.a;
                fragColour = shade (vColour.rgb, a, core * vColour.a);
                return;
            }

            if (kind == 6)   // level column: bright core, glow around it, brighter at the top
            {
                float aa = max (fwidth (uv.x), 1.0e-4);
                float d = abs (uv.x);
                float core = 1.0 - smoothstep (param - aa, param + aa, d);
                float halo = exp (-d / max (param * 1.4, 1.0e-3)) * 0.55;
                float grad = 0.45 + 0.55 * (uv.y * 0.5 + 0.5);
                float a = max (core * 0.95, halo) * grad * vColour.a;
                fragColour = shade (mix (vColour.rgb, vec3 (1.0), core * 0.25), a, core * grad * vColour.a);
                return;
            }

            if (kind == 7)   // peak-hold mark
            {
                float a = (1.0 - smoothstep (0.75, 1.0, abs (uv.x))) * (1.0 - smoothstep (0.35, 1.0, abs (uv.y))) * vColour.a;
                fragColour = vec4 (mix (vColour.rgb, vec3 (1.0), 0.5) * a, a);
                return;
            }

            if (kind == 8)   // trail dot
            {
                float g = pow (max (0.0, 1.0 - r), 1.6) * vColour.a;
                fragColour = shade (vColour.rgb, g, g * 0.3);
                return;
            }

            // kind 9: floor glow
            float f = 1.0 - smoothstep (0.35, 1.0, length (uv * vec2 (0.85, 1.0)));
            fragColour = shade (vColour.rgb, f * vColour.a, f * vColour.a);
        }
    )";

    constexpr int floatsPerVertex = 14;

    float luminanceSafe (juce::Colour c) { return c.getPerceivedBrightness(); }
}

//==============================================================================
bool StageRenderer::create (juce::OpenGLContext& context, juce::String& error)
{
    // Needs OpenGL 3.2 or newer.
    const auto* versionText = reinterpret_cast<const char*> (glGetString (GL_VERSION));
    const juce::String version (versionText != nullptr ? versionText : "");
    const auto parts = juce::StringArray::fromTokens (version.upToFirstOccurrenceOf (" ", false, false), ".", "");
    const int major = parts[0].getIntValue(), minor = parts[1].getIntValue();

    if (major < 3 || (major == 3 && minor < 2))
    {
        error = "This computer's graphics driver offers OpenGL " + (version.isEmpty() ? juce::String ("(unknown)") : version)
              + "; the 3D view needs OpenGL 3.2 or newer.";
        return false;
    }

    program = std::make_unique<juce::OpenGLShaderProgram> (context);

    if (! program->addVertexShader (vertexShader) || ! program->addFragmentShader (fragmentShader) || ! program->link())
    {
        error = "The 3D view's shaders could not be compiled: " + program->getLastError().substring (0, 300);
        program.reset();
        return false;
    }

    glGenVertexArrays (1, &vao);
    glGenBuffers (1, &vbo);
    glBindVertexArray (vao);
    glBindBuffer (GL_ARRAY_BUFFER, vbo);

    const auto attribute = [this] (const char* name, int size, int offset)
    {
        const auto location = glGetAttribLocation (program->getProgramID(), name);

        if (location >= 0)
        {
            glEnableVertexAttribArray ((GLuint) location);
            glVertexAttribPointer ((GLuint) location, size, GL_FLOAT, GL_FALSE, floatsPerVertex * (GLsizei) sizeof (float),
                                   reinterpret_cast<const void*> ((size_t) offset * sizeof (float)));
        }
    };

    attribute ("corner",   2, 0);
    attribute ("centre",   3, 2);
    attribute ("halfSize", 2, 5);
    attribute ("colour",   4, 7);
    attribute ("info",     3, 11);

    glBindVertexArray (0);
    glBindBuffer (GL_ARRAY_BUFFER, 0);

    vertices.reserve (60000);
    return true;
}

void StageRenderer::release()
{
    if (vbo != 0)  glDeleteBuffers (1, &vbo);
    if (vao != 0)  glDeleteVertexArrays (1, &vao);
    vbo = vao = 0;
    program.reset();
}

//==============================================================================
void StageRenderer::addQuad (Vec3 c, float halfW, float halfH, juce::Colour colour, float alpha,
                             Kind kind, Axis axis, float param)
{
    static constexpr float corners[6][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } };
    const float r = colour.getFloatRed(), g = colour.getFloatGreen(), b = colour.getFloatBlue();
    const float a = colour.getFloatAlpha() * alpha;

    for (const auto& k : corners)
    {
        const float v[floatsPerVertex] = { k[0], k[1], c.x, c.y, c.z, halfW, halfH, r, g, b, a,
                                           (float) kind, (float) axis, param };
        vertices.insert (vertices.end(), std::begin (v), std::end (v));
    }
}

void StageRenderer::addDots (Vec3 from, Vec3 to, juce::Colour colour, float alpha, float size, float spacing)
{
    const auto d = to - from;
    const float len = d.length();
    const int n = juce::jlimit (1, 400, (int) (len / spacing));

    for (int i = 0; i <= n; ++i)
        addQuad (from + d * ((float) i / (float) n), size, size, colour, alpha, dot, facing);
}

void StageRenderer::buildScene (const StageSnapshot& snap, const FrameInfo& frame)
{
    vertices.clear();
    lowPower = frame.lowPower;
    const auto& g = snap.geometry;
    const float linePx = style.gridLinePx * pixelScale;

    // Floor glow and grid.
    addQuad ({ 0.0f, -0.001f, 0.0f }, g.halfWidth * 1.25f, g.halfDepth * 1.25f, style.floorTint, 0.9f, floorFill, onFloor);

    const float lineHalf = 0.35f;   // quad half-thickness; the shader draws the thin line inside it
    const float depthLen = g.halfDepth, widthLen = g.halfWidth;

    // Pan lines (front to back): L100 .. R100. Top view: every 10%, otherwise every 25%.
    const int panStep = topView ? 10 : 25;

    for (int p = -100; p <= 100; p += panStep)
    {
        const bool major = p % 50 == 0;
        const float alpha = p == 0 ? style.gridMajorAlpha : (major ? style.gridAlpha * 1.3f : style.gridAlpha * 0.6f);
        addQuad ({ panToX ((float) p / 100.0f, g), 0.0f, 0.0f }, lineHalf, depthLen, style.grid, alpha,
                 lineAcrossX, onFloor, linePx * (p == 0 ? 1.4f : 1.0f));
    }

    // Depth lines: every 6 dB (every 3 dB in the top view).
    for (const float v : depthLines (snap.range, topView ? 3.0f : depthLineStepDb))
    {
        const bool major = std::fmod (std::abs (v), 6.0f) < 0.01f;
        const bool front = std::abs (v - snap.range.frontDb) < 0.01f;
        addQuad ({ 0.0f, 0.0f, loudnessToZ (v, snap.range, g) }, widthLen, lineHalf, style.grid,
                 front ? style.gridMajorAlpha : (major ? style.gridAlpha : style.gridAlpha * 0.55f),
                 lineAcrossY, onFloor, linePx * (front ? 1.4f : 1.0f));
    }

    // Pan crowding: an orange glow on the floor under the crowded spot.
    for (const auto& c : snap.crowds)
        addQuad ({ c.x, 0.002f, c.z }, c.halfWidth, c.halfDepth, style.crowd, style.crowdAlpha, floorFill, onFloor);

    // Snapshot overlay: thin outlines where the tracks were, joined to where they are now.
    for (const auto& gh : snap.ghosts)
    {
        const auto colour = gh.colourARGB != 0 ? juce::Colour (gh.colourARGB).withAlpha (1.0f) : style.fallbackTrack;

        if (gh.hasCurrent && (gh.currentPosition - gh.position).length() > 0.2f)
            addDots (gh.position, gh.currentPosition, colour, style.snapshotGhostAlpha * 0.5f, style.targetDotSize * 0.7f,
                     style.targetDotSpacing * 1.4f);

        addQuad (gh.position, gh.radius * gh.stretch * 1.22f, gh.radius * 1.22f, colour, style.snapshotGhostAlpha, ring, facing,
                 style.snapshotRingPx * pixelScale);
    }

    // Tracks, drawn back to front so see-through parts blend correctly.
    order.resize (snap.tracks.size());
    for (size_t i = 0; i < order.size(); ++i)
        order[i] = (int) i;

    std::sort (order.begin(), order.end(), [&] (int a, int b)
    {
        return (snap.tracks[(size_t) a].position - eye).dot (forward) > (snap.tracks[(size_t) b].position - eye).dot (forward);
    });

    for (const int index : order)
    {
        const auto& t = snap.tracks[(size_t) index];
        auto colour = t.colourARGB != 0 ? juce::Colour (t.colourARGB).withAlpha (1.0f) : style.fallbackTrack;

        // Very dark track colours would vanish on the dark background.
        if (luminanceSafe (colour) < 0.25f)
            colour = colour.interpolatedWith (juce::Colours::white, 0.35f);

        float alpha = 1.0f;

        if (t.inactive) { colour = style.inactive; alpha = style.inactiveAlpha; }
        if (t.dimmed)   alpha *= style.dimmedAlpha;

        // Trail (oldest first, fading out).
        for (const auto& p : t.trail)
        {
            const float fade = 1.0f - p.ageSeconds / StageModel::trailSeconds;
            addQuad (p.position, style.trailDotSize, style.trailDotSize, colour, style.trailAlpha * fade * fade * alpha, dot, facing);
        }

        // Level column from the floor up to the sphere, and the peak-hold mark.
        const Vec3 base { t.position.x, 0.0f, t.position.z };

        if (t.columnHeight > 0.001f)
            addQuad (base + Vec3 { 0.0f, t.columnHeight * 0.5f, 0.0f }, style.columnGlowHalfWidth, t.columnHeight * 0.5f,
                     colour, style.columnAlpha * alpha, column, upright, style.columnHalfWidth / style.columnGlowHalfWidth);

        if (t.peakHoldHeight > 0.001f)
            addQuad (base + Vec3 { 0.0f, t.peakHoldHeight, 0.0f }, style.peakMarkHalfWidth, style.peakMarkHalfHeight,
                     colour, alpha, mark, upright);

        // Glow, sphere, rings.
        const float rx = t.radius * t.stretch, ry = t.radius;
        if (! lowPower)
            addQuad (t.position, rx * style.sphereGlowSize, ry * style.sphereGlowSize, colour,
                     style.sphereGlowStrength * alpha * (t.highlighted ? 1.6f : 1.0f), glow, facing);
        addQuad (t.position, rx, ry, colour, alpha, t.bus ? wireSphere : sphere, facing, style.busWireLines);

        if (t.highlighted)
            addQuad (t.position, rx * 1.35f, ry * 1.35f, style.highlight, 0.9f, ring, facing, 1.6f * pixelScale);

        if (t.clipRing > 0.0f)
            addQuad (t.position, rx * style.clipRingSize, ry * style.clipRingSize, style.clip, t.clipRing, ring, facing,
                     3.0f * pixelScale);

        // Mono fold: orange / red ring around tracks that lose a lot in mono.
        if (snap.monoFold && t.monoValid && t.monoSeverity > 0)
            addQuad (t.position, rx * 1.3f, ry * 1.3f, t.monoSeverity > 1 ? style.monoBad : style.monoWarn, 0.85f * alpha,
                     ring, facing, 2.0f * pixelScale);

        // Target: a see-through ghost where the track should be, and a dotted line to it.
        if (t.hasTarget)
        {
            const auto lineColour = t.targetOk ? style.targetOk : style.targetAway;
            const float gr = t.targetRadius;

            if ((t.targetPosition - t.position).length() > 0.05f)
                addDots (t.position, t.targetPosition, lineColour, 0.9f, style.targetDotSize, style.targetDotSpacing);

            if (! lowPower)
                addQuad (t.targetPosition, gr * t.stretch * 1.6f, gr * 1.6f, colour, style.targetGhostAlpha * 0.5f, glow, facing);
            addQuad (t.targetPosition, gr * t.stretch, gr, colour, style.targetGhostAlpha, wireSphere, facing, style.busWireLines);
            addQuad (t.targetPosition, gr * t.stretch * 1.2f, gr * 1.2f, lineColour, 0.9f, ring, facing, 1.6f * pixelScale);

            if (t.targetOk)
                addQuad (t.position, rx * 1.45f, ry * 1.45f, style.targetOk, 0.9f, ring, facing, 2.0f * pixelScale);
        }
    }

    juce::ignoreUnused (frame);
}

//==============================================================================
void StageRenderer::render (juce::OpenGLContext& context, const StageSnapshot& snap, const FrameInfo& frame)
{
    const int fbW = juce::roundToInt (frame.width * frame.renderScale);
    const int fbH = juce::roundToInt (frame.height * frame.renderScale);

    if (fbW <= 0 || fbH <= 0 || program == nullptr)
        return;

    pixelScale = frame.uiScale * frame.renderScale;
    topView = frame.camera.pitch > 1.2f;

    const auto view = frame.camera.view();
    viewProj = frame.camera.projection ((float) fbW / (float) fbH) * view;
    eye = frame.camera.eye();
    forward = (frame.camera.target - eye).normalised();

    const Vec3 right { view.at (0, 0), view.at (0, 1), view.at (0, 2) };
    const Vec3 up    { view.at (1, 0), view.at (1, 1), view.at (1, 2) };
    Vec3 rightFlat = Vec3 { right.x, 0.0f, right.z }.normalised();

    if (rightFlat.length() < 0.5f)
        rightFlat = { 1.0f, 0.0f, 0.0f };

    glViewport (0, 0, fbW, fbH);
    const auto bg = style.background;
    glClearColor (bg.getFloatRed(), bg.getFloatGreen(), bg.getFloatBlue(), 1.0f);
    glClear (GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

    buildScene (snap, frame);

    glDisable (GL_DEPTH_TEST);
    glDisable (GL_CULL_FACE);
    glEnable (GL_BLEND);
    glBlendFunc (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);   // premultiplied alpha (also allows additive glow)

    program->use();
    glUniformMatrix4fv (glGetUniformLocation (program->getProgramID(), "viewProj"), 1, GL_FALSE, viewProj.m.data());
    glUniform3f (glGetUniformLocation (program->getProgramID(), "camRight"), right.x, right.y, right.z);
    glUniform3f (glGetUniformLocation (program->getProgramID(), "camUp"), up.x, up.y, up.z);
    glUniform3f (glGetUniformLocation (program->getProgramID(), "camRightFlat"), rightFlat.x, rightFlat.y, rightFlat.z);
    glUniform1f (glGetUniformLocation (program->getProgramID(), "specular"), style.sphereSpecular);
    glUniform1f (glGetUniformLocation (program->getProgramID(), "gridGlow"), frame.lowPower ? 0.0f : style.gridGlow);

    glBindVertexArray (vao);
    glBindBuffer (GL_ARRAY_BUFFER, vbo);
    glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (vertices.size() * sizeof (float)), vertices.data(), GL_STREAM_DRAW);
    glDrawArrays (GL_TRIANGLES, 0, (GLsizei) (vertices.size() / floatsPerVertex));
    glBindVertexArray (0);
    glBindBuffer (GL_ARRAY_BUFFER, 0);
    glUseProgram (0);

    drawLabels (context, snap, frame);
}

//==============================================================================
void StageRenderer::drawLabels (juce::OpenGLContext& context, const StageSnapshot& snap, const FrameInfo& frame)
{
    const int fbW = juce::roundToInt (frame.width * frame.renderScale);
    const int fbH = juce::roundToInt (frame.height * frame.renderScale);
    std::unique_ptr<juce::LowLevelGraphicsContext> glGraphics (frame.targetFrameBuffer != 0
                                                                   ? juce::createOpenGLGraphicsContext (context, frame.targetFrameBuffer, fbW, fbH)
                                                                   : juce::createOpenGLGraphicsContext (context, fbW, fbH));

    if (glGraphics == nullptr)
        return;

    juce::Graphics g (*glGraphics);
    g.addTransform (juce::AffineTransform::scale (frame.renderScale));

    const float W = frame.width, H = frame.height, s = frame.uiScale;
    const auto& geo = snap.geometry;
    const auto viewProjLogical = viewProj;   // same projection; project() maps into W x H
    const auto toScreen = [&] (Vec3 p) { return project (p, viewProjLogical, W, H); };

    boxes.clear();

    // Overlay buttons can't be covered.
    for (const auto& b : frame.buttons)
    {
        LabelBox box;
        box.x = b.bounds.getX(); box.y = b.bounds.getY(); box.w = b.bounds.getWidth(); box.h = b.bounds.getHeight();
        box.priority = 1000000; box.fixed = true;
        boxes.push_back (box);
    }

    // Tool tags (HOLD, MONO FOLD, the compared snapshot) under the buttons, top left.
    struct Tag { juce::String text; juce::Colour colour; juce::Rectangle<float> bounds; bool big = false; };
    std::vector<Tag> tags;
    const auto tagFont = Theme::font (11.5f * s, true);
    {
        float buttonsBottom = 8.0f * s;
        float leftButtonsBottom = 8.0f * s;

        for (const auto& b : frame.buttons)
        {
            buttonsBottom = juce::jmax (buttonsBottom, b.bounds.getBottom());

            if (b.bounds.getX() < W * 0.4f)
                leftButtonsBottom = juce::jmax (leftButtonsBottom, b.bounds.getBottom());
        }

        juce::ignoreUnused (buttonsBottom);
        float x = 8.0f * s;
        const float y = leftButtonsBottom + 6.0f * s, h = 20.0f * s;

        const auto addTag = [&] (const juce::String& text, juce::Colour colour)
        {
            const float w = juce::GlyphArrangement::getStringWidth (tagFont, text) + 16.0f * s;
            tags.push_back ({ text, colour, { x, y, w, h } });
            x += w + 5.0f * s;
        };

        // Paused / replaying: a big filled badge, first (it must not be missed).
        if (snap.replayBadge.isNotEmpty())
        {
            const auto font = Theme::font (14.0f * s, true);
            const float bh = 26.0f * s;
            const float w = juce::jmin (W - 16.0f * s, juce::GlyphArrangement::getStringWidth (font, snap.replayBadge) + 22.0f * s);
            tags.push_back ({ snap.replayBadge, style.replayBadge, { x, y, w, bh }, true });
            x += w + 5.0f * s;
        }

        if (snap.holdTag.isNotEmpty())       addTag (snap.holdTag, style.holdTag);
        if (snap.monoFold)                   addTag ("MONO FOLD", style.monoWarn);
        if (snap.overlayName.isNotEmpty())   addTag ("Comparing: " + snap.overlayName, juce::Colours::white.withAlpha (0.85f));
    }

    // Left / right weight of the mix, bottom left.
    juce::Rectangle<float> weightArea;

    if (snap.leftWeight >= 0.0f && W > 300.0f * s)
        weightArea = { 8.0f * s, H - 30.0f * s, juce::jmin (230.0f * s, W * 0.4f), 22.0f * s };

    for (const auto& tag : tags)
    {
        LabelBox box;
        box.x = tag.bounds.getX(); box.y = tag.bounds.getY(); box.w = tag.bounds.getWidth(); box.h = tag.bounds.getHeight();
        box.priority = 1000000; box.fixed = true;
        boxes.push_back (box);
    }

    if (! weightArea.isEmpty())
    {
        LabelBox box;
        box.x = weightArea.getX(); box.y = weightArea.getY(); box.w = weightArea.getWidth(); box.h = weightArea.getHeight();
        box.priority = 1000000; box.fixed = true;
        boxes.push_back (box);
    }

    const size_t firstAxis = boxes.size();

    // Axis labels: pan along the front edge, loudness along the left edge.
    struct AxisText { juce::String text; float x, y; };
    std::vector<AxisText> axisTexts;
    const auto axisFont = Theme::font (style.axisLabelPx * s, true);
    const float axisH = style.axisLabelPx * s * 1.25f;

    const auto addAxis = [&] (const juce::String& text, Vec3 at, int priority)
    {
        const auto p = toScreen (at);

        if (! p.visible)
            return;

        const float w = juce::GlyphArrangement::getStringWidth (axisFont, text) + 6.0f * s;
        LabelBox box;
        box.w = w; box.h = axisH;
        box.x = juce::jlimit (2.0f, juce::jmax (2.0f, W - w - 2.0f), p.x - w * 0.5f);
        box.y = p.y - axisH * 0.5f;
        box.priority = priority; box.fixed = true;
        boxes.push_back (box);
        axisTexts.push_back ({ text, box.x + w * 0.5f, p.y });
    };

    const float frontZ = geo.halfDepth + 0.45f;

    for (int p = -100; p <= 100; p += topView ? 20 : 50)
        addAxis (format::pan ((float) p / 100.0f).removeCharacters (" "), { panToX ((float) p / 100.0f, geo), 0.0f, frontZ },
                 900000 - std::abs (p));

    const bool relative = snap.depthMode == DepthMode::relative;

    for (const float v : depthLines (snap.range, topView ? 3.0f : depthLineStepDb))
        addAxis (juce::String (juce::roundToInt (v)) + (relative ? " dB" : (snap.depthSource == DepthSource::shortTermLufs ? " LUFS" : " dBFS")),
                 { -geo.halfWidth - 0.75f, 0.0f, loudnessToZ (v, snap.range, geo) }, 800000);

    const size_t firstTrack = boxes.size();

    // Track labels.
    const auto nameFont = Theme::font (style.labelNamePx * s, true);
    const auto numberFont = Theme::font (style.labelNumbersPx * s);
    const float pad = 4.0f * s;
    std::vector<juce::String> line2, line3, monoLines;

    for (const auto& t : snap.tracks)
    {
        juce::String numbers = format::loudness (t.lufs) + " LUFS   pk " + format::decibels (t.peakHoldDb)
                             + "   " + format::pan (t.pan);
        juce::String extra;

        if (topView)   // the precision view: exact numbers
            extra = (relative ? juce::String (t.depthValue <= -99.0f ? juce::String ("-inf") : juce::String (t.depthValue, 1)) + " dB rel   "
                              : juce::String())
                  + "width " + format::percent (t.width) + "%   pan " + juce::String (t.pan * 100.0f, 1);

        juce::String mono;

        if (snap.monoFold && t.monoValid)
            mono = (t.monoLossDb > -0.05f ? juce::String ("no loss in mono")
                                          : juce::String (t.monoLossDb, 1) + " dB in mono")
                 + (t.phaseProblem ? "  (phase!)" : "");

        const float w = juce::jmax (juce::jmax (juce::GlyphArrangement::getStringWidth (nameFont, t.name),
                                                juce::GlyphArrangement::getStringWidth (numberFont, numbers)),
                                    juce::jmax (extra.isEmpty() ? 0.0f : juce::GlyphArrangement::getStringWidth (numberFont, extra),
                                                mono.isEmpty() ? 0.0f : juce::GlyphArrangement::getStringWidth (numberFont, mono)))
                        + 2.0f * pad + 3.0f * s;
        const float h = nameFont.getHeight()
                      + numberFont.getHeight() * (1.0f + (extra.isEmpty() ? 0.0f : 1.0f) + (mono.isEmpty() ? 0.0f : 1.0f))
                      + 2.0f * pad;

        const auto anchor = toScreen (t.position + Vec3 { 0.0f, t.radius * 1.1f, 0.0f });
        LabelBox box;
        box.w = w; box.h = h;
        box.x = juce::jlimit (0.0f, juce::jmax (0.0f, W - w), anchor.x - w * 0.5f);
        box.y = anchor.y - h - 6.0f * s;
        box.priority = (t.highlighted ? 500000 : 0) + (t.inactive || t.dimmed ? 0 : 100000)
                     + juce::roundToInt ((t.position.z + geo.halfDepth) * 1000.0f);

        if (! anchor.visible)
            box.w = 0;

        boxes.push_back (box);
        line2.push_back (numbers);
        line3.push_back (extra);
        monoLines.push_back (mono);
    }

    // Target labels (the change needed), halfway along the dotted line.
    const size_t firstTarget = boxes.size();
    std::vector<size_t> targetTrack;
    const auto targetFont = Theme::font (11.5f * s, true);

    for (size_t i = 0; i < snap.tracks.size(); ++i)
    {
        const auto& t = snap.tracks[i];

        if (! t.hasTarget)
            continue;

        const auto mid = toScreen ((t.position + t.targetPosition) * 0.5f);
        LabelBox box;
        box.w = juce::GlyphArrangement::getStringWidth (targetFont, t.targetText) + 12.0f * s;
        box.h = 18.0f * s;
        box.x = juce::jlimit (0.0f, juce::jmax (0.0f, W - box.w), mid.x - box.w * 0.5f);
        box.y = mid.y - box.h * 0.5f;
        box.priority = 450000 + (t.highlighted ? 100000 : 0);

        if (! mid.visible)
            box.w = 0;

        boxes.push_back (box);
        targetTrack.push_back (i);
    }

    // Crowding notes, in front of each orange glow.
    const size_t firstCrowd = boxes.size();

    for (const auto& c : snap.crowds)
    {
        const auto at = toScreen ({ c.x, 0.0f, c.z + c.halfDepth });
        LabelBox box;
        box.w = juce::GlyphArrangement::getStringWidth (targetFont, c.text) + 12.0f * s;
        box.h = 18.0f * s;
        box.x = juce::jlimit (0.0f, juce::jmax (0.0f, W - box.w), at.x - box.w * 0.5f);
        box.y = at.y + 2.0f * s;
        box.priority = 420000;

        if (! at.visible)
            box.w = 0;

        boxes.push_back (box);
    }

    placeLabels (boxes, W, H, 140.0f * s);

    // Axis labels.
    g.setFont (axisFont);

    for (size_t i = 0; i < axisTexts.size(); ++i)
    {
        if (! boxes[firstAxis + i].shown)
            continue;

        g.setColour (style.axisText.withAlpha (0.85f));
        g.drawText (axisTexts[i].text, juce::Rectangle<float> (boxes[firstAxis + i].x, boxes[firstAxis + i].y,
                                                              boxes[firstAxis + i].w, boxes[firstAxis + i].h),
                    juce::Justification::centred, false);
    }

    // Track labels: box, colour bar, name, numbers; a leader line when moved.
    for (size_t i = 0; i < snap.tracks.size(); ++i)
    {
        const auto& box = boxes[firstTrack + i];

        if (! box.shown)
            continue;

        const auto& t = snap.tracks[i];
        const float alpha = t.inactive ? 0.55f : (t.dimmed ? 0.35f : 1.0f);
        const juce::Rectangle<float> r (box.x, box.placedY, box.w, box.h);
        const auto colour = t.colourARGB != 0 ? juce::Colour (t.colourARGB).withAlpha (1.0f) : style.fallbackTrack;

        if (std::abs (box.placedY - box.y) > 1.0f)
        {
            const auto anchor = toScreen (t.position + Vec3 { 0.0f, t.radius * 1.1f, 0.0f });
            g.setColour (style.labelDim.withAlpha (0.5f * alpha));
            g.drawLine (anchor.x, anchor.y, r.getCentreX(), box.placedY > anchor.y ? r.getY() : r.getBottom(), juce::jmax (1.0f, s));
        }

        g.setColour (style.labelBack.withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (r, 4.0f * s);
        g.setColour ((t.inactive ? style.inactive : colour).withAlpha (alpha));
        g.fillRoundedRectangle (r.withWidth (3.0f * s), 1.5f * s);

        if (t.highlighted)
        {
            g.setColour (style.highlight.withAlpha (0.8f));
            g.drawRoundedRectangle (r, 4.0f * s, juce::jmax (1.0f, s));
        }

        auto text = r.reduced (pad).withTrimmedLeft (3.0f * s);
        g.setColour (style.labelText.withAlpha (alpha));
        g.setFont (nameFont);
        g.drawText (t.name + (t.bus ? "  [Bus]" : ""), text.removeFromTop (nameFont.getHeight()), juce::Justification::centredLeft, true);
        g.setColour (style.labelDim.withAlpha (alpha));
        g.setFont (numberFont);
        g.drawText (line2[i], text.removeFromTop (numberFont.getHeight()), juce::Justification::centredLeft, true);

        if (line3[i].isNotEmpty())
            g.drawText (line3[i], text.removeFromTop (numberFont.getHeight()), juce::Justification::centredLeft, true);

        if (monoLines[i].isNotEmpty())
        {
            g.setColour ((t.monoSeverity > 1 ? style.monoBad : (t.monoSeverity > 0 ? style.monoWarn : style.labelDim)).withAlpha (alpha));
            g.drawText (monoLines[i], text.removeFromTop (numberFont.getHeight()), juce::Justification::centredLeft, true);
        }
    }

    // Target labels.
    g.setFont (targetFont);

    for (size_t k = 0; k < targetTrack.size(); ++k)
    {
        const auto& box = boxes[firstTarget + k];

        if (! box.shown)
            continue;

        const auto& t = snap.tracks[targetTrack[k]];
        const juce::Rectangle<float> r (box.x, box.placedY, box.w, box.h);
        const auto colour = t.targetOk ? style.targetOk : style.targetAway;
        g.setColour (style.labelBack.withMultipliedAlpha (t.dimmed ? 0.5f : 1.0f));
        g.fillRoundedRectangle (r, 4.0f * s);
        g.setColour (colour.withAlpha (t.dimmed ? 0.5f : 1.0f));
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f * s, juce::jmax (1.0f, 0.9f * s));
        g.drawText (t.targetText, r, juce::Justification::centred, false);
    }

    // Crowding notes.
    for (size_t k = 0; k < snap.crowds.size(); ++k)
    {
        const auto& box = boxes[firstCrowd + k];

        if (! box.shown)
            continue;

        const juce::Rectangle<float> r (box.x, box.placedY, box.w, box.h);
        g.setColour (style.labelBack);
        g.fillRoundedRectangle (r, 4.0f * s);
        g.setColour (style.crowd);
        g.drawText (snap.crowds[k].text, r, juce::Justification::centred, false);
    }

    // Tool tags.
    g.setFont (tagFont);

    for (const auto& tag : tags)
    {
        if (tag.big)
        {
            g.setColour (tag.colour);
            g.fillRoundedRectangle (tag.bounds, tag.bounds.getHeight() * 0.5f);
            g.setColour (style.background);
            g.setFont (Theme::font (14.0f * s, true));
            g.drawFittedText (tag.text, tag.bounds.reduced (8.0f * s, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.6f);
            g.setFont (tagFont);
            continue;
        }

        g.setColour (style.tagBack);
        g.fillRoundedRectangle (tag.bounds, tag.bounds.getHeight() * 0.5f);
        g.setColour (tag.colour);
        g.drawRoundedRectangle (tag.bounds.reduced (0.5f), tag.bounds.getHeight() * 0.5f, juce::jmax (1.0f, 0.9f * s));
        g.drawText (tag.text, tag.bounds, juce::Justification::centred, false);
    }

    // Left / right weight: "L 46%  [====|======]  R 54%".
    if (! weightArea.isEmpty())
    {
        const float left = snap.leftWeight;
        const auto font = Theme::font (11.0f * s, true);
        auto r = weightArea;
        g.setColour (style.tagBack);
        g.fillRoundedRectangle (r, 5.0f * s);
        r = r.reduced (7.0f * s, 4.0f * s);
        g.setFont (font);
        const auto leftText = "L " + juce::String (juce::roundToInt (left * 100.0f)) + "%";
        const auto rightText = "R " + juce::String (100 - juce::roundToInt (left * 100.0f)) + "%";
        const float textW = juce::GlyphArrangement::getStringWidth (font, "R 100%") + 4.0f * s;
        g.setColour (style.weightLeft);
        g.drawText (leftText, r.removeFromLeft (textW), juce::Justification::centredLeft, false);
        g.setColour (style.weightRight);
        g.drawText (rightText, r.removeFromRight (textW), juce::Justification::centredRight, false);

        auto bar = r.withSizeKeepingCentre (r.getWidth(), 6.0f * s);
        const float split = bar.getX() + bar.getWidth() * left;
        g.setColour (style.weightLeft.withAlpha (0.85f));
        g.fillRect (bar.withRight (split));
        g.setColour (style.weightRight.withAlpha (0.85f));
        g.fillRect (bar.withLeft (split));
        g.setColour (style.labelText);
        g.fillRect (juce::Rectangle<float> (bar.getCentreX() - 0.75f * s, bar.getY() - 3.0f * s, 1.5f * s, bar.getHeight() + 6.0f * s));
    }

    // Overlay buttons.
    const auto buttonFont = Theme::font (style.buttonPx * s, true);
    g.setFont (buttonFont);

    for (const auto& b : frame.buttons)
    {
        g.setColour (b.active ? style.buttonActive.withAlpha (0.9f) : style.buttonBack.brighter (b.hover ? 0.4f : 0.0f));
        g.fillRoundedRectangle (b.bounds, 5.0f * s);
        g.setColour (b.active ? style.background : style.labelText);
        g.drawText (b.text, b.bounds, juce::Justification::centred, false);
    }

    // Banner (e.g. the coverage warning) along the bottom.
    if (snap.banner.isNotEmpty())
    {
        const auto font = Theme::font (13.0f * s, true);
        // Beside the left / right weight, if that's shown.
        const float left = weightArea.isEmpty() ? 10.0f * s : weightArea.getRight() + 8.0f * s;
        const float room = W - 10.0f * s - left;
        const float w = juce::jmin (room, juce::GlyphArrangement::getStringWidth (font, snap.banner) + 24.0f * s);
        const float x = juce::jlimit (left, juce::jmax (left, W - 10.0f * s - w), (W - w) * 0.5f);
        const juce::Rectangle<float> r (x, H - 34.0f * s, w, 24.0f * s);
        g.setColour (style.labelBack);
        g.fillRoundedRectangle (r, 6.0f * s);
        g.setColour (style.banner);
        g.setFont (font);
        g.drawFittedText (snap.banner, r.toNearestInt(), juce::Justification::centred, 1, 0.8f);
    }

    if (frame.fpsText.isNotEmpty())
    {
        g.setColour (style.labelDim);
        g.setFont (Theme::font (11.0f * s));
        g.drawText (frame.fpsText, juce::Rectangle<float> (W - 120.0f * s, H - 22.0f * s, 112.0f * s, 16.0f * s),
                    juce::Justification::centredRight, false);
    }

    // Screenshot flash (the rest of the window flashes the same way).
    if (frame.flashAlpha > 0.0f)
        g.fillAll (juce::Colours::white.withAlpha (juce::jlimit (0.0f, 1.0f, frame.flashAlpha)));
}
}
