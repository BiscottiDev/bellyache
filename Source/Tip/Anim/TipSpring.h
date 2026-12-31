// Springs that do not care about the frame rate: solved exactly, so they never explode and look the same at 30 and at 300 fps.
#pragma once

#include "CoreMinimal.h"

struct FTipSpring
{
	float X = 0.f, V = 0.f;

	/** Hz: how fast it swings. Damp: 1 comes to rest without swinging, 0.4 wobbles nicely */
	float Step(float Goal, float Hz, float Damp, float Dt)
	{
		if (Dt <= 0.f) return X;
		const float W = UE_TWO_PI * Hz, O = X - Goal;
		if (Damp < 0.999f)
		{
			const float Wd = W * FMath::Sqrt(1.f - Damp * Damp), E = FMath::Exp(-Damp * W * Dt);
			float S, C;
			FMath::SinCos(&S, &C, Wd * Dt);
			const float B = (V + Damp * W * O) / Wd;
			const float N = E * (O * C + B * S);
			V = -Damp * W * N + E * Wd * (B * C - O * S);
			X = Goal + N;
		}
		else
		{
			const float E = FMath::Exp(-W * Dt), K = V + W * O;
			X = Goal + (O + K * Dt) * E;
			V = (V - K * W * Dt) * E;
		}
		return X;
	}
	void Kick(float Speed) { V += Speed; }
	void Snap(float To) { X = To; V = 0.f; }
};

/** The same for angles in degrees: always takes the short way round */
struct FTipSpringAngle : FTipSpring
{
	float Step(float Goal, float Hz, float Damp, float Dt)
	{
		FTipSpring::Step(X + FMath::FindDeltaAngleDegrees(X, Goal), Hz, Damp, Dt);
		X = FRotator::NormalizeAxis(X);
		return X;
	}
};

struct FTipSpring3
{
	FTipSpring A, B, C;
	FVector Step(const FVector& Goal, float Hz, float Damp, float Dt) { return FVector(A.Step((float)Goal.X, Hz, Damp, Dt), B.Step((float)Goal.Y, Hz, Damp, Dt), C.Step((float)Goal.Z, Hz, Damp, Dt)); }
	FVector Get() const { return FVector(A.X, B.X, C.X); }
	void Kick(const FVector& Speed) { A.V += (float)Speed.X; B.V += (float)Speed.Y; C.V += (float)Speed.Z; }
	void Snap(const FVector& To) { A.Snap((float)To.X); B.Snap((float)To.Y); C.Snap((float)To.Z); }
};
