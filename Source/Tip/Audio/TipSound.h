// Everything that can be heard. Single sounds are thrown in and forgotten; loops are asked for every frame and fade out by themselves
// when nobody asks any more. How loud, how far and how much variation comes from Data/sounds.txt.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TipSound.generated.h"

class FTipTape;
class UAudioComponent;
class USoundSubmix;
class USubmixEffectDynamicsProcessorPreset;
class USubmixEffectReverbPreset;
class UTipMusic;

UCLASS()
class TIP_API ATipSound : public AActor
{
	GENERATED_BODY()
public:
	ATipSound();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Why) override;

	/** At a place in the world. File: which of its variants, -1 = any but the last one */
	void Play(FName Name, const FVector& At, float Volume = 1.f, float Pitch = 1.f, int32 File = -1);
	/** Without a place: the interface, the own penguin */
	void Near(FName Name, float Volume = 1.f, float Pitch = 1.f, int32 File = -1, float Delay = 0.f);
	/** Every frame for as long as it should be heard. At: null = without a place */
	void Loop(int32 Id, FName Name, float Volume = 1.f, float Pitch = 1.f, const FVector* At = nullptr, float In = 0.15f, float Out = 0.12f);
	/** A tool that runs, every frame, also while it does not. Who: any number of its own */
	void Tool(int32 Who, int32 Level, bool bOn, bool bBites, const FVector* At);
	/** A rare moment. Everything else steps back a little; a second one waits its turn or is dropped */
	void Swell(FName Name, float Delay = 0.f);
	void StopSwell(float Fade = 2.f);
	bool Swelling() const { return SwellLeft > 0.f; }
	/** Every frame: what plays, see TipMusic. Level 0..1 comes on top of what the settings say */
	void Music(FName Piece, FName First = NAME_None, float Level = 1.f, float Dull = 0.f, float Thin = 0.f, float Fade = 0.8f);
	UTipMusic* Tunes() const { return Tune; }
	/** Tests: what would come out of the loudspeakers goes into a file, while they stay silent */
	void Tape(const FString& File);
	static bool Taping();
	/** Stops everything that hangs on places in a world that is gone */
	void Hush();
	void Step(const FVector& Ear, bool bUnder, float Dt);

	/** 0..1, for the loading cover and the end of a day */
	float Veil = 1.f;
	/** 0..1: how much of a hall there is around */
	float Hall = 0.f;
	/** Whoever lives under water has got used to it, and hears nearly everything */
	bool bFishEars = false;

private:
	struct FSpec { FName Bus; float Volume = 1.f, Vary = 0.f, Range = 0.f; bool bLoop = false; TArray<FString> Files; int32 Last = -1; double At = -100.0; };
	struct FVoice { TObjectPtr<UAudioComponent> C; float Base = 1.f; FName Bus; double Until = 0.0; bool bPlaced = false; };
	struct FLoop { TObjectPtr<UAudioComponent> C; FName Name, Bus; float Base = 1.f, Want = 0.f, Now = 0.f, Pitch = 1.f, In = 0.15f, Out = 0.12f; bool bAsked = false; bool bPlaced = false; };
	struct FLater { FName Name; FVector At; float Volume, Pitch, Left; int32 File; bool bPlaced; };
	struct FTool { int32 Level = 0; bool bOn = false; float T = 0.f; float Bite = 0.f; };

	FSpec* Spec(FName Name);
	UAudioComponent* Fresh(float Range);
	void Start(FSpec& S, const FVector* At, float Volume, float Pitch, int32 File);
	float Bus(FName Name) const;
	void Muffle(UAudioComponent* C, FName InBus, bool bPlaced) const;
	void Echoes(UAudioComponent* C, FName InBus) const;

	TMap<FName, FSpec> Specs;
	TArray<FVoice> Voices;
	TMap<int32, FLoop> Loops;
	TArray<FLater> Later;
	TMap<int32, FTool> Tools;
	UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> Keep;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> SwellC;
	UPROPERTY(Transient) TObjectPtr<USubmixEffectDynamicsProcessorPreset> Limit;
	UPROPERTY(Transient) TObjectPtr<UTipMusic> Tune;
	UPROPERTY(Transient) TObjectPtr<USoundSubmix> Echo;
	UPROPERTY(Transient) TObjectPtr<USubmixEffectReverbPreset> Room;
	TSharedPtr<FTipTape, ESPMode::ThreadSafe> Recorder;
	float HallNow = 0.f;
	FVector EarAt = FVector::ZeroVector;
	bool bUnderNow = false;
	float SwellLeft = 0.f, SwellBase = 0.f, SwellIn = 0.f, SwellK = 0.f, Duck = 0.f;
	FName SwellNext;
	double Now = 0.0;
	bool bMute = false;
};
