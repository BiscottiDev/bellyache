// Everything short-lived: steam, drops, sparks, ice chips, coins, the streams that come out of tools, and lights that flash up.
// World centimetres everywhere. Kept simple on purpose: a few thousand particles moved on the game thread, drawn in one go.
#pragma once

#include "Components/PrimitiveComponent.h"
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TipFx.generated.h"

class ATipBerg;
class ATipSea;
class UInstancedStaticMeshComponent;
class UPointLightComponent;
class UStaticMeshComponent;

/** One picture that always faces the camera */
struct FTipSprite
{
	FVector3f At;
	float Size;
	/** Direction and length it is pulled in, 0 = round */
	FVector3f Pull;
	float Turn;
	FLinearColor Colour;
	/** kind, seconds lived, seed, share of its life */
	float Kind, Age, Seed, Share;
};

UCLASS()
class TIP_API UTipSprites : public UPrimitiveComponent
{
	GENERATED_BODY()
public:
	UTipSprites();
	void Draw(TArray<FTipSprite>&& Sprites);
	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform&) const override { return FBoxSphereBounds(FVector::ZeroVector, FVector(100000.0), 100000.0); }
	virtual int32 GetNumMaterials() const override { return 1; }
	virtual UMaterialInterface* GetMaterial(int32) const override;
	virtual void GetUsedMaterials(TArray<UMaterialInterface*>& Out, bool bDebug = false) const override { if (UMaterialInterface* M = GetMaterial(0)) Out.Add(M); }
protected:
	virtual void SendRenderDynamicData_Concurrent() override;
private:
	TArray<FTipSprite> Now;
	bool bWas = false;
};

enum class ETipBit : uint8 { Puff, Drop, Glow, Star, Bubble, Fire, Flake, Smoke, Chip, Coin, Paper };

struct FTipBit
{
	ETipBit Kind = ETipBit::Puff;
	FVector At = FVector::ZeroVector, V = FVector::ZeroVector;
	float Life = 1.f, S0 = 10.f, S1 = 10.f, A = 1.f, Spin = 0.f, Fall = 0.f, Drag = 0.f, Delay = 0.f, Pull = 0.f;
	FLinearColor C = FLinearColor::White;
	/** Flies to this moving point */
	int32 Target = 0;
	/** Splashes where it meets the sea, bounces off ice and deck */
	bool bSplash = false, bBounce = false;
	// filled in by the system
	float T = 0.f, Seed = 0.f, Turn = 0.f;
	FQuat Q = FQuat::Identity;
	FVector Axis = FVector::UpVector;
	int32 Layer = 0;
};

/** What a stream looks like */
enum class ETipStream : uint8 { Dryer, HeatGun, Torch, Flame, Plasma, Sunbeam, Sun, Lamp, Geyser, Crew };

UCLASS()
class TIP_API ATipFx : public AActor
{
	GENERATED_BODY()
public:
	ATipFx();
	void Step(float Dt, double Clock, double Swell, const FVector& Eye);
	void Clear();
	/** Colours of the six layers of ice, for drops and chips */
	void Palette(const FLinearColor (&Lit)[6], const FLinearColor (&Deep)[6], const FLinearColor (&Hue)[6]);

	void Emit(const FTipBit& B);
	/** Points that things fly to. Numbers above 0 */
	void Target(int32 Slot, const FVector& At) { Targets.Add(Slot, At); }
	TFunction<void(int32 Slot)> OnArrive;
	/** Is this point inside something solid? Then its normal */
	TFunction<bool(const FVector& At, FVector& Normal)> Solid;

	// ---- recipes. Sizes in metres, as in the rules
	void Steam(const FVector& At, int32 N = 1, float S = 0.5f, float Up = 1.2f, const FLinearColor& C = FLinearColor::White, float A = 0.42f);
	void Drops(const FVector& At, const FVector& Normal, int32 N, int32 Slot, int32 Layer, float S = 0.06f);
	void Drip(const FVector& At, int32 Layer);
	void Chips(const FVector& At, int32 N, float Speed, float S, int32 Layer);
	void Sparks(const FVector& At, int32 N, const FLinearColor& C, float Speed = 4.f, float S = 0.09f, float Life = 0.6f);
	void Stars(const FVector& At, int32 N, const FLinearColor& C, float Speed = 3.f, float S = 0.3f, float Life = 1.2f);
	void Coins(const FVector& At, int32 N, int32 Slot = 0);
	void Splash(const FVector& At, float Power);
	void Bubbles(const FVector& At, int32 N = 2, float S = 0.06f);
	void Boom(const FVector& At, float R, int32 Layer);
	void Flash(const FVector& At, float S0, float S1, const FLinearColor& C, float Life = 0.25f);

	/** Call every frame while it runs; it fades by itself when you stop. Radius: of the spot it melts, metres */
	/** bOpen: it hits nothing and ends in the air. Thin: how much of its width it has at the start */
	void Stream(int32 Id, ETipStream Kind, const FVector& From, const FVector& To, float Radius, float Power = 1.f, bool bOpen = false, float Thin = 1.f);
	/** For this frame. Radius in metres. bInIce: also glows inside the ice */
	void Light(const FVector& At, float Radius, const FLinearColor& C, bool bInIce = false);

	/** A glow for this frame only. Size in centimetres. Kind 3: with rays */
	void Dot(const FVector& At, float Size, const FLinearColor& C, float Kind = 2.f, float Seed = 0.f);
	/** 0..1, fades by itself; the stage turns it into movement of the camera */
	float Shake = 0.f;
	void Rumble(float K) { Shake = FMath::Max(Shake, K); }
	/** Fewer particles on slow machines */
	float Density = 1.f;
	int32 Count() const { return Bits.Num(); }

	UPROPERTY(Transient) TObjectPtr<ATipSea> Sea;
	UPROPERTY(Transient) TObjectPtr<ATipBerg> Berg;

private:
	struct FStream { TObjectPtr<UStaticMeshComponent> Mesh; ETipStream Kind = ETipStream::Dryer; FVector From, To, Lag; float K = 0.f, Radius = 0.4f, Power = 1.f, Seen = 0.f, Seed = 0.f, Open = 0.f, Thin = 1.f; bool bOpen = false; };
	void Shape(FStream& S, float Dt);
	UPROPERTY(Transient) TObjectPtr<UTipSprites> Sprites;
	UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Solids;    // 0..3 chips, 4 coins
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> Lamps;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Spare;
	TMap<int32, FStream> Streams;
	TMap<int32, FVector> Targets;
	TArray<FTipBit> Bits;
	struct FLit { FVector At; float R; FLinearColor C; float Rank; };
	TArray<FLit> Lit;
	TArray<FTipSprite> Once;
	FLinearColor Lits[6], Deeps[6], Hues[6];
	double Now = 0.0, SwellNow = 1.0;
	FVector EyeAt = FVector::ZeroVector;
};
