#include "PaxGeo.h"

namespace pax
{
    namespace
    {
        Color MulColour(Color a, Color b) { return Color(a.R * b.R / 255, a.G * b.G / 255, a.B * b.B / 255, a.A); }

        // indexed scratch builder
        struct GeoGrid
        {
            std::vector<Vector3> p, n;
            std::vector<Vector2> t;
            Geo g;
            int V(Vector3 pos, Vector3 nor, Vector2 uv) { p.push_back(pos); n.push_back(nor); t.push_back(uv); return (int)p.size() - 1; }
            void Tri(int a, int b, int c)
            {
                g.Vert(p[(size_t)a], n[(size_t)a], t[(size_t)a]); g.Vert(p[(size_t)b], n[(size_t)b], t[(size_t)b]); g.Vert(p[(size_t)c], n[(size_t)c], t[(size_t)c]);
            }
        };

        const Vector3 GeoBoxFaces[6][3] =
        {
            { Vector3(1, 0, 0), Vector3(0, 0, -1), Vector3(0, 1, 0) },
            { Vector3(-1, 0, 0), Vector3(0, 0, 1), Vector3(0, 1, 0) },
            { Vector3(0, 1, 0), Vector3(1, 0, 0), Vector3(0, 0, -1) },
            { Vector3(0, -1, 0), Vector3(1, 0, 0), Vector3(0, 0, 1) },
            { Vector3(0, 0, 1), Vector3(1, 0, 0), Vector3(0, 1, 0) },
            { Vector3(0, 0, -1), Vector3(-1, 0, 0), Vector3(0, 1, 0) },
        };
    }

    Geo& Geo::Add(const Geo& g)
    {
        if (g.HasC && !HasC) { HasC = true; C.assign(P.size(), Color::White()); }
        P.insert(P.end(), g.P.begin(), g.P.end()); N.insert(N.end(), g.N.begin(), g.N.end()); T.insert(T.end(), g.T.begin(), g.T.end());
        if (HasC) { if (g.HasC) C.insert(C.end(), g.C.begin(), g.C.end()); else C.insert(C.end(), g.P.size(), Color::White()); }
        return *this;
    }

    void Geo::AddTransformed(const Geo& g, const Matrix& m, Color tint, bool useTint)
    {
        if (useTint && !HasC) { HasC = true; C.assign(P.size(), Color::White()); }
        for (size_t i = 0; i < g.P.size(); i++)
        {
            P.push_back(Vector3::Transform(g.P[i], m));
            Vector3 n = Vector3::TransformNormal(g.N[i], m);
            float l = n.Length(); N.push_back(l > 1e-6f ? n / l : Vector3::Up());
            T.push_back(g.T[i]);
            if (HasC) C.push_back(useTint ? (g.HasC ? MulColour(g.C[i], tint) : tint) : (g.HasC ? g.C[i] : Color::White()));
        }
    }

    Geo& Geo::Paint(Color c) { HasC = true; C.assign(P.size(), c); return *this; }

    Geo& Geo::Translate(float x, float y, float z)
    {
        Vector3 d(x, y, z);
        for (size_t i = 0; i < P.size(); i++) P[i] += d;
        return *this;
    }

    Geo& Geo::Scale(float x, float y, float z)
    {
        for (size_t i = 0; i < P.size(); i++)
        {
            Vector3 p = P[i]; P[i] = Vector3(p.X * x, p.Y * y, p.Z * z);
            Vector3 n = N[i]; n = Vector3(n.X / x, n.Y / y, n.Z / z);
            float l = n.Length(); N[i] = l > 1e-9f ? n / l : N[i];
        }
        if (x * y * z < 0) Flip();
        return *this;
    }

    Geo& Geo::Scale(float s) { for (size_t i = 0; i < P.size(); i++) P[i] *= s; return *this; }

    Geo& Geo::Rotate(const Matrix& m)
    {
        for (size_t i = 0; i < P.size(); i++) { P[i] = Vector3::TransformNormal(P[i], m); N[i] = Vector3::TransformNormal(N[i], m); }
        return *this;
    }

    Geo& Geo::Flip()
    {
        for (size_t i = 0; i + 2 < P.size(); i += 3)
        {
            Vector3 p = P[i + 1]; P[i + 1] = P[i + 2]; P[i + 2] = p;
            Vector3 n = N[i + 1]; N[i + 1] = N[i + 2]; N[i + 2] = n;
            Vector2 t = T[i + 1]; T[i + 1] = T[i + 2]; T[i + 2] = t;
            if (HasC) { Color c = C[i + 1]; C[i + 1] = C[i + 2]; C[i + 2] = c; }
        }
        return *this;
    }

    Geo& Geo::FlatNormals()
    {
        for (size_t i = 0; i + 2 < P.size(); i += 3)
        {
            Vector3 n = Vector3::Cross(P[i + 1] - P[i], P[i + 2] - P[i]);
            float l = n.Length(); n = l > 1e-12f ? n / l : Vector3::Up();
            N[i] = N[i + 1] = N[i + 2] = n;
        }
        return *this;
    }

    Geo Geo::Box(float w, float h, float d)
    {
        Geo g;
        Vector3 half(w / 2, h / 2, d / 2);
        for (int f = 0; f < 6; f++)
        {
            Vector3 n = GeoBoxFaces[f][0], u = GeoBoxFaces[f][1] * half, v = GeoBoxFaces[f][2] * half, c = n * half;
            Vector3 p0 = c - u - v, p1 = c + u - v, p2 = c + u + v, p3 = c - u + v;
            g.Vert(p0, n, Vector2(0, 0)); g.Vert(p1, n, Vector2(1, 0)); g.Vert(p2, n, Vector2(1, 1));
            g.Vert(p0, n, Vector2(0, 0)); g.Vert(p2, n, Vector2(1, 1)); g.Vert(p3, n, Vector2(0, 1));
        }
        return g;
    }

    Geo Geo::Cylinder(float rt, float rb, float h, int seg, bool open, float ts, float tl)
    {
        GeoGrid G;
        float slope = (rb - rt) / h, half = h / 2;
        std::vector<int> idx((size_t)(2 * (seg + 1)));
        auto at = [&](int y, int x) -> int& { return idx[(size_t)(y * (seg + 1) + x)]; };
        for (int y = 0; y <= 1; y++)
        {
            float radius = (float)y * (rb - rt) + rt;
            for (int x = 0; x <= seg; x++)
            {
                float u = (float)x / (float)seg, th = u * tl + ts, s = M::Sin(th), c = M::Cos(th);
                at(y, x) = G.V(Vector3(radius * s, (float)-y * h + half, radius * c), Vector3::Normalize(Vector3(s, slope, c)), Vector2(u, (float)(1 - y)));
            }
        }
        for (int x = 0; x < seg; x++)
        {
            int a = at(0, x), b = at(1, x), c = at(1, x + 1), d = at(0, x + 1);
            if (rt > 0) G.Tri(a, b, d);
            if (rb > 0) G.Tri(b, c, d);
        }
        if (!open)
        {
            for (int top = 0; top < 2; top++)
            {
                float radius = top == 1 ? rt : rb, sign = top == 1 ? 1.0f : -1.0f;
                if (radius <= 0) continue;
                Vector3 n(0, sign, 0);
                int centre = G.V(Vector3(0, half * sign, 0), n, Vector2(0.5f, 0.5f));
                int first = -1;
                for (int x = 0; x <= seg; x++)
                {
                    float th = (float)x / (float)seg * tl + ts, s = M::Sin(th), c = M::Cos(th);
                    int v = G.V(Vector3(radius * s, half * sign, radius * c), n, Vector2(c * 0.5f + 0.5f, s * 0.5f * sign + 0.5f));
                    if (x == 0) first = v;
                }
                for (int x = 0; x < seg; x++)
                {
                    int i = first + x;
                    if (top == 1) G.Tri(i, i + 1, centre); else G.Tri(i + 1, i, centre);
                }
            }
        }
        return G.g;
    }

    Geo Geo::Sphere(float r, int ws, int hs, float phiStart, float phiLen, float thetaStart, float thetaLen)
    {
        GeoGrid G;
        float thetaEnd = M::Min(thetaStart + thetaLen, M::Pi);
        std::vector<int> grid((size_t)((hs + 1) * (ws + 1)));
        auto at = [&](int iy, int ix) -> int& { return grid[(size_t)(iy * (ws + 1) + ix)]; };
        for (int iy = 0; iy <= hs; iy++)
        {
            float v = (float)iy / (float)hs, th = thetaStart + v * thetaLen;
            for (int ix = 0; ix <= ws; ix++)
            {
                float u = (float)ix / (float)ws, ph = phiStart + u * phiLen;
                Vector3 p(-r * M::Cos(ph) * M::Sin(th), r * M::Cos(th), r * M::Sin(ph) * M::Sin(th));
                float l = p.Length();
                at(iy, ix) = G.V(p, l > 1e-9f ? p / l : Vector3(0, iy == 0 ? 1.0f : -1.0f, 0), Vector2(u, 1 - v));
            }
        }
        for (int iy = 0; iy < hs; iy++)
            for (int ix = 0; ix < ws; ix++)
            {
                int a = at(iy, ix + 1), b = at(iy, ix), c = at(iy + 1, ix), d = at(iy + 1, ix + 1);
                if (iy != 0 || thetaStart > 0) G.Tri(a, b, d);
                if (iy != hs - 1 || thetaEnd < M::Pi - 1e-5f) G.Tri(b, c, d);
            }
        return G.g;
    }

    Geo Geo::Plane(float w, float h, int sx, int sy)
    {
        GeoGrid G;
        Vector3 n(0, 0, 1);
        for (int iy = 0; iy <= sy; iy++)
            for (int ix = 0; ix <= sx; ix++)
                G.V(Vector3((float)ix * w / (float)sx - w / 2, h / 2 - (float)iy * h / (float)sy, 0), n, Vector2((float)ix / (float)sx, 1 - (float)iy / (float)sy));
        int row = sx + 1;
        for (int iy = 0; iy < sy; iy++)
            for (int ix = 0; ix < sx; ix++)
            {
                int a = ix + row * iy, b = ix + row * (iy + 1), c = ix + 1 + row * (iy + 1), d = ix + 1 + row * iy;
                G.Tri(a, b, d); G.Tri(b, c, d);
            }
        return G.g;
    }

    Geo Geo::Torus(float radius, float tube, int radialSeg, int tubularSeg, float arc)
    {
        GeoGrid G;
        for (int j = 0; j <= radialSeg; j++)
            for (int i = 0; i <= tubularSeg; i++)
            {
                float u = (float)i / (float)tubularSeg * arc, v = (float)j / (float)radialSeg * M::Tau;
                Vector3 p((radius + tube * M::Cos(v)) * M::Cos(u), (radius + tube * M::Cos(v)) * M::Sin(u), tube * M::Sin(v));
                Vector3 c(radius * M::Cos(u), radius * M::Sin(u), 0);
                G.V(p, Vector3::Normalize(p - c), Vector2((float)i / (float)tubularSeg, (float)j / (float)radialSeg));
            }
        for (int j = 1; j <= radialSeg; j++)
            for (int i = 1; i <= tubularSeg; i++)
            {
                int a = (tubularSeg + 1) * j + i - 1, b = (tubularSeg + 1) * (j - 1) + i - 1, c = (tubularSeg + 1) * (j - 1) + i, d = (tubularSeg + 1) * j + i;
                G.Tri(a, b, d); G.Tri(b, c, d);
            }
        return G.g;
    }

    Geo Geo::Octahedron(float r)
    {
        const Vector3 v[6] = { Vector3(1, 0, 0), Vector3(-1, 0, 0), Vector3(0, 1, 0), Vector3(0, -1, 0), Vector3(0, 0, 1), Vector3(0, 0, -1) };
        const int idx[24] = { 0, 2, 4, 0, 4, 3, 0, 3, 5, 0, 5, 2, 1, 2, 5, 1, 5, 3, 1, 3, 4, 1, 4, 2 };
        Geo g;
        for (int i = 0; i < 24; i++) g.Vert(v[idx[i]] * r, Vector3::Up(), Vector2::Zero());
        g.FlatNormals();
        return g;
    }

    Geo Geo::Circle(float r, int seg)
    {
        Geo g;
        Vector3 n(0, 0, 1);
        for (int i = 0; i < seg; i++)
        {
            float a0 = (float)i / (float)seg * M::Tau, a1 = (float)(i + 1) / (float)seg * M::Tau;
            g.Vert(Vector3(r * M::Cos(a0), r * M::Sin(a0), 0), n, Vector2(M::Cos(a0) * 0.5f + 0.5f, M::Sin(a0) * 0.5f + 0.5f));
            g.Vert(Vector3(r * M::Cos(a1), r * M::Sin(a1), 0), n, Vector2(M::Cos(a1) * 0.5f + 0.5f, M::Sin(a1) * 0.5f + 0.5f));
            g.Vert(Vector3::Zero(), n, Vector2(0.5f, 0.5f));
        }
        return g;
    }

    Geo Geo::Ring(float r0, float r1, int seg)
    {
        Geo g;
        for (int i = 0; i < seg; i++)
        {
            float a0 = (float)i / (float)seg * M::Tau, a1 = (float)(i + 1) / (float)seg * M::Tau;
            Vector3 p0(M::Cos(a0) * r0, 0, M::Sin(a0) * r0), p1(M::Cos(a0) * r1, 0, M::Sin(a0) * r1);
            Vector3 p2(M::Cos(a1) * r1, 0, M::Sin(a1) * r1), p3(M::Cos(a1) * r0, 0, M::Sin(a1) * r0);
            g.Vert(p0, Vector3::Up(), Vector2::Zero()); g.Vert(p2, Vector3::Up(), Vector2::Zero()); g.Vert(p1, Vector3::Up(), Vector2::Zero());
            g.Vert(p0, Vector3::Up(), Vector2::Zero()); g.Vert(p3, Vector3::Up(), Vector2::Zero()); g.Vert(p2, Vector3::Up(), Vector2::Zero());
        }
        return g;
    }

    Geo Geo::Capsule(Vector3 a, Vector3 b, float r, int seg)
    {
        Vector3 d = b - a; float len = d.Length();
        Geo g = Cylinder(r, r, len, seg, true);
        g.Add(Sphere(r, seg, 6).Translate(0, len / 2, 0)).Add(Sphere(r, seg, 6).Translate(0, -len / 2, 0));
        g.Rotate(FromUnitVectors(Vector3::Up(), d / len)).Translate((a + b) * 0.5f);
        return g;
    }

    Quaternion Geo::FromUnitVectors(Vector3 a, Vector3 b)
    {
        float r = Vector3::Dot(a, b) + 1;
        Quaternion q;
        if (r < 1e-6f)
        {
            q = M::Abs(a.X) > M::Abs(a.Z) ? Quaternion(-a.Y, a.X, 0, 0) : Quaternion(0, -a.Z, a.Y, 0);
        }
        else
        {
            Vector3 c = Vector3::Cross(a, b);
            q = Quaternion(c.X, c.Y, c.Z, r);
        }
        q.Normalize();
        return q;
    }
}
