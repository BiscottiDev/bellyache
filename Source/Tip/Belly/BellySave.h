// What is remembered: times, medals, tuna, and every single death.
#pragma once

#include "GameFramework/SaveGame.h"
#include "BellySave.generated.h"

USTRUCT()
struct FBellyLevelSave
{
	GENERATED_BODY()
	UPROPERTY() bool bDone = false;
	UPROPERTY() float Best = 0.f;
	UPROPERTY() int32 Medal = 4;           // 0 platinum .. 3 bronze, 4 none
	UPROPERTY() int32 Fish = 0;            // mask
	UPROPERTY() int32 Deaths = 0, Tries = 0, Fewest = -1;
	UPROPERTY() TArray<float> Top;         // the best five times
};

UCLASS()
class UBellySave : public USaveGame
{
	GENERATED_BODY()
public:
	static UBellySave* Get();
	void Store();

	UPROPERTY() TArray<FBellyLevelSave> Levels;
	UPROPERTY() int32 Deaths = 0;
	UPROPERTY() float Marathon = 0.f;
	UPROPERTY() int32 MarathonDeaths = 0;
	UPROPERTY() int32 Rival = 0;           // whose ghost: 0..2, 3 only your own, 4 nobody
	UPROPERTY() bool bOwnGhost = true;
	UPROPERTY() int32 HatsSeen = 0;        // how many unlocked hats have been announced

	FBellyLevelSave& Of(int32 Level);
	bool Open(int32 Level);
	int32 Points() const;

	struct FHat { const TCHAR* Id; const TCHAR* Name; const TCHAR* Line; int32 Points; };
	static TConstArrayView<FHat> Hats();
	bool HasHat(const FString& Id) const;
};
