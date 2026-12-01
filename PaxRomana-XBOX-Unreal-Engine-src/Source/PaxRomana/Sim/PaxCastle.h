// Burg Adlerstein, a German hill castle held by a wartime garrison (limestone curtain walls, round towers with
// witch-hat roofs, the keep with the vault, the armoury and a chapel), the garrison's camp, the river bridge, the
// broken wall at the sniper's nest, and the enrichment works in the distance.
// Ported from Game/Castle.cs of the C# edition.
#pragma once
#include "PaxLevel.h"

namespace pax
{
    struct Gap { float At, W, H; Gap(float at, float w, float h) : At(at), W(w), H(h) {} };

    class Castle : public Site
    {
    public:
        static constexpr float P = Config::PLATEAU;
        float KeepX = 0, KeepZ = 0, KeepTop = 0, KeepHalf = 0, GateTop = 0;
        static constexpr float CapX = 0, CapZ = -14.2f, CapR = 2.3f;       // in front of the strongbox in the vault of the keep
        static constexpr float PoleX = 0, PoleZ = 15;                       // the flagpole in the courtyard
        Geo Keys;                                                           // the key ring on the strongbox, drawn until it is taken
        static const std::vector<std::string>& ColliderKeys();

        static Castle* Build();

    private:
        void Slit(float x, float y, float z, float ry, float w = 0.28f, float h = 1.7f);
        void Win(float x, float y, float z, float ry, float w = 1.0f, float h = 2.3f);
        // A straight wall with doorways. alongX: runs from a to b in x, occupying c0..c1 in z (else the other way round).
        void Run(bool alongX, float a, float b, float c0, float c1, float y0, float y1, const std::vector<Gap>& gaps = std::vector<Gap>(), const std::string& key = "stone");
        void Seg(bool alongX, float u0, float u1, float c0, float c1, float ya, float yb, bool solid, const std::string& key);
        // Hollow rectangular building. N is -z, S is +z.
        void Shell(float x0, float x1, float z0, float z1, float y0, float y1, float th, const std::vector<Gap>& n, const std::vector<Gap>& s, const std::vector<Gap>& e, const std::vector<Gap>& w, const std::string& key = "plaster");
        void Wall(float ax, float az, float bx, float bz, float nx, float nz);
        // round tower with machicolations and a slate witch-hat roof
        void Tower(float x, float z, float r, float hAbove, float roofH, bool flag = true);
        void Torch(float x, float y, float z, bool light = true);
        void Block(const std::string& key, float w, float h, float d, float x, float z, float y = 0);
        void CastleDoor(const std::string& name, bool iron, float h, float x0, float x1, float z0, float z1, const std::vector<std::vector<float>>& leaves) { AddDoor(name, iron, h, x0, x1, z0, z1, leaves, P); }
        void Make();
    };

    // The U-235 enrichment works on its own levelled ground north-east of the valley: process halls, chimney stacks,
    // cooling towers, tanks and a walled perimeter. Scenery in Level Zero (it is outside the playable valley and has
    // no collision); the keys in the castle vault open its gates.
    class Works
    {
    public:
        Builder B;
        std::vector<Vector3> Stacks;        // chimney tops
        static Works* Build();
    };
}
