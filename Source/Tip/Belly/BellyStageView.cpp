// What the rules say, shown: bodies, things that move, the camera, the sky, the noise.
#include "Belly/BellyStage.h"

#include "Anim/TipPenguin.h"
#include "Audio/TipSound.h"
#include "Belly/BellyGame.h"
#include "Belly/BellySave.h"
#include "Core/Config.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Game/TipSettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Tip.h"
#include "View/TipAir.h"
#include "View/TipFx.h"
#include "View/TipModel.h"
#include "View/TipSea.h"
#include "View/TipSky.h"

using Tip::Follow;
using Tip::Smooth;

namespace
{
	constexpr double Cm = 100.0;
	enum ELoop : int32 { LoopSlide = 1, LoopSea, LoopWind, LoopRush, LoopStorm, LoopScrape, LoopCrowd, LoopFart, LoopOther = 20 };

	/** What a model needs to swim, see Art/shaders/animal.hlsl */
	void Swim(UTipModel* M, float Phase, float Power, float Waves, float Inner, float Start, float Length, float Span)
	{
		M->SetCustomPrimitiveDataVector4(4, FVector4(Phase, 0, Power, Waves));
		M->SetCustomPrimitiveDataVector4(8, FVector4(Inner, 0, 1.f / Length, Start));
		M->SetCustomPrimitiveDataVector4(12, FVector4(Span, 0, 0, 0));
	}

	double YawOf(const FVector& D) { return FMath::Atan2(D.Y, D.X); }
	double Between(double A, double B, double K) { return A + FMath::FindDeltaAngleRadians(A, B) * K; }
	FVector Nose(double Yaw) { return FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.0); }
}

// ------------------------------------------------------------------------------------------------ bellies

void ABellyStage::ShowBody(ATipPenguin* B, FQuat& F, const FVector& P, const FVector& V, const FVector& N, double Yaw, float Slip, float Steer, uint8 Flags, float Dt, bool bSnap)
{
	// The penguin only knows how to turn about its own upright axis. So it slides over flat ground in a frame of its own, and the frame leans
	const bool bGround = (Flags & 1) != 0;
	const double Speed = V.Size();
	FVector Up = N.GetSafeNormal(1e-6, FVector::UpVector);
	if (!bGround && Speed > 3.0)
	{
		// in the air the beak follows the way it flies
		const FVector D = V / Speed;
		Up = FMath::Lerp(FVector::UpVector, (FVector::UpVector - D * D.Z).GetSafeNormal(1e-6, FVector::UpVector), 0.75).GetSafeNormal(1e-6, FVector::UpVector);
	}
	const FVector Z = bSnap ? Up : FMath::Lerp(F.GetUpVector(), Up, Follow(bGround ? 26.f : 7.f, Dt)).GetSafeNormal(1e-6, Up);
	F = FQuat::FindBetweenNormals(FVector::UpVector, Z);
	FTipBodyIn In;
	In.At = (P - Z * FBellyState::Radius) * Cm;
	In.Vel = Nose(Yaw) * (Speed * Cm);
	In.Yaw = (float)FMath::RadiansToDegrees(Yaw);
	In.bGround = bGround;
	In.bSlide = true;
	B->Daylight = 1.f;
	if (bSnap) B->Teleport(In);
	else B->Step(In, Dt);
	// it leans into where it wants to go
	const double Lean = FMath::Clamp(Steer * 0.20 - Slip * 0.42, -0.62, 0.62);
	B->SetActorLocationAndRotation(In.At, F * FQuat(FVector::UpVector, Yaw) * FQuat(FVector::ForwardVector, -Lean));
}

/** Snow that a belly throws up: a little when it goes straight, a wall of it when it goes sideways */
void ABellyStage::Spray(const FVector& P, const FVector& V, const FVector& N, float Slip, bool bScrape, float& T, float Dt)
{
	const float Speed = (float)V.Size(), Side = FMath::Min(1.f, FMath::Abs(Slip) * 3.0f);
	if (Speed < 6.f || FVector::DistSquared(P * Cm, EyeAt) > FMath::Square(9000.0)) return;
	T += Dt * (6.f + Speed * (0.30f + Side * 1.5f) + (bScrape ? 40.f : 0.f));
	int32 n = FMath::Min((int32)T, 5);
	if (n < 1) return;
	T = FMath::Min(T - n, 1.f);
	const FVector Dir = V / Speed, Out = FVector::CrossProduct(N, Dir) * (Slip > 0.f ? 1.0 : -1.0);
	for (; n > 0; --n)
	{
		FTipBit B;
		B.At = (P - N * 0.34 - Dir * (0.35 + FMath::FRand() * Speed * Dt) + Out * (0.35 * Side) + FMath::VRand() * 0.12) * Cm;
		B.V = (Dir * (Speed * 0.42) + Out * (Side * Speed * FMath::FRandRange(0.10f, 0.24f)) + N * (0.5 + Side * FMath::FRandRange(0.8f, 3.6f))) * Cm;
		B.Life = FMath::FRandRange(0.35f, 0.7f) + 0.35f * Side;
		B.S0 = 9.f + 8.f * Side;
		B.S1 = 34.f + 60.f * Side;
		B.A = 0.16f + 0.26f * Side;
		B.Drag = 2.4f;
		B.Fall = 5.f * Side;
		B.Spin = FMath::FRandRange(-1.5f, 1.5f);
		Fx->Emit(B);
	}
	if (Side > 0.35f && FMath::FRand() < 0.35f) Fx->Chips((P - N * 0.34) * Cm, 1, 2.5f + Side * 3.f, 0.035f, 0);
	if (bScrape) Fx->Sparks((P - N * 0.1) * Cm + V * 0.6, 2, FLinearColor(1.f, 0.72f, 0.35f), 3.5f, 0.05f, 0.35f);
}

/** The clouds behind somebody who had beans */
void ABellyStage::Smell(const FVector& P, const FVector& V, double Yaw, float& T, float Dt, float K)
{
	if (FVector::DistSquared(P * Cm, EyeAt) > FMath::Square(12000.0)) return;
	T += Dt * 46.f * K;
	int32 n = FMath::Min((int32)T, 5);
	if (n < 1) return;
	T = FMath::Min(T - n, 1.f);
	const FVector Back = -Nose(Yaw), Tail = P + Back * 0.55 + FVector(0, 0, 0.06);
	for (; n > 0; --n)
	{
		FTipBit B;
		B.Kind = ETipBit::Smoke;
		B.At = (Tail + Back * (FMath::FRand() * V.Size() * Dt) + FMath::VRand() * 0.07) * Cm;
		B.V = (V * 0.38 + Back * FMath::FRandRange(3.f, 8.f) + FMath::VRand() * 1.1 + FVector(0, 0, 0.8)) * Cm;
		B.Life = FMath::FRandRange(0.5f, 1.1f);
		B.S0 = 10.f;
		B.S1 = FMath::FRandRange(55.f, 120.f);
		B.C = FMath::Lerp(FLinearColor(0.42f, 0.62f, 0.10f), FLinearColor(0.80f, 0.74f, 0.16f), FMath::FRand());
		B.A = 0.42f * K;
		B.Drag = 1.8f;
		B.Spin = FMath::FRandRange(-2.f, 2.f);
		Fx->Emit(B);
	}
	// somebody has held a match to it
	FTipBit B;
	B.Kind = ETipBit::Fire;
	B.At = (Tail + Back * 0.05) * Cm;
	B.V = (V * 0.86 + Back * 5.0) * Cm;
	B.Life = 0.16f;
	B.S0 = 26.f;
	B.S1 = 9.f;
	B.C = FLinearColor(0.7f, 2.6f, 0.35f);
	B.A = 0.55f * K;
	Fx->Emit(B);
	Fx->Light(Tail * Cm, 5.f, FLinearColor(0.45f, 1.3f, 0.12f) * K);
}

void ABellyStage::ShowMe(float Dt)
{
	const double K = FMath::Clamp(Left / BellySim::Step, 0.0, 1.0);
	const bool bJump = FVector::DistSquared(Was.P, S.P) > 9.0;
	const FVector P = bJump ? S.P : FMath::Lerp(Was.P, S.P, K);
	const double Yaw = bJump ? S.Yaw : Between(Was.Yaw, S.Yaw, K);
	Mine = P * Cm;
	NoseYaw = (float)FMath::RadiansToDegrees(Yaw);
	const bool bSnow = S.bDead && S.Death == EBellyDeath::Snow, bSee = Mode != EBellyMode::Show && (!S.bDead || bSnow || S.Death == EBellyDeath::Squashed || S.Death == EBellyDeath::None);
	Me->SetActorHiddenInGame(!bSee);
	Fall = 9.f;
	if (!bSee) { bFreshBody = true; }
	else
	{
		ShowBody(Me, Frame_, P, bSnow ? FVector::ZeroVector : S.V, S.N, Yaw, (float)S.Slip, S.Steer, (uint8)(S.bGround ? 1 : 0), Dt, bFreshBody);
		bFreshBody = false;
		if (S.bDead) FlatT += Dt;
		if (S.bDead && S.Death == EBellyDeath::Squashed) Me->SetActorScale3D(FVector(1.0 + 0.5 * FMath::Min(1.f, FlatT * 12.f), 1.0 + 0.5 * FMath::Min(1.f, FlatT * 12.f), 0.16));
		if (bSnow)
		{
			// head first, and the feet have an opinion about it
			const FQuat R = FQuat(FVector::UpVector, Yaw + 0.10 * FMath::Sin(FlatT * 21.f)) * FQuat(FVector::RightVector, 1.75 * FMath::Min(1.f, FlatT * 7.f) + 0.12 * FMath::Sin(FlatT * 17.f));
			Me->SetActorLocationAndRotation((P + FVector(0, 0, 0.15)) * Cm - R.RotateVector(FVector(0, 0, FBellyState::Radius * Cm)), R);
		}
		if (S.bGround && !S.bDead) Spray(P, S.V, S.N, (float)S.Slip, S.bScrape, DustT, Dt);
		if (S.bFart) Smell(P, S.V, Yaw, SmellT, Dt, 1.f);
		// a row of good landings leaves a light behind
		if (S.Chain >= 3 && !S.bDead && Dt > 0.f)
		{
			const float C = FMath::Min(1.f, (S.Chain - 2) / 10.f);
			FTipBit B;
			B.Kind = ETipBit::Glow;
			B.At = Mine - S.V.GetSafeNormal() * 40.0 + FMath::VRand() * (14.0 + 16.0 * C) - S.N * 18.0;
			B.V = S.V * (0.25 * Cm);
			B.Life = 0.28f + 0.35f * C;
			B.S0 = 5.f + 7.f * C;
			B.S1 = 0.f;
			B.Pull = 0.03f;
			B.C = (S.Chain < 10 ? FMath::Lerp(FLinearColor(0.35f, 0.8f, 1.f), FLinearColor(1.f, 0.66f, 0.12f), C) : S.Chain < 18 ? FLinearColor(1.f, 0.38f, 0.06f) : FLinearColor(0.85f, 0.25f, 1.f)) * (2.f + 3.f * C);
			Fx->Emit(B);
		}
	}
	// ---- two rings on the ice: the big one shrinks, and when it has the size of the small one, it is time
	const bool bFly = bSee && !S.bDead && !S.bGround && S.Air > 0.07f && Mode != EBellyMode::Ready, bNow = bSee && !S.bDead && S.bGround && S.bFresh && S.Ground <= BellySim::WindowLate && S.Run > 0.3;
	if (bFly)
	{
		constexpr double Dt1 = 0.02;
		FVector Q = P, V = S.V;
		for (double T = 0.0; T < 2.4; T += Dt1)
		{
			FBellySpot F;
			BellySim::Find(*L, Q, &F);
			if (F && F.H <= FBellyState::Radius) { Fall = (float)FMath::Max(0.0, T - (FBellyState::Radius - F.H) / FMath::Max(1.0, -FVector::DotProduct(V, F.N))); break; }
			Q += V * Dt1;
			V.Z -= BellySim::Gravity * Dt1;
		}
	}
	const bool bRings = (bFly && Fall < 2.4f) || bNow;
	Aim->SetVisibility(bRings);
	Mark->SetVisibility(bRings);
	if (bRings)
	{
		FVector Hit = P - S.N * FBellyState::Radius, N = S.N;
		if (bFly && !(BellySim::Below(*L, P, 9.0, Hit, N) && N.Z > 0.6)) { Hit = P - FVector(0, 0, 1.0); N = FVector::UpVector; }
		const FQuat Lie = FQuat::FindBetweenNormals(FVector::UpVector, N);
		const bool bTime = bNow || Fall <= BellySim::WindowEarly;
		const float Near = bNow ? 1.f : Smooth(Fall, 0.9f, 0.1f);
		Aim->SetWorldLocationAndRotation((Hit + N * 0.08) * Cm, Lie);
		Aim->SetWorldScale3D(FVector(bNow ? 0.68 + S.Ground * 5.0 : FMath::Min(3.6, 0.68 + Fall * 3.4)));
		Mark->SetWorldLocationAndRotation((Hit + N * 0.07) * Cm, Lie);
		const FLinearColor Gold(1.f, 0.62f, 0.06f), Cool(0.35f, 0.78f, 1.f);
		FLinearColor C = bTime ? Gold * 2.2f : Cool;
		C.A = bNow ? 1.f - S.Ground / BellySim::WindowLate : 0.35f + 0.65f * Near;
		AimMat->SetVectorParameterValue("Tint", C);
		FLinearColor D = bTime ? Gold * 2.2f : FLinearColor(1, 1, 1);
		D.A = bNow ? C.A : 0.25f + 0.5f * Near;
		MarkMat->SetVectorParameterValue("Tint", D);
	}
}

void ABellyStage::ShowOthers(float Dt)
{
	const double K = FMath::Clamp(Left / BellySim::Step, 0.0, 1.0);
	int32 Loud = 0;
	for (FBellyRacer& R : Others)
	{
		bool bShow = true, bJump = R.bFresh;
		if (R.bDrives)
		{
			const bool bFar = FVector::DistSquared(R.Was.P, R.S.P) > 9.0;
			bJump |= bFar;
			R.P = bFar ? R.S.P : FMath::Lerp(R.Was.P, R.S.P, K);
			R.V = R.S.V;
			R.N = R.S.N;
			R.Yaw = bFar ? R.S.Yaw : Between(R.Was.Yaw, R.S.Yaw, K);
			R.Slip = (float)R.S.Slip;
			R.Steer = R.S.Steer;
			R.Way = R.S.Way;
			R.Flags = (uint8)((R.S.bGround ? 1 : 0) | (R.S.bFart ? 2 : 0) | (R.S.bDead ? 4 : 0));
			bShow = !R.S.bDead;
		}
		else if (R.bGhost)
		{
			const FBellyGhost::FSample Q = OwnRun.At(Mode == EBellyMode::Ready ? 0.0 : S.Run);
			bJump |= FVector::DistSquared(FVector(Q.P), R.P) > 64.0;
			R.P = FVector(Q.P);
			R.V = FVector(Q.V);
			R.N = FVector(Q.N);
			R.Yaw = Q.Yaw;
			R.Way = Q.Way;
			R.Flags = Q.Flags;
			R.bDone = S.Run > OwnRun.Time;
			// right on top of you there is nothing to see but fog
			bShow = !(Q.Flags & 4) && S.Run < OwnRun.Time + 1.0 && FVector::Dist(R.P, S.P) > 1.6;
		}
		else bShow = (R.Flags & 16) && !(R.Flags & 4) && R.Silence < 4.f;
		const double Far = FVector::Dist(R.P * Cm, EyeAt) / Cm;
		bShow = bShow && Far < 520.0;
		if (bShow != R.bShown) { R.bShown = bShow; R.Body->SetActorHiddenInGame(!bShow); bJump = true; }
		if (!bShow) continue;
		ShowBody(R.Body, R.Frame, R.P, R.V, R.N, R.Yaw, R.Slip, R.Steer, R.Flags, Dt, bJump || Far > 170.0);
		R.bFresh = false;
		if (R.bGhost) continue;
		if (R.Flags & 1) Spray(R.P, R.V, R.N, R.Slip, false, R.DustT, Dt);
		if (R.Flags & 2) Smell(R.P, R.V, R.Yaw, R.SmellT, Dt, 0.8f);
		// one hears them coming
		if (Far < 45.0 && Loud < 4 && Mode != EBellyMode::Show && Page != EBellyPage::Pause)
		{
			const FVector At = R.P * Cm, To = (S.P - R.P).GetSafeNormal();
			const float Speed = (float)R.V.Size(), Toward = (float)FVector::DotProduct(R.V - S.V, To);
			if (Speed > 5.f) Sound->Loop(LoopOther + Loud++, (R.Flags & 2) ? "fart_loop" : "slide_loop", FMath::Clamp(Speed / 40.f, 0.1f, 0.8f), (0.75f + Speed * 0.008f) * (1.f + FMath::Clamp(Toward / 260.f, -0.2f, 0.25f)), &At);
		}
	}
}

// ------------------------------------------------------------------------------------------------ things

void ABellyStage::ShowParts(float Dt)
{
	const double Clock = FMath::Lerp(Was.Clock, S.Clock, FMath::Clamp(Left / BellySim::Step, 0.0, 1.0)), Now = GetWorld()->GetTimeSeconds();
	const FVector Eye = EyeAt / Cm;
	const bool bShow = Mode == EBellyMode::Show;
	for (int32 i = 0; i < Things.Num(); ++i)
	{
		FThing& T = Things[i];
		if (T.Zone >= 0)
		{
			// ---- beans, and fish
			const FBellyZone& Z = L->Zones[T.Zone];
			const bool bFish = Z.Kind == EBellyZone::Fish, bGot = !bShow && (bFish ? (S.FishGot & (1u << (Z.Index & 31))) != 0 : (S.BeansGot & (1ull << (Z.Index & 63))) != 0);
			const double Far = FVector::Dist(Z.At, Eye);
			const bool bSee = !bGot && Far < 420.0;
			if (T.Mesh->IsVisible() != bSee) { T.Mesh->SetVisibility(bSee); if (T.Model) T.Model->Visible(bSee); }
			if (!bSee) continue;
			const FVector Up(0, 0, 0.10 * FMath::Sin(Now * 2.6 + i));
			if (bFish)
			{
				T.Mesh->SetWorldLocationAndRotation(Z.At * Cm, FRotator(0, Now * 80.0, 0));
				T.Model->SetWorldLocationAndRotation((Z.At + Up) * Cm, FRotator(14.0 * FMath::Sin(Now * 1.7), Now * 120.0, 0));
				if (FMath::FRand() < Dt * 4.f && Far < 70.0) Fx->Stars(Z.At * Cm + FMath::VRand() * 45.0, 1, FLinearColor(1.f, 0.8f, 0.3f), 0.4f, 0.16f, 0.8f);
			}
			else T.Mesh->SetWorldLocationAndRotation((Z.At + Up + FVector(0, 0, 0.12)) * Cm, FRotator(9.0, Now * 95.0 + i * 50.0, 0));
			continue;
		}
		const FBellyPart& Q = L->Parts[i];
		const double Far = FVector::Dist(Q.At, Eye);
		if (T.bPut && Far > 420.0) continue;
		FVector At;
		FQuat Rot;
		BellySim::Pose(Q, Clock, At, Rot);
		const bool bMoves = !Q.Move.Still();
		if (bMoves || !T.bPut)
		{
			const FQuat R = Rot * T.Turn;
			T.Model->SetWorldLocationAndRotation((At + R.RotateVector(T.Shift)) * Cm, R);
			T.bPut = true;
		}
		T.Wobble = FMath::Max(0.f, T.Wobble - Dt * 1.6f);
		if (Q.Model == TEXT("orca"))
		{
			Swim(T.Model, (float)FMath::Fmod(Clock * -4.2, 1000.0), 0.42f, 0.5f, 0.12f, 0.6f, 3.4f, 1.f);
			// out and in with a splash
			const double K = Clock / Q.Move.Every + Q.Move.Phase, U = (K - FMath::FloorToDouble(K)) / 0.45;
			const bool bUp = U < 1.0;
			if (bUp != T.bUp)
			{
				T.bUp = bUp;
				if (Far < 130.0) { const FVector W(Q.At.X + Q.Move.Slide.X * (bUp ? -1 : 1), Q.At.Y + Q.Move.Slide.Y * (bUp ? -1 : 1), Q.At.Z); Fx->Steam(W * Cm, 10, 1.1f, 2.6f); Sound->Play(bUp ? "leap" : "splash_big", W * Cm, 1.f); }
			}
		}
		else if (Q.Model == TEXT("seal"))
		{
			Swim(T.Model, (float)FMath::Fmod(Clock * 1.9 + i, 1000.0), 0.07f, 1.1f, 0.05f, 0.1f, 1.3f, 0.5f);
			if (FMath::FRand() < Dt * 0.12f && Far < 60.0) Sound->Play("seal", At * Cm, 0.7f, FMath::FRandRange(0.85f, 1.1f));
		}
		// hit by a penguin: a wobble, no more
		const double W = FMath::Sin(T.Wobble * 24.f) * T.Wobble * 0.16;
		if (T.Wobble > 0.f || bMoves) T.Model->SetWorldScale3D(FVector(T.Scale * (1.0 - W), T.Scale * (1.0 + W), T.Scale * (1.0 + W)));
	}
	// ---- lamps
	const int32 N = L->Checks.Num();
	const float Night = 1.f - Sky->Day, Bright = 0.35f + 0.5f * Night;
	for (int32 i = 0; i < Gates.Num(); ++i)
	{
		FGate& G = Gates[i];
		const bool bGot = !bShow && S.Check >= (S.Check / N) * N + G.Check && S.Check > 0;
		G.Green += ((bGot ? 1.f : 0.f) - G.Green) * Follow(7.f, Dt);
		float Y = G.Green, W = 0.f;
		if (i == 0) { const bool bOff = Mode == EBellyMode::Run && S.Way < 220.0; Y = bOff ? 1.f : 0.f; W = Mode == EBellyMode::Ready ? (float)Lamps() : bOff ? 9.f : 0.f; }
		G.Mat->SetVectorParameterValue("Accent", FLinearColor(0.10f, 1.f, 0.35f));
		G.Mat->SetVectorParameterValue("Live", FLinearColor(1.f, Y, Bright + 0.4f * Y, W));
		G.Mat->SetVectorParameterValue("Race", FLinearColor(0.f, 0.f, Night, 0.f));
	}
	Ice->SetVectorParameterValue("Live", FLinearColor(1.f, 0.f, Bright, 0.f));
	Ice->SetVectorParameterValue("Race", FLinearColor((float)S.Speed(), !bShow && UBellySave::Get()->bLine ? 1.f : 0.f, Night, 0.f));
	// ---- the louder it gets, the higher they jump
	for (FTribune& T : Tribunes)
	{
		double Near = FVector::Dist(T.At, bShow ? Eye : S.P);
		for (const FBellyRacer& R : Others) if (!R.bGhost) Near = FMath::Min(Near, FVector::Dist(T.At, R.P));
		const float Want = 0.22f + 0.78f * Smooth((float)Near, 130.f, 25.f);
		T.Cheer += (Want - T.Cheer) * Follow(Want > T.Cheer ? 3.f : 0.6f, Dt);
		T.Mat->SetScalarParameterValue("Cheer", T.Cheer);
	}
	// ---- wind can be seen before it can be felt
	for (const FBellyZone& Z : L->Zones)
	{
		if (Z.Kind != EBellyZone::Wind || FVector::DistSquared(Z.At, Eye) > FMath::Square(110.0 + Z.Half.X)) continue;
		const float K = BellySim::Gust(Z, Clock);
		if (K < 0.05f) continue;
		const FVector Dir = Z.Push.GetSafeNormal();
		const int32 Many = (int32)(K * 150.f * Dt + FMath::FRand());
		for (int32 i = 0; i < Many; ++i)
		{
			FTipBit B;
			B.At = (Z.At + Z.Rot.RotateVector(FVector(FMath::FRandRange(-1.f, 1.f) * Z.Half.X, FMath::FRandRange(-1.f, 0.6f) * Z.Half.Y, FMath::FRandRange(-0.6f, 0.35f) * Z.Half.Z))) * Cm;
			B.V = Dir * FMath::FRandRange(1100.f, 2100.f) * K;
			B.Life = 0.7f; B.S0 = 6.f; B.S1 = 13.f; B.A = 0.55f; B.Pull = 0.09f;
			Fx->Emit(B);
		}
		if (!bShow) { const FVector Here = Z.At * Cm; Sound->Loop(LoopWind, "amb_blizzard", K * 0.9f, 1.1f, &Here, 0.2f, 0.3f); }
	}
}

void ABellyStage::ShowFans(float Dt)
{
	// a few bodies for all of them: whoever is near gets one
	constexpr double Near = 130.0;
	const FVector Eye = EyeAt / Cm;
	for (FFan& F : Fans) if (F.Of >= 0 && FVector::Dist(L->Fans[F.Of].At, Eye) > Near * 1.15) { F.Of = -1; F.Body->SetActorHiddenInGame(true); }
	for (int32 i = 0; i < L->Fans.Num(); ++i)
	{
		if (FVector::Dist(L->Fans[i].At, Eye) > Near || Fans.ContainsByPredicate([i](const FFan& F) { return F.Of == i; })) continue;
		FFan* F = Fans.FindByPredicate([](const FFan& X) { return X.Of < 0; });
		if (!F)
		{
			if (Fans.Num() >= 5) break;
			F = &Fans.AddDefaulted_GetRef();
			while (FanPool.Num() < Fans.Num()) FanPool.Add(NewPenguin());
			F->Body = FanPool[Fans.Num() - 1];
		}
		F->Of = i;
		F->Next = 0.2f;
		static const TCHAR* const Heads[] = { TEXT("none"), TEXT("beanie"), TEXT("none"), TEXT("party"), TEXT("none"), TEXT("propeller"), TEXT("tophat"), TEXT("viking") };
		F->Body->Size = 0.95f + 0.25f * FMath::Frac(FMath::Sin(L->Number * 7.1f + i * 3.3f) * 91.f);
		Paint(F->Body, (L->Number * 3 + i * 5 + 1) & 7, Heads[(L->Number + i * 3) & 7], false);
		FTipBodyIn In;
		In.At = L->Fans[i].At * Cm;
		In.Yaw = L->Fans[i].Yaw;
		F->Body->Teleport(In);
		F->Body->SetActorHiddenInGame(false);
	}
	for (FFan& F : Fans)
	{
		if (F.Of < 0) continue;
		const FBellyLevel::FFan& Q = L->Fans[F.Of];
		F.Next -= Dt;
		if (F.Next < 0.f) { F.Next = FMath::FRandRange(2.2f, 4.5f); F.Body->Emote(Mode == EBellyMode::Run && S.bDead && FVector::Dist(Q.At, S.P) < 40.0 ? FName("laugh") : FName(*Q.Clip)); }
		FTipBodyIn In;
		In.At = Q.At * Cm;
		In.Yaw = Q.Yaw;
		In.bInterest = true;
		In.Interest = Mode == EBellyMode::Show && Others.IsValidIndex(Star) ? Others[Star].P * Cm : Mine;
		F.Body->Step(In, Dt);
	}
}

// ------------------------------------------------------------------------------------------------ the camera

/** Behind the menus somebody films a race that has nothing to do with you */
void ABellyStage::Television(float Dt)
{
	OrbitT += Dt;
	ShotT += Dt;
	if (!Others.Num()) return;
	const bool bPassed = Shot == 1 && Others.IsValidIndex(Star) && FVector::DotProduct(Others[Star].P - ShotAt, Others[Star].V) > 0.0 && FVector::Dist(Others[Star].P, ShotAt) > 34.0;
	if (Shot < 0 || ShotT > ShotLong || !Others.IsValidIndex(Star) || Others[Star].S.bDead || bPassed)
	{
		Shot = Shot < 0 ? 0 : (Shot + FMath::RandRange(1, 3)) % 4;
		ShotT = 0.f;
		ShotLong = FMath::FRandRange(6.5f, 10.f);
		Star = Ranks.Num() ? FMath::Max(0, Ranks[FMath::RandHelper(FMath::Min(5, Ranks.Num()))].Who) : 0;
		bFreshCam = true;
		if (Shot == 1)
		{
			// somebody with a long lens, at the edge of the track
			const FBellyRacer& R = Others[Star];
			const FBellySpot At = BellySim::OnWay(*L, R.Way + FMath::Max(55.0, R.V.Size() * 2.7));
			const double Side = FMath::RandBool() ? 1.0 : -1.0;
			ShotAt = At.C + At.R * (Side * (At.Half + 1.1)) + FVector(0, 0, FMath::FRandRange(1.9f, 3.6f));
			ShotLong = 14.f;
		}
	}
	const FBellyRacer& R = Others[Star];
	const FVector P = R.P + FVector(0, 0, 0.35);
	Focus = bFreshCam ? P : FMath::Lerp(Focus, P, Follow(Shot == 1 ? 16.f : 9.f, Dt));
	const float Want = (float)FMath::RadiansToDegrees(R.V.Size2D() > 3.0 ? YawOf(R.V) : R.Yaw);
	CamYaw = bFreshCam ? Want : CamYaw + Tip::Turn(CamYaw, Want) * Follow(3.f, Dt);
	const float Slope = (float)FMath::RadiansToDegrees(FMath::Atan2(R.V.Z, FMath::Max(R.V.Size2D(), 4.0)));
	CamPitch = bFreshCam ? Slope : CamPitch + (Slope - CamPitch) * Follow(3.f, Dt);
	FVector Eye;
	float Far = 76.f;
	switch (Shot)
	{
	case 1: Eye = ShotAt; Far = FMath::Clamp(2.f * (float)FMath::RadiansToDegrees(FMath::Atan(5.5 / FMath::Max(4.0, FVector::Dist(Eye, Focus)))), 16.f, 84.f); break;
	case 2: Eye = Focus - FRotator(-38.f + CamPitch * 0.4f, CamYaw + 25.f * FMath::Sin(OrbitT * 0.3f), 0).Vector() * 21.0; Far = 62.f; break;
	case 3: Eye = Focus + FRotator(CamPitch * 0.8f - 9.f, CamYaw + 16.f, 0).Vector() * 7.5 + FVector(0, 0, 2.0); Far = 66.f; break;
	default: Eye = Focus - FRotator(CamPitch * 0.8f - 11.f, CamYaw + 26.f * FMath::Sin(OrbitT * 0.21f), 0).Vector() * 6.6; Far = 86.f; break;
	}
	FVector Hit = FVector::ZeroVector, N = FVector::UpVector;
	if (BellySim::Below(*L, Eye + FVector(0, 0, 4.0), 5.0, Hit, N)) Eye.Z = FMath::Max(Eye.Z, Hit.Z + 0.8);
	Eye.Z = FMath::Max(Eye.Z, 1.5);
	EyeFov = bFreshCam ? Far : EyeFov + (Far - EyeFov) * Follow(6.f, Dt);
	EyeAt = Eye * Cm;
	EyeRot = (Focus - Eye).Rotation();
	// the menus are on the left, so the race is on the right
	if (Page == EBellyPage::Title) EyeRot.Yaw -= FMath::RadiansToDegrees(FMath::Atan(0.40 * FMath::Tan(FMath::DegreesToRadians(EyeFov * 0.5f))));
	bFreshCam = false;
}

void ABellyStage::Camera(float Dt)
{
	const UTipSettings* T = UTipSettings::Get();
	const FVector2D View = GEngine && GEngine->GameViewport ? [&] { FVector2D V; GEngine->GameViewport->GetViewportSize(V); return V; }() : FVector2D(1920, 1080);
	if (View.Y > 1.0) Aspect = (float)(View.X / View.Y);
	const float Calm = T->bCalm ? 0.35f : 1.f;
	Kick = FMath::Max(0.f, Kick - Dt * 2.2f);
	Shake = FMath::Max(0.f, FMath::Max(Shake, Fx->Shake) - Dt * 1.9f);
	if (Mode == EBellyMode::Show) { Rush = 0.f; Television(Dt); return; }

	const FVector P = Mine / Cm, V = S.V;
	const float Speed = (float)V.Size();
	// ---- which way: where it goes, and a little where the track goes
	const FBellySpot Ahead = BellySim::OnWay(*L, S.Way + 6.0 + Speed * 0.42, 0.0, S.Via);
	const double Path = Speed > 5.f ? YawOf(V) : S.Yaw;
	double Way = Path;
	float Slope = Speed > 5.f ? (float)FMath::RadiansToDegrees(FMath::Atan2(V.Z, FMath::Max(V.Size2D(), 4.0))) : 0.f;
	if (Ahead)
	{
		const FVector To = Ahead.C - P;
		const double D = To.Size2D();
		if (D > 3.0 && !S.bDead)
		{
			Way = Path + FMath::Clamp(FMath::FindDeltaAngleRadians(Path, YawOf(To)), -0.6, 0.6) * 0.42 + FMath::Clamp(FMath::FindDeltaAngleRadians(Path, S.Yaw), -0.6, 0.6) * 0.22;
			Slope = FMath::Lerp(Slope, (float)FMath::RadiansToDegrees(FMath::Atan2(To.Z + 0.3, D)), S.bGround ? 0.62f : 0.5f);
		}
	}
	const float Want = (float)FMath::RadiansToDegrees(Way), Low = -9.5f + FMath::Clamp(Slope, -42.f, 34.f) * 0.82f;
	if (bFreshCam) { CamYaw = Want; CamPitch = Low; }
	else if (!S.bDead)
	{
		CamYaw = FRotator::NormalizeAxis(CamYaw + Tip::Turn(CamYaw, Want) * Follow(4.5f + Speed * 0.07f, Dt));
		CamPitch += (Low - CamPitch) * Follow(5.5f, Dt);
	}
	else CamYaw = FRotator::NormalizeAxis(CamYaw + Dt * 14.f);
	// ---- a look around, as long as somebody wants it
	LookIdle = Keys.Look.IsNearlyZero(0.01) ? LookIdle + Dt : 0.f;
	LookYaw = FMath::Clamp(LookYaw + (float)Keys.Look.X, -170.f, 170.f);
	LookPitch = FMath::Clamp(LookPitch + (float)Keys.Look.Y, -45.f, 35.f);
	if (Mode == EBellyMode::Done) { LookYaw = FMath::Min(LookYaw + Dt * 30.f, 200.f); LookPitch += (3.f - LookPitch) * Follow(2.f, Dt); }
	else if (LookIdle > 0.7f) { const float K = Follow(FMath::Min(1.f, LookIdle - 0.7f) * (1.f + Speed * 0.12f), Dt); LookYaw -= LookYaw * K; LookPitch -= LookPitch * K; }

	// ---- from where
	const FVector Goal = P + FVector(0, 0, 0.62);
	if (bFreshCam) { Focus = Goal; CamBack = 3.9f; Fov = T->Fov * 0.86f; CamRoll = 0.f; }
	else
	{
		Focus.X = Goal.X;
		Focus.Y = Goal.Y;
		// hops are felt, not suffered
		Focus.Z += (Goal.Z - Focus.Z) * Follow(S.bGround ? 22.f : 11.f + Speed * 0.12f, Dt);
	}
	CamBack += ((3.75f + FMath::Min(Speed, 80.f) * 0.010f + (S.bFart ? 0.75f : 0.f)) - CamBack) * Follow(S.bFart ? 5.f : 2.5f, Dt);
	const FRotator R(FMath::Clamp(CamPitch + LookPitch, -70.f, 40.f), CamYaw + LookYaw + (Keys.bBehind ? 180.f : 0.f), 0);
	FVector Eye = Focus - R.Vector() * CamBack;
	if (!S.bDead)
	{
		// never inside the ice, and never on the wrong side of a barrier
		FBellySpot Road;
		BellySim::Find(*L, Eye, nullptr, &Road);
		if (Road && Road.H > -3.0 && Road.H < 8.0)
		{
			const double Over = FMath::Abs(Road.U) - (Road.Half - 0.35);
			if (Over > 0.0 && Over < 6.0 && (Road.U > 0.0 ? Road.RailR : Road.RailL) > 0.02f) Eye -= Road.R * (Road.U > 0.0 ? Over : -Over);
		}
		FVector Hit = FVector::ZeroVector, N = FVector::UpVector;
		if (BellySim::Below(*L, Eye + FVector(0, 0, 2.5), 3.4, Hit, N)) Eye.Z = FMath::Max(Eye.Z, Hit.Z + 0.55);
	}
	Eye.Z = FMath::Max(Eye.Z, 1.2);
	EyeAt = Eye * Cm;
	EyeRot = (Focus + R.Vector() * 2.0 - Eye).Rotation();
	// ---- it leans into corners, and with the track
	const float Lean = FMath::Clamp((float)(S.YawV * Speed) * 0.16f, -4.5f, 4.5f) - FMath::Clamp((float)FVector::DotProduct(S.N, FRotationMatrix(FRotator(0, CamYaw, 0)).GetUnitAxis(EAxis::Y)) * -14.f, -6.f, 6.f);
	CamRoll += ((S.bDead ? 0.f : Lean) - CamRoll) * Follow(4.f, Dt);
	EyeRot.Roll = CamRoll * Calm;
	const float Fast = Smooth(Speed, 30.f, 86.f);
	const float WantFov = FMath::Clamp(T->Fov * 0.86f + FMath::Min(Speed, 90.f) * 0.40f + (S.bFart ? 9.f : 0.f) + Kick * 6.f * Calm, 60.f, 128.f);
	Fov += (WantFov - Fov) * Follow(S.bFart || Kick > 0.f ? 7.f : 3.5f, Dt);
	EyeFov = Fov;
	Rush += (((S.bDead ? 0.f : Fast * 0.75f + (S.bFart ? 0.45f : 0.f)) + Kick * 0.25f) * Calm - Rush) * Follow(6.f, Dt);

	// ---- before the start: once around everybody
	const float Intro = Mode == EBellyMode::Ready ? FMath::Clamp((Countdown - LampsLong) / IntroLong, 0.f, 1.f) : 0.f;
	if (Intro > 0.f)
	{
		const double K = Smooth(1.f - Intro, 0.f, 1.f), Home1 = Smooth((float)K, 0.72f, 1.f);
		const FBellySpot At = BellySim::OnWay(*L, FMath::Lerp(52.0, S.Way - 5.0, K));
		const FVector From = At.C + At.R * (At.Half * FMath::Lerp(-0.75, 0.45, K)) + FVector(0, 0, FMath::Lerp(8.5, 1.5, FMath::Sqrt(K)));
		const FVector To = FMath::Lerp(BellySim::OnWay(*L, -14.0).C + FVector(0, 0, 0.8), P + FVector(0, 0, 0.6), K);
		const FQuat Rot = (To - From).Rotation().Quaternion();
		EyeAt = FMath::Lerp(From * Cm, EyeAt, Home1);
		EyeRot = FQuat::Slerp(Rot, EyeRot.Quaternion(), Home1).Rotator();
		EyeFov = FMath::Lerp(70.f, Fov, (float)Home1);
	}
	// ---- everything that hits you hits the camera, and speed never stands still
	const float K = (Shake * Shake + (S.bDead || !S.bGround ? 0.f : Fast * 0.055f) + (S.bFart ? 0.05f : 0.f)) * T->Shake * Calm, Now = (float)GetWorld()->GetTimeSeconds() * 23.f;
	EyeRot += FRotator(FMath::PerlinNoise1D(Now) * 5.f, FMath::PerlinNoise1D(Now + 40.f) * 5.f, FMath::PerlinNoise1D(Now + 90.f) * 6.f) * K;
	bFreshCam = false;
}

// ------------------------------------------------------------------------------------------------ sky, sea, noise

void ABellyStage::Around(float Dt)
{
	SeaClock += Dt;
	const bool bShow = Mode == EBellyMode::Show, bQuiet = Page == EBellyPage::Pause && !Boss->Online();
	const float Speed = bShow ? 0.f : (float)S.V.Size();
	FTipSkyIn In;
	const double Far = bShow ? (Others.Num() ? Others[0].Way : 0.0) : S.Best;
	In.Time = FMath::Fmod(L->Hour + FMath::Fmod(SeaClock, 600.0) * 0.05 + L->Hours * FMath::Clamp(Far / L->Length(), 0.0, 1.0), 900.0);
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
	if (Rush > 0.01f && Speed > 3.f)
	{
		const float Calm = UTipSettings::Get()->bCalm ? 0.35f : 1.f;
		Q.Rush = FMath::Clamp(Rush, 0.f, 1.3f);
		Q.Streaks = (Smooth(Speed, 42.f, 88.f) * 0.8f + (S.bFart ? 0.5f : 0.f)) * Calm;
		FVector2f At;
		float Metres;
		if (Project(EyeAt + S.V.GetSafeNormal() * 1.0e5, At, Metres)) Q.RushAt = FVector2f(FMath::Clamp(0.5f + At.X * 0.5f, 0.2f, 0.8f), FMath::Clamp(0.5f + At.Y * 0.5f, 0.25f, 0.75f));
	}
	Air->Step(Q, Dt);
	Fx->Step(Dt, SeaClock, 1.0, EyeAt);
	// the ship of the other game is far, far away
	Sea->Step(Dt, SeaClock, 1.0, EyeAt, 1.0e5, 0.0, nullptr, nullptr);

	// ---- what can be heard
	const bool bIn = !bShow && !bQuiet && !S.bDead;
	const auto Slowly = [&](float& X, float To, float Rate) { X += (To - X) * Follow(Rate, Dt); };
	Slowly(SlideHear, bIn && S.bGround ? FMath::Clamp(Speed / 30.f, 0.f, 1.f) : 0.f, 16.f);
	Slowly(ScrapeHear, bIn && (S.bScrape || S.bDrift || FMath::Abs(S.Slip) > 0.22) && S.bGround ? FMath::Clamp(Speed / 26.f, 0.f, 1.f) * (S.bScrape ? 1.f : FMath::Clamp((float)FMath::Abs(S.Slip) * 2.4f, 0.f, 0.9f)) : 0.f, 14.f);
	Slowly(RushHear, bIn ? Smooth(Speed, 10.f, 75.f) : 0.f, 5.f);
	if (SlideHear > 0.02f) Sound->Loop(LoopSlide, "slide_loop", SlideHear * 0.9f, 0.72f + FMath::Min(Speed, 90.f) * 0.0105f);
	if (ScrapeHear > 0.02f) Sound->Loop(LoopScrape, "scrape_loop", ScrapeHear, 0.85f + Speed * 0.004f);
	if (RushHear > 0.02f) Sound->Loop(LoopRush, "amb_wind", RushHear * 1.2f, 0.95f + Speed * 0.009f);
	if (bIn && S.bFart) Sound->Loop(LoopFart, "fart_loop", 1.f, 0.9f + S.FartT * 0.10f + 0.05f * FMath::Sin(S.FartT * 13.f), nullptr, 0.05f, 0.08f);
	Sound->Loop(LoopSea, "amb_sea", bShow ? 0.5f : 0.25f);
	if (L->Storm > 0.2f) Sound->Loop(LoopStorm, "amb_storm", L->Storm * 0.6f);
	const FTribune* Loud = nullptr;
	for (const FTribune& T : Tribunes) if (!Loud || FVector::DistSquared(T.At * Cm, EyeAt) < FVector::DistSquared(Loud->At * Cm, EyeAt)) Loud = &T;
	if (Loud && !bQuiet && FVector::Dist(Loud->At * Cm, EyeAt) < 22000.0) { const FVector At = Loud->At * Cm; Sound->Loop(LoopCrowd, "crowd_loop", 0.35f + 0.65f * Loud->Cheer, 1.f, &At, 0.6f, 0.8f); }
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