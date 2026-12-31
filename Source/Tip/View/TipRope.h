// Ropes, hoses, strings and wires: one straight tube that the material M_Rope bends along a curve of four points.
#pragma once

#include "Anim/TipSpring.h"
#include "Components/StaticMeshComponent.h"
#include "CoreMinimal.h"
#include "TipRope.generated.h"

UCLASS()
class TIP_API UTipRope : public UStaticMeshComponent
{
	GENERATED_BODY()
public:
	UTipRope();

	/** Kinds as in Art/shaders/prop.hlsl: 2 metal, 3 rubber hose, 8 rope, 0 paint */
	void Look(const FLinearColor& Srgb, int32 Kind, float Glow = 0.f);
	/** The curve itself, in the world */
	void Curve(const FVector& A, const FVector& B, const FVector& C, const FVector& D, float Radius);
	/** Hangs between two points */
	void Hang(const FVector& A, const FVector& B, float Sag, float Radius);
	/** A hose of a given length that leaves A along ADir and enters B against BDir. It has weight and swings */
	void Reach(const FVector& A, const FVector& ADir, const FVector& B, const FVector& BDir, float Length, float Radius, float Dt);
	/** The next Reach keeps this far away from an upright post (a belly) */
	void Avoid(const FVector& Post, float Radius) { AvoidAt = Post; AvoidR = Radius; }
	void Daylight(float K);

	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;

private:
	FBox Around = FBox(FVector(-50.0), FVector(50.0));
	FTipSpring3 Swing;
	bool bFresh = true;
	float GlowK = 0.f, AvoidR = 0.f;
	FVector AvoidAt = FVector::ZeroVector;
};
