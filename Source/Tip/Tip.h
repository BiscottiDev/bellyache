#pragma once

#include "CoreMinimal.h"

DECLARE_LOG_CATEGORY_EXTERN(LogTip, Log, All);

/** Travels with every join; both sides have to agree */
#define TIP_VERSION TEXT("2.2.1")

namespace Tip
{
	constexpr float M = 100.f;                       // centimetres in a metre

	/** The rules use metres with y up; Unreal uses centimetres with Z up */
	inline FVector ToUE(double X, double Y, double Z) { return FVector(X * 100.0, Z * 100.0, Y * 100.0); }
	/** Yaw a in the rules looks along (sin a, cos a) in (x, z) */
	inline float YawToUE(double A) { return (float)FRotator::NormalizeAxis(90.0 - FMath::RadiansToDegrees(A)); }

	inline FLinearColor Hex(uint32 C, float A = 1.f) { FLinearColor L = FLinearColor::FromSRGBColor(FColor((uint8)(C >> 16), (uint8)(C >> 8), (uint8)C)); L.A = A; return L; }

	/** How far to go this frame to follow something: rate 10 means most of the way in a tenth of a second */
	inline float Follow(float Rate, float Dt) { return 1.f - FMath::Exp(-Rate * Dt); }
	inline float Smooth(float X, float A, float B) { const float T = FMath::Clamp((X - A) / (B - A), 0.f, 1.f); return T * T * (3.f - 2.f * T); }
	/** Shortest way from angle A to B in degrees */
	inline float Turn(float A, float B) { return FMath::FindDeltaAngleDegrees(A, B); }
	inline float Rnd(float A = 0.f, float B = 1.f) { return FMath::FRandRange(A, B); }
}
