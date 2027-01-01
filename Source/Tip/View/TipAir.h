// What floats in the air: snow, embers, petals, fireflies, diamond dust; and what sits on your own eyes, frost and drops.
#pragma once

#include "Camera/CameraTypes.h"
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TipAir.generated.h"

class ATipBerg;
class ATipSky;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

struct FTipAirIn
{
	FVector Eye = FVector::ZeroVector;
	FRotator Look = FRotator::ZeroRotator;
	FVector Wind = FVector(120, 60, 0);
	double Clock = 0.0;
	float Storm = 0.f, Heat = 0.f, Dark = 0.f;
	/** As in FTipSkyIn */
	int32 Mood = 0;
	/** On the lens, 0..1 */
	float Frost = 0.f, Water = 0.f;
	/** Speed, 0..1: everything runs away from the point where one is going, and streaks of air */
	float Rush = 0.f, Streaks = 0.f;
	/** That point, 0..1 across the picture */
	FVector2f RushAt = FVector2f(0.5f, 0.5f);
	bool bUnder = false;
	/** As FTipSkyIn::World */
	int32 World = 0;
	const ATipBerg* Berg = nullptr;
	const ATipSky* Sky = nullptr;
};

UCLASS()
class TIP_API ATipAir : public AActor
{
	GENERATED_BODY()
public:
	ATipAir();
	void Step(const FTipAirIn& In, float Dt);
	void Lens(FMinimalViewInfo& Out) const;
	/** How hard it snows right now, 0..1 */
	float Snowing = 0.f;
	/** Share of the flakes that are drawn, from the settings */
	float Density = 1.f;

private:
	enum { Snow, Far, Motes, Num };
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Cards[Num];
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Mats[Num];
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Glass;
	FVector Drift[Num] = { FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector };
	FVector EyeWas = FVector::ZeroVector, Speed = FVector::ZeroVector;
	bool bLens = false;
};
