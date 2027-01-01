// Races every level by itself, much faster than any clock: proves that it can be done, that every short cut works and every fish can
// be had, and says how long somebody good needs, and somebody like us. The medals come from these numbers.
//
//   UnrealEditor-Cmd Bellyache.uproject -run=BellyBot [-level=3] [-seeds=6]
//   ... -runs=<folder of ghosts>       what happened in races that people drove, corner by corner with -all
//   ... -wild                          the same for somebody who never brakes
#pragma once

#include "Belly/BellyDriver.h"
#include "Commandlets/Commandlet.h"
#include "BellyBot.generated.h"

struct FBellyGhost;

struct FBellyTry
{
	bool bDone = false;
	double Time = 0.0, Way = 0.0;
	int32 Deaths = 0, Hits = 0, Cuts = 0, Chain = 0;
	uint32 Fish = 0;
	TArray<TPair<float, uint8>> Ends;      // metres of the lap, and an EBellyDeath, for every accident
	TArray<TPair<float, float>> Crawls;    // metres of the lap, and seconds it went slower than 60 km/h there
};

namespace BellyBot
{
	/** 0 as good as it gets, 1 somebody who is used to it, 2 somebody on the first evening. The last two want a keyboard.
	 *  3 somebody in love with speed: hops all the time and never brakes, however sharp the corner. 4 the same, but knows the corners, and
	 *  brakes a little too late for each of them. 5 does not know them, but goes on the edge when it is too fast */
	FBellySkill Person(int32 Kind);
	/** One whole race, alone on the ice. OnlyCut: takes this short cut whenever it comes by, and no other. bKeys: with fingers on a
	 *  keyboard, where everything is all or nothing, and a little late */
	FBellyTry Race(const FBellyLevel& L, const FBellyLine& Line, const FBellySkill& Skill, int32 Seed, int32 OnlyCut = -1, bool bFish = false, bool bKeys = false, double Most = 900.0, FBellyGhost* Record = nullptr, EBellyHands Hands = EBellyHands::Holds);
}

UCLASS()
class UBellyBotCommandlet : public UCommandlet
{
	GENERATED_BODY()
public:
	virtual int32 Main(const FString& Params) override;
};