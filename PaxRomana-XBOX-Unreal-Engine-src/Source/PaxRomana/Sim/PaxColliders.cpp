#include "PaxColliders.h"
#include <algorithm>

namespace pax
{
    namespace
    {
        bool ColSlab(const Vector3& o, const Vector3& inv, const Vector3& mn, const Vector3& mx, float tMax)
        {
            float t1 = (mn.X - o.X) * inv.X, t2 = (mx.X - o.X) * inv.X;
            float tmin = M::Min(t1, t2), tmax = M::Max(t1, t2);
            t1 = (mn.Y - o.Y) * inv.Y; t2 = (mx.Y - o.Y) * inv.Y;
            tmin = M::Max(tmin, M::Min(t1, t2)); tmax = M::Min(tmax, M::Max(t1, t2));
            t1 = (mn.Z - o.Z) * inv.Z; t2 = (mx.Z - o.Z) * inv.Z;
            tmin = M::Max(tmin, M::Min(t1, t2)); tmax = M::Min(tmax, M::Max(t1, t2));
            return tmax >= M::Max(tmin, 0) && tmin <= tMax;
        }

        bool ColAxis(float o, float d, float lo, float hi, int which, float& tmin, float& tmax, int& axis, float& sign)
        {
            if (M::Abs(d) < 1e-9f) return o >= lo && o <= hi;
            float t1 = (lo - o) / d, t2 = (hi - o) / d, s = -1;
            if (t1 > t2) { float t = t1; t1 = t2; t2 = t; s = 1; }
            if (t1 > tmin) { tmin = t1; axis = which; sign = s; }
            if (t2 < tmax) tmax = t2;
            return tmin <= tmax;
        }
    }

    Colliders::Colliders(Site* castle, const std::vector<std::string>& parts)
    {
        std::vector<Vector3> a, b, c; std::vector<bool> w;
        for (const std::string& key : parts)
        {
            auto found = castle->B.Parts.find(key);
            if (found == castle->B.Parts.end()) continue;
            const Geo& g = found->second;
            bool isWood = key == "timber" || key.rfind("tent", 0) == 0;
            for (size_t i = 0; i + 2 < g.P.size(); i += 3) { a.push_back(g.P[i]); b.push_back(g.P[i + 1]); c.push_back(g.P[i + 2]); w.push_back(isWood); }
        }
        Doors = &castle->Doors;
        int n = (int)a.size();
        std::vector<int> order((size_t)n); std::vector<float> keys((size_t)n);
        std::vector<Vector3> cen((size_t)n);
        for (int i = 0; i < n; i++) { order[(size_t)i] = i; cen[(size_t)i] = (a[(size_t)i] + b[(size_t)i] + c[(size_t)i]) / 3.0f; }
        size_t cap = (size_t)(n * 2 + 1);
        nMin.resize(cap); nMax.resize(cap); nA.resize(cap); nB.resize(cap);
        if (n > 0) BuildNode(order, keys, cen, a, b, c, 0, n);
        ta.resize((size_t)n); tb.resize((size_t)n); tc.resize((size_t)n); wood.resize((size_t)n);
        for (int i = 0; i < n; i++) { size_t o = (size_t)order[(size_t)i], k = (size_t)i; ta[k] = a[o]; tb[k] = b[o]; tc[k] = c[o]; wood[k] = w[o]; }
    }

    int Colliders::BuildNode(std::vector<int>& order, std::vector<float>& keys, const std::vector<Vector3>& cen, const std::vector<Vector3>& a, const std::vector<Vector3>& b, const std::vector<Vector3>& c, int start, int count)
    {
        int id = nodes++;
        Vector3 mn(1e30f), mx(-1e30f), cmn = mn, cmx = mx;
        for (int i = start; i < start + count; i++)
        {
            size_t o = (size_t)order[(size_t)i];
            mn = Vector3::Min(mn, Vector3::Min(a[o], Vector3::Min(b[o], c[o])));
            mx = Vector3::Max(mx, Vector3::Max(a[o], Vector3::Max(b[o], c[o])));
            cmn = Vector3::Min(cmn, cen[o]); cmx = Vector3::Max(cmx, cen[o]);
        }
        nMin[(size_t)id] = mn; nMax[(size_t)id] = mx;
        Vector3 ext = cmx - cmn;
        if (count <= 4 || (ext.X < 1e-5f && ext.Y < 1e-5f && ext.Z < 1e-5f)) { nA[(size_t)id] = -(start + 1); nB[(size_t)id] = count; return id; }
        int axis = ext.X > ext.Y ? (ext.X > ext.Z ? 0 : 2) : (ext.Y > ext.Z ? 1 : 2);
        for (int i = start; i < start + count; i++) { Vector3 p = cen[(size_t)order[(size_t)i]]; keys[(size_t)i] = axis == 0 ? p.X : axis == 1 ? p.Y : p.Z; }
        // sort this range of triangles along the axis (keys and order together)
        std::vector<std::pair<float, int>> pairs((size_t)count);
        for (int i = 0; i < count; i++) pairs[(size_t)i] = std::make_pair(keys[(size_t)(start + i)], order[(size_t)(start + i)]);
        std::sort(pairs.begin(), pairs.end(), [](const std::pair<float, int>& p, const std::pair<float, int>& q) { return p.first < q.first || (p.first == q.first && p.second < q.second); });
        for (int i = 0; i < count; i++) { keys[(size_t)(start + i)] = pairs[(size_t)i].first; order[(size_t)(start + i)] = pairs[(size_t)i].second; }
        int half = count / 2;
        int l = BuildNode(order, keys, cen, a, b, c, start, half);
        int r = BuildNode(order, keys, cen, a, b, c, start + half, count - half);
        nA[(size_t)id] = l; nB[(size_t)id] = r;
        return id;
    }

    bool Colliders::Raycast(Vector3 o, Vector3 d, float maxDist, float& dist, Vector3& normal, bool& isWood)
    {
        dist = maxDist; normal = Vector3::Up(); isWood = false;
        bool hit = false;
        if (nodes > 0)
        {
            Vector3 inv(1.0f / (M::Abs(d.X) < 1e-9f ? 1e-9f : d.X), 1.0f / (M::Abs(d.Y) < 1e-9f ? 1e-9f : d.Y), 1.0f / (M::Abs(d.Z) < 1e-9f ? 1e-9f : d.Z));
            int sp = 0; stack[sp++] = 0;
            while (sp > 0)
            {
                size_t id = (size_t)stack[--sp];
                if (!ColSlab(o, inv, nMin[id], nMax[id], dist)) continue;
                if (nA[id] < 0)
                {
                    int first = -nA[id] - 1, end = first + nB[id];
                    for (int k = first; k < end; k++)
                    {
                        size_t i = (size_t)k;
                        Vector3 e1 = tb[i] - ta[i], e2 = tc[i] - ta[i];
                        Vector3 p = Vector3::Cross(d, e2);
                        float det = Vector3::Dot(e1, p);
                        if (det > -1e-9f && det < 1e-9f) continue;
                        float idet = 1.0f / det;
                        Vector3 tv = o - ta[i];
                        float u = Vector3::Dot(tv, p) * idet;
                        if (u < 0 || u > 1) continue;
                        Vector3 q = Vector3::Cross(tv, e1);
                        float v = Vector3::Dot(d, q) * idet;
                        if (v < 0 || u + v > 1) continue;
                        float t = Vector3::Dot(e2, q) * idet;
                        if (t < 0 || t >= dist) continue;
                        dist = t; hit = true; isWood = wood[i];
                        normal = Vector3::Normalize(Vector3::Cross(e1, e2));
                        if (Vector3::Dot(normal, d) > 0) normal = -normal;
                    }
                }
                else if (sp + 2 <= 96) { stack[sp++] = nA[id]; stack[sp++] = nB[id]; }
            }
        }
        // door leaves: boxes swinging on their hinges
        for (size_t k = 0; Doors != nullptr && k < Doors->size(); k++)
        {
            const Door* door = (*Doors)[k];
            if (door->Broken) continue;
            for (size_t j = 0; j < door->Leaves.size(); j++)
            {
                const DoorLeaf& l = door->Leaves[j];
                Matrix back = Matrix::CreateRotationY(-l.Angle);
                Vector3 lo = Vector3::TransformNormal(o - l.Pivot, back), ld = Vector3::TransformNormal(d, back);
                float tmin = 0, tmax = dist; int axis = -1; float sign = 0;
                if (!ColAxis(lo.X, ld.X, 0, l.W, 0, tmin, tmax, axis, sign)) continue;
                if (!ColAxis(lo.Y, ld.Y, 0, l.H, 1, tmin, tmax, axis, sign)) continue;
                if (!ColAxis(lo.Z, ld.Z, -0.07f, 0.07f, 2, tmin, tmax, axis, sign)) continue;
                if (axis < 0 || tmin >= dist) continue;
                dist = tmin; hit = true; isWood = !door->Iron;
                Vector3 ln = axis == 0 ? Vector3(sign, 0, 0) : axis == 1 ? Vector3(0, sign, 0) : Vector3(0, 0, sign);
                normal = Vector3::TransformNormal(ln, Matrix::CreateRotationY(l.Angle));
            }
        }
        return hit;
    }

    bool Colliders::Blocked(Vector3 from, Vector3 to, float shorten)
    {
        Vector3 d = to - from; float len = d.Length();
        if (len < 1e-4f) return false;
        float dist; Vector3 n; bool w;
        return Raycast(from, d / len, M::Max(0, len - shorten), dist, n, w);
    }
}
