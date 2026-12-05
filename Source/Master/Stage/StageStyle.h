#pragma once

#include <juce_graphics/juce_graphics.h>

namespace stu::stage
{
    /** Every colour and size of the 3D stage, in one place. Change the look here.
        Sizes marked "px" are pixels at UI scale 1 (they grow with the window);
        the others are in stage (world) units. */
    struct StageStyle
    {
        // Background and floor
        juce::Colour background   { 0xff0d0f14 };
        juce::Colour floorTint    { 0xff12202a };   // faint glow on the floor
        juce::Colour grid         { 0xff38d6e6 };   // thin cyan grid lines
        float gridAlpha           = 0.30f;          // minor lines
        float gridMajorAlpha      = 0.62f;          // centre line, front edge
        float gridLinePx          = 1.1f;
        float gridGlow            = 0.35f;          // soft halo around grid lines (0 = none)

        // Spheres
        float sphereGlowSize      = 2.3f;           // halo radius, as a multiple of the sphere
        float sphereGlowStrength  = 0.55f;
        float sphereSpecular      = 0.55f;
        float busWireLines        = 6.0f;           // wireframe density for buses
        juce::Colour fallbackTrack { 0xff8fd3ff };  // tracks without a colour

        // Level columns
        float columnHalfWidth     = 0.045f;
        float columnGlowHalfWidth = 0.22f;
        float columnAlpha         = 0.85f;
        float peakMarkHalfHeight  = 0.025f;
        float peakMarkHalfWidth   = 0.16f;

        // States
        juce::Colour inactive     { 0xff6b7280 };   // stale / bypassed / no audio
        float inactiveAlpha       = 0.32f;
        float dimmedAlpha         = 0.22f;          // another track is highlighted
        juce::Colour clip         { 0xffff3b4e };
        float clipRingSize        = 1.55f;          // ring radius, as a multiple of the sphere
        juce::Colour highlight    { 0xffffffff };

        // Trails
        float trailDotSize        = 0.07f;
        float trailAlpha          = 0.55f;

        // Labels (px)
        juce::Colour labelText    { 0xffe8ecf4 };
        juce::Colour labelDim     { 0xff9aa4b8 };
        juce::Colour labelBack    { 0xb3141821 };
        float labelNamePx         = 12.5f;
        float labelNumbersPx      = 10.5f;
        float axisLabelPx         = 12.0f;
        juce::Colour axisText     { 0xff7fe3ee };

        // Overlay buttons (px)
        float buttonPx            = 12.5f;
        juce::Colour buttonBack   { 0xcc171c26 };
        juce::Colour buttonActive { 0xff4fd1c5 };
        juce::Colour banner       { 0xffff8a5c };
    };
}
