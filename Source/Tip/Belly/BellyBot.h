// Races every level by itself, much faster than any clock: proves that it can be done, that every short cut works and every fish can
// be had, and says how long somebody good needs, and somebody like us. The medals come from these numbers.
//
//   UnrealEditor-Cmd Bellyache.uproject -run=BellyBot [-level=3] [-seeds=6]
#pragma once

#include "Belly/BellyDriver.h"
#include "Commandlets/Commandlet.h"
#include "BellyBot.generated.h"

struct FBellyTry
{
	bool bDone = false;
	double Time = 0.0, Way = 0.0;
	int32 Deaths = 0, Hits = 0, Cuts = 0, Chain = 0;
	uint32 Fish = 0;
};

namespace BellyBot
{
	/** 0 as good as it gets, 1 somebody who is used to it, 2 somebody on the first evening. The last two want a keyboard */
	FBellySkill Person(int32 Kind);
	/** One whole race, alone on the ice. OnlyCut: takes this short cut whenever it comes by, and no other. bKeys: with fingers on a
	 *  keyboard, where everything is all or nothing, and a little late */
	FBellyTry Race(const FBellyLevel& L, const FBellyLine& Line, const FBellySkill& Skill, int32 Seed, int32 OnlyCut = -1, bool bFish = false, bool bKeys = false, double Most = 900.0);
}

UCLASS()
class UBellyBotCommandlet : public UCommandlet
{
	GENERATED_BODY()
public:
	virtual int32 Main(const FString& Params) override;
};