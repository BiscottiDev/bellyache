#include "Anim/TipPenguin.h"

#include "Anim/TipSkin.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Tip.h"
#include "View/TipAssets.h"
#include "View/TipModel.h"
#include "View/TipRope.h"

using namespace TipPose;
using Tip::Follow;
using Tip::Smooth;

TFunction<bool(const FVector&, FVector&, FVector&)> ATipPenguin::Ground;

namespace TipPenguinBits
{
	// turning in the penguin's own words: + nods forward, + turns right, + leans right
	FQuat Nod(float D) { return FQuat(FVector::YAxisVector, FMath::DegreesToRadians(D)); }
	FQuat Turn(float D) { return FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(D)); }
	FQuat Lean(float D) { return FQuat(FVector::XAxisVector, -FMath::DegreesToRadians(D)); }
	FQuat Bend(float P, float Y, float R) { return Turn(Y) * Nod(P) * Lean(R); }

	// the same measures as in Art/python/penguin.py, centimetres
	constexpr float FootY = 11.8f, HipZ = 36.f, LegTop = 17.f, AnkleZ = 4.5f, ArmDown = 47.f;
	const FVector ArmDir(-0.04, 0.7313, -0.6820);
	const FVector EyeN = FVector(0.90, 0.43, 0.0).GetSafeNormal();
	/** The hats are made for a small head, this one is larger (HEAD in penguin.py) */
	const FVector HatScale(1.40, 1.58, 1.45);
	const FVector ScarfA[4] = { { 21.0, 7.5, 69.0 }, { 22.2, 8.8, 62.0 }, { 26.8, 9.8, 55.0 }, { 29.9, 10.6, 48.0 } };
	const FVector ScarfB[3] = { { 19.7, 10.5, 68.5 }, { 18.9, 14.0, 62.5 }, { 22.3, 16.2, 56.5 } };

	/** Smooth wandering between about -1 and 1 */
	float Wander(float T, float Seed) { return 0.5f * FMath::Sin(T * 1.0f + Seed) + 0.3f * FMath::Sin(T * 2.17f + Seed * 2.3f) + 0.2f * FMath::Sin(T * 3.71f + Seed * 5.1f); }
	float Wave(float Turns) { return FMath::Sin(UE_TWO_PI * Turns); }
	float WaveC(float Turns) { return FMath::Cos(UE_TWO_PI * Turns); }

	/** How far a place is from the feathers, and the way out: the same shapes as torso and head in penguin.py, in the pose of the model */
	double Trunk(const FVector& P, FVector& Out)
	{
		const auto Join = [](double& D, FVector& N, double E, const FVector& M, double K)
		{
			const double H = FMath::Max(K - FMath::Abs(D - E), 0.0) / K, Near = FMath::Min(D, E) - H * H * K * 0.25;
			N = D <= E ? N * (1.0 - H * 0.5) + M * (H * 0.5) : M * (1.0 - H * 0.5) + N * (H * 0.5);
			D = Near;
		};
		const auto Egg = [&P](const FVector& C, const FVector& R, FVector& N)
		{
			const FVector Q = P - C;
			const double K0 = (Q / R).Size();
			N = Q / (R * R);
			const double K1 = FMath::Max(N.Size(), 1e-9);
			N /= K1;
			return K0 * (K0 - 1.0) / K1;
		};
		FVector M;
		double D = Egg(FVector(0, 0, 39.2), FVector(28.0, 30.8, 33.6), Out);
		double E = Egg(FVector(5, 0, 35), FVector(25.0, 26.2, 26.2), M);
		Join(D, Out, E, M, 10.0);
		E = Egg(FVector(3.0, 0, 88.0), FVector(23.8, 24.5, 22.8), M);
		Join(D, Out, E, M, 11.0);
		Out = Out.GetSafeNormal();
		return D;
	}

	struct FIds
	{
		int32 Root, Hips, Belly, Spine, Chest, Neck, Head, Jaw, Hat, Tail, Pack;
		int32 Eye[2], LidU[2], LidD[2], Arm[2], Fore[2], Hand[2], Tip[2], Leg[2], Foot[2], Toes[2];
		int32 A[3], B[2];
	};
	FIds BoneId;
	bool bIds = false;
}
using namespace TipPenguinBits;

ATipPenguin::ATipPenguin()
{
	PrimaryActorTick.bCanEverTick = false;
	Base = CreateDefaultSubobject<USceneComponent>("Base");
	RootComponent = Base;
	Body = CreateDefaultSubobject<UTipSkin>("Body");
	Body->SetupAttachment(Base);
	Body->bUseAttachParentBound = false;
	auto Part = [this](const TCHAR* Name)
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(Base);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetGenerateOverlapEvents(false);
		C->bReceivesDecals = false;
		C->SetVisibility(false);
		return C;
	};
	Hat = Part(TEXT("Hat"));
	HatPart = Part(TEXT("HatPart"));
	BowlGlass = Part(TEXT("BowlGlass"));
	BowlGlass->SetCastShadow(false);
	BowlRing = Part(TEXT("BowlRing"));
	Pack = Part(TEXT("Pack"));
	Water = Part(TEXT("Water"));
	Water->SetCastShadow(false);
	Tool = CreateDefaultSubobject<UTipModel>("Tool");
	Tool->SetupAttachment(Base);
	Hose = CreateDefaultSubobject<UTipRope>("Hose");
	Hose->SetupAttachment(Base);
	Prop = Part(TEXT("Prop"));
}

bool ATipPenguin::Ready()
{
	if (Ref.Num()) return true;
	USkeletalMesh* M = TipAssets::Skin(TEXT("penguin"));
	if (!M) return false;
	Body->SetSkinnedAssetAndUpdate(M);
	const FReferenceSkeleton& S = M->GetRefSkeleton();
	const int32 N = S.GetNum();
	Up.SetNum(N);
	Ref.SetNum(N);
	CS.SetNum(N);
	for (int32 i = 0; i < N; ++i)
	{
		Up[i] = S.GetParentIndex(i);
		Ref[i] = S.GetRefBonePose()[i].GetTranslation() + (Up[i] >= 0 ? Ref[Up[i]] : FVector::ZeroVector);
		CS[i] = FTransform(Ref[i]);
	}
	if (!bIds)
	{
		auto F = [&S](const TCHAR* Name) { const int32 X = S.FindBoneIndex(FName(Name)); if (X < 0) UE_LOG(LogTip, Error, TEXT("penguin has no bone %s"), Name); return FMath::Max(X, 0); };
		BoneId.Root = F(TEXT("root")); BoneId.Hips = F(TEXT("hips")); BoneId.Belly = F(TEXT("belly")); BoneId.Spine = F(TEXT("spine")); BoneId.Chest = F(TEXT("chest")); BoneId.Neck = F(TEXT("neck")); BoneId.Head = F(TEXT("head"));
		BoneId.Jaw = F(TEXT("jaw")); BoneId.Hat = F(TEXT("hat")); BoneId.Tail = F(TEXT("tail")); BoneId.Pack = F(TEXT("pack"));
		for (int32 s = 0; s < 2; ++s)
		{
			const TCHAR* L = s ? TEXT("R") : TEXT("L");
			auto G = [&](const TCHAR* Name) { return F(*(FString(Name) + L)); };
			BoneId.Eye[s] = G(TEXT("eye")); BoneId.LidU[s] = G(TEXT("lidU")); BoneId.LidD[s] = G(TEXT("lidD")); BoneId.Arm[s] = G(TEXT("arm")); BoneId.Fore[s] = G(TEXT("fore")); BoneId.Hand[s] = G(TEXT("hand")); BoneId.Tip[s] = G(TEXT("tip"));
			BoneId.Leg[s] = G(TEXT("leg")); BoneId.Foot[s] = G(TEXT("foot")); BoneId.Toes[s] = G(TEXT("toes"));
		}
		BoneId.A[0] = F(TEXT("scarfA1")); BoneId.A[1] = F(TEXT("scarfA2")); BoneId.A[2] = F(TEXT("scarfA3")); BoneId.B[0] = F(TEXT("scarfB1")); BoneId.B[1] = F(TEXT("scarfB2"));
		bIds = true;
	}
	Cloth[0].N = 4;
	Cloth[1].N = 3;
	return true;
}

// ---------------------------------------------------------------------------------------------------------------- what it wears

void ATipPenguin::Dress(const FLinearColor& Plumage, const FLinearColor& Scarf, const FString& HatId)
{
	Tint = Plumage;
	ScarfColour = Scarf;
	if (HatName == HatId) return;
	HatName = HatId;
	const bool bHat = !HatId.IsEmpty() && HatId != TEXT("none");
	UStaticMesh* M = bHat ? TipAssets::Mesh(TEXT("hat_") + HatId) : nullptr;
	Hat->SetStaticMesh(M);
	Hat->SetVisibility(M != nullptr);
	UStaticMesh* Spin = HatId == TEXT("propeller") ? TipAssets::Mesh(TEXT("hat_propeller_blade")) : nullptr;
	HatPart->SetStaticMesh(Spin);
	HatPart->SetVisibility(Spin != nullptr);
}

void ATipPenguin::Bowl(bool bOn)
{
	if (bOn == BowlGlass->IsVisible()) return;
	if (bOn && !BowlGlass->GetStaticMesh()) { BowlGlass->SetStaticMesh(TipAssets::Mesh(TEXT("bowl_glass"))); BowlRing->SetStaticMesh(TipAssets::Mesh(TEXT("bowl"))); }
	BowlGlass->SetVisibility(bOn);
	BowlRing->SetVisibility(bOn);
}

void ATipPenguin::SetTank(bool bWears, float NewFill, const FLinearColor& Colour)
{
	Fill = NewFill;
	if (bWears != bPack)
	{
		bPack = bWears;
		if (bWears && !Pack->GetStaticMesh())
		{
			Pack->SetStaticMesh(TipAssets::Mesh(TEXT("pack")));
			Water->SetStaticMesh(TipAssets::Mesh(TEXT("pack_glass")));
			if (UMaterialInterface* M = Water->GetMaterial(0)) { WaterMat = UMaterialInstanceDynamic::Create(M, this); Water->SetMaterial(0, WaterMat); }
		}
		Pack->SetVisibility(bWears);
		Water->SetVisibility(bWears);
	}
	if (WaterMat && bWears) WaterMat->SetVectorParameterValue("Liquid", FLinearColor(Colour.R, Colour.G, Colour.B, Fill));
}

void ATipPenguin::SetTool(const FString& Name)
{
	if (Name == ToolName) return;
	ToolName = Name;
	Tool->Show(Name);
}

// ---------------------------------------------------------------------------------------------------------------- things that happen

void ATipPenguin::Land(float V)
{
	const float K = FMath::Clamp(V / 100.f, 0.f, 16.f);
	SquashK.Kick(1.4f + K * 0.95f);
	HatZK.Kick(20.f + K * 16.f);
	BellyZ.Kick(-20.f - K * 14.f);
	KnockP.Kick(K * 14.f);
	PackP.Kick(K * 16.f);
	TailS.Kick(K * 20.f);
	for (int32 s = 0; s < 2; ++s) { Soft[WL_Lift + s * WingStride].Kick(-40.f - K * 42.f); }
	if (K > 9.f) Clips.Play("land_hard");
	Boredom = 0.f;
}

void ATipPenguin::Hop()
{
	SquashK.Kick(-5.5f);
	HatZK.Kick(-60.f);
	for (int32 s = 0; s < 2; ++s) Soft[WL_Lift + s * WingStride].Kick(500.f);
	Boredom = 0.f;
}

void ATipPenguin::Flop() { SquashK.Kick(5.f); HatZK.Kick(120.f); HatPK.Kick(120.f); BellyZ.Kick(90.f); Boredom = 0.f; }

void ATipPenguin::Recoil(float K)
{
	KnockP.Kick(-70.f * K);
	Soft[WR_Swing].Kick(260.f * K);
	Soft[WR_Elbow].Kick(-160.f * K);
	SquashK.Kick(1.6f * K);
	HatPK.Kick(-90.f * K);
}

void ATipPenguin::Knock(const FVector& Push)
{
	const FVector L = Turn(-BodyYaw).RotateVector(Push);
	KnockP.Kick((float)L.X * 0.9f);
	KnockR.Kick((float)L.Y * 0.9f);
	HatPK.Kick((float)-L.X * 0.8f);
	SquashK.Kick(2.f);
}

void ATipPenguin::Squawk(float K) { Clips.Play("squawk"); SquashK.Kick(-2.6f * K); Boredom = 0.f; }

FVector ATipPenguin::HeadAt() const { return Base->GetComponentTransform().TransformPosition(CS.Num() ? CS[BoneId.Head].GetTranslation() + FVector(0, 0, 12) : FVector(0, 0, 92)); }
FVector ATipPenguin::BeakAt() const { return Base->GetComponentTransform().TransformPosition(CS.Num() ? CS[BoneId.Head].TransformPosition(FVector(33, 0, 4.5)) : FVector(34, 0, 85)); }
FVector ATipPenguin::HandAt(bool bRight) const { return Base->GetComponentTransform().TransformPosition(CS.Num() ? CS[BoneId.Tip[bRight]].GetTranslation() : FVector(0, 0, 50)); }
FVector ATipPenguin::FootAt(bool bRight) const { return Base->GetComponentTransform().TransformPosition(CS.Num() ? CS[BoneId.Foot[bRight]].GetTranslation() : FVector::ZeroVector); }
FVector ATipPenguin::PackAt() const { return Base->GetComponentTransform().TransformPosition(CS.Num() ? CS[BoneId.Pack].GetTranslation() : FVector(-23, 0, 56)); }
FVector ATipPenguin::ToolTip() const { return (ToolAt * Base->GetComponentTransform()).TransformPosition(Tool->Has("muzzle") ? Tool->Socket("muzzle").At : FVector(31, 0, 12)); }

// ---------------------------------------------------------------------------------------------------------------- every frame

void ATipPenguin::Teleport(const FTipBodyIn& In)
{
	bFresh = true;
	Step(In, 0.f);
}

void ATipPenguin::Step(const FTipBodyIn& In, float Dt)
{
	if (!Ready()) return;
	Dt = FMath::Min(Dt, 0.1f);
	if (bFresh)
	{
		bFresh = false;
		VelWas = In.Vel;
		Speed = (float)In.Vel.Size2D();
		BodyYaw = In.Yaw;
		YawS.Snap(BodyYaw);
		LookP.Snap(-In.Pitch);
		LookY.Snap(0.f);
		bWasGround = In.bGround; bWasSlide = In.bSlide; bWasSwim = In.bSwim;
		WSlide = In.bSlide; WSwim = In.bSwim; WHang = In.bHang; WCannon = In.bCannon;
		const FTipPose Rest(FTipRig::Body());
		for (int32 i = 0; i < BodyCount; ++i) Soft[i].Snap(Rest[i]);
		for (int32 s = 0; s < 2; ++s)
		{
			Feet[s] = FFoot();
			Feet[s].At = In.At + Turn(BodyYaw).RotateVector(FVector(0, (s ? 1 : -1) * FootY, 0));
			Feet[s].Yaw = BodyYaw;
		}
		ClothRest = -1.f;
	}
	Sense(In, Dt);
	Move(In, Dt);
	Fidget(In, Dt);
	Clips.Step(Dt, Pose, [this](FName What) { LastCue = What; if (OnCue) OnCue(What, HandAt(true)); });
	WStow = FMath::Clamp(Pose[TipPose::Stow], 0.f, 1.f) * (1.f - WFire);
	Soften(Dt);
	Solve(In, Dt);
	Attach(In);
	Body->Bones = CS;
	Body->Show();
	SetActorScale3D(FVector(Size));

	FlashK = FMath::Max(0.f, FlashK - Dt * 4.f);
	const FVector4f T(Tint.R, Tint.G, Tint.B, In.Wet), S(ScarfColour.R, ScarfColour.G, ScarfColour.B, In.Snow), M(Pose[Pupil], FlashK, Frost, Daylight);
	Body->SetCustomPrimitiveDataVector4(0, FVector4(T));
	Body->SetCustomPrimitiveDataVector4(4, FVector4(S));
	Body->SetCustomPrimitiveDataVector4(8, FVector4(M));
	for (UStaticMeshComponent* C : { Hat.Get(), HatPart.Get(), Pack.Get(), Prop.Get(), BowlGlass.Get(), BowlRing.Get() }) if (C->IsVisible()) C->SetCustomPrimitiveDataVector4(0, FVector4(Frost, Daylight, In.Wet, 0.f));
}

void ATipPenguin::Sense(const FTipBodyIn& In, float Dt)
{
	Clock += Dt;
	const FVector A = Dt > 0.f ? (In.Vel - VelWas) / Dt : FVector::ZeroVector;
	VelWas = In.Vel;
	Accel += (A.GetClampedToMaxSize(5000.0) - Accel) * Follow(9.f, Dt);
	Speed += ((float)In.Vel.Size2D() - Speed) * Follow(18.f, Dt);
	bInterest = In.bInterest;
	Interest = In.Interest;

	const bool bAir = !In.bGround && !In.bSwim && !In.bHang && !In.bCannon;
	AirTime = bAir ? AirTime + Dt : 0.f;
	SlideTime = In.bSlide ? SlideTime + Dt : 0.f;
	auto Go = [Dt](float& X, bool bOn, float Rate) { X += ((bOn ? 1.f : 0.f) - X) * Follow(Rate, Dt); };
	Go(WAir, bAir && !In.bSlide && AirTime > 0.05f, 14.f);
	Go(WSlide, In.bSlide, 11.f);
	Go(WSwim, In.bSwim, 7.f);
	Go(WDive, In.bSwim && In.bDive, 5.f);
	Go(WHang, In.bHang, 12.f);
	Go(WJet, In.bJet, 9.f);
	Go(WCannon, In.bCannon, 12.f);
	Go(WFire, In.bFire && !In.bSlide && !In.bCannon, 13.f);
	Go(WCharge, In.bCharge, 9.f);
	Go(WMenu, In.bMenu && In.bGround && !In.bSlide, 7.f);
	Go(WTalk, In.bTyping && !In.bMenu, 7.f);
	WCold += (In.Cold - WCold) * Follow(2.f, Dt);

	// touching down, taking off
	if (bAir) FallSpeed = FMath::Max(0.f, (float)-In.Vel.Z);
	if (In.bGround && !bWasGround && FallSpeed > 180.f) Land(FallSpeed);
	if (!In.bGround && bWasGround && In.Vel.Z > 300.f) Hop();
	if (In.bSlide && !bWasSlide && In.bGround) Flop();
	if (In.bGround) FallSpeed = 0.f;
	bWasGround = In.bGround || In.bSwim;
	bWasSlide = In.bSlide;
	bWasSwim = In.bSwim;

	// which way the body faces: it follows the feet, the head follows the eyes
	const float MoveYaw = FMath::RadiansToDegrees(FMath::Atan2((float)In.Vel.Y, (float)In.Vel.X));
	float Goal = BodyYaw, Hz = 2.6f;
	if (In.bSlide) { Goal = Speed > 90.f ? MoveYaw : In.Yaw; Hz = 2.8f; }
	else if (In.bSwim) { Goal = Speed > 90.f ? MoveYaw : In.Yaw; Hz = 1.7f; }
	else if (In.bHang || In.bCannon || In.bJet) { Goal = In.Yaw; Hz = 2.2f; }
	else if (bAir) { Goal = In.Vel.Size() > 1300.f ? MoveYaw : In.Yaw; Hz = 1.8f; }
	else if (Speed > 45.f)
	{
		const float D = Tip::Turn(In.Yaw, MoveYaw);
		Goal = FMath::Abs(D) < 100.f ? In.Yaw + FMath::Clamp(D, -60.f, 60.f) * 0.8f : In.Yaw + FRotator::NormalizeAxis(D + 180.f) * 0.8f;
		Hz = 2.8f;
		bTurning = false;
	}
	else
	{
		const float D = FMath::Abs(Tip::Turn(BodyYaw, In.Yaw));
		if (D > (In.bFire ? 16.f : 46.f)) bTurning = true;
		if (D < 3.f) bTurning = false;
		if (bTurning) Goal = In.Yaw;
		Hz = 2.2f;
	}
	BodyYaw = YawS.Step(Goal, Hz, 0.85f, Dt);
	Local = Turn(-BodyYaw).RotateVector(In.Vel) / 100.0;

	const FVector LA = Turn(-BodyYaw).RotateVector(Accel) / 100.0;
	const float OnFeet = (In.bGround && !In.bSlide) ? 1.f : 0.3f;
	LeanP.Step(FMath::Clamp((float)LA.X * 0.55f, -15.f, 15.f) * OnFeet, 2.6f, 0.55f, Dt);
	LeanR.Step(FMath::Clamp((float)LA.Y * 0.60f, -15.f, 15.f) * OnFeet, 2.6f, 0.60f, Dt);
	SloshX.Step(FMath::Clamp((float)-LA.X * 0.05f, -0.6f, 0.6f), 1.6f, 0.12f, Dt);
	SloshY.Step(FMath::Clamp((float)-LA.Y * 0.05f, -0.6f, 0.6f), 1.7f, 0.12f, Dt);
}

/** The pose that follows from what it is doing */
void ATipPenguin::Move(const FTipBodyIn& In, float Dt)
{
	Pose = FTipPose(FTipRig::Body());
	FTipPose& P = Pose;
	const float T = Clock, V = Speed / 100.f;
	const bool bOnFeet = In.bGround && !In.bSlide && !In.bSwim && !In.bHang && !In.bCannon;

	// ---- standing
	const float Breath = Wave(T * 0.27f);
	P[Squash] = -0.013f * Breath;
	P[Belly] = 0.5f * Breath;
	P.Wings(WL_Lift, 21.f + 1.4f * Breath);
	P.Wings(WL_Elbow, 7.f);
	P.Wings(WL_Wrist, 5.f);
	P[RootY] += 1.6f * Wander(T * 0.55f, 1.f);
	P[HipR] += 1.8f * Wander(T * 0.55f, 1.f);
	P[SpineR] -= 1.4f * Wander(T * 0.55f, 0.8f);
	P[SpineY] += 2.f * Wander(T * 0.31f, 4.f);
	P[HeadR] += 2.6f * Wander(T * 0.43f, 7.f);
	P[TailY] = 5.f * Wander(T * 1.4f, 2.f);

	// ---- walking and running: a waddle that turns into a bounding run
	const float Was = WMove;
	WMove += ((bOnFeet ? Smooth(V, 0.2f, 1.0f) : 0.f) - WMove) * Follow(bOnFeet ? 14.f : 9.f, Dt);
	WRun = Smooth(V, 1.4f, 4.4f);
	const float Duty = FMath::Lerp(0.64f, 0.38f, WRun), Mid = FMath::Lerp(0.32f, 0.19f, WRun);
	const float Rate = FMath::Clamp(V * 100.f * Duty / 34.f, 0.9f, 2.1f) + 0.13f * FMath::Max(0.f, V - 2.5f);
	if (Was < 0.02f && WMove >= 0.02f) Phase = Mid;            // always starts on a foot
	if (bOnFeet) Phase = FMath::Frac(Phase + Rate * Dt * (Local.X < -0.3f ? -1.f : 1.f) + 1.f);
	{
		const float M = WMove, R = WRun, On = WaveC(Phase - Mid), Ahead = WaveC(Phase), Twice = WaveC(2.f * (Phase - Mid));
		P[RootZ] += M * FMath::Lerp(1.6f * (0.5f + 0.5f * Twice), 7.f * (0.5f - 0.5f * Twice) - 1.5f, R);
		P[RootY] -= M * On * FMath::Lerp(3.6f, 1.4f, R);
		P[RootR] -= M * On * FMath::Lerp(11.f, 5.5f, R);
		P[HipY] += M * Ahead * FMath::Lerp(9.f, 13.f, R);
		P[SpineY] -= M * Ahead * FMath::Lerp(7.f, 12.f, R);
		P[SpineR] += M * On * FMath::Lerp(4.f, 2.f, R);
		P[RootP] += M * FMath::Lerp(3.f, 15.f, R) * FMath::Clamp((float)Local.X / FMath::Max(0.6f, V), -0.6f, 1.f);
		P[RootR] += M * FMath::Clamp((float)Local.Y * 1.8f, -9.f, 9.f);
		P[Squash] += M * R * (0.055f * Twice - 0.01f);
		P[Belly] += M * R * -1.6f * Twice;
		for (int32 s = 0; s < 2; ++s)
		{
			const int32 W = s * WingStride;
			const float Side = s ? 1.f : -1.f, Free = FMath::Max(0.f, On * Side);
			P[WL_Lift + W] = FMath::Lerp(P[WL_Lift + W], FMath::Lerp(17.f + 13.f * Free, 40.f - 11.f * Twice + 5.f * Free, R), M);
			P[WL_Swing + W] += M * FMath::Lerp(-9.f * Ahead * Side, -27.f - 9.f * Ahead * Side, R);
			P[WL_Twist + W] += M * R * (-14.f - 10.f * Twice);
			P[WL_Wrist + W] += M * FMath::Lerp(-6.f, -10.f, R);
		}
		P[TailY] += M * On * 9.f;
		P[TailP] += M * R * 8.f;
		P[HeadR] += M * On * 2.f;
	}

	// ---- in the air: busy wings that do not help much
	if (WAir > 0.01f)
	{
		const float Vz = (float)In.Vel.Z / 100.f, Rise = Smooth(Vz, 0.f, 7.f), Fall = Smooth(-Vz, 1.f, 9.f), Panic = Smooth(-Vz, 11.f, 19.f), Dart = Smooth((float)In.Vel.Size() / 100.f, 14.f, 21.f) * (1.f - WJet);
		const float K = WAir * (1.f - Dart), Beat = T * FMath::Lerp(6.6f, 8.6f, Fall), F = Wave(Beat);
		P.Wings(WL_Lift, 66.f + 34.f * Fall + F * (30.f - 8.f * Fall) - 14.f * Rise, K);
		P.Wings(WL_Swing, -6.f - 10.f * Fall, K);
		P.Wings(WL_Twist, 16.f * WaveC(Beat), K);
		P.Wings(WL_Wrist, -7.f, K);
		if (Panic > 0.f) for (int32 s = 0; s < 2; ++s) P.To(WL_Lift + s * WingStride, 100.f + 52.f * Wave(T * 5.4f + s * 0.5f), K * Panic);
		P.To(RootP, -7.f * Rise + 9.f * Fall + 14.f * Panic, K);
		P[Squash] -= 0.11f * Rise * K;
		P[SpineP] += (-5.f * Rise + 6.f * Fall) * K;
		P[Plant] *= 1.f - WAir;
		for (int32 s = 0; s < 2; ++s)
		{
			const int32 W = s * FootStride;
			const float Kick = Wave(T * 2.7f + s * 0.5f);
			P[FL_X + W] = FMath::Lerp(P[FL_X + W], Kick * (3.f + 4.f * Fall) + 2.f * Fall, K);
			P[FL_Z + W] = FMath::Lerp(P[FL_Z + W], -3.5f + 2.5f * Fall, K);
			P[FL_P + W] = FMath::Lerp(P[FL_P + W], 44.f * (1.f - Fall) + 6.f - 24.f * Fall + Kick * 12.f, K);
			P[FL_Toes + W] = FMath::Lerp(P[FL_Toes + W], 12.f - 22.f * Fall, K);
		}
		P.Lids(0.8f + 0.25f * Fall, 0.05f, -5.f * Fall, K);
		P.To(Pupil, 0.5f - 0.3f * Fall, K);
		P[TailP] -= 14.f * Fall * K;

		// shot out of a cannon: stiff as a board, head first along the way it flies
		if (Dart > 0.01f)
		{
			const float D = WAir * Dart, Steep = FMath::RadiansToDegrees(FMath::Atan2((float)In.Vel.Z, (float)In.Vel.Size2D()));
			P.To(RootP, 86.f - Steep, D);
			P.Wings(WL_Lift, 15.f + 2.f * Wave(T * 13.f), D);
			P.Wings(WL_Swing, -13.f, D);
			P.Wings(WL_Twist, 0.f, D);
			P[HipY] += D * 5.f * Wave(T * 1.3f);
			P[Squash] = FMath::Lerp(P[Squash], -0.10f, D);
			P.Feet(FL_P, 80.f, D);
			P.Feet(FL_X, 0.f, D);
			P.Feet(FL_Z, -4.f, D);
			P.Lids(0.42f, 0.38f, 8.f, D);
		}
	}

	// ---- hanging from the steam pack
	if (WJet > 0.01f)
	{
		const float K = WJet, F = Wave(T * 13.f) * 0.5f + Wave(T * 17.3f) * 0.5f;
		P.To(RootP, FMath::Clamp((float)Local.X * 2.6f, -16.f, 26.f), K);
		P[RootR] = FMath::Lerp(P[RootR], FMath::Clamp((float)Local.Y * 2.4f, -20.f, 20.f), K);
		P[RootZ] += 0.35f * F * K;
		P[SpineP] += 0.5f * F * K;
		for (int32 s = 0; s < 2; ++s)
		{
			P.To(WL_Lift + s * WingStride, 60.f + 10.f * Wander(T * 3.f, s * 3.f) + (s ? 1.f : -1.f) * (float)Local.Y * -3.f, K);
			P.To(WL_Swing + s * WingStride, 14.f, K);
			P.To(WL_Twist + s * WingStride, 20.f + 3.f * F, K);
			P.To(FL_P + s * FootStride, 40.f + 14.f * Wander(T * 2.f, s * 2.f + 1.f), K);
			P.To(FL_X + s * FootStride, -4.f + 4.f * Wander(T * 1.7f, s * 5.f), K);
			P.To(FL_Z + s * FootStride, -4.f, K);
		}
		P.Lids(0.72f, 0.22f, 6.f, K);
	}

	// ---- on the belly
	if (WSlide > 0.01f)
	{
		const float K = WSlide, Fast = Smooth(V, 2.f, 10.f), Slow = Smooth(V, 1.6f, 0.4f) * (In.bGround ? 1.f : 0.f);
		const FVector LA = Turn(-BodyYaw).RotateVector(Accel) / 100.0;
		Roll += (FMath::Clamp((float)LA.Y * 1.5f, -30.f, 30.f) - Roll) * Follow(8.f, Dt);
		const FVector N = Turn(-BodyYaw).RotateVector(In.GroundUp);
		const float Slope = In.bGround ? FMath::RadiansToDegrees(FMath::Atan2((float)N.X, (float)N.Z)) : FMath::Clamp((float)-In.Vel.Z * 0.045f, -24.f, 34.f);
		Tilt += (Slope - Tilt) * Follow(12.f, Dt);
		const float Rough = Fast * (0.6f * Wave(T * 11.3f) + 0.4f * Wave(T * 17.9f));
		P.To(RootP, 83.f + Tilt - 4.f * Fast, K);
		P.To(RootR, 0.f, K);
		P.To(RootZ, -9.5f + 0.35f * Rough, K);
		P.To(RootY, 0.f, K);
		P.To(RootX, -4.f, K);
		P.To(HipY, -Roll * 0.7f, K);
		P.To(SpineY, -Roll * 0.3f, K);
		// racing: the whole belly takes part in a corner
		SteerK += ((In.bRace ? FMath::Clamp(In.Steer, -1.f, 1.f) : 0.f) - SteerK) * Follow(11.f, Dt);
		EdgeK += ((In.bRace ? FMath::Clamp(In.Edge, 0.f, 1.f) : 0.f) - EdgeK) * Follow(9.f, Dt);
		FlyK += ((In.bRace && !In.bGround ? 1.f : 0.f) - FlyK) * Follow(In.bGround ? 18.f : 9.f, Dt);
		BeansK += ((In.bRace && In.bBeans ? 1.f : 0.f) - BeansK) * Follow(In.bBeans ? 16.f : 6.f, Dt);
		P.To(HipR, -SteerK * (5.f + 13.f * EdgeK), K);
		P.To(SpineR, FMath::Clamp(Roll * 0.35f, -9.f, 9.f) + SteerK * (4.f + 7.f * EdgeK), K);
		P.To(SpineP, -13.f, K);
		P[Plant] *= 1.f - K;
		for (int32 s = 0; s < 2; ++s)
		{
			const int32 W = s * WingStride, G = s * FootStride;
			const float Side = s ? 1.f : -1.f, Row = Wave(T * 1.7f + s * 0.5f);
			// the flipper on the inside feels for the ice, the one outside keeps the balance; in the air both are wings, and with beans both lie tight
			const float Inside = FMath::Max(0.f, SteerK * Side), Outside = FMath::Max(0.f, -SteerK * Side), Flap = Wave(T * 5.3f);
			float Lift = FMath::Lerp(46.f + 30.f * Slow * FMath::Max(0.f, Row), 25.f, Fast) + FMath::Max(0.f, Roll * Side) * 0.9f, Sweep = 0.f, Swing = FMath::Lerp(-9.f, -15.f, Fast) + 16.f * Slow * WaveC(T * 1.7f + s * 0.5f), Twist = -12.f;
			Lift = FMath::Lerp(Lift, 7.f, BeansK * (1.f - 0.7f * FMath::Abs(SteerK)));
			Lift = FMath::Lerp(Lift, 82.f, Inside * (0.60f + 0.40f * EdgeK));
			Lift = FMath::Lerp(Lift, 74.f, Outside * (0.15f + 0.85f * EdgeK));
			Sweep += (10.f + 14.f * EdgeK) * Inside - (8.f + 40.f * EdgeK) * Outside;
			Lift = FMath::Lerp(Lift, 80.f - 18.f * BeansK, FlyK);
			Sweep = FMath::Lerp(Sweep, Sweep * 0.5f - 10.f + 13.f * Flap, FlyK);
			Swing = FMath::Lerp(Swing, -6.f, FMath::Max(FlyK, Inside));
			Twist = FMath::Lerp(Twist, 6.f, FlyK);
			P.To(WL_Lift + W, Lift + Rough * 1.5f, K);
			P.To(WL_Swing + W, Swing, K);
			P.To(WL_Sweep + W, Sweep, K);
			P.To(WL_Twist + W, Twist, K);
			P.To(FL_P + G, 72.f + 16.f * Slow * Row, K);
			P.To(FL_X + G, -5.f + 5.f * Slow * Row - 2.f * Fast, K);
			P.To(FL_Z + G, -5.f, K);
			P.To(FL_Yaw + G, Side * (8.f + 14.f * FlyK) - SteerK * (6.f + 20.f * EdgeK), K);
			P.To(FL_Toes + G, 8.f + 16.f * FlyK, K);
		}
		P[TailP] = FMath::Lerp(P[TailP], -10.f - 6.f * Fast, K);
		P.Lids(0.72f, 0.24f + 0.14f * Fast, 0.f, K);
		P[Belly] += K * 1.2f * Rough;
	}

	// ---- in the water: treading, then flying under water
	if (WSwim > 0.01f)
	{
		const float K = WSwim, V3 = (float)In.Vel.Size() / 100.f, Go = Smooth(V3, 0.5f, 2.6f);
		const float Climb = FMath::RadiansToDegrees(FMath::Atan2((float)In.Vel.Z, FMath::Max(60.f, (float)In.Vel.Size2D())));
		SwimPitch += (Climb * Go - SwimPitch) * Follow(6.f, Dt);
		const FVector LA = Turn(-BodyYaw).RotateVector(Accel) / 100.0;
		SwimRoll += (FMath::Clamp((float)LA.Y * 2.6f, -45.f, 45.f) - SwimRoll) * Follow(4.f, Dt);
		Tilt += Dt * FMath::Lerp(0.8f, 1.05f + 0.16f * V3, Go);        // strokes
		const float S = Wave(Tilt), C = WaveC(Tilt);
		P.To(RootP, FMath::Lerp(16.f, 84.f - SwimPitch, Go) + (3.f + 4.f * WDive) * C * Go, K);
		P.To(RootR, 0.f, K);
		P.To(RootZ, FMath::Lerp(-6.f + 1.5f * Wave(T * 0.5f), FMath::Lerp(-9.f, 0.f, WDive), Go) + 2.2f * S * Go, K);
		P.To(RootY, 0.f, K);
		P.To(RootX, -14.f * Go, K);
		P.To(HipY, -SwimRoll * Go, K);
		P.To(SpineY, 0.f, K);
		P.To(SpineP, -7.f - 6.f * C * Go, K);
		P[Plant] *= 1.f - K;
		for (int32 s = 0; s < 2; ++s)
		{
			const int32 W = s * WingStride, G = s * FootStride;
			// treading: small eights beside the body; swimming: big slow wing beats, leading edge down on the way down
			P.To(WL_Lift + W, FMath::Lerp(52.f + 13.f * S, 68.f + 31.f * S, Go), K);
			P.To(WL_Swing + W, FMath::Lerp(16.f + 14.f * C, -4.f + 13.f * C, Go), K);
			P.To(WL_Sweep + W, 0.f, K);
			P.To(WL_Twist + W, FMath::Lerp(28.f * C, 26.f * C, Go), K);
			P.To(WL_Wrist + W, 0.f, K);
			const float Pad = Wave(Tilt * 1.5f + s * 0.5f);
			P.To(FL_P + G, FMath::Lerp(30.f + 30.f * Pad, 76.f + 9.f * Pad, Go), K);
			P.To(FL_X + G, FMath::Lerp(8.f * Pad, -4.f + 3.f * Pad, Go), K);
			P.To(FL_Z + G, FMath::Lerp(-2.f, -5.f, Go), K);
			P.To(FL_Toes + G, 10.f * Pad, K);
		}
		P[TailP] = FMath::Lerp(P[TailP], 12.f * C * Go, K);
		P[TailY] = FMath::Lerp(P[TailY], SwimRoll * 0.4f, K);
		P.Lids(0.74f, 0.12f, 0.f, K);
	}

	// ---- pulled along by the hook
	if (WHang > 0.01f)
	{
		const float K = WHang;
		const FVector To = Turn(-BodyYaw).RotateVector(In.Rope - (In.At + FVector(0, 0, 70)));
		const float Steep = FMath::RadiansToDegrees(FMath::Atan2((float)To.Z, FMath::Max(1.f, (float)To.Size2D()))), Pull = Smooth((float)In.Vel.Size() / 100.f, 2.f, 14.f);
		P.To(RootP, FMath::Clamp(72.f - Steep, -10.f, 72.f) * (0.35f + 0.5f * Pull), K);
		P.To(RootZ, 2.f, K);
		P.To(WR_Lift, 6.f, K);
		P.To(WR_Swing, 104.f + FMath::Clamp(Steep, 0.f, 80.f) * 0.55f, K);
		P.To(WR_Sweep, 0.f, K);
		P.To(WL_Lift, 38.f + 16.f * Wave(T * 3.1f) * (1.f - Pull), K);
		P.To(WL_Swing, -30.f * Pull, K);
		P[Plant] *= 1.f - K;
		for (int32 s = 0; s < 2; ++s)
		{
			const float Kick = Wave(T * 2.3f + s * 0.5f);
			P.To(FL_P + s * FootStride, 52.f + 18.f * Kick, K);
			P.To(FL_X + s * FootStride, -6.f + 6.f * Kick, K);
			P.To(FL_Z + s * FootStride, -4.f, K);
		}
		P.To(SpineP, -10.f, K);
		P[Squash] = FMath::Lerp(P[Squash], -0.10f - 0.06f * Pull, K);
		P.Lids(0.85f, 0.10f, 4.f, K);
	}

	// ---- in the barrel of the cannon: arms in, hope for the best
	if (WCannon > 0.01f)
	{
		const float K = WCannon;
		P.To(RootP, 90.f - FMath::Clamp(In.Pitch, 0.f, 88.f), K);
		P.Wings(WL_Lift, 6.f, K);
		P.Feet(FL_P, 74.f, K);
		P[Plant] *= 1.f - K;
		P.Lids(0.95f, 0.02f, -8.f, K);
		P.To(Pupil, 0.2f, K);
	}

	// ---- at work: the right flipper aims, the left one steadies
	if (WFire > 0.01f || !ToolName.IsEmpty())
	{
		const float Busy = 1.f - FMath::Max3(WSlide, WSwim, FMath::Max3(WHang, WCannon, WMenu));
		// carried
		const float C = ToolName.IsEmpty() ? 0.f : Busy * (1.f - WAir * 0.7f) * (1.f - WStow);
		WCarry = C;
		P.To(WR_Lift, 12.f + 6.f * WMove, C);
		P.To(WR_Swing, 34.f - 14.f * WMove * WRun + 5.f * WMove * WaveC(Phase), C);
		P.To(WR_Elbow, 12.f, C);
		P.To(WR_Twist, 0.f, C);
		P.To(WR_Wrist, 4.f, C);
		// firing
		const float K = WFire * (1.f - WHang) * (1.f - WCannon), Buzz = Wave(T * 21.f) * 0.6f + Wave(T * 33.7f) * 0.4f;
		P.To(WR_Lift, -5.f, K);
		P.To(WR_Swing, FMath::Clamp(80.f + In.Pitch * 0.92f, 4.f, 168.f) + 0.6f * Buzz, K);
		P.To(WR_Sweep, 0.f, K);
		P.To(WR_Elbow, 0.f, K);
		P.To(WR_Wrist, 2.f, K);
		P.To(WR_Twist, 0.f, K);
		P.To(WL_Lift, -8.f, K * 0.9f);
		P.To(WL_Swing, FMath::Clamp(62.f + In.Pitch * 0.85f, 0.f, 150.f) + 0.6f * Buzz, K * 0.9f);
		P.To(WL_Elbow, 26.f, K * 0.9f);
		P.To(WL_Sweep, 0.f, K * 0.9f);
		P.To(WL_Twist, 0.f, K * 0.9f);
		P[RootP] += K * (5.f - 0.10f * In.Pitch) * (1.f - WSwim);
		P[SpineP] += K * (-In.Pitch * 0.16f + 0.35f * Buzz);
		P[RootZ] -= K * 1.6f * (1.f - WSwim);
		P[HeadP] += K * 4.f;
		P.Lids(0.60f, 0.26f, 9.f, K * 0.8f);
	}

	// ---- winding up for a big push
	if (WCharge > 0.01f)
	{
		const float K = WCharge, Shiver = Wave(T * 19.f) * 0.6f + Wave(T * 27.f) * 0.4f;
		P[RootZ] -= 5.f * K * P[Plant];
		P[Squash] += 0.13f * K;
		P[RootP] += 9.f * K * P[Plant];
		P[SpineR] += 0.9f * Shiver * K;
		P.To(WL_Swing, -42.f, K * 0.8f);
		P.To(WL_Lift, 34.f, K * 0.8f);
		P.Lids(0.46f, 0.40f, 15.f, K);
	}

	// ---- cold
	if (WCold > 0.02f)
	{
		const float K = WCold * (1.f - WMove) * P[Plant], S = Wave(T * 10.5f) * (0.6f + 0.4f * Wander(T * 1.3f, 3.f));
		P[SpineR] += 1.5f * S * K;
		P[HeadY] += 1.3f * Wave(T * 10.5f + 0.2f) * K;
		P.Wings(WL_Lift, 5.f, K * 0.8f);
		P[Jaw] += 2.6f * FMath::Max(0.f, Wave(T * 12.f)) * K;
		P[NeckL] -= 2.2f * K;
		P.Lids(0.6f, 0.2f, -6.f, K * 0.7f);
	}

	// hands busy with paper or the radio
	const bool bMenu = WMenu > 0.5f, bTalk = WTalk > 0.5f && In.bGround && !In.bSlide;
	if (bMenu != Clips.IsPlaying("clipboard")) { if (bMenu) Clips.Play("clipboard"); else Clips.Stop("clipboard"); }
	if (bTalk != Clips.IsPlaying("talk")) { if (bTalk) Clips.Play("talk"); else Clips.Stop("talk"); }
}

/** Nobody stands still for long */
void ATipPenguin::Fidget(const FTipBodyIn& In, float Dt)
{
	const bool bIdle = In.bGround && !In.bSlide && Speed < 25.f && !In.bFire && !In.bMenu && !In.bTyping && !In.bCharge && !bStill && Frost < 0.5f;
	Boredom = bIdle ? Boredom + Dt : 0.f;
	if (!bIdle)
	{
		NextFidget = Tip::Rnd(5.f, 11.f);
		if (!bStill) Clips.StopLayer("fidget");
		return;
	}
	if (Boredom < NextFidget) return;
	static const FName Small[] = { "fid_look", "fid_shake", "fid_tail", "fid_stretch", "fid_preen", "fid_rock", "fid_hat", "fid_scratch" };
	static const FName Late[] = { "fid_yawn", "fid_doze", "fid_whistle" };
	NextFidget = Boredom + Tip::Rnd(6.f, 14.f);
	if (Clips.LayerWeight("body") > 0.f || Clips.LayerWeight("upper") > 0.f) return;
	Clips.Play(Boredom > 40.f && FMath::FRand() < 0.5f ? Late[FMath::RandHelper(UE_ARRAY_COUNT(Late))] : Small[FMath::RandHelper(UE_ARRAY_COUNT(Small))]);
}

/** Everything soft follows late, swings over and settles */
void ATipPenguin::Soften(float Dt)
{
	struct FHow { int32 Id; float Hz, Damp; };
	static const FHow How[] = {
		{ WL_Lift, 5.2f, 0.55f }, { WL_Swing, 4.8f, 0.58f }, { WL_Sweep, 4.8f, 0.60f }, { WL_Twist, 5.0f, 0.60f }, { WL_Elbow, 4.4f, 0.46f }, { WL_Wrist, 3.8f, 0.38f }, { WL_Tip, 3.3f, 0.30f },
		{ WR_Lift, 5.2f, 0.55f }, { WR_Swing, 4.8f, 0.58f }, { WR_Sweep, 4.8f, 0.60f }, { WR_Twist, 5.0f, 0.60f }, { WR_Elbow, 4.4f, 0.46f }, { WR_Wrist, 3.8f, 0.38f }, { WR_Tip, 3.3f, 0.30f },
		{ RootP, 3.6f, 0.70f }, { SpineP, 4.6f, 0.60f }, { HeadP, 6.0f, 0.60f }, { HeadY, 6.0f, 0.66f }, { HeadR, 5.0f, 0.55f }, { NeckP, 5.5f, 0.62f }, { NeckL, 4.5f, 0.5f },
		{ TailP, 3.4f, 0.28f }, { TailY, 3.4f, 0.26f }, { TipPose::Belly, 2.9f, 0.22f }, { Jaw, 9.f, 0.7f } };
	const float LiftL = Soft[WL_Lift].V, LiftR = Soft[WR_Lift].V;
	// feathers trail behind the arm that swings them
	Pose[WL_Wrist] += FMath::Clamp(LiftL * 0.012f, -22.f, 22.f);
	Pose[WL_Tip] += FMath::Clamp(LiftL * 0.022f, -34.f, 34.f);
	Pose[WR_Wrist] += FMath::Clamp(LiftR * 0.012f, -22.f, 22.f);
	Pose[WR_Tip] += FMath::Clamp(LiftR * 0.022f, -34.f, 34.f);
	for (const FHow& H : How) Pose[H.Id] = Soft[H.Id].Step(Pose[H.Id], H.Hz, H.Damp, Dt);

	Pose[TipPose::Squash] += FMath::Clamp(SquashK.Step(0.f, 3.1f, 0.30f, Dt), -0.34f, 0.46f);
	Pose[RootP] += KnockP.Step(0.f, 2.8f, 0.34f, Dt);
	Pose[RootR] += KnockR.Step(0.f, 2.8f, 0.34f, Dt);
	const FVector LA = Turn(-BodyYaw).RotateVector(Accel);
	Pose[TipPose::HatZ] += FMath::Max(0.f, HatZK.Step(0.f, 4.f, 0.35f, Dt));
	Pose[TipPose::HatP] += HatPK.Step(FMath::Clamp((float)-LA.X * 0.004f, -9.f, 9.f), 3.8f, 0.3f, Dt);
	Pose[TipPose::HatR] += HatRK.Step(FMath::Clamp((float)-LA.Y * 0.004f, -9.f, 9.f), 3.8f, 0.3f, Dt);
	BellyZ.Step(FMath::Clamp((float)-LA.Z * 0.0016f, -3.f, 3.f), 2.7f, 0.20f, Dt);
	BellyX.Step(FMath::Clamp((float)-LA.X * 0.0012f, -2.f, 2.f), 2.7f, 0.22f, Dt);
	PackP.Step(FMath::Clamp((float)LA.X * 0.0035f, -7.f, 7.f), 3.1f, 0.24f, Dt);
	PackR.Step(FMath::Clamp((float)LA.Y * 0.0035f, -7.f, 7.f), 3.1f, 0.24f, Dt);
	Pose[TailY] += TailS.Step(0.f, 3.3f, 0.18f, Dt);
}

// ---------------------------------------------------------------------------------------------------------------- pose -> bones

void ATipPenguin::Put(int32 i, const FQuat& Rot, const FVector& Offset, const FVector& Scale)
{
	const int32 U = Up[i];
	const FVector At = U >= 0 ? CS[U].GetTranslation() + CS[U].GetRotation().RotateVector(CS[U].GetScale3D() * (Ref[i] - Ref[U]) + Offset) : Ref[i] + Offset;
	CS[i] = FTransform(Rot, At, Scale);
}

void ATipPenguin::Solve(const FTipBodyIn& In, float Dt)
{
	const FTipPose& P = Pose;
	SetActorLocationAndRotation(In.At, FRotator(0, BodyYaw, 0));

	const float Sq = FMath::Clamp(P[TipPose::Squash], -0.45f, 0.55f), Sz = 1.f - 0.44f * Sq, Sr = 1.f / FMath::Sqrt(Sz);
	const FVector Fat(Sr, Sr, Sz), Half(FMath::Lerp(1.f, Sr, 0.35f), FMath::Lerp(1.f, Sr, 0.35f), FMath::Lerp(1.f, Sz, 0.35f));
	CS[BoneId.Root] = FTransform::Identity;

	// the ground under both feet pulls the hips down to the lower one
	float Low = 0.f;
	if (Ground && P[Plant] > 0.5f && In.bGround && Dt > 0.f)
		for (int32 s = 0; s < 2; ++s) Low = FMath::Min(Low, (float)(Feet[s].At.Z - In.At.Z));
	Bob.Step(FMath::Clamp(Low, -14.f, 0.f) * 0.75f, 5.f, 0.9f, Dt);

	const FQuat Hips = Bend(P[RootP] + LeanP.X, P[RootYaw], P[RootR] + LeanR.X) * Bend(P[HipP], P[HipY], P[HipR]);
	const FVector HipOff(P[RootX], P[TipPose::RootY], P[RootZ] + Bob.X * P[Plant] - Sq * 15.f * P[Plant]);
	Put(BoneId.Hips, Hips, HipOff, Fat);
	const FQuat Third = Bend(P[SpineP] * 0.5f, P[SpineY] * 0.5f, P[SpineR] * 0.5f);
	Put(BoneId.Spine, Hips * Third, FVector::ZeroVector, Fat);
	const FQuat Chest = Hips * Third * Third;
	Put(BoneId.Chest, Chest, FVector::ZeroVector, Fat);
	Put(BoneId.Belly, Hips, FVector(P[TipPose::Belly] + BellyX.X, 0, BellyZ.X), Fat * FVector(1.f + P[TipPose::Belly] * 0.010f, 1.f, 1.f));

	// ---- the head is held steady while the body moves underneath it: that is what birds do
	const float Rel = FMath::Clamp(Tip::Turn(BodyYaw, In.Yaw), -115.f, 115.f);
	float GoalY = Rel, GoalP = -In.Pitch;
	if (bInterest)
	{
		const FVector D = Turn(-BodyYaw).RotateVector(Interest - (In.At + FVector(0, 0, 95)));
		const float Y = FMath::RadiansToDegrees(FMath::Atan2((float)D.Y, (float)D.X)), Q = -FMath::RadiansToDegrees(FMath::Atan2((float)D.Z, (float)D.Size2D()));
		if (FMath::Abs(Y) < 100.f) { GoalY = FMath::Lerp(GoalY, Y, 0.75f); GoalP = FMath::Lerp(GoalP, Q, 0.75f); }
	}
	const float WasY = LookY.X;
	LookY.Step(GoalY, 3.4f, 0.78f, Dt);
	LookP.Step(FMath::Clamp(GoalP, -62.f, 58.f), 3.6f, 0.80f, Dt);
	const FQuat Want = Turn(LookY.X) * Nod(LookP.X);
	FQuat Away = Chest.Inverse() * Want;
	Away.EnforceShortestArcWith(FQuat::Identity);
	FVector Axis;
	double Angle;
	Away.ToAxisAndAngle(Axis, Angle);
	const double Far = FMath::DegreesToRadians(108.0);
	Angle = Far * FMath::Tanh(Angle / Far) * P[LookK] * 0.97;
	Away = FQuat(Axis, Angle);
	const FQuat NeckQ = Bend(P[NeckP], P[NeckY], P[NeckR]);
	const FQuat Neck = Chest * FQuat::Slerp(FQuat::Identity, Away, 0.45) * FQuat::Slerp(FQuat::Identity, NeckQ, 0.6);
	const FQuat Head = Chest * Away * NeckQ * Bend(P[HeadP], P[HeadY], P[HeadR]);
	Put(BoneId.Neck, Neck, FVector(0, 0, P[NeckL] * 0.45f), Half);
	Put(BoneId.Head, Head, FVector(0, 0, P[NeckL] * 0.55f));
	Put(BoneId.Jaw, Head * Nod(FMath::Max(0.f, P[Jaw])));

	// ---- eyes: quick, ahead of the head, with blinks
	const float Swing = FMath::Abs(LookY.X - WasY) / FMath::Max(Dt, 1e-3f);
	if (!bStill)
	{
		BlinkIn -= Dt * (Swing > 160.f ? 7.f : 1.f);
		if (BlinkIn < 0.f && BlinkT < 0.f) { BlinkT = 0.f; BlinkIn = FMath::FRand() < 0.15f ? 0.22f : Tip::Rnd(1.8f, 5.6f); }
		GlanceIn -= Dt;
		if (GlanceIn < 0.f) { GlanceIn = Tip::Rnd(0.5f, 2.6f); const bool bAhead = FMath::FRand() < 0.45f; GlanceY = bAhead ? 0.f : Tip::Rnd(-11.f, 11.f); GlanceP = bAhead ? 0.f : Tip::Rnd(-6.f, 6.f); }
	}
	float Shut = 0.f;
	if (BlinkT >= 0.f) { BlinkT += Dt; Shut = BlinkT < 0.06f ? BlinkT / 0.06f : FMath::Max(0.f, 1.f - (BlinkT - 0.08f) / 0.10f); if (BlinkT > 0.2f) BlinkT = -1.f; }
	const float LeadY = FMath::Clamp((GoalY - LookY.X) * 0.8f + GlanceY * (1.f - WMove * 0.6f) + P[EyeY], -19.f, 19.f), LeadP = FMath::Clamp((GoalP - LookP.X) * 0.8f + GlanceP + P[EyeP], -15.f, 15.f);
	for (int32 s = 0; s < 2; ++s)
	{
		const float Side = s ? 1.f : -1.f;
		const FVector N(EyeN.X, EyeN.Y * Side, EyeN.Z), K = FVector::UpVector.Cross(N).GetSafeNormal();
		Put(BoneId.Eye[s], Head * Bend(LeadP, LeadY, 0.f));
		const float Open = FMath::Clamp(P[LidL + s] + LeadP * -0.012f, 0.f, 1.15f) * (1.f - Shut), Raise = FMath::Lerp(FMath::Clamp(P[LowL + s], 0.f, 1.35f), 0.45f, Shut);
		const FQuat Tilted(N, FMath::DegreesToRadians((P[TiltL + s] - 7.f) * Side));
		Put(BoneId.LidU[s], Head * Tilted * FQuat(K, FMath::DegreesToRadians(-80.f * Open + 12.f * (1.f - Open))));
		Put(BoneId.LidD[s], Head * Tilted.Inverse() * FQuat(K, FMath::DegreesToRadians(66.f * (1.f - Raise) - 4.f * Raise)));
	}

	// ---- wings
	for (int32 s = 0; s < 2; ++s)
	{
		const int32 W = s * WingStride;
		const float Side = s ? 1.f : -1.f;
		const FVector Along(ArmDir.X, ArmDir.Y * Side, ArmDir.Z);
		// a hanging wing lies on the belly, not in it
		const float ArmSwing = P[WL_Swing + W], Clear = 27.f * (1.f - Smooth(FMath::Abs(ArmSwing + 6.f), 26.f, 62.f)), Over = P[WL_Lift + W] - Clear, ArmLift = Clear + (Over > 0.f ? Over : Over * 0.12f);
		const FQuat Arm = Chest * Turn(-Side * P[WL_Sweep + W]) * Nod(-ArmSwing) * FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Side * (ArmLift - ArmDown))) * FQuat(Along, FMath::DegreesToRadians(-Side * P[WL_Twist + W]));
		auto Curl = [Side](float D) { return FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-Side * D)); };
		const FQuat Fore = Arm * Curl(P[WL_Elbow + W]), Hand = Fore * Curl(P[WL_Wrist + W]);
		Put(BoneId.Arm[s], Arm);
		Put(BoneId.Fore[s], Fore);
		Put(BoneId.Hand[s], Hand);
		Put(BoneId.Tip[s], Hand * Curl(P[WL_Tip + W]));
	}

	Put(BoneId.Tail, Hips * Bend(P[TailP], P[TailY], 0.f));
	Put(BoneId.Hat, Head * Bend(P[TipPose::HatP], 0.f, P[TipPose::HatR]), FVector(0, 0, P[TipPose::HatZ]));
	Put(BoneId.Pack, Chest * Bend(PackP.X, 0.f, PackR.X));
	PlaceFeet(In, Dt, CS[BoneId.Hips]);
	Drape(Dt);
}

void ATipPenguin::PlaceFeet(const FTipBodyIn& In, float Dt, const FTransform& Hips)
{
	const FTipPose& P = Pose;
	const FQuat Yaw = Turn(BodyYaw);
	const float V = Speed / 100.f, Duty = FMath::Lerp(0.64f, 0.38f, WRun), Rate = FMath::Clamp(V * 100.f * Duty / 34.f, 0.9f, 2.1f) + 0.13f * FMath::Max(0.f, V - 2.5f);
	const float Stride = FMath::Min(V * 100.f * Duty / Rate, FMath::Lerp(33.f, 38.f, WRun)), Lift = FMath::Lerp(5.f, 11.f, WRun);
	const FVector Dir = FVector(Local.X, Local.Y, 0).GetSafeNormal() * (Local.X < -0.3f ? -1.f : 1.f);
	const float Sq = P[TipPose::Squash];

	for (int32 s = 0; s < 2; ++s)
	{
		FFoot& F = Feet[s];
		const int32 W = s * FootStride;
		const float Side = s ? 1.f : -1.f;
		// ---- where the walk puts it
		const float Q = FMath::Frac(Phase + (s ? 0.5f : 0.f));
		float Along, Raise = 0.f, Heel;
		const bool bStand = Q < Duty;
		if (bStand) { const float U = Q / Duty; Along = FMath::Lerp(0.5f, -0.5f, U) * Stride; Heel = U > 0.62f ? FMath::Square((U - 0.62f) / 0.38f) * 34.f : U < 0.16f ? -15.f * (1.f - U / 0.16f) : 0.f; }
		else { const float U = (Q - Duty) / (1.f - Duty); Along = FMath::Lerp(-0.5f, 0.5f, U * U * (3.f - 2.f * U)) * Stride; Raise = Lift * FMath::Sin(UE_PI * FMath::Pow(U, 0.8f)); Heel = FMath::Lerp(40.f, -18.f, U * U * (3.f - 2.f * U)); }
		const float Wide = FootY - 2.2f * WMove * (1.f - WRun);
		const FVector Ideal = In.At + Yaw.RotateVector(FVector(P[FL_X + W], Side * (FootY + P[FL_Y + W]), 0));
		const FVector Walk = In.At + Yaw.RotateVector(Dir * Along + FVector(P[FL_X + W], Side * Wide, 0));

		// ---- standing: it stays where it is until it is too far off, then takes a small step
		FVector Pos = F.At;
		float Air = 0.f, FootYaw = F.Yaw, Pitch = 0.f;
		const FFoot& Other = Feet[1 - s];
		if (Dt <= 0.f) { Pos = F.At = Ideal; F.Yaw = FootYaw = BodyYaw; F.T = -1.f; }
		else if (WMove < 0.5f && P[Plant] > 0.5f)
		{
			if (F.T < 0.f && Other.T < 0.f && (FVector::Dist2D(F.At, Ideal) > 5.5 || FMath::Abs(Tip::Turn(F.Yaw, BodyYaw)) > 17.f || F.Pitch > 5.f))
			{
				F.T = 0.f;
				F.From = F.At;
				F.FromYaw = F.Yaw;
				KnockR.Kick(-Side * 26.f);
				SquashK.Kick(0.5f);
			}
			if (F.T >= 0.f)
			{
				F.T += Dt / 0.19f;
				const float U = FMath::Min(F.T, 1.f), E = U * U * (3.f - 2.f * U);
				Pos = FMath::Lerp(F.From, Ideal, E);
				FootYaw = F.FromYaw + Tip::Turn(F.FromYaw, BodyYaw) * E;
				Air = 4.6f * FMath::Sin(UE_PI * U);
				Pitch = 14.f * FMath::Sin(UE_TWO_PI * U);
				if (F.T >= 1.f) { F.T = -1.f; if (OnCue) OnCue("step", Pos); }
			}
		}
		if (WMove > 0.01f)
		{
			const float K = Smooth(WMove, 0.f, 0.55f);
			Pos = FMath::Lerp(Pos, Walk, K);
			Air = FMath::Lerp(Air, Raise, K);
			Pitch = FMath::Lerp(Pitch, Heel, K);
			FootYaw += Tip::Turn(FootYaw, BodyYaw + Side * 5.f) * K;
			if (K > 0.5f)
			{
				F.T = -1.f;
				if (bStand && !F.bDown && OnCue) OnCue("step", Pos);
				F.bDown = bStand;
			}
		}
		F.At.X = Pos.X;
		F.At.Y = Pos.Y;
		F.Yaw = FootYaw;
		F.Pitch = Air;

		// ---- the ground right there
		FVector Hit = Pos, N = In.bGround ? In.GroundUp : FVector::UpVector;
		if (P[Plant] > 0.3f && In.bGround)
		{
			FVector H, M;
			if (Ground && Ground(FVector(Pos.X, Pos.Y, In.At.Z + 24.0), H, M) && FMath::Abs(H.Z - In.At.Z) < 30.0) { Hit = H; N = M; }
			else Hit.Z = In.At.Z;
		}
		else Hit.Z = In.At.Z;
		F.At.Z += (Hit.Z - F.At.Z) * (Dt > 0.f ? Follow(26.f, Dt) : 1.f);
		F.Up = (F.Up + (N - F.Up) * (Dt > 0.f ? Follow(18.f, Dt) : 1.f)).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);

		// ---- standing on the ground, in the component's space
		const FVector UpC = Yaw.Inverse().RotateVector(F.Up);
		FQuat OnSlope = FQuat::FindBetweenNormals(FVector::UpVector, UpC);
		if (OnSlope.GetAngle() > FMath::DegreesToRadians(38.0)) OnSlope = FQuat(OnSlope.GetRotationAxis(), FMath::DegreesToRadians(38.0));
		const float Flat = Pitch + P[FL_P + W];
		FVector GAt = Yaw.Inverse().RotateVector(FVector(F.At.X, F.At.Y, F.At.Z) - In.At) + OnSlope.RotateVector(FVector(0, 0, AnkleZ)) + FVector(0, 0, Air + P[FL_Z + W]);
		if (Flat > 0.f) { const float A = FMath::DegreesToRadians(FMath::Min(Flat, 60.f)); GAt += FVector(7.5f * (1.f - FMath::Cos(A)), 0, 7.5f * FMath::Sin(A)); }   // rolls over the ball of the foot
		const FQuat GQ = OnSlope * Turn(Tip::Turn(BodyYaw, F.Yaw) + Side * P[FL_Yaw + W]) * Nod(Flat);

		// ---- dangling from the body
		const FQuat HQ = Hips.GetRotation() * Bend(P[FL_P + W], Side * P[FL_Yaw + W], 0.f);
		const FVector HAt = Hips.GetTranslation() + Hips.GetRotation().RotateVector(FVector(P[FL_X + W], Side * (FootY + P[FL_Y + W]), AnkleZ - HipZ + 1.5f + P[FL_Z + W] + Sq * 10.f));

		const float K = FMath::Clamp(P[Plant], 0.f, 1.f);
		FVector At = FMath::Lerp(HAt, GAt, K);
		const FQuat Rot = FQuat::Slerp(HQ, GQ, K);

		// the leg reaches for it, within reason
		const FVector Top = Hips.GetTranslation() + Hips.GetRotation().RotateVector(Hips.GetScale3D() * FVector(0, Side * FootY, LegTop - HipZ));
		FVector D = At - Top;
		const double Len = D.Size(), Rest = LegTop - AnkleZ;
		if (Len > Rest * 1.75) { D *= Rest * 1.75 / Len; At = Top + D; }
		const FQuat LegQ = FQuat::FindBetweenVectors(Hips.GetRotation().RotateVector(FVector(0, 0, -1)), D.IsNearlyZero() ? FVector(0, 0, -1) : D) * Hips.GetRotation();
		CS[BoneId.Leg[s]] = FTransform(LegQ, Top, FVector(1, 1, FMath::Clamp(D.Size() / Rest, 0.4, 1.8)));
		CS[BoneId.Foot[s]] = FTransform(Rot, At, FVector::OneVector);
		const float Toe = P[FL_Toes + W] - (Flat > 0.f ? Flat * 0.85f * K : 0.f);
		CS[BoneId.Toes[s]] = FTransform(Rot * Nod(Toe), At + Rot.RotateVector(Ref[BoneId.Toes[s]] - Ref[BoneId.Foot[s]]), FVector::OneVector);
	}
}

/** The two ends of the scarf: points on strings, in the world, so they lag, stream and settle by themselves */
void ATipPenguin::Drape(float Dt)
{
	const FTransform World = Base->GetComponentTransform();
	const FTransform& Chest = CS[BoneId.Chest];
	const FTransform& Neck = CS[BoneId.Neck];
	const double S = World.GetScale3D().X;
	/** How far a place in the penguin's own space is from its feathers, wherever the body is bent, squashed or blown up at the moment */
	const auto Feathers = [this](const FVector& P, FVector& Out)
	{
		const auto Back = [this, &P](int32 Bone) { return CS[Bone].InverseTransformPosition(P) + Ref[Bone]; };
		const auto Part = [](double V, double At, double W) { const double T = FMath::Clamp((V - At + W) / (2.0 * W), 0.0, 1.0); return T * T * (3.0 - 2.0 * T); };
		// the same weights as the skin has there
		const FVector Q = Back(BoneId.Chest);
		const double Ch = Part(Q.Z, 56.5, 9.0), Sp = Part(Q.Z, 42.0, 10.0) * (1.0 - Ch), Hi = FMath::Max(0.0, 1.0 - Ch - Sp);
		FVector R = Q * Ch;
		if (Sp > 0.0) R += Back(BoneId.Spine) * Sp;
		if (Hi > 0.0) R += Back(BoneId.Hips) * Hi;
		const double Be = R.X > 0.0 ? 0.75 * FMath::Exp(-((R - FVector(20, 0, 33)) / FVector(17, 20, 19)).SizeSquared()) : 0.0;
		if (Be > 0.01) R = R * (1.0 - Be) + Back(BoneId.Belly) * Be;
		const double D = Trunk(R, Out);
		Out = CS[Ch > 0.5 ? BoneId.Chest : BoneId.Spine].GetRotation().RotateVector(Out);
		return D;
	};
	/** A flipper that lies on the belly presses the cloth flat under itself. What sinks into the feathers there is hidden by the flipper */
	const auto Pressed = [this, &Feathers](FVector& P, double Thick)
	{
		bool bAny = false;
		for (int32 s = 0; s < 2; ++s)
		{
			const int32 Joint[4] = { BoneId.Arm[s], BoneId.Fore[s], BoneId.Hand[s], BoneId.Tip[s] };
			static const double At[5] = { 0.02, 0.37, 0.67, 0.86, 1.0 }, WideAt[5] = { 6.7, 8.9, 8.6, 7.0, 4.0 }, DeepAt[5] = { 5.7, 4.5, 3.7, 3.2, 2.4 };
			for (int32 j = 1; j < 4; ++j)
			{
				const FVector Q = CS[Joint[j]].InverseTransformPosition(P);
				const FVector Bone = j < 3 ? Ref[Joint[j + 1]] - Ref[Joint[j]] : (Ref[Joint[3]] - Ref[Joint[2]]) * ((At[4] - At[3]) / (At[3] - At[2]));
				const double Long = Bone.Size(), T = Q.Dot(Bone) / (Long * Long);
				if (T < 0.0 || T > 1.0) continue;
				const FVector A = Bone / Long, W = (FVector::XAxisVector - A * A.X).GetSafeNormal(), In = (A.Cross(FVector::XAxisVector) * (s ? 1.0 : -1.0)).GetSafeNormal();
				const double Wide = FMath::Lerp(WideAt[j], WideAt[j + 1], T), Deep = FMath::Lerp(DeepAt[j], DeepAt[j + 1], T), X = FMath::Abs(Q.Dot(W)), Z = Q.Dot(In), Need = Deep + Thick * 0.6;
				if (X > Wide + 1.0 || Z > Need || Z < -Deep * 0.8) continue;
				// one that is held out in front, with a tool for example, does not touch the cloth
				const FVector Way = CS[Joint[j]].GetRotation().RotateVector(In);
				FVector N;
				const double Gap = Feathers(P + Way * (Deep - Z), N), Lies = FMath::Clamp((3.0 - Gap) / 2.5, 0.0, 1.0) * FMath::Clamp(-Way.Dot(N) * 2.0 - 0.4, 0.0, 1.0);
				if (Lies <= 0.0) continue;
				P += Way * ((Need - Z) * FMath::Min(1.0, (Wide + 1.0 - X) / 2.0) * Lies);
				bAny = true;
			}
		}
		return bAny;
	};
	const auto Off = [&](const FVector& At, double Thick)
	{
		FVector N, P = World.InverseTransformPosition(At);
		const double D = Thick - Feathers(P, N);
		if (D > 0.0) P += N * D;
		// and it does not slip up under the part that is wound around the neck
		FVector Q = Chest.InverseTransformPosition(P) + Ref[BoneId.Chest];
		const bool bUnder = Q.Z > 71.0 && FMath::Square(Q.X) + FMath::Square(Q.Y) < 26.0 * 26.0;
		if (bUnder) { Q.Z = 71.0; P = Chest.TransformPosition(Q - Ref[BoneId.Chest]); }
		const bool bPressed = Pressed(P, Thick);
		return D > 0.0 || bUnder || bPressed ? World.TransformPosition(P) : At;
	};
	for (int32 c = 0; c < 2; ++c)
	{
		FCloth& C = Cloth[c];
		const FVector* Rest = c ? ScarfB : ScarfA;
		const int32* Bones = c ? BoneId.B : BoneId.A;
		// the long end lies on top of the short one
		const double Thick = c ? 1.5 : 2.3;
		FVector Home[4];
		for (int32 i = 0; i < C.N; ++i) Home[i] = World.TransformPosition(i == 0 ? Neck.TransformPosition(Rest[0] - Ref[BoneId.Neck]) : Chest.TransformPosition(Rest[i] - Ref[BoneId.Chest]));
		for (int32 i = 1; i < C.N; ++i) Home[i] = Off(Home[i], Thick);
		if (ClothRest < 0.f || FVector::DistSquared(C.P[0], Home[0]) > FMath::Square(260.0)) for (int32 i = 0; i < C.N; ++i) C.P[i] = C.Was[i] = Home[i];
		const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt * 110.f), 1, 6);
		const double H = Dt / Steps;
		const FVector Start = C.P[0];
		if (Dt > 0.f)
			for (int32 k = 1; k <= Steps; ++k)
			{
				C.Was[0] = C.P[0];
				C.P[0] = FMath::Lerp(Start, Home[0], (double)k / Steps);
				for (int32 i = 1; i < C.N; ++i)
				{
					const FVector Vel = (C.P[i] - C.Was[i]) / H, Air = (Wind - Vel) * (WSwim > 0.5f ? 5.0 : 2.4);
					const FVector A = FVector(0, 0, WSwim > 0.5f ? -60.0 : -760.0) + Air + (Home[i] - C.P[i]) * 26.0;
					const FVector N = C.P[i] + Vel * H * 0.995 + A * H * H;
					C.Was[i] = C.P[i];
					C.P[i] = N;
				}
				for (int32 it = 0; it < 3; ++it)
					for (int32 i = 1; i < C.N; ++i)
					{
						const double L = FVector::Dist(Rest[i], Rest[i - 1]) * S;
						FVector D = C.P[i] - C.P[i - 1];
						const double Now = FMath::Max(D.Size(), 0.01);
						if (i == 1) C.P[i] = C.P[0] + D * (L / Now);
						else
						{
							const FVector Fix = D * (0.5 * (Now - L) / Now);
							C.P[i] -= Fix;
							C.P[i - 1] += Fix;
							// wool is stiff: it bends, but it does not fold up
							const FVector E = C.P[i] - C.P[i - 2];
							const double Least = 0.90 * (L + FVector::Dist(Rest[i - 1], Rest[i - 2]) * S), Far = FMath::Max(E.Size(), 0.01);
							if (Far < Least) C.P[i] += E * ((Least - Far) / Far);
						}
						C.P[i] = Off(C.P[i], Thick);
					}
			}
		const FQuat Inv = World.GetRotation().Inverse();
		for (int32 i = 0; i + 1 < C.N; ++i)
		{
			const FVector Was = Chest.GetRotation().RotateVector(Rest[i + 1] - Rest[i]), Now = Inv.RotateVector(C.P[i + 1] - C.P[i]);
			FQuat Q = FQuat::FindBetweenVectors(Was, Now.IsNearlyZero() ? Was : Now) * Chest.GetRotation();
			const FVector At = World.InverseTransformPosition(C.P[i]);
			// close to the body it lies flat on the feathers instead of cutting into them with one edge
			FVector N;
			const double Near = 1.0 - FMath::Clamp((Feathers(At + Now * (0.5 / S), N) - Thick) / 5.0, 0.0, 1.0);
			const FVector Along = Now.GetSafeNormal(), Rest0 = (Rest[i + 1] - Rest[i]).GetSafeNormal(), Wide0(-0.25, 0.97, 0);
			const FVector Face = Q.RotateVector((Wide0 - Rest0 * Wide0.Dot(Rest0)).GetSafeNormal().Cross(Rest0)), Want = (N - Along * N.Dot(Along)).GetSafeNormal();
			if (Near > 0.0 && !Along.IsZero() && !Want.IsZero())
			{
				double Twist = FMath::Atan2(Along.Dot(Face.Cross(Want)), Face.Dot(Want));
				if (FMath::Abs(Twist) > UE_DOUBLE_HALF_PI) Twist -= FMath::Sign(Twist) * UE_DOUBLE_PI;      // either side will do
				Q = FQuat(Along, Twist * Near) * Q;
			}
			CS[Bones[i]] = FTransform(Q, At);
		}
	}
	ClothRest = 0.f;
}

void ATipPenguin::Attach(const FTipBodyIn& In)
{
	auto Set = [](UStaticMeshComponent* C, const FTransform& T) { if (C->IsVisible()) C->SetRelativeTransform(T); };
	// a hat does not fit into a goldfish bowl, but on top of it
	const bool bBowl = BowlGlass->IsVisible();
	constexpr double Wide = 34.0;
	if (bBowl)
	{
		const FTransform At = FTransform(FQuat::Identity, FVector(1.0, 0.0, 15.5), FVector(Wide / 10.0)) * CS[BoneId.Head];
		Set(BowlGlass, At);
		Set(BowlRing, At);
	}
	Set(Hat, FTransform(FQuat::Identity, FVector(0, 0, bBowl ? 29.0 : 0.0), HatScale) * CS[BoneId.Hat]);
	if (HatPart->IsVisible())
	{
		PropSpin = FMath::Fmod(PropSpin + GetWorld()->GetDeltaSeconds() * (140.f + Speed * 3.f + WAir * 1600.f), 360.f);
		Set(HatPart, FTransform(Turn(PropSpin), FVector(0, 0, 19.0 * HatScale.Z + (bBowl ? 29.0 : 0.0)), FVector(HatScale.Z)) * CS[BoneId.Hat]);
	}
	Set(Pack, CS[BoneId.Pack]);
	Set(Water, CS[BoneId.Pack]);
	if (WaterMat && bPack) WaterMat->SetVectorParameterValue("Slosh", FLinearColor(SloshX.X, SloshY.X, 0, 0));

	// tools are strapped under the flipper and point where it points; at work they point where the penguin looks
	const FVector Along(ArmDir.X, ArmDir.Y, ArmDir.Z), Inside = Along.Cross(FVector::XAxisVector) * -1.0;
	const FTransform& Hand = CS[BoneId.Hand[1]];
	const FQuat Grip = Hand.GetRotation() * FRotationMatrix::MakeFromXZ(Along, FVector::XAxisVector).ToQuat();
	const float Ready = FMath::Max(WFire * 0.92f, WCarry * 0.84f);
	const FQuat Aim = Turn(Tip::Turn(BodyYaw, In.Yaw) * WFire) * Nod(FMath::Lerp(26.f + 6.f * WMove, -In.Pitch, WFire));
	ToolAt = FTransform(FQuat::Slerp(Grip, Aim, Ready), Hand.TransformPosition(Along * 5.0 + Inside * -3.0));
	if (WStow > 0.001f && !ToolName.IsEmpty())
	{
		// both flippers are needed: the tool goes over the shoulder, turns once in the air and hangs at the side of the tank
		static const struct { FRotator Way; FVector At; } Hooks[] = {
			{ FRotator(-84, 0, 0), FVector(-13, 24, 7) }, { FRotator(-86, 0, 0), FVector(-13, 19, 7) }, { FRotator(-86, 0, 0), FVector(-11, 20, 14) }, { FRotator(52, -90, 180), FVector(-21, 9, -15) },
			{ FRotator(0, 172, 0), FVector(-12, 24, -2) }, { FRotator(-84, 0, 0), FVector(-14, 28, 9) }, { FRotator(0, 12, 0), FVector(-15, 23, 6) } };
		const auto& Hook = Hooks[FMath::Clamp(FCString::Atoi(*ToolName.Right(1)), 0, (int32)UE_ARRAY_COUNT(Hooks) - 1)];
		const FTransform& PackT = CS[BoneId.Pack];
		const float K = WStow * WStow * (3.f - 2.f * WStow), Arc = FMath::Sin(PI * K);
		const FQuat Home = PackT.GetRotation() * Hook.Way.Quaternion();
		ToolAt = FTransform(FQuat::Slerp(ToolAt.GetRotation(), Home, K) * Nod(-360.f * K), FMath::Lerp(ToolAt.GetLocation(), PackT.TransformPosition(Hook.At), K) + PackT.TransformVectorNoScale(FVector(-6, 15, 26) * Arc));
	}
	if (!ToolName.IsEmpty())
	{
		Tool->SetRelativeTransform(ToolAt);
		Work.Step(*Tool, bStill && !In.bFire ? 0.f : WFire * (In.bFire ? 1.f : 0.f), GetWorld()->GetDeltaSeconds());
		Tool->State(Frost, Daylight, In.Wet, Work.Heat);
	}
	const bool bHose = bPack && !ToolName.IsEmpty() && Tool->Has("cord");
	Hose->SetVisibility(bHose);
	if (bHose)
	{
		const FTransform W = Base->GetComponentTransform(), PackW = CS[BoneId.Pack] * W;
		const TMap<FName, FTipSocket>& S = TipSockets::Of(TEXT("pack"));
		const FTipSocket* H = S.Find("hose");
		const FVector A = PackW.TransformPosition(H ? H->At : FVector(-6, 12, -19)), AT = PackW.TransformVectorNoScale(H ? H->To : FVector(0.7, 0.7, 0.3));
		Hose->Avoid((CS[BoneId.Hips] * W).GetLocation(), 36.f * Size);
		Hose->Reach(A, AT, Tool->Point("cord"), Tool->Facing("cord"), 74.f * Size, 0.85f * Size, GetWorld()->GetDeltaSeconds());
	}

	// paper, mugs and other things for the hands: they pop up when a motion asks for them
	static const TCHAR* const Props[] = { nullptr, TEXT("prop_clipboard"), TEXT("prop_walkie"), TEXT("prop_mug"), TEXT("prop_newspaper"), TEXT("prop_wrench"), TEXT("prop_bottle"), TEXT("prop_burrito"), TEXT("prop_crate") };
	const int32 Want = FMath::Clamp(FMath::RoundToInt(Clips.Wish(TipPose::Prop, 0.f)), 0, (int32)UE_ARRAY_COUNT(Props) - 1);
	const float Grown = PropSize.Step(Want && Want == PropIs ? 1.f : 0.f, 4.5f, 0.55f, GetWorld()->GetDeltaSeconds());
	if (Want != PropIs && (Want || Grown < 0.1f))
	{
		PropIs = Want;
		UStaticMesh* M = Want ? TipAssets::Mesh(Props[Want]) : nullptr;
		Prop->SetStaticMesh(M);
		Prop->SetVisibility(M != nullptr);
		if (bStill) PropSize.Snap(1.f);
	}
	if (Prop->IsVisible())
	{
		// models of small things: x points away from the penguin, z up, the grip is at 0
		// they are held in the left flipper, only burritos are thrown with the right one
		const bool bRight = PropIs == 7;
		const FTransform& L = CS[BoneId.Hand[bRight]];
		const FVector AlongL(ArmDir.X, bRight ? ArmDir.Y : -ArmDir.Y, ArmDir.Z);
		const FQuat Held = L.GetRotation() * FRotationMatrix::MakeFromXZ(AlongL, FVector::XAxisVector).ToQuat();
		// it stays upright, whatever the wing does
		const FVector Out = (Held.GetForwardVector() * FVector(1, 1, 0)).GetSafeNormal(UE_SMALL_NUMBER, FVector::XAxisVector);
		const float Tipped = PropIs == 1 || PropIs == 4 ? -38.f : PropIs == 3 ? FMath::Min(0.f, Pose[HeadP]) * 2.2f : 0.f;
		Set(Prop, FTransform(FRotationMatrix::MakeFromX(FMath::Lerp(Out, FVector::XAxisVector, 0.8).GetSafeNormal()).ToQuat() * Nod(Tipped), L.TransformPosition(AlongL * 9.0), FVector(FMath::Max(0.02f, Grown))));
	}
}
