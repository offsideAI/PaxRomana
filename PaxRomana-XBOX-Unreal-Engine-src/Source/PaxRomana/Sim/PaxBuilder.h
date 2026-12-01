// The pieces a place is made of: the Builder that collects its geometry, and its banners and doors.
// Ported from the first part of Game/Castle.cs of the C# edition.
#pragma once
#include "PaxGeo.h"
#include <map>

namespace pax
{
    // Collects geometry per material, with world-scale texture coordinates so masonry courses line up across pieces.
    class Builder
    {
    public:
        std::map<std::string, Geo> Parts;
        // Every upright, unrotated box that was added, kept so that a test can look for two faces lying in the same
        // plane (which the graphics card cannot order, so they flicker).
        struct BoxRec { std::string Key; Vector3 Min, Max; };
        std::vector<BoxRec> Boxes;
        std::vector<BoxRec> Cylinders;      // as their bounding boxes
        Mulberry Rng = Mulberry(7);

        void Add(const std::string& key, const Geo& g);
        void Box(const std::string& key, float w, float h, float d, float x, float y, float z, float ry = 0, float tile = 4, float rz = 0);
        void Cyl(const std::string& key, float rt, float rb, float h, float x, float y, float z, int seg = 28, float tile = 4, bool open = false, float ts = 0, float tl = M::Tau);
        // triangular prism (gabled roof or tent), ridge along Z unless ry is given
        void Prism(const std::string& key, float w, float h, float len, float x, float y, float z, float ry = 0, float tile = 3);
    };

    struct Banner
    {
        float W = 0, H = 0; int Sx = 0, Sy = 0; Vector3 Pos; float RotY = 0; bool Flag = false;
        Banner() {}
        Banner(float w, float h, int sx, int sy, Vector3 pos, float rotY = 0, bool flag = false) : W(w), H(h), Sx(sx), Sy(sy), Pos(pos), RotY(rotY), Flag(flag) {}
    };

    struct DoorLeaf { Vector3 Pivot; float W = 0, H = 0, Closed = 0, Open = 0, Angle = 0; };

    // Doors are shared (the site, the colliders and the mission point at the same one) and live as long as their world.
    struct Door
    {
        std::string Name; struct Solid* Solid = nullptr; float X = 0, Z = 0, Y = 0, Reach = 0, Amt = 0, Want = 0; bool Broken = false, Iron = false;
        bool Auto = false;       // opened and closed by the level's machinery, not by hand, and too heavy to blow in
        bool Sealed = false;     // cannot be opened by hand: it has to be blown in
        std::vector<DoorLeaf> Leaves;
    };
}
