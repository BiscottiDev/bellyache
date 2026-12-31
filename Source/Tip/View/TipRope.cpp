#include "View/TipRope.h"

#include "View/TipAssets.h"

UTipRope::UTipRope()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetUsingAbsoluteLocation(true);
	SetUsingAbsoluteRotation(true);
	SetUsingAbsoluteScale(true);
	bUseAttachParentBound = false;
	SetCustomPrimitiveDataVector4(0, FVector4(0, 1, 0, 0));
	SetCustomPrimitiveDataVector4(4, FVector4(0.13, 0.13, 0.15, 3.1));
}

void UTipRope::Look(const FLinearColor& Srgb, int32 Kind, float Glow)
{
	GlowK = Glow;
	SetCustomPrimitiveDataVector4(4, FVector4(Srgb.R, Srgb.G, Srgb.B, Kind + 0.1f));
}

void UTipRope::Daylight(float K) { SetCustomPrimitiveDataVector4(0, FVector4(0, K, 0, 0)); }

FBoxSphereBounds UTipRope::CalcBounds(const FTransform& LocalToWorld) const { return FBoxSphereBounds(Around).TransformBy(FTransform(LocalToWorld.GetTranslation())); }

void UTipRope::Curve(const FVector& A, const FVector& B, const FVector& C, const FVector& D, float Radius)
{
	if (!GetStaticMesh()) SetStaticMesh(TipAssets::Mesh(TEXT("rope")));
	const FVector b = B - A, c = C - A, d = D - A;
	Around = FBox(ForceInit);
	for (const FVector& P : { FVector::ZeroVector, b, c, d }) Around += P;
	Around = Around.ExpandBy(Radius + 2.0);
	SetWorldLocation(A);
	const float Length = (float)((b.Size() + (c - b).Size() + (d - c).Size() + d.Size()) * 0.5);
	SetCustomPrimitiveDataVector4(8, FVector4(b, Radius));
	SetCustomPrimitiveDataVector4(12, FVector4(c, Length));
	SetCustomPrimitiveDataVector4(16, FVector4(d, GlowK));
}

void UTipRope::Hang(const FVector& A, const FVector& B, float Sag, float Radius)
{
	const FVector Drop(0, 0, -Sag * 4.0 / 3.0);
	Curve(A, FMath::Lerp(A, B, 1.0 / 3.0) + Drop, FMath::Lerp(A, B, 2.0 / 3.0) + Drop, B, Radius);
}

void UTipRope::Reach(const FVector& A, const FVector& ADir, const FVector& B, const FVector& BDir, float Length, float Radius, float Dt)
{
	// what the hose is too long for hangs down
	const float Gap = (float)FVector::Dist(A, B), Spare = FMath::Max(0.f, Length - Gap);
	const FVector Mid = (A + B) * 0.5 + (ADir + BDir) * Length * 0.10 + FVector(0, 0, -Spare * 0.52f);
	if (bFresh || FVector::DistSquared(Swing.Get(), Mid) > 250.0 * 250.0) { Swing.Snap(Mid); bFresh = false; }
	const FVector M = Swing.Step(Mid, 2.6f, 0.38f, Dt);
	FVector P1 = A + ADir * Length * 0.22 + (M - (A + B) * 0.5) * 0.85, P2 = B + BDir * Length * 0.22 + (M - (A + B) * 0.5) * 0.85;
	if (AvoidR > 0.f)
	{
		// push the curve out of the belly: first its middle is measured, then both handles move by what is missing
		for (int32 i = 0; i < 2; ++i) for (const double T : { 0.35, 0.5, 0.65 })
		{
			const double U = 1.0 - T;
			const FVector P = A * (U * U * U) + P1 * (3 * U * U * T) + P2 * (3 * U * T * T) + B * (T * T * T);
			FVector Off = (P - AvoidAt) * FVector(1, 1, 0);
			const double R = Off.Size();
			if (R > 1.0 && R < AvoidR) { Off *= (AvoidR - R) / R / (3 * U * T); P1 += Off * 0.8; P2 += Off * 0.8; }
		}
	}
	Curve(A, P1, P2, B, Radius);
}
