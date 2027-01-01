// The water: four long waves that everybody shares (things float on them), small ones in the shader, and rings and foam
// around everything that splashes, worked out on a grid of 108 m around the berg.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Tasks/Task.h"
#include "TipSea.generated.h"

class ATipBerg;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UTexture2D;
namespace tip { class Field; }

UCLASS()
class TIP_API ATipSea : public AActor
{
	GENERATED_BODY()
public:
	ATipSea();
	virtual void EndPlay(const EEndPlayReason::Type Why) override;
	/** Clock: shared seconds. Swell: 1 on a normal day. ShipX, Above: metres */
	void Step(float Dt, double Clock, double Swell, const FVector& Eye, double ShipX, double Above, ATipBerg* Berg, const tip::Field* Field);
	/** Something hits or leaves the water: world cm, radius in metres, force about 0.1 (a foot) to 1.2 (a house of ice) */
	void Drop(const FVector& At, float R, float Force);
	/** How much the rings lift the water there, in metres; the long waves are not in it (tip::waveHeight) */
	double Ring(const FVector& At) const;
	/** Adds the veil of water in front of the camera */
	void Lens(struct FMinimalViewInfo& Out) const;
	/** As FTipSkyIn::World: what lies at height 0. Water, lava, or nothing at all */
	int32 World = 0;

private:
	static constexpr int32 N = 384;
	static constexpr double Span = 108.0;
	void Work(int32 Turns);
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Water;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Mat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Veil;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Lava;
	int32 WorldWas = 0;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> Rings;
	double Near = 100.0;                          // how far the eye is above the water, metres
	struct FDrop { float X, Y, R, S; };
	TArray<FDrop> Drops, Taken;
	TArray<float> H, Was, Foam, Solid, SolidNew;
	TArray<uint16> Packed, Shown;                 // what is being worked out, and what can be seen
	UE::Tasks::TTask<void> Job;
	bool bBusy = false, bAny = false;
	float Left = 0.f, Quiet = 0.f;
	int32 Row = 0;
	double ShipAt = 14.0;
};
