// What is remembered: times, medals, cups, fish, and every single death.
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
	UPROPERTY() float Lap = 0.f;           // the best single lap
	UPROPERTY() int32 Won = 0;             // against which rivals: 0 nobody, 1 .. 3 as hard as that
	UPROPERTY() bool bFree = false;        // open, whatever the rule says: it was open in the first version of the game
};

UCLASS()
class UBellySave : public USaveGame
{
	GENERATED_BODY()
public:
	static UBellySave* Get();
	void Store();

	UPROPERTY() int32 Version = 0;
	UPROPERTY() TArray<FBellyLevelSave> Levels;
	UPROPERTY() int32 Deaths = 0;
	/** The Grand Slide, ten in a row, and the Bad Idea Tour, the last five: the best place for each kind of rivals, 0 never finished */
	UPROPERTY() TArray<int32> Cups;
	UPROPERTY() int32 Rival = 0;           // whom to race: 0..2 how hard they are, 3 nobody but the clock
	UPROPERTY() bool bOwnGhost = true;
	UPROPERTY() bool bLine = true;         // the best line is painted on the ice
	UPROPERTY() bool bPace = true;         // the co-driver reads out the next corner
	UPROPERTY() int32 HatPoints = 0;       // points from the first version: a hat once given stays given

	FBellyLevelSave& Of(int32 Level);
	bool Open(int32 Level);
	int32 Points() const;
	static constexpr int32 MostPoints = 120;
	static constexpr int32 Mercy = 25;     // so many deaths open the next level too

	struct FHat { const TCHAR* Id; const TCHAR* Name; const TCHAR* Line; int32 Points, Was; };
	static TConstArrayView<FHat> Hats();
	bool HasHat(const FString& Id) const;
private:
	void Update();
};