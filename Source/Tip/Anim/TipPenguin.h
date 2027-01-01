// The penguin, seen from outside: players, crew and the ones still stuck in the ice.
//
// Every frame: what is it doing (FTipBodyIn) -> a pose made by rules (walking, sliding, swimming ...) -> hand-made clips on top ->
// springs on everything soft -> bones, with feet on the ground, the head held steady and the eyes on what matters.
#pragma once

#include "Anim/TipClips.h"
#include "Anim/TipPose.h"
#include "Anim/TipSpring.h"
#include "Anim/TipTools.h"
#include "GameFramework/Actor.h"
#include "TipPenguin.generated.h"

class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UTipModel;
class UTipRope;
class UTipSkin;

/** What a penguin is up to. World units: cm, cm/s, degrees */
struct FTipBodyIn
{
	/** The point between the feet */
	FVector At = FVector::ZeroVector;
	FVector Vel = FVector::ZeroVector;
	/** Where it looks; pitch up is positive */
	float Yaw = 0.f, Pitch = 0.f;
	bool bGround = true, bSlide = false, bSwim = false, bDive = false, bJet = false, bHang = false, bCannon = false;
	bool bFire = false, bCharge = false, bSprint = false, bMenu = false, bTyping = false;
	/** Where the rope goes while hanging */
	FVector Rope = FVector::ZeroVector;
	FVector GroundUp = FVector::UpVector;
	/** 0 comfortable .. 1 shivering */
	float Cold = 0.f;
	/** 0 dry .. 1 dripping, and snow on its head */
	float Wet = 0.f, Snow = 0.f;
	/** In a race, on the belly: where it steers (-1 left .. 1 right), how far the tail hangs out of the corner 0..1, and whether there are beans at work */
	bool bRace = false, bBeans = false;
	float Steer = 0.f, Edge = 0.f;
	/** Something worth looking at, if any */
	FVector Interest = FVector::ZeroVector;
	bool bInterest = false;
};

UCLASS()
class TIP_API ATipPenguin : public AActor
{
	GENERATED_BODY()
public:
	ATipPenguin();

	void Dress(const FLinearColor& Plumage, const FLinearColor& Scarf, const FString& Hat);
	/** A goldfish bowl around the head, for places without air */
	void Bowl(bool bOn);
	/** Tank on the back: how full, colour of what is in it */
	void SetTank(bool bWears, float Fill, const FLinearColor& Colour);
	/** What it holds in its right flipper: a mesh, or nothing */
	void SetTool(const FString& Mesh);
	void Step(const FTipBodyIn& In, float Dt);

	/** Jumps there without steps, swings or trails */
	void Teleport(const FTipBodyIn& In);

	// ---- things that happen to it
	void Land(float Speed);                          // cm/s downwards
	void Hop();
	void Flop();
	void Recoil(float K);
	void Knock(const FVector& Push);
	void Squawk(float K = 1.f);
	void Flash(float K) { FlashK = FMath::Max(FlashK, K); }
	void Emote(FName Clip, float Hold = -1.f) { Clips.Play(Clip, 1.f, Hold); Boredom = 0.f; }

	/** Where names, balloons and sounds go */
	FVector HeadAt() const;
	FVector BeakAt() const;
	FVector HandAt(bool bRight = true) const;
	FVector ToolTip() const;
	FVector FootAt(bool bRight) const;
	FVector PackAt() const;
	/** The rhythm of its walk: 0..1 for two steps, how much it walks, how much of that is running */
	float StepPhase() const { return Phase; }
	float StepWeight() const { return WMove; }
	float StepRun() const { return WRun; }
	/** Fired by clips ("slap", "scrape" ...) and by feet that touch the ground ("step") */
	TFunction<void(FName What, const FVector& At)> OnCue;

	/** Height and slope of the ground near a point. Nothing there: false */
	static TFunction<bool(const FVector& Near, FVector& Hit, FVector& Normal)> Ground;

	FTipPlayer Clips;
	/** Turns off boredom, blinking and noise, for pictures that must be the same every time */
	bool bStill = false;
	/** How tall it is, 1 is a player */
	float Size = 1.f;
	/** Frozen inside the ice: pose stays, only the material changes */
	float Frost = 0.f;
	/** How much daylight reaches it */
	float Daylight = 1.f;
	/** Moves the soft parts */
	FVector Wind = FVector::ZeroVector;
	/** The pose of the last frame, for looking at */
	FTipPose Pose;
	FName LastCue;

	UPROPERTY(Transient) TObjectPtr<USceneComponent> Base;
	UPROPERTY(Transient) TObjectPtr<UTipSkin> Body;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Hat;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> HatPart;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> BowlGlass;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> BowlRing;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Pack;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Water;
	UPROPERTY(Transient) TObjectPtr<UTipModel> Tool;
	/** From the tank to the tool */
	UPROPERTY(Transient) TObjectPtr<UTipRope> Hose;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Prop;

private:
	// ---- measured while it moves
	bool bFresh = true;
	float Clock = 0.f, Phase = 0.f, BodyYaw = 0.f, Speed = 0.f, AirTime = 0.f, SlideTime = 0.f, Boredom = 0.f, NextFidget = 9.f;
	bool bTurning = false, bWasGround = true, bWasSlide = false, bWasSwim = false;
	float FallSpeed = 0.f;
	FVector VelWas = FVector::ZeroVector, Accel = FVector::ZeroVector;
	FVector Local = FVector::ZeroVector;             // speed along the body's own axes
	float WMove = 0.f, WRun = 0.f, WAir = 0.f, WSlide = 0.f, WSwim = 0.f, WDive = 0.f, WHang = 0.f, WJet = 0.f, WCannon = 0.f, WFire = 0.f, WCarry = 0.f, WStow = 0.f, WCharge = 0.f, WMenu = 0.f, WTalk = 0.f, WCold = 0.f, WTurn = 0.f;
	FTipSpringAngle YawS;
	FTipSpring LeanP, LeanR, SquashK, Bob, KnockP, KnockR;
	FTipSpring Soft[TipPose::BodyCount];
	FTipSpring LookY, LookP, TailS, BellyX, BellyZ, HatZK, HatPK, HatRK, PackP, PackR;
	float BlinkIn = 2.f, BlinkT = -1.f, GlanceIn = 1.f, GlanceY = 0.f, GlanceP = 0.f, FlashK = 0.f, Mouth = 0.f, SwimYaw = 0.f, SwimPitch = 0.f, SwimRoll = 0.f, Roll = 0.f, PropSpin = 0.f, Tilt = 0.f, SteerK = 0.f, EdgeK = 0.f, FlyK = 0.f, BeansK = 0.f;
	FVector Interest = FVector::ZeroVector;
	bool bInterest = false;

	struct FFoot { FVector At = FVector::ZeroVector, From = FVector::ZeroVector; float Yaw = 0.f, FromYaw = 0.f, T = -1.f, Pitch = 0.f; FVector Up = FVector::UpVector; bool bDown = true; };
	FFoot Feet[2];

	struct FCloth { FVector P[4], Was[4]; int32 N = 0; int32 Bone[3] = {}; };
	FCloth Cloth[2];
	float ClothRest = 0.f;

	TArray<FTransform> CS;
	TArray<FVector> Ref;
	TArray<int32> Up;
	TMap<FName, int32> Ids;
	FLinearColor Tint = FLinearColor::Black, ScarfColour = FLinearColor::Red;
	FString HatName, ToolName;
	bool bPack = false;
	float Fill = 0.f;
	FTipSpring SloshX, SloshY;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> WaterMat;
	FTransform ToolAt = FTransform::Identity;
	int32 PropIs = 0;
	FTipSpring PropSize;
	FTipToolWork Work;

	bool Ready();
	void Sense(const FTipBodyIn& In, float Dt);
	void Move(const FTipBodyIn& In, float Dt);
	void Fidget(const FTipBodyIn& In, float Dt);
	void Soften(float Dt);
	void Solve(const FTipBodyIn& In, float Dt);
	void PlaceFeet(const FTipBodyIn& In, float Dt, const FTransform& Hips);
	void Drape(float Dt);
	void Attach(const FTipBodyIn& In);
	int32 Bone(const TCHAR* Name) const;
	void Put(int32 i, const FQuat& Rot, const FVector& Offset = FVector::ZeroVector, const FVector& Scale = FVector::OneVector);
};
