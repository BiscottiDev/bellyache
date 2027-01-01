// The night, and what one sees from far away: lamps, a wheel that turns, a castle, chimneys, balloons, fireworks.
#include "Belly/BellyStage.h"

#include "Audio/TipSound.h"
#include "Belly/BellyMesh.h"
#include "Components/SpotLightComponent.h"
#include "Game/TipSettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Tip.h"
#include "View/TipAssets.h"
#include "View/TipFx.h"
#include "View/TipSky.h"

using Tip::Follow;
using Tip::Smooth;

namespace
{
	constexpr double Cm = 100.0;
	/** Light below a mast, in lux, and how far away real lights do it, metres */
	constexpr float LampLux = 1.7f, LampFar = 150.f;
	const FLinearColor LampHue(1.f, 0.60f, 0.27f);

}

float ABellyStage::Dark() const { return Sky ? 1.f - Sky->Day : 0.f; }

void ABellyStage::BuildNight()
{
	NightMat = NewMat();
	HaloMat = UMaterialInstanceDynamic::Create(TipAssets::Mat(TEXT("M_Halo")), this);
	Mats.Add(HaloMat);
	// ---- masts, a dozen to a piece
	for (int32 a = 0; a < Masts.Num(); a += 12)
	{
		FBellyGeo Steel, Lamp, Halo, Beam;
		for (int32 i = a; i < FMath::Min(Masts.Num(), a + 12); ++i) BellyMesh::Mast(Masts[i], i, Steel, Lamp, Halo, Beam);
		NewMesh(Steel, Ice);
		NewMesh(Lamp, NightMat, false);
		for (const FBellyGeo* G : { &Halo, &Beam })
		{
			UProceduralMeshComponent* C = NewMesh(*G, HaloMat, false);
			C->SetBoundsScale(1.3f);
			C->SetVisibility(false);
			OnlyNight.Add(C);
		}
	}
	// ---- what stands in the country
	FBellyGeo Walls, Lamps;
	int32 Seed1 = 0, Many1 = 0;
	FVector Was1 = FVector::ZeroVector;
	// a dozen neighbours make one piece of the picture
	const auto Flush = [&] { if (!Walls.Empty()) NewMesh(Walls, Ice); if (!Lamps.Empty()) NewMesh(Lamps, NightMat, false); Walls = Lamps = FBellyGeo(); Many1 = 0; };
	for (const FBellyLevel::FMark& M : L->Marks)
	{
		++Seed1;
		if (Many1 >= 12 || (Many1 && FVector::Dist2D(M.At, Was1) > 260.0)) Flush();
		const FQuat Rot(FVector::UpVector, FMath::DegreesToRadians(M.Yaw));
		FBellyGeo G, P;
		if (M.Kind == TEXT("wheel"))
		{
			FBellyGeo Frame;
			const double R = M.Size - 3.0;
			BellyMesh::Wheel(R, G, Frame);
			const FVector Hub = M.At + FVector(0, 0, R + 3.0);
			Frame.Move(Rot, Hub);
			for (FLinearColor& C : Frame.C) C.A = 0.5f;
			NewMesh(Frame, Ice);
			FWheel& W = Wheels.AddDefaulted_GetRef();
			W.At = Hub;
			W.Yaw = FMath::DegreesToRadians(M.Yaw);
			W.R = R;
			W.Mesh = NewMesh(G, Ice);
			for (int32 i = 0; i < 16; ++i) { FBellyGeo Q; BellyMesh::Cabin(i, Q); for (FLinearColor& C : Q.C) C.A = 0.6f; W.Cabins.Add(NewMesh(Q, Ice)); }
		}
		else if (M.Kind == TEXT("castle"))
		{
			BellyMesh::Castle(G, P);
			G.Move(Rot, M.At);
			P.Move(Rot, M.At);
			NewMesh(G, Ice);
			Lamps.Append(P);
		}
		else if (M.Kind == TEXT("balloon"))
		{
			BellyMesh::Balloon(M.Size, L->Number * 13 + Seed1, G);
			FBalloon& B = Balloons.AddDefaulted_GetRef();
			B.At = M.At;
			B.Yaw = M.Yaw;
			B.Size = M.Size;
			B.Next = FMath::FRandRange(1.f, 9.f);
			B.Mesh = NewMesh(G, Ice, false);
		}
		else if (M.Kind == TEXT("flyer"))
		{
			BellyMesh::Scenery(TEXT("plane"), 1.7, Seed1, L->World, G, P);
			// it does not sit on its tail up there
			G.Move(FQuat(FVector(0, 1, 0), -0.17), FVector(0, 0, -2.4));
			FFlyer& F = Flyers.AddDefaulted_GetRef();
			F.At = M.At;
			F.R = M.Size;
			F.Phase = FMath::DegreesToRadians(M.Yaw);
			F.Speed = 24.0 + 5.0 * (Seed1 % 3);
			F.Mesh = NewMesh(G, Ice);
		}
		else if (M.Kind.StartsWith(TEXT("model:"))) BuildModel(M);
		else if (BellyMesh::Scenery(M.Kind, M.Size, L->Number * 57 + Seed1, L->World, G, P))
		{
			G.Move(Rot, M.At);
			P.Move(Rot, M.At);
			BellyMesh::Shine(Masts, G);
			Walls.Append(G);
			Lamps.Append(P);
			++Many1;
			Was1 = M.At;
			if (M.Kind == TEXT("vent")) Vents.Add({ M.At + FVector(0, 0, M.Size * 0.95), M.Size, FMath::FRandRange(1.f, 8.f) });
			// the large ones are pieces of their own, or a camera could never leave one out
			if (G.V.Num() > 9000) Flush();
		}
		else
		{
			++Many1;
			Was1 = M.At;
			const bool bChurch = M.Kind == TEXT("church");
			BellyMesh::House(M.Size, bChurch, L->Number * 57 + Seed1, G, P);
			G.Move(Rot, M.At);
			P.Move(Rot, M.At);
			Walls.Append(G);
			Lamps.Append(P);
			if (!bChurch) Chimneys.Add(M.At + Rot.RotateVector(FVector(M.Size * 0.28, M.Size * 0.21, M.Size * 1.2)));
		}
	}
	Flush();
	// ---- lights that move along. Made once
	if (!Masts.Num() && !HeadLamp) return;
	const auto NewSpot = [&]
	{
		USpotLightComponent* Q = NewObject<USpotLightComponent>(this, NAME_None, RF_Transient);
		Q->SetMobility(EComponentMobility::Movable);
		Q->IntensityUnits = ELightUnits::Candelas;
		Q->SetupAttachment(RootComponent);
		Q->SetVisibility(false);
		Q->RegisterComponent();
		return Q;
	};
	while (Floods.Num() < 7)
	{
		USpotLightComponent* Q = NewSpot();
		Q->SetLightColor(LampHue);
		Q->SetInnerConeAngle(26.f);
		Q->SetOuterConeAngle(66.f);
		Q->SetAttenuationRadius(3400.f);
		Q->SetSourceRadius(18.f);
		Q->SetCastShadows(false);
		Floods.Add(Q);
	}
	if (!HeadLamp)
	{
		HeadLamp = NewSpot();
		HeadLamp->SetLightColor(FLinearColor(0.86f, 0.93f, 1.f));
		// no spot of glaring light right under the beak: it falls off evenly
		HeadLamp->IntensityUnits = ELightUnits::Unitless;
		HeadLamp->bUseInverseSquaredFalloff = false;
		HeadLamp->LightFalloffExponent = 2.2f;
		HeadLamp->SetInnerConeAngle(6.f);
		HeadLamp->SetOuterConeAngle(27.f);
		HeadLamp->SetAttenuationRadius(6000.f);
		HeadLamp->SetSourceRadius(6.f);
	}
}

/** Up it goes. What happens there is decided on the way */
void ABellyStage::Rocket(const FVector& From, float High, float Long)
{
	FShell& Q = Shells.AddDefaulted_GetRef();
	Q.P = From;
	if (Long > 0.f) Q.G = 2.f * High / (Long * Long);
	Q.V = FVector(FMath::FRandRange(-5.f, 5.f), FMath::FRandRange(-5.f, 5.f), FMath::Sqrt(2.f * Q.G * High));
	Q.Kind = FMath::RandHelper(5);
	if (FVector::Dist(From * Cm, EyeAt) < 42000.0) Sound->Play("rocket", From * Cm, 0.7f, FMath::FRandRange(0.9f, 1.15f));
}

const FBellyRibbon::FPoint& ABellyStage::PointAt(double Way) const
{
	const TArray<FBellyRibbon::FPoint>& Q = L->Ribbons[0].Points;
	const double W = FMath::Fmod(FMath::Fmod(Way, L->Lap) + L->Lap, L->Lap);
	int32 a = 0, b = Q.Num() - 1;
	while (a < b) { const int32 m = (a + b) / 2; if (Q[m].Way < W) a = m + 1; else b = m; }
	return Q[a];
}

void ABellyStage::Cannons(double Way, int32 Many)
{
	static const FLinearColor Hues[8] = { FLinearColor(0.95f, 0.05f, 0.07f), FLinearColor(1.f, 0.62f, 0.02f), FLinearColor(0.02f, 0.42f, 0.95f), FLinearColor(0.06f, 0.72f, 0.16f), FLinearColor(0.95f, 0.08f, 0.50f), FLinearColor(0.98f, 0.30f, 0.02f), FLinearColor(0.95f, 0.95f, 0.95f), FLinearColor(0.35f, 0.10f, 0.85f) };
	const FBellyRibbon::FPoint& Q = PointAt(Way);
	if (Q.bGap) return;
	for (const double Side : { -1.0, 1.0 })
	{
		const FVector From = Q.P + Q.R * (Side * (Q.Half + 0.5)) + Q.U * 1.1;
		for (int32 i = 0; i < Many; ++i)
		{
			FTipBit B;
			B.Kind = ETipBit::Paper;
			B.At = From * Cm;
			B.V = (Q.U * FMath::FRandRange(6.f, 21.f) - Q.R * (Side * FMath::FRandRange(0.5f, 15.f)) + Q.F * FMath::FRandRange(-4.f, 9.f)) * Cm;
			B.Drag = FMath::FRandRange(1.5f, 2.1f); B.Fall = 5.f; B.Life = FMath::FRandRange(2.8f, 5.2f); B.S0 = B.S1 = FMath::FRandRange(9.f, 17.f);
			B.C = Hues[FMath::RandHelper(8)];
			Fx->Emit(B);
		}
		Fx->Steam((From + Q.U * 0.4) * Cm, 5, 0.7f, 4.f);
		Fx->Flash(From * Cm, 0.5f, 2.2f, FLinearColor(1.f, 0.75f, 0.35f) * 0.8f, 0.10f);
		Sound->Play("popper", From * Cm, 1.f, FMath::FRandRange(0.88f, 1.16f));
	}
}

/** Somebody is home: paper all along the way out, and rockets for whoever deserves them */
void ABellyStage::Party(float Dt)
{
	if (PartyT < 0.f || Page == EBellyPage::Pause) return;
	PartyT += Dt;
	if (Mode != EBellyMode::Done || PartyT > 16.f) { PartyT = -1.f; return; }
	if (PartyPaper < 9 && PartyT > 0.05f + PartyPaper * 0.36f)
	{
		++PartyPaper;
		Cannons(S.Way + 12.0 + S.V.Size() * 0.50, 24 + (int32)(66.f * PartyK));
	}
	if (PartyK > 0.6f && PartyT > PartyFire * (PartyFire < 9 ? 0.30f : 0.95f) / PartyK)
	{
		++PartyFire;
		// in front of the eyes, wherever they look by now
		const FVector D = EyeRot.Vector().GetSafeNormal2D(), R(-D.Y, D.X, 0.0);
		const double Far = FMath::FRandRange(95.f, 185.f);
		constexpr float Long = 1.25f;
		FVector P = EyeAt / Cm + S.V * Long + D * Far + R * (Far * FMath::FRandRange(-0.55f, 0.55f));
		const float High = (float)(Far * FMath::FRandRange(0.17f, 0.30f)), Low = (float)(EyeAt.Z / Cm + High - FMath::Max(L->Land.At(P.X, P.Y), 0.0));
		P.Z = EyeAt.Z / Cm + High - FMath::Clamp(Low, 12.f, 60.f);
		Rocket(P, FMath::Clamp(Low, 12.f, 60.f), Long);
	
	}
}

void ABellyStage::ShowNight(float Dt)
{
	const float Night = Dark(), Clock = (float)GetWorld()->GetTimeSeconds();
	const int32 Quality = UTipSettings::Get()->Level();
	const FVector Eye = EyeAt / Cm;
	const bool bShow = Mode == EBellyMode::Show;
	// ---- lamps go on one after the other when it gets dark. Numbers 4..16
	const float Burn = FMath::Lerp(-1.f, 18.f, Smooth(Night, 0.18f, 0.86f));
	NightMat->SetVectorParameterValue("Live", FLinearColor(1.f, 0.f, 0.28f + 0.62f * Night, Burn));
	NightMat->SetVectorParameterValue("Race", FLinearColor(0.f, 0.f, Night, 0.f));
	HaloMat->SetScalarParameterValue("Burn", Burn);
	HaloMat->SetScalarParameterValue("Night", Smooth(Night, 0.15f, 0.8f));
	const bool bOn = Night > 0.15f && Masts.Num() > 0;
	for (UProceduralMeshComponent* C : OnlyNight) if (C->IsVisible() != bOn) C->SetVisibility(bOn);
	const float Lit = Smooth(Night, 0.35f, 0.9f);
	const FLinearColor Glow = LampHue * (LampLux * Lit / UE_PI);
	const FLinearColor Lamp1(Glow.R, Glow.G, Glow.B, Masts.Num() ? LampFar : 0.f);
	Ice->SetVectorParameterValue("Lamps", Lamp1);
	for (FGate& G : Gates) G.Mat->SetVectorParameterValue("Lamps", Lamp1);
	for (FTribune& T : Tribunes) { T.Mat->SetVectorParameterValue("Lamps", FLinearColor(Glow.R, Glow.G, Glow.B, Lit)); }

	// ---- real lights on the masts around you: each light has every seventh mast
	if (Floods.Num())
	{
		int32 Here = 0;
		double Best = 1e18;
		for (int32 i = 0; i < Masts.Num(); ++i) { const double D = FVector::DistSquared(Masts[i].Aim, Eye + EyeRot.Vector() * 45.0); if (D < Best) { Best = D; Here = i; } }
		const int32 N = Masts.Num(), Many = Floods.Num();
		for (int32 k = 0; k < Many; ++k)
		{
			USpotLightComponent* Q = Floods[k];
			// the mast of this light that is nearest to where one looks
			int32 Mine1 = -1;
			for (int32 o = -(Many / 2); o <= Many / 2 && N >= Many; ++o) { const int32 i = ((Here + o) % N + N) % N; if (i % Many == k) Mine1 = i; }
			const double Far = Mine1 >= 0 ? FVector::Dist(Masts[Mine1].Aim, Eye) : 1e9;
			const float Power = Lit * Smooth((float)Far, LampFar, LampFar * 0.72f);
			const bool bBurns = Power > 0.01f;
			if (Q->IsVisible() != bBurns) Q->SetVisibility(bBurns);
			if (!bBurns) continue;
			const FBellyMast& M = Masts[Mine1];
			const FVector To = M.Aim - M.Head;
			Q->SetWorldLocationAndRotation((M.Head + To.GetSafeNormal() * 0.25) * Cm, To.Rotation());
			Q->SetIntensity(LampLux * (float)To.SizeSquared() * Power);
			const bool bShadow = Quality > 0 && Far < (Quality > 1 ? 85.0 : 48.0);
			if (Q->CastShadows != (bShadow ? 1u : 0u)) Q->SetCastShadows(bShadow);
		}
	}
	// ---- everybody has a lamp on the head, and a red one where the tail is
	if (HeadLamp)
	{
		const bool bBurns = Lit > 0.02f && Masts.Num() && !bShow && !S.bDead;
		if (HeadLamp->IsVisible() != bBurns) HeadLamp->SetVisibility(bBurns);
		if (bBurns)
		{
			const FVector F = S.V.SizeSquared() > 16.0 ? (S.V.GetSafeNormal() * 0.6 + Beak * 0.4).GetSafeNormal() : Beak;
			HeadLamp->SetWorldLocationAndRotation(Mine + (F * 1.1 + S.N * 0.9) * Cm, (F - S.N * 0.07).Rotation());
			HeadLamp->SetIntensity(3.2f * Lit);
			// the moon over your shoulder, or one would only see a black back
			Fx->Light(Mine + (F * -2.2 + S.N * 1.9) * Cm, 4.6f, FLinearColor(0.50f, 0.68f, 1.f) * (0.42f * Lit));
			const bool bShadow = Quality > 1;
			if (HeadLamp->CastShadows != (bShadow ? 1u : 0u)) HeadLamp->SetCastShadows(bShadow);
		}
	}
	if (Lit > 0.02f && Masts.Num())
	{
		for (const FBellyRacer& R : Others)
		{
			if (!R.bShown || R.bGhost) continue;
			const FVector F = R.Q.RotateVector(FVector(FMath::Cos(R.Yaw), FMath::Sin(R.Yaw), 0.0)), Up = R.N;
			// as large as a cherry, but never smaller than a point one can see
			const float Far = (float)FVector::Dist(R.P, Eye);
			Fx->Dot((R.P - F * 0.66 + Up * 0.02) * Cm, FMath::Max(9.f, Far * 0.45f), FLinearColor(1.f, 0.04f, 0.015f) * (1.5f * Lit));
			Fx->Light((R.P + F * 3.4 + Up * 0.9) * Cm, 6.f, FLinearColor(0.55f, 0.68f, 0.85f) * (0.16f * Lit));
		}
	}
	// ---- the wheel turns, and those in it stay upright
	for (FWheel& W : Wheels)
	{
		if (FVector::Dist(W.At, Eye) > 1600.0) continue;
		const double A = FMath::Fmod(Clock * 0.10, UE_DOUBLE_TWO_PI);
		const FQuat Yaw(FVector::UpVector, W.Yaw);
		W.Mesh->SetWorldLocationAndRotation(W.At * Cm, Yaw * FQuat(FVector::ForwardVector, A));
		for (int32 i = 0; i < W.Cabins.Num(); ++i)
		{
			const double B = A + UE_DOUBLE_TWO_PI * i / W.Cabins.Num();
			W.Cabins[i]->SetWorldLocationAndRotation((W.At + Yaw.RotateVector(FQuat(FVector::ForwardVector, B).RotateVector(FVector(0, 0, W.R)))) * Cm, Yaw * FQuat(FVector::ForwardVector, 0.05 * FMath::Sin(Clock * 1.3 + i * 1.7)));
		}
	}
	// ---- balloons: up a little when somebody opens the burner, down a little when not
	for (int32 i = 0; i < Balloons.Num(); ++i)
	{
		FBalloon& B = Balloons[i];
		const double T = Clock * 0.05 + i * 2.1;
		const FVector At = B.At + FVector(FMath::Sin(T) * 9.0, FMath::Cos(T * 0.77) * 9.0, FMath::Sin(T * 1.9) * 3.5);
		B.Mesh->SetWorldLocationAndRotation(At * Cm, FRotator(1.4 * FMath::Sin(T * 5.0), B.Yaw + 14.0 * FMath::Sin(T * 0.8), 1.1 * FMath::Cos(T * 4.1)));
		B.Next -= Dt;
		if (B.Next < 0.f) { B.Burn = 1.f; B.Next = FMath::FRandRange(5.f, 13.f); }
		B.Burn = FMath::Max(0.f, B.Burn - Dt * 0.6f);
		if (B.Burn > 0.f && FVector::Dist(At, Eye) < 420.0) Fx->Dot((At - FVector(0, 0, B.Size * 1.42)) * Cm, B.Size * 26.f, FLinearColor(1.f, 0.50f, 0.12f) * (1.6f * B.Burn * (0.8f + 0.2f * FMath::Sin(Clock * 40.f))));
	}
	// ---- planes: a wide circle, up and down a little, and a line of white behind them
	for (FFlyer& F : Flyers)
	{
		F.Phase = FMath::Fmod(F.Phase + Dt * F.Speed / F.R, UE_DOUBLE_TWO_PI * 10.0);
		const auto Where = [&](double A) { return F.At + FVector(FMath::Cos(A) * F.R, FMath::Sin(A) * F.R * 0.8, 7.0 * FMath::Sin(A * 2.0) + 4.0 * FMath::Sin(A * 5.0)); };
		const FVector P = Where(F.Phase), D = (Where(F.Phase + 0.02) - P).GetSafeNormal();
		FRotator R = D.Rotation();
		R.Roll = 24.0 + 9.0 * FMath::Sin(F.Phase * 5.0);
		F.Mesh->SetWorldLocationAndRotation(P * Cm, R);
		if (Night < 0.6f && FMath::FRand() < Dt * 26.f && FVector::Dist(P, Eye) < 700.0)
		{
			FTipBit B;
			B.At = (P - D * 7.0) * Cm; B.V = FVector(120, 60, 0); B.Life = 6.f; B.S0 = 40.f; B.S1 = 260.f; B.A = 0.26f; B.Drag = 0.3f;
			Fx->Emit(B);
		}
	}
	// ---- somebody is at home
	SmokeT += Dt;
	if (SmokeT > 0.22f && Chimneys.Num())
	{
		SmokeT = 0.f;
		for (const FVector& C : Chimneys)
		{
			if (FVector::Dist(C, Eye) > 320.0) continue;
			FTipBit B;
			B.At = (C + FMath::VRand() * 0.15) * Cm;
			B.V = FVector(150, 85, 170);
			B.Life = 5.5f; B.S0 = 32.f; B.S1 = 260.f; B.A = 0.20f; B.Drag = 0.25f; B.Spin = FMath::FRandRange(-0.4f, 0.4f);
			Fx->Emit(B);
		}
	}
	// ---- a night like this is a reason to celebrate
	RocketT -= Dt;
	if (Night > 0.75f && RocketT < 0.f && Tribunes.Num() && Masts.Num() && Page != EBellyPage::Pause)
	{
		const FTribune* T = nullptr;
		for (const FTribune& Q : Tribunes) if (Q.Cheer > 0.35f && (!T || Q.Cheer > T->Cheer)) T = &Q;
		RocketT = T ? FMath::FRandRange(0.35f, 1.1f) : 0.5f;
		if (T) { const FVector Out = (T->At - Eye).GetSafeNormal2D(); Rocket(T->At + Out * FMath::FRandRange(20.f, 55.f) + FVector(FMath::FRandRange(-26.f, 26.f), FMath::FRandRange(-26.f, 26.f), 2.0), FMath::FRandRange(38.f, 70.f)); }
	}
	Party(Dt);
	for (int32 i = Shells.Num() - 1; i >= 0; --i)
	{
		FShell& Q = Shells[i];
		Q.T += Dt;
		Q.V.Z -= Q.G * Dt;
		Q.P += Q.V * Dt;
		Fx->Dot(Q.P * Cm, 60.f, FLinearColor(1.f, 0.72f, 0.35f) * 3.f);
		if (FMath::FRand() < Dt * 60.f)
		{
			FTipBit B;
			B.Kind = ETipBit::Glow;
			B.At = Q.P * Cm; B.V = Q.V * 12.0 + FMath::VRand() * 60.0; B.Life = 0.7f; B.S0 = 26.f; B.S1 = 4.f; B.C = FLinearColor(1.f, 0.55f, 0.18f) * 1.6f; B.Fall = 1.f;
			Fx->Emit(B);
		}
		if (Q.V.Z > 5.0) continue;
		// ---- there it is
		static const FLinearColor Hues[7] = { FLinearColor(1.f, 0.12f, 0.06f), FLinearColor(0.15f, 1.f, 0.30f), FLinearColor(0.20f, 0.45f, 1.f), FLinearColor(1.f, 0.62f, 0.10f), FLinearColor(1.f, 0.20f, 0.85f), FLinearColor(0.85f, 0.95f, 1.f), FLinearColor(0.10f, 0.95f, 0.95f) };
		const FLinearColor C1 = Hues[FMath::RandHelper(7)], C2 = Hues[FMath::RandHelper(7)];
		const int32 Many = Quality > 1 ? 120 : 70;
		const FVector Axis = FMath::VRand();
		for (int32 k = 0; k < Many; ++k)
		{
			FVector D = FMath::VRand();
			float Speed = 24.f;
			if (Q.Kind == 1) { D = (D - Axis * FVector::DotProduct(D, Axis)).GetSafeNormal(); Speed = 27.f; }                                   // a ring
			if (Q.Kind == 2) Speed = k % 2 ? 26.f : 13.f;                                                                                      // two balls
			if (Q.Kind == 3) { D.Z = FMath::Abs(D.Z) * 0.6; Speed = 17.f; }                                                                     // a willow
			FTipBit B;
			B.Kind = k % 5 ? ETipBit::Glow : ETipBit::Star;
			B.At = Q.P * Cm;
			B.V = (D * Speed * FMath::FRandRange(0.92f, 1.06f) + Q.V * 0.3) * Cm;
			B.Drag = Q.Kind == 3 ? 0.9f : 1.5f;
			B.Fall = Q.Kind == 3 ? 4.5f : 3.2f;
			B.Life = (Q.Kind == 3 ? 2.6f : 1.7f) * FMath::FRandRange(0.8f, 1.15f);
			B.S0 = k % 5 ? 95.f : 190.f;
			B.S1 = 10.f;
			B.Pull = Q.Kind == 3 ? 0.10f : 0.05f;
			B.C = (Q.Kind == 2 && k % 2 ? C2 : Q.Kind == 3 ? FLinearColor(1.f, 0.62f, 0.22f) : k % 7 ? C1 : FLinearColor(1.f, 0.95f, 0.85f)) * 3.2f;
			Fx->Emit(B);
		}
		// against a bright sky light is nothing: there it is smoke in colours
		const float Bright = 1.f - Smooth(Night, 0.15f, 0.55f);
		if (Bright > 0.05f)
			for (int32 k = 0; k < (Quality > 1 ? 46 : 30); ++k)
			{
				FVector D = FMath::VRand();
				if (Q.Kind == 1) D = (D - Axis * FVector::DotProduct(D, Axis)).GetSafeNormal();
				FTipBit B;
				B.At = Q.P * Cm;
				B.V = (D * FMath::FRandRange(16.f, 25.f) + Q.V * 0.2) * Cm;
				B.Drag = 1.9f; B.Fall = 0.5f; B.Life = FMath::FRandRange(2.2f, 3.6f); B.S0 = 90.f; B.S1 = FMath::FRandRange(330.f, 560.f); B.A = 0.80f * Bright; B.Spin = FMath::FRandRange(-0.5f, 0.5f);
				B.C = FMath::Lerp(Q.Kind == 2 && k % 2 ? C2 : C1, FLinearColor::White, 0.12f);
				Fx->Emit(B);
			}
		// the sky answers, but only a little: several of these a second must not make anybody ill
		if (!UTipSettings::Get()->bCalm)
		{
			Fx->Flash(Q.P * Cm, 120.f, 420.f, C1 * (0.16f * (1.f - Bright)), 0.35f);
			Fx->Light(Q.P * Cm, 70.f, C1 * 1.4f);
		}
		const double Far = FVector::Dist(Q.P * Cm, EyeAt);
		if (Far < 45000.0) Sound->Play("firework", Q.P * Cm, 1.f, FMath::FRandRange(0.85f, 1.2f));
		Shells.RemoveAtSwap(i);
	}
}
