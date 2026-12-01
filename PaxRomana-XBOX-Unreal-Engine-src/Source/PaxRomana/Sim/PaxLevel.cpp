#include "PaxLevel.h"
#include "PaxVegetation.h"
#include "PaxPlayer.h"
#include "PaxHud.h"

namespace pax
{
    Door* Site::AddDoor(const std::string& name, bool iron, float h, float x0, float x1, float z0, float z1, const std::vector<std::vector<float>>& leaves, float floor)
    {
        Door* d = new Door();
        d->Name = name; d->Iron = iron; d->Solid = Solid::Box(x0, x1, z0, z1); d->X = (x0 + x1) / 2; d->Z = (z0 + z1) / 2; d->Y = floor;
        d->Reach = 2.6f + M::Max(x1 - x0, z1 - z0) / 2;
        for (const std::vector<float>& l : leaves)
        {
            DoorLeaf leaf;
            leaf.Pivot = Vector3(l[0], floor, l[1]); leaf.W = l[2]; leaf.H = h; leaf.Closed = l[3]; leaf.Open = l[4]; leaf.Angle = l[3];
            d->Leaves.push_back(leaf);
        }
        Solids.push_back(d->Solid); Doors.push_back(d);
        return d;
    }

    void Site::Reset()
    {
        for (Door* d : Doors)
        {
            d->Amt = d->Want = 0; d->Broken = false; d->Solid->Off = false;
            for (DoorLeaf& l : d->Leaves) l.Angle = l.Closed;
        }
    }

    LightRig LightRig::Outdoor()
    {
        LightRig r;
        r.Sun = Lighting::Sun; r.SunDir = Config::SUN_DIR; r.Sky = Lighting::Sky; r.Bounce = Lighting::Bounce; r.BounceFrom = Lighting::BounceFrom;
        r.Ambient = Lighting::Ambient; r.Fog = Lighting::Fog; r.FogStart = Lighting::FogStart; r.FogEnd = Lighting::FogEnd;
        return r;
    }

    LightRig LightRig::Lerp(const LightRig& a, const LightRig& b, float k)
    {
        if (k <= 0) return a;
        if (k >= 1) return b;
        LightRig r;
        r.Sun = Vector3::Lerp(a.Sun, b.Sun, k); r.SunDir = Vector3::Normalize(Vector3::Lerp(a.SunDir, b.SunDir, k)); r.Sky = Vector3::Lerp(a.Sky, b.Sky, k);
        r.Bounce = Vector3::Lerp(a.Bounce, b.Bounce, k); r.BounceFrom = Vector3::Normalize(Vector3::Lerp(a.BounceFrom, b.BounceFrom, k));
        r.Ambient = Vector3::Lerp(a.Ambient, b.Ambient, k); r.Fog = Vector3::Lerp(a.Fog, b.Fog, k);
        r.FogStart = M::Lerp(a.FogStart, b.FogStart, k); r.FogEnd = M::Lerp(a.FogEnd, b.FogEnd, k);
        return r;
    }

    void Mission::Objective(const std::string& text) { if (text != objective) { objective = text; hud->ObjLine = text; } }

    const char* Mission::Key() const { return pad->Active ? "A" : "O"; }

    void Mission::UpdateDoors(float dt)
    {
        Vector3 p = player->Pos;
        Door* nd = nullptr; float bd = 1e9f;
        for (Door* d : site->Doors)
        {
            if (d->Broken) continue;
            float step = dt / 0.65f;
            d->Amt += M::Clamp(d->Want - d->Amt, -step, step);
            d->Solid->Off = d->Amt > 0.5f;
            float e = d->Amt * d->Amt * (3 - 2 * d->Amt);
            for (DoorLeaf& l : d->Leaves) l.Angle = l.Closed + (l.Open - l.Closed) * e;
            if (d->Auto || d->Sealed || M::Abs(p.Y - d->Y) > 4) continue;
            float dist = M::Hypot(p.X - d->X, p.Z - d->Z);
            if (dist < d->Reach && dist < bd) { bd = dist; nd = d; }
        }
        NearDoor = nd;
    }

    bool Mission::UseDoor()
    {
        Door* d = NearDoor;
        if (d == nullptr || d->Broken) return false;
        d->Want = d->Want > 0 ? 0.0f : 1.0f;
        audio->Door();
        return true;
    }

    int Mission::BlastDoors(Vector3 p)
    {
        int n = 0;
        for (Door* d : site->Doors)
        {
            if (d->Broken || d->Auto || M::Hypot(p.X - d->X, p.Z - d->Z) > 5.5f || M::Abs(p.Y - d->Y) > 9) continue;
            d->Broken = true; d->Amt = d->Want = 1; d->Solid->Off = true;
            hud->Feed("<b>BREACH</b> " + d->Name + " is down", "head");
            n++;
        }
        return n;
    }
}
