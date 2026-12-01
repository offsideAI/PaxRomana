#include "PaxBuilder.h"

namespace pax
{
    void Builder::Add(const std::string& key, const Geo& g) { Parts[key].Add(g); }

    void Builder::Box(const std::string& key, float w, float h, float d, float x, float y, float z, float ry, float tile, float rz)
    {
        Geo g = Geo::Box(w, h, d);
        float off = Rng.Next() * tile;
        for (size_t i = 0; i < g.P.size(); i++)
        {
            Vector3 p = g.P[i], n = g.N[i]; float py = p.Y + y;
            if (M::Abs(n.Y) > 0.5f) g.T[i] = Vector2((p.X + off) / tile, (p.Z + off) / tile);
            else if (M::Abs(n.X) > 0.5f) g.T[i] = Vector2((p.Z + off) / tile, py / tile);
            else g.T[i] = Vector2((p.X + off) / tile, py / tile);
        }
        if (rz != 0) g.RotateZ(rz);
        if (ry != 0) g.RotateY(ry);
        g.Translate(x, y, z);
        if (rz == 0 && ry == 0)
        {
            BoxRec r; r.Key = key; r.Min = Vector3(x - w / 2, y - h / 2, z - d / 2); r.Max = Vector3(x + w / 2, y + h / 2, z + d / 2);
            Boxes.push_back(r);
        }
        Add(key, g);
    }

    void Builder::Cyl(const std::string& key, float rt, float rb, float h, float x, float y, float z, int seg, float tile, bool open, float ts, float tl)
    {
        Geo g = Geo::Cylinder(rt, rb, h, seg, open, ts, tl);
        float su = M::Max(1, (float)M::Round((double)(tl * M::Max(rt, rb) / tile))), sv = h / tile, vo = (y - h / 2) / tile;
        for (size_t i = 0; i < g.P.size(); i++) g.T[i] = Vector2(g.T[i].X * su, g.T[i].Y * sv + vo);
        g.Translate(x, y, z);
        float rmax = M::Max(rt, rb);
        if (!open && tl >= M::Tau - 0.01f)
        {
            BoxRec r; r.Key = key; r.Min = Vector3(x - rmax, y - h / 2, z - rmax); r.Max = Vector3(x + rmax, y + h / 2, z + rmax);
            Cylinders.push_back(r);
        }
        Add(key, g);
    }

    void Builder::Prism(const std::string& key, float w, float h, float len, float x, float y, float z, float ry, float tile)
    {
        float r = w / 1.732f;
        Geo g = Geo::Cylinder(r, r, len, 3);
        for (size_t i = 0; i < g.P.size(); i++) { Vector2 t = g.T[i]; g.T[i] = Vector2(t.Y * len / tile, t.X * 3 * w / tile); }
        g.RotateX(-M::HalfPi);
        g.Translate(0, r * 0.5f, 0);
        g.Scale(1, h / (r * 1.5f), 1);
        if (ry != 0) g.RotateY(ry);
        g.Translate(x, y, z);
        Add(key, g);
    }
}
