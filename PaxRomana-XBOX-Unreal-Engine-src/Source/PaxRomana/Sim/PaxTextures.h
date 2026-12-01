// Ported from Game/Textures.cs of the C# edition.
// Procedural textures and the baked fonts. Everything is generated in memory at load: there are no image assets.
#pragma once
#include "PaxCore.h"
#include <unordered_map>

namespace pax
{
    // A CPU-side image (straight alpha, row 0 at the top).
    class Tex
    {
    public:
        int W, H; std::vector<Color> Px;
        bool Repeat = true, Mips = true;
        Tex(int w, int h) : W(w), H(h), Px((size_t)(w * h), Color(0, 0, 0, 0)) {}       // starts transparent black, as in C#
    };

    struct Glyph { int X = 0, Y = 0, W = 0, H = 0, XOff = 0, YOff = 0; float Adv = 0; };

    class FontFace
    {
    public:
        std::string Name; int Size = 0, Ascent = 0, Descent = 0, W = 0, H = 0; std::vector<uint8_t> Alpha;
        std::unordered_map<int, Glyph> Glyphs;          // keyed by Unicode code point (a C# char: all of them are below 0x10000)

        // s is UTF-8. Characters the font does not have count for nothing.
        float Measure(const std::string& s, float px) const;

        // The faces are baked into the program and unpacked on the first call; they live for the program.
        // An unknown name gives the first face.
        static FontFace* Get(const std::string& name);

        // The code points of a UTF-8 string. The fonts have a few characters beyond ASCII (the ellipsis, the middle
        // dot ...), all below 0x10000, so for the game's texts this is one entry per C# char: use it wherever the C#
        // indexes a string or takes its Length. Not in the C#, where a string is indexed by character directly.
        static std::vector<int> CodePoints(const std::string& s);
    };

    // Minimal 2D painter over a Tex: enough to draw leaves, the banner and the skyline windows.
    class Canvas
    {
    public:
        Tex T;
        Canvas(int w, int h, Color clear);

        void Blend(int x, int y, float r, float g, float b, float a);
        void Rect(float x, float y, float w, float h, Vector3 c, float a = 1);
        void Ellipse(float cx, float cy, float rx, float ry, float rot, Vector3 c, float a = 1);
        void Line(float x0, float y0, float x1, float y1, float width, Vector3 c, float a = 1);
        // convex or concave polygon, even-odd fill. xy holds x0, y0, x1, y1, ...
        void Poly(const std::vector<float>& xy, Vector3 c, float a = 1);
        // text (UTF-8) centred on cx with its baseline at y
        void Text(const FontFace* f, const std::string& s, float cx, float baseline, float px, Vector3 c);
    };

    class Textures
    {
    public:
        // Created by Make with new and never freed: they live for the program.
        Tex *Stone = nullptr, *Slate = nullptr, *Ground = nullptr, *Rock = nullptr, *Bark = nullptr, *Timber = nullptr, *Leather = nullptr,
            *Water = nullptr, *Leaves = nullptr, *Banner = nullptr, *Windows = nullptr, *Cloud = nullptr, *Soft = nullptr, *Glow = nullptr,
            *Scope = nullptr, *Vignette = nullptr, *White = nullptr;

        static Textures* Make(const std::function<void(float)>& progress);
    };
}
