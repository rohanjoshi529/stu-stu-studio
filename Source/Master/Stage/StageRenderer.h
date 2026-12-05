#pragma once

#include <juce_opengl/juce_opengl.h>
#include "StageModel.h"
#include "StageStyle.h"

namespace stu::stage
{
    /** A clickable button drawn on top of the 3D view (camera presets, options). */
    struct OverlayButton
    {
        int id = 0;
        juce::String text;
        juce::Rectangle<float> bounds;   // component pixels
        bool active = false;
        bool hover = false;
    };

    /** What one frame needs besides the track data. */
    struct FrameInfo
    {
        Camera camera;
        float width = 0, height = 0;   // component size (logical pixels)
        float renderScale = 1.0f;      // physical pixels per logical pixel (display scaling)
        float uiScale = 1.0f;          // text / line size relative to the default window
        std::vector<OverlayButton> buttons;
        juce::String fpsText;
        bool lowPower = false;         // skip glows
        unsigned int targetFrameBuffer = 0;   // 0 = the window; otherwise an offscreen framebuffer (2x screenshots)
        float flashAlpha = 0.0f;       // screenshot flash: white over everything, fading out
    };

    /** Draws the stage with OpenGL 3.2 core: one small shader program draws every
        shape as a screen- or floor-aligned rectangle ("quad"), and the fragment shader
        turns it into a line, sphere, glow, ring or column. Labels are drawn after it
        with JUCE's 2D graphics (vector text at the real pixel resolution).
        OpenGL thread only. */
    class StageRenderer
    {
    public:
        explicit StageRenderer (const StageStyle& s) : style (s) {}

        /** Compiles the shaders. Returns false (with a reason) if this OpenGL can't do it. */
        bool create (juce::OpenGLContext&, juce::String& error);
        void release();

        void render (juce::OpenGLContext&, const StageSnapshot&, const FrameInfo&);

        enum Kind
        {
            lineAcrossY = 0, lineAcrossX = 1, sphere = 2, wireSphere = 3, glow = 4,
            ring = 5, column = 6, mark = 7, dot = 8, floorFill = 9
        };

        enum Axis { facing = 0, upright = 1, onFloor = 2 };

    private:
        void addQuad (Vec3 centre, float halfW, float halfH, juce::Colour, float alpha, Kind, Axis, float param = 0.0f);
        void addDots (Vec3 from, Vec3 to, juce::Colour, float alpha, float size, float spacing);
        void buildScene (const StageSnapshot&, const FrameInfo&);
        void drawLabels (juce::OpenGLContext&, const StageSnapshot&, const FrameInfo&);

        const StageStyle& style;
        std::unique_ptr<juce::OpenGLShaderProgram> program;
        juce::uint32 vao = 0, vbo = 0;
        std::vector<float> vertices;
        std::vector<int> order;
        std::vector<LabelBox> boxes;
        Mat4 viewProj;
        Vec3 eye, forward;
        float pixelScale = 1.0f;   // physical pixels per UI unit (uiScale * renderScale)
        bool topView = false;
        bool lowPower = false;
    };
}
