#include "View/TipAir.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Tip.h"
#include "View/TipAssets.h"
#include "View/TipIce.h"
#include "View/TipSky.h"

ATipAir::ATipAir()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>("Root");
	static const TCHAR* const Names[] = { TEXT("Snow"), TEXT("Far"), TEXT("Motes") };
	for (int32 i = 0; i < Num; ++i)
	{
		UStaticMeshComponent* C = Cards[i] = CreateDefaultSubobject<UStaticMeshComponent>(Names[i]);
		C->SetupAttachment(RootComponent);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->bAffectDynamicIndirectLighting = false;
		C->bAffectDistanceFieldLighting = false;
		C->bVisibleInRayTracing = false;
		C->SetBoundsScale(100.f);
		C->SetTranslucentSortPriority(4 + i);
		C->SetVisibility(false);
	}
}

void ATipAir::Step(const FTipAirIn& In, float Dt)
{
	if (!Mats[0])
	{
		for (int32 i = 0; i < Num; ++i)
		{
			Cards[i]->SetStaticMesh(TipAssets::Mesh(TEXT("flakes")));
			Mats[i] = UMaterialInstanceDynamic::Create(TipAssets::Mat(TEXT("M_Flakes")), this);
			Cards[i]->SetMaterial(0, Mats[i]);
		}
		Glass = UMaterialInstanceDynamic::Create(TipAssets::Mat(TEXT("M_Lens")), this);
		EyeWas = In.Eye;
	}
	if (In.Berg && In.Berg->Volumes.Light) for (UMaterialInstanceDynamic* M : Mats) M->SetTextureParameterValue("Light", In.Berg->Volumes.Light.Get());

	// how the world rushes past; a jump of the camera is not a movement
	const FVector Step = In.Eye - EyeWas;
	EyeWas = In.Eye;
	const FVector Now = Step.Size() < 900.0 ? Step * 0.01 / FMath::Max(Dt, 1e-3f) : FVector::ZeroVector;
	Speed += (Now - Speed) * Tip::Follow(9.f, Dt);

	const float B = Tip::Smooth(In.Storm, 0.f, 1.f), H = Tip::Smooth(In.Heat, 0.f, 1.f);
	const FVector Wind = In.Wind * 0.01;
	const double T = In.Clock;
	// a little snow every now and then, a lot of it in a storm
	const float Some = (float)FMath::Clamp((FMath::Sin(T / 61.0 + 0.8) + FMath::Sin(T / 37.0 + 2.0) * 0.6 - 0.75) * 1.6, 0.0, 1.0);
	const float Quiet = (In.Mood == 0 || In.Mood == 2) && In.World == 0 ? Tip::Smooth(Some, 0.f, 1.f) * 0.17f * (1.f - H) : 0.f;
	Snowing = FMath::Max(Quiet, B);
	static const struct { float Kind, Amount, Fall, Sway, Size; } Of[] = { { 4, 0.80f, 0.16f, 1.f, 0.034f }, { 1, 0.55f, -0.75f, 1.6f, 0.030f }, { 4, 1.f, 0.10f, 1.3f, 0.040f }, { 2, 0.42f, 0.55f, 1.4f, 0.042f }, { 3, 0.70f, 0.05f, 2.2f, 0.045f } };
	auto M = Of[FMath::Clamp(In.Mood, 0, 4)];
	// not everywhere is it snow
	switch (In.World)
	{
	case 1: M = { 4, 1.f, 0.35f, 0.8f, 0.040f }; break;                                      // rime that comes off the ceiling
	case 2: M = { 1, 0.95f, -1.10f, 1.9f, 0.034f }; break;
	case 3: M = { In.Dark > 0.6f ? 3.f : 6.f, In.Dark > 0.6f ? 0.85f : 0.80f, In.Dark > 0.6f ? -0.05f : -0.90f, 1.5f, In.Dark > 0.6f ? 0.040f : 0.052f }; break;
	case 4: M = { 4, 0.30f, 0.02f, 0.3f, 0.030f }; break;
	case 5: M = { 4, 1.f, 0.30f, 1.2f, 0.042f }; break;
	default: break;
	}

	struct FSet { FVector Vel, Box; float Size, Kind, Show, Near, Share, Sway; } L[Num];
	const float Gust = (float)FMath::Clamp(Wind.Size() / 17.0, 0.4, 1.3);
	L[Snow] = { FVector(Wind.X, Wind.Y, -FMath::Lerp(1.25f, 4.6f, B)), FVector(30, 30, 20), FMath::Lerp(0.017f, 0.021f, B), 0.f, 1.f, 1.6f, FMath::Max(Quiet, B), 1.f - 0.7f * B };
	L[Far] = { FVector(Wind.X * 1.15, Wind.Y * 1.15, -3.4), FVector(90, 90, 40), 0.075f, 5.f, B * 0.8f * Gust, 11.f, B, 0.3f };
	// ash, and what sinks slowly through the sea: always there, never much
	if (In.World == 2) L[Snow] = { FVector(Wind.X, Wind.Y, -0.7), FVector(30, 30, 20), 0.017f, 7.f, 1.f, 1.6f, 0.16f, 1.6f };
	if (In.World == 3) L[Snow] = { FVector(0.25, 0.14, -0.10), FVector(34, 34, 22), 0.016f, 5.f, 0.55f, 1.4f, 0.34f, 1.8f };
	L[Motes] = { FVector(Wind.X * 0.3, Wind.Y * 0.3, -M.Fall), FVector(22, 22, 14), M.Size * 0.62f, M.Kind, 1.f - B, 0.9f, M.Amount * (M.Kind == 4.f ? 0.30f : 0.16f), M.Sway };
	for (int32 i = 0; i < Num; ++i)
	{
		const FSet& S = L[i];
		Drift[i] += S.Vel * Dt;
		for (int32 a = 0; a < 3; ++a) Drift[i][a] = FMath::Fmod(Drift[i][a], S.Box[a] * 20.0);
		const bool bShow = (!In.bUnder || In.World == 3) && S.Show > 0.01f && S.Share * Density > 0.002f;
		Cards[i]->SetVisibility(bShow);
		if (!bShow) continue;
		Cards[i]->SetWorldLocation(In.Eye);
		const FVector Past = S.Vel - Speed * 0.75;
		Mats[i]->SetVectorParameterValue("Box", FLinearColor((float)S.Box.X, (float)S.Box.Y, (float)S.Box.Z, S.Size));
		Mats[i]->SetVectorParameterValue("Cam", FLinearColor((float)In.Eye.X * 0.01f, (float)In.Eye.Y * 0.01f, (float)In.Eye.Z * 0.01f, (float)FMath::Fmod(T, 3600.0)));
		Mats[i]->SetVectorParameterValue("Kind", FLinearColor(S.Kind, S.Show, S.Near, S.Share * Density));
		Mats[i]->SetVectorParameterValue("Drift", FLinearColor((float)Drift[i].X, (float)Drift[i].Y, (float)Drift[i].Z, S.Sway));
		// a: lower than this there is none of it
		Mats[i]->SetVectorParameterValue("Vel", FLinearColor((float)Past.X, (float)Past.Y, (float)Past.Z, In.World >= 3 ? -1.0e5f : 0.f));
	}

	bLens = In.Frost > 0.004f || In.Water > 0.004f || In.Rush > 0.004f || In.Streaks > 0.004f;
	if (bLens)
	{
		FLinearColor C = In.Sky ? In.Sky->AmbientUp + In.Sky->LightColour * 0.35f : FLinearColor::White;
		const float Top = FMath::Max3(C.R, C.G, C.B);
		C = Top > 1e-4f ? C * (1.f / Top) : FLinearColor::White;
		Glass->SetVectorParameterValue("Lens", FLinearColor(In.Frost, In.Water, 0.f, 0.f));
		Glass->SetVectorParameterValue("Rush", FLinearColor(In.Rush, In.Streaks, In.RushAt.X, In.RushAt.Y));
		Glass->SetVectorParameterValue("Tint", FLinearColor(FMath::Lerp(C.R, 1.f, 0.35f), FMath::Lerp(C.G, 1.f, 0.35f), FMath::Lerp(C.B, 1.f, 0.35f), FMath::Clamp(1.f - In.Dark * 0.8f, 0.f, 1.f)));
	}
}

void ATipAir::Lens(FMinimalViewInfo& Out) const
{
	if (bLens && Glass) { Out.PostProcessSettings.AddBlendable(Glass.Get(), 1.f); Out.PostProcessBlendWeight = 1.f; }
}
