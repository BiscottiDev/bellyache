#include "Belly/BellySave.h"

#include "Belly/BellyLevels.h"
#include "Kismet/GameplayStatics.h"
#include "Test/TipScript.h"
#include "UObject/StrongObjectPtr.h"

namespace { FString Book() { return UTipScript::Active() ? UTipScript::Slot() : FString(TEXT("Bellyache")); } TStrongObjectPtr<UBellySave>& Held() { static TStrongObjectPtr<UBellySave> S; return S; } }

UBellySave* UBellySave::Get()
{
	TStrongObjectPtr<UBellySave>& S = Held();
	if (!S.IsValid())
	{
		// tests start with an empty book and never write into the player's
		UBellySave* Old = UTipScript::Writes() ? Cast<UBellySave>(UGameplayStatics::LoadGameFromSlot(Book(), 0)) : nullptr;
		S.Reset(Old ? Old : NewObject<UBellySave>());
		if (S->Levels.Num() < BellyLevels::Count) S->Levels.SetNum(BellyLevels::Count);
	}
	return S.Get();
}

void UBellySave::Store() { if (UTipScript::Writes()) UGameplayStatics::SaveGameToSlot(this, Book(), 0); }

FBellyLevelSave& UBellySave::Of(int32 Level) { return Levels[FMath::Clamp(Level, 1, BellyLevels::Count) - 1]; }

bool UBellySave::Open(int32 Level)
{
	// the first three are free; later ones want the one before, or enough suffering in it
	return Level <= 3 || Of(Level).bDone || Of(Level - 1).bDone || Of(Level - 1).Deaths >= 40;
}

int32 UBellySave::Points() const
{
	int32 P = 0;
	for (const FBellyLevelSave& L : Levels) P += (L.bDone ? 4 - L.Medal : 0) + (FMath::CountBits((uint32)L.Fish) >= 3 ? 1 : 0);
	return P;
}

TConstArrayView<UBellySave::FHat> UBellySave::Hats()
{
	static const FHat All[] = {
		{ TEXT("none"), TEXT("Head"), TEXT("Your own. No refunds."), 0 },
		{ TEXT("beanie"), TEXT("Beanie"), TEXT("Knitted by somebody who believes in you."), 0 },
		{ TEXT("party"), TEXT("Party Hat"), TEXT("The party is you, falling."), 2 },
		{ TEXT("headphones"), TEXT("Headphones"), TEXT("Blocks out advice."), 5 },
		{ TEXT("propeller"), TEXT("Propeller"), TEXT("Does not help. We checked."), 9 },
		{ TEXT("tophat"), TEXT("Top Hat"), TEXT("Fall like a gentleman."), 14 },
		{ TEXT("pirate"), TEXT("Pirate"), TEXT("You go into the sea a lot. It fits."), 19 },
		{ TEXT("viking"), TEXT("Viking"), TEXT("Historically inaccurate, like your steering."), 26 },
		{ TEXT("astronaut"), TEXT("Astronaut"), TEXT("For the parts without a floor."), 34 },
		{ TEXT("crown"), TEXT("Crown"), TEXT("Sir Slidealot wants it back."), 43 } };
	return All;
}

bool UBellySave::HasHat(const FString& Id) const
{
	for (const FHat& H : Hats()) if (Id == H.Id) return Points() >= H.Points;
	return false;
}
