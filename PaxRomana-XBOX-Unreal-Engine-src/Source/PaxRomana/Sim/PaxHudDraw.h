// Ported from Game/HudRenderer.cs of the C# edition.
// Draws the HUD, the scope, the menus and the end screen with the baked fonts. The C# drew with MonoGame's
// SpriteBatch; here everything goes through IHudCanvas, which has the one operation SpriteBatch.Draw comes down to,
// so this file has no engine in it and the platform layer only has to draw textured quads.
// Sizes are in "design pixels" at 720 lines and scale with the screen height, so text stays readable on a television.
// Everything keeps inside the title-safe area (5% in from the sides, 6% from top and bottom).
#pragma once
#include "PaxTextures.h"

namespace pax
{
    class Hud; class GameSim; struct IntroCard;

    // Textures the HUD draws with. The platform layer creates one GPU texture for each from the CPU images that
    // HudDraw::Image() returns.
    //   White        1 x 1 opaque white (the renderer's own in the C#, NOT the 4 x 4 Textures::White): scaling it by
    //                (w, h) draws a w-by-h rectangle.
    //   Soft         Textures::Soft, the soft round sprite: reticle dots and the explosive-charge pips.
    //   Scope        Textures::Scope, the scope mask.
    //   Vignette     Textures::Vignette.
    //   FontUi, FontUiBold, FontDisplay   the three font atlases: white, with the glyph coverage as alpha.
    enum class HudTex { White, Soft, Scope, Vignette, FontUi, FontUiBold, FontDisplay, Count };

    class IHudCanvas
    {
    public:
        virtual ~IHudCanvas() {}
        // Draws the texel rectangle (srcX, srcY, srcW, srcH) of a texture. (originX, originY) is the point of that
        // rectangle, in texels from its top-left, that is placed at (x, y); the rectangle is scaled by (scaleX, scaleY)
        // about that point and turned by angle (radians, clockwise on screen, as SpriteBatch does). colour is straight
        // (non-premultiplied) alpha and multiplies the texture. Coordinates are screen pixels, origin top-left.
        //
        // So an unrotated quad covers x - originX * scaleX .. x + (srcW - originX) * scaleX across, and the same in y.
        // Rotated, the corner at texel offset (u, v) from the top-left of the rectangle lands at
        //     dx = (u - originX) * scaleX,  dy = (v - originY) * scaleY
        //     (x + dx * cos(angle) - dy * sin(angle),  y + dx * sin(angle) + dy * cos(angle)).
        //
        // State, the same for every call (what the C# passed to SpriteBatch.Begin): quads are drawn in call order,
        // each blended over what is there with straight alpha (BlendState.NonPremultiplied: out = src.rgb * src.a +
        // dst.rgb * (1 - src.a), where src = texel * colour / 255, component by component); bilinear filtering with
        // the texture CLAMPED at its edges whatever Tex::Repeat says (SamplerState.LinearClamp), and between mip
        // levels where the image has Tex::Mips set; no depth test, no culling, no scissor.
        virtual void Draw(HudTex tex, float x, float y, float srcX, float srcY, float srcW, float srcH, Color colour, float angle, float originX, float originY, float scaleX, float scaleY) = 0;
    };

    // The port of HudRenderer. One of these lives as long as the game does: it keeps the opacity of the in-game HUD
    // from frame to frame.
    class HudDraw
    {
    public:
        // textures may be null to begin with: the loading screen (Draw with sim == null) and the error screen use
        // only White and the fonts, as in the C#, where the renderer had no Soft, Scope or Vignette until the world
        // was loaded. Give them with SetTextures before the first Draw that has a sim.
        explicit HudDraw(Textures* textures = nullptr);
        void SetTextures(Textures* textures) { tex = textures; }

        // The CPU image for each HudTex, or null for Soft, Scope and Vignette while there are no Textures.
        // Tex::Mips says whether the GPU texture wants a mip chain: yes for the three fonts and Soft ("mip-mapped,
        // so small labels stay clean"), no for White, Scope and Vignette. All of them are sampled clamped
        // (Tex::Repeat is false on every one). The images are straight alpha.
        const Tex* Image(HudTex which) const;

        // One frame of the HUD over the finished scene. The C# read the screen size from the graphics device.
        // sim is null while the world is loading: then only the menu (as the loading screen) is drawn.
        // glare is the renderer's BlastGlare(sim), 0 without a sim.
        void Draw(IHudCanvas& canvas, float screenW, float screenH, Hud* hud, GameSim* sim, float glare);

        // Shown instead of the game if it hit an error it could not recover from.
        void DrawError(IHudCanvas& canvas, float screenW, float screenH, const std::string& message);

        // The "ALARM" label blinks on the wall clock (the C# read DateTime.UtcNow.Millisecond). Set this to 0..999 to
        // use that millisecond instead, so a test draws the same picture every time. Not in the C#.
        int FixedMillisecond = -1;

    private:
        struct Face
        {
            const FontFace* F; HudTex Id; Tex Atlas;
            Face(const FontFace* f, HudTex id) : F(f), Id(id), Atlas(f->W, f->H) {}
        };
        struct Word { std::string S; int Style = 0; float W = 0; bool Glue = false; };      // Glue: no space before it

        Textures* tex;
        IHudCanvas* sb = nullptr;       // the canvas of the Draw in progress (the C# SpriteBatch)
        Tex white;
        Face ui, bold, display;
        float U = 1, W = 0, H = 0;      // scale and screen size
        float fade = 1;                 // opacity of the in-game HUD (fades out for the kill-cam)
        std::vector<Word> words;

        static Face Load(const std::string& name, HudTex id);

        // primitives
        static Color A(Color c, float a);
        void Sprite(HudTex which, float x, float y, Color c, float angle, float originX, float originY, float scaleX, float scaleY);
        void Stretch(HudTex which, int x, int y, int w, int h, Color c);
        void Rect(float x, float y, float w, float h, Color c);
        void Rot(float cx, float cy, float w, float h, float angle, Color c);
        void Frame(float x, float y, float w, float h, float t, Color c);
        void Dot(float cx, float cy, float rad, Color c);
        float Width(const Face& f, const std::string& s, float px, float track = 0) const;
        float Text(const Face& f, const std::string& s, float x, float y, float px, Color c, int align = 0, float track = 0, bool shadow = true);
        void Glyphs(const Face& f, const std::string& s, float x, float y, float k, float track, Color c);
        float Rich(const std::string& s, float x, float y, float px, float maxW, float lineH, Color c, Color boldC, bool draw = true, int align = 0);
        static float fadeOf(Color c) { return (float)c.A / 255.0f; }
        float LastLineWidth(float px) const;

        // screens
        void Scope(Hud* hud, float k);
        void Readout(const std::string& label, const std::string& value, float x, float y, int align);
        void InGame(Hud* hud);
        void Keys(Hud* hud);
        void Veil();
        float Panel(float w, float h);
        void Button(const std::string& label, float cx, float y, bool enabled);
        void Menu(Hud* hud, bool paused);
        void IntroCards(Hud* hud);
        void End(Hud* hud);
    };
}
