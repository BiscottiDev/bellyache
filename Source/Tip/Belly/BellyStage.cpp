// Who comes and goes, the flow of a game, keys, the race itself, and friends far away.
#include "Belly/BellyStage.h"

#include "Belly/BellyPad.h"

#include <atomic>

#include "Anim/TipPenguin.h"
#include "Async/Async.h"
#include "Audio/TipMusic.h"
#include "Audio/TipSound.h"
#include "Belly/BellyBot.h"
#include "Belly/BellyGame.h"
#include "Belly/BellyLevels.h"
#include "Belly/BellySave.h"
#include "Belly/BellyUi.h"
#include "Belly/BellyWords.h"
#include "Core/Items.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Game/TipSettings.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Test/TipScript.h"
#include "Tip.h"
#include "View/TipAir.h"
#include "View/TipAssets.h"
#include "View/TipFx.h"
#include "View/TipSea.h"
#include "View/TipSky.h"

using Tip::Follow;

namespace
{
	constexpr double Cm = 100.0;
	/** Points of the Grand Slide, first to last. Everybody who arrives gets something */
	constexpr int32 Prizes[] = { 10, 7, 5, 4, 3, 2, 2, 1 };

	/** The circuits are worked out once, while the pictures are still loading */
	bool LevelsReady()
	{
		static std::atomic<int32> At = 0;
		if (At == 0) { At = 1; Async(EAsyncExecution::Thread, [] { BellyLevels::Warm(); At = 2; }); }
		return At == 2;
	}
}

// ------------------------------------------------------------------------------------------------ coming and going

/** What flies up when somebody lands beside the road: snow, ash, sand or the dust of the Moon */
static FLinearColor DustOf(EBellyWorld W)
{
	switch (W)
	{
	case EBellyWorld::Fire: return FLinearColor(0.24f, 0.215f, 0.205f);
	case EBellyWorld::Deep: return FLinearColor(0.74f, 0.66f, 0.47f);
	case EBellyWorld::Moon: return FLinearColor(0.44f, 0.43f, 0.415f);
	default: return FLinearColor::White;
	}
}

ABellyStage::ABellyStage()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>("Root");
}

void ABellyStage::Begin()
{
	LevelsReady();
	TipAssets::Preload();
	UWorld* W = GetWorld();
	FActorSpawnParameters Q;
	Q.Owner = this;
	Q.ObjectFlags |= RF_Transient;
	Sky = W->SpawnActor<ATipSky>(Q);
	Sea = W->SpawnActor<ATipSea>(Q);
	Fx = W->SpawnActor<ATipFx>(Q);
	Air = W->SpawnActor<ATipAir>(Q);
	Sound = W->SpawnActor<ATipSound>(Q);
	Fx->Sea = Sea;
	Me = NewPenguin();
	Me->SetActorHiddenInGame(true);
	Dress();
	if (GEngine && GEngine->GameViewport)
	{
		Ui = SNew(SBellyRoot).Stage(this);
		GEngine->GameViewport->AddViewportWidgetContent(Ui.ToSharedRef(), 10);
	}
	Turn(Boss->Online() ? EBellyPage::Lobby : EBellyPage::Title);
	if (!BellyNet::Trouble.IsEmpty() && !Boss->Online()) Turn(EBellyPage::Net);
}

const UTipMusic* ABellyStage::Music() const { return Sound ? Sound->Tunes() : nullptr; }

void ABellyStage::EndPlay(const EEndPlayReason::Type Why)
{
	if (Ui)
	{
		if (GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Ui.ToSharedRef());
		Ui.Reset();
	}
	for (AActor* A : { (AActor*)Sky.Get(), (AActor*)Sea.Get(), (AActor*)Fx.Get(), (AActor*)Air.Get(), (AActor*)Sound.Get(), (AActor*)Me.Get() }) if (A) A->Destroy();
	for (ATipPenguin* P : Pool) if (P) P->Destroy();
	for (ATipPenguin* P : FanPool) if (P) P->Destroy();
	Super::EndPlay(Why);
}

void ABellyStage::Dress()
{
	const UTipSettings* T = UTipSettings::Get();
	if (Me) Paint(Me, T->Colour, UBellySave::Get()->HasHat(T->Hat) ? T->Hat : TEXT("none"), false);
	if (Boss && Boss->GetPlayerState<ABellyPlayer>()) Boss->TellLook();
}

void ABellyStage::Tone(FName Name, float Volume, float Pitch)
{
	if (!Sound) return;
	if (Name.ToString().StartsWith(TEXT("swell_"))) Sound->Swell(Name);
	else Sound->Near(Name, Volume, Pitch);
}

void ABellyStage::Say(const FString& Text, float Seconds, bool bLoud)
{
	// whoever races wants to see the road: nobody says a word before it is over
	if (Text.IsEmpty() || Mode == EBellyMode::Ready || Mode == EBellyMode::Run) return;
	// nobody reads a queue: what is being said may finish, everything that waits is replaced
	if (bLoud || (Lines.Num() && Lines[0].T > 1.2f)) Lines.Reset();
	while (Lines.Num() > 1) Lines.Pop();
	Lines.Add({ Text, 0.f, Seconds, bLoud });
}

void ABellyStage::Shout(const FString& Text, const FLinearColor& C, float Big) { if (!Text.IsEmpty() && Mode != EBellyMode::Ready && Mode != EBellyMode::Run) Pop = { Text, 0.f, Big, C }; }

// ------------------------------------------------------------------------------------------------ the flow of a game

FString ABellyStage::GhostFile() const { return FPaths::ProjectSavedDir() / FString::Printf(TEXT("Ghosts/%s%02d.run"), UTipScript::Active() ? *(UTipScript::Slot() + TEXT("_")) : TEXT(""), L->Number); }

int32 ABellyStage::Hard() const
{
	if (Boss->Online()) return 3;
	const int32 R = UBellySave::Get()->Rival;
	return bGrand && R > 2 ? 1 : R;
}

int32 ABellyStage::Lamps() const { return Mode == EBellyMode::Ready && Countdown <= LampsLong ? FMath::Clamp(1 + (int32)((LampsLong - Countdown) / LampEvery), 0, 5) : 0; }

void ABellyStage::Open(int32 Number, EBellyMode How)
{
	L = &BellyLevels::Get(Number);
	SameSpot = 0;
	LastSpot = -100;
	bGrand = bGrand && How != EBellyMode::Show;
	if (How != EBellyMode::Show) ++UBellySave::Get()->Of(Number).Tries;
	if (Loaded != L->Number)
	{
		// a new world is built behind a curtain
		Clear();
		Loaded = 0;
		Cover = 1.f;
		Mode = BuildMode = How;
		BuildIn = 3;
	}
	else Go(How);
}

void ABellyStage::Go(EBellyMode To)
{
	Mode = To;
	ModeT = 0.f;
	Left = 0.0;
	DeadT = FlatT = 0.f;
	Countdown = To == EBellyMode::Ready ? LampsLong + IntroLong : 0.f;
	bAgain = bLastPart = false;
	Pressed = -1.f;
	CountSaid = 0;
	NewRun = FBellyGhost();
	bFreshBody = bFreshCam = true;
	bSentDone = bGoPress = bSettled = false;
	bHeld = true;
	SplitT = CornerT = ChainT = GasT = HitT = FalseT = 9.f;
	LapFrom = LapLast = 0.f;
	LapBest = 0.f;
	LapTimes.Reset();
	WrongT = 0.f;
	Corner.Reset();
	NextWord = 0;
	NextCorner = -1;
	LookYaw = LookPitch = Rush = Kick = 0.f;
	LookIdle = 9.f;
	Shot = -1;
	Home.Reset();
	Pop = Beat = FShout();
	Lineup();
	Was = S;
	Rank();
	LastPlace = Place();
	PlaceT = 0.f;
	if (To == EBellyMode::Ready) Say(L->Motto, 5.5f);
	if (Sound && Sound->Tunes())
	{
		TArray<FName> Soon = { "title", "menu" };
		if (To == EBellyMode::Ready) Soon.Append({ *L->Tune, *(L->Tune + TEXT("_last")), "grid", "final_lap", "best_first", "best", "good_first", "good", "bad_first", "bad" });
		Sound->Tunes()->Fetch(Soon);
	}
}

FBellyRacer& ABellyStage::Enter(const FString& Name, int32 Colour, const FString& Hat, bool bGhost)
{
	ATipPenguin* Free = nullptr;
	for (ATipPenguin* X : Pool) if (!Others.ContainsByPredicate([X](const FBellyRacer& O) { return O.Body == X; })) { Free = X; break; }
	if (!Free) { Free = NewPenguin(); Free->SetActorHiddenInGame(true); Pool.Add(Free); }
	FBellyRacer& R = Others.AddDefaulted_GetRef();
	R.Body = Free;
	R.Name = Name;
	R.Hat = Hat;
	R.Colour = Colour;
	R.bGhost = bGhost;
	Paint(Free, Colour, Hat, bGhost);
	return R;
}

void ABellyStage::Lineup()
{
	Others.Reset();
	for (ATipPenguin* P : Pool) if (P) P->SetActorHiddenInGame(true);
	const UBellySave* Save = UBellySave::Get();
	const int32 How = Hard();
	Seed = FMath::Rand();
	OwnRun = FBellyGhost();
	S.Clock = 0.0;
	const auto Rival = [&](int32 i, int32 Talent) -> FBellyRacer&
	{
		const BellyRivals::FWho& W = BellyRivals::Who(i);
		FBellyRacer& R = Enter(W.Name, W.Colour, W.Hat, false);
		R.Who = i;
		R.bDrives = true;
		R.Driver.Skill = BellyRivals::Skill(i, Talent, L->bSoar);
		return R;
	};
	if (Mode == EBellyMode::Show)
	{
		// a race that has been going on for a while
		const double From = FMath::FRandRange(0.0, L->Lap - 200.0);
		for (int32 i = 0; i < BellyRivals::Count; ++i)
		{
			FBellyRacer& R = Rival(i, 2);
			double Way = From + 90.0 - i * 12.0;
			while (BellySim::OnWay(*L, Way).bGap) Way -= 9.0;
			BellySim::Begin(*L, R.S, i);
			BellySim::Place(*L, R.S, Way, i % 2 ? 1.6 : -1.6, 24.0);
			R.S.Best = Way;
			R.S.Check = -1;
			while (R.S.Check + 1 < L->CheckCount() && L->CheckWay(R.S.Check + 1) <= Way) ++R.S.Check;
			R.Driver.Begin(*L, Seed + i, true);
			R.Was = R.S;
			R.Way = Way;
		}
		BellySim::Begin(*L, S);
		return;
	}
	int32 Slot = 0;
	if (Boss->Online())
	{
		// everybody works out the same order
		if (const ABellyState* G = GetWorld()->GetGameState<ABellyState>()) for (const APlayerState* Q : G->PlayerArray) if (Q && Boss->PlayerState && Q->GetPlayerId() < Boss->PlayerState->GetPlayerId()) ++Slot;
		Slot = FMath::Min(Slot, 7);
	}
	else
	{
		if (UTipScript::Writes() && OwnRun.Load(GhostFile()) && OwnRun.Level != L->Number) OwnRun = FBellyGhost();
		if (How < 3)
		{
			// the good ones stand in front, and you behind everybody. In the Grand Slide whoever has the fewest points may go first
			TArray<int32> Grid;
			for (int32 i = 0; i <= BellyRivals::Count; ++i) Grid.Add(i < BellyRivals::Count ? i + 1 : 0);
			if (bGrand && GrandAt > 0) Grid.StableSort([this](int32 A, int32 B) { return GrandPoints[A] < GrandPoints[B]; });
			for (int32 i = 0; i < Grid.Num(); ++i)
			{
				if (Grid[i] == 0) { Slot = i; continue; }
				FBellyRacer& R = Rival(Grid[i] - 1, How);
				BellySim::Begin(*L, R.S, i);
				R.Driver.Begin(*L, Seed + i * 13);
				R.Was = R.S;
				R.Way = R.S.Way;
			}
		}
		else if (Save->bOwnGhost && OwnRun.Samples.Num()) Enter(TEXT("You, earlier"), 0, TEXT("none"), true);
	}
	BellySim::Begin(*L, S, Slot);
	if (bPilot) { Pilot.Skill = BellyBot::Person(PilotKind); Pilot.Mood = 1.f; Pilot.Begin(*L, Seed + 99); }
}

void ABellyStage::Restart()
{
	if (!L || BuildIn > 0) return;
	// no speeches, and no walk around, the second time
	Lines.Reset();
	++UBellySave::Get()->Of(L->Number).Tries;
	Go(EBellyMode::Ready);
	Lines.Reset();
	bAgain = true;
	Countdown = LampsLong + 0.35f;
	Turn(EBellyPage::Play);
}

void ABellyStage::Respawn()
{
	if (Mode != EBellyMode::Run || S.bDone) return;
	if (!S.bDead)
	{
		// giving up counts like falling
		S.bDead = true;
		++S.Deaths;
		S.Death = EBellyDeath::None;
		if (S.bFart) S.bFart = false;
		Hear({ { EBellyEvent::Dead, 0.f, S.P, -1 } });
	}
	BellySim::Respawn(*L, S);
	Was = S;
	DeadT = FlatT = 0.f;
	bFreshBody = bFreshCam = true;
	if (bPilot) Pilot.Begin(*L, Seed + S.Deaths * 100, true);
	Fx->Stars(S.P * Cm, 8, FLinearColor(0.5f, 0.85f, 1.f), 2.5f, 0.22f, 0.7f);
	Tone("slide_start", 0.8f, 1.1f);
}

void ABellyStage::StartGrand(bool bFar)
{
	GrandFrom = bFar ? BellyLevels::Easy + 1 : 1;
	GrandMost = bFar ? BellyLevels::Count - BellyLevels::Easy : BellyLevels::Easy;
	bGrand = true;
	GrandAt = 0;
	for (int32& P : GrandPoints) P = 0;
	Open(GrandFrom, EBellyMode::Ready);
	bGrand = true;
	Turn(EBellyPage::Play);
}

void ABellyStage::NextGrand()
{
	if (GrandAt >= GrandMost) { Open(L->Number, EBellyMode::Show); Turn(EBellyPage::Title); return; }
	Open(GrandFrom + GrandAt, EBellyMode::Ready);
	Turn(EBellyPage::Play);
}

int32 ABellyStage::GrandPlace() const { int32 n = 1; for (int32 i = 1; i <= BellyRivals::Count; ++i) n += GrandPoints[i] > GrandPoints[0]; return n; }

void ABellyStage::Turn(EBellyPage To)
{
	if (To == Page) return;
	Before = Page;
	Page = To;
	PageT = 0.f;
	Keys = FBellyKeys();
}

// ------------------------------------------------------------------------------------------------ who is where

void ABellyStage::Rank()
{
	Ranks.Reset();
	if (Mode != EBellyMode::Show) Ranks.Add({ -1, S.Best, (float)S.Run, (float)S.Speed(), S.bDone });
	for (int32 i = 0; i < Others.Num(); ++i)
	{
		const FBellyRacer& R = Others[i];
		if (R.bGhost || (!R.bDrives && !(R.Flags & 16) && !R.bDone)) continue;
		Ranks.Add({ i, R.bDrives ? R.S.Best : R.Way, R.Time, (float)R.V.Size(), R.bDone });
	}
	Ranks.StableSort([](const FBellyRank& A, const FBellyRank& B) { return A.bDone != B.bDone ? A.bDone : A.bDone ? A.Time < B.Time : A.Way > B.Way; });
}

int32 ABellyStage::Place() const { const int32 i = Ranks.IndexOfByPredicate([](const FBellyRank& R) { return R.Who < 0; }); return i + 1; }

/** Everything somebody at the side of the track would notice */
void ABellyStage::Watch(float Dt)
{
	if (Mode != EBellyMode::Run) return;
	// ---- places won and lost
	PlaceT += Dt;
	const int32 Now = Place();
	if (Now != LastPlace && Ranks.Num() > 1)
	{
		// whom it was about: the one who is on the other side now
		const int32 Of1 = Now < LastPlace ? Now : Now - 2;
		const FBellyRacer* R = Ranks.IsValidIndex(Of1) ? Of(Ranks[Of1]) : nullptr;
		if (S.Run > 7.0 && PlaceT > 7.f && R && !S.bDead && !R->bDone)
		{
			PlaceT = 0.f;
			Say(Now < LastPlace ? BellyWords::Passed(R->Name) : BellyWords::PassedBy(R->Name), 3.f);
			Sound->Near(Now < LastPlace ? "chirp_yes" : "chirp_sigh", 0.7f);
			if (Now == 1) Shout(TEXT("IN THE LEAD"), TipInk::Gold, 0.8f);
		}
		LastPlace = Now;
	}
	// ---- the wrong way round
	FBellySpot Road;
	BellySim::Find(*L, S.P, nullptr, &Road);
	const bool bWrong = Road && !S.bDead && FVector::DotProduct(S.Nose(), Road.F) < -0.35 && FVector::DotProduct(S.V, Road.F) < 2.0;
	WrongT = bWrong ? WrongT + Dt : 0.f;
	// ---- what this corner is called, and what somebody shouts there
	const double Way = S.Way - L->Lap * FMath::FloorToDouble(S.Way / L->Lap);
	int32 At = -1;
	for (int32 i = 0; i < L->Places.Num(); ++i) if (L->Places[i].Way <= Way + 14.0 && (At < 0 || L->Places[i].Way > L->Places[At].Way)) At = i;
	if (At != NextCorner && S.Way > 0.0) { NextCorner = At; if (At >= 0) { Corner = L->Places[At].Text; CornerT = 0.f; } }
	if (S.Deaths < 12) for (int32 i = 0; i < L->Says.Num() && i < 32; ++i)
		if (!(NextWord & (1 << i)) && S.Via == 0 && S.Way >= L->Says[i].Way && S.Way < L->Says[i].Way + 60.0) { NextWord |= 1 << i; Say(L->Says[i].Text, 4.f); }
	// ---- the others keep an eye on you
	for (FBellyRacer& R : Others)
	{
		if (!R.bDrives) continue;
		const double Ahead = FMath::Clamp((R.S.Way - S.Way) / 160.0, -1.0, 1.0);
		const int32 How = Hard();
		R.Driver.Mood = R.bDone ? 0.7f : 1.f - (float)(FMath::Max(0.0, Ahead) * (How == 0 ? 0.115 : How == 1 ? 0.055 : 0.0) + FMath::Min(0.0, Ahead) * (How == 0 ? 0.0 : 0.03));
	}
}

// ------------------------------------------------------------------------------------------------ over the line

void ABellyStage::Won()
{
	UBellySave* Save = UBellySave::Get();
	FBellyLevelSave& B = Save->Of(L->Number);
	Rank();
	WonPlace = Ranks.Num() > 1 ? Place() : 0;
	WonTime = (float)S.Run;
	WonBefore = B.Best;
	const int32 HatsWere = [&] { int32 N = 0; for (const UBellySave::FHat& H : UBellySave::Hats()) N += Save->HasHat(H.Id); return N; }();
	WonMedal = 4;
	for (int32 i = 3; i >= 0; --i) if (WonTime <= L->Medal[i]) WonMedal = i;
	B.bDone = true;
	B.Fish |= (int32)S.FishGot;
	if (B.Fewest < 0 || S.Deaths < B.Fewest) B.Fewest = S.Deaths;
	B.Medal = FMath::Min(B.Medal, WonMedal);
	if (WonPlace == 1 && Hard() < 3) B.Won = FMath::Max(B.Won, Hard() + 1);
	B.Top.Add(WonTime);
	B.Top.Sort();
	if (B.Top.Num() > 5) B.Top.SetNum(5);
	bLapRecord = LapBest > 0.f && (B.Lap <= 0.f || LapBest < B.Lap);
	if (bLapRecord) B.Lap = LapBest;
	bRecord = B.Best <= 0.f || WonTime < B.Best;
	if (bRecord)
	{
		B.Best = WonTime;
		NewRun.Level = L->Number;
		NewRun.Time = WonTime;
		NewRun.Deaths = S.Deaths;
		NewRun.Fish = S.FishGot;
		NewRun.Name = UTipSettings::Get()->NiceName();
		NewRun.Colour = UTipSettings::Get()->Colour;
		NewRun.Hat = UTipSettings::Get()->Hat;
		if (UTipScript::Writes()) NewRun.Save(GhostFile());
	}
	WonLine = BellyWords::Won(WonMedal, S.Deaths, WonPlace, Ranks.Num());
	WonRival.Reset();
	if (WonPlace > 0 && Hard() < 3) if (const FBellyRacer* R = Of(Ranks[WonPlace == 1 ? 1 : 0])) WonRival = WonPlace == 1 ? BellyRivals::Who(R->Who).Lose : BellyRivals::Who(R->Who).Win;
	NewHats.Reset();
	int32 n = 0;
	for (const UBellySave::FHat& H : UBellySave::Hats()) if (Save->HasHat(H.Id)) if (++n > HatsWere) NewHats.Add(H.Name);
	Save->Store();
	Mode = EBellyMode::Done;
	ModeT = 0.f;
	// the rest of the way somebody else has the flippers
	Pilot.Skill = FBellySkill();
	Pilot.Skill.Hops = Pilot.Skill.Nerve = 0.f;
	Pilot.Mood = 0.72f;
	Pilot.Begin(*L, Seed, true);
	const bool bGood = WonPlace == 1 || (WonPlace == 0 && WonMedal <= 1);
	Tone("cheer", bGood ? 1.f : 0.6f);
	Tone("happy", 0.8f);
	if (WonPlace > 0) Shout(WonPlace == 1 ? FString(TEXT("YOU WON")) : BellyWords::Place(WonPlace).ToUpper(), WonPlace == 1 ? TipInk::Gold : TipInk::White, 1.5f);
	else Shout(bRecord && WonBefore > 0.f ? TEXT("NEW RECORD") : TEXT("FINISH"), TipInk::Gold, 1.3f);
	Fx->Stars(S.P * Cm + S.V * 45.0 + FVector(0, 0, 260), 46, FLinearColor(1.f, 0.7f, 0.15f), 6.f, 0.3f, 2.f);
	PartyT = 0.f;
	PartyK = bGood ? 1.f : (WonPlace > 0 && WonPlace <= 3) || WonMedal <= 2 ? 0.7f : 0.35f;
	PartyPaper = PartyFire = 0;
}

/** The board at the end. Whoever is still out there gets the time they will probably need */
void ABellyStage::Settle()
{
	if (bSettled) return;
	bSettled = true;
	Home.Reset();
	Home.Add({ UTipSettings::Get()->NiceName(), UTipSettings::Get()->Colour, WonTime, true });
	TArray<int32> Who = { 0 };
	for (const FBellyRacer& R : Others)
	{
		if (!R.bDrives) continue;
		const double Run = FMath::Max(R.S.Run, 1.0);
		Home.Add({ R.Name, R.Colour, R.bDone ? R.Time : FMath::Max(WonTime + 0.01f, (float)(Run + FMath::Max(0.0, L->Length() - R.S.Way) / FMath::Max(12.0, R.S.Way / Run))), false });
		Who.Add(R.Who + 1);
	}
	TArray<int32> Order;
	for (int32 i = 0; i < Home.Num(); ++i) Order.Add(i);
	Order.StableSort([this](int32 A, int32 B) { return Home[A].Time < Home[B].Time; });
	TArray<FHome> Sorted;
	for (int32 i = 0; i < Order.Num(); ++i)
	{
		FHome H = Home[Order[i]];
		if (bGrand)
		{
			H.Gain = Prizes[FMath::Min(i, (int32)UE_ARRAY_COUNT(Prizes) - 1)];
			H.Points = GrandPoints[Who[Order[i]]] += H.Gain;
		}
		Sorted.Add(H);
	}
	Home = MoveTemp(Sorted);
	if (!bGrand || ++GrandAt < GrandMost) return;
	int32& Cup = UBellySave::Get()->Cups[FMath::Clamp(Hard(), 0, 2) + (GrandFrom > 1 ? 3 : 0)];
	if (Cup <= 0 || GrandPlace() < Cup) Cup = GrandPlace();
	UBellySave::Get()->Store();
}

// ------------------------------------------------------------------------------------------------ hands

void ABellyStage::ReadKeys(float Dt)
{
	using EPad = FBellyPadState;
	FBellyKeys K;
	APlayerController* C = Boss;
	const UTipSettings* T = UTipSettings::Get();
	const bool bTyping = Ui && Ui->Typing();
	const auto Down = [&](std::initializer_list<FKey> All) { if (!bTyping) for (const FKey& Q : All) if (C->IsInputKeyDown(Q)) return true; return false; };
	const auto Hit = [&](std::initializer_list<FKey> All) { if (!bTyping) for (const FKey& Q : All) if (C->WasInputKeyJustPressed(Q)) return true; return false; };
	// the pad comes straight from the hand: the engine is not asked
	const FBellyPadState P = BellyPad::Now();
	const uint32 New = P.Keys & ~PadWas;
	PadWas = P.Keys;
	FTipCanvas::bShapes = T->Symbols == 1 || (T->Symbols == 0 && BellyPad::Sony());
	K.bEsc = Hit({ EKeys::Escape }) || (New & EPad::Menu);
	if (P.Busy()) bPad = true;
	if (Page == EBellyPage::Play)
	{
		K.Steer = (Down({ EKeys::D, EKeys::Right }) || P.Is(EPad::Right) ? 1.f : 0.f) - (Down({ EKeys::A, EKeys::Left }) || P.Is(EPad::Left) ? 1.f : 0.f);
		// the first half of the stick is for the fine work
		if (K.Steer == 0.f && P.Lx != 0.f) K.Steer = FMath::Sign(P.Lx) * FMath::Pow(FMath::Min(1.f, FMath::Abs(P.Lx) * 1.04f), 1.2f);
		K.Paddle = Down({ EKeys::W, EKeys::Up }) ? 1.f : P.R2;
		K.Brake = Down({ EKeys::S, EKeys::Down }) ? 1.f : P.L2;
		K.bJump = Down({ EKeys::SpaceBar }) || P.Is(EPad::A | EPad::BackR);
		K.bFart = Down({ EKeys::LeftShift, EKeys::RightShift, EKeys::LeftMouseButton }) || P.Is(EPad::X | EPad::R1 | EPad::BackL);
		K.bBehind = Down({ EKeys::C, EKeys::MiddleMouseButton }) || P.Is(EPad::R3 | EPad::L1);
		K.bBack = Hit({ EKeys::R }) || (New & EPad::Y);
		K.bRestart = Hit({ EKeys::BackSpace }) || (New & EPad::View);
		K.bSquawk = Hit({ EKeys::Q, EKeys::RightMouseButton }) || (New & EPad::B);
		if (!P.Busy() && Down({ EKeys::W, EKeys::A, EKeys::S, EKeys::D, EKeys::SpaceBar, EKeys::Up, EKeys::Left, EKeys::Right, EKeys::Down, EKeys::LeftShift })) bPad = false;
		float Dx = 0.f, Dy = 0.f;
		C->GetInputMouseDelta(Dx, Dy);
		K.Look = FVector2D(Dx, Dy) * 2.2 * T->MouseSpeed;
		const FVector2D Right(P.Rx, P.Ry);
		if (Right.Size() > 0.12) K.Look += Right * 190.0 * Dt * T->PadSpeed;
		if (T->bInvert) K.Look.Y = -K.Look.Y;
	}
	Keys = K;
	Feel(Dt);
}

/** What the hands feel, and the light of the pad */
void ABellyStage::Rumble(float Strong, float Weak, float Seconds)
{
	if (const float K = UTipSettings::Get()->Rumble; K > 0.f && !bPilot) BellyPad::Shake(Strong * K, Weak * K, Seconds);
}

void ABellyStage::Feel(float Dt)
{
	const bool bRace = Page == EBellyPage::Play && Mode == EBellyMode::Run && !S.bDead, bOn = UTipSettings::Get()->Rumble > 0.f;
	FeelT += Dt;
	if (bRace && FeelT > 0.05f)
	{
		FeelT = 0.f;
		const float Fast = FMath::Clamp((float)S.Speed() / 60.f, 0.f, 1.f);
		if (S.bFart) Rumble(0.34f, 0.22f, 0.09f);
		if (S.bScrape) Rumble(0.30f, 0.45f, 0.09f);
		else if (S.bSnow) Rumble(0.10f, 0.26f * Fast, 0.09f);
		else if (S.bDrift) Rumble(0.16f, 0.20f * Fast, 0.09f);
		else if (S.bGround && FMath::Abs(S.Slip) > 0.16) Rumble(0.f, 0.16f * Fast, 0.09f);
	}
	BellyPad::Triggers(bRace && bOn ? EBellyTrigger::Stiff : EBellyTrigger::Free, bRace && bOn ? S.bFart ? EBellyTrigger::Buzz : EBellyTrigger::Soft : EBellyTrigger::Free);
	// the colour of the penguin; brighter with every good landing, green with beans
	const FLinearColor Own = TipInk::Hex(tip::COLORS[(size_t)(UTipSettings::Get()->Colour & 7)]);
	FLinearColor L1 = Own * 0.35f;
	if (S.bDead && Mode == EBellyMode::Run) L1 = FLinearColor(0.7f, 0.02f, 0.f);
	else if (bRace) L1 = S.bFart ? FLinearColor(0.25f, 1.f, 0.05f) * (0.6f + 0.4f * FMath::Sin((float)S.Clock * 40.f)) : FMath::Lerp(Own * 0.4f, FLinearColor(1.f, 0.62f, 0.06f), FMath::Clamp(S.Chain / 14.f, 0.f, 1.f));
	BellyPad::Light(L1);
}
// ------------------------------------------------------------------------------------------------ the race

void ABellyStage::Slide(float Dt)
{
	TArray<FBellyNote> Notes, Theirs;
	TArray<FBellyOther, TInlineAllocator<10>> All;
	Left = FMath::Min(Left + Dt, 0.1);
	while (Left >= BellySim::Step)
	{
		Left -= BellySim::Step;
		All.Reset();
		if (Mode != EBellyMode::Show && !S.bDead) All.Add({ S.P, S.V });
		for (const FBellyRacer& R : Others) if (!R.bGhost && (R.bDrives ? !R.S.bDead : R.bShown)) All.Add({ R.bDrives ? R.S.P : R.P, R.bDrives ? R.S.V : R.V });
		const auto Tow = [&](const FBellyState& A) { double K = 0.0; for (const FBellyOther& O : All) if (FVector::DistSquared(O.P, A.P) > 0.01) K = FMath::Max(K, BellySim::Tow(A, O.P, O.V)); return (float)K; };
		if (Mode != EBellyMode::Show)
		{
			FBellyInput In;
			if (bPilot || Mode == EBellyMode::Done) { In = Pilot.Drive(*L, Line, S, All); In.bFart &= Mode != EBellyMode::Done; if (PilotKind) Fingers.Press(In); }
			else if (Page == EBellyPage::Play)
			{
				In.Steer = Keys.Steer;
				In.Paddle = Keys.Paddle;
				In.Brake = Keys.Brake;
				In.bJump = Keys.bJump;
				In.bFart = Keys.bFart;
			}
			if (bGoPress) { bGoPress = S.bJumpWas = false; In.bJump = true; }
			In.Tow = Tow(S);
			Was = S;
			if (Mode == EBellyMode::Run) NewRun.Record(S);
			BellySim::Tick(*L, S, In, &Notes);
			if (S.bDone && Mode == EBellyMode::Run) { Hear(Notes); Notes.Reset(); Won(); }
		}
		for (FBellyRacer& R : Others)
		{
			if (!R.bDrives) continue;
			R.Was = R.S;
			FBellyInput In;
			if (!R.S.bDead) In = R.Driver.Drive(*L, Line, R.S, All);
			In.Tow = Tow(R.S);
			Theirs.Reset();
			BellySim::Tick(*L, R.S, In, &Theirs);
			if (Theirs.Num()) HearOther(R, Theirs);
			if (R.S.bDead && R.S.DeadT > 1.f) { BellySim::Respawn(*L, R.S); R.Was = R.S; R.Driver.Begin(*L, ++Seed, true); }
		}
		// ---- bellies meet
		for (int32 i = 0; i < Others.Num(); ++i)
		{
			FBellyRacer& R = Others[i];
			if (R.bGhost) continue;
			if (Mode != EBellyMode::Show && !S.bDead)
			{
				const double K = R.bDrives ? BellySim::Bump(S, R.S) : R.bShown ? BellySim::BumpInto(S, R.P, R.V) : 0.0;
				if (K > 1.0) Notes.Add({ EBellyEvent::Bump, (float)K, (S.P + (R.bDrives ? R.S.P : R.P)) * 0.5, i });
			}
			if (R.bDrives) for (int32 k = i + 1; k < Others.Num(); ++k) if (Others[k].bDrives) BellySim::Bump(R.S, Others[k].S);
		}
	}
	Hear(Notes);
}

/** What happens to the others: only what one can hear and see from here */
void ABellyStage::HearOther(FBellyRacer& R, const TArray<FBellyNote>& Notes)
{
	const double Far = FVector::Dist(R.S.P * Cm, EyeAt) / Cm;
	const bool bNear = Far < 70.0 && R.bShown;
	for (const FBellyNote& N : Notes)
	{
		const FVector At = N.At * Cm;
		if (N.What == EBellyEvent::Finish)
		{
			R.bDone = true;
			R.Time = (float)R.S.Run;
			R.Driver.Skill.Hops = R.Driver.Skill.Nerve = 0.f;
			if (Mode == EBellyMode::Run && !Ranks.ContainsByPredicate([](const FBellyRank& Q) { return Q.bDone; })) Say(FString::Printf(TEXT("%s has finished. You have not."), *R.Name), 3.5f);
		}
		if (!bNear) continue;
		switch (N.What)
		{
		case EBellyEvent::Hop: R.Body->Hop(); break;
		case EBellyEvent::Good: case EBellyEvent::Perfect: Sound->Play("boing", At, 0.35f, 1.f + 0.05f * FMath::Min(N.Power, 10.f)); if (N.What == EBellyEvent::Perfect) Fx->Stars(At - FVector(0, 0, 30), 4, FLinearColor(0.6f, 0.9f, 1.f), 3.f, 0.2f, 0.6f); break;
		case EBellyEvent::Land: if (N.Power > 3.f) { R.Body->Land(N.Power * 60.f); Sound->Play("land_soft", At, 0.5f); Fx->Steam(At - FVector(0, 0, 35), 2, 0.35f, 0.5f); } break;
		case EBellyEvent::Rail: Sound->Play("slap", At, 0.7f, 0.85f); Fx->Chips(At, 5, 3.f, 0.05f, 0); R.Body->Knock(-R.S.V * 30.0); break;
		case EBellyEvent::Bonk: Sound->Play("land_hard", At, 0.8f); R.Body->Squawk(); Sound->Play("squawk", At, 0.7f); break;
		case EBellyEvent::Fart: Sound->Play("fart_start", At, 0.8f, FMath::FRandRange(0.85f, 1.2f)); break;
		case EBellyEvent::Swish: Sound->Play("swish", At, 0.5f, 0.95f + 0.2f * N.Index * 0.01f); break;
		case EBellyEvent::Dead: Sound->Play("squawk", At, 0.9f); if (R.S.Death == EBellyDeath::Sea) Fx->Splash(At, 0.8f); else if (R.S.Death == EBellyDeath::Lava) Burn(At, 0.7f); else if (R.S.Death != EBellyDeath::Fell) Fx->Steam(At, 12, 0.7f, 2.f, R.S.Death == EBellyDeath::Snow ? DustOf(L->World) : FLinearColor::White); break;
		default: break;
		}
	}
}

void ABellyStage::Burn(const FVector& At, float K)
{
	Fx->Sparks(At, (int32)(50 * K), FLinearColor(1.f, 0.36f, 0.06f), 9.f, 0.13f, 1.1f);
	Fx->Sparks(At, (int32)(24 * K), FLinearColor(1.f, 0.72f, 0.22f), 5.f, 0.09f, 0.7f);
	// thin and quick, so that one still sees who is hopping there
	Fx->Steam(At + FVector(0, 0, 60), (int32)(6 * K), 0.8f, 4.6f, FLinearColor(0.10f, 0.085f, 0.08f), 0.36f);
	Fx->Flash(At, 0.6f, 4.5f, FLinearColor(3.f, 0.9f, 0.14f) * K, 0.35f);
}

void ABellyStage::Hear(const TArray<FBellyNote>& Notes)
{
	UBellySave* Save = UBellySave::Get();
	const auto Split = [&]
	{
		SplitAt = (float)S.Run;
		SplitT = 0.f;
		const double G = OwnRun.TimeAt(S.Way);
		bSplitGap = G >= 0.0;
		SplitGap = bSplitGap ? (float)(S.Run - G) : 0.f;
		SameSpot = 0;
		LastSpot = -100;
	};
	for (const FBellyNote& N : Notes)
	{
		const FVector At = N.At * Cm, Under = At - S.N * 40.0;
		const float Hard1 = FMath::Clamp(N.Power / 14.f, 0.f, 1.f);
		switch (N.What)
		{
		case EBellyEvent::Hop: Sound->Near("jump", 0.7f, 1.05f + 0.02f * FMath::Min(N.Power, 12.f)); Me->Hop(); Rumble(0.f, 0.22f, 0.07f); break;
		case EBellyEvent::Good:
		case EBellyEvent::Perfect:
		{
			const bool bBest = N.What == EBellyEvent::Perfect;
			const int32 C = (int32)N.Power;
			// up the scale, one step for every landing in a row
			static const int32 Scale[] = { 0, 2, 4, 7, 9, 12, 14, 16, 19, 21, 24 };
			const float Pitch = FMath::Pow(2.f, Scale[FMath::Clamp(C - 1, 0, 10)] / 12.f) * 0.8f;
			Sound->Near("boing", 0.7f, 0.9f + 0.04f * FMath::Min(C, 12));
			Sound->Near(bBest ? "perfect" : "coin", bBest ? 0.85f : 0.4f, Pitch);
			Sound->Near("push", FMath::Min(1.f, (bBest ? 0.45f : 0.25f) + C * 0.06f), 0.88f + FMath::Min(C, 14) * 0.03f);
			Me->Land(900.f);
			Rumble((bBest ? 0.30f : 0.12f) + 0.03f * FMath::Min(C, 14), bBest ? 0.75f : 0.4f, bBest ? 0.17f : 0.11f);
			const float K = FMath::Min(1.f, C / 10.f);
			Fx->Stars(Under, (bBest ? 9 : 4) + (int32)(K * 12), bBest ? FLinearColor(1.f, 0.72f, 0.16f) : FLinearColor(0.5f, 0.85f, 1.f), 3.5f + 3.f * K, 0.24f + 0.14f * K);
			Kick = FMath::Max(Kick, (bBest ? 0.45f : 0.2f) + 0.55f * K);
			Shake = FMath::Max(Shake, 0.12f + 0.2f * K);
			ChainT = 0.f;
			BeatOff = N.Index * 0.001f;
			Beat = { bBest ? TEXT("PERFECT") : TEXT("GOOD"), 0.f, bBest ? 1.15f : 0.95f, bBest ? TipInk::Gold : TipInk::Ice };
			const FString Big = BellyWords::Chain(C);
			if (!Big.IsEmpty()) { Shout(Big, C < 10 ? TipInk::Ice : C < 18 ? TipInk::Gold : TipInk::Violet, 1.f + C * 0.015f); Sound->Near("hype", 0.8f, 0.9f + C * 0.012f); }
			else if (bBest && C == 1 && S.Run < 1.0) Shout(TEXT("PERFECT START"), TipInk::Gold, 1.1f);
			break;
		}
		case EBellyEvent::Early: ChainT = 0.f; BeatOff = -N.Power; Rumble(0.25f, 0.f, 0.10f); Beat = { FString::Printf(TEXT("%d ms EARLY"), FMath::RoundToInt32(N.Power * 1000.f)), 0.f, 0.85f, TipInk::Bad }; Sound->Near("nope", 0.45f); break;
		case EBellyEvent::Late: ChainT = 0.f; BeatOff = N.Power; Beat = { FString::Printf(TEXT("%d ms LATE"), FMath::RoundToInt32((N.Power - BellySim::WindowLate) * 1000.f)), 0.f, 0.85f, TipInk::Orange }; Sound->Near("nope", 0.35f, 0.85f); break;
		case EBellyEvent::Land:
			Sound->Near(Hard1 > 0.6f ? "land_hard" : "land_soft", 0.35f + Hard1 * 0.6f);
			if (N.Power > 3.f) Rumble(0.15f + Hard1 * 0.7f, Hard1 * 0.3f, 0.10f + Hard1 * 0.10f);
			if (N.Power > 3.f) { Me->Land(N.Power * 60.f); Fx->Steam(Under, 2 + (int32)(Hard1 * 6), 0.35f, 0.5f); Shake = FMath::Max(Shake, Hard1 * 0.38f); }
			break;
		case EBellyEvent::Rail:
			HitT = 0.f;
			Sound->Near(Hard1 > 0.4f ? "land_hard" : "slap", 0.45f + Hard1 * 0.6f, 0.9f);
			Me->Knock(-S.V * Cm * 0.3);
			Rumble(0.35f + Hard1 * 0.65f, 0.5f, 0.16f + 0.16f * Hard1);
			Fx->Chips(At, 4 + (int32)(Hard1 * 14), 4.f, 0.06f, 0);
			Fx->Sparks(At, 6 + (int32)(Hard1 * 16), FLinearColor(1.f, 0.72f, 0.35f), 6.f, 0.06f, 0.5f);
			Shake = FMath::Max(Shake, 0.2f + Hard1 * 0.6f);
			if (Hard1 > 0.5f && FMath::FRand() < 0.35f) Shout(BellyWords::Rail(), TipInk::Frost, 0.75f);
			break;
		case EBellyEvent::Bonk:
		{
			const bool bSeal = L->Parts.IsValidIndex(N.Index) && L->Parts[N.Index].Model == TEXT("seal");
			HitT = 0.f;
			Sound->Near(bSeal ? "seal" : "land_hard", 1.f);
			Sound->Near("slap", 0.8f);
			Me->Knock(S.V * Cm * 0.4);
			Rumble(1.f, 1.f, 0.32f);
			Me->Squawk();
			Sound->Near("squawk", 0.8f);
			Fx->Stars(At, 9, FLinearColor(1.f, 0.9f, 0.4f), 3.5f, 0.28f);
			Shake = FMath::Max(Shake, 0.6f);
			if (Things.IsValidIndex(N.Index)) Things[N.Index].Wobble = 1.f;
			Shout(BellyWords::Bonk(), TipInk::Frost, 0.8f);
			break;
		}
		case EBellyEvent::Bump:
			if (S.Clock - LastBonk < 0.3) break;
			LastBonk = S.Clock;
			Sound->Near("slap", 0.4f + Hard1 * 0.6f, 1.1f);
			if (FMath::FRand() < 0.6f) { Sound->Play("squawk", At, 0.8f, FMath::FRandRange(0.85f, 1.25f)); if (Others.IsValidIndex(N.Index)) Others[N.Index].Body->Squawk(); }
			Me->Knock(-S.V * Cm * 0.2);
			Rumble(0.3f + Hard1 * 0.6f, 0.5f, 0.16f);
			Fx->Stars(At, 4, FLinearColor(1.f, 0.9f, 0.5f), 3.f, 0.2f, 0.7f);
			Shake = FMath::Max(Shake, 0.15f + Hard1 * 0.4f);
			break;
		case EBellyEvent::Fart:
			Sound->Near("fart_start", 1.f, FMath::FRandRange(0.92f, 1.08f));
			Sound->Near("whoosh", 0.8f);
			Me->Flop();
			Rumble(0.8f, 0.6f, 0.28f);
			Shake = FMath::Max(Shake, 0.45f);
			Kick = 1.f;
			GasT = 0.f;
			break;
		case EBellyEvent::FartEnd: Sound->Near("fart_end", 0.8f, FMath::FRandRange(0.9f, 1.15f)); break;
		case EBellyEvent::Dry: Sound->Near("tool_empty", 0.8f); GasT = 0.f; Beat = { TEXT("OUT OF BEANS"), 0.f, 0.8f, TipInk::Dim }; break;
		case EBellyEvent::Beans: Sound->Near("eat", 0.9f); Sound->Near("coin", 0.6f, 0.8f); Fx->Stars(At, 10, FLinearColor(0.6f, 1.f, 0.2f), 3.5f, 0.26f); GasT = 0.f; Beat = { TEXT("BEANS!"), 0.f, 1.05f, TipInk::Good }; break;
		case EBellyEvent::Swish:
		{
			// off the edge of the belly, and out of the corner
			const float K = FMath::Clamp(N.Index * 0.01f, 0.f, 1.f);
			const FLinearColor C = K > 0.95f ? FLinearColor(1.f, 0.36f, 0.80f) : K > 0.5f ? FLinearColor(1.f, 0.72f, 0.16f) : FLinearColor(0.45f, 0.85f, 1.f);
			Sound->Near("swish", 0.55f + 0.45f * K, 0.90f + 0.24f * K);
			Rumble(0.15f + 0.40f * K, 0.45f + 0.45f * K, 0.13f + 0.13f * K);
			Kick = FMath::Max(Kick, 0.22f + 0.58f * K);
			Shake = FMath::Max(Shake, 0.08f + 0.14f * K);
			Fx->Stars(Under, 4 + (int32)(K * 12), C, 3.2f + 3.f * K, 0.20f + 0.14f * K);
			Fx->Sparks(Under, 8 + (int32)(K * 22), C, 5.f + 5.f * K, 0.07f, 0.5f);
			Beat = { K > 0.95f ? TEXT("FULL SWISH") : K > 0.5f ? TEXT("SWISH!") : TEXT("SWISH"), 0.f, 0.85f + 0.35f * K, K > 0.95f ? TipInk::Violet : K > 0.5f ? TipInk::Gold : TipInk::Ice };
			break;
		}
		case EBellyEvent::Boost: Rumble(0.6f, 0.7f, 0.30f); Sound->Near("jet_start", 0.8f, 1.25f); Sound->Near("whoosh", 0.9f); Kick = FMath::Max(Kick, 0.8f); Shake = FMath::Max(Shake, 0.25f); break;
		case EBellyEvent::Checkpoint:
			if (N.Power < 0.5f || S.Way < 20.0) break;
			Split();
			Sound->Near("chord", 0.6f);
			Fx->Stars(At + S.V * 20.0 + FVector(0, 0, 120), 14, FLinearColor(0.4f, 1.f, 0.65f), 5.f, 0.26f);
			break;
		case EBellyEvent::Lap:
		{
			const float Time = (float)S.Run - LapFrom;
			LapFrom = (float)S.Run;
			LapLast = Time;
			LapTimes.Add(Time);
			if (LapBest <= 0.f || Time < LapBest) LapBest = Time;
			Split();
			Sound->Near("ship_bell", 0.8f, 1.2f);
			const int32 Next = (int32)N.Power + 1;
			if (Next == L->Laps) { Shout(TEXT("LAST LAP"), TipInk::Gold, 1.1f); Say(BellyWords::LastLap(), 3.5f); Sound->Near("cheer", 0.55f); }
			else Shout(FString::Printf(TEXT("LAP %d"), Next), TipInk::White, 1.f);
			break;
		}
		case EBellyEvent::Finish: LapTimes.Add((float)S.Run - LapFrom); LapLast = LapTimes.Last(); if (LapBest <= 0.f || LapLast < LapBest) LapBest = LapLast; break;
		case EBellyEvent::Fish:
			Sound->Near("eat", 0.9f);
			Sound->Near("coin", 0.7f, 1.2f);
			Fx->Stars(At, 14, FLinearColor(1.f, 0.7f, 0.2f), 3.f, 0.3f);
			Me->Emote("nod");
			Shout(FString::Printf(TEXT("FISH %d / 3"), FMath::CountBits(S.FishGot)), TipInk::Gold, 0.9f);
			break;
		case EBellyEvent::Cut:
			Sound->Near("zip", 0.9f);
			Sound->Near("chirp_yes", 0.7f);
			if (L->Ribbons.IsValidIndex(N.Index)) { Shout(L->Ribbons[N.Index].Name.ToUpper(), TipInk::Good, 0.95f); Say(BellyWords::Cut(L->Ribbons[N.Index].Name, N.Power), 3.5f); }
			break;
		case EBellyEvent::Dead:
		{
			DeadT = FlatT = 0.f;
			if (Mode != EBellyMode::Run) break;
			Rumble(1.f, 0.8f, 0.45f);
			++Save->Deaths;
			++Save->Of(L->Number).Deaths;
			const int32 Here = (int32)S.Way;
			SameSpot = FMath::Abs(Here - LastSpot) < 60 ? SameSpot + 1 : 1;
			LastSpot = Here;
			if (S.Death == EBellyDeath::Sea) { Fx->Splash(At, 1.f); Sound->Near("splash_big", 1.f); }
			else if (S.Death == EBellyDeath::Eaten) { Sound->Near("eat", 1.f, 0.7f); Sound->Near("splash_big", 0.9f); Fx->Stars(At, 12, FLinearColor::White); Shake = 0.8f; }
			else if (S.Death == EBellyDeath::Snow) { Sound->Near("splat", 1.f); Sound->Near("land_hard", 0.8f, 0.8f); Fx->Steam(At, 16, 0.9f, 2.6f, DustOf(L->World), 0.5f); Fx->Chips(At, 14, 5.f, 0.06f, 0); Shake = 0.9f; }
			else if (S.Death == EBellyDeath::Wall) { Sound->Near("splat", 1.f, 0.85f); Sound->Near("land_hard", 1.f, 0.7f); Fx->Chips(At, 22, 6.f, 0.09f, 0); Fx->Steam(At, 10, 0.7f, 2.f); Fx->Stars(At, 10, FLinearColor(1.f, 0.85f, 0.3f)); Shout(TEXT("SPLAT"), TipInk::Ice, 1.05f); Shake = 1.f; }
			else if (S.Death == EBellyDeath::Lava) { Burn(At, 1.f); Sound->Near("splash_big", 0.9f, 0.55f); Sound->Near("fizz", 1.f, 0.7f); Sound->Near("ember", 1.f, 0.75f); Shout(TEXT("HOT! HOT! HOT!"), TipInk::Orange, 1.05f); Shake = 0.9f; }
			else if (S.Death == EBellyDeath::Loop) { Sound->Near("splat", 1.f, 0.95f); Sound->Near("land_hard", 1.f, 0.75f); Fx->Chips(At, 16, 5.f, 0.07f, 0); Fx->Steam(At, 8, 0.6f, 1.6f); Fx->Stars(At, 12, FLinearColor(1.f, 0.85f, 0.3f)); Shake = 1.f; }
			else if (S.Death == EBellyDeath::Fell) { Sound->Near("whoosh", 1.f, 0.6f); Sound->Near("chirp_sigh", 1.f, 0.8f); }
			else Sound->Near("chirp_sigh", 1.f, 0.9f);
			// those who have a long way to go have time for a long word
			Sound->Near("squawk", 0.8f, S.Death == EBellyDeath::Fell ? 0.62f : S.Death == EBellyDeath::Lava ? 1.35f : 0.85f + 0.3f * FMath::FRand());
			Beat.T = 9.f;
			const FString Mile = BellyWords::Milestone(Save->Deaths);
			if (!Mile.IsEmpty()) { Shout(Mile, TipInk::Orange, 0.8f); Sound->Near("banner", 0.7f, 0.8f); }
			// not every time: a joke that comes too often is a rule
			if (S.Deaths <= 2 || FMath::FRand() < 0.6f || SameSpot == 4) Say(BellyWords::Died(S.Death, L->World, S.Deaths, S.Best / FMath::Max(1.0, L->Length()), SameSpot), 3.4f, true);
			if (Save->Deaths % 10 == 0) Save->Store();
			break;
		}
		}
	}
}

// ------------------------------------------------------------------------------------------------ with others

void ABellyStage::Online(float Dt)
{
	ABellyState* G = GetWorld()->GetGameState<ABellyState>();
	if (!G || !Boss->Online()) return;
	const double Now = G->GetServerWorldTimeSeconds();
	if (G->Phase == EBellyPhase::Race && G->Round != NetRound)
	{
		NetRound = G->Round;
		Open(G->Level, EBellyMode::Ready);
		Turn(EBellyPage::Play);
		return;
	}
	if (Mode == EBellyMode::Ready && G->Phase == EBellyPhase::Race) Countdown = (float)(G->GoAt - Now);
	if (Mode == EBellyMode::Done && !bSentDone) { bSentDone = true; Boss->ServerDone(NetRound, WonTime, S.Deaths); }
	if (G->Phase == EBellyPhase::Results && Page != EBellyPage::Lobby && NetRound == G->Round && Page != EBellyPage::Result && Page != EBellyPage::Settings && Page != EBellyPage::Hats)
	{
		if (Mode == EBellyMode::Run) { Mode = EBellyMode::Done; ModeT = 5.f; bSentDone = true; Pilot.Skill = FBellySkill(); Pilot.Mood = 0.72f; Pilot.Begin(*L, Seed, true); }
		Turn(EBellyPage::Result);
	}
	if (G->Phase == EBellyPhase::Lobby && (Page == EBellyPage::Play || Page == EBellyPage::Result || Page == EBellyPage::Pause)) { Open(L->Number, EBellyMode::Show); Turn(EBellyPage::Lobby); return; }

	if ((NetT += Dt) > 0.05f)
	{
		NetT = 0.f;
		FBellyMoveNet M;
		M.P = S.P * Cm;
		M.V = S.V * Cm;
		M.N = S.N;
		M.Yaw = (uint8)(FMath::RoundToInt32(S.Yaw / UE_DOUBLE_TWO_PI * 256.0) & 255);
		M.Flags = (S.bGround ? 1 : 0) | (S.bFart ? 2 : 0) | (S.bDead ? 4 : 0) | (SquawkT > 0.f ? 8 : 0) | (Mode == EBellyMode::Show ? 0 : 16) | (S.bDrift ? 32 : 0);
		M.Way = FBellyMoveNet::Pack(S.Best);
		M.Tick = ++NetTick;
		Boss->ServerMove(M);
	}

	if (Mode == EBellyMode::Show) return;
	TSet<int32> Here;
	for (APlayerState* Q : G->PlayerArray)
	{
		ABellyPlayer* P = Cast<ABellyPlayer>(Q);
		if (!P || P == Boss->PlayerState) continue;
		const int32 Id = P->GetPlayerId();
		Here.Add(Id);
		FBellyRacer* R = Others.FindByPredicate([Id](const FBellyRacer& O) { return O.PlayerId == Id; });
		if (!R) { R = &Enter(P->Nick, P->Colour, P->Hat, false); R->PlayerId = Id; }
		if (R->Colour != P->Colour || R->Name != P->Nick || R->Hat != P->Hat) { R->Colour = P->Colour; R->Name = P->Nick; R->Hat = P->Hat; Paint(R->Body, P->Colour, P->Hat, false); }
		const FBellyMoveNet& M = P->Move;
		R->Way = M.Metres();
		R->bDone = P->Result >= 0.f;
		R->Time = P->Result;
		R->Silence += Dt;
		if (M.Tick != R->Tick)
		{
			if ((M.Flags & 8) && R->bShown && FMath::FRand() < 0.4f) { R->Body->Squawk(); Sound->Play("squawk", R->P * Cm, 1.f, 0.9f + 0.1f * (P->Colour % 4)); }
			if ((M.Flags & 2) && !(R->Flags & 2) && R->bShown) Sound->Play("fart_start", R->P * Cm, 0.9f, 0.9f + 0.05f * (P->Colour % 5));
			R->Tick = M.Tick;
			R->Silence = 0.f;
			R->V = FVector(M.V) / Cm;
			R->N = M.N;
			R->Flags = M.Flags;
			const FVector To = FVector(M.P) / Cm;
			R->Along = L->bTurns ? BellySim::WayOf(*L, To, R->Way) : -1.0;
			if (R->Along >= 0.0)
			{
				const FBellySpot O = BellySim::OnWay(*L, R->Along);
				R->Off = FVector2D(FVector::DotProduct(To - O.C, O.R), FVector::DotProduct(To - O.C, O.N));
				R->Flow = FVector(FVector::DotProduct(R->V, O.F), FVector::DotProduct(R->V, O.R), (M.Flags & 1) ? 0.0 : FVector::DotProduct(R->V, O.N));
			}
			if (R->bFresh || FVector::DistSquared(To, R->P) > 400.0) { R->P = To; R->Yaw = M.Yaw / 256.0 * UE_DOUBLE_TWO_PI; R->bFresh = true; R->On = -1.0; }
		}
		// between two messages it keeps sliding, and drifts to where it really is
		const double Later = FMath::Min(R->Silence + 0.05f, 0.4f);
		R->V = FVector(M.V) / Cm;
		R->N = M.N;
		const auto Turned = [&](double Way) { return BellySim::OnWay(*L, Way).bTurned; };
		const double Goal = R->Along + R->Flow.X * Later;
		if (R->Along >= 0.0 && (Turned(R->Along) || Turned(Goal)))
		{
			// where the road turns over, straight on is through the ice: there it follows the road
			if (R->On < 0.0)
			{
				const double Near = BellySim::WayOf(*L, R->P, Goal);
				const FBellySpot O = BellySim::OnWay(*L, Near < 0.0 ? Goal : Near);
				R->On = O.Way;
				R->Beside = Near < 0.0 ? R->Off : FVector2D(FVector::DotProduct(R->P - O.C, O.R), FVector::DotProduct(R->P - O.C, O.N));
			}
			R->On += R->Flow.X * Dt;
			R->On += (FMath::Frac((Goal - R->On) / L->Lap + 0.5) - 0.5) * L->Lap * Follow(9.f, Dt);
			R->Beside += FVector2D(R->Flow.Y, R->Flow.Z) * Dt;
			R->Beside += (R->Off + FVector2D(R->Flow.Y, R->Flow.Z) * Later - R->Beside) * Follow(9.f, Dt);
			const FBellySpot O = BellySim::OnWay(*L, R->On);
			R->P = O.C + O.R * FMath::Clamp(R->Beside.X, -O.Half - 1.0, O.Half + 1.0) + O.N * FMath::Max(0.1, R->Beside.Y);
			R->V = O.F * R->Flow.X + O.R * R->Flow.Y + O.N * R->Flow.Z;
			if (M.Flags & 1) R->N = O.N;
			R->Q = O.Q;
		}
		else
		{
			R->On = -1.0;
			R->Q = FQuat::Identity;
			R->P += R->V * Dt;
			R->P += (FVector(M.P) / Cm + R->V * Later - R->P) * Follow(9.f, Dt);
		}
		const double YawWas = R->Yaw;
		R->Yaw += FMath::FindDeltaAngleRadians(R->Yaw, M.Yaw / 256.0 * UE_DOUBLE_TWO_PI) * Follow(12.f, Dt);
		// nobody tells which key they press, but one can see it
		if (Dt > 1e-4f) R->Steer += (FMath::Clamp((float)(FMath::FindDeltaAngleRadians(YawWas, R->Yaw) / Dt) / 1.3f, -1.f, 1.f) - R->Steer) * Follow(7.f, Dt);
		const FVector Flat1 = R->Q.UnrotateVector(R->V);
		R->Slip = Flat1.Size2D() > 3.0 ? (float)FMath::FindDeltaAngleRadians(R->Yaw, FMath::Atan2(Flat1.Y, Flat1.X)) : 0.f;
	}
	for (int32 i = Others.Num() - 1; i >= 0; --i) if (Others[i].PlayerId >= 0 && !Here.Contains(Others[i].PlayerId)) { Others[i].Body->SetActorHiddenInGame(true); Others.RemoveAt(i); }
}

// ------------------------------------------------------------------------------------------------ once a frame

void ABellyStage::Frame(float Dt)
{
	if (!Sky) return;
	if (!bLoaded) bLoaded = LevelsReady() && TipAssets::Ready();
	if (bLoaded && !L) Open(FMath::RandRange(1, BellyLevels::Count), EBellyMode::Show);
	PageT += Dt;
	Tune(Dt);
	if (!L || BuildIn > 0)
	{
		// two pictures of a curtain first: what follows takes a while
		Cover = 1.f;
		if (L && --BuildIn <= 0) { BuildIn = 0; Build(); Go(BuildMode); }
		if (Ui) Ui->Step(Dt);
		return;
	}
	Cover = FMath::Max(0.f, Cover - Dt * 1.8f);
	{
		// the first evening on this computer: how good may the picture be? Behind the title there is a whole race, that tells enough
		static const bool bAsk = !UTipScript::Active() || FParse::Param(FCommandLine::Get(), TEXT("tipmeasure"));
		UTipSettings::Get()->Measure(bAsk && Page == EBellyPage::Title && Mode == EBellyMode::Show && Cover <= 0.f ? Dt : -1.f, 1.f);
	}
	ReadKeys(Dt);
	for (float* T : { &Pop.T, &Beat.T, &SplitT, &CornerT, &ChainT, &GasT, &HitT, &FalseT }) *T += Dt;
	SquawkT = FMath::Max(0.f, SquawkT - Dt);
	if (Lines.Num()) { Lines[0].T += Dt; if (Lines[0].T > Lines[0].Long) Lines.RemoveAt(0); }

	// ---- the game stands still behind the pause page, unless others are waiting
	const bool bOnline = Boss->Online(), bPlaying = Page == EBellyPage::Play || Page == EBellyPage::Result || bOnline || Mode == EBellyMode::Show;
	const float Run = bPlaying ? Dt : 0.f;
	if (Page == EBellyPage::Play)
	{
		if (Keys.bEsc) { Turn(EBellyPage::Pause); Tone("open"); }
		if (Mode == EBellyMode::Run || Mode == EBellyMode::Ready)
		{
			if (Keys.bRestart && !bOnline && !bGrand) Restart();
			else if (Keys.bBack) Respawn();
		}
		if (Keys.bSquawk) { SquawkT = 0.35f; Me->Squawk(); Sound->Near("squawk", 1.f, FMath::FRandRange(0.9f, 1.15f)); }
	}
	Online(Dt);
	if (BuildIn > 0) { if (Ui) Ui->Step(Dt); return; }
	switch (Mode)
	{
	case EBellyMode::Show:
		Slide(Dt);
		if (Ranks.Num() && Ranks[0].Way > L->Length() - 30.0) Go(EBellyMode::Show);
		break;
	case EBellyMode::Ready:
	{
		if (!bOnline && Cover < 0.35f) Countdown -= Run;
		const bool bPress = Keys.bJump && !bHeld;
		bHeld = Keys.bJump;
		// whoever has seen it already
		if (bPress && !bOnline && Countdown > LampsLong + 0.4f) Countdown = LampsLong + 0.4f;
		else if (bPress) Pressed = Countdown;
		S.Clock = Was.Clock = -FMath::Max(0.0, (double)Countdown);
		const int32 n = Lamps();
		if (n > CountSaid && n > 0) Sound->Near("beep", 0.8f);
		CountSaid = n;
		if (Countdown <= 0.f && (bOnline || Cover < 0.35f))
		{
			Mode = EBellyMode::Run;
			ModeT = 0.f;
			// whoever comes late starts late
			S.Clock = S.Run = bOnline ? -(double)Countdown : 0.0;
			S.bJumpWas = Keys.bJump;
			for (FBellyRacer& R : Others) R.S.Clock = S.Clock;
			if (Pressed >= 0.f && Pressed <= BellySim::WindowEarly) bGoPress = true;
			else if (Pressed >= 0.f && Pressed < 0.5f) { S.Numb = 0.8f; FalseT = 0.f; Say(BellyWords::FalseStart(), 3.5f, true); Sound->Near("nope", 0.9f); }
			Shout(TEXT("GO!"), TipInk::Good, 1.4f);
			Sound->Near("go", 1.f);
			Sound->Near("slide_start", 0.9f);
			Cannons(9.0, 34);
			Me->Flop();
		}
		break;
	}
	case EBellyMode::Run:
		Slide(Run);
		if (S.bDead && Mode == EBellyMode::Run)
		{
			DeadT += Run;
			// whoever is angry presses keys: any of them brings you back
			if (DeadT > 1.2f || (DeadT > 0.25f && Keys.bJump && !S.bJumpWas)) Respawn();
			S.bJumpWas = Keys.bJump;
		}
		break;
	case EBellyMode::Done:
		Slide(Run);
		if (S.bDead && S.DeadT > 1.f) { BellySim::Respawn(*L, S); Was = S; bFreshBody = bFreshCam = true; Pilot.Begin(*L, ++Seed, true); }
		if (ModeT > 3.4f && Page == EBellyPage::Play && !bOnline) { Settle(); Turn(EBellyPage::Result); }
		break;
	}
	ModeT += Dt;
	Rank();
	Watch(Run);

	ShowMe(Run);
	ShowOthers(Run);
	ShowParts(Run);
	ShowFans(Dt);
	Camera(Dt);
	if (Page == EBellyPage::Hats)
	{
		// the only place where it stands up. It is embarrassed about it
		const FVector At = EyeAt + EyeRot.RotateVector(FVector(330, 118, -72));
		FTipBodyIn In;
		In.At = At;
		In.Yaw = (float)(EyeAt - At).Rotation().Yaw + 24.f * FMath::Sin(PageT * 0.7f);
		In.bInterest = true;
		In.Interest = EyeAt;
		Me->SetActorHiddenInGame(false);
		Me->SetActorScale3D(FVector(1));
		Me->Teleport(In);
		bFreshBody = true;
	}
	Around(Dt);
	if (Ui) Ui->Step(Dt);
	Test(Dt);
}