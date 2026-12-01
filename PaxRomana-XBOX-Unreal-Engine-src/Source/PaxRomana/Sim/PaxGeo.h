// Procedural geometry: triangle soups with positions, normals, texture coordinates and optional vertex colours,
// plus the primitive shapes the world is built from. Front faces wind counter-clockwise; +Y is up; v = 0 is the
// bottom of a texture. Ported from Game/Geo.cs of the C# edition.
//
// A Geo is a value: the shape functions return one, the modifiers return a reference to it so calls can be chained
// (Geo::Box(1, 1, 1).Translate(0, 1, 0).Paint(0x808080)), and Add copies the other one's triangles in.
#pragma once
#include "PaxCore.h"

namespace pax
{
    class Geo
    {
    public:
        std::vector<Vector3> P, N;
        std::vector<Vector2> T;
        std::vector<Color> C;           // used only when HasC; otherwise every vertex is white
        bool HasC = false;
        int Count() const { return (int)P.size(); }

        void Vert(Vector3 p, Vector3 n, Vector2 t) { P.push_back(p); N.push_back(n); T.push_back(t); if (HasC) C.push_back(Color::White()); }

        Geo& Add(const Geo& g);
        // Adds g transformed by m (rotation, uniform-ish scale and translation), tinted by tint.
        void AddTransformed(const Geo& g, const Matrix& m, Color tint, bool useTint);

        Geo& Paint(Color c);
        Geo& Paint(int hex) { return Paint(M::Rgb(hex)); }
        Geo& Translate(float x, float y, float z);
        Geo& Translate(Vector3 d) { return Translate(d.X, d.Y, d.Z); }
        Geo& Scale(float x, float y, float z);
        Geo& Scale(float s);
        Geo& Rotate(const Matrix& m);
        Geo& RotateX(float a) { return Rotate(Matrix::CreateRotationX(a)); }
        Geo& RotateY(float a) { return Rotate(Matrix::CreateRotationY(a)); }
        Geo& RotateZ(float a) { return Rotate(Matrix::CreateRotationZ(a)); }
        Geo& Rotate(Quaternion q) { return Rotate(Matrix::CreateFromQuaternion(q)); }
        Geo& Flip();                    // reverse the winding of every triangle
        Geo& FlatNormals();             // one normal per triangle (faceted look)

        static Geo Box(float w, float h, float d);
        // Axis along Y. Angle 0 faces +Z and grows towards +X.
        static Geo Cylinder(float rt, float rb, float h, int seg = 12, bool open = false, float ts = 0, float tl = M::Tau);
        static Geo Cone(float r, float h, int seg = 12) { return Cylinder(0, r, h, seg); }
        static Geo Sphere(float r, int ws = 12, int hs = 8, float phiStart = 0, float phiLen = M::Tau, float thetaStart = 0, float thetaLen = M::Pi);
        static Geo Plane(float w, float h, int sx = 1, int sy = 1);                                 // in the XY plane, facing +Z
        static Geo Torus(float radius, float tube, int radialSeg, int tubularSeg, float arc = M::Tau);   // ring in the XY plane around Z
        static Geo Octahedron(float r);
        static Geo Circle(float r, int seg);                                                        // disc in the XY plane, facing +Z
        static Geo Ring(float r0, float r1, int seg);                                               // flat ring in the XZ plane, facing +Y
        static Geo Capsule(Vector3 a, Vector3 b, float r, int seg = 10);                            // a rounded rod from a to b
        static Quaternion FromUnitVectors(Vector3 a, Vector3 b);                                    // the rotation that turns unit vector a onto b
    };

    // An indexed mesh with 16-bit indices: terrain tiles.
    struct IndexedMesh
    {
        std::vector<Vector3> P, N; std::vector<Color> C; std::vector<Vector2> T; std::vector<uint16_t> Idx;
    };
}
