// Host, guests and the race between them. Alone, none of this has anything to do.
//
// Everybody's own machine decides where its penguin is; the host decides which level, when it starts, and who gets how many points.
#pragma once

#include "Engine/NetSerialization.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "BellyGame.generated.h"

class ABellyStage;

UENUM()
enum class EBellyPhase : uint8 { Lobby, Race, Results };

USTRUCT()
struct FBellyMoveNet
{
	GENERATED_BODY()
	UPROPERTY() FVector_NetQuantize10 P;   // cm
	UPROPERTY() FVector_NetQuantize10 V;   // cm/s
	UPROPERTY() FVector_NetQuantizeNormal N = FVector::UpVector;
	UPROPERTY() uint8 Yaw = 0;             // where the beak points, a full turn is 256
	UPROPERTY() uint8 Flags = 0;           // 1 ground, 2 beans, 4 dead, 8 squawks, 16 is racing, 32 on the edge of the belly
	UPROPERTY() uint16 Way = 0;            // quarters of a metre from the start line, laps included; begins at 160
	UPROPERTY() uint8 Tick = 0;
	double Metres() const { return Way * 0.25 - 40.0; }
	static uint16 Pack(double Metres) { return (uint16)FMath::Clamp((Metres + 40.0) * 4.0, 0.0, 65535.0); }
};

UCLASS()
class ABellyPlayer : public APlayerState
{
	GENERATED_BODY()
public:
	ABellyPlayer();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	UPROPERTY(Replicated) FString Nick;
	UPROPERTY(Replicated) FString Hat;
	UPROPERTY(Replicated) int32 Colour = 0;
	UPROPERTY(Replicated) FBellyMoveNet Move;
	UPROPERTY(Replicated) float Result = -1.f;
	UPROPERTY(Replicated) int32 Falls = 0;
	UPROPERTY(Replicated) int32 Points = 0;
	UPROPERTY(Replicated) int32 Gain = 0;
};

UCLASS()
class ABellyState : public AGameStateBase
{
	GENERATED_BODY()
public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	UPROPERTY(Replicated) EBellyPhase Phase = EBellyPhase::Lobby;
	UPROPERTY(Replicated) int32 Level = 1;
	UPROPERTY(Replicated) int32 Round = 0;
	/** Server time: when the race starts, and when it is over for everybody. 0: open end */
	UPROPERTY(Replicated) double GoAt = 0.0;
	UPROPERTY(Replicated) double EndAt = 0.0;
};

UCLASS()
class ABellyController : public APlayerController
{
	GENERATED_BODY()
public:
	ABellyController();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Why) override;
	virtual void PlayerTick(float Dt) override;

	UPROPERTY(Transient) TObjectPtr<ABellyStage> Stage;
	bool Online() const { return GetNetMode() != NM_Standalone; }
	bool Hosting() const { return GetNetMode() == NM_ListenServer; }
	ABellyPlayer* Mine() const { return GetPlayerState<ABellyPlayer>(); }

	void TellLook();
	/** Opens a race: for Steam friends, or for whoever types the address */
	void Host(bool bSteam = false);
	void Join(const FString& Address);
	void Leave();

	UFUNCTION(Server, Reliable) void ServerLook(const FString& Nick, int32 Colour, const FString& Hat);
	UFUNCTION(Server, Unreliable) void ServerMove(const FBellyMoveNet& M);
	UFUNCTION(Server, Reliable) void ServerDone(int32 Round, float Time, int32 Falls);
};

UCLASS()
class ABellyGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	ABellyGameMode();
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& Id, FString& Error) override;
	virtual void Tick(float Dt) override;
	virtual void RestartPlayer(AController* C) override {}

	void Pick(int32 Level);
	void StartRace();
	void ToLobby();
	void Finished(ABellyPlayer* P, int32 Round, float Time, int32 Falls);
private:
	void Results();
};

namespace BellyNet
{
	constexpr int32 Port = 24788;
	/** Why the last connection ended; empty if nothing is wrong */
	extern FString Trouble;
	void Listen();
	/** The address friends in the same house have to type */
	FString Address();
}
