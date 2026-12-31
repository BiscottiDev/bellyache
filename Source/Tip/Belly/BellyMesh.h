// Turns the pure geometry of a level into something to look at: floating ice with a slippery top and a rough keel.
#pragma once

#include "Belly/BellySim.h"

class UProceduralMeshComponent;

/** Numbers of M_Belly.hlsl */
enum class EBellyLook : uint8 { Ice = 0, Snow = 1, Jelly = 2, Crumble = 3, Blink = 4, Fake = 5, Boost = 6, Wood = 7, Checker = 8, Lamp = 9, Pole = 10, Berg = 11 };

struct FBellyGeo
{
	TArray<FVector> V, N;
	TArray<int32> I;
	TArray<FVector2D> U0, U1, U2;
	TArray<FLinearColor> C;

	/** Everything in metres, the mesh comes out in centimetres */
	int32 Add(const FVector& P, const FVector& Normal, EBellyLook Look, float Top, float Edge, const FVector2D& Along = FVector2D::ZeroVector);
	void Tri(int32 A, int32 B, int32 D);
	/** A flat piece with its own corners; faces away from Inside */
	void Facet(const FVector& A, const FVector& B, const FVector& D, const FVector& Inside, EBellyLook Look, float Ta, float Tb, float Td, float Edge = 0.f);
	void Facet4(const FVector& A, const FVector& B, const FVector& D, const FVector& E, const FVector& Inside, EBellyLook Look, float Ta, float Tb, float Edge = 0.f);

	void Ribbon(const FBellyRibbon& B, int32 Seed);
	/** Ice that floats in the air: a flat top with this outline, a keel below. Around its own middle, top at Z = Half.Z */
	void Floe(TConstArrayView<FVector2D> Outline, double TopZ, double LowZ, double Keel, EBellyLook Look, int32 Seed);
	void Box(const FVector& At, const FQuat& Rot, const FVector& Half, EBellyLook Look);
	void Disc(double R0, double R1, EBellyLook Look);
	void Berg(double Radius, double High, int32 Seed);
	void Show(UProceduralMeshComponent* To, int32 Section = 0) const;

	static EBellyLook Of(EBellyStuff S);
	static TArray<FVector2D> Rect(double X, double Y, int32 Seed = 0);
	static TArray<FVector2D> Round(double R, int32 N, int32 Seed = 0);
};
