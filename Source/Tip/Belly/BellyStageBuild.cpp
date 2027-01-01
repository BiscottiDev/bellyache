// The world of a level: ice, barriers, country, forest, stands full of penguins, and everything that is in the way.
#include "Belly/BellyStage.h"

#include "Anim/TipPenguin.h"
#include "Async/ParallelFor.h"
#include "Audio/TipSound.h"
#include "Belly/BellyMesh.h"
#include "Belly/BellyWords.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Core/Items.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Tip.h"
#include "View/TipAssets.h"
#include "View/TipFx.h"
#include "View/TipModel.h"

namespace
{
	constexpr double Cm = 100.0;
	/** How far away one can still tell a tree from another, a spectator from a stone, metres */
	constexpr double SeeTrees = 620.0, SeeCrowd = 420.0;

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
}

// ------------------------------------------------------------------------------------------------ parts of it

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
	// where there is no air, everybody wears a goldfish bowl. Ghosts do not breathe
	B->Bowl(L && L->World == EBellyWorld::Moon && !bGhost);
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

UMaterialInstanceDynamic* ABellyStage::NewMat()
{
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(TipAssets::Mat(TEXT("M_Race")), this);
	M->SetVectorParameterValue("Top", L->IceTop);
	M->SetVectorParameterValue("Deep", L->IceDeep);
	M->SetVectorParameterValue("Accent", FLinearColor(1.f, 0.30f, 0.05f, 1.f));
	M->SetVectorParameterValue("Place", FLinearColor((float)L->World, (float)L->Lap, 0.f, 0.f));
	M->SetVectorParameterValue("Edge", BellyMesh::Glow(*L, 0.0));
	for (int32 i = 0; i < 8; ++i) if (L->Holes.IsValidIndex(i)) M->SetVectorParameterValue(*FString::Printf(TEXT("Hole%d"), i), FLinearColor((float)L->Holes[i].At.X, (float)L->Holes[i].At.Y, (float)L->Holes[i].Z, (float)L->Holes[i].R));
	Mats.Add(M);
	return M;
}

UProceduralMeshComponent* ABellyStage::NewMesh(const FBellyGeo& G, UMaterialInstanceDynamic* M, bool bShadow)
{
	UProceduralMeshComponent* C = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetMobility(EComponentMobility::Movable);
	C->SetupAttachment(RootComponent);
	C->SetCastShadow(bShadow);
	C->RegisterComponent();
	G.Show(C);
	C->SetMaterial(0, M);
	Made.Add(C);
	return C;
}

UInstancedStaticMeshComponent* ABellyStage::NewCrowd(UStaticMesh* Mesh, const TArray<FTransform>& At, double Far, bool bShadow, bool bMany)
{
	UInstancedStaticMeshComponent* C = bMany ? NewObject<UHierarchicalInstancedStaticMeshComponent>(this, NAME_None, RF_Transient) : NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	C->SetStaticMesh(Mesh);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetMobility(EComponentMobility::Movable);
	C->SetupAttachment(RootComponent);
	C->SetCastShadow(bShadow);
	C->SetCullDistances((int32)(Far * 0.8 * Cm), (int32)(Far * Cm));
	C->InstancingRandomSeed = L->Number * 17 + Made.Num();
	C->RegisterComponent();
	C->AddInstances(At, false, true);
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

float ABellyStage::Fit(UTipModel* M, double Size, FVector& Shift) const
{
	const UStaticMesh* Mesh = M->GetStaticMesh();
	if (!Mesh) { Shift = FVector::ZeroVector; return 1.f; }
	const FBox B = Mesh->GetBoundingBox();
	const FVector D = B.GetSize() / Cm;
	const double K = Size / FMath::Max(FMath::Max3(D.X, D.Y, D.Z), 0.01);
	Shift = -B.GetCenter() / Cm * K;
	return (float)K;
}

void ABellyStage::Clear()
{
	for (UActorComponent* C : Made) if (C) C->DestroyComponent();
	Made.Reset();
	Mats.Reset();
	Things.Reset();
	Gates.Reset();
	Tribunes.Reset();
	Wheels.Reset();
	Balloons.Reset();
	Flyers.Reset();
	Chimneys.Reset();
	Shells.Reset();
	Masts.Reset();
	OnlyNight.Reset();
	Stumps.Reset();
	bStumps = false;
	NightMat = HaloMat = CurtainMat = nullptr;
	Beams.Reset();
	Vents.Reset();
	Swimmers.Reset();
	for (FFan& F : Fans) if (F.Body) F.Body->SetActorHiddenInGame(true);
	Fans.Reset();
	Others.Reset();
	Ranks.Reset();
	for (ATipPenguin* P : Pool) if (P) P->SetActorHiddenInGame(true);
	Rings = Trails = nullptr;
	MyTrail.All.Reset();
	Ice = nullptr;
	if (Fx) Fx->Clear();
	if (Sound) Sound->Hush();
}

// ------------------------------------------------------------------------------------------------ all of it

void ABellyStage::Build()
{
	const double Began = FPlatformTime::Seconds();
	Clear();
	Line = FBellyLine();
	Line.Make(*L);
	if (Me) Me->Bowl(L->World == EBellyWorld::Moon);
	BuildBends();
	BuildPosts();
	Ice = NewMat();
	FLinearColor Lit[6], Deep[6], Hue[6];
	for (int32 i = 0; i < 6; ++i) { Lit[i] = L->IceTop; Deep[i] = L->IceDeep; Hue[i] = FMath::Lerp(L->IceTop, L->IceDeep, 0.5f); }
	Fx->Palette(Lit, Deep, Hue);
	if (L->Day.Num()) BellyMesh::Masts(*L, Masts);

	// ---- the track, and the country it runs through
	{
		TArray<BellyMesh::FPiece> Pieces;
		BellyMesh::Track(*L, Line, Pieces);
		BellyMesh::Land(*L, Pieces);
		if (Masts.Num()) ParallelFor(Pieces.Num(), [&](int32 k) { BellyMesh::Shine(Masts, Pieces[k].G); }, EParallelForFlags::Unbalanced);
		for (const BellyMesh::FPiece& P : Pieces) if (!P.G.Empty()) NewMesh(P.G, Ice, P.bShadow);
		FBellyGeo G;
		BellyMesh::Boards(*L, G);
		BellyMesh::Shine(Masts, G);
		if (!G.Empty()) NewMesh(G, Ice);
	}
	const double Half = FPlatformTime::Seconds();
	// ---- the forest
	{
		// or what grows, or lies around, where no tree could
		struct FWild { const TCHAR* Mesh[4]; float Size[4]; FLinearColor Look, Hue, Hue2; };
		const auto Wild = [](EBellyWorld W) -> FWild
		{
			switch (W)
			{
			case EBellyWorld::Cave: return { { TEXT("spike_0"), TEXT("spike_1"), TEXT("spike_2"), TEXT("spike_3") }, { 1.f, 0.8f, 0.55f, 0.65f }, FLinearColor(1.f, 1.f, 0.f), FLinearColor(0.12f, 0.62f, 1.f), FLinearColor(0.62f, 0.22f, 1.f) };
			case EBellyWorld::Fire: return { { TEXT("stone_0"), TEXT("stone_1"), TEXT("basalt_0"), TEXT("basalt_1") }, { 1.f, 1.f, 2.1f, 2.6f }, FLinearColor(0.f, 1.f, 0.55f), FLinearColor(0.080f, 0.068f, 0.066f), FLinearColor(0.40f, 0.41f, 0.44f) };
			case EBellyWorld::Deep: return { { TEXT("kelp_0"), TEXT("kelp_1"), TEXT("kelp_2"), TEXT("kelp_3") }, { 1.f, 0.8f, 0.26f, 0.34f }, FLinearColor(2.f, 1.f, 0.f), FLinearColor(0.16f, 0.26f, 0.045f), FLinearColor(0.36f, 0.25f, 0.050f) };
			default: return { { TEXT("stone_0"), TEXT("stone_1"), TEXT("stone_2"), TEXT("stone_3") }, { 1.f, 1.f, 0.7f, 1.2f }, FLinearColor(0.f, 0.f, 0.75f), FLinearColor(0.23f, 0.225f, 0.22f), FLinearColor(0.30f, 0.292f, 0.28f) };
			}
		};
		const bool bPines = L->World == EBellyWorld::Snow;
		const FWild What = Wild(L->World);
		TArray<FTransform> At[4];
		FRandomStream R(L->Number * 77);
		for (const FBellyLevel::FTree& T : L->Trees)
		{
			const float Wide = T.High * R.FRandRange(0.88f, 1.12f);
			if (!bPines)
			{
				const float K = What.Size[T.Kind & 3];
				const FVector Size(Wide * K, Wide * K * R.FRandRange(0.85f, 1.15f), T.High * K);
				At[T.Kind & 3].Add(FTransform(FRotator(R.FRandRange(-6.f, 6.f), R.FRandRange(0.f, 360.f), R.FRandRange(-6.f, 6.f)), (T.At - FVector(0, 0, 0.1)) * Cm, Size));
				continue;
			}
			At[T.Kind & 3].Add(FTransform(FRotator(R.FRandRange(-3.f, 3.f), R.FRandRange(0.f, 360.f), R.FRandRange(-3.f, 3.f)), (T.At - FVector(0, 0, 0.25)) * Cm, FVector(Wide, Wide, T.High)));
		}
		UMaterialInstanceDynamic* Pines = nullptr;
		if (L->Leaf.A > 0.f)
		{
			Pines = UMaterialInstanceDynamic::Create(TipAssets::Mat(TEXT("M_Pine")), this);
			Pines->SetVectorParameterValue("Leaf", L->Leaf);
			Mats.Add(Pines);
		}
		if (!bPines)
		{
			Pines = UMaterialInstanceDynamic::Create(TipAssets::Mat(TEXT("M_Wild")), this);
			Pines->SetVectorParameterValue("Look", What.Look);
			Pines->SetVectorParameterValue("Hue", What.Hue);
			Pines->SetVectorParameterValue("Hue2", What.Hue2);
			Mats.Add(Pines);
		}
		for (int32 k = 0; k < 4; ++k) if (At[k].Num())
		{
			UInstancedStaticMeshComponent* C = NewCrowd(TipAssets::Mesh(bPines ? FString::Printf(TEXT("pine_%d"), k) : FString(What.Mesh[k])), At[k], SeeTrees, true, true);
			if (Pines) C->SetMaterial(0, Pines);
		}
	}
	// ---- people who paid for this
	for (int32 i = 0; i < L->Stands.Num(); ++i)
	{
		FBellyGeo G;
		TArray<FTransform> Seats;
		BellyMesh::Stand(L->Stands[i], L->Number * 40 + i, L->World, G, Seats);
		// they sit in the light, or they would not see what they paid for
		for (FLinearColor& C : G.C) C.A = L->Stands[i].bSnow ? 0.40f : 0.62f;
		NewMesh(G, Ice);
		FTribune& T = Tribunes.AddDefaulted_GetRef();
		T.At = L->Stands[i].At;
		T.Mat = UMaterialInstanceDynamic::Create(TipAssets::Mat(TEXT("M_Crowd")), this);
		Mats.Add(T.Mat);
		NewCrowd(TipAssets::Mesh(TEXT("crowd")), Seats, SeeCrowd, false, false)->SetMaterial(0, T.Mat);
	}
	// ---- arches. Each has lamps of its own
	for (int32 c = 0; c < L->Checks.Num(); c += L->Gate)
	{
		FBellyGeo G;
		BellyMesh::Arch(*L, L->Checks[c], BellySigns::Find(c ? TEXT("checkpoint") : TEXT("start")), c == 0, G);
		FGate& Q = Gates.AddDefaulted_GetRef();
		Q.Check = c;
		Q.Mat = NewMat();
		Q.Mesh = NewMesh(G, Q.Mat);
		const FBellySpot Foot = BellySim::OnWay(*L, L->Checks[c]);
		Q.At = Foot.C + FVector(0, 0, c ? 7.0 : 7.4);
		Q.F = FVector(Foot.F.X, Foot.F.Y, 0.0).GetSafeNormal();
	}
	// ---- everything that is in the way
	for (const FBellyPart& Q : L->Parts)
	{
		FThing& T = Things.AddDefaulted_GetRef();
		T.Model = NewModel(Q.Model);
		T.Model->State(0.f, 1.f, 0.1f, 0.f);
		const double Size = (Q.Model == TEXT("orca") ? 4.4 : Q.Half.X * (Q.Model == TEXT("seal") ? 2.7 : 2.15)) * Q.ModelScale;
		T.Scale = Fit(T.Model, Size, T.Shift);
		T.Model->SetWorldScale3D(FVector(T.Scale));
		// what lies on the ground lies on the ground
		if (Q.ModelShift.Z != 0.0 && T.Model->GetStaticMesh()) T.Shift.Z = Q.ModelShift.Z - T.Model->GetStaticMesh()->GetBoundingBox().Min.Z / Cm * T.Scale;
		T.Turn = Q.ModelTurn.Quaternion();
	}
	// ---- and everything that helps
	{
		FBellyGeo Pads, Tin, Hoop;
		Tin.Tin(0.56, 1.16);
		Hoop.Ring(0.92, 0.055, EBellyLook::Lamp, FLinearColor(1.f, 0.55f, 0.04f));
		for (int32 i = 0; i < L->Zones.Num(); ++i)
		{
			const FBellyZone& Z = L->Zones[i];
			if (Z.Kind == EBellyZone::Boost) Pads.Sheet(*L, Z.At, Z.Rot, Z.Half.X, Z.Half.Y, EBellyLook::Boost, nullptr, Z.Least > 0.f ? 1.f : 0.f);
			if (Z.Kind != EBellyZone::Beans && Z.Kind != EBellyZone::Fish) continue;
			FThing& T = Things.AddDefaulted_GetRef();
			T.Zone = i;
			T.Mesh = NewMesh(Z.Kind == EBellyZone::Beans ? Tin : Hoop, Ice, Z.Kind == EBellyZone::Beans);
			if (Z.Kind == EBellyZone::Beans) continue;
			T.Model = NewModel(TEXT("find_herring"));
			FVector Shift;
			T.Model->SetWorldScale3D(FVector(Fit(T.Model, 1.45, Shift)));
			T.Model->State(0.f, 1.f, 0.f, 1.f);
		}
		if (!Pads.Empty()) NewMesh(Pads, Ice, false);
	}
	// ---- far away, in the sea: bigger ice than ours
	if (L->World == EBellyWorld::Snow)
	{
		FRandomStream R(L->Number * 991);
		const FVector2D Wide((L->Land.W - 1) * L->Land.Cell * 0.5, (L->Land.H - 1) * L->Land.Cell * 0.5), Mid = L->Land.Low + Wide;
		for (int32 i = 0; i < 16; ++i)
		{
			const double A = UE_DOUBLE_TWO_PI * (i + R.FRandRange(-0.3f, 0.3f)) / 16.0, Rad = R.FRandRange(45.f, 150.f), Out = R.FRandRange(60.f, 700.f) + Rad;
			const FVector2D D(FMath::Cos(A), FMath::Sin(A));
			// as far as the land goes in this direction, and then some
			const double Edge = FMath::Min(Wide.X / FMath::Max(FMath::Abs(D.X), 1e-3), Wide.Y / FMath::Max(FMath::Abs(D.Y), 1e-3));
			const FVector2D At = Mid + D * (Edge + Out);
			FBellyGeo G;
			G.Berg(Rad, Rad * R.FRandRange(0.5f, 0.95f), L->Number * 31 + i);
			NewMesh(G, Ice, false)->SetWorldLocationAndRotation(FVector(At.X, At.Y, 0) * Cm, FRotator(0, R.FRandRange(0.f, 360.f), 0));
		}
	}
	BuildNight();
	BuildWorld();
	BuildTrails();
	Loaded = L->Number;
	UE_LOG(LogTip, Display, TEXT("level %d, %s: built in %.2f s (track and country %.2f), %d trees, %d parts of the picture"), L->Number, *L->Name, FPlatformTime::Seconds() - Began, Half - Began, L->Trees.Num(), Made.Num());
}