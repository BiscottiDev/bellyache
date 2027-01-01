// Sun, moon, air and mood. Everything that lights the world comes from here.
#pragma once

#include "Camera/CameraTypes.h"
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TipSky.generated.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UMaterialInstanceDynamic;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UStaticMeshComponent;

/** What the sky should look like. Everything between 0 and 1 unless noted */
struct FTipSkyIn
{
	/** Seconds of the shared clock; one day is 900 of them */
	double Time = 200.0;
	/** 0 classic, 1 dusk, 2 night, 3 pastel, 4 mist */
	int32 Mood = 0;
	float Storm = 0.f, Heat = 0.f, Aurora = 0.f, Meteors = 0.f;
	FVector Wind = FVector(120, 60, 0);
	/** Snow lying on the ground */
	float Snow = 0.f;
	/** The camera is under water: how deep, cm; below zero above it */
	float Depth = -1.f;
	/** How closed in the camera is by ice, 0 outside */
	float Cave = 0.f;
	/** Where in the world one is. The numbers are those of EBellyWorld: 0 on the sea, 1 inside of an iceberg, 2 on a volcano, 3 below the sea, 4 on the moon, 5 above the clouds */
	int32 World = 0;
};

UCLASS()
class TIP_API ATipSky : public AActor
{
	GENERATED_BODY()
public:
	ATipSky();
	void Step(const FTipSkyIn& In, float Dt);
	/** Exposure, bloom and colour for the camera */
	void Lens(FMinimalViewInfo& Out) const;

	/** Towards the light that is up now */
	FVector LightDir = FVector(0.4, 0.3, 0.8);
	/** Colour times strength, for things that light themselves */
	FLinearColor LightColour = FLinearColor::White, AmbientUp = FLinearColor::White, AmbientDown = FLinearColor::Gray;
	/** 1 at noon, 0 at night */
	float Day = 1.f;
	float SunHeight = 40.f;
	float Glow = 0.f;                                 // golden hour
	float North = 0.f;                                // how strong the northern lights are now

private:
	UPROPERTY(Transient) TObjectPtr<USkyAtmosphereComponent> Air;
	UPROPERTY(Transient) TObjectPtr<UDirectionalLightComponent> Sun;
	UPROPERTY(Transient) TObjectPtr<UDirectionalLightComponent> Moon;
	UPROPERTY(Transient) TObjectPtr<USkyLightComponent> Fill;
	UPROPERTY(Transient) TObjectPtr<UExponentialHeightFogComponent> Fog;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Dome;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> DomeMat;
	FTipSkyIn Now;
	bool bFirst = true;
	double Clock = 0.0;
};
