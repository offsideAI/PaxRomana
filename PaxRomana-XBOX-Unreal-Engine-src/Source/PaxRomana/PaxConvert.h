// Between the game core and Unreal. The core is right-handed, +Y up, in metres, with colours as they should look
// on the screen. Unreal is left-handed, +Z up, in centimetres, and lights in linear colour.
//
// A point (x, y, z) of the core is (x, z, y) * 100 in Unreal. Swapping two axes mirrors space, which is exactly
// the change of handedness, so triangles keep their vertex order: a face that winds counter-clockwise in the core
// is front-facing in Unreal after the swap.
#pragma once
#include "CoreMinimal.h"
#include "Sim/PaxMath.h"

namespace PaxConv
{
	const float Cm = 100.0f;

	inline FVector Pos(const pax::Vector3& P) { return FVector(P.X * Cm, P.Z * Cm, P.Y * Cm); }
	inline FVector Dir(const pax::Vector3& N) { return FVector(N.X, N.Z, N.Y); }

	// A core matrix (row vectors) as an Unreal transform: S * M * S, where S swaps y and z.
	inline FTransform Xform(const pax::Matrix& M)
	{
		FMatrix R(
			FPlane(M.M11, M.M13, M.M12, 0.0),
			FPlane(M.M31, M.M33, M.M32, 0.0),
			FPlane(M.M21, M.M23, M.M22, 0.0),
			FPlane(M.M41 * Cm, M.M43 * Cm, M.M42 * Cm, 1.0));
		return FTransform(R);
	}

	// A colour of the core (as seen on a display, and allowed to go above 1) in linear light.
	inline float ToLinear(float V) { return V <= 0.0f ? 0.0f : FMath::Pow(V, 2.2f); }
	inline FLinearColor Lin(const pax::Vector3& C, float Alpha = 1.0f) { return FLinearColor(ToLinear(C.X), ToLinear(C.Y), ToLinear(C.Z), Alpha); }
	inline FColor Bytes(const pax::Color& C) { return FColor(C.R, C.G, C.B, C.A); }
}
