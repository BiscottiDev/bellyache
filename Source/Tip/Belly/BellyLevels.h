// The ten levels. Each is written like directions to a friend: go so far, bend, jump here, mind the seal.
#pragma once

#include "Belly/BellySim.h"

namespace BellyLevels
{
	constexpr int32 Count = 10;
	/** 1..10 */
	const FBellyLevel& Get(int32 Number);
	/** Faults in the layout: pieces that run into each other, things out of reach. Empty is good */
	TArray<FString> Check(const FBellyLevel& L);
}

/** Lays slides through space. Looks along its yaw; everything is put down where it stands */
class FBellyTurtle
{
public:
	explicit FBellyTurtle(FBellyLevel& InL) : L(InL) {}

	FBellyLevel& L;
	FVector P = FVector::ZeroVector;       // on the surface
	float Yaw = 0.f, Pitch = 0.f, Bank = 0.f;
	float Half = 3.5f, Bowl = 0.f, Rail = 0.f;
	EBellyStuff Stuff = EBellyStuff::Ice;
	int32 Cliff = -1;                      // the wall under the next piece, waiting to hear how wide that is

	FVector Fwd() const { return FRotator(0, Yaw, 0).Vector(); }
	FVector Right() const { return FRotator(0, Yaw + 90.f, 0).Vector(); }
	FVector Spot(double Side, double Up = 0.0, double Ahead = 0.0) const { return P + Right() * Side + Fwd() * Ahead + FVector(0, 0, Up); }

	/** New cross-section from here on; the next Go glides over to it */
	FBellyTurtle& Shape(float InHalf, float InBowl = 0.f, float InRail = 0.f) { WantHalf = InHalf; WantBowl = InBowl; WantRail = InRail; if (!bOpen) { Half = InHalf; Bowl = InBowl; Rail = InRail; } return *this; }
	FBellyTurtle& Make(EBellyStuff S) { if (S != Stuff) Close(); Stuff = S; return *this; }
	/** So many metres along the ground, ending at this slope (degrees, down is negative), turning by so much, leaning by so much */
	FBellyTurtle& Go(float Metres, float PitchEnd, float Turn = 0.f, float BankEnd = 0.f);
	/** All the way round. Needs about 25 m/s */
	FBellyTurtle& Loop(float Radius, float Shift);
	void Close() { bOpen = false; }
	/** Through the air to the next thing. Arc: how high the way goes above the straight line */
	FBellyTurtle& Hop(float Metres, float Up = 0.f, float Side = 0.f, float Arc = 1.2f);
	/** A block whose near edge is here; then stands at its far edge */
	FBellyPart& Slab(float HalfX, float HalfY, EBellyStuff S = EBellyStuff::Ice, float HalfZ = 0.45f);

	// ---- company
	FBellyPart& Seal(float Side, float Ahead = 0.f, float Punch = 12.f);
	FBellyPart& Sweeper(float Reach, float DegreesASecond, float Phase = 0.f, float Ahead = 0.f);
	FBellyPart& Pendulum(const TCHAR* Model, float Radius, float Rope, float Swing, float Every, float Phase = 0.f, float Ahead = 0.f, float Side = 0.f);
	FBellyPart& Stomper(float Side, float Every, float Phase, float Ahead = 0.f);
	FBellyPart& Slider(const TCHAR* Model, const FVector& HalfSize, float Way, float Every, float Phase, float Ahead = 0.f);
	FBellyPart& Orca(float Side, float High, float Every, float Phase, float Ahead = 0.f);
	FBellyPart& Rock(const TCHAR* Model, float Radius, float Side, float Ahead = 0.f, float Scale = 1.f);

	void Checkpoint();
	void Finish(bool bFake = false);
	/** Throws the penguin so that it comes down so far ahead and so much higher */
	void Toaster(float Metres, float Up, float High, float Side = 0.f);
	void Boost(float Speed, float Metres = 3.f);
	void Fish(float Side = 0.f, float Up = 0.7f, float Ahead = 0.f);
	void Sign(const TCHAR* Text, float Ahead = 0.f);
	void Wind(float Side, float Metres, float Every, float Phase, float Up = 0.f);
	void Fan(float Side, const TCHAR* Clip, float Up = 0.f, float Ahead = 0.f);
	void Decor(const TCHAR* Model, float Side, float Up, float Ahead, float Turn, float Scale = 1.f);

private:
	float WantHalf = 3.5f, WantBowl = 0.f, WantRail = 0.f;
	bool bOpen = false;
	void Put(FBellyRibbon& B);
	FBellyRibbon& Ribbon();
};
