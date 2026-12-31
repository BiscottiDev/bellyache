// Plays the levels by itself. It keeps a few hundred runs going at once, tries everything a player could press, a fifth of a second
// at a time, and goes on with the best of them. What comes out proves that a level can be done, and becomes a rival.
//
//   UnrealEditor-Cmd Bellyache.uproject -run=BellyBot [-level=3] [-width=400] [-write]
#pragma once

#include "Belly/BellyGhost.h"
#include "Commandlets/Commandlet.h"
#include "BellyBot.generated.h"

struct FBellyPlan
{
	int32 Width = 400;
	/** Metres a second it tries to keep to; 0: as fast as it can */
	double Pace = 0.0;
	bool bFish = false;                    // wants them all
	double Most = 240.0;                   // gives up after so many seconds of play
	double Clock = 0.0;                    // when it starts, on the clock of the level
};

struct FBellyResult
{
	bool bDone = false;
	double Time = 0.0, Reached = 0.0;      // metres
	FVector Stuck = FVector::ZeroVector;
	int32 Fish = 0;
	int64 Ticks = 0;
	TMap<FString, int32> Ends;             // what killed the others at the farthest place
	TArray<FBellyInput> Inputs;            // one for every tick
	FBellyGhost Ghost;
};

namespace BellyBot
{
	FBellyResult Solve(const FBellyLevel& L, const FBellyPlan& Plan);
}

UCLASS()
class UBellyBotCommandlet : public UCommandlet
{
	GENERATED_BODY()
public:
	virtual int32 Main(const FString& Params) override;
};
