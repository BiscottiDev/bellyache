#include "Belly/BellyStage.h"

#include "Anim/TipPenguin.h"
#include "Audio/TipSound.h"
#include "Belly/BellyGame.h"
#include "Belly/BellyLevels.h"
#include "Belly/BellyMesh.h"
#include "Belly/BellySave.h"
#include "Belly/BellyUi.h"
#include "Belly/BellyWords.h"
#include "Core/Config.h"
#include "Core/Items.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/TipSettings.h"
#include "HAL/FileManager.h"
#include "Kismet/KismetMathLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Test/TipScript.h"
#include "Tip.h"
#include "View/TipAir.h"
#include "View/TipAssets.h"
#include "View/TipFx.h"
#include "View/TipModel.h"
#include "View/TipRope.h"
#include "View/TipSea.h"
#include "View/TipSky.h"

using Tip::Follow;

namespace
{
	constexpr double Cm = 100.0;
	enum ELoop : int32 { LoopSlide = 1, LoopSea, LoopWind, LoopRush, LoopStorm };
	/** Gary does this for nobody before they have suffered so often in one place */
	constexpr int32 MercyAfter = 10;

	FLinearColor ScarfOf(int32 C)
	{
		static const uint32 All[8] = { 0xd8452a, 0xe9b949, 0xe0852b, 0x3a78d8, 0xe9b949, 0x3fb4c8, 0xe25650, 0xeef0ea };
		return Tip::Hex(All[C & 7]);
	}

	FLinearColor PlumageOf(int32 C)
	{
		C &= 7;
		FLinearColor H = Tip::Hex(tip::COLORS[(size_t)C]).LinearRGBToHSV();
		H.G *= 0.88f;
		H.B *= C == 0 ? 0.95f : 0.62f;
		return H.HSVToLinearRGB();
	}

	/** What a model needs to swim, see Art/shaders/animal.hlsl */
	void Swim(UTipModel* M, float Phase, float Power, float Waves, float Inner, float Start, float Length, float Span)
	{
		M->SetCustomPrimitiveDataVector4(4, FVector4(Phase, 0, Power, Waves));
		M->SetCustomPrimitiveDataVector4(8, FVector4(Inner, 0, 1.f / Length, Start));
		M->SetCustomPrimitiveDataVector4(12, FVector4(Span, 0, 0, 0));
	}
}

// ------------------------------------------------------------------------------------------------ coming and going

ABellyStage::ABellyStage()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>("Root");
}

void ABellyStage::Begin()
{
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
	Dress();
	if (GEngine && GEngine->GameViewport)
	{
		Ui = SNew(SBellyRoot).Stage(this);
		GEngine->GameViewport->AddViewportWidgetContent(Ui.ToSharedRef(), 10);
	}
	Open(FMath::RandRange(1, BellyLevels::Count), EBellyMode::Show);
	Turn(Boss->Online() ? EBellyPage::Lobby : EBellyPage::Title);
	if (!BellyNet::Trouble.IsEmpty() && !Boss->Online()) Turn(EBellyPage::Net);
	Tone("swell_title", 1.f);
}

void ABellyStage::EndPlay(const EEndPlayReason::Type Why)
{
	if (Ui)
	{
		if (GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Ui.ToSharedRef());
		Ui.Reset();
	}
	for (AActor* A : { (AActor*)Sky.Get(), (AActor*)Sea.Get(), (AActor*)Fx.Get(), (AActor*)Air.Get(), (AActor*)Sound.Get(), (AActor*)Me.Get() }) if (A) A->Destroy();
	for (ATipPenguin* P : Pool) if (P) P->Destroy();
	for (FFan& F : Fans) if (F.Body) F.Body->Destroy();
	Super::EndPlay(Why);
}

ATipPenguin* ABellyStage::NewPenguin()
{
	FActorSpawnParameters Q;
	Q.Owner = this;
	Q.ObjectFlags |= RF_Transient;
	return GetWorld()->SpawnActor<ATipPenguin>(Q);
}

void ABellyStage::Paint(ATipPenguin* B, int32 Colour, const FString& Hat, bool bGhost)
{
	B->Dress(PlumageOf(Colour), ScarfOf(Colour), Hat);
	UMaterialInstanceDynamic* G = nullptr;
	if (bGhost)
	{
		G = UMaterialInstanceDynamic::Create(TipAssets::Mat(TEXT("M_BellyGhost")), this);
		FLinearColor C = Tip::Hex(tip::COLORS[(size_t)(Colour & 7)]) * 1.4f;
		C.A = 1.f;
		G->SetVectorParameterValue("Tint", C);
		Mats.Add(G);
	}
	for (UMeshComponent* C : { (UMeshComponent*)B->Body.Get(), (UMeshComponent*)B->Hat.Get(), (UMeshComponent*)B->HatPart.Get() })
	{
		for (int32 i = 0; i < 6; ++i) C->SetMaterial(i, G);
		C->SetCastShadow(!bGhost);
	}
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
	if (Text.IsEmpty()) return;
	// nobody reads a queue: what is being said may finish, everything that waits is replaced
	if (bLoud || (Lines.Num() && Lines[0].T > 1.2f)) Lines.Reset();
	while (Lines.Num() > 1) Lines.Pop();
	Lines.Add({ Text, 0.f, Seconds, bLoud });
}

// ------------------------------------------------------------------------------------------------ building a level

UMaterialInstanceDynamic* ABellyStage::NewMat()
{
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(TipAssets::Mat(TEXT("M_Belly")), this);
	M->SetVectorParameterValue("Top", L->IceTop);
	M->SetVectorParameterValue("Deep", L->IceDeep);
	M->SetVectorParameterValue("Accent", FLinearColor(1.f, 0.30f, 0.05f, 1.f));
	Mats.Add(M);
	return M;
}

UProceduralMeshComponent* ABellyStage::NewMesh(const FBellyGeo& G, UMaterialInstanceDynamic** OutMat, bool bShadow)
{
	UProceduralMeshComponent* C = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetMobility(EComponentMobility::Movable);
	C->SetupAttachment(RootComponent);
	C->SetCastShadow(bShadow);
	C->RegisterComponent();
	G.Show(C);
	UMaterialInstanceDynamic* M = OutMat ? NewMat() : IceMat.Get();
	C->SetMaterial(0, M);
	if (OutMat) *OutMat = M;
	Made.Add(C);
	return C;
}

UTipModel* ABellyStage::NewModel(const FString& Name)
{
	UTipModel* M = NewObject<UTipModel>(this, NAME_None, RF_Transient);
	M->SetMobility(EComponentMobility::Movable);
	M->SetupAttachment(RootComponent);
	M->RegisterComponent();
	M->Show(Name);
	Made.Add(M);
	return M;
}

float ABellyStage::Fit(UTipModel* M, double Size, bool bTall, FVector& Shift) const
{
	const UStaticMesh* Mesh = M->GetStaticMesh();
	if (!Mesh) { Shift = FVector::ZeroVector; return 1.f; }
	const FBox B = Mesh->GetBoundingBox();
	const FVector D = B.GetSize() / Cm;
	const double Now = bTall ? D.Z : FMath::Max3(D.X, D.Y, D.Z), K = Size / FMath::Max(Now, 0.01);
	Shift = -B.GetCenter() / Cm * K;
	return (float)K;
}

void ABellyStage::Clear()
{
	for (UActorComponent* C : Made) if (C) C->DestroyComponent();
	Made.Reset();
	Mats.Reset();
	Things.Reset();
	Marks.Reset();
	for (FFan& F : Fans) if (F.Body) F.Body->Destroy();
	Fans.Reset();
	Others.Reset();
	for (ATipPenguin* P : Pool) if (P) P->SetActorHiddenInGame(true);
	Shade = nullptr;
	IceMat = nullptr;
	if (Fx) Fx->Clear();
	if (Sound) Sound->Hush();
}

void ABellyStage::Build()
{
	Clear();
	IceMat = NewMat();
	FLinearColor Lit[6], Deep[6], Hue[6];
	for (int32 i = 0; i < 6; ++i) { Lit[i] = L->IceTop; Deep[i] = L->IceDeep; Hue[i] = FMath::Lerp(L->IceTop, L->IceDeep, 0.5f); }
	Fx->Palette(Lit, Deep, Hue);

	// ---- the slides
	for (int32 i = 0; i < L->Ribbons.Num(); ++i)
	{
		FBellyGeo G;
		G.Ribbon(L->Ribbons[i], L->Number * 100 + i);
		NewMesh(G);
	}
	// ---- blocks, and everything that is out to get you
	for (int32 i = 0; i < L->Parts.Num(); ++i)
	{
		const FBellyPart& Q = L->Parts[i];
		FThing& T = Things.AddDefaulted_GetRef();
		if (Q.Stuff == EBellyStuff::Prop && !Q.Model.StartsWith(TEXT("*")))
		{
			T.Model = NewModel(Q.Model);
			T.Model->State(0.f, 1.f, 0.1f, 0.f);
			const bool bTall = Q.Shape == EBellyShape::Box;
			const double Size = bTall ? Q.Half.Z * 2.0 : Q.Model == TEXT("orca") ? 4.4 : Q.Half.X * (Q.Model == TEXT("seal") ? 2.7 : 2.15);
			const float K = Fit(T.Model, Size, bTall, T.Shift);
			T.Model->SetWorldScale3D(FVector(K));
			// what lies on the ground lies on the ground
			if (Q.ModelShift.Z != 0.0 && T.Model->GetStaticMesh()) T.Shift.Z = Q.ModelShift.Z - T.Model->GetStaticMesh()->GetBoundingBox().Min.Z / Cm * K;
			T.Turn = Q.ModelTurn.Quaternion();
			if (Q.Move.Swing != 0.f)
			{
				// it hangs from a piece of ice that hangs from nothing. Do not ask
				T.Rope = NewObject<UTipRope>(this, NAME_None, RF_Transient);
				T.Rope->SetMobility(EComponentMobility::Movable);
				T.Rope->SetupAttachment(RootComponent);
				T.Rope->RegisterComponent();
				T.Rope->Look(FLinearColor(0.62f, 0.50f, 0.34f), 8);
				Made.Add(T.Rope);
				FBellyGeo G;
				G.Floe(FBellyGeo::Round(1.0, 9, i), 0.5, 0.1, 0.35, EBellyLook::Ice, i);
				NewMesh(G)->SetWorldLocation((Q.At + Q.Move.Pivot) * Cm);
			}
			continue;
		}
		FBellyGeo G;
		if (Q.Stuff == EBellyStuff::Prop)
		{
			// a pole on a post that turns
			G.Box(FVector::ZeroVector, FQuat::Identity, Q.Half, EBellyLook::Pole);
			G.Floe(FBellyGeo::Round(0.52, 12, i), 0.42, -0.45, 0.4, EBellyLook::Ice, i);
		}
		else
		{
			const double Keel = 0.35 + FMath::Min(Q.Half.X, Q.Half.Y) * 0.45;
			G.Floe(Q.Shape == EBellyShape::Drum ? FBellyGeo::Round(Q.Half.X, 14, i) : FBellyGeo::Rect(Q.Half.X, Q.Half.Y, i), Q.Half.Z, -Q.Half.Z, Q.Stuff == EBellyStuff::Jelly ? 0.12 : Keel, FBellyGeo::Of(Q.Stuff), L->Number * 77 + i);
		}
		const bool bOwn = Q.Stuff == EBellyStuff::Jelly || Q.Stuff == EBellyStuff::Crumble || Q.Stuff == EBellyStuff::Blink;
		UMaterialInstanceDynamic* M = nullptr;
		T.Mesh = NewMesh(G, bOwn ? &M : nullptr);
		T.Mat = M;
	}
	// ---- gates, pads, fish
	for (int32 i = 0; i < L->Zones.Num(); ++i)
	{
		const FBellyZone& Z = L->Zones[i];
		FMark M;
		M.Zone = i;
		FBellyGeo G;
		UMaterialInstanceDynamic* Mat = nullptr;
		switch (Z.Kind)
		{
		case EBellyZone::Checkpoint:
		{
			const double Y = Z.Half.Y - 0.35;
			for (const double Sg : { -1.0, 1.0 })
			{
				G.Box(FVector(0, Y * Sg, 1.7), FQuat::Identity, FVector(0.11, 0.11, 2.9), EBellyLook::Pole);
				G.Box(FVector(0, Y * Sg, 4.8), FQuat(FVector::UpVector, UE_PI / 4), FVector(0.24, 0.24, 0.24), EBellyLook::Lamp);
			}
			G.Box(FVector(0, 0, 4.6), FQuat::Identity, FVector(0.05, Y, 0.06), EBellyLook::Lamp);
			M.Mesh = NewMesh(G, &Mat);
			break;
		}
		case EBellyZone::Finish:
		case EBellyZone::FakeFinish:
		{
			// both look exactly the same. That is the joke
			const double Y = Z.Half.Y - 0.35;
			for (const double Sg : { -1.0, 1.0 }) G.Box(FVector(0, Y * Sg, 1.9), FQuat::Identity, FVector(0.16, 0.16, 3.4), EBellyLook::Pole);
			G.Box(FVector(0, 0, 4.6), FQuat::Identity, FVector(0.10, Y, 0.70), EBellyLook::Checker);
			for (int32 k = -3; k <= 3; ++k) G.Box(FVector(0, Y * k / 3.0, 5.5), FQuat(FVector(1, 0, 0), UE_PI / 4), FVector(0.14, 0.14, 0.14), EBellyLook::Lamp);
			M.Mesh = NewMesh(G, &Mat);
			break;
		}
		case EBellyZone::Boost:
		{
			// lies on the slide, so it bends with it
			constexpr int32 Nx = 6, Ny = 8;
			const FVector Up = Z.Rot.GetUpVector();
			const int32 First = 0;
			for (int32 x = 0; x <= Nx; ++x) for (int32 y = 0; y <= Ny; ++y)
			{
				const double X = Z.Half.X * (2.0 * x / Nx - 1.0), Y = 1.55 * (2.0 * y / Ny - 1.0);
				const FVector P = Z.At + Z.Rot.RotateVector(FVector(X, Y, 0.6));
				FVector Hit = P - Up, N = Up;
				FBellyState Empty;
				BellySim::Below(*L, Empty, P, 3.0, Hit, N);
				G.Add(Hit + N * 0.045, N, EBellyLook::Boost, 1.f, 0.f, FVector2D(X + Z.Half.X, 2.0 * y / Ny - 1.0));
			}
			for (int32 x = 0; x < Nx; ++x) for (int32 y = 0; y < Ny; ++y) { const int32 A = First + x * (Ny + 1) + y; G.Tri(A, A + 1, A + Ny + 2); G.Tri(A, A + Ny + 2, A + Ny + 1); }
			M.Mesh = NewMesh(G, &Mat, false);
			break;
		}
		case EBellyZone::Launch:
		case EBellyZone::Fish:
		{
			M.Model = NewModel(Z.Kind == EBellyZone::Fish ? TEXT("find_herring") : TEXT("find_toaster"));
			if (Z.Kind == EBellyZone::Fish)
			{
				// a hoop of gold around it, or nobody would ever see it at this speed
				constexpr int32 Bits = 18;
				for (int32 k = 0; k < Bits; ++k) { const double A = UE_DOUBLE_TWO_PI * k / Bits; G.Box(FVector(FMath::Cos(A) * 0.86, 0, FMath::Sin(A) * 0.86), FQuat(FVector(0, 1, 0), -A), FVector(0.045, 0.07, 0.10), EBellyLook::Lamp); }
				M.Mesh = NewMesh(G, &Mat, false);
				Mat->SetVectorParameterValue("Accent", FLinearColor(1.f, 0.62f, 0.05f));
				Mat->SetVectorParameterValue("Live", FLinearColor(1.f, 1.f, 0.9f, 0.f));
			}
			break;
		}
		default: break;
		}
		if (M.Mesh && Z.Kind != EBellyZone::Boost) M.Mesh->SetWorldLocationAndRotation(Z.At * Cm, Z.Rot);
		if (M.Model)
		{
			FVector Shift;
			const float K = Fit(M.Model, Z.Kind == EBellyZone::Fish ? 1.35 : 1.75, false, Shift);
			M.Model->SetWorldScale3D(FVector(K));
			M.Model->State(0.f, 1.f, 0.f, Z.Kind == EBellyZone::Fish ? 1.f : 0.f);
			if (Z.Kind == EBellyZone::Launch)
			{
				const double Low = M.Model->GetStaticMesh() ? M.Model->GetStaticMesh()->GetBoundingBox().Min.Z / Cm * K : 0.0;
				M.Model->SetWorldLocationAndRotation((Z.At + FVector(0, 0, -0.47 - Low)) * Cm, Z.Rot * FQuat(FVector::UpVector, UE_HALF_PI));
			}
		}
		M.Mat = Mat;
		if (M.Mesh || M.Model) Marks.Add(M);
	}
	for (const FBellyLevel::FDecor& D : L->Decor)
	{
		UTipModel* M = NewModel(D.Model);
		FVector Shift;
		const float K = Fit(M, 2.0 * D.Scale, true, Shift);
		const double Low = M->GetStaticMesh() ? M->GetStaticMesh()->GetBoundingBox().Min.Z / Cm * K : 0.0;
		M->SetWorldScale3D(FVector(K));
		M->SetWorldLocationAndRotation((D.At - FVector(0, 0, Low)) * Cm, D.Rot);
	}
	for (int32 i = 0; i < L->Fans.Num(); ++i)
	{
		FFan& F = Fans.AddDefaulted_GetRef();
		F.Body = NewPenguin();
		F.At = L->Fans[i].At * Cm;
		F.Yaw = L->Fans[i].Yaw;
		F.Clip = L->Fans[i].Clip;
		F.Next = 0.4f + i * 0.7f;
		const int32 C = (L->Number * 3 + i * 5 + 1) & 7;
		static const TCHAR* const Heads[] = { TEXT("none"), TEXT("beanie"), TEXT("none"), TEXT("party"), TEXT("none"), TEXT("propeller"), TEXT("tophat"), TEXT("viking") };
		F.Body->Size = 0.9f + 0.22f * FMath::Frac(FMath::Sin(L->Number * 7.1f + i * 3.3f) * 91.f);
		Paint(F.Body, C, Heads[(L->Number + i * 3) & 7], false);
		FTipBodyIn In;
		In.At = F.At;
		In.Yaw = F.Yaw;
		F.Body->Teleport(In);
	}
	// ---- far away: bigger ice than ours
	FRandomStream R(L->Number * 991);
	FBox2D Around(ForceInit);
	for (const FVector& P : L->Way) Around += FVector2D(P.X, P.Y);
	const FVector2D Mid = Around.GetCenter();
	const double Wide = Around.GetExtent().Size();
	for (int32 i = 0, Placed = 0; i < 70 && Placed < 13; ++i)
	{
		const double Rad = R.FRandRange(28.f, 95.f), A = R.FRandRange(0.f, UE_TWO_PI), D = FMath::Lerp(40.0, Wide + 320.0, FMath::Sqrt(R.FRand()));
		const FVector2D At = Mid + FVector2D(FMath::Cos(A), FMath::Sin(A)) * D;
		bool bFree = true;
		for (const FVector& P : L->Way) if (FVector2D::Distance(At, FVector2D(P.X, P.Y)) < Rad * 1.25 + 26.0) { bFree = false; break; }
		if (!bFree) continue;
		++Placed;
		FBellyGeo G;
		G.Berg(Rad, Rad * R.FRandRange(0.55f, 1.05f), L->Number * 31 + i);
		NewMesh(G)->SetWorldLocationAndRotation(FVector(At.X, At.Y, 0) * Cm, FRotator(0, R.FRandRange(0.f, 360.f), 0));
	}
	// ---- the ring under you: where you will come down
	{
		FBellyGeo G;
		G.Disc(0.36, 0.52, EBellyLook::Lamp);
		Shade = NewMesh(G, nullptr, false);
		ShadeMat = UMaterialInstanceDynamic::Create(TipAssets::Mat(TEXT("M_BellyGhost")), this);
		ShadeMat->SetVectorParameterValue("Solid", FLinearColor(1, 0, 0, 0));
		Mats.Add(ShadeMat);
		Shade->SetMaterial(0, ShadeMat);
		Shade->SetVisibility(false);
	}
	Loaded = L->Number;
}

FString ABellyStage::GhostFile() const { return FPaths::ProjectSavedDir() / FString::Printf(TEXT("Ghosts/%s%02d.run"), UTipScript::Active() ? *(UTipScript::Slot() + TEXT("_")) : TEXT(""), L->Number); }

void ABellyStage::LoadGhosts()
{
	Others.Reset();
	for (ATipPenguin* P : Pool) if (P) P->SetActorHiddenInGame(true);
	UBellySave* Save = UBellySave::Get();
	const int32 Who = Mode == EBellyMode::Show ? 2 : Save->Rival;
	RivalRun = Who < BellyRivals::Count ? BellyRivals::Run(L->Number, Who) : nullptr;
	const bool bRace = Mode != EBellyMode::Show;
	const bool bOwn = bRace && !Boss->Online() && Save->bOwnGhost && UTipScript::Writes() && OwnRun.Load(GhostFile()) && OwnRun.Level == L->Number;
	if (!RivalRun && bOwn) RivalRun = &OwnRun;
	GhostWay.Reset();
	if (RivalRun)
	{
		int32 Guess = 0;
		double Most = 0.0;
		for (const FBellyGhost::FSample& Q : RivalRun->Samples) { Most = FMath::Max(Most, BellySim::Along(*L, FVector(Q.P), Guess)); GhostWay.Add(Most); }
	}
	if (Boss->Online() && bRace) return;
	const auto Add = [&](const FBellyGhost& G, const FString& Name, int32 Colour, const FString& Hat, bool bGhost)
	{
		const int32 i = Others.Num();
		while (Pool.Num() <= i) Pool.Add(NewPenguin());
		FBellyBody& B = Others.AddDefaulted_GetRef();
		B.Body = Pool[i];
		B.Name = Name;
		B.Colour = Colour;
		B.bGhost = bGhost;
		Paint(B.Body, Colour, Hat, bGhost);
	};
	if (RivalRun && RivalRun != &OwnRun) { const BellyRivals::FWho& W = BellyRivals::Who(Who); Add(*RivalRun, W.Name, W.Colour, W.Hat, bRace); }
	if (bOwn) Add(OwnRun, TEXT("You, earlier"), 0, TEXT("none"), true);
}

double ABellyStage::GhostTimeAt(double Way) const
{
	const int32 i = Algo::LowerBound(GhostWay, Way);
	return GhostWay.IsValidIndex(i) ? i * FBellyGhost::Every : -1.0;
}

// ------------------------------------------------------------------------------------------------ the flow of a game

void ABellyStage::Open(int32 Number, EBellyMode How)
{
	L = &BellyLevels::Get(Number);
	if (Loaded != L->Number) Build();
	bHelped = false;
	SameSpot = 0;
	LastSpot = -100;
	Rage = 0.f;
	bMarathon = bMarathon && How != EBellyMode::Show;
	Go(How);
	if (How != EBellyMode::Show)
	{
		UBellySave* Save = UBellySave::Get();
		++Save->Of(Number).Tries;
		if (!bMarathon) Say(L->Motto, 3.6f);
	}
}

void ABellyStage::Go(EBellyMode To)
{
	Mode = To;
	ModeT = 0.f;
	S.Clock = 0.0;
	BellySim::Begin(*L, S);
	Was = S;
	Left = 0.0;
	DeadT = FlatT = 0.f;
	Countdown = To == EBellyMode::Ready ? 2.4f : 0.f;
	CountSaid = 9;
	NewRun = FBellyGhost();
	AutoAt = 0;
	bFreshBody = bFreshCam = true;
	bCheerDone = bSentDone = bRivalHome = false;
	CheckT = 9.f;
	CheckAt = -1.f;
	FaceYaw = CamYaw = L->StartYaw;
	CamPitch = -14.f;
	LookIdle = 9.f;
	ShowT = 0.0;
	LoadGhosts();
}

void ABellyStage::Restart()
{
	if (!L) return;
	if (bMarathon) { StartMarathon(); return; }
	// no speeches the second time
	const bool bSoon = Mode != EBellyMode::Show;
	bHelped = false;
	Lines.Reset();
	Go(EBellyMode::Ready);
	if (bSoon) Countdown = 0.7f;
	++UBellySave::Get()->Of(L->Number).Tries;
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
		TArray<FBellyNote> One;
		One.Add({ EBellyEvent::Dead, 0.f, S.P, -1 });
		S.Death = EBellyDeath::None;
		Hear(One);
	}
	BellySim::Respawn(*L, S);
	Was = S;
	DeadT = FlatT = 0.f;
	bFreshBody = bFreshCam = true;
	FaceYaw = CamYaw = L->StartYaw;
	for (const FBellyZone& Z : L->Zones) if (Z.Kind == EBellyZone::Checkpoint && Z.Index == S.Check) FaceYaw = CamYaw = Z.Yaw;
	Fx->Stars(S.P * Cm, 8, FLinearColor(0.5f, 0.85f, 1.f), 2.5f, 0.22f, 0.7f);
	Tone("shake", 0.7f, 1.1f);
}

bool ABellyStage::CanSkip() const
{
	return Mode == EBellyMode::Run && !Boss->Online() && !bMarathon && SameSpot >= MercyAfter && S.Check + 1 < L->Checkpoints;
}

void ABellyStage::Skip()
{
	if (!CanSkip()) return;
	bHelped = true;
	++S.Check;
	S.Run += 30.0;
	S.bDead = true;
	SameSpot = 0;
	LastSpot = -100;
	Respawn();
	Say(TEXT("Gary carries you to the next checkpoint. He yawned the whole way. +30 seconds, no medal."), 5.f, true);
	Tone("chirp_sigh");
}

void ABellyStage::StartMarathon()
{
	bMarathon = true;
	MarathonTime = 0.f;
	MarathonDeaths = 0;
	Open(1, EBellyMode::Ready);
	Turn(EBellyPage::Play);
	Say(TEXT("All ten. One clock. We have informed your friends and family."), 5.f, true);
}

void ABellyStage::Turn(EBellyPage To)
{
	if (To == Page) return;
	Before = Page;
	Page = To;
	PageT = 0.f;
	Keys = FBellyKeys();
}

void ABellyStage::Won()
{
	UBellySave* Save = UBellySave::Get();
	FBellyLevelSave& B = Save->Of(L->Number);
	WonTime = (float)S.Run;
	WonBefore = B.Best;
	bRecord = false;
	const int32 HatsWere = [&] { int32 N = 0; for (const UBellySave::FHat& H : UBellySave::Hats()) N += Save->HasHat(H.Id); return N; }();
	const float* M = BellyRivals::Medals(L->Number);
	WonMedal = 4;
	if (!bHelped) for (int32 i = 3; i >= 0; --i) if (WonTime <= M[i]) WonMedal = i;
	B.bDone = true;
	B.Fish |= (int32)S.FishGot;
	if (B.Fewest < 0 || S.Deaths < B.Fewest) B.Fewest = S.Deaths;
	if (!bHelped)
	{
		B.Medal = FMath::Min(B.Medal, WonMedal);
		B.Top.Add(WonTime);
		B.Top.Sort();
		if (B.Top.Num() > 5) B.Top.SetNum(5);
		if (B.Best <= 0.f || WonTime < B.Best)
		{
			bRecord = true;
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
	}
	BeatRivals = 0;
	for (int32 i = 0; i < BellyRivals::Count; ++i) if (const FBellyGhost* G = BellyRivals::Run(L->Number, i)) BeatRivals += WonTime < G->Time;
	WonLine = bHelped ? FString(TEXT("Finished, with help. Gary has told everybody.")) : BellyWords::Won(WonMedal, S.Deaths);
	WonRival.Reset();
	if (Save->Rival < BellyRivals::Count) if (const FBellyGhost* G = BellyRivals::Run(L->Number, Save->Rival))
	{
		const BellyRivals::FWho& W = BellyRivals::Who(Save->Rival);
		WonRival = WonTime < G->Time ? W.Lose : W.Win;
	}
	NewHats.Reset();
	int32 n = 0;
	for (const UBellySave::FHat& H : UBellySave::Hats()) if (Save->HasHat(H.Id)) if (++n > HatsWere) NewHats.Add(H.Name);
	if (bMarathon)
	{
		MarathonTime += WonTime;
		MarathonDeaths += S.Deaths;
		if (L->Number == BellyLevels::Count && (Save->Marathon <= 0.f || MarathonTime < Save->Marathon)) { Save->Marathon = MarathonTime; Save->MarathonDeaths = MarathonDeaths; }
	}
	Save->Store();
	Mode = EBellyMode::Done;
	ModeT = 0.f;
	Tone(WonMedal <= 1 ? "swell_big_rise" : "banner");
	Tone("happy");
	Pop = bRecord && WonBefore > 0.f ? TEXT("NEW RECORD") : TEXT("BELLY HOME");
	PopC = TipInk::Gold;
	PopT = 0.f;
}

// ------------------------------------------------------------------------------------------------ hands

void ABellyStage::ReadKeys(float Dt)
{
	FBellyKeys K;
	APlayerController* C = Boss;
	if (UTipScript::Active() && Auto.Num()) { Keys = K; return; }
	const bool bTyping = Ui && Ui->Typing();
	const auto Down = [&](std::initializer_list<FKey> All) { if (!bTyping) for (const FKey& Q : All) if (C->IsInputKeyDown(Q)) return true; return false; };
	const auto Hit = [&](std::initializer_list<FKey> All) { if (!bTyping) for (const FKey& Q : All) if (C->WasInputKeyJustPressed(Q)) return true; return false; };
	K.bEsc = Hit({ EKeys::Escape, EKeys::Gamepad_Special_Right });
	if (Page == EBellyPage::Play)
	{
		K.Move.X = (Down({ EKeys::W, EKeys::Up }) ? 1 : 0) - (Down({ EKeys::S, EKeys::Down }) ? 1 : 0);
		K.Move.Y = (Down({ EKeys::D, EKeys::Right }) ? 1 : 0) - (Down({ EKeys::A, EKeys::Left }) ? 1 : 0);
		const FVector2D Pad(C->GetInputAnalogKeyState(EKeys::Gamepad_LeftY), C->GetInputAnalogKeyState(EKeys::Gamepad_LeftX));
		if (Pad.Size() > 0.18) K.Move = Pad * (FMath::Min(1.0, (Pad.Size() - 0.18) / 0.72) / Pad.Size());
		else if (K.Move.Size() > 1.0) K.Move.Normalize();
		K.bJump = Down({ EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom });
		K.bFlop = Down({ EKeys::LeftShift, EKeys::RightShift, EKeys::LeftControl, EKeys::LeftMouseButton, EKeys::Gamepad_FaceButton_Left, EKeys::Gamepad_RightTrigger, EKeys::Gamepad_RightShoulder });
		K.bBack = Hit({ EKeys::R, EKeys::Gamepad_FaceButton_Top });
		K.bRestart = Hit({ EKeys::BackSpace, EKeys::Gamepad_Special_Left });
		K.bSkip = Hit({ EKeys::T, EKeys::Gamepad_DPad_Up });
		K.bSquawk = Hit({ EKeys::Q, EKeys::RightMouseButton, EKeys::Gamepad_FaceButton_Right });
		const UTipSettings* T = UTipSettings::Get();
		float Dx = 0.f, Dy = 0.f;
		C->GetInputMouseDelta(Dx, Dy);
		K.Look = FVector2D(Dx, Dy) * 2.2 * T->MouseSpeed;
		const FVector2D Stick(C->GetInputAnalogKeyState(EKeys::Gamepad_RightX), C->GetInputAnalogKeyState(EKeys::Gamepad_RightY));
		if (Stick.Size() > 0.2) K.Look += Stick * 190.0 * Dt * T->PadSpeed;
		if (T->bInvert) K.Look.Y = -K.Look.Y;
	}
	Keys = K;
}

// ------------------------------------------------------------------------------------------------ the slide itself

void ABellyStage::Slide(float Dt)
{
	TArray<FBellyNote> Notes;
	Left = FMath::Min(Left + Dt, 0.1);
	while (Left >= BellySim::Step)
	{
		Left -= BellySim::Step;
		FBellyInput In;
		if (Auto.Num()) { if (Auto.IsValidIndex(AutoAt)) In = Auto[AutoAt]; ++AutoAt; }
		else if (Mode == EBellyMode::Run && Page == EBellyPage::Play)
		{
			const double A = FMath::DegreesToRadians(CamYaw), Cs = FMath::Cos(A), Sn = FMath::Sin(A);
			In.Want = FVector2D(Cs * Keys.Move.X - Sn * Keys.Move.Y, Sn * Keys.Move.X + Cs * Keys.Move.Y);
			In.bJump = Keys.bJump;
			In.bFlop = Keys.bFlop;
		}
		Was = S;
		if (Mode == EBellyMode::Run && !S.bDone) NewRun.Record(S);
		BellySim::Tick(*L, S, In, &Notes);
		// behind the line somebody has put down snow, and a lot of it
		if (Mode == EBellyMode::Done) { S.V.X *= 0.978; S.V.Y *= 0.978; }
		if (S.bDone && Mode == EBellyMode::Run) { Hear(Notes); Notes.Reset(); Won(); }
	}
	Hear(Notes);
}

void ABellyStage::Hear(const TArray<FBellyNote>& Notes)
{
	UBellySave* Save = UBellySave::Get();
	for (const FBellyNote& N : Notes)
	{
		const FVector At = N.At * Cm, Under = At - S.N * 40.0;
		const float Hard = FMath::Clamp(N.Power / 14.f, 0.f, 1.f);
		switch (N.What)
		{
		case EBellyEvent::Hop: Sound->Near("jump", 0.8f, 1.05f); Me->Hop(); break;
		case EBellyEvent::Land:
			Sound->Near(Hard > 0.55f ? "land_hard" : "land_soft", 0.45f + Hard * 0.6f);
			if (N.Power > 3.f) { Me->Land(N.Power * 60.f); Fx->Steam(Under, 2 + (int32)(Hard * 6), 0.35f, 0.5f); Shake = FMath::Max(Shake, Hard * 0.35f); }
			break;
		case EBellyEvent::Kick: Sound->Near("flop", 0.9f, 1.1f); Me->Flop(); Fx->Chips(Under, 5, 2.5f, 0.05f, 0); break;
		case EBellyEvent::Dive: Sound->Near("dive", 0.8f, 1.15f); Sound->Near("whoosh", 0.6f); Me->Flop(); break;
		case EBellyEvent::Boing:
			Sound->Near("boing", 0.9f, 1.f); Sound->Near("slap", 0.7f);
			Me->Land(900.f); Fx->Steam(Under, 7, 0.45f, 0.8f); Fx->Chips(Under, 8, 3.5f, 0.06f, 0); Shake = FMath::Max(Shake, 0.35f);
			break;
		case EBellyEvent::Perfect:
			Sound->Near("boing", 1.f, 1.35f); Sound->Near("perfect", 0.9f);
			Me->Land(1200.f); Fx->Stars(Under, 16, FLinearColor(1.f, 0.75f, 0.2f), 4.f, 0.32f); Shake = FMath::Max(Shake, 0.4f);
			Pop = BellyWords::Perfect(); PopC = TipInk::Gold; PopT = 0.f;
			break;
		case EBellyEvent::Bonk:
			if (N.Power < 3.f || S.Clock - LastBonk < 0.25) break;
			LastBonk = S.Clock;
			Sound->Near(Hard > 0.5f ? "land_hard" : "slap", 0.4f + Hard * 0.6f, 0.9f); Sound->Near("slab_splash", Hard * 0.3f);
			Me->Knock(-S.V * Cm * 0.4); Fx->Chips(At, 3 + (int32)(Hard * 9), 3.f, 0.06f, 0); Shake = FMath::Max(Shake, 0.15f + Hard * 0.5f);
			if (Hard > 0.7f && FMath::FRand() < 0.4f) { Pop = BellyWords::Bonk(); PopC = TipInk::Frost; PopT = 0.f; }
			break;
		case EBellyEvent::Punch:
		{
			const FBellyPart* Q = L->Parts.IsValidIndex(N.Index) ? &L->Parts[N.Index] : nullptr;
			const bool bSeal = Q && Q->Model == TEXT("seal"), bJelly = Q && Q->Stuff == EBellyStuff::Jelly;
			Sound->Near(bSeal ? "seal" : bJelly ? "boing" : "land_hard", 1.f, bJelly ? 0.8f : 1.f);
			Sound->Near("slap", 0.8f);
			Me->Knock(S.V * Cm * 0.4); Me->Squawk(); Sound->Near("squawk", 0.8f);
			Fx->Stars(At, 9, FLinearColor(1.f, 0.9f, 0.4f), 3.5f, 0.28f);
			Shake = FMath::Max(Shake, 0.55f);
			if (Things.IsValidIndex(N.Index)) Things[N.Index].Shown = 2.f;
			break;
		}
		case EBellyEvent::Launch: Sound->Near("zip", 1.f); Sound->Near("ship_bell", 0.5f, 1.6f); Me->Squawk(); Fx->Stars(At, 12, FLinearColor(1.f, 0.55f, 0.15f), 4.f, 0.3f); Shake = FMath::Max(Shake, 0.4f); break;
		case EBellyEvent::Boost: Sound->Near("jet_start", 0.9f, 1.2f); Sound->Near("whoosh", 0.9f); Shake = FMath::Max(Shake, 0.3f); break;
		case EBellyEvent::Crack: Sound->Near("crack", 1.f); Fx->Chips(Under, 10, 2.f, 0.07f, 0); break;
		case EBellyEvent::Checkpoint:
		{
			Sound->Near("chord", 0.8f); Sound->Near("ship_bell", 0.5f, 1.3f);
			Fx->Stars(At + FVector(0, 0, 80), 18, FLinearColor(0.4f, 1.f, 0.65f), 4.5f, 0.3f);
			SameSpot = 0;
			LastSpot = -100;
			CheckAt = (float)S.Run;
			CheckT = 0.f;
			const double G = GhostTimeAt(S.Way);
			bCheckGap = G >= 0.0;
			CheckGap = bCheckGap ? (float)(S.Run - G) : 0.f;
			break;
		}
		case EBellyEvent::Fish:
			Sound->Near("eat", 0.9f); Sound->Near("coin", 0.7f, 1.2f);
			Fx->Stars(At, 14, FLinearColor(1.f, 0.7f, 0.2f), 3.f, 0.3f);
			Me->Emote("nod");
			Pop = FString::Printf(TEXT("FISH %d / 3"), FMath::CountBits(S.FishGot)); PopC = TipInk::Gold; PopT = 0.f;
			break;
		case EBellyEvent::Sign: if (L->Zones.IsValidIndex(N.Index) && S.Deaths < 25) Say(L->Zones[N.Index].Text, 5.f); break;
		case EBellyEvent::FakeFinish:
			Sound->Near("banner", 0.9f); Sound->Near("happy", 0.8f);
			Pop = TEXT("FINISH!"); PopC = TipInk::Gold; PopT = 0.f;
			Fx->Stars(At + S.V * 55.0 + FVector(0, 0, 330), 26, FLinearColor(1.f, 0.7f, 0.15f), 3.5f, 0.24f, 1.4f);
			Say(TEXT("...no. That was a sign somebody had left over. Keep going."), 5.f);
			break;
		case EBellyEvent::Finish: Fx->Stars(At + S.V * 55.0 + FVector(0, 0, 330), 36, FLinearColor(1.f, 0.7f, 0.15f), 4.5f, 0.26f, 1.8f); break;
		case EBellyEvent::Dead:
		{
			if (Mode != EBellyMode::Run) break;
			DeadT = 0.f;
			++Save->Deaths;
			++Save->Of(L->Number).Deaths;
			const int32 Here = (int32)S.Best;
			SameSpot = FMath::Abs(Here - LastSpot) < 14 ? SameSpot + 1 : 1;
			LastSpot = Here;
			Rage = FMath::Min(1.f, Rage + 0.14f);
			if (S.Death == EBellyDeath::Sea) { Fx->Splash(At, 0.8f); Sound->Near("splash_big", 1.f); }
			else if (S.Death == EBellyDeath::Squashed) { Sound->Near("calve_small", 0.9f); Sound->Near("splat", 1.f); Fx->Steam(At, 10, 0.6f); Shake = 1.f; }
			else if (S.Death == EBellyDeath::Eaten) { Sound->Near("eat", 1.f, 0.7f); Sound->Near("splash_big", 0.9f); Fx->Stars(At, 12, FLinearColor::White); Shake = 0.8f; }
			else Sound->Near("chirp_sigh", 1.f, 0.9f);
			Sound->Near("squawk", 0.8f, 0.85f + 0.3f * FMath::FRand());
			const FString Mile = BellyWords::Milestone(Save->Deaths);
			if (!Mile.IsEmpty()) { Pop = Mile; PopC = TipInk::Orange; PopT = 0.f; Sound->Near("banner", 0.7f, 0.8f); }
			// not every time: a joke that comes too often is a rule
			if (S.Deaths <= 2 || FMath::FRand() < 0.55f || SameSpot == 4) Say(BellyWords::Died(S.Death, S.Deaths, S.Best / FMath::Max(1.0, L->Length()), SameSpot), 3.4f, true);
			if (SameSpot == MercyAfter && CanSkip()) Say(TEXT("Gary offers to carry you to the next checkpoint. Press [T]. He will tell everybody."), 6.f, true);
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
	if (G->Phase == EBellyPhase::Race && G->Round != NetRound && Cover < 0.5f)
	{
		NetRound = G->Round;
		Open(G->Level, EBellyMode::Ready);
		Turn(EBellyPage::Play);
		// whoever comes late starts late
		const double Late = Now - G->GoAt;
		if (Late > 0.0) { Mode = EBellyMode::Run; S.Run = S.Clock = Late; }
	}
	if (Mode == EBellyMode::Ready && G->Phase == EBellyPhase::Race) Countdown = (float)(G->GoAt - Now);
	if (Mode == EBellyMode::Done && !bSentDone) { bSentDone = true; Boss->ServerDone(NetRound, WonTime, S.Deaths); }
	if (G->Phase == EBellyPhase::Results && Page != EBellyPage::Lobby && NetRound == G->Round && Page != EBellyPage::Result && Page != EBellyPage::Settings && Page != EBellyPage::Hats)
	{
		if (Mode == EBellyMode::Run) { Mode = EBellyMode::Done; ModeT = 5.f; }
		Turn(EBellyPage::Result);
	}
	if (G->Phase == EBellyPhase::Lobby && (Page == EBellyPage::Play || Page == EBellyPage::Result || Page == EBellyPage::Pause)) { Open(G->Level, EBellyMode::Show); Turn(EBellyPage::Lobby); }
	if (G->Phase == EBellyPhase::Lobby && Page == EBellyPage::Lobby && L->Number != G->Level && PageT > 0.3f) Open(G->Level, EBellyMode::Show);

	if ((NetT += Dt) > 0.05f)
	{
		NetT = 0.f;
		FBellyMoveNet M;
		M.P = S.P * Cm;
		M.V = (S.V + S.Carry) * Cm;
		M.N = S.N;
		M.Flags = (S.bGround ? 1 : 0) | (S.bDive ? 2 : 0) | (S.bDead ? 4 : 0) | (SquawkT > 0.f ? 8 : 0) | (Mode == EBellyMode::Show ? 0 : 16);
		M.Way = (uint16)FMath::Clamp(S.Best * 10.0, 0.0, 65535.0);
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
		FBellyBody* B = Others.FindByPredicate([Id](const FBellyBody& O) { return O.PlayerId == Id; });
		if (!B)
		{
			ATipPenguin* Free = nullptr;
			for (ATipPenguin* X : Pool) if (!Others.ContainsByPredicate([X](const FBellyBody& O) { return O.Body == X; })) { Free = X; break; }
			if (!Free) { Free = NewPenguin(); Pool.Add(Free); }
			B = &Others.AddDefaulted_GetRef();
			B->Body = Free;
			B->PlayerId = Id;
			B->Colour = -1;
		}
		if (B->Colour != P->Colour || B->Name != P->Nick) { B->Colour = P->Colour; B->Name = P->Nick; Paint(B->Body, P->Colour, P->Hat, false); }
		B->Way = P->Move.Way * 0.1;
		B->bDone = P->Result >= 0.f;
		B->Silence += Dt;
		if (P->Move.Tick != B->Tick)
		{
			if ((P->Move.Flags & 8) && B->bShown && FMath::FRand() < 0.4f) { B->Body->Squawk(); Sound->Play("squawk", B->At, 1.f, 0.9f + 0.1f * (P->Colour % 4)); }
			B->Tick = P->Move.Tick;
			B->Silence = 0.f;
			B->Vel = P->Move.V;
			const FVector To = P->Move.P;
			if (B->bFresh || FVector::DistSquared(To, B->At) > FMath::Square(700.0)) { B->At = To; B->bFresh = true; }
		}
		// between two messages it keeps sliding, and drifts to where it really is
		const FVector Goal = FVector(P->Move.P) + B->Vel * FMath::Min(B->Silence + 0.05f, 0.4f);
		B->At += B->Vel * Dt;
		B->At += (Goal - B->At) * Follow(9.f, Dt);
		const bool bShow = (P->Move.Flags & 16) && !(P->Move.Flags & 4) && B->Silence < 4.f;
		if (bShow != B->bShown) { B->bShown = bShow; B->Body->SetActorHiddenInGame(!bShow); B->bFresh = true; }
		if (bShow) ShowBody(B->Body, B->Frame, B->At / Cm, B->Vel / Cm, P->Move.N, P->Move.Flags, B->Body->GetActorRotation().Yaw, Dt, B->bFresh);
		B->bFresh = false;
	}
	for (int32 i = Others.Num() - 1; i >= 0; --i) if (Others[i].PlayerId >= 0 && !Here.Contains(Others[i].PlayerId)) { Others[i].Body->SetActorHiddenInGame(true); Others.RemoveAt(i); }
}

// ------------------------------------------------------------------------------------------------ drawing

void ABellyStage::ShowBody(ATipPenguin* B, FQuat& F, const FVector& P, const FVector& V, const FVector& N, uint8 Flags, float LookYaw, float Dt, bool bSnap)
{
	// The penguin only knows how to turn about its own upright axis. So it slides over flat ground in a frame of its own, and the frame leans
	const bool bGround = (Flags & 1) != 0;
	const FVector Up = N.GetSafeNormal(1e-6, FVector::UpVector);
	if (bSnap) F = FQuat::FindBetweenNormals(FVector::UpVector, Up);
	else
	{
		const FVector Z = F.GetUpVector(), To = FMath::Lerp(Z, Up, Follow(bGround ? 20.f : 6.f, Dt)).GetSafeNormal(1e-6, Up);
		F = FQuat::FindBetweenNormals(Z, To) * F;
		// a loop leaves it a little twisted; that is worked off on the next straight
		if (To.Z > 0.5) F = FQuat::Slerp(F, FQuat::FindBetweenNormals(FVector::UpVector, To), Follow(4.f, Dt));
		F.Normalize();
	}
	FTipBodyIn In;
	In.At = (P - Up * FBellyState::Radius) * Cm;
	In.Vel = F.UnrotateVector(V) * Cm;
	if (In.Vel.Size2D() > 120.0) In.Yaw = (float)FMath::RadiansToDegrees(FMath::Atan2(In.Vel.Y, In.Vel.X));
	else { const FVector D = F.UnrotateVector(FRotator(0, LookYaw, 0).Vector()); In.Yaw = (float)FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)); }
	In.bGround = bGround;
	In.bSlide = true;
	if (Sky) B->Daylight = 1.f;
	if (bSnap) B->Teleport(In);
	else B->Step(In, Dt);
	const FQuat Turned(FVector::UpVector, FMath::DegreesToRadians(B->GetActorRotation().Yaw));
	B->SetActorLocationAndRotation(In.At, F * Turned);
}

void ABellyStage::ShowParts(float Dt)
{
	const double Clock = FMath::Lerp(Was.Clock, S.Clock, Left / BellySim::Step);
	for (int32 i = 0; i < Things.Num(); ++i)
	{
		FThing& T = Things[i];
		const FBellyPart& Q = L->Parts[i];
		FVector At;
		FQuat Rot;
		BellySim::Pose(Q, Clock, At, Rot);
		const bool bMoves = !Q.Move.Still();
		if (T.Mesh && (bMoves || T.Shown < 0.f)) T.Mesh->SetWorldLocationAndRotation(At * Cm, Rot);
		if (T.Model)
		{
			const FQuat R = Rot * T.Turn;
			const FVector Lie = T.Shift;
			if (bMoves || T.Shown != 0.5f) T.Model->SetWorldLocationAndRotation((At + R.RotateVector(Lie)) * Cm, R);
			if (Q.Model == TEXT("orca"))
			{
				Swim(T.Model, (float)FMath::Fmod(Clock * -4.2, 1000.0), 0.42f, 0.5f, 0.12f, 0.6f, 3.4f, 1.f);
				// out and in with a splash
				const double K = Clock / Q.Move.Every + Q.Move.Phase, U = (K - FMath::FloorToDouble(K)) / 0.45;
				const bool bUp = U < 1.0;
				if (bUp != T.bHide)
				{
					T.bHide = bUp;
					if (FVector::Dist(Q.At, S.P) < 70.0) { const FVector W(Q.At.X + Q.Move.Slide.X * (bUp ? -1 : 1), Q.At.Y + Q.Move.Slide.Y * (bUp ? -1 : 1), Q.At.Z); Fx->Steam(W * Cm, 8, 0.7f, 1.6f); Sound->Play(bUp ? "leap" : "splash_big", W * Cm, 0.9f); }
				}
			}
			if (Q.Model == TEXT("seal"))
			{
				Swim(T.Model, (float)FMath::Fmod(Clock * 1.9 + i, 1000.0), 0.07f, 1.1f, 0.05f, 0.1f, 1.3f, 0.5f);
				// hit by a penguin: a wobble, no more
				if (T.Shown > 0.5f) T.Shown = FMath::Max(0.5f, T.Shown - Dt * 3.f);
				const float K = T.Shown > 0.5f ? FMath::Sin(T.Shown * 22.f) * (T.Shown - 0.5f) * 0.12f : 0.f;
				FVector Shift;
				const float Base = Fit(T.Model, Q.Half.X * 2.7, false, Shift);
				T.Model->SetWorldScale3D(FVector(Base * (1.f - K), Base * (1.f + K), Base * (1.f + K)));
			}
			if (T.Rope) { const FVector Hook = (Q.At + Q.Move.Pivot) * Cm; T.Rope->Hang(Hook, (At + Rot.GetUpVector() * Q.Half.Z * 0.75) * Cm, 0.f, 4.f); }
		}
		if (T.Mat)
		{
			float There = 1.f;
			BellySim::Solid(Q, S, &There);
			const float Broken = Q.Slot >= 0 && S.Clock - S.Touched[Q.Slot] < BellySim::CrumbleAfter ? 1.f : 0.f;
			float Flash = 0.f;
			if (Q.Stuff == EBellyStuff::Jelly)
			{
				if (T.Shown > 0.5f) T.Shown = FMath::Max(0.5f, T.Shown - Dt * 2.5f);
				Flash = T.Shown > 0.5f ? (T.Shown - 0.5f) / 1.5f : 0.f;
				const float K = FMath::Sin(T.Shown * 20.f) * Flash * 0.22f;
				T.Mesh->SetWorldScale3D(FVector(1.f + K * 0.5f, 1.f + K * 0.5f, 1.f - K));
			}
			T.Mat->SetVectorParameterValue("Live", FLinearColor(There, Broken, Flash, (float)i * 0.37f));
			T.Mesh->SetVisibility(There > 0.02f);
			if (Broken > 0.f) T.Mesh->SetWorldLocation(At * Cm + FMath::VRand() * 1.6);
			else if (Q.Slot >= 0) T.Mesh->SetWorldLocation(At * Cm);
		}
		if (T.Shown < 0.f) T.Shown = 0.5f;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	for (FMark& M : Marks)
	{
		const FBellyZone& Z = L->Zones[M.Zone];
		if (Z.Kind == EBellyZone::Checkpoint && M.Mat)
		{
			const bool bGot = S.Check >= Z.Index && Mode != EBellyMode::Show;
			M.Pulse += ((bGot ? 1.f : 0.f) - M.Pulse) * Follow(6.f, Dt);
			M.Mat->SetVectorParameterValue("Accent", FLinearColor(0.10f, 1.f, 0.35f));
			M.Mat->SetVectorParameterValue("Live", FLinearColor(1.f, M.Pulse, 0.35f + 0.45f * M.Pulse, 0.f));
		}
		else if ((Z.Kind == EBellyZone::Finish || Z.Kind == EBellyZone::FakeFinish) && M.Mat)
		{
			M.Mat->SetVectorParameterValue("Accent", FLinearColor(1.f, 0.55f, 0.08f));
			M.Mat->SetVectorParameterValue("Live", FLinearColor(1.f, 1.f, 0.55f + 0.35f * FMath::Sin((float)Now * 5.f), 0.f));
		}
		else if (Z.Kind == EBellyZone::Fish)
		{
			const bool bGot = (S.FishGot & (1u << Z.Index)) != 0;
			M.Model->Visible(!bGot);
			M.Mesh->SetVisibility(!bGot);
			M.Mesh->SetWorldLocationAndRotation(Z.At * Cm, FRotator(0, Now * 70.0, 0));
			M.Model->SetWorldLocationAndRotation((Z.At + FVector(0, 0, 0.14 * FMath::Sin(Now * 2.4 + Z.Index))) * Cm, FRotator(14.0 * FMath::Sin(Now * 1.7), Now * 110.0, 0));
			if (!bGot && FMath::FRand() < Dt * 3.f && FVector::DistSquared(Z.At, S.P) < 1600.0) Fx->Stars(Z.At * Cm + FMath::VRand() * 45.0, 1, FLinearColor(1.f, 0.8f, 0.3f), 0.4f, 0.16f, 0.8f);
		}
	}
	// wind can be seen before it can be felt
	for (const FBellyZone& Z : L->Zones)
	{
		if (Z.Kind != EBellyZone::Wind || FVector::DistSquared(Z.At, S.P) > 3600.0) continue;
		const float K = BellySim::Gust(Z, Clock);
		if (K < 0.05f) continue;
		const FVector Dir = Z.Push.GetSafeNormal();
		const int32 N = (int32)(K * 130.f * Dt + FMath::FRand());
		for (int32 i = 0; i < N; ++i)
		{
			FTipBit B;
			B.Kind = ETipBit::Puff;
			B.At = (Z.At + Z.Rot.RotateVector(FVector(FMath::FRandRange(-1.f, 1.f) * Z.Half.X, FMath::FRandRange(-0.8f, 0.6f) * Z.Half.Y, FMath::FRandRange(-0.45f, 0.35f) * Z.Half.Z))) * Cm;
			B.V = Dir * FMath::FRandRange(900.f, 1700.f) * K;
			B.Life = 0.7f; B.S0 = 5.f; B.S1 = 10.f; B.A = 0.55f; B.Pull = 0.09f;
			Fx->Emit(B);
		}
		const FVector Here = Z.At * Cm;
		Sound->Loop(LoopWind, "amb_blizzard", K * 0.9f, 1.1f, &Here, 0.2f, 0.3f);
	}
}

void ABellyStage::ShowOthers(float Dt)
{
	if (Boss->Online() && Mode != EBellyMode::Show) return;
	for (int32 i = 0; i < Others.Num(); ++i)
	{
		FBellyBody& B = Others[i];
		const FBellyGhost* G = B.Name == TEXT("You, earlier") ? &OwnRun : RivalRun;
		if (!G) continue;
		const double At = Mode == EBellyMode::Show ? ShowT : Mode == EBellyMode::Ready ? 0.0 : S.Run;
		const FBellyGhost::FSample Q = G->At(At);
		const bool bOver = At > G->Time + 1.2;
		// right on top of you there is nothing to see but fog
		const bool bShow = !(Q.Flags & 4) && !bOver && (Mode == EBellyMode::Show || FVector::Dist(FVector(Q.P), S.P) > 1.3);
		const FVector P = FVector(Q.P) * Cm;
		if (bShow != B.bShown || B.bFresh) { B.bShown = bShow; B.Body->SetActorHiddenInGame(!bShow); }
		const bool bJump = FVector::DistSquared(P, B.At) > FMath::Square(400.0);
		B.At = P;
		B.Vel = FVector(Q.V) * Cm;
		B.Way = GhostWay.Num() && G == RivalRun ? GhostWay[FMath::Clamp((int32)(At / FBellyGhost::Every), 0, GhostWay.Num() - 1)] : 0.0;
		if (bShow) ShowBody(B.Body, B.Frame, FVector(Q.P), FVector(Q.V), FVector(Q.N), Q.Flags, L->StartYaw, Dt, B.bFresh || bJump);
		B.bFresh = false;
		B.bDone = At > G->Time;
		if (B.bDone && !bRivalHome && Mode == EBellyMode::Run && G == RivalRun && G != &OwnRun)
		{
			bRivalHome = true;
			Say(FString::Printf(TEXT("%s has finished. You have not."), *B.Name), 3.5f);
		}
	}
}

void ABellyStage::ShowFans(float Dt)
{
	for (FFan& F : Fans)
	{
		const FVector Eye = Mode == EBellyMode::Show && Others.Num() ? Others[0].At : Mine;
		const double Far = FVector::Dist(F.At, EyeAt);
		F.Body->SetActorHiddenInGame(Far > 9000.0);
		if (Far > 9000.0) continue;
		F.Next -= Dt;
		if (F.Next < 0.f) { F.Next = FMath::FRandRange(2.2f, 4.5f); F.Body->Emote(Mode == EBellyMode::Run && DeadT > 0.f && S.bDead && FVector::Dist(F.At, Mine) < 2500.0 ? FName("laugh") : FName(*F.Clip)); }
		FTipBodyIn In;
		In.At = F.At;
		In.Yaw = F.Yaw;
		In.bInterest = true;
		In.Interest = Eye;
		F.Body->Step(In, Dt);
	}
}

void ABellyStage::Camera(float Dt)
{
	const UTipSettings* T = UTipSettings::Get();
	FVector2D View = GEngine && GEngine->GameViewport ? [&] { FVector2D V; GEngine->GameViewport->GetViewportSize(V); return V; }() : FVector2D(1920, 1080);
	if (View.Y > 1.0) Aspect = (float)(View.X / View.Y);
	if (Mode == EBellyMode::Show)
	{
		// strolls around whoever slides there
		FVector At, Dir(1, 0, 0);
		if (Others.Num() && Others[0].bShown) At = Others[0].At / Cm;
		else At = BellySim::OnWay(*L, FMath::Fmod(ShowT * 7.0, FMath::Max(1.0, L->Length())), &Dir);
		int32 Guess = 0;
		double Best = 1e18;
		for (int32 i = 0; i < L->Way.Num(); ++i) if (const double D = FVector::DistSquared(L->Way[i], At); D < Best) { Best = D; Guess = i; }
		BellySim::OnWay(*L, L->WayAt[Guess] + 3.0, &Dir);
		const float Want = (float)FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
		CamYaw = bFreshCam ? Want : CamYaw + Tip::Turn(CamYaw, Want) * Follow(1.1f, Dt);
		OrbitT += Dt;
		const float Yaw = CamYaw + 32.f + 24.f * FMath::Sin(OrbitT * 0.17f);
		Focus = bFreshCam ? At : FMath::Lerp(Focus, At, Follow(5.f, Dt));
		const FRotator R(-15.f + 4.f * FMath::Sin(OrbitT * 0.23f), Yaw, 0);
		// the menus are on the left, so the penguin is on the right
		const FVector Eye = Focus - R.Vector() * 8.2 + FVector(0, 0, 0.9);
		EyeAt = Eye * Cm;
		EyeRot = R + FRotator(0, -13.f, 0);
		EyeFov = 74.f;
		bFreshCam = false;
		return;
	}
	const FVector P = Mine / Cm, V = S.V + S.Carry;
	const float Speed = (float)V.Size();
	const bool bLoop = S.Loop > 0.f || S.N.Z < 0.35;
	// ---- which way
	LookIdle = Keys.Look.IsNearlyZero(0.01) ? LookIdle + Dt : 0.f;
	CamYaw = FRotator::NormalizeAxis(CamYaw + (float)Keys.Look.X);
	CamPitch = FMath::Clamp(CamPitch + (float)Keys.Look.Y, -62.f, 28.f);
	FVector Way;
	BellySim::OnWay(*L, S.Way + 4.0 + Speed * 0.35, &Way);
	if (Mode == EBellyMode::Done) { CamYaw = FRotator::NormalizeAxis(CamYaw + Dt * 38.f * FMath::Min(1.f, ModeT)); CamPitch += (-16.f - CamPitch) * Follow(2.f, Dt); }
	else if (LookIdle > 0.9f && !bLoop && !S.bDead)
	{
		FVector D = Way.GetSafeNormal2D() * 1.0;
		if (Speed > 3.f) D += V.GetSafeNormal2D() * 0.7;
		if (D.Size2D() > 0.3)
		{
			const float Want = (float)FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)), K = FMath::Clamp((LookIdle - 0.9f) * 1.5f, 0.f, 1.f);
			CamYaw = FRotator::NormalizeAxis(CamYaw + Tip::Turn(CamYaw, Want) * Follow((1.2f + FMath::Min(Speed, 18.f) * 0.16f) * K, Dt));
		}
		// looks down a slope, and down at what it falls on
		const float Slope = (float)FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Way.Z, -1.0, 1.0)));
		CamPitch += (FMath::Clamp(-15.f + Slope * 0.55f - (S.bGround ? 0.f : FMath::Clamp((float)-V.Z * 0.7f, 0.f, 11.f)), -44.f, 8.f) - CamPitch) * Follow(2.4f * FMath::Clamp((LookIdle - 0.9f) * 1.5f, 0.f, 1.f), Dt);
	}
	// ---- from where
	const FVector Want = P + FVector(0, 0, 0.75);
	if (bFreshCam) { Focus = Want; CamBack = 480.f; Fov = T->Fov * 0.88f; }
	else
	{
		const float Flat = 24.f, High = bLoop ? 24.f : S.bGround ? 15.f : 8.f;
		Focus.X += (Want.X - Focus.X) * Follow(Flat, Dt);
		Focus.Y += (Want.Y - Focus.Y) * Follow(Flat, Dt);
		Focus.Z += (Want.Z - Focus.Z) * Follow(High, Dt);
	}
	if (S.bDead) Focus = FMath::Lerp(Focus, Focus + FVector(0, 0, 1.0), Follow(1.f, Dt));
	CamBack += ((470.f + FMath::Min(Speed, 30.f) * 5.f) - CamBack) * Follow(3.f, Dt);
	const FRotator R(CamPitch, CamYaw, 0);
	FVector Eye = Focus * Cm - R.Vector() * CamBack;
	// never inside the ice
	FVector Hit = FVector::ZeroVector, N = FVector::UpVector;
	if (!S.bDead && BellySim::Below(*L, S, Eye / Cm + FVector(0, 0, 1.2), 1.9, Hit, N) && Eye.Z / Cm < Hit.Z + 0.55) Eye.Z = (Hit.Z + 0.55) * Cm;
	Eye.Z = FMath::Max(Eye.Z, 140.0);
	EyeAt = Eye;
	EyeRot = (Focus * Cm - Eye).Rotation();
	if (S.bGround && !bLoop) EyeRot.Roll = FMath::Clamp((float)FVector::DotProduct(S.N, FRotationMatrix(FRotator(0, CamYaw, 0)).GetUnitAxis(EAxis::Y)) * 9.f, -5.f, 5.f);
	// ---- in a loop it goes round with the penguin, on the inside
	LoopK = FMath::Clamp(LoopK + (bLoop && !S.bDead ? Dt * 5.f : -Dt * 3.f), 0.f, 1.f);
	if (bLoop && Speed > 1.f)
	{
		const FVector Z = S.N.GetSafeNormal(), X = (V - Z * FVector::DotProduct(V, Z)).GetSafeNormal();
		LoopEye = Z * 2.35 - X * 2.75;
		LoopRot = FRotationMatrix::MakeFromXZ(X * 3.4 - Z * 2.0, Z).ToQuat();
	}
	if (LoopK > 0.f)
	{
		const float K = LoopK * LoopK * (3.f - 2.f * LoopK);
		if (!bLoop) { LoopEye = FMath::Lerp(LoopEye, (Eye - Mine) / Cm, Follow(5.f, Dt)); LoopRot = FQuat::Slerp(LoopRot, EyeRot.Quaternion(), Follow(7.f, Dt)); }
		EyeAt = FMath::Lerp(Eye, Mine + LoopEye * Cm, K);
		EyeRot = FQuat::Slerp(EyeRot.Quaternion(), LoopRot, K).Rotator();
	}
	const float WantFov = FMath::Clamp(T->Fov * 0.88f + FMath::Max(0.f, Speed - 8.f) * 1.15f, 60.f, 122.f);
	Fov += (WantFov - Fov) * Follow(4.f, Dt);
	EyeFov = Fov;
	// ---- everything that hits you hits the camera
	Shake = FMath::Max(0.f, FMath::Max(Shake, Fx->Shake) - Dt * 1.9f);
	const float K = Shake * Shake * T->Shake * (T->bCalm ? 0.25f : 1.f), Now = (float)GetWorld()->GetTimeSeconds() * 23.f;
	EyeRot += FRotator(FMath::PerlinNoise1D(Now) * 5.f, FMath::PerlinNoise1D(Now + 40.f) * 5.f, FMath::PerlinNoise1D(Now + 90.f) * 6.f) * K;
	bFreshCam = false;
}

void ABellyStage::Around(float Dt)
{
	SeaClock += Dt;
	FTipSkyIn In;
	In.Time = L->Hour + FMath::Fmod(SeaClock, 600.0) * 0.05;
	In.Mood = L->Mood;
	In.Storm = L->Storm;
	In.Aurora = L->Aurora;
	In.Meteors = L->Meteors;
	In.Heat = L->Heat;
	In.Wind = FVector(160, 90, 0) * (1.f + L->Storm * 3.f);
	const double Wave = tip::waveHeight(EyeAt.X / Cm, EyeAt.Y / Cm, SeaClock, 1.0) * Cm;
	In.Depth = (float)(Wave - EyeAt.Z);
	Sky->Step(In, Dt);
	FTipAirIn Q;
	Q.Eye = EyeAt;
	Q.Look = EyeRot;
	Q.Wind = In.Wind;
	Q.Storm = L->Storm;
	Q.Mood = L->Mood;
	Q.Dark = 1.f - Sky->Day;
	Q.Heat = L->Heat;
	Q.Clock = SeaClock;
	Q.bUnder = In.Depth > 0.f;
	Q.Sky = Sky;
	Air->Step(Q, Dt);
	Fx->Step(Dt, SeaClock, 1.0, EyeAt);
	// the ship of the other game is far, far away
	Sea->Step(Dt, SeaClock, 1.0, EyeAt, 1.0e5, 0.0, nullptr, nullptr);

	// ---- what can be heard
	const float Speed = (float)S.V.Size();
	const bool bSliding = Mode != EBellyMode::Show && S.bGround && !S.bDead && Page != EBellyPage::Pause;
	SlideHear += ((bSliding ? FMath::Clamp(Speed / 16.f, 0.f, 1.f) : 0.f) - SlideHear) * Follow(14.f, Dt);
	if (SlideHear > 0.02f) Sound->Loop(LoopSlide, "slide_loop", SlideHear, 0.8f + SlideHear * 0.6f);
	Sound->Loop(LoopSea, "amb_sea", 0.7f);
	if (Mode != EBellyMode::Show && Speed > 9.f) Sound->Loop(LoopRush, "amb_wind", FMath::Clamp((Speed - 9.f) / 18.f, 0.f, 1.f), 1.f + Speed * 0.012f);
	if (L->Storm > 0.2f) Sound->Loop(LoopStorm, "amb_storm", L->Storm * 0.6f);
	Sound->Veil = 1.f - Cover;
	Sound->Step(EyeAt, Q.bUnder, Dt);
}

void ABellyStage::CalcCamera(float Dt, FMinimalViewInfo& Out)
{
	Out.Location = EyeAt;
	Out.Rotation = EyeRot;
	// the angle is meant for 16:9; other windows see more or less to the sides, never up and down
	Out.FOV = FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(FMath::DegreesToRadians(EyeFov * 0.5f)) * 0.5625f * Aspect)) * 2.f;
	Out.AspectRatioAxisConstraint = AspectRatio_MaintainXFOV;
	if (Sky) Sky->Lens(Out);
	if (Sea) Sea->Lens(Out);
	if (Air) Air->Lens(Out);
}

bool ABellyStage::Project(const FVector& P, FVector2f& Share, float& Metres) const
{
	const FVector Q = EyeRot.UnrotateVector(P - EyeAt);
	Metres = (float)(Q.Size() * 0.01);
	const double Ty = FMath::Tan(FMath::DegreesToRadians(EyeFov * 0.5)) * 0.5625, Tx = Ty * Aspect, X = FMath::Max(FMath::Abs(Q.X), 1.0);
	Share = FVector2f((float)(Q.Y / (X * Tx)), (float)(-Q.Z / (X * Ty)));
	return Q.X > 4.0;
}

// ------------------------------------------------------------------------------------------------ once a frame

void ABellyStage::Frame(float Dt)
{
	if (!Sky || !L) return;
	if (!bLoaded) bLoaded = TipAssets::Ready();
	Cover = bLoaded ? FMath::Max(0.f, Cover - Dt * 1.6f) : 1.f;
	ReadKeys(Dt);
	PageT += Dt;
	PopT += Dt;
	CheckT += Dt;
	SquawkT = FMath::Max(0.f, SquawkT - Dt);
	Rage = FMath::Max(0.f, Rage - Dt * 0.012f);
	if (Lines.Num()) { Lines[0].T += Dt; if (Lines[0].T > Lines[0].Long) Lines.RemoveAt(0); }

	// ---- the game stands still behind the pause page, unless others are waiting
	const bool bPlaying = Page == EBellyPage::Play || Page == EBellyPage::Result || Boss->Online();
	const float Run = bPlaying ? Dt : 0.f;
	if (Page == EBellyPage::Play)
	{
		if (Keys.bEsc) { Turn(EBellyPage::Pause); Tone("open"); }
		if (Mode == EBellyMode::Run || Mode == EBellyMode::Ready)
		{
			if (Keys.bRestart && !Boss->Online()) Restart();
			else if (Keys.bBack) Respawn();
			else if (Keys.bSkip) Skip();
		}
		if (Keys.bSquawk) { SquawkT = 0.35f; Me->Squawk(); Sound->Near("squawk", 1.f, FMath::FRandRange(0.9f, 1.15f)); }
	}
	switch (Mode)
	{
	case EBellyMode::Show:
		ShowT += Dt;
		S.Clock += Dt;
		Was = S;
		if (ShowT > (RivalRun ? RivalRun->Time + 2.5 : 45.0)) { ShowT = 0.0; S.Clock = 0.0; bFreshCam = true; }
		break;
	case EBellyMode::Ready:
	{
		if (!Boss->Online()) Countdown -= Run;
		S.Clock = -FMath::Max(0.0, (double)Countdown);
		Was.Clock = S.Clock;
		const int32 n = FMath::CeilToInt32(Countdown / 0.8f);
		if (n != CountSaid && n > 0 && n <= 3 && Cover < 0.4f) { CountSaid = n; if (Countdown > 0.75f || n == 1) Sound->Near("count", 1.f, 1.f + (3 - n) * 0.12f); }
		if (Countdown <= 0.f && Cover < 0.4f)
		{
			Mode = EBellyMode::Run;
			ModeT = 0.f;
			S.Clock = 0.0;
			Pop = TEXT("FLOP!"); PopC = TipInk::Orange; PopT = 0.f;
			Sound->Near("sail", 0.6f, 1.3f);
			Sound->Near("slide_start", 0.9f);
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
			if (DeadT > 0.85f || (DeadT > 0.22f && Keys.bJump && !S.bJumpWas)) Respawn();
			S.bJumpWas = Keys.bJump;
		}
		break;
	case EBellyMode::Done:
		Slide(Run);
		if (ModeT > 1.7f && Page == EBellyPage::Play)
		{
			if (bMarathon && L->Number < BellyLevels::Count) { const int32 Next = L->Number + 1; Open(Next, EBellyMode::Ready); }
			else if (!Boss->Online()) Turn(EBellyPage::Result);
		}
		break;
	}
	ModeT += Dt;

	// ---- the one it is all about
	const double K = FMath::Clamp(Left / BellySim::Step, 0.0, 1.0);
	const FVector P = FVector::DistSquared(Was.P, S.P) > 9.0 ? S.P : FMath::Lerp(Was.P, S.P, K);
	Mine = P * Cm;
	const bool bSee = Mode != EBellyMode::Show && !(S.bDead && S.Death != EBellyDeath::Squashed && S.Death != EBellyDeath::None && S.Death != EBellyDeath::Fell);
	Me->SetActorHiddenInGame(!bSee);
	if (bSee)
	{
		const FVector V = S.V + S.Carry;
		if (V.Size2D() > 1.2) FaceYaw = (float)FMath::RadiansToDegrees(FMath::Atan2(V.Y, V.X));
		ShowBody(Me, Frame_, P, V, S.N, (uint8)((S.bGround ? 1 : 0) | (S.bDive ? 2 : 0)), FaceYaw, bPlaying ? Dt : 0.f, bFreshBody);
		bFreshBody = false;
		if (S.bDead && S.Death == EBellyDeath::Squashed) { FlatT += Dt; Me->SetActorScale3D(FVector(1.0 + 0.5 * FMath::Min(1.f, FlatT * 12.f), 1.0 + 0.5 * FMath::Min(1.f, FlatT * 12.f), 0.16)); }
		// spray from the belly
		const float Speed = (float)S.V.Size();
		if (S.bGround && Speed > 7.f && Run > 0.f && (DustT += Dt * Speed * 0.9f) > 1.f)
		{
			DustT = 0.f;
			Fx->Steam((P - S.N * 0.36 - S.V.GetSafeNormal() * 0.4) * Cm, 1, 0.22f + Speed * 0.008f, 0.35f, FLinearColor::White, 0.30f);
			if (FMath::FRand() < 0.3f) Fx->Chips((P - S.N * 0.36) * Cm, 1, 1.6f, 0.03f, 0);
		}
		if (S.bDive && Run > 0.f) Fx->Sparks((P + FVector(0, 0, 0.3)) * Cm, 1, FLinearColor(1.f, 0.6f, 0.2f), 1.2f, 0.08f, 0.35f);
	}
	// ---- where it will come down
	if (Shade)
	{
		FVector Hit = FVector::ZeroVector, N = FVector::UpVector;
		const bool bAir = Mode != EBellyMode::Show && !S.bGround && !S.bDead && S.Air > 0.08f && BellySim::Below(*L, S, P, 14.0, Hit, N);
		Shade->SetVisibility(bAir);
		if (bAir)
		{
			const double High = P.Z - Hit.Z;
			Shade->SetWorldLocationAndRotation((Hit + N * 0.07) * Cm, FQuat::FindBetweenNormals(FVector::UpVector, N));
			Shade->SetWorldScale3D(FVector(1.0 + High * 0.12));
			ShadeMat->SetVectorParameterValue("Tint", S.bDive ? FLinearColor(1.f, 0.08f, 0.02f, 1.f) : FLinearColor(1.f, 0.30f, 0.02f, 1.f));
		}
	}
	ShowParts(Dt);
	Online(Dt);
	ShowOthers(Dt);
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
