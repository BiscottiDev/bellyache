#include "Belly/BellyGame.h"

#include "Belly/BellyLevels.h"
#include "Belly/BellySave.h"
#include "Belly/BellyStage.h"
#include "Belly/BellySteam.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Game/TipSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "SocketSubsystem.h"
#include "IPAddress.h"
#include "Test/TipScript.h"
#include "Tip.h"

namespace
{
	const TCHAR* const SeaMap = TEXT("/Game/Tip/Maps/Sea");
	/** Who comes in first gets the most; everybody who arrives gets something */
	constexpr int32 Prizes[] = { 10, 7, 5, 4, 3, 2, 2, 1 };
	/** Everybody has to build the track first, and then look at five lamps */
	constexpr double Before = 8.0;
	/** After the first one is home, the others have this long, or a part of what the first one needed */
	constexpr double Patience = 45.0, PatienceShare = 0.4;
}

// ------------------------------------------------------------------------------------------------ what travels

ABellyPlayer::ABellyPlayer() { SetNetUpdateFrequency(30.f); SetMinNetUpdateFrequency(10.f); }

void ABellyPlayer::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABellyPlayer, Nick);
	DOREPLIFETIME(ABellyPlayer, Hat);
	DOREPLIFETIME(ABellyPlayer, Colour);
	DOREPLIFETIME_CONDITION(ABellyPlayer, Move, COND_SkipOwner);
	DOREPLIFETIME(ABellyPlayer, Result);
	DOREPLIFETIME(ABellyPlayer, Falls);
	DOREPLIFETIME(ABellyPlayer, Points);
	DOREPLIFETIME(ABellyPlayer, Gain);
}

void ABellyState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABellyState, Phase);
	DOREPLIFETIME(ABellyState, Level);
	DOREPLIFETIME(ABellyState, Round);
	DOREPLIFETIME(ABellyState, GoAt);
	DOREPLIFETIME(ABellyState, EndAt);
}

// ------------------------------------------------------------------------------------------------ one player

ABellyController::ABellyController()
{
	bShowMouseCursor = false;
	bAutoManageActiveCameraTarget = false;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void ABellyController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController()) return;
	BellyNet::Listen();
	UTipSettings::Get()->Start();
	FActorSpawnParameters S;
	S.Owner = this;
	S.ObjectFlags |= RF_Transient;
	Stage = GetWorld()->SpawnActor<ABellyStage>(S);
	Stage->Boss = this;
	Stage->Begin();
	SetViewTarget(Stage);
	TellLook();
}

void ABellyController::EndPlay(const EEndPlayReason::Type Why)
{
	if (Stage) { Stage->Destroy(); Stage = nullptr; }
	Super::EndPlay(Why);
}

void ABellyController::PlayerTick(float Dt)
{
	Super::PlayerTick(Dt);
	BellySteam::Tick(this);
	if (Stage) Stage->Frame(FMath::Min(Dt, 0.1f));
}

void ABellyController::TellLook()
{
	const UTipSettings* S = UTipSettings::Get();
	// two penguins called Penguin help nobody
	const FString Nick = S->NiceName(), Known = BellySteam::Wired() && Nick == TEXT("Penguin") ? BellySteam::Name() : FString();
	ServerLook(Known.IsEmpty() ? Nick : Known, S->Colour, S->Hat);
}

void ABellyController::Host(bool bSteam)
{
	BellyNet::Trouble.Reset();
	BellySteam::Out();
	BellySteam::Wire(bSteam && BellySteam::Ready());
	UGameplayStatics::OpenLevel(this, FName(SeaMap), true, BellySteam::Loop() ? TEXT("listen?bIsLanMatch") : TEXT("listen"));
}

void ABellyController::Join(const FString& Address)
{
	FString A = Address.TrimStartAndEnd();
	// only an address: whatever else somebody pastes here must not become an option of the map
	int32 Cut;
	if (A.FindChar(TEXT('?'), Cut) || A.FindChar(TEXT('/'), Cut)) A = A.Left(Cut);
	if (A.IsEmpty()) { BellyNet::Trouble = TEXT("Type the address of the host first."); return; }
	if (!A.Contains(TEXT(":"))) A += FString::Printf(TEXT(":%d"), BellyNet::Port);
	BellyNet::Trouble.Reset();
	BellySteam::Out();
	BellySteam::Wire(BellySteam::Loop());
	ClientTravel(A + TEXT("?ver=") + TIP_VERSION + (BellySteam::Loop() ? TEXT("?bIsLanMatch") : TEXT("")), TRAVEL_Absolute);
}

void ABellyController::Leave() { BellyNet::Trouble.Reset(); BellySteam::Out(); UGameplayStatics::OpenLevel(this, FName(SeaMap), true); }

void ABellyController::ServerLook_Implementation(const FString& Nick, int32 Colour, const FString& Hat)
{
	ABellyPlayer* P = Mine();
	if (!P) return;
	P->Nick = Nick.TrimStartAndEnd().Left(16);
	if (P->Nick.IsEmpty()) P->Nick = TEXT("Penguin");
	P->Colour = FMath::Clamp(Colour, 0, 7);
	P->Hat = TEXT("none");
	for (const UBellySave::FHat& H : UBellySave::Hats()) if (Hat == H.Id) P->Hat = Hat;
}

void ABellyController::ServerMove_Implementation(const FBellyMoveNet& M)
{
	if (ABellyPlayer* P = Mine()) if (!FVector(M.P).ContainsNaN() && !FVector(M.V).ContainsNaN()) P->Move = M;
}

void ABellyController::ServerDone_Implementation(int32 Round, float Time, int32 Falls)
{
	if (ABellyGameMode* G = GetWorld()->GetAuthGameMode<ABellyGameMode>()) G->Finished(Mine(), Round, Time, Falls);
}

// ------------------------------------------------------------------------------------------------ the host

ABellyGameMode::ABellyGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = nullptr;
	HUDClass = nullptr;
	PlayerControllerClass = ABellyController::StaticClass();
	PlayerStateClass = ABellyPlayer::StaticClass();
	GameStateClass = ABellyState::StaticClass();
	bUseSeamlessTravel = false;
}

void ABellyGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& Id, FString& Error)
{
	Super::PreLogin(Options, Address, Id, Error);
	if (!Error.IsEmpty()) return;
	if (UGameplayStatics::ParseOption(Options, TEXT("ver")) != TIP_VERSION) Error = TEXT("The host has another version of the game.");
	else if (BellySteam::Wired() && !BellySteam::Welcome(Address)) Error = TEXT("Only friends of the host can come in. Ask for an invitation.");
	else if (GetNumPlayers() >= 8) Error = TEXT("Eight bellies are the limit. This iceberg is full.");
}

void ABellyGameMode::Pick(int32 Level)
{
	if (ABellyState* S = GetGameState<ABellyState>()) if (S->Phase != EBellyPhase::Race) S->Level = FMath::Clamp(Level, 1, BellyLevels::Count);
}

void ABellyGameMode::StartRace()
{
	ABellyState* S = GetGameState<ABellyState>();
	if (!S || S->Phase == EBellyPhase::Race) return;
	for (APlayerState* Q : S->PlayerArray) if (ABellyPlayer* P = Cast<ABellyPlayer>(Q)) { P->Result = -1.f; P->Falls = P->Gain = 0; }
	S->Phase = EBellyPhase::Race;
	++S->Round;
	S->GoAt = S->GetServerWorldTimeSeconds() + Before;
	S->EndAt = 0.0;
	S->ForceNetUpdate();
}

void ABellyGameMode::ToLobby() { if (ABellyState* S = GetGameState<ABellyState>()) { S->Phase = EBellyPhase::Lobby; S->ForceNetUpdate(); } }

void ABellyGameMode::Finished(ABellyPlayer* P, int32 Round, float Time, int32 Falls)
{
	ABellyState* S = GetGameState<ABellyState>();
	if (!S || !P || S->Phase != EBellyPhase::Race || Round != S->Round || P->Result >= 0.f) return;
	// nobody arrives before the race could have been over; a little is allowed for the way through the network
	const double Now = S->GetServerWorldTimeSeconds() - S->GoAt, Least = UTipScript::Active() ? 1.0 : BellyLevels::Get(S->Level).Medal[0] * 0.6;          // the test races only the end of a level
	if (!FMath::IsFinite(Time) || Time < Least || Time > Now + 1.5) { UE_LOG(LogTip, Display, TEXT("a time of %.2f s was refused: %.1f s have passed, %.1f is the least"), Time, Now, Least); return; }
	P->Result = Time;
	P->Falls = FMath::Clamp(Falls, 0, 9999);
	if (S->EndAt <= 0.0) S->EndAt = S->GetServerWorldTimeSeconds() + FMath::Max(Patience, Time * PatienceShare);
	P->ForceNetUpdate();
}

void ABellyGameMode::Tick(float Dt)
{
	Super::Tick(Dt);
	ABellyState* S = GetGameState<ABellyState>();
	if (!S || S->Phase != EBellyPhase::Race) return;
	int32 Racing = 0;
	for (APlayerState* Q : S->PlayerArray) if (const ABellyPlayer* P = Cast<ABellyPlayer>(Q)) Racing += P->Result < 0.f;
	if (!Racing || (S->EndAt > 0.0 && S->GetServerWorldTimeSeconds() > S->EndAt)) Results();
}

void ABellyGameMode::Results()
{
	ABellyState* S = GetGameState<ABellyState>();
	TArray<ABellyPlayer*> Home;
	for (APlayerState* Q : S->PlayerArray) if (ABellyPlayer* P = Cast<ABellyPlayer>(Q)) { P->Gain = 0; if (P->Result >= 0.f) Home.Add(P); }
	Home.Sort([](const ABellyPlayer& A, const ABellyPlayer& B) { return A.Result < B.Result; });
	for (int32 i = 0; i < Home.Num(); ++i) { Home[i]->Gain = Prizes[FMath::Min(i, (int32)UE_ARRAY_COUNT(Prizes) - 1)]; Home[i]->Points += Home[i]->Gain; }
	S->Phase = EBellyPhase::Results;
	S->ForceNetUpdate();
}

// ------------------------------------------------------------------------------------------------ the line

FString BellyNet::Trouble;

void BellyNet::Listen()
{
	static bool bOnce = false;
	if (bOnce || !GEngine) return;
	bOnce = true;
	GEngine->OnNetworkFailure().AddLambda([](UWorld*, UNetDriver*, ENetworkFailure::Type Kind, const FString& Text)
	{
		Trouble = Kind == ENetworkFailure::ConnectionTimeout ? (BellySteam::Wired() ? TEXT("The host did not answer. Is the race still open?") : TEXT("Nobody answered at that address.")) : Kind == ENetworkFailure::ConnectionLost ? TEXT("The host has slid away. Connection lost.") : Text.IsEmpty() ? FString(TEXT("The connection failed.")) : Text;
		UE_LOG(LogTip, Display, TEXT("network: %s (%s)"), *Trouble, *Text);
	});
	GEngine->OnTravelFailure().AddLambda([](UWorld*, ETravelFailure::Type, const FString& Text) { Trouble = Text.IsEmpty() ? TEXT("That address leads nowhere.") : *Text; });
}

FString BellyNet::Address()
{
	ISocketSubsystem* S = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!S) return FString();
	bool bAll = false;
	const TSharedRef<FInternetAddr> A = S->GetLocalHostAddr(*GLog, bAll);
	return A->IsValid() ? A->ToString(false) : FString();
}
