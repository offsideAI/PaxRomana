// Ported from Game/HudRenderer.cs of the C# edition.
// Draws the HUD, the scope, the menus and the end screen through IHudCanvas with the baked fonts.
// Sizes are in "design pixels" at 720 lines and scale with the screen height, so text stays readable on a television.
// Everything keeps inside the title-safe area (5% in from the sides, 6% from top and bottom).
//
// How the SpriteBatch.Draw overloads the C# used map onto IHudCanvas::Draw(tex, x, y, srcX, srcY, srcW, srcH, colour,
// angle, originX, originY, scaleX, scaleY). MonoGame's origin is in texels of the source rectangle (it is multiplied
// by the scale before it is subtracted from the position), and a null source rectangle means the whole texture:
//
//   sb.Draw(t, Vector2 pos, Rectangle? src, colour, rotation, Vector2 origin, Vector2 scale, None, 0)
//       -> Draw(t, pos.X, pos.Y, src or (0, 0, t.Width, t.Height), colour, rotation, origin.X, origin.Y, scale.X, scale.Y)
//   sb.Draw(t, Vector2 pos, Rectangle? src, colour, rotation, Vector2 origin, float scale, None, 0)
//       -> the same with scaleX = scaleY = scale
//   sb.Draw(t, Rectangle dest, colour)
//       -> Draw(t, dest.X, dest.Y, 0, 0, t.Width, t.Height, colour, 0, 0, 0, dest.Width / t.Width, dest.Height / t.Height)
//
// So Rect (the 1 x 1 white texture, origin (0, 0), scale (w, h)) is a w-by-h rectangle with its top-left at (x, y),
// and Rot (origin (0.5, 0.5), scale (w, h)) is a w-by-h rectangle centred on (cx, cy) and turned about its centre.
// SpriteEffects is always None and the layer depth always 0 (the batch is Deferred: drawn in call order).
// Begin's states are the same for every batch; they are described on IHudCanvas.
#include "PaxHudDraw.h"
#include "PaxGameSim.h"
#include <chrono>
#include <cmath>

namespace pax
{
    namespace
    {
        const Color HudDrawGold(210, 174, 99), HudDrawBone(239, 230, 210), HudDrawBlood(179, 38, 28), HudDrawInk(11, 10, 8), HudDrawCyan(53, 216, 255);

        // What a C# (byte) cast of a float in 0..255 gives: the fraction is dropped.
        int HudDrawByte(float v) { return (int)v; }

        // XNA's Color.Lerp: the amount is clamped, each channel is interpolated as a float and truncated.
        Color HudDrawLerp(Color a, Color b, float amount)
        {
            amount = M::Clamp(amount, 0, 1);
            return Color((int)M::Lerp((float)a.R, (float)b.R, amount), (int)M::Lerp((float)a.G, (float)b.G, amount),
                (int)M::Lerp((float)a.B, (float)b.B, amount), (int)M::Lerp((float)a.A, (float)b.A, amount));
        }

        // ToUpperInvariant for the texts the game has: ASCII letters, and the accented Latin-1 letters (two bytes in
        // UTF-8, C3 A0 .. C3 BE except the division sign C3 B7). Everything else is left as it is.
        std::string HudDrawUpper(const std::string& s)
        {
            std::string u = s;
            for (size_t i = 0; i < u.size(); i++)
            {
                uint8_t b = (uint8_t)u[i];
                if (b >= 'a' && b <= 'z') u[i] = (char)(b - 32);
                else if (b == 0xC3 && i + 1 < u.size())
                {
                    uint8_t b2 = (uint8_t)u[i + 1];
                    if (b2 >= 0xA0 && b2 <= 0xBE && b2 != 0xB7) u[i + 1] = (char)(b2 - 32);
                    i++;
                }
            }
            return u;
        }

        // The millisecond of the current second, as DateTime.UtcNow.Millisecond.
        int HudDrawMillisecond()
        {
            long long ms = (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
            return (int)(ms % 1000);
        }

        const int HudDrawKeyRowCount = 14;
        const char* const HudDrawKeyRows[HudDrawKeyRowCount][3] =
        {
            { "Move", "Left stick", "W A S D" },
            { "Run (hold)", "LB, or click left stick", "Shift" },
            { "Look / aim", "Right stick", "Mouse or arrows" },
            { "Scope", "LT (hold)", "Right button or F" },
            { "Fire rifle", "RT", "Left button or Space" },
            { "Fire explosive charge", "RB", "Middle button or G" },
            { "Hold breath (scoped)", "LB", "Shift" },
            { "Zoom", "D-pad up / down, or Y", "Wheel or + / \xE2\x88\x92" },
            { "Sight zero", "D-pad left / right", "Q / E" },
            { "Reload", "X", "R" },
            { "Open / close door, skip kill-cam", "A", "O, Space" },
            { "Crouch / prone", "B / click right stick", "C / Z" },
            { "Pause", "Menu", "Esc" },
            { "This overlay", "View", "H" },
        };
    }

    HudDraw::HudDraw(Textures* textures)
        : tex(textures), white(1, 1), ui(Load("Ui", HudTex::FontUi)), bold(Load("UiBold", HudTex::FontUiBold)), display(Load("Display", HudTex::FontDisplay))
    {
        // the renderer's White in the C#: one opaque white texel, no mips
        white.Px[0] = Color::White(); white.Repeat = false; white.Mips = false;
    }

    HudDraw::Face HudDraw::Load(const std::string& name, HudTex id)
    {
        const FontFace* f = FontFace::Get(name);
        Face face(f, id);
        Tex& t = face.Atlas; t.Repeat = false;
        for (size_t i = 0; i < t.Px.size(); i++) t.Px[i] = Color(255, 255, 255, (int)f->Alpha[i]);
        return face;        // mip-mapped (Tex::Mips stays true), so small labels stay clean
    }

    const Tex* HudDraw::Image(HudTex which) const
    {
        switch (which)
        {
            case HudTex::White: return &white;
            case HudTex::Soft: return tex != nullptr ? tex->Soft : nullptr;
            case HudTex::Scope: return tex != nullptr ? tex->Scope : nullptr;
            case HudTex::Vignette: return tex != nullptr ? tex->Vignette : nullptr;
            case HudTex::FontUi: return &ui.Atlas;
            case HudTex::FontUiBold: return &bold.Atlas;
            case HudTex::FontDisplay: return &display.Atlas;
            default: return nullptr;
        }
    }

    // ---- primitives ---------------------------------------------------------------------------------------------
    Color HudDraw::A(Color c, float a) { return Color((int)c.R, (int)c.G, (int)c.B, HudDrawByte(M::Clamp(a) * (float)c.A)); }

    // sb.Draw(texture, position, null, colour, angle, origin, scale, SpriteEffects.None, 0): the whole texture.
    // (A texture that is not there yet draws nothing; the C# would have stopped with a null reference.)
    void HudDraw::Sprite(HudTex which, float x, float y, Color c, float angle, float originX, float originY, float scaleX, float scaleY)
    {
        const Tex* t = Image(which);
        if (t == nullptr) return;
        sb->Draw(which, x, y, 0, 0, (float)t->W, (float)t->H, c, angle, originX, originY, scaleX, scaleY);
    }

    // sb.Draw(texture, new Rectangle(x, y, w, h), colour): the whole texture stretched over a rectangle of whole pixels.
    void HudDraw::Stretch(HudTex which, int x, int y, int w, int h, Color c)
    {
        const Tex* t = Image(which);
        if (t == nullptr) return;
        sb->Draw(which, (float)x, (float)y, 0, 0, (float)t->W, (float)t->H, c, 0, 0, 0, (float)w / (float)t->W, (float)h / (float)t->H);
    }

    void HudDraw::Rect(float x, float y, float w, float h, Color c) { Sprite(HudTex::White, x, y, c, 0, 0, 0, w, h); }
    void HudDraw::Rot(float cx, float cy, float w, float h, float angle, Color c) { Sprite(HudTex::White, cx, cy, c, angle, 0.5f, 0.5f, w, h); }
    void HudDraw::Frame(float x, float y, float w, float h, float t, Color c) { Rect(x, y, w, t, c); Rect(x, y + h - t, w, t, c); Rect(x, y + t, t, h - 2 * t, c); Rect(x + w - t, y + t, t, h - 2 * t, c); }
    void HudDraw::Dot(float cx, float cy, float rad, Color c)
    {
        const Tex* soft = Image(HudTex::Soft);
        if (soft == nullptr) return;
        float scale = rad * 2.5f / (float)soft->W;
        Sprite(HudTex::Soft, cx - rad * 1.25f, cy - rad * 1.25f, c, 0, 0, 0, scale, scale);
    }

    // (s.Length in the C# is the number of characters, not of UTF-8 bytes.)
    float HudDraw::Width(const Face& f, const std::string& s, float px, float track) const { return f.F->Measure(s, px) + track * px * (float)FontFace::CodePoints(s).size(); }

    // Draws s with its top-left at (x, y). align: 0 left, 1 centre, 2 right. track is extra letter spacing in em.
    float HudDraw::Text(const Face& f, const std::string& s, float x, float y, float px, Color c, int align, float track, bool shadow)
    {
        float w = Width(f, s, px, track);
        if (align == 1) x -= (w - track * px) / 2; else if (align == 2) x -= w - track * px;
        float k = px / (float)f.F->Size;
        if (shadow && c.A > 0) Glyphs(f, s, x + M::Max(1, U), y + M::Max(1, U), k, track * px, Color(0, 0, 0, HudDrawByte((float)c.A * 0.7f)));
        Glyphs(f, s, x, y, k, track * px, c);
        return w;
    }

    void HudDraw::Glyphs(const Face& f, const std::string& s, float x, float y, float k, float track, Color c)
    {
        for (int ch : FontFace::CodePoints(s))
        {
            auto it = f.F->Glyphs.find(ch);
            if (it == f.F->Glyphs.end()) continue;
            const Glyph& g = it->second;
            if (g.W > 0) sb->Draw(f.Id, x + (float)g.XOff * k, y + (float)g.YOff * k, (float)g.X, (float)g.Y, (float)g.W, (float)g.H, c, 0, 0, 0, k, k);
            x += g.Adv * k + track;
        }
    }

    // ---- rich text: <b>bold</b>, <em>dim</em>, <k>key cap</k>, wrapped to a width ----
    // Returns the height used. Pass draw = false to measure.
    // (The text is cut into words here by its UTF-8 bytes. The C# went by characters, but it only ever looked for
    // '<', '>' and ' ', and no byte of a longer UTF-8 sequence can be one of those, so the words are the same. Their
    // widths are measured by character, in Width.)
    float HudDraw::Rich(const std::string& s, float x, float y, float px, float maxW, float lineH, Color c, Color boldC, bool draw, int align)
    {
        words.clear();
        int style = 0; size_t i = 0; const size_t n = s.size(); bool sawSpace = true;
        while (i < n)
        {
            if (s[i] == '<')
            {
                size_t e = s.find('>', i);
                if (e == std::string::npos) break;      // a tag that is never closed (the C# would have thrown): the rest is dropped
                std::string tag = s.substr(i + 1, e - i - 1);
                style = tag == "b" ? 1 : tag == "em" ? 2 : tag == "k" ? 3 : 0;
                i = e + 1; continue;
            }
            if (s[i] == ' ') { sawSpace = true; i++; continue; }
            size_t j = i;
            while (j < n && s[j] != '<' && (s[j] != ' ' || style == 3)) j++;
            Word word;
            word.S = s.substr(i, j - i); word.Style = style;
            word.W = style == 3 ? Width(bold, word.S, px * 0.8f, 0.06f) + 14 * U : Width(style == 1 ? bold : ui, word.S, px);
            word.Glue = !sawSpace;
            words.push_back(word);
            sawSpace = false;
            i = j;
        }
        float space = px * 0.24f, cy = y; size_t start = 0;
        while (start < words.size())
        {
            float lw = 0; size_t end = start;
            while (end < words.size())
            {
                float add = words[end].W + (end > start && !words[end].Glue ? space : 0);
                if (lw + add > maxW && end > start) break;
                lw += add; end++;
            }
            if (draw)
            {
                float cx = align == 1 ? x + (maxW - lw) / 2 : align == 2 ? x + maxW - lw : x;
                for (size_t k = start; k < end; k++)
                {
                    const Word& w = words[k];
                    if (k > start && !w.Glue) cx += space;
                    if (w.Style == 3)
                    {
                        float kh = px * 1.15f, ky = cy + px * 0.08f;
                        Rect(cx, ky, w.W, kh, A(HudDrawGold, 0.09f * fadeOf(c))); Frame(cx, ky, w.W, kh, M::Max(1, U), A(HudDrawGold, 0.5f * fadeOf(c)));
                        Text(bold, w.S, cx + w.W / 2, cy + px * 0.16f, px * 0.8f, A(HudDrawGold, fadeOf(c)), 1, 0.06f, false);
                    }
                    else Text(w.Style == 1 ? bold : ui, w.S, cx, cy, px, w.Style == 1 ? boldC : w.Style == 2 ? A(c, 0.7f) : c);
                    cx += w.W;
                }
            }
            cy += lineH; start = end;
        }
        return cy - y;
    }

    // ---- frame --------------------------------------------------------------------------------------------------
    void HudDraw::Draw(IHudCanvas& canvas, float screenW, float screenH, Hud* hud, GameSim* sim, float glare)
    {
        sb = &canvas;
        W = screenW; H = screenH; U = H / 720.0f;
        bool inGame = sim != nullptr && sim->Started && !hud->EndVisible;
        if (sim != nullptr)
        {
            // lens: vignette, muzzle or blast glare, then the scope
            float scope = sim->GradeScope;
            if (scope < 1) Stretch(HudTex::Vignette, 0, 0, (int)W, (int)H, A(Color::White(), 1 - scope));
            float flash = M::Min(0.6f, sim->GradeFlash * 0.45f + glare);
            if (flash > 0.003f) Rect(0, 0, W, H, Color(255, 226, 188, HudDrawByte(flash * 255)));
            if (scope > 0.01f) Scope(hud, scope);
        }
        fade += ((hud->Cine ? 0.0f : 1.0f) - fade) * 0.2f;
        if (inGame && fade > 0.01f) InGame(hud);
        if (hud->CineK > 0.005f) { float bar = 0.105f * H * hud->CineK; Rect(0, 0, W, bar, Color::Black()); Rect(0, H - bar, W, bar, Color::Black()); }
        if (hud->IntroOn) IntroCards(hud);
        if (hud->EndVisible) End(hud);
        else if (hud->MenuVisible) Menu(hud, sim != nullptr && sim->Started);
        sb = nullptr;
    }

    // Shown instead of the game if it hit an error it could not recover from.
    void HudDraw::DrawError(IHudCanvas& canvas, float screenW, float screenH, const std::string& message)
    {
        sb = &canvas;
        W = screenW; H = screenH; U = H / 720.0f;
        float x = 0.08f * W, y = 0.1f * H;
        Text(display, "PAX ROMANA", x, y, 40 * U, HudDrawGold, 0, 0.1f);
        Text(bold, "The game hit an error and had to stop. Please pass on the text below.", x, y + 64 * U, 20 * U, HudDrawBone);
        std::string clean = message;
        for (size_t i = 0; i < clean.size(); i++)
        {
            char ch = clean[i];
            if (ch == '<') clean[i] = '('; else if (ch == '>') clean[i] = ')'; else if (ch == '\r' || ch == '\n' || ch == '\t') clean[i] = ' ';
        }
        Rich(clean, x, y + 110 * U, 15 * U, 0.84f * W, 21 * U, A(HudDrawBone, 0.85f), HudDrawBone);
        sb = nullptr;
    }

    void HudDraw::Scope(Hud* hud, float k)
    {
        // glass: a square mask the height of the screen, black bars either side
        float side = H, x0 = (W - side) / 2;
        Color m = A(Color::White(), k);
        Stretch(HudTex::Scope, (int)x0, 0, (int)side + 1, (int)H, m);
        Rect(0, 0, x0 + 1, H, A(Color::Black(), k)); Rect(x0 + side, 0, W - x0 - side + 1, H, A(Color::Black(), k));
        if (!hud->ScopeOn) return;
        // reticle: 1000 units span 92% of the screen height
        float u = 0.00092f * H, cx = W / 2, cy = H / 2; Color ink(10, 10, 10);
        Rect(cx - 500 * u, cy - 3.5f * u, 350 * u, 7 * u, ink); Rect(cx + 150 * u, cy - 3.5f * u, 350 * u, 7 * u, ink);
        Rect(cx - 3.5f * u, cy + 150 * u, 7 * u, 350 * u, ink);
        float t = M::Max(1, 1.3f * u);
        Rect(cx - 150 * u, cy - t / 2, 144 * u, t, ink); Rect(cx + 6 * u, cy - t / 2, 144 * u, t, ink);
        Rect(cx - t / 2, cy - 500 * u, t, 494 * u, ink); Rect(cx - t / 2, cy + 6 * u, t, 144 * u, ink);
        for (int i = 1; i <= 4; i++)
        {
            float d = (float)(i * 30) * u;
            Dot(cx + d, cy, 2.6f * u, ink); Dot(cx - d, cy, 2.6f * u, ink); Dot(cx, cy - d, 2.6f * u, ink);
            Rect(cx - (float)(9 - i) * u, cy + d - t / 2, (float)((9 - i) * 2) * u, t, ink);
        }
        Dot(cx, cy, 1.6f * u, ink);
        // readouts
        float ry = cy + 0.08f * H, lx = cx - 0.21f * H, rx = cx + 0.21f * H;
        Readout("RANGE", hud->Range > 0 ? std::to_string((int)M::Round((double)hud->Range)) + " m" : std::string("\xE2\x80\x94 m"), lx, ry, 2);
        Readout("ZERO", std::to_string(hud->Zero) + " m", lx, ry + 52 * U, 2);
        Readout("ZOOM", std::to_string(hud->Zoom) + "\xC3\x97", rx, ry, 0);
        Readout("WIND", hud->Wind, rx, ry + 52 * U, 0);
        float bw = 150 * U, by = cy + 0.33f * H;
        Text(ui, "BREATH", cx, by, 11 * U, A(HudDrawBone, 0.7f), 1, 0.26f);
        Rect(cx - bw / 2, by + 18 * U, bw, 3 * U, Color(255, 255, 255, 40));
        Rect(cx - bw / 2, by + 18 * U, bw * hud->Breath, 3 * U, hud->Exhausted ? HudDrawBlood : HudDrawBone);
    }

    void HudDraw::Readout(const std::string& label, const std::string& value, float x, float y, int align)
    {
        Text(ui, label, x, y, 10 * U, A(HudDrawGold, 0.9f), align, 0.3f);
        Text(bold, value, x, y + 13 * U, 21 * U, Color(244, 239, 226), align, 0.05f);
    }

    void HudDraw::InGame(Hud* hud)
    {
        float f = fade, sx = 0.05f * W, sy = 0.06f * H;
        // ---- objective ----
        {
            float x = sx + 14 * U, y = sy;
            Text(ui, "OBJECTIVE", x, y, 13 * U, A(HudDrawGold, f), 0, 0.34f);
            float h = Rich(hud->ObjLine, x, y + 20 * U, 20 * U, 0.34f * W, 25 * U, A(HudDrawBone, f), A(HudDrawBone, f));
            float cy = y + 22 * U + h;
            float w = Text(bold, std::to_string(hud->Kills), x, cy, 34 * U, A(HudDrawBone, f));
            w += Text(ui, "/", x + w + 4 * U, cy + 9 * U, 22 * U, A(HudDrawBone, f * 0.5f)) + 8 * U;
            w += Text(bold, std::to_string(hud->Total), x + w, cy, 34 * U, A(HudDrawBone, f));
            Text(ui, hud->Level == 1 ? "GUARDS DOWN" : "DEFENDERS DOWN", x + w + 12 * U, cy + 16 * U, 13 * U, A(HudDrawBone, f * 0.7f), 0, 0.2f);
            cy += 46 * U;
            int ms = FixedMillisecond >= 0 ? FixedMillisecond : HudDrawMillisecond();
            bool pulse = hud->Alarm && (ms / 350) % 2 == 0;
            Text(ui, hud->Alarm ? "ALARM" : "GARRISON ALERT", x, cy, 11 * U, hud->Alarm ? A(Color(255, 90, 72), f * (pulse ? 0.4f : 1.0f)) : A(HudDrawBone, f * 0.7f), 0, 0.26f);
            Rect(x, cy + 17 * U, 190 * U, 3 * U, Color(255, 255, 255, HudDrawByte(40 * f)));
            Rect(x, cy + 17 * U, 190 * U * hud->Alert / 100.0f, 3 * U, A(HudDrawLerp(HudDrawGold, HudDrawBlood, hud->Alert / 100.0f), f));
            Rect(sx, sy, 2 * U, cy + 20 * U - sy, A(HudDrawGold, f));
        }
        // ---- capture bar ----
        if (hud->CaptureShow)
        {
            float w = M::Min(420 * U, 0.6f * W), x = (W - w) / 2, y = 0.09f * H;
            Text(bold, HudDrawUpper(hud->CaptureText), W / 2, y, 16 * U, A(HudDrawBone, f), 1, 0.2f);
            Rect(x, y + 28 * U, w, 8 * U, Color(10, 9, 7, HudDrawByte(150 * f)));
            Frame(x, y + 28 * U, w, 8 * U, M::Max(1, U), A(Color(120, 220, 255), 0.5f * f));
            Rect(x + U, y + 29 * U, (w - 2 * U) * hud->CaptureProgress, 6 * U, A(HudDrawLerp(HudDrawCyan, Color(184, 241, 255), hud->CaptureProgress), f));
        }
        // ---- feed ----
        {
            float y = sy, right = W - sx;
            for (const FeedEntry& e : hud->FeedList)
            {
                float a = f * (e.Age > 4.2f ? 1 - (e.Age - 4.2f) : 1), slide = (1 - M::Clamp(e.Age / 0.25f)) * 24 * U;
                bool warn = e.Cls == "warn";
                float px = 19 * U, tw = Rich(e.Text, 0, 0, px, 2000, px, Color::White(), Color::White(), false) > 0 ? LastLineWidth(px) : 0;
                float bx = right - tw - 26 * U + slide;
                Rect(bx, y, tw + 26 * U, 34 * U, Color(10, 9, 7, HudDrawByte(150 * a)));
                Rect(right - 2 * U + slide, y, 2 * U, 34 * U, A(warn ? HudDrawBlood : e.Cls == "head" ? HudDrawGold : A(HudDrawGold, 0.55f), a));
                Rich(e.Text, bx + 12 * U, y + 6 * U, px, 2000, px, A(HudDrawBone, a), A(warn ? Color(255, 106, 85) : HudDrawGold, a));
                y += 40 * U;
            }
        }
        // ---- door prompt ----
        if (hud->PromptText.length() > 0)
        {
            float px = 19 * U, kw = M::Max(26 * U, Width(bold, hud->PromptKey, 16 * U) + 14 * U), tw = Width(ui, hud->PromptText, px, 0.1f);
            float w = kw + 10 * U + tw + 40 * U, x = (W - w) / 2, y = H * 0.73f - 42 * U;
            Rect(x, y, w, 42 * U, Color(10, 9, 7, HudDrawByte(160 * f)));
            Frame(x, y, w, 42 * U, M::Max(1, U), A(HudDrawGold, 0.45f * f));
            Rect(x + 20 * U, y + 9 * U, kw, 24 * U, A(HudDrawGold, f));
            Text(bold, hud->PromptKey, x + 20 * U + kw / 2, y + 11.5f * U, 16 * U, A(Color(20, 17, 12), f), 1, 0, false);
            Text(ui, hud->PromptText, x + 30 * U + kw, y + 9 * U, px, A(HudDrawBone, f), 0, 0.1f);
        }
        // ---- hint ----
        if (hud->HintT > 0)
        {
            float a = f * M::Clamp(hud->HintT / 0.6f), px = 19 * U; std::string s = HudDrawUpper(hud->HintText);
            float tw = Width(ui, s, px, 0.14f), w = tw + 36 * U, x = (W - w) / 2, y = H * 0.82f - 40 * U;
            Rect(x, y, w, 40 * U, Color(10, 9, 7, HudDrawByte(140 * a)));
            Frame(x, y, w, 40 * U, M::Max(1, U), A(HudDrawGold, 0.3f * a));
            Text(ui, s, x + 18 * U, y + 8 * U, px, A(HudDrawBone, a), 0, 0.14f);
        }
        // ---- crosshair and hit marker ----
        float cx = W / 2, cyy = H / 2;
        if (hud->Crosshair && !hud->ScopeOn)
        {
            Color c(255, 255, 255, HudDrawByte(217 * f)); float t = M::Max(1.5f, 1.5f * U), l = 9 * U;
            Rect(cx + l, cyy - t / 2, l, t, c); Rect(cx - 2 * l, cyy - t / 2, l, t, c); Rect(cx - t / 2, cyy + l, t, l, c); Rect(cx - t / 2, cyy - 2 * l, t, l, c);
        }
        if (hud->MarkerT > 0)
        {
            float k = hud->MarkerT / 0.35f, s = (1 + 0.5f * M::Clamp((k - 0.7f) / 0.3f)) * U;
            Color c = A(hud->MarkerHead ? Color(255, 74, 56) : Color::White(), k);
            for (int i = 0; i < 4; i++)
            {
                float dx = (i % 2 == 0 ? 1.0f : -1.0f) * 14.5f * s, dy = (i < 2 ? 1.0f : -1.0f) * 9 * s;
                Rot(cx + dx, cyy + dy, 13 * s, 2 * s, (i == 0 || i == 3) ? M::Pi / 4 : -M::Pi / 4, c);
            }
        }
        // ---- ammunition ----
        {
            float right = W - sx, y = H - sy;
            std::string st = hud->Stance == 0 ? "STANDING" : hud->Stance == 1 ? "CROUCHED" : "PRONE";
            float sw = Text(ui, st, right, y - 14 * U, 11 * U, A(HudDrawGold, f), 2, 0.24f);
            Text(ui, "SNIPER RIFLE \xC2\xB7 EXPLOSIVE CHARGES", right - sw - 14 * U, y - 14 * U, 11 * U, A(HudDrawBone, f * 0.7f), 2, 0.24f);
            y -= 22 * U;
            float rw = Text(ui, std::to_string(hud->Reserve), right, y - 34 * U, 28 * U, A(HudDrawBone, f * 0.75f), 2);
            float slw = Text(ui, "/", right - rw - 6 * U, y - 34 * U, 26 * U, A(HudDrawBone, f * 0.5f), 2);
            Text(bold, std::to_string(hud->Mag), right - rw - slw - 12 * U, y - 50 * U, 46 * U, A(HudDrawBone, f), 2);
            y -= 58 * U;
            for (int i = 0; i < 5; i++) Rect(right - (float)((5 - i) * 11) * U + 5 * U, y - 24 * U, 6 * U, 24 * U, i < hud->Mag ? A(Color(216, 178, 104), f) : Color(255, 255, 255, HudDrawByte(36 * f)));
            y -= 32 * U;
            for (int i = 0; i < 8; i++)
            {
                float px = right - (float)((8 - i) * 16) * U + 10.5f * U;
                if (i < hud->Charges) { Dot(px, y - 6 * U, 9 * U, Color(255, 106, 26, HudDrawByte(70 * f))); Dot(px, y - 6 * U, 5.5f * U, A(Color(255, 138, 58), f)); }
                else Dot(px, y - 6 * U, 5.5f * U, Color(255, 255, 255, HudDrawByte(36 * f)));
            }
            if (hud->Status.length() > 0) Text(bold, hud->Status, right, y - 40 * U, 14 * U, A(HudDrawGold, f), 2, 0.3f);
        }
        if (hud->ShowKeys) Keys(hud);
    }

    float HudDraw::LastLineWidth(float px) const
    {
        float w = 0, space = px * 0.24f;
        for (size_t i = 0; i < words.size(); i++) w += words[i].W + (i > 0 && !words[i].Glue ? space : 0);
        return w;
    }

    void HudDraw::Keys(Hud* hud)
    {
        float w = 640 * U, rowH = 31 * U, h = 96 * U + (float)HudDrawKeyRowCount * rowH, x = (W - w) / 2, y = (H - h) / 2;
        Rect(x, y, w, h, Color(12, 10, 8, 225));
        Frame(x, y, w, h, M::Max(1, U), A(HudDrawGold, 0.35f));
        Text(ui, "CONTROLS", x + 32 * U, y + 24 * U, 13 * U, HudDrawGold, 0, 0.34f, false);
        float c1 = x + 32 * U, c2 = x + 290 * U, c3 = x + 470 * U, ty = y + 50 * U;
        Text(ui, "CONTROLLER", c2, ty, 11 * U, HudDrawGold, 0, 0.28f, false); Text(ui, "KEYBOARD / MOUSE", c3, ty, 11 * U, HudDrawGold, 0, 0.28f, false);
        ty += 20 * U;
        for (int i = 0; i < HudDrawKeyRowCount; i++)
        {
            const char* const* row = HudDrawKeyRows[i];
            Rect(x + 32 * U, ty, w - 64 * U, M::Max(1, U), Color(255, 255, 255, 20));
            Text(ui, row[0], c1, ty + 5 * U, 17 * U, A(HudDrawBone, 0.75f), 0, 0, false);
            Text(bold, row[1], c2, ty + 5 * U, 17 * U, HudDrawBone, 0, 0.04f, false);
            Text(ui, row[2], c3, ty + 5 * U, 17 * U, A(HudDrawBone, 0.8f), 0, 0, false);
            ty += rowH;
        }
        Text(ui, hud->IsPad ? "VIEW TO CLOSE" : "H TO CLOSE", W / 2, ty + 6 * U, 12 * U, A(HudDrawBone, 0.7f), 1, 0.2f, false);
    }

    void HudDraw::Veil() { Rect(0, 0, W, H, Color(8, 7, 5, 150)); }

    float HudDraw::Panel(float w, float h)
    {
        float x = (W - w) / 2, y = (H - h) / 2;
        Rect(x, y, w, h, Color(14, 12, 9, 218));
        Frame(x, y, w, h, M::Max(1, U), A(HudDrawGold, 0.28f));
        Frame(x + 6 * U, y + 6 * U, w - 12 * U, h - 12 * U, M::Max(1, U), A(HudDrawGold, 0.12f));
        return y;
    }

    void HudDraw::Button(const std::string& label, float cx, float y, bool enabled)
    {
        float tw = Width(display, label, 16 * U, 0.32f), w = tw + 88 * U, h = 50 * U;
        Rect(cx - w / 2, y, w, h, enabled ? Color(207, 170, 94) : Color(96, 90, 78));
        Text(display, label, cx, y + 15 * U, 16 * U, HudDrawInk, 1, 0.32f, false);
    }

    void HudDraw::Menu(Hud* hud, bool paused)
    {
        Veil();
        float w = 800 * U, h = 600 * U, x = (W - w) / 2, y = Panel(w, h), cx = W / 2, cy = y + 40 * U;
        bool one = hud->Level == 1;
        // the level, with arrows either side when the other one can be chosen from here
        std::string level = one ? "LEVEL ONE \xC2\xB7 BLITZSCHEISS MOUNTAIN" : "LEVEL ZERO \xC2\xB7 BAVARIA \xC2\xB7 SUMMER 1944";
        if (hud->LevelSelect) level = "<   " + level + "   >";
        Text(ui, level, cx, cy, 13 * U, HudDrawGold, 1, 0.34f); cy += 28 * U;
        float t1 = Width(display, "PAX ", 84 * U, 0.1f), t2 = Width(display, "ROMANA", 84 * U, 0.1f), tx = cx - (t1 + t2 - 0.1f * 84 * U) / 2;
        Text(display, "PAX", tx, cy, 84 * U, HudDrawBone, 0, 0.1f); Text(display, "ROMANA", tx + t1, cy, 84 * U, HudDrawGold, 0, 0.1f); cy += 98 * U;
        Color sub = A(HudDrawBone, 0.82f);
        Text(ui, one ? "Under BlitzScheiss Mountain the Reich's centrifuges are spinning. The keys have opened the service lock."
            : "The Reich is enriching uranium-235. The keys to the works lie in the vault of Burg Adlerstein.", cx, cy, 18 * U, sub, 1, 0.02f); cy += 26 * U;
        Text(ui, one ? "Four interlocks guard the hall. Get through them, and leave nothing turning."
            : "You are an agent of the Research and Analysis Wing. One rifle, from the ridge across the river.", cx, cy, 18 * U, sub, 1, 0.02f); cy += 44 * U;
        Rect(x + 52 * U, cy, w - 104 * U, M::Max(1, U), A(HudDrawGold, 0.2f)); cy += 22 * U;
        float colL = x + 52 * U, colW = (w - 104 * U - 34 * U) * 0.535f, colR = colL + colW + 34 * U, colRW = w - 104 * U - 34 * U - colW;
        Text(display, "MISSION", colL, cy, 13 * U, HudDrawGold, 0, 0.3f); Text(display, "CONTROLS", colR, cy, 13 * U, HudDrawGold, 0, 0.3f);
        float ly = cy + 26 * U; Color body = A(HudDrawBone, 0.85f);
        if (one)
        {
            ly += Rich("<b>Destroy the cascade.</b> Solve the four interlocks, clear the centrifuge hall and plant the device at the controls.", colL, ly, 16 * U, colW, 23 * U, body, HudDrawBone) + 8 * U;
            ly += Rich("Then get out through the service tunnel and <b>detonate from outside the mountain</b>.", colL, ly, 16 * U, colW, 23 * U, body, HudDrawBone);
        }
        else
        {
            ly += Rich("<b>Take the keys.</b> Clear every defender inside the castle walls, then crack the strongbox in the vault of the keep.", colL, ly, 16 * U, colW, 23 * U, body, HudDrawBone) + 8 * U;
            ly += Rich("Your rifle fires sniper rounds and <b>explosive charges</b>. A charge kills everything near it and blows doors and the gate off their hinges.", colL, ly, 16 * U, colW, 23 * U, body, HudDrawBone);
        }
        const char* const padList[5] = { "<k>LT</k> scope <k>RT</k> fire <k>RB</k> explosive", "<k>LB</k> run \xC2\xB7 hold breath <k>X</k> reload", one ? "<k>A</k> use: crates, mirrors, doors" : "<k>A</k> doors <k>B</k> crouch", "D-pad zoom and zero", "<k>View</k> all controls <k>Menu</k> pause" };
        const char* const keyList[5] = { "Mouse aim <k>WASD</k> move", "LMB fire <k>G</k> explosive RMB scope", "Wheel zoom <k>Q</k> <k>E</k> zero", "<k>Shift</k> breath <k>R</k> reload <k>O</k> doors", "<k>H</k> all controls \xC2\xB7 Xbox controller works too" };
        const char* const* list = hud->IsPad ? padList : keyList;
        float ry = cy + 26 * U;
        for (int i = 0; i < 5; i++) ry += Rich(list[i], colR, ry, 15 * U, colRW, 29 * U, A(HudDrawBone, 0.9f), HudDrawBone);
        cy = M::Max(ly, ry) + 18 * U;
        Rect(x + 52 * U, cy, w - 104 * U, M::Max(1, U), A(HudDrawGold, 0.2f)); cy += 26 * U;
        Button(hud->Failed ? "FAILED" : !hud->Ready ? "LOADING\xE2\x80\xA6" : paused ? "RESUME" : "TAKE THE SHOT", cx, cy, hud->Ready); cy += 72 * U;
        Rect(cx - 0.3f * w, cy, 0.6f * w, 2 * U, Color(255, 255, 255, 26));
        Rect(cx - 0.3f * w, cy, 0.6f * w * M::Clamp(hud->LoadP), 2 * U, HudDrawGold); cy += 12 * U;
        std::string lt = !hud->Ready ? hud->LoadText : hud->IsPad ? (paused ? "Press A to resume" : "Press A to deploy") : (paused ? "Press Enter or click to resume" : "Press Enter or click to deploy");
        if (hud->Ready && hud->LevelSelect) lt += hud->IsPad ? "  \xC2\xB7  D-pad left / right changes level" : "  \xC2\xB7  Left / right arrow changes level";
        Text(ui, HudDrawUpper(lt), cx, cy, 13 * U, A(HudDrawBone, 0.6f), 1, 0.2f);
    }

    // The Level Zero intro: a title card, then three briefing cards, in the lower part of the picture over the flight.
    void HudDraw::IntroCards(Hud* hud)
    {
        const IntroScript* script = hud->Intro;
        if (script == nullptr) return;
        float t = hud->IntroT, cx = W / 2;
        // open on black, and dip to black at the cuts between shots
        float dark = 1 - M::Smoothstep(0.0f, 1.2f, t);
        for (size_t i = 1; i < script->Cards.size(); i++) dark = M::Max(dark, 1 - M::Clamp(M::Abs(t - script->Cuts[i]) / 0.45f));
        dark = M::Max(dark, M::Smoothstep(script->Length - 0.5f, script->Length, t));
        if (dark > 0.004f) Rect(0, 0, W, H, A(Color::Black(), dark));
        const IntroCard* c = script->At(t);
        if (c != nullptr)
        {
            float a = M::Smoothstep(0, 0.7f, t - c->Start) * M::Smoothstep(0, 0.6f, c->End - t);
            if (c->Title.length() > 0)      // a title card (the C# tested Title against null; here a briefing card has an empty Title)
            {
                float y = 0.36f * H;
                Rect(0, 0, W, H, A(Color::Black(), 0.38f * a));
                Text(ui, c->Kicker, cx, y, 14 * U, A(HudDrawGold, a), 1, 0.36f); y += 34 * U;
                Text(display, c->Title, cx, y, 96 * U, A(HudDrawBone, a), 1, 0.1f); y += 112 * U;
                Rect(cx - 90 * U, y, 180 * U, M::Max(1, U), A(HudDrawGold, 0.6f * a)); y += 18 * U;
                Text(display, c->Sub, cx, y, 26 * U, A(HudDrawGold, a), 1, 0.34f);
            }
            else
            {
                float y = 0.66f * H, w = M::Min(0.8f * W, 900 * U);
                Rect(0, y - 26 * U, W, 150 * U, Color(6, 6, 5, HudDrawByte(120 * a)));
                Text(ui, c->Kicker, cx, y - 8 * U, 13 * U, A(HudDrawGold, a), 1, 0.36f); y += 22 * U;
                for (const std::string& line : c->Lines) y += Rich(line, cx - w / 2, y, 25 * U, w, 34 * U, A(HudDrawBone, a), A(HudDrawGold, a), true, 1);
            }
        }
        if (t > 1.5f) Text(ui, hud->IsPad ? "A  SKIP" : "ENTER  SKIP", W - 0.05f * W, H - 0.06f * H - 14 * U, 12 * U, A(HudDrawBone, 0.55f), 2, 0.26f);
    }

    void HudDraw::End(Hud* hud)
    {
        Veil();
        const EndStats& s = hud->Stats; bool win = hud->Win;
        float w = 800 * U, h = 540 * U, x = (W - w) / 2, y = Panel(w, h), cx = W / 2, cy = y + 40 * U;
        bool one = hud->Level == 1;
        Text(ui, std::string(one ? "LEVEL ONE " : "LEVEL ZERO ") + (win ? "COMPLETE" : "FAILED"), cx, cy, 13 * U, HudDrawGold, 1, 0.34f); cy += 30 * U;
        Text(display, !win ? "MISSION FAILED" : one ? "THE CASCADE IS GONE" : "THE KEYS ARE YOURS", cx, cy, 48 * U, HudDrawBone, 1, 0.06f); cy += 66 * U;
        Text(ui, !win ? (one ? "The centrifuges are still turning under the mountain." : "The garrison still holds the castle, and the keys with it.")
            : one ? "Every centrifuge under BlitzScheiss Mountain is scrap. The Reich will enrich nothing here."
            : "The gates of the U-235 enrichment zone will open for you. Level One: go in, and break it from the inside.", cx, cy, 18 * U, A(HudDrawBone, 0.82f), 1, 0.02f); cy += 44 * U;
        Rect(x + 52 * U, cy, w - 104 * U, M::Max(1, U), A(HudDrawGold, 0.2f)); cy += 24 * U;
        int acc = s.Shots > 0 ? (int)M::Round((double)(100.0f * (float)s.Hits / (float)s.Shots)) : 0;
        int mm = (int)(s.Time / 60), ss = (int)std::fmod(s.Time, 60.0f);
        const int statCount = 7;
        const std::string st[statCount][2] =
        {
            { std::to_string(s.Kills) + "/" + std::to_string(s.Total), one ? "GUARDS" : "DEFENDERS" }, { std::to_string(acc) + "%", "ACCURACY" }, { std::to_string(s.Heads), "HEADSHOTS" },
            { std::to_string((int)M::Round((double)s.Longest)) + " m", "LONGEST SHOT" }, { std::to_string(mm) + ":" + (ss < 10 ? "0" : "") + std::to_string(ss), "TIME" }, { std::to_string(s.Alarms), "ALARMS RAISED" },
            { std::to_string(s.Charges), "CHARGES USED" },
        };
        float cw = (w - 104 * U) / 4;
        for (int i = 0; i < statCount; i++)
        {
            float px = x + 52 * U + cw * (float)(i % 4) + cw / 2, py = cy + (float)(i / 4) * 74 * U;
            Text(bold, st[i][0], px, py, 34 * U, HudDrawBone, 1); Text(ui, st[i][1], px, py + 40 * U, 11 * U, A(HudDrawBone, 0.65f), 1, 0.26f);
        }
        cy += 150 * U;
        Rect(x + 52 * U, cy, w - 104 * U, M::Max(1, U), A(HudDrawGold, 0.2f)); cy += 22 * U;
        std::string rating = !win ? "\xE2\x80\x94" : acc >= 85 && s.Alarms == 0 ? "CHHAYA \xC2\xB7 THE SHADOW" : acc >= 65 ? "NISHANEBAAZ \xC2\xB7 MARKSMAN" : "RANGROOT \xC2\xB7 RECRUIT";
        Text(display, rating, cx, cy, 15 * U, HudDrawGold, 1, 0.24f); cy += 40 * U;
        Button(win && !one ? "ON TO LEVEL ONE" : "DEPLOY AGAIN", cx, cy, true); cy += 62 * U;
        Text(ui, hud->IsPad ? "PRESS A" : "PRESS ENTER", cx, cy, 13 * U, A(HudDrawBone, 0.7f), 1, 0.26f);
    }
}
