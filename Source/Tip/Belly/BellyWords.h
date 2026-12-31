// Everything the game says behind your back.
#pragma once

#include "CoreMinimal.h"

enum class EBellyDeath : uint8;

namespace BellyWords
{
	/** After a death. Knows how often this happened, and whether it was just before the end */
	FString Died(EBellyDeath How, int32 Deaths, double Share, int32 SameSpot);
	/** Over the finish line. Medal: 0 platinum .. 3 bronze, 4 none */
	FString Won(int32 Medal, int32 Deaths);
	FString Bonk();
	FString Perfect();
	FString Quit();
	/** Something about you, for the title screen */
	FString Rank(int32 Points, int32 Deaths);
	/** 10, 25, 50, 100 ... deaths. Empty: nothing special */
	FString Milestone(int32 Deaths);
	const TCHAR* Medal(int32 i);
	FString Time(float Seconds, bool bSign = false);
}
