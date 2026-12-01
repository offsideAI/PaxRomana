// Ported from Game/Textures.cs of the C# edition.
// Procedural textures and the baked fonts. Everything is generated in memory at load: there are no image assets.
#include "PaxTextures.h"
#include "PaxFontData.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace pax
{
    // ---------------------------------------------------------------------------------------------------------
    // Unpacking the font data. The C# uses Convert.FromBase64String, GZipStream and BinaryReader; here the same
    // three steps are written out, so the core needs no library beyond the standard one.
    // ---------------------------------------------------------------------------------------------------------
    namespace
    {
        // (int)Math.Round(x) of the C#: to the nearest whole number, halves to the even one.
        int TexRound(float x) { return (int)M::Round((double)x); }

        // All the chunks, decoded as one base64 text.
        void TexBase64(std::vector<uint8_t>& dst)
        {
            uint32_t acc = 0; int bits = 0;
            for (int c = 0; c < FontData::ChunkCount; c++)
                for (const char* p = FontData::Chunks[c]; *p != 0; p++)
                {
                    char ch = *p; int v;
                    if (ch >= 'A' && ch <= 'Z') v = ch - 'A';
                    else if (ch >= 'a' && ch <= 'z') v = ch - 'a' + 26;
                    else if (ch >= '0' && ch <= '9') v = ch - '0' + 52;
                    else if (ch == '+') v = 62;
                    else if (ch == '/') v = 63;
                    else continue;                                  // padding
                    acc = (acc << 6) | (uint32_t)v; bits += 6;
                    if (bits >= 8) { bits -= 8; dst.push_back((uint8_t)((acc >> bits) & 255u)); }
                }
        }

        // DEFLATE (RFC 1951). Bits are read from the low end of each byte.
        struct TexBits
        {
            const uint8_t* Src; size_t N, Pos; uint32_t Buf; int Cnt; bool Bad;
        };

        int TexGetBits(TexBits& s, int need)
        {
            uint32_t val = s.Buf;
            while (s.Cnt < need)
            {
                if (s.Pos >= s.N) { s.Bad = true; return 0; }
                val |= (uint32_t)s.Src[s.Pos++] << s.Cnt; s.Cnt += 8;
            }
            s.Buf = val >> need; s.Cnt -= need;
            return (int)(val & ((1u << need) - 1u));
        }

        // A canonical Huffman code: how many codes there are of each length, and the symbols in code order.
        struct TexHuff { int Count[16]; int Symbol[288]; };

        void TexHuffBuild(TexHuff& h, const int* length, int n)
        {
            int offs[16];
            for (int len = 0; len < 16; len++) h.Count[len] = 0;
            for (int sym = 0; sym < n; sym++) h.Count[length[sym]]++;
            offs[1] = 0;
            for (int len = 1; len < 15; len++) offs[len + 1] = offs[len] + h.Count[len];
            for (int sym = 0; sym < n; sym++) if (length[sym] != 0) h.Symbol[offs[length[sym]]++] = sym;
        }

        int TexHuffDecode(TexBits& s, const TexHuff& h)
        {
            int code = 0, first = 0, idx = 0;
            for (int len = 1; len <= 15; len++)
            {
                code |= TexGetBits(s, 1);
                int count = h.Count[len];
                if (code - count < first) return h.Symbol[idx + (code - first)];
                idx += count; first += count; first <<= 1; code <<= 1;
            }
            return -1;
        }

        const int TexLenBase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
        const int TexLenExtra[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
        const int TexDistBase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
        const int TexDistExtra[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
        const int TexCodeOrder[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };

        // Appends the inflated data to dst. False if the stream is damaged.
        bool TexInflate(const uint8_t* src, size_t n, std::vector<uint8_t>& dst)
        {
            TexBits s = { src, n, 0, 0, 0, false };
            TexHuff lit, dist;
            for (;;)
            {
                int last = TexGetBits(s, 1), type = TexGetBits(s, 2);
                if (s.Bad) return false;
                if (type == 0)                                      // stored
                {
                    s.Buf = 0; s.Cnt = 0;                           // the rest of the current byte is skipped
                    if (s.Pos + 4 > s.N) return false;
                    size_t len = (size_t)src[s.Pos] | ((size_t)src[s.Pos + 1] << 8), inv = (size_t)src[s.Pos + 2] | ((size_t)src[s.Pos + 3] << 8);
                    if ((len ^ inv) != 0xFFFFu) return false;
                    s.Pos += 4;
                    if (s.Pos + len > s.N) return false;
                    dst.insert(dst.end(), src + s.Pos, src + s.Pos + len);
                    s.Pos += len;
                }
                else if (type == 1 || type == 2)
                {
                    int lengths[320];
                    if (type == 1)                                  // the fixed codes
                    {
                        int sym = 0;
                        for (; sym < 144; sym++) lengths[sym] = 8;
                        for (; sym < 256; sym++) lengths[sym] = 9;
                        for (; sym < 280; sym++) lengths[sym] = 7;
                        for (; sym < 288; sym++) lengths[sym] = 8;
                        TexHuffBuild(lit, lengths, 288);
                        for (sym = 0; sym < 30; sym++) lengths[sym] = 5;
                        TexHuffBuild(dist, lengths, 30);
                    }
                    else                                            // codes described in the stream
                    {
                        int nlen = TexGetBits(s, 5) + 257, ndist = TexGetBits(s, 5) + 1, ncode = TexGetBits(s, 4) + 4;
                        if (s.Bad || nlen > 286 || ndist > 30) return false;
                        int cl[19];
                        for (int i = 0; i < 19; i++) cl[i] = 0;
                        for (int i = 0; i < ncode; i++) cl[TexCodeOrder[i]] = TexGetBits(s, 3);
                        TexHuff lencode;
                        TexHuffBuild(lencode, cl, 19);
                        int idx = 0;
                        while (idx < nlen + ndist)
                        {
                            int sym = TexHuffDecode(s, lencode);
                            if (sym < 0 || s.Bad) return false;
                            if (sym < 16) lengths[idx++] = sym;
                            else
                            {
                                int prev = 0, rep;
                                if (sym == 16) { if (idx == 0) return false; prev = lengths[idx - 1]; rep = 3 + TexGetBits(s, 2); }
                                else if (sym == 17) rep = 3 + TexGetBits(s, 3);
                                else rep = 11 + TexGetBits(s, 7);
                                if (idx + rep > nlen + ndist) return false;
                                for (; rep > 0; rep--) lengths[idx++] = prev;
                            }
                        }
                        if (s.Bad || lengths[256] == 0) return false;
                        TexHuffBuild(lit, lengths, nlen);
                        TexHuffBuild(dist, lengths + nlen, ndist);
                    }
                    for (;;)
                    {
                        int sym = TexHuffDecode(s, lit);
                        if (sym < 0 || s.Bad) return false;
                        if (sym < 256) dst.push_back((uint8_t)sym);
                        else if (sym == 256) break;
                        else
                        {
                            sym -= 257;
                            if (sym >= 29) return false;
                            int len = TexLenBase[sym] + TexGetBits(s, TexLenExtra[sym]);
                            int ds = TexHuffDecode(s, dist);
                            if (ds < 0 || ds >= 30) return false;
                            size_t back = (size_t)(TexDistBase[ds] + TexGetBits(s, TexDistExtra[ds]));
                            if (s.Bad || back > dst.size()) return false;
                            size_t from = dst.size() - back;
                            for (int k = 0; k < len; k++) { uint8_t v = dst[from + (size_t)k]; dst.push_back(v); }     // may overlap itself
                        }
                    }
                }
                else return false;
                if (last != 0) break;
            }
            return true;
        }

        // A gzip file (RFC 1952) holding one DEFLATE stream. The CRC is not checked, the length is.
        bool TexGunzip(const std::vector<uint8_t>& gz, std::vector<uint8_t>& dst)
        {
            size_t n = gz.size();
            if (n < 18 || gz[0] != 0x1F || gz[1] != 0x8B || gz[2] != 8) return false;
            int flags = gz[3]; size_t pos = 10;
            if ((flags & 4) != 0) { if (pos + 2 > n) return false; pos += 2 + ((size_t)gz[pos] | ((size_t)gz[pos + 1] << 8)); }      // extra field
            if ((flags & 8) != 0) { while (pos < n && gz[pos] != 0) pos++; pos++; }                                                  // file name
            if ((flags & 16) != 0) { while (pos < n && gz[pos] != 0) pos++; pos++; }                                                 // comment
            if ((flags & 2) != 0) pos += 2;                                                                                          // header CRC
            if (pos + 8 > n) return false;
            size_t size = (size_t)gz[n - 4] | ((size_t)gz[n - 3] << 8) | ((size_t)gz[n - 2] << 16) | ((size_t)gz[n - 1] << 24);
            dst.reserve(size);
            if (!TexInflate(gz.data() + pos, n - pos - 8, dst)) return false;
            return dst.size() == size;
        }

        // BinaryReader of the C#: little-endian values read one after another. Reading past the end sets Bad and gives 0.
        struct TexReader
        {
            const std::vector<uint8_t>& Raw; size_t Pos = 0; bool Bad = false;
            explicit TexReader(const std::vector<uint8_t>& raw) : Raw(raw) {}
            int ReadByte() { if (Pos >= Raw.size()) { Bad = true; return 0; } return Raw[Pos++]; }
            int ReadUInt16() { int lo = ReadByte(), hi = ReadByte(); return lo | (hi << 8); }
            int ReadInt16() { return (int)(int16_t)(uint16_t)ReadUInt16(); }
            float ReadSingle()
            {
                uint32_t lo = (uint32_t)ReadUInt16(), hi = (uint32_t)ReadUInt16(), u = lo | (hi << 16);
                float f; std::memcpy(&f, &u, sizeof f); return f;
            }
        };

        std::vector<FontFace> TexLoadFonts()
        {
            std::vector<FontFace> fonts;
            std::vector<uint8_t> packed, raw;
            TexBase64(packed);
            if (TexGunzip(packed, raw))
            {
                TexReader r(raw);
                int n = r.ReadByte();
                for (int i = 0; i < n; i++)
                {
                    FontFace f;
                    int nameLen = r.ReadByte();
                    for (int k = 0; k < nameLen; k++) f.Name.push_back((char)r.ReadByte());
                    f.Size = r.ReadUInt16(); f.Ascent = r.ReadUInt16(); f.Descent = r.ReadUInt16(); f.W = r.ReadUInt16(); f.H = r.ReadUInt16();
                    int count = r.ReadUInt16();
                    for (int k = 0; k < count && !r.Bad; k++)
                    {
                        int ch = r.ReadUInt16();
                        Glyph g;
                        g.X = r.ReadUInt16(); g.Y = r.ReadUInt16(); g.W = r.ReadUInt16(); g.H = r.ReadUInt16();
                        g.XOff = r.ReadInt16(); g.YOff = r.ReadInt16(); g.Adv = r.ReadSingle();
                        f.Glyphs[ch] = g;
                    }
                    size_t bytes = (size_t)f.W * (size_t)f.H;
                    if (r.Bad || r.Pos + bytes > raw.size()) break;
                    f.Alpha.assign(raw.begin() + (std::ptrdiff_t)r.Pos, raw.begin() + (std::ptrdiff_t)(r.Pos + bytes));
                    r.Pos += bytes;
                    fonts.push_back(f);
                }
            }
            // The data is part of the program, so this cannot happen; but Get must always have a face to give.
            if (fonts.empty()) { FontFace none; none.Size = 1; fonts.push_back(none); }
            return fonts;
        }
    }

    // ---------------------------------------------------------------------------------------------------------
    // FontFace
    // ---------------------------------------------------------------------------------------------------------
    std::vector<int> FontFace::CodePoints(const std::string& s)
    {
        std::vector<int> cps; cps.reserve(s.size());
        size_t n = s.size();
        for (size_t i = 0; i < n;)
        {
            int b = (uint8_t)s[i], cp = 0xFFFD, extra = 0;         // a damaged sequence becomes U+FFFD, which no font has
            if (b < 0x80) cp = b;
            else if ((b & 0xE0) == 0xC0) { cp = b & 0x1F; extra = 1; }
            else if ((b & 0xF0) == 0xE0) { cp = b & 0x0F; extra = 2; }
            else if ((b & 0xF8) == 0xF0) { cp = b & 0x07; extra = 3; }
            i++;
            for (; extra > 0; extra--)
            {
                if (i >= n || ((uint8_t)s[i] & 0xC0) != 0x80) { cp = 0xFFFD; break; }
                cp = (cp << 6) | ((uint8_t)s[i] & 0x3F); i++;
            }
            cps.push_back(cp);
        }
        return cps;
    }

    float FontFace::Measure(const std::string& s, float px) const
    {
        float k = px / (float)Size, w = 0;
        for (int ch : CodePoints(s)) { auto it = Glyphs.find(ch); if (it != Glyphs.end()) w += it->second.Adv; }
        return w * k;
    }

    FontFace* FontFace::Get(const std::string& name)
    {
        static std::vector<FontFace> all = TexLoadFonts();
        for (FontFace& f : all) if (f.Name == name) return &f;
        return &all[0];
    }

    // ---------------------------------------------------------------------------------------------------------
    // Canvas
    // ---------------------------------------------------------------------------------------------------------
    Canvas::Canvas(int w, int h, Color clear) : T(w, h) { for (size_t i = 0; i < T.Px.size(); i++) T.Px[i] = clear; }

    void Canvas::Blend(int x, int y, float r, float g, float b, float a)
    {
        if (x < 0 || y < 0 || x >= T.W || y >= T.H || a <= 0) return;
        if (a > 1) a = 1;
        Color d = T.Px[y * T.W + x];
        float da = (float)d.A / 255.0f, oa = a + da * (1 - a);
        if (oa <= 0) return;
        float k = da * (1 - a);
        T.Px[y * T.W + x] = Color(
            (int)(uint8_t)M::Clamp((r * 255 * a + (float)d.R * k) / oa, 0, 255), (int)(uint8_t)M::Clamp((g * 255 * a + (float)d.G * k) / oa, 0, 255),
            (int)(uint8_t)M::Clamp((b * 255 * a + (float)d.B * k) / oa, 0, 255), (int)(uint8_t)M::Clamp(oa * 255, 0, 255));
    }

    void Canvas::Rect(float x, float y, float w, float h, Vector3 c, float a)
    {
        int x0 = TexRound(x), y0 = TexRound(y), x1 = TexRound(x + w), y1 = TexRound(y + h);
        for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) Blend(i, j, c.X, c.Y, c.Z, a);
    }

    void Canvas::Ellipse(float cx, float cy, float rx, float ry, float rot, Vector3 c, float a)
    {
        float rm = M::Max(rx, ry) + 1, cs = M::Cos(rot), sn = M::Sin(rot);
        for (int j = (int)(cy - rm); j <= (int)(cy + rm); j++)
            for (int i = (int)(cx - rm); i <= (int)(cx + rm); i++)
            {
                float dx = (float)i + 0.5f - cx, dy = (float)j + 0.5f - cy;
                float u = (dx * cs + dy * sn) / rx, v = (-dx * sn + dy * cs) / ry;
                float d = M::Sqrt(u * u + v * v);
                float cov = M::Clamp((1 - d) * M::Min(rx, ry) + 0.5f);
                if (cov > 0) Blend(i, j, c.X, c.Y, c.Z, a * cov);
            }
    }

    void Canvas::Line(float x0, float y0, float x1, float y1, float width, Vector3 c, float a)
    {
        float hw = width / 2, dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy;
        int ax = (int)(M::Min(x0, x1) - hw - 1), bx = (int)(M::Max(x0, x1) + hw + 1), ay = (int)(M::Min(y0, y1) - hw - 1), by = (int)(M::Max(y0, y1) + hw + 1);
        for (int j = ay; j <= by; j++)
            for (int i = ax; i <= bx; i++)
            {
                float px = (float)i + 0.5f - x0, py = (float)j + 0.5f - y0;
                float t = len2 > 0 ? M::Clamp((px * dx + py * dy) / len2) : 0;
                float d = M::Hypot(px - dx * t, py - dy * t);
                float cov = M::Clamp(hw - d + 0.5f);
                if (cov > 0) Blend(i, j, c.X, c.Y, c.Z, a * cov);
            }
    }

    // convex or concave polygon, even-odd fill
    void Canvas::Poly(const std::vector<float>& xy, Vector3 c, float a)
    {
        int n = (int)xy.size() / 2;
        float minY = 1e9f, maxY = -1e9f;
        for (int i = 0; i < n; i++) { minY = M::Min(minY, xy[i * 2 + 1]); maxY = M::Max(maxY, xy[i * 2 + 1]); }
        std::vector<float> xs;
        for (int j = (int)minY; j <= (int)maxY; j++)
        {
            float y = (float)j + 0.5f; xs.clear();
            for (int i = 0; i < n; i++)
            {
                float ax = xy[i * 2], ay = xy[i * 2 + 1], bx = xy[((i + 1) % n) * 2], by = xy[((i + 1) % n) * 2 + 1];
                if ((ay <= y && by > y) || (by <= y && ay > y)) xs.push_back(ax + (y - ay) / (by - ay) * (bx - ax));
            }
            std::sort(xs.begin(), xs.end());
            for (int k = 0; k + 1 < (int)xs.size(); k += 2)
                for (int i = TexRound(xs[k]); i < TexRound(xs[k + 1]); i++) Blend(i, j, c.X, c.Y, c.Z, a);
        }
    }

    // text centred on cx with its baseline at y
    void Canvas::Text(const FontFace* f, const std::string& s, float cx, float baseline, float px, Vector3 c)
    {
        float k = px / (float)f->Size, x = cx - f->Measure(s, px) / 2;
        for (int ch : FontFace::CodePoints(s))
        {
            auto it = f->Glyphs.find(ch);
            if (it == f->Glyphs.end()) continue;
            const Glyph& g = it->second;
            int w = (int)std::ceil((double)((float)g.W * k)), h = (int)std::ceil((double)((float)g.H * k));
            float ox = x + (float)g.XOff * k, oy = baseline - (float)f->Ascent * k + (float)g.YOff * k;
            for (int j = 0; j < h; j++)
                for (int i = 0; i < w; i++)
                {
                    int sx = M::MinI(g.W - 1, (int)((float)i / k)), sy = M::MinI(g.H - 1, (int)((float)j / k));
                    float al = (float)f->Alpha[(g.Y + sy) * f->W + g.X + sx] / 255.0f;
                    if (al > 0) Blend((int)ox + i, (int)oy + j, c.X, c.Y, c.Z, al);
                }
            x += g.Adv * k;
        }
    }

    // ---------------------------------------------------------------------------------------------------------
    // Textures. The makers are private statics of Textures in the C#; here they are local to this file.
    // ---------------------------------------------------------------------------------------------------------
    namespace
    {
        // fn(u, v, r, g, b, h) gives a colour and a height; the height is turned into a little baked relief, lit from the upper left.
        template <class Fn> Tex* TexGen(int size, Fn fn, float relief)
        {
            Tex* t = new Tex(size, size);
            std::vector<float> hgt((size_t)(size * size)), col((size_t)(size * size * 3));
            for (int y = 0; y < size; y++)
                for (int x = 0; x < size; x++)
                {
                    float r = 0, g = 0, b = 0, h = 0;
                    fn((float)x / (float)size, (float)y / (float)size, r, g, b, h);
                    int i = y * size + x;
                    col[i * 3] = r; col[i * 3 + 1] = g; col[i * 3 + 2] = b; hgt[i] = h;
                }
            for (int y = 0; y < size; y++)
            {
                int yu = ((y - 1 + size) % size) * size, yd = ((y + 1) % size) * size;
                for (int x = 0; x < size; x++)
                {
                    int xl = (x - 1 + size) % size, xr = (x + 1) % size, i = y * size + x;
                    float dx = hgt[y * size + xr] - hgt[y * size + xl], dy = hgt[yd + x] - hgt[yu + x];
                    float k = M::Clamp(1 - (dx + dy) * relief, 0.45f, 1.6f);
                    t->Px[i] = M::Col(col[i * 3] * k, col[i * 3 + 1] * k, col[i * 3 + 2] * k);
                }
            }
            return t;
        }

        float TexH(int a, int b, int s) { return (float)Noise::Hash2(a, b, s); }

        // Ashlar courses; tinted limestone grey, cream or brick red by the material that uses it. One tile = 4 m.
        Tex* TexMakeStone(int size)
        {
            const int rows = 12;
            return TexGen(size, [size](float u, float v, float& r, float& g, float& b, float& h)
            {
                int row = (int)std::floor((double)(v * (float)rows)); float fv = v * (float)rows - (float)row;
                int cols = TexH(row, 3, 5) > 0.5f ? 7 : 5;
                float bu = u * (float)cols + TexH(row, 7, 5);
                int colI = (int)std::floor((double)bu); float fu = bu - (float)colI;
                float id = TexH(((colI % cols) + cols) % cols, row, 9);
                float ex = M::Min(fu, 1 - fu) / (float)cols * (float)size, ey = M::Min(fv, 1 - fv) / (float)rows * (float)size;
                float e = M::Min(ex, ey);
                float mortar = M::Smoothstep(1.2f, 4.5f, e * 1024.0f / (float)size);
                float grain = Noise::Fbm(u * 48, v * 48, 3, 21, 48);
                float stain = Noise::Fbm(u * 3, v * 5, 4, 31, 3);
                float drip = Noise::Fbm(u * 24, v * 2, 2, 41, 2);
                float k = (0.82f + id * 0.3f) * (0.86f + grain * 0.28f) * (0.72f + stain * 0.4f) * (0.9f + drip * 0.14f);
                r = 0.80f * k; g = 0.735f * k; b = 0.615f * k;
                if (id > 0.82f) { r *= 0.9f; g *= 0.92f; b *= 0.98f; }
                float m = 1 - mortar;
                r = r * mortar + 0.42f * m; g = g * mortar + 0.37f * m; b = b * mortar + 0.3f * m;
                h = mortar * (0.75f + id * 0.25f) + grain * 0.22f;
            }, 0.55f);
        }

        Tex* TexMakeSlate(int size)
        {
            const int rows = 12, cols = 9;
            return TexGen(size, [](float u, float v, float& r, float& g, float& b, float& h)
            {
                int row = (int)std::floor((double)(v * (float)rows)); float fv = v * (float)rows - (float)row;
                float bu = u * (float)cols + (float)(row % 2) * 0.5f;
                int colI = (int)std::floor((double)bu); float fu = bu - (float)colI;
                float id = TexH(((colI % cols) + cols) % cols, row, 13);
                float gap = M::Smoothstep(0.0f, 0.06f, M::Min(fu, 1 - fu));
                float lip = M::Smoothstep(0.0f, 0.12f, 1 - fv);
                float n = Noise::Fbm(u * 30, v * 30, 3, 5, 30);
                float k = (0.7f + id * 0.55f) * (0.85f + n * 0.3f) * (0.55f + 0.45f * gap) * (0.6f + 0.4f * lip) * 2.6f;
                r = 0.23f * k; g = 0.265f * k; b = 0.33f * k; h = fv * 0.8f * gap + n * 0.1f;
            }, 0.25f);
        }

        // Ground cover: a light, mottled pattern of clumps and blades, multiplied by the terrain's vertex colours.
        Tex* TexMakeGround(int size)
        {
            return TexGen(size, [](float u, float v, float& r, float& g, float& b, float& h)
            {
                float n = Noise::Fbm(u * 6, v * 6, 4, 3, 6), s = Noise::Fbm(u * 48, v * 48, 2, 8, 48), f = Noise::Fbm(u * 110, v * 110, 2, 18, 110);
                float k = 0.72f + n * 0.2f + s * 0.16f + f * 0.12f;
                r = k * (0.98f + n * 0.06f); g = k; b = k * (0.96f - n * 0.05f); h = n * 0.4f + s * 0.4f + f * 0.4f;
            }, 0.7f);
        }

        Tex* TexMakeRock(int size)
        {
            return TexGen(size, [](float u, float v, float& r, float& g, float& b, float& h)
            {
                float gg = Noise::Fbm(u * 6, v * 6, 5, 4, 6);
                float cr = std::fabs(Noise::Fbm(u * 5 + gg * 0.6f, v * 5, 4, 14, 5) - 0.5f) * 2;
                float crack = M::Smoothstep(0.0f, 0.07f, cr);
                float k = (0.55f + 0.7f * gg) * (0.55f + 0.45f * crack);
                r = 0.6f * k; g = 0.56f * k; b = 0.5f * k; h = gg * crack;
            }, 0.8f);
        }

        Tex* TexMakeBark(int size)
        {
            return TexGen(size, [](float u, float v, float& r, float& g, float& b, float& h)
            {
                float n = Noise::Fbm(u * 10, v * 2, 4, 2, 2);
                float ridge = std::fabs(M::Sin((u * 14 + n * 2.5f) * M::Pi));
                float k = 0.45f + ridge * 0.6f + Noise::Fbm(u * 40, v * 40, 2, 9, 40) * 0.2f;
                r = 0.30f * k; g = 0.24f * k; b = 0.18f * k; h = ridge;
            }, 0.4f);
        }

        Tex* TexMakeTimber(int size)
        {
            return TexGen(size, [](float u, float v, float& r, float& g, float& b, float& h)
            {
                float w = Noise::Fbm(u * 3, v * 14, 4, 52, 3);
                float k = (0.6f + 0.5f * w + 0.25f * std::fabs(M::Sin(u * M::Pi * 8))) * 1.5f;
                r = 0.36f * k; g = 0.27f * k; b = 0.18f * k; h = w;
            }, 0.5f);
        }

        Tex* TexMakeLeather(int size)
        {
            return TexGen(size, [](float u, float v, float& r, float& g, float& b, float& h)
            {
                float n = Noise::Fbm(u * 6, v * 6, 4, 33, 6), w = Noise::Fbm(u * 90, v * 90, 2, 43, 90);
                float seam = M::Smoothstep(0.0f, 0.02f, std::fabs(std::fmod(u * 4, 1.0f) - 0.5f));
                float k = (0.75f + n * 0.4f) * (0.9f + w * 0.2f) * (0.7f + 0.3f * seam);
                r = 0.66f * k; g = 0.56f * k; b = 0.42f * k; h = n * 0.5f + w * 0.5f;
            }, 0.4f);
        }

        // ripples on the river: a brightness pattern multiplied into the water colour
        Tex* TexMakeWater(int size)
        {
            return TexGen(size, [](float u, float v, float& r, float& g, float& b, float& h)
            {
                h = Noise::Fbm(u * 8, v * 8, 4, 77, 8);
                float k = 0.78f + 0.3f * Noise::Fbm(u * 16, v * 5, 3, 78, 1);
                r = g = b = k;
            }, 2.2f);
        }

        // sunlit leaves: a share of each sprite is pulled towards a bright yellow-green
        Vector3 TexFrost(Vector3 c, float k) { return Vector3::Lerp(c, Vector3(0.56f, 0.70f, 0.24f), k * 0.55f); }

        float TexHue(float p, float q, float t)
        {
            if (t < 0) t += 1;
            if (t > 1) t -= 1;
            if (t < 1.0f / 6) return p + (q - p) * 6 * t;
            if (t < 0.5f) return q;
            if (t < 2.0f / 3) return p + (q - p) * (2.0f / 3 - t) * 6;
            return p;
        }

        Vector3 TexHsl(float h, float s, float l)
        {
            h = std::fmod(std::fmod(h, 360.0f) + 360, 360.0f) / 360.0f; s /= 100; l /= 100;
            float q = l < 0.5f ? l * (1 + s) : l + s - l * s, p = 2 * l - q;
            return Vector3(TexHue(p, q, h + 1.0f / 3), TexHue(p, q, h), TexHue(p, q, h - 1.0f / 3));
        }

        // Three foliage sprites side by side in one 1024 x 256 atlas: broadleaf, pine needles, cypress. The fourth tile is unused.
        // (Where the C# draws several random numbers inside one call, they are drawn into locals first, in the same
        // order: C++ does not fix the order in which the arguments of a call are worked out.)
        Tex* TexMakeLeaves()
        {
            const int S = 256;
            Canvas c(S * 4, S, Color(58, 92, 40, 0));
            for (int kind = 0; kind < 3; kind++)
            {
                Mulberry r((uint32_t)(kind + 1));
                float ox = (float)(kind * S);
                if (kind == 1)
                {
                    for (int i = 0; i < 30; i++)
                    {
                        float a = r.Next() * M::Tau, d = M::Sqrt(r.Next()) * 88, cx = (float)(S / 2) + M::Cos(a) * d, cy = (float)(S / 2) + M::Sin(a) * d;
                        for (int k = 0; k < 26; k++)
                        {
                            float an = r.Next() * M::Tau, len = 18 + r.Next() * 24;
                            float hh = 92 + r.Next() * 30, hs = 34 + r.Next() * 20, hl = 15 + r.Next() * 16, fk = 0.18f + r.Next() * 0.3f;
                            Vector3 col = TexFrost(TexHsl(hh, hs, hl), fk);
                            float lw = 1.6f + r.Next();
                            c.Line(ox + cx, cy, ox + cx + M::Cos(an) * len, cy + M::Sin(an) * len, lw, col);
                        }
                    }
                }
                else
                {
                    float hue = kind == 2 ? 105.0f : 78.0f;
                    for (int i = 0; i < 120; i++)
                    {
                        float a = r.Next() * M::Tau, d = M::Pow(r.Next(), 0.6f) * 104;
                        float x = (float)(S / 2) + M::Cos(a) * d, y = (float)(S / 2) + M::Sin(a) * d;
                        float light = kind == 2 ? 12 + r.Next() * 14 : 20 + r.Next() * 20 + (float)(i > 80 ? 6 : 0);
                        float hh = hue + r.Next() * 34, hs = 44 + r.Next() * 24, fk = (kind == 2 ? 0.15f : 0.3f) + r.Next() * 0.35f;
                        Vector3 col = TexFrost(TexHsl(hh, hs, light), fk);
                        float rx = 9 + r.Next() * 8, ry = 4.5f + r.Next() * 4, rot = r.Next() * 3.14f;
                        c.Ellipse(ox + x, y, rx, ry, rot, col);
                    }
                }
            }
            c.T.Repeat = false;
            return new Tex(std::move(c.T));
        }

        // Is the point (in units of one arm width, origin at the centre, y up) inside the emblem?
        bool TexEmblem(float x, float y)
        {
            if (!Config::HISTORICAL_INSIGNIA)
                return (std::fabs(x) < 0.6f && std::fabs(y) < 2.3f) || (std::fabs(y) < 0.6f && std::fabs(x) < 2.3f);      // plain cross
            const float c = 0.70710678f;
            float u = (x + y) * c, v = (y - x) * c;                  // turn the figure onto its point
            if (std::fabs(u) < 0.5f && std::fabs(v) < 2.5f) return true;
            if (std::fabs(v) < 0.5f && std::fabs(u) < 2.5f) return true;
            if (v > 1.5f && v < 2.5f && u > 0 && u < 2.5f) return true;        // top arm, hooked right
            if (u > 1.5f && u < 2.5f && v < 0 && v > -2.5f) return true;       // right arm, hooked down
            if (v < -1.5f && v > -2.5f && u < 0 && u > -2.5f) return true;     // bottom arm, hooked left
            if (u < -1.5f && u > -2.5f && v > 0 && v < 2.5f) return true;      // left arm, hooked up
            return false;
        }

        // The garrison's flag: a red field with a white disc and a black emblem. The texture is square with the
        // disc in the middle; the renderer maps it so the disc stays round on a banner of any shape, and the red
        // edge texels stretch over the rest of the cloth (so the border must be a flat colour).
        Tex* TexMakeBanner()
        {
            const int S = 256, SS = 4;
            Tex* t = new Tex(S, S); t->Repeat = false;
            Vector3 red = M::Hex(0xb5181c), white = Vector3(0.93f, 0.92f, 0.88f), black = Vector3(0.05f, 0.05f, 0.05f);
            const float R = 0.36f;                   // disc radius, as a share of the texture
            const float ARM = R * 2 * 0.62f / 5;      // the emblem sits on a 5 x 5 grid of this unit
            for (int y = 0; y < S; y++)
                for (int x = 0; x < S; x++)
                {
                    float disc = 0, ink = 0;
                    for (int j = 0; j < SS; j++)
                        for (int i = 0; i < SS; i++)
                        {
                            float px = ((float)x + ((float)i + 0.5f) / (float)SS) / (float)S - 0.5f, py = 0.5f - ((float)y + ((float)j + 0.5f) / (float)SS) / (float)S;      // y up
                            if (px * px + py * py > R * R) continue;
                            disc++;
                            if (TexEmblem(px / ARM, py / ARM)) ink++;
                        }
                    disc /= (float)(SS * SS); ink /= (float)(SS * SS);
                    Vector3 c = Vector3::Lerp(red, white, disc);
                    c = Vector3::Lerp(c, black, ink);
                    t->Px[y * S + x] = M::Col(c.X, c.Y, c.Z);
                }
            return t;
        }

        // Factory wall for the enrichment works: board-marked concrete with bands of small dark panes.
        // One repeat = 4 storeys by 8 bays.
        Tex* TexMakeWindows()
        {
            const int S = 128;
            Canvas c(S, S, Color(150, 148, 140));
            Mulberry rng(31);
            for (int i = 0; i < S * S; i++)
            {
                int x = i % S, y = i / S;
                float n = 0.86f + Noise::Fbm(x * 0.09, y * 0.3, 3, 71) * 0.26f - (y % 32 < 2 ? 0.12f : 0.0f);       // pour lines
                Color p = c.T.Px[i];
                c.T.Px[i] = Color((int)(uint8_t)((float)p.R * n), (int)(uint8_t)((float)p.G * n), (int)(uint8_t)((float)p.B * n));
            }
            for (int j = 0; j < 4; j++)
                for (int i = 0; i < 8; i++)
                {
                    float x0 = (float)(i * 16) + 2.5f, y0 = (float)(j * 32 + 8);
                    for (int py = 0; py < 3; py++)
                        for (int px = 0; px < 3; px++)
                        {
                            float k = 0.10f + rng.Next() * 0.12f;
                            c.Rect(x0 + (float)px * 3.8f, y0 + (float)py * 5.4f, 3.0f, 4.6f, Vector3(k * 0.8f, k * 0.95f, k * 1.15f));
                        }
                }
            return new Tex(std::move(c.T));
        }

        // Cloud deck: fair-weather cumulus. Coverage in alpha, colour lit from the sun's side.
        Tex* TexMakeCloud(int size)
        {
            Tex* t = new Tex(size, size);
            Vector3 sun = Config::SUN_DIR; Vector2 sd = Vector2::Normalize(Vector2(sun.X, sun.Z)) * 0.07f;
            for (int y = 0; y < size; y++)
                for (int x = 0; x < size; x++)
                {
                    float u = (float)x / (float)size * 6, v = (float)y / (float)size * 6;
                    float d = Noise::Fbm(u, v, 5, 61, 6), d2 = Noise::Fbm(u + sd.X * 6, v + sd.Y * 6, 5, 61, 6);
                    float cov = M::Smoothstep(0.52f, 0.70f, d);
                    float lit = M::Clamp((d - d2) * 5 + 0.55f);
                    Vector3 col = Vector3::Lerp(Vector3(0.66f, 0.70f, 0.78f), Vector3(1.0f, 0.99f, 0.96f), lit);
                    col = Vector3::Lerp(col, Vector3(0.96f, 0.97f, 1.0f), (1 - cov) * 0.5f);
                    t->Px[y * size + x] = M::Col(col.X, col.Y, col.Z, cov * 0.92f);
                }
            return t;
        }

        // soft round sprite; power shapes the falloff
        Tex* TexMakeDisc(int size, float inner, float power)
        {
            Tex* t = new Tex(size, size); t->Repeat = false;
            for (int y = 0; y < size; y++)
                for (int x = 0; x < size; x++)
                {
                    float dx = ((float)x + 0.5f) / (float)size - 0.5f, dy = ((float)y + 0.5f) / (float)size - 0.5f, d = M::Hypot(dx, dy);
                    float a = M::Pow(M::Smoothstep(0.5f, inner, d), power);
                    t->Px[y * size + x] = Color(255, 255, 255, (int)(uint8_t)(a * 255));
                }
            return t;
        }

        // The view through the scope: clear glass that darkens towards the rim, black outside it.
        Tex* TexMakeScope(int size)
        {
            Tex* t = new Tex(size, size); t->Repeat = false; t->Mips = false;
            const float R = 0.46f;
            for (int y = 0; y < size; y++)
                for (int x = 0; x < size; x++)
                {
                    float dx = ((float)x + 0.5f) / (float)size - 0.5f, dy = ((float)y + 0.5f) / (float)size - 0.5f, r = M::Hypot(dx, dy);
                    float glass = M::Smoothstep(R, R - 0.008f, r);
                    float shade = 0.5f + 0.5f * M::Smoothstep(R - 0.01f, R - 0.2f, r);
                    float a = 1 - glass * shade;
                    float rim = M::Smoothstep(0.012f, 0.0f, std::fabs(r - (R - 0.004f))) * 0.12f;
                    t->Px[y * size + x] = Color((int)(uint8_t)(rim * 120), (int)(uint8_t)(rim * 170), (int)(uint8_t)(rim * 255), (int)(uint8_t)(M::Clamp(a) * 255));
                }
            return t;
        }

        Tex* TexMakeVignette(int size)
        {
            Tex* t = new Tex(size, size); t->Repeat = false; t->Mips = false;
            for (int y = 0; y < size; y++)
                for (int x = 0; x < size; x++)
                {
                    float dx = ((float)x + 0.5f) / (float)size - 0.5f, dy = ((float)y + 0.5f) / (float)size - 0.5f, r = M::Hypot(dx * 1.25f, dy);
                    float a = (1 - M::Smoothstep(0.78f, 0.22f, r)) * 0.42f;
                    t->Px[y * size + x] = Color(0, 0, 6, (int)(uint8_t)(a * 255));
                }
            return t;
        }
    }

    Textures* Textures::Make(const std::function<void(float)>& progress)
    {
        Textures* t = new Textures();
        t->Stone = TexMakeStone(512); progress(0.25f);
        t->Slate = TexMakeSlate(256); t->Ground = TexMakeGround(256); t->Rock = TexMakeRock(256); progress(0.5f);
        t->Bark = TexMakeBark(128); t->Timber = TexMakeTimber(256); t->Leather = TexMakeLeather(256); t->Water = TexMakeWater(256); progress(0.7f);
        t->Leaves = TexMakeLeaves(); t->Banner = TexMakeBanner(); t->Windows = TexMakeWindows(); t->Cloud = TexMakeCloud(256); progress(0.9f);
        t->Soft = TexMakeDisc(64, 0.08f, 1); t->Glow = TexMakeDisc(64, 0.0f, 2.2f); t->Scope = TexMakeScope(1024); t->Vignette = TexMakeVignette(256);
        t->White = new Tex(4, 4); for (int i = 0; i < 16; i++) t->White->Px[i] = Color::White();
        t->White->Mips = false;
        progress(1);
        return t;
    }
}
