// What a bullet can hit: the masonry and timber of a site (a bounding-volume hierarchy over their triangles) and
// the door leaves, which move. Ported from Game/Colliders.cs of the C# edition.
#pragma once
#include "PaxLevel.h"

namespace pax
{
    class Colliders
    {
        std::vector<Vector3> ta, tb, tc; std::vector<bool> wood;
        std::vector<Vector3> nMin, nMax; std::vector<int> nA, nB;      // inner node: children nA, nB. leaf: nA = -(first + 1), nB = count
        int nodes = 0;
        int stack[96] = {};

        int BuildNode(std::vector<int>& order, std::vector<float>& keys, const std::vector<Vector3>& cen, const std::vector<Vector3>& a, const std::vector<Vector3>& b, const std::vector<Vector3>& c, int start, int count);

    public:
        const std::vector<Door*>* Doors = nullptr;      // the site's doors
        int Triangles() const { return (int)ta.size(); }

        Colliders(Site* castle, const std::vector<std::string>& parts);

        // Nearest hit along origin + dir * t for t in [0, maxDist]. dir must be normalised.
        bool Raycast(Vector3 o, Vector3 d, float maxDist, float& dist, Vector3& normal, bool& isWood);
        bool Blocked(Vector3 from, Vector3 to, float shorten = 0);
    };
}
