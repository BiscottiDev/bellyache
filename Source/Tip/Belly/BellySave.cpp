#include "Belly/BellySave.h"

#include "Belly/BellyLevels.h"
#include "Kismet/GameplayStatics.h"
#include "Test/TipScript.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	constexpr int32 Now = 3;
	FString Book() { return UTipScript::Active() ? UTipScript::Slot() : FString(TEXT("Bellyache")); }
	TStrongObjectPtr<UBellySave>& Held() { static TStrongObjectPtr<UBellySave> S; return S; }
}

UBellySave* UBellySave::Get()
{
	TStrongObjectPtr<UBellySave>& S = Held();
	if (!S.IsValid())
	{
		// tests start with an empty book and never write into the player's
		UBellySave* Old = UTipScript::Writes() ? Cast<UBellySave>(UGameplayStatics::LoadGameFromSlot(Book(), 0)) : nullptr;
		S.Reset(Old ? Old : NewObject<UBellySave>());
		if (!Old) S->Version = Now;
		S->Update();
	}
	return S.Get();
}

void UBellySave::Update()
{
	if (Levels.Num() < BellyLevels::Count) Levels.SetNum(BellyLevels::Count);
	if (Cups.Num() < 6) Cups.SetNumZeroed(6);
	if (Version >= Now) return;
	if (UTipScript::Writes()) UGameplayStatics::SaveGameToSlot(this, Book() + FString::Printf(TEXT("_v%d"), FMath::Max(1, Version)), 0);          // for anybody who wants to go back
	if (Version == 2)
	{
		// 2.1 has rounder corners, better flippers and more laps: old times say nothing about it. What was won stays won
		for (FBellyLevelSave& L : Levels) { L.Best = L.Lap = 0.f; L.Top.Reset(); }
		Version = Now;
		return;
	}
	// The first version had other tracks and other laws of nature. Its times mean nothing here, but nobody loses a hat, or a level that was open
	HatPoints = 0;
	for (const FBellyLevelSave& L : Levels) HatPoints += (L.bDone ? 4 - L.Medal : 0) + (FMath::CountBits((uint32)L.Fish) >= 3 ? 1 : 0);
	TArray<bool> WasOpen;
	for (int32 i = 0; i < Levels.Num(); ++i) WasOpen.Add(i < 3 || Levels[i].bDone || Levels[i - 1].bDone || Levels[i - 1].Deaths >= 40);
	for (int32 i = 0; i < Levels.Num(); ++i)
	{
		FBellyLevelSave L;
		L.bFree = WasOpen[i];
		L.Deaths = Levels[i].Deaths;
		Levels[i] = L;
	}
	Rival = 0;
	Version = Now;
}

void UBellySave::Store() { if (UTipScript::Writes()) UGameplayStatics::SaveGameToSlot(this, Book(), 0); }

FBellyLevelSave& UBellySave::Of(int32 Level) { return Levels[FMath::Clamp(Level, 1, BellyLevels::Count) - 1]; }

bool UBellySave::Open(int32 Level)
{
	// the first three are free; later ones want the one before, or enough suffering in it. Those for experts open all at once
	const FBellyLevelSave& B = Of(Level > BellyLevels::Easy ? BellyLevels::Easy : Level - 1);
	return Level <= 3 || Of(Level).bFree || Of(Level).bDone || B.bDone || (B.Deaths >= Mercy && B.Tries > 0);
}

int32 UBellySave::Points() const
{
	int32 P = 0;
	for (const FBellyLevelSave& L : Levels) P += (L.bDone ? 4 - L.Medal : 0) + (FMath::CountBits((uint32)L.Fish) >= 3 ? 1 : 0) + FMath::Clamp(L.Won, 0, 3);
	return P;
}

TConstArrayView<UBellySave::FHat> UBellySave::Hats()
{
	static const FHat All[] = {
		{ TEXT("none"), TEXT("Head"), TEXT("Your own. No refunds."), 0, 0 },
		{ TEXT("beanie"), TEXT("Beanie"), TEXT("Knitted by somebody who believes in you."), 0, 0 },
		{ TEXT("party"), TEXT("Party Hat"), TEXT("The party is you, in a barrier."), 3, 2 },
		{ TEXT("headphones"), TEXT("Headphones"), TEXT("Blocks out advice."), 8, 5 },
		{ TEXT("propeller"), TEXT("Propeller"), TEXT("Does not help. We checked."), 14, 9 },
		{ TEXT("tophat"), TEXT("Top Hat"), TEXT("Overtake like a gentleman."), 21, 14 },
		{ TEXT("pirate"), TEXT("Pirate"), TEXT("You go into the sea a lot. It fits."), 29, 19 },
		{ TEXT("viking"), TEXT("Viking"), TEXT("Historically inaccurate, like your steering."), 38, 26 },
		{ TEXT("astronaut"), TEXT("Astronaut"), TEXT("For the parts without a floor."), 48, 34 },
		{ TEXT("crown"), TEXT("Crown"), TEXT("Sir Slidealot wants it back."), 60, 43 } };
	return All;
}

bool UBellySave::HasHat(const FString& Id) const
{
	for (const FHat& H : Hats()) if (Id == H.Id) return Points() >= H.Points || HatPoints >= H.Was;
	return false;
}