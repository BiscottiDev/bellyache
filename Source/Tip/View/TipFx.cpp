#include "View/TipFx.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/Config.h"
#include "DynamicMeshBuilder.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialRenderProxy.h"
#include "PrimitiveSceneProxy.h"
#include "SceneManagement.h"
#include "SceneView.h"
#include "Tip.h"
#include "View/TipAssets.h"
#include "View/TipIce.h"
#include "View/TipSea.h"

// ---------------------------------------------------------------- pictures that face the camera

namespace
{
	class FTipSpriteProxy final : public FPrimitiveSceneProxy
	{
	public:
		FTipSpriteProxy(const UTipSprites* C) : FPrimitiveSceneProxy(C), Material(C->GetMaterial(0)->GetRenderProxy()), Seen(C->GetMaterial(0)->GetRelevance_Concurrent(GetScene().GetShaderPlatform())) { bWillEverBeLit = false; }
		virtual SIZE_T GetTypeHash() const override { static size_t Unique; return reinterpret_cast<size_t>(&Unique); }
		virtual uint32 GetMemoryFootprint() const override { return sizeof(*this) + (uint32)List.GetAllocatedSize(); }
		virtual bool CanBeOccluded() const override { return false; }
		virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
		{
			FPrimitiveViewRelevance R;
			R.bDrawRelevance = IsShown(View) && List.Num() > 0;
			R.bDynamicRelevance = true;
			R.bRenderInMainPass = true;
			Seen.SetPrimitiveViewRelevance(R);
			return R;
		}
		virtual void GetDynamicMeshElements(const TArray<const FSceneView*>& Views, const FSceneViewFamily&, uint32 Map, FMeshElementCollector& Collector) const override
		{
			for (int32 v = 0; v < Views.Num(); ++v)
			{
				if (!(Map & (1 << v)) || !List.Num()) continue;
				const FSceneView& View = *Views[v];
				const FVector3f Right(View.GetViewRight()), Up(View.GetViewUp()), Ahead(View.GetViewDirection()), Eye(View.ViewMatrices.GetViewOrigin());
				FDynamicMeshBuilder B(View.GetFeatureLevel(), 4, 0, false);
				B.ReserveVertices(List.Num() * 4);
				B.ReserveTriangles(List.Num() * 2);
				static const float Qx[4] = { -1, 1, 1, -1 }, Qy[4] = { -1, -1, 1, 1 };
				for (const FTipSprite& S : List)
				{
					const FVector3f To = (S.At - Eye).GetSafeNormal();
					FVector3f X, Y;
					float Wx = S.Size, Wy = S.Size;
					const FVector3f Flat = S.Pull - To * FVector3f::DotProduct(S.Pull, To);
					const float L = Flat.Size();
					if (L > 1e-3f)
					{
						Y = Flat / L;
						X = FVector3f::CrossProduct(Y, To).GetSafeNormal();
						Wx *= 1.f - FMath::Min(0.55f, L * 0.5f);
						Wy *= 1.f + FMath::Min(4.f, L);
					}
					else
					{
						const float C = FMath::Cos(S.Turn), D = FMath::Sin(S.Turn);
						X = Right * C + Up * D;
						Y = Up * C - Right * D;
					}
					const float Most = FMath::Max3(1.f, FMath::Max(S.Colour.R, S.Colour.G), S.Colour.B);
					const FColor Paint = FLinearColor(S.Colour.R / Most, S.Colour.G / Most, S.Colour.B / Most, S.Colour.A).ToFColor(false);
					int32 I = 0;
					for (int32 k = 0; k < 4; ++k)
					{
						FDynamicMeshVertex V;
						V.Position = S.At + X * (Qx[k] * Wx) + Y * (Qy[k] * Wy);
						V.TextureCoordinate[0] = FVector2f(Qx[k], Qy[k]);
						V.TextureCoordinate[1] = FVector2f(S.Kind, S.Age);
						V.TextureCoordinate[2] = FVector2f(S.Seed, S.Share);
						V.TextureCoordinate[3] = FVector2f(S.Size, Most);
						V.TangentX = X;
						V.TangentZ = -To;
						V.TangentZ.Vector.W = 127;
						V.Color = Paint;
						const int32 J = B.AddVertex(V);
						if (k == 0) I = J;
					}
					B.AddTriangle(I, I + 1, I + 2);
					B.AddTriangle(I, I + 2, I + 3);
				}
				B.GetMesh(FMatrix::Identity, Material, SDPG_World, true, false, v, Collector);
			}
		}
		void Take(TArray<FTipSprite>&& New) { List = MoveTemp(New); }
	private:
		const FMaterialRenderProxy* Material;
		FMaterialRelevance Seen;
		TArray<FTipSprite> List;
	};
}

UTipSprites::UTipSprites()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCastShadow(false);
	bUseAsOccluder = false;
	SetUsingAbsoluteLocation(true);
	SetUsingAbsoluteRotation(true);
	TranslucencySortPriority = 5;
}

UMaterialInterface* UTipSprites::GetMaterial(int32) const { return TipAssets::Mat(TEXT("M_Sprite")); }
FPrimitiveSceneProxy* UTipSprites::CreateSceneProxy() { return GetMaterial(0) ? new FTipSpriteProxy(this) : nullptr; }

void UTipSprites::Draw(TArray<FTipSprite>&& Sprites)
{
	if (!Sprites.Num() && !bWas) return;
	bWas = Sprites.Num() > 0;
	Now = MoveTemp(Sprites);
	MarkRenderDynamicDataDirty();
}

void UTipSprites::SendRenderDynamicData_Concurrent()
{
	Super::SendRenderDynamicData_Concurrent();
	if (!SceneProxy) return;
	ENQUEUE_RENDER_COMMAND(TipSprites)([P = static_cast<FTipSpriteProxy*>(SceneProxy), L = MoveTemp(Now)](FRHICommandListImmediate&) mutable { P->Take(MoveTemp(L)); });
	Now.Reset();
}

// ---------------------------------------------------------------- the system

namespace
{
	constexpr int32 Most = 4200;
	constexpr float Cm = 100.f;
	float Any(float A, float B) { return FMath::FRandRange(A, B); }
	FVector Ball(float LowZ = -1.f)
	{
		const float A = Any(0, UE_TWO_PI), U = Any(LowZ, 1.f), Q = FMath::Sqrt(FMath::Max(0.f, 1.f - U * U));
		return FVector(FMath::Cos(A) * Q, FMath::Sin(A) * Q, U);
	}
	struct FLook { FLinearColor A, B, Light; float Start, Spread, Glow; };
	// colours of the streams: core, edge, light they throw
	const FLook Looks[] = {
		{ FLinearColor(1.00f, 0.78f, 0.55f), FLinearColor(1.00f, 0.36f, 0.12f), FLinearColor(2.6f, 1.15f, 0.5f), 0.045f, 0.62f, 1.f },
		{ FLinearColor(1.00f, 0.66f, 0.34f), FLinearColor(1.00f, 0.22f, 0.04f), FLinearColor(3.4f, 1.4f, 0.45f), 0.045f, 0.66f, 1.4f },
		{ FLinearColor(0.72f, 0.90f, 1.00f), FLinearColor(0.06f, 0.28f, 1.00f), FLinearColor(1.2f, 2.2f, 4.4f), 0.030f, 0.44f, 1.f },
		{ FLinearColor(1.00f, 0.80f, 0.36f), FLinearColor(1.00f, 0.20f, 0.02f), FLinearColor(5.4f, 2.2f, 0.5f), 0.050f, 0.78f, 1.f },
		{ FLinearColor(0.86f, 0.98f, 1.00f), FLinearColor(0.10f, 0.70f, 1.00f), FLinearColor(1.0f, 4.2f, 5.2f), 0.050f, 0.26f, 1.f },
		{ FLinearColor(1.00f, 0.96f, 0.78f), FLinearColor(1.00f, 0.55f, 0.06f), FLinearColor(6.0f, 4.0f, 1.2f), 0.080f, 0.34f, 1.f },
		{ FLinearColor(1.00f, 0.98f, 0.94f), FLinearColor(1.00f, 0.30f, 0.03f), FLinearColor(8.0f, 5.0f, 2.0f), 0.070f, 0.34f, 1.f },
		{ FLinearColor(1.00f, 0.82f, 0.50f), FLinearColor(1.00f, 0.40f, 0.08f), FLinearColor(2.4f, 1.35f, 0.5f), 0.16f, 0.85f, 0.8f },
		{ FLinearColor(1.00f, 1.00f, 1.00f), FLinearColor(0.70f, 0.88f, 1.00f), FLinearColor(0, 0, 0), 0.42f, 1.55f, 1.f },
		{ FLinearColor(1.00f, 0.78f, 0.55f), FLinearColor(1.00f, 0.36f, 0.12f), FLinearColor(1.8f, 0.8f, 0.35f), 0.035f, 0.55f, 0.8f },
	};
}

ATipFx::ATipFx()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>("Root");
	Sprites = CreateDefaultSubobject<UTipSprites>("Sprites");
	Sprites->SetupAttachment(RootComponent);
	for (int32 i = 0; i < 6; ++i) { Lits[i] = FLinearColor(0.5f, 0.8f, 1.f); Deeps[i] = FLinearColor(0.05f, 0.35f, 0.75f); Hues[i] = FLinearColor(0.15f, 0.55f, 1.f); }
}

void ATipFx::Palette(const FLinearColor (&Lit6)[6], const FLinearColor (&Deep6)[6], const FLinearColor (&Hue6)[6])
{
	for (int32 i = 0; i < 6; ++i) { Lits[i] = Lit6[i]; Deeps[i] = Deep6[i]; Hues[i] = Hue6[i]; }
}

void ATipFx::Clear()
{
	Bits.Reset();
	Targets.Reset();
	for (auto& S : Streams) if (S.Value.Mesh) { S.Value.Mesh->SetVisibility(false); Spare.Add(S.Value.Mesh); }
	Streams.Reset();
	Shake = 0.f;
}

void ATipFx::Emit(const FTipBit& In)
{
	if (Bits.Num() >= Most) return;
	FTipBit& B = Bits.Add_GetRef(In);
	B.Seed = Any(0.f, 9.f);
	if (B.Turn == 0.f) B.Turn = Any(0.f, UE_TWO_PI);
	if (B.Kind == ETipBit::Chip || B.Kind == ETipBit::Coin) { B.Axis = Ball(); B.Q = FQuat(Ball(), Any(0.f, 6.f)); }
}

void ATipFx::Step(float Dt, double Clock, double Swell, const FVector& Eye)
{
	Now = Clock;
	SwellNow = Swell;
	EyeAt = Eye;
	Shake = FMath::Max(0.f, Shake - Dt * (0.8f + Shake * 1.6f));
	if (!Solids.Num())
	{
		for (int32 i = 0; i < 5; ++i)
		{
			UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
			C->SetStaticMesh(TipAssets::Mesh(i < 4 ? FString::Printf(TEXT("ice_chip_%d"), i) : FString(TEXT("coin"))));
			C->SetMaterial(0, TipAssets::Mat(i < 4 ? TEXT("M_Chip") : TEXT("M_Coin")));
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->NumCustomDataFloats = i < 4 ? 6 : 0;
			C->bUseAttachParentBound = false;
			C->SetupAttachment(RootComponent);
			C->RegisterComponent();
			Solids.Add(C);
		}
		for (int32 i = 0; i < 12; ++i)
		{
			UPointLightComponent* L = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
			L->SetMobility(EComponentMobility::Movable);
			L->SetCastShadows(false);
			L->IntensityUnits = ELightUnits::Unitless;
			L->bUseInverseSquaredFalloff = false;
			L->LightFalloffExponent = 3.f;
			L->SetVisibility(false);
			L->SetupAttachment(RootComponent);
			L->RegisterComponent();
			Lamps.Add(L);
		}
	}

	TArray<FTipSprite> Out;
	Out.Reserve(Bits.Num());
	TArray<FTransform> Moves[5];
	TArray<float> Paint[4];
	int32 Arrived[64];
	int32 NArrived = 0;
	for (int32 i = 0; i < Bits.Num();)
	{
		FTipBit& B = Bits[i];
		if (B.Delay > 0.f) { B.Delay -= Dt; ++i; continue; }
		B.T += Dt;
		bool bDead = B.T >= B.Life;
		if (B.Target > 0 && !bDead)
		{
			const FVector* To = Targets.Find(B.Target);
			if (!To) bDead = true;
			else
			{
				// drawn in ever faster
				const float U = FMath::Min(1.f, B.T / B.Life);
				const FVector D = *To - B.At;
				const double L = FMath::Max(D.Size(), 0.1), Sp = (3.f + 26.f * U * U) * Cm;
				B.V += (D / L * Sp - B.V) * FMath::Min(1.f, Dt * (2.f + 16.f * U));
				if (L < 32.0 + Sp * Dt) { bDead = true; if (NArrived < 64) Arrived[NArrived++] = B.Target; }
			}
		}
		else { B.V.Z -= B.Fall * Cm * Dt; B.V *= FMath::Exp(-B.Drag * Dt); }
		B.At += B.V * Dt;
		B.Turn += B.Spin * Dt;
		if (B.Kind == ETipBit::Paper) { const float W = FMath::Min(1.f, B.T) * 95.f * Dt; B.At += FVector(FMath::Sin(B.T * 4.1f + B.Seed * 9.f) * W, FMath::Cos(B.T * 3.3f + B.Seed * 7.f) * W, 0.0); }        // it does not know where it wants to go
		if (B.bSplash && B.V.Z < 0.0 && B.At.Z < 60.0 && B.At.Z < tip::waveHeight(B.At.X * 0.01, B.At.Y * 0.01, Now, SwellNow) * 100.0)
		{
			bDead = true;
			if (Sea && FMath::FRand() < 0.5f) Sea->Drop(B.At, 0.12f + B.S0 * 0.012f, 0.05f);
		}
		if (B.bBounce && !bDead && B.T > 0.06f && Solid && (((i + GFrameCounter) & 1) == 0))
		{
			FVector N;
			if (Solid(B.At, N))
			{
				const double Into = FVector::DotProduct(B.V, N);
				if (Into < 0.0) { B.V = (B.V - N * Into * 1.35) * 0.62; B.At += N * 4.0; B.Spin *= 0.5f; }
				if (B.Kind == ETipBit::Drop) bDead = true;
			}
		}
		if (bDead) { Bits.RemoveAtSwap(i, EAllowShrinking::No); continue; }
		const float T = B.T / B.Life;
		if (B.Kind == ETipBit::Chip || B.Kind == ETipBit::Coin)
		{
			B.Q = FQuat(B.Axis, B.Spin * Dt) * B.Q;
			float S = B.S0 * FMath::Min(1.f, (1.f - T) * 4.f) * (B.Kind == ETipBit::Coin ? 0.01f : 0.085f);      // the splinters are about 12 cm long
			if (B.Kind == ETipBit::Coin) S *= (float)FMath::Clamp(FVector::Dist(B.At, Eye) / 170.0, 0.22, 1.0);     // right before the eye they would hide everything
			const int32 k = B.Kind == ETipBit::Coin ? 4 : (int32)(B.Seed * 7.f) & 3;
			Moves[k].Add(FTransform(B.Q, B.At, FVector(S)));
			if (k < 4) { const FLinearColor &A = Lits[B.Layer], &D = Deeps[B.Layer]; Paint[k].Append({ A.R, A.G, A.B, D.R, D.G, D.B }); }
			++i;
			continue;
		}
		FTipSprite& S = Out.AddDefaulted_GetRef();
		const bool bSoft = B.Kind == ETipBit::Puff || B.Kind == ETipBit::Fire || B.Kind == ETipBit::Smoke;
		const float Grow = bSoft ? 1.f - (1.f - T) * (1.f - T) : T;
		float A = B.A;
		if (bSoft) A *= FMath::Min(1.f, T * 9.f) * FMath::Pow(1.f - T, 0.8f);
		else if (B.Kind == ETipBit::Glow || B.Kind == ETipBit::Star) A *= FMath::Min(1.f, (1.f - T) * 2.2f);
		else A *= FMath::Min(1.f, (1.f - T) * 6.f);
		S.At = FVector3f(B.At);
		S.Size = FMath::Lerp(B.S0, B.S1, Grow);
		if (B.Kind == ETipBit::Drop || B.Kind == ETipBit::Bubble) S.Size = FMath::Min(S.Size, (float)FVector::Dist(B.At, Eye) * 0.02f);      // no glass marbles right before the eye
		S.Pull = B.Pull > 0.f ? FVector3f(B.V * (B.Pull * 0.01)) : FVector3f::ZeroVector;
		S.Turn = B.Turn;
		S.Colour = FLinearColor(B.C.R, B.C.G, B.C.B, A);
		S.Kind = (float)B.Kind;
		S.Age = B.T;
		S.Seed = B.Seed;
		S.Share = T;
		++i;
	}
	Out.Append(Once);
	Once.Reset();
	const FVector3f E(Eye);
	Out.Sort([&E](const FTipSprite& A, const FTipSprite& B) { return FVector3f::DistSquared(A.At, E) > FVector3f::DistSquared(B.At, E); });
	Sprites->Draw(MoveTemp(Out));
	for (int32 k = 0; k < 5; ++k)
	{
		UInstancedStaticMeshComponent* C = Solids[k];
		const int32 Had = C->GetInstanceCount(), Want = Moves[k].Num();
		if (!Had && !Want) continue;
		if (Had > Want) { TArray<int32> Gone; for (int32 j = Had - 1; j >= Want; --j) Gone.Add(j); C->RemoveInstances(Gone, true); }
		else if (Had < Want) { TArray<FTransform> New(Moves[k].GetData() + Had, Want - Had); C->AddInstances(New, false, true); }
		if (Want) C->BatchUpdateInstancesTransforms(0, Moves[k], true, false, true);
		if (k < 4) for (int32 j = 0; j < Want; ++j) C->SetCustomData(j, TArrayView<const float>(&Paint[k][j * 6], 6), false);
		C->MarkRenderStateDirty();
	}
	if (OnArrive) for (int32 k = 0; k < NArrived; ++k) OnArrive(Arrived[k]);

	for (auto It = Streams.CreateIterator(); It; ++It)
	{
		FStream& S = It.Value();
		Shape(S, Dt);
		if (S.K < 0.01f && S.Seen > 0.f) { S.Mesh->SetVisibility(false); Spare.Add(S.Mesh); It.RemoveCurrent(); }
	}

	Lit.Sort([](const FLit& A, const FLit& B) { return A.Rank > B.Rank; });
	for (int32 i = 0; i < Lamps.Num(); ++i)
	{
		const bool bOn = i < Lit.Num();
		if (Lamps[i]->IsVisible() != bOn) Lamps[i]->SetVisibility(bOn);
		if (!bOn) continue;
		const float Bright = FMath::Max3(Lit[i].C.R, Lit[i].C.G, Lit[i].C.B);
		Lamps[i]->SetWorldLocation(Lit[i].At);
		Lamps[i]->SetAttenuationRadius(Lit[i].R * Cm);
		Lamps[i]->SetLightColor(Lit[i].C / FMath::Max(Bright, 1e-3f), false);
		Lamps[i]->SetIntensity(Bright * 1.4f);
	}
	Lit.Reset();
}

void ATipFx::Dot(const FVector& At, float Size, const FLinearColor& C, float Kind, float Seed)
{
	if (FVector::DistSquared(At, EyeAt) > FMath::Square(40000.0)) return;
	FTipSprite& S = Once.AddDefaulted_GetRef();
	S.At = FVector3f(At);
	S.Size = Size;
	S.Pull = FVector3f::ZeroVector;
	S.Turn = 0.f;
	S.Colour = FLinearColor(C.R, C.G, C.B, 1.f);
	S.Kind = Kind;
	S.Age = (float)FMath::Fmod(Now, 1000.0);
	S.Seed = Seed;
	S.Share = 0.f;
}
void ATipFx::Light(const FVector& At, float Radius, const FLinearColor& C, bool bInIce)
{
	const float D = (float)FVector::Dist(At, EyeAt) / Cm;
	if (D > 130.f) return;
	Lit.Add({ At, Radius, C, C.GetLuminance() * Radius * Radius / (4.f + D * D) });
	if (bInIce && Berg) Berg->Shine(At, Radius, C);
}

// ---------------------------------------------------------------- streams

void ATipFx::Stream(int32 Id, ETipStream Kind, const FVector& From, const FVector& To, float Radius, float Power, bool bOpen, float Thin)
{
	FStream* S = Streams.Find(Id);
	if (!S)
	{
		S = &Streams.Add(Id);
		if (Spare.Num()) S->Mesh = Spare.Pop();
		else
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
			C->SetStaticMesh(TipAssets::Mesh(TEXT("stream")));
			C->SetMaterial(0, TipAssets::Mat(TEXT("M_Stream")));
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			C->SetupAttachment(RootComponent);
			C->SetTranslucentSortPriority(6);
			C->RegisterComponent();
			S->Mesh = C;
		}
		S->Mesh->SetVisibility(true);
		S->Lag = To;
		S->Seed = Any(0.f, 9.f);
		S->Open = bOpen ? 1.f : 0.f;
	}
	S->Kind = Kind;
	S->bOpen = bOpen;
	S->Thin = Thin;
	S->From = From;
	S->To = To;
	S->Radius = Radius;
	S->Power = Power;
	S->Seen = 0.f;
}

void ATipFx::Shape(FStream& S, float Dt)
{
	const FLook& L = Looks[(int32)S.Kind];
	const bool bOn = S.Seen <= 0.f;
	S.Seen += Dt;
	S.K += ((bOn ? 1.f : 0.f) - S.K) * Tip::Follow(bOn ? 16.f : 11.f, Dt);
	// air and flames need time to get there: the far end trails behind when you turn
	const float Quick = S.Kind == ETipStream::Plasma || S.Kind == ETipStream::Sunbeam || S.Kind == ETipStream::Sun || S.Kind == ETipStream::Lamp ? 60.f : S.Kind == ETipStream::Geyser ? 30.f : 13.f;
	S.Lag += (S.To - S.Lag) * Tip::Follow(Quick, Dt);
	const FVector Way = S.To - S.From, Bend = (S.Lag - S.To).GetClampedToMaxSize(Way.Size() * 0.35);
	const double Long = FMath::Max(Way.Size(), 1.0);
	// close to a wall it stays slim: nobody should stand inside of it
	const float Wide = S.Radius * L.Spread * (0.6f + 0.4f * S.K), Limit = L.Start + (float)Long * 0.01f * 0.20f, R1 = S.Kind == ETipStream::Geyser || S.Kind == ETipStream::Lamp ? Wide : Limit * (1.f - FMath::Exp(-Wide / Limit));
	UStaticMeshComponent* C = S.Mesh;
	C->SetWorldLocationAndRotation(S.From + Way * 0.5, FQuat::Identity);
	C->SetWorldScale3D(FVector(Long * 0.01 + R1 * 2.f));
	auto Set = [C](int32 i, float A, float B, float D, float E) { C->SetCustomPrimitiveDataVector4(i, FVector4(A, B, D, E)); };
	Set(0, (float)Way.X, (float)Way.Y, (float)Way.Z, L.Start * Cm * S.Thin);
	Set(4, (float)Bend.X, (float)Bend.Y, (float)Bend.Z, R1 * Cm);
	S.Open += ((S.bOpen ? 1.f : 0.f) - S.Open) * Tip::Follow(14.f, Dt);
	Set(8, L.A.R, L.A.G, L.A.B, (float)(int32)S.Kind + 0.4f * S.Open);
	Set(12, L.B.R, L.B.G, L.B.B, S.K * S.Power * L.Glow);
	Set(16, S.Seed, (float)S.From.X, (float)S.From.Y, (float)S.From.Z);
	if (!bOn || S.K < 0.1f) return;

	// ---- what comes with it
	const FVector Dir = Way / Long;
	const float Near = (float)FVector::Dist(S.From, EyeAt) / Cm;
	const float Flick = 0.85f + 0.15f * FMath::Sin((float)FMath::Fmod(Now, 100.0) * 31.f + S.Seed * 7.f);
	if (L.Light.R > 0.f && Near < 110.f)
	{
		Light(S.To - Dir * FMath::Min(Long * 0.12, 60.0), 3.0f + S.Radius * 2.6f, L.Light * (Flick * S.K * 0.8f));
		if (Berg) Berg->Shine(S.To + Dir * 35.0, 1.2f + S.Radius * 1.5f, L.Light * (Flick * S.K * 0.55f));
	}
	if (Near > 60.f) return;
	const float Few = (Near < 3.f ? 1.f : 0.5f) * Density;
	const FVector Side = FVector::CrossProduct(Dir, FMath::Abs(Dir.Z) > 0.9 ? FVector::ForwardVector : FVector::UpVector).GetSafeNormal(), Up = FVector::CrossProduct(Side, Dir);
	auto Along = [&](float U, float Wide) { const float A = Any(0, UE_TWO_PI), Q = Wide * FMath::Sqrt(Any(0.f, 1.f)); return S.From + Way * U + Bend * (U * U) + (Side * FMath::Cos(A) + Up * FMath::Sin(A)) * (Q * Cm); };
	auto Often = [&](float PerSecond) { return FMath::FRand() < Dt * PerSecond * Few; };
	switch (S.Kind)
	{
	case ETipStream::Flame:
	case ETipStream::Torch:
	{
		const bool bBlue = S.Kind == ETipStream::Torch;
		const float V = bBlue ? 13.f : 10.f;
		for (int32 n = 0; n < 3; ++n) if (Often(bBlue ? 24.f : 40.f))
		{
			FTipBit B;
			B.Kind = ETipBit::Fire;
			B.At = S.From + Dir * Any(6.f, 20.f);
			B.V = (Dir * V + Ball() * (bBlue ? 0.35f : 1.0f)) * Cm * Any(0.8f, 1.1f);
			B.Life = FMath::Clamp((float)Long / Cm / V, 0.12f, bBlue ? 0.45f : 0.75f) * Any(0.85f, 1.25f);
			B.S0 = 3.f; B.S1 = (bBlue ? 13.f : 34.f) * (0.6f + S.Radius * 0.6f);
			B.C = bBlue ? FLinearColor(0.25f, 0.65f, 2.6f) : FLinearColor(3.4f, 1.5f, 0.35f);
			B.A = bBlue ? 0.35f : 0.55f; B.Spin = Any(-3.f, 3.f); B.Fall = bBlue ? 0.f : -3.f;
			Emit(B);
		}
		if (Often(bBlue ? 10.f : 16.f)) Sparks(Along(1.f, S.Radius * 0.3f) - Dir * 6.0, 1, L.B * 1.3f, 3.f, 0.03f, 0.5f);
		break;
	}
	case ETipStream::Plasma:
	case ETipStream::Sunbeam:
	case ETipStream::Sun:
		for (int32 n = 0; n < 2; ++n) if (Often(26.f))
		{
			FTipBit B;
			B.Kind = ETipBit::Glow;
			B.At = Along(Any(0.05f, 0.95f), 0.05f + S.Radius * 0.12f);
			B.V = Dir * Any(2.f, 9.f) * Cm + Ball() * 40.0;
			B.Life = Any(0.25f, 0.6f); B.S0 = Any(1.2f, 3.f); B.S1 = 0.2f; B.C = L.B * 4.f; B.Pull = 0.12f;
			Emit(B);
		}
		if (Often(14.f)) Sparks(S.To - Dir * 6.0, 1, L.B * 1.3f, 4.f, 0.035f, 0.5f);
		break;
	case ETipStream::Geyser:
		if (Often(26.f))
		{
			FTipBit B;
			B.At = Along(Any(0.f, 0.15f), 0.4f); B.V = Dir * Any(8.f, 13.f) * Cm + Ball() * 60.0; B.Life = Any(0.8f, 1.4f); B.S0 = 40.f; B.S1 = Any(120.f, 220.f); B.A = 0.42f; B.Drag = 0.5f; B.Spin = Any(-1.5f, 1.5f);
			Emit(B);
		}
		break;
	default:
		// hot air: only what it carries along gives it away
		if (Often(14.f * S.Power))
		{
			const float V = Any(8.f, 12.f);
			FTipBit B;
			B.At = S.From + Dir * 8.0; B.V = (Dir * V + Ball() * 0.35f) * Cm; B.Life = FMath::Clamp((float)Long / Cm / V, 0.1f, 0.6f); B.S0 = 2.f; B.S1 = (0.08f + S.Radius * 0.24f) * Cm; B.C = FLinearColor(1.15f, 0.86f, 0.70f); B.A = 0.13f; B.Spin = Any(-3.f, 3.f);
			Emit(B);
		}
	}
}

// ---------------------------------------------------------------- recipes

void ATipFx::Steam(const FVector& At, int32 N, float S, float Up, const FLinearColor& C, float A)
{
	for (int32 i = 0; i < N; ++i) if (FMath::FRand() < Density)
	{
		FTipBit B;
		B.At = At + FVector(Any(-0.2f, 0.2f), Any(-0.2f, 0.2f), Any(-0.1f, 0.2f)) * S * Cm;
		B.V = FVector(Any(-0.5f, 0.5f), Any(-0.5f, 0.5f), Any(0.5f, 1.f) * Up) * Cm;
		B.Life = Any(1.1f, 2.3f); B.S0 = S * 0.35f * Cm; B.S1 = S * Any(1.2f, 2.f) * Cm; B.C = C; B.A = A; B.Drag = 0.7f; B.Spin = Any(-0.5f, 0.5f);
		Emit(B);
	}
}

void ATipFx::Drops(const FVector& At, const FVector& N, int32 Num, int32 Slot, int32 Layer, float S)
{
	for (int32 i = 0; i < Num; ++i) if (FMath::FRand() < Density)
	{
		FTipBit B;
		B.Kind = ETipBit::Drop;
		B.At = At + Ball() * Any(0.f, 30.f);
		B.V = (N * Any(1.f, 3.6f) + FVector(Any(-2.f, 2.f), Any(-2.f, 2.f), Any(0.5f, 3.2f))) * Cm;
		B.Life = Any(0.55f, 1.05f); B.S0 = B.S1 = S * Any(0.25f, 0.75f) * Cm; B.C = Hues[FMath::Clamp(Layer, 0, 5)]; B.Fall = Slot > 0 ? 0.f : 14.f; B.Target = Slot; B.Pull = 0.07f; B.bSplash = B.bBounce = Slot <= 0;
		Emit(B);
	}
}

void ATipFx::Drip(const FVector& At, int32 Layer)
{
	FTipBit B;
	B.Kind = ETipBit::Drop; B.At = At; B.V = FVector(Any(-0.6f, 0.6f), Any(-0.6f, 0.6f), Any(-0.5f, 1.f)) * Cm; B.Life = 1.6f; B.S0 = B.S1 = Any(1.6f, 3.4f); B.C = Hues[FMath::Clamp(Layer, 0, 5)]; B.Fall = 14.f; B.Pull = 0.10f; B.bSplash = B.bBounce = true;
	Emit(B);
}

void ATipFx::Chips(const FVector& At, int32 N, float Speed, float S, int32 Layer)
{
	for (int32 i = 0; i < N; ++i) if (FMath::FRand() < Density)
	{
		const FVector D = Ball(-0.3f);
		FTipBit B;
		B.Kind = ETipBit::Chip; B.At = At + D * 30.0; B.V = (D * Speed * Any(0.3f, 1.f) + FVector(0, 0, 1.5)) * Cm; B.Life = Any(1.1f, 2.6f); B.S0 = S * Cm * FMath::Pow(Any(0.25f, 1.1f), 1.6f) * 1.3f; B.Fall = 15.f; B.Spin = Any(-14.f, 14.f); B.Layer = FMath::Clamp(Layer, 0, 5); B.bSplash = B.bBounce = true;
		Emit(B);
	}
}

void ATipFx::Sparks(const FVector& At, int32 N, const FLinearColor& C, float Speed, float S, float Life)
{
	for (int32 i = 0; i < N; ++i) if (FMath::FRand() < Density)
	{
		FTipBit B;
		B.Kind = ETipBit::Glow; B.At = At; B.V = (Ball() * Speed * Any(0.3f, 1.f) + FVector(0, 0, 1)) * Cm; B.Life = Life * Any(0.5f, 1.2f); B.S0 = S * Any(0.3f, 0.8f) * Cm; B.S1 = 0.f; B.C = C * 5.f; B.Fall = 6.f; B.Drag = 1.5f; B.Pull = 0.05f; B.bBounce = true;
		Emit(B);
	}
}

void ATipFx::Stars(const FVector& At, int32 N, const FLinearColor& C, float Speed, float S, float Life)
{
	for (int32 i = 0; i < N; ++i)
	{
		FTipBit B;
		B.Kind = ETipBit::Star; B.At = At; B.V = (Ball(-0.6f) * Speed * Any(0.3f, 1.f) + FVector(0, 0, 1)) * Cm; B.Life = Life * Any(0.5f, 1.3f); B.S0 = S * Any(0.3f, 0.9f) * Cm; B.S1 = S * 0.1f * Cm; B.C = C * 2.6f; B.Fall = 1.2f; B.Drag = 1.6f; B.Spin = Any(-1.f, 1.f); B.Turn = Any(-0.3f, 0.3f);
		Emit(B);
	}
}

void ATipFx::Coins(const FVector& At, int32 N, int32 Slot)
{
	// a handful of finds at once is a shower, not a wall of gold
	int32 Flying = 0;
	for (const FTipBit& B : Bits) Flying += B.Kind == ETipBit::Coin ? 1 : 0;
	N = FMath::Min(N, FMath::Max(2, 30 - Flying));
	for (int32 i = 0; i < N; ++i)
	{
		FTipBit B;
		B.Kind = ETipBit::Coin; B.At = At + FVector(Any(-0.2f, 0.2f), Any(-0.2f, 0.2f), Any(0.f, 0.3f)) * Cm; B.V = FVector(Any(-1.8f, 1.8f), Any(-1.8f, 1.8f), Any(3.f, 5.5f)) * Cm; B.Life = Slot > 0 ? Any(0.6f, 0.95f) : Any(1.1f, 1.8f); B.S0 = Any(85.f, 115.f); B.Fall = 13.f; B.Target = Slot; B.Delay = i * 0.028f; B.Spin = Any(9.f, 20.f); B.bSplash = B.bBounce = Slot <= 0;
		Emit(B);
	}
}

void ATipFx::Splash(const FVector& At, float P)
{
	if (Sea) { Sea->Drop(At, 0.45f + P * 1.7f, 0.35f + P * 0.6f); Sea->Drop(At, 0.3f + P * 0.8f, 0.2f + P * 0.3f); }
	const float Y = (float)tip::waveHeight(At.X * 0.01, At.Y * 0.01, Now, SwellNow) * Cm;
	const int32 N = (int32)((10.f + P * 60.f) * Density);
	for (int32 i = 0; i < N; ++i)
	{
		const float A = Any(0, UE_TWO_PI), Q = Any(0.f, 0.4f + P * 1.2f), Out = Any(0.4f, 2.2f) * (1.f + P * 2.2f);
		FTipBit B;
		B.Kind = ETipBit::Drop; B.At = FVector(At.X + FMath::Cos(A) * Q * Cm, At.Y + FMath::Sin(A) * Q * Cm, Y + 5.f); B.V = FVector(FMath::Cos(A) * Out, FMath::Sin(A) * Out, Any(2.f, 5.f) * (0.7f + P * 1.8f)) * Cm; B.Life = 2.2f; B.S0 = B.S1 = Any(2.2f, 6.f) * (1.f + P); B.C = FLinearColor(0.45f, 0.80f, 0.95f); B.Fall = 14.f; B.Pull = 0.05f; B.bSplash = true;
		Emit(B);
	}
	for (int32 i = 0; i < 4 + P * 12; ++i)
	{
		FTipBit B;
		B.At = FVector(At.X + Any(-1.f, 1.f) * P * Cm, At.Y + Any(-1.f, 1.f) * P * Cm, Y + 15.f); B.V = FVector(Any(-1.f, 1.f), Any(-1.f, 1.f), Any(1.5f, 4.5f) * (0.5f + P)) * Cm; B.Life = Any(0.5f, 1.1f); B.S0 = (0.2f + P * 0.4f) * Cm; B.S1 = (0.6f + P * 2.f) * Cm; B.A = 0.55f; B.Fall = 4.f; B.Drag = 1.f; B.Spin = Any(-1.f, 1.f);
		Emit(B);
	}
}

void ATipFx::Bubbles(const FVector& At, int32 N, float S)
{
	for (int32 i = 0; i < N; ++i)
	{
		FTipBit B;
		B.Kind = ETipBit::Bubble; B.At = At + Ball() * 25.0; B.V = FVector(Any(-0.3f, 0.3f), Any(-0.3f, 0.3f), Any(0.8f, 1.8f)) * Cm; B.Life = Any(0.7f, 1.8f); B.S0 = S * Any(0.25f, 1.f) * Cm; B.S1 = B.S0 * 1.4f; B.C = FLinearColor(0.7f, 0.95f, 1.f); B.A = 0.9f;
		Emit(B);
	}
}

void ATipFx::Flash(const FVector& At, float S0, float S1, const FLinearColor& C, float Life)
{
	FTipBit B;
	B.Kind = ETipBit::Glow; B.At = At; B.Life = Life; B.S0 = S0 * Cm; B.S1 = S1 * Cm; B.C = C;
	Emit(B);
	Light(At, S1 * 2.f + 3.f, C * 0.8f);
}

void ATipFx::Boom(const FVector& At, float Rm, int32 Layer)
{
	Sparks(At, 40, FLinearColor(1.f, 0.5f, 0.12f), 9.f + Rm * 2.f, 0.12f, 0.9f);
	Steam(At, 10, Rm * 0.9f, 3.f);
	Chips(At, 34, 7.f + Rm * 1.6f, 0.2f + Rm * 0.05f, Layer);
	for (int32 i = 0; i < 22 * Density; ++i)
	{
		const FVector D = Ball(-0.6f);
		FTipBit B;
		B.Kind = ETipBit::Fire; B.At = At; B.V = (D * Rm * Any(1.2f, 3.6f) + FVector(0, 0, 1)) * Cm; B.Life = Any(0.35f, 0.95f); B.S0 = Rm * 25.f; B.S1 = Rm * Any(55.f, 100.f); B.C = FLinearColor(4.2f, 1.7f, 0.4f); B.A = 0.9f; B.Drag = 2.6f; B.Spin = Any(-2.f, 2.f); B.Fall = -1.5f;
		Emit(B);
	}
	for (int32 i = 0; i < 8 * Density; ++i)
	{
		FTipBit B;
		B.Kind = ETipBit::Smoke; B.At = At + Ball() * Rm * 30.0; B.V = (Ball(0.f) * Rm * Any(0.4f, 1.2f) + FVector(0, 0, 1.5)) * Cm; B.Life = Any(1.2f, 2.4f); B.S0 = Rm * 40.f; B.S1 = Rm * Any(90.f, 150.f); B.C = FLinearColor(0.16f, 0.15f, 0.16f); B.A = 0.35f; B.Drag = 1.2f; B.Spin = Any(-0.6f, 0.6f); B.Delay = 0.08f;
		Emit(B);
	}
	Flash(At, Rm * 0.6f, Rm * 2.1f, FLinearColor(4.2f, 2.1f, 0.6f), 0.24f);
	Rumble(0.35f);
}
