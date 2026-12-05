#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

/** Plain maths for the 3D stage: vectors, matrices, the camera, where things go on
    the stage, picking and label placement. No JUCE, no OpenGL, so it is unit-tested.

    Stage coordinates (world units):
      x = left/right (pan):  -halfWidth (L100) .. +halfWidth (R100)
      y = up
      z = front/back:        +halfDepth (front, loudest, nearest the listener) .. -halfDepth (back)
*/
namespace stu::stage
{
    constexpr float pi = 3.14159265358979323846f;

    //==============================================================================
    struct Vec3
    {
        float x = 0, y = 0, z = 0;

        Vec3 operator+ (Vec3 o) const noexcept   { return { x + o.x, y + o.y, z + o.z }; }
        Vec3 operator- (Vec3 o) const noexcept   { return { x - o.x, y - o.y, z - o.z }; }
        Vec3 operator* (float s) const noexcept  { return { x * s, y * s, z * s }; }
        float dot (Vec3 o) const noexcept        { return x * o.x + y * o.y + z * o.z; }
        Vec3 cross (Vec3 o) const noexcept       { return { y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x }; }
        float length() const noexcept            { return std::sqrt (dot (*this)); }
        Vec3 normalised() const noexcept         { const float l = length(); return l > 1.0e-9f ? *this * (1.0f / l) : Vec3 {}; }
    };

    inline Vec3 lerp (Vec3 a, Vec3 b, float t) noexcept   { return a + (b - a) * t; }
    inline float lerp (float a, float b, float t) noexcept { return a + (b - a) * t; }

    /** Column-major 4x4 matrix (the layout OpenGL expects). */
    struct Mat4
    {
        std::array<float, 16> m {};

        static Mat4 identity() noexcept
        {
            Mat4 r;
            r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f;
            return r;
        }

        float& at (int row, int col) noexcept         { return m[(size_t) (col * 4 + row)]; }
        float at (int row, int col) const noexcept    { return m[(size_t) (col * 4 + row)]; }

        Mat4 operator* (const Mat4& o) const noexcept
        {
            Mat4 r;
            for (int c = 0; c < 4; ++c)
                for (int rr = 0; rr < 4; ++rr)
                {
                    float s = 0.0f;
                    for (int k = 0; k < 4; ++k)
                        s += at (rr, k) * o.at (k, c);
                    r.at (rr, c) = s;
                }
            return r;
        }

        /** Transforms a point; returns clip coordinates (x, y, z, w). */
        std::array<float, 4> transform (Vec3 p) const noexcept
        {
            std::array<float, 4> r {};
            for (int rr = 0; rr < 4; ++rr)
                r[(size_t) rr] = at (rr, 0) * p.x + at (rr, 1) * p.y + at (rr, 2) * p.z + at (rr, 3);
            return r;
        }

        static Mat4 perspective (float fovYRadians, float aspect, float zNear, float zFar) noexcept
        {
            Mat4 r;
            const float f = 1.0f / std::tan (fovYRadians * 0.5f);
            r.at (0, 0) = f / aspect;
            r.at (1, 1) = f;
            r.at (2, 2) = (zFar + zNear) / (zNear - zFar);
            r.at (2, 3) = 2.0f * zFar * zNear / (zNear - zFar);
            r.at (3, 2) = -1.0f;
            return r;
        }

        static Mat4 lookAt (Vec3 eye, Vec3 target, Vec3 up) noexcept
        {
            const Vec3 f = (target - eye).normalised();
            Vec3 s = f.cross (up).normalised();

            if (s.length() < 0.5f)   // looking straight along "up": pick another side vector
                s = f.cross (Vec3 { 0, 0, -1 }).normalised();

            const Vec3 u = s.cross (f);
            Mat4 r = identity();
            r.at (0, 0) = s.x;  r.at (0, 1) = s.y;  r.at (0, 2) = s.z;  r.at (0, 3) = -s.dot (eye);
            r.at (1, 0) = u.x;  r.at (1, 1) = u.y;  r.at (1, 2) = u.z;  r.at (1, 3) = -u.dot (eye);
            r.at (2, 0) = -f.x; r.at (2, 1) = -f.y; r.at (2, 2) = -f.z; r.at (2, 3) = f.dot (eye);
            return r;
        }
    };

    //==============================================================================
    // Stage layout
    struct StageGeometry
    {
        float halfWidth = 5.0f;        // L100 .. R100
        float halfDepth = 4.0f;        // front .. back
        float maxColumnHeight = 1.8f;  // level column at 0 dBFS
        float minRadius = 0.14f, maxRadius = 0.44f;
        float maxStretch = 1.9f;       // sphere width at 100% stereo width
    };

    enum class DepthMode : int { relative = 0, absolute = 1 };

    struct DepthRange
    {
        float frontDb, backDb;   // values at the front and back edge
    };

    /** What decides front / back. */
    enum class DepthSource : int { shortTermLufs = 0, rms = 1, peak = 2 };

    constexpr float defaultDepthSpanDb = 30.0f;
    constexpr float depthSpanChoices[] { 18.0f, 24.0f, 30.0f, 40.0f, 48.0f };

    /** Relative: 0 dB (the loudest track) at the front, -span dB at the back (default -30).
        Absolute: -6 at the front, -6 - span at the back (LUFS, or dBFS for RMS / peak). */
    inline DepthRange depthRangeFor (DepthMode m, float spanDb = defaultDepthSpanDb) noexcept
    {
        spanDb = std::clamp (spanDb, 6.0f, 60.0f);
        return m == DepthMode::relative ? DepthRange { 0.0f, -spanDb } : DepthRange { -6.0f, -6.0f - spanDb };
    }

    constexpr float depthLineStepDb = 6.0f;
    constexpr float levelFloorDb = -60.0f;   // level column: -60 dBFS = empty

    /** Pan -1..+1 -> x. */
    inline float panToX (float pan, const StageGeometry& g) noexcept
    {
        return std::clamp (pan, -1.0f, 1.0f) * g.halfWidth;
    }

    /** 0 at the back edge .. 1 at the front edge. */
    inline float depthFraction (float value, DepthRange r) noexcept
    {
        return std::clamp ((value - r.backDb) / (r.frontDb - r.backDb), 0.0f, 1.0f);
    }

    /** Loudness (relative dB or absolute LUFS, matching the range) -> z. */
    inline float loudnessToZ (float value, DepthRange r, const StageGeometry& g) noexcept
    {
        return lerp (-g.halfDepth, g.halfDepth, depthFraction (value, r));
    }

    /** z -> loudness (the inverse of loudnessToZ, clamped to the stage). */
    inline float zToLoudness (float z, DepthRange r, const StageGeometry& g) noexcept
    {
        const float f = std::clamp ((z + g.halfDepth) / (2.0f * g.halfDepth), 0.0f, 1.0f);
        return r.backDb + f * (r.frontDb - r.backDb);
    }

    /** x -> pan -1..+1 (the inverse of panToX). */
    inline float xToPan (float x, const StageGeometry& g) noexcept
    {
        return std::clamp (x / g.halfWidth, -1.0f, 1.0f);
    }

    /** Level in dBFS -> height of the level column. */
    inline float levelToHeight (float db, const StageGeometry& g) noexcept
    {
        return std::clamp ((db - levelFloorDb) / -levelFloorDb, 0.0f, 1.0f) * g.maxColumnHeight;
    }

    /** Louder = bigger sphere. */
    inline float loudnessToRadius (float value, DepthRange r, const StageGeometry& g) noexcept
    {
        return lerp (g.minRadius, g.maxRadius, depthFraction (value, r));
    }

    inline float widthToStretch (float width, const StageGeometry& g) noexcept
    {
        return lerp (1.0f, g.maxStretch, std::clamp (width, 0.0f, 1.0f));
    }

    /** The labelled depth lines (every 6 dB from the front to the back edge). */
    inline std::vector<float> depthLines (DepthRange r, float stepDb = depthLineStepDb)
    {
        std::vector<float> lines;
        const float first = std::floor (r.frontDb / stepDb) * stepDb;

        for (float v = first; v >= r.backDb - 1.0e-3f; v -= stepDb)
            if (v <= r.frontDb + 1.0e-3f)
                lines.push_back (v);

        return lines;
    }

    //==============================================================================
    // Camera
    enum class CameraPreset : int { front = 0, top = 1, free = 2 };

    /** Orbit camera: looks at `target` from a direction given by yaw/pitch, at `distance`. */
    struct Camera
    {
        Vec3 target { 0.0f, 0.6f, 0.0f };
        float yaw = 0.0f;          // radians; 0 = from the front (+z), positive = from the right
        float pitch = 0.3f;        // radians above the floor
        float distance = 13.0f;
        float fovY = 0.70f;        // radians

        Vec3 eye() const noexcept
        {
            const float cp = std::cos (pitch);
            return target + Vec3 { std::sin (yaw) * cp, std::sin (pitch), std::cos (yaw) * cp } * distance;
        }

        Mat4 view() const noexcept         { return Mat4::lookAt (eye(), target, { 0.0f, 1.0f, 0.0f }); }
        Mat4 projection (float aspect) const noexcept
        {
            return Mat4::perspective (fovY, aspect, std::max (0.05f, distance * 0.02f), distance * 4.0f + 40.0f);
        }
    };

    constexpr float minPitch = 0.02f, maxPitch = pi * 0.5f - 0.001f;
    constexpr float minDistance = 3.0f, maxDistance = 40.0f;

    inline Camera presetCamera (CameraPreset p, float aspect) noexcept
    {
        Camera c;
        // Wider windows can come a little closer; narrow ones step back so the stage fits.
        const float fit = std::clamp (1.6f / std::max (0.4f, aspect), 0.8f, 2.2f);

        switch (p)
        {
            case CameraPreset::front:
                c.target = { 0.0f, 0.55f, 0.3f };
                c.yaw = 0.0f; c.pitch = 0.62f; c.distance = 11.5f * fit; c.fovY = 0.72f;
                break;
            case CameraPreset::top:
                // Straight down with a narrow lens: an almost flat map.
                c.target = { 0.0f, 0.0f, 0.0f };
                c.yaw = 0.0f; c.pitch = maxPitch; c.distance = 27.0f * fit; c.fovY = 0.30f;
                break;
            case CameraPreset::free:
                c.target = { 0.0f, 0.8f, 0.0f };
                c.yaw = 0.6f; c.pitch = 0.7f; c.distance = 15.0f * fit; c.fovY = 0.72f;
                break;
        }

        return c;
    }

    inline float easeInOut (float t) noexcept
    {
        t = std::clamp (t, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    inline Camera interpolate (const Camera& a, const Camera& b, float t) noexcept
    {
        Camera c;
        const float e = easeInOut (t);
        c.target = lerp (a.target, b.target, e);

        // Turn the short way round.
        float dYaw = std::remainder (b.yaw - a.yaw, 2.0f * pi);
        c.yaw = a.yaw + dYaw * e;
        c.pitch = lerp (a.pitch, b.pitch, e);
        c.distance = std::exp (lerp (std::log (a.distance), std::log (b.distance), e));
        c.fovY = lerp (a.fovY, b.fovY, e);
        return c;
    }

    /** A camera that glides smoothly to a new position. */
    class CameraRig
    {
    public:
        static constexpr float transitionSeconds = 0.6f;

        const Camera& current() const noexcept   { return now; }
        bool isMoving() const noexcept          { return progress < 1.0f; }

        void jumpTo (const Camera& c) noexcept  { now = from = to = c; progress = 1.0f; }

        void glideTo (const Camera& c) noexcept
        {
            from = now;
            to = c;
            progress = 0.0f;
        }

        /** Advances the glide; dt in seconds. */
        void advance (float dt) noexcept
        {
            if (progress >= 1.0f)
                return;

            progress = std::min (1.0f, progress + dt / transitionSeconds);
            now = interpolate (from, to, progress);
        }

        /** Direct manipulation (dragging / scrolling) stops any glide. */
        void orbit (float dYaw, float dPitch) noexcept
        {
            progress = 1.0f;
            now.yaw = std::remainder (now.yaw + dYaw, 2.0f * pi);
            now.pitch = std::clamp (now.pitch + dPitch, minPitch, maxPitch);
            from = to = now;
        }

        void zoom (float factor) noexcept
        {
            progress = 1.0f;
            now.distance = std::clamp (now.distance * factor, minDistance, maxDistance);
            from = to = now;
        }

    private:
        Camera now, from, to;
        float progress = 1.0f;
    };

    //==============================================================================
    // Projection to the screen and picking
    struct ScreenPoint
    {
        float x = 0, y = 0;   // pixels, origin top-left
        float depth = 0;      // distance along the view direction (bigger = further)
        bool visible = false; // in front of the camera
    };

    inline ScreenPoint project (Vec3 p, const Mat4& viewProj, float width, float height) noexcept
    {
        const auto c = viewProj.transform (p);
        ScreenPoint s;
        s.depth = c[3];
        s.visible = c[3] > 1.0e-4f;

        if (! s.visible)
            return s;

        s.x = (c[0] / c[3] * 0.5f + 0.5f) * width;
        s.y = (1.0f - (c[1] / c[3] * 0.5f + 0.5f)) * height;
        return s;
    }

    /** Ray from the camera through a pixel. */
    struct Ray { Vec3 origin, direction; };

    inline Ray rayThroughPixel (const Camera& cam, float x, float y, float width, float height) noexcept
    {
        const float aspect = width / std::max (1.0f, height);
        const float ndcX = x / width * 2.0f - 1.0f;
        const float ndcY = 1.0f - y / height * 2.0f;
        const float t = std::tan (cam.fovY * 0.5f);

        const Vec3 eye = cam.eye();
        const Vec3 f = (cam.target - eye).normalised();
        Vec3 s = f.cross ({ 0.0f, 1.0f, 0.0f }).normalised();

        if (s.length() < 0.5f)
            s = f.cross ({ 0.0f, 0.0f, -1.0f }).normalised();

        const Vec3 u = s.cross (f);
        return { eye, (f + s * (ndcX * t * aspect) + u * (ndcY * t)).normalised() };
    }

    /** Distance along the ray to the sphere, or -1 if it misses. */
    inline float raySphere (const Ray& r, Vec3 centre, float radius) noexcept
    {
        const Vec3 oc = r.origin - centre;
        const float b = oc.dot (r.direction);
        const float c = oc.dot (oc) - radius * radius;
        const float h = b * b - c;

        if (h < 0.0f)
            return -1.0f;

        const float t = -b - std::sqrt (h);
        return t > 0.0f ? t : -1.0f;
    }

    /** Where the ray meets the horizontal plane at `height`; false if it doesn't (looking away). */
    inline bool rayPlaneY (const Ray& r, float height, Vec3& hit) noexcept
    {
        if (std::abs (r.direction.y) < 1.0e-5f)
            return false;

        const float t = (height - r.origin.y) / r.direction.y;

        if (t <= 0.0f)
            return false;

        hit = r.origin + r.direction * t;
        return true;
    }

    //==============================================================================
    // Labels that never overlap
    struct LabelBox
    {
        float x = 0, y = 0, w = 0, h = 0;   // wanted position (top-left), pixels
        int priority = 0;                   // higher = placed first (keeps its spot)
        bool fixed = false;                 // may not move (e.g. buttons, axis labels)

        // Results:
        bool shown = false;
        float placedY = 0;                  // y actually used

        bool overlaps (float ox, float oy, float ow, float oh, float py) const noexcept
        {
            return x < ox + ow && ox < x + w && py < oy + oh && oy < py + h;
        }
    };

    /** Places labels in priority order. Each tries its wanted spot, then moves up
        (or down) in small steps; if it can't find free space within `maxShift`
        pixels, it is hidden. Boxes outside `bounds` are hidden too. */
    inline void placeLabels (std::vector<LabelBox>& labels, float boundsW, float boundsH,
                             float maxShift, float gap = 2.0f)
    {
        std::vector<size_t> order (labels.size());
        for (size_t i = 0; i < order.size(); ++i)
            order[i] = i;

        std::stable_sort (order.begin(), order.end(), [&] (size_t a, size_t b) { return labels[a].priority > labels[b].priority; });

        std::vector<size_t> placed;
        placed.reserve (labels.size());

        for (const auto i : order)
        {
            auto& l = labels[i];
            l.shown = false;

            if (l.w <= 0 || l.h <= 0 || l.x < 0 || l.x + l.w > boundsW)
                continue;

            const float step = std::max (2.0f, l.h * 0.25f);
            const int maxSteps = l.fixed ? 0 : (int) std::ceil (maxShift / step);

            for (int k = 0; k <= 2 * maxSteps && ! l.shown; ++k)
            {
                // 0, up 1, down 1, up 2, down 2, ... (up first: labels sit above their sphere)
                const int n = (k + 1) / 2;
                const float shift = (k % 2 == 1 ? -1.0f : 1.0f) * (float) n * step;
                const float py = l.y + shift;

                if (py < 0 || py + l.h > boundsH)
                    continue;

                bool free = true;

                for (const auto j : placed)
                {
                    const auto& o = labels[j];

                    if (l.overlaps (o.x - gap, o.placedY - gap, o.w + 2 * gap, o.h + 2 * gap, py))
                    {
                        free = false;
                        break;
                    }
                }

                if (free)
                {
                    l.shown = true;
                    l.placedY = py;
                    placed.push_back (i);
                }
            }
        }
    }
}
