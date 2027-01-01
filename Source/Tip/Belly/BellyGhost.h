// Who you race against: seven penguins with a character, and yourself, earlier.
#pragma once

#include "Belly/BellyDriver.h"
#include "Belly/BellySim.h"

/** A run that really happened */
struct FBellyGhost
{
	struct FSample { FVector3f P; FVector3f V; FVector3f N; float Yaw; float Way; uint8 Flags; };   // 1 ground, 2 beans, 4 dead
	static constexpr double Every = 0.05;

	FString Name;
	int32 Level = 0, Colour = 0, Deaths = 0;
	FString Hat;
	float Time = 0.f;
	uint32 Fish = 0;
	TArray<FSample> Samples;

	void Record(const FBellyState& S);
	/** Smooth in between */
	FSample At(double Run) const;
	/** When it was that far for the first time, seconds; below zero: never */
	double TimeAt(double Way) const;
	bool Load(const FString& File);
	bool Save(const FString& File) const;
	void Write(FArchive& A);
};

/** The other seven. They play by the same rules as you, press the same keys, and complain about the same corners */
namespace BellyRivals
{
	constexpr int32 Count = 7;
	/** Three ways they can feel about you */
	constexpr int32 Moods = 3;
	/** Talent: 0 the slowest of them .. 1 the fastest. Nerve: how often they take a short cut. Beans: how well they use them */
	struct FWho { const TCHAR* Name; const TCHAR* Hat; int32 Colour; float Talent, Nerve, Beans; const TCHAR* Win; const TCHAR* Lose; };
	const FWho& Who(int32 i);
	/** Hard: 0 a Sunday trip, 1 a race, 2 no friends any more */
	/** bPro: on the circuits for people who have beaten all of them */
	FBellySkill Skill(int32 i, int32 Hard, bool bPro);
	const TCHAR* MoodName(int32 Hard);
	const TCHAR* MoodLine(int32 Hard);
}