// A run that really happened, to race against: yours, a friend's, or a rival's.
#pragma once

#include "Belly/BellySim.h"

struct FBellyGhost
{
	struct FSample { FVector3f P; FVector3f V; FVector3f N; uint8 Flags; };   // 1 ground, 2 dive, 4 dead
	static constexpr double Every = 0.05;

	FString Name;
	int32 Level = 0, Colour = 0, Deaths = 0;
	FString Hat;
	float Time = 0.f;
	/** What the clock of the level said when the run began */
	float Began = 0.f;
	uint32 Fish = 0;
	TArray<FSample> Samples;

	void Record(const FBellyState& S);
	/** Smooth in between */
	FSample At(double Run) const;
	bool Load(const FString& File);
	bool Save(const FString& File) const;
	void Write(FArchive& A);
};

/** Three rivals for every level. They were born from a search through thousands of runs and are very proud of it */
namespace BellyRivals
{
	constexpr int32 Count = 3;
	struct FWho { const TCHAR* Name; const TCHAR* Hat; int32 Colour; float Pace; const TCHAR* Win; const TCHAR* Lose; };
	/** 0 slow, 1 good, 2 unbearable */
	const FWho& Who(int32 i);
	/** Null if it was never made */
	const FBellyGhost* Run(int32 Level, int32 i);
	/** Platinum, gold, silver, bronze */
	const float* Medals(int32 Level);
	FString File(int32 Level, int32 i);
	void Forget();
}
