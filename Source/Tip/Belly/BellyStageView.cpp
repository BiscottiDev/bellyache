// What the rules say, shown: bodies, things that move, the camera, the sky, the noise.
#include "Belly/BellyStage.h"

#include "Anim/TipPenguin.h"
#include "Audio/TipSound.h"
#include "Belly/BellyGame.h"
#include "Belly/BellySave.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Core/Config.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/TipSettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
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

	/** What a model needs to swim, see Art/shaders/animal.hlsl */
	void Swim(UTipModel* M, float Phase, float Power, float Waves, float Inner, float Start, float Length, float Span)
	{
		M->SetCustomPrimitiveDataVector4(4, FVector4(Phase, 0, Power, Waves));
		M->SetCustomPrimitiveDataVector4(8, FVector4(Inner, 0, 1.f / Length, Start));
		M->SetCustomPrimitiveDataVector4(12, FVector4(Span, 0, 0, 0));
	}

	/** How high somebody hops out of the lava, so long after having sat down in it. Metres */
	double HotHop(float T) { return 0.1 + 7.6 * T - 8.2 * T * T; }

	double YawOf(const FVector& D) { return FMath::Atan2(D.Y, D.X); }
	double Between(double A, double B, double K) { return A + FMath::FindDeltaAngleRadians(A, B) * K; }
	FVector Nose(double Yaw) { return FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.0); }
}

// ------------------------------------------------------------------------------------------------ bellies

void ABellyStage::ShowBody(ATipPenguin* B, FQuat& F, const FQuat& Q, const FVector& P, const FVector& V, const FVector& N, double Yaw, float Slip, float Steer, uint8 Flags, float Dt, bool bSnap)
{
	// The penguin only knows how to turn about its own upright axis. So it slides over flat ground in a frame of its own, and the frame leans
	const bool bGround = (Flags & 1) != 0;
	const double Speed = V.Size();
	const FVector Top = Q.GetUpVector();
	FVector Up = N.GetSafeNormal(1e-6, Top);
	if (!bGround && Speed > 3.0)
	{
		// in the air the beak follows the way it flies
		const FVector D = V / Speed;
		Up = FMath::Lerp(Top, (Top - D * FVector::DotProduct(D, Top)).GetSafeNormal(1e-6, Top), 0.75).GetSafeNormal(1e-6, Top);
	}
	const FVector Z = bSnap ? Up : FMath::Lerp(F.GetUpVector(), Up, Follow(bGround ? 26.f : 7.f, Dt)).GetSafeNormal(1e-6, Up);
	F = FQuat::FindBetweenNormals(Top, Z) * Q;
	FTipBodyIn In;
	In.At = (P - Z * FBellyState::Radius) * Cm;
	In.Vel = Nose(Yaw) * (Speed * Cm);
	In.Yaw = (float)FMath::RadiansToDegrees(Yaw);
	In.bGround = bGround;
	In.bSlide = In.bRace = true;
	In.bBeans = (Flags & 2) != 0;
	In.Steer = Steer;
	In.Edge = Smooth((float)FMath::Abs(Slip), 0.12f, 0.55f);
	if (Speed > 2.0) In.Yaw += 30.f * Steer;                 // the eyes are in the corner long before the belly
	B->Daylight = 1.f;
	if (bSnap) B->Teleport(In);
	else B->Step(In, Dt);
	// it leans into where it wants to go
	const double Lean = FMath::Clamp(Steer * 0.20 - Slip * 0.42, -0.62, 0.62);
	B->SetActorLocationAndRotation(In.At, F * FQuat(FVector::UpVector, Yaw) * FQuat(FVector::ForwardVector, -Lean));
}

/** The clouds behind somebody who had beans */
void ABellyStage::Smell(const FVector& P, const FVector& V, const FVector& Nose1, const FVector& Up, float& T, float Dt, float K)
{
	if (FVector::DistSquared(P * Cm, EyeAt) > FMath::Square(12000.0)) return;
	T += Dt * 46.f * K;
	int32 n = FMath::Min((int32)T, 5);
	if (n < 1) return;
	T = FMath::Min(T - n, 1.f);
	const FVector Back = -Nose1, Tail = P + Back * 0.55 + Up * 0.06;
	for (; n > 0; --n)
	{
		FTipBit B;
		B.Kind = ETipBit::Smoke;
		B.At = (Tail + Back * (FMath::FRand() * V.Size() * Dt) + FMath::VRand() * 0.07) * Cm;
		B.V = (V * 0.38 + Back * FMath::FRandRange(3.f, 8.f) + FMath::VRand() * 1.1 + Up * 0.8) * Cm;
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
	const double Yaw = bJump || S.bTurned != Was.bTurned ? S.Yaw : Between(Was.Yaw, S.Yaw, K);
	Mine = P * Cm;
	NoseYaw = (float)FMath::RadiansToDegrees(Yaw);
	Beak = S.bTurned ? S.Q.RotateVector(Nose(Yaw)) : Nose(Yaw);
	const bool bSnow = S.bDead && S.Death == EBellyDeath::Snow, bWall = S.bDead && S.Death == EBellyDeath::Wall, bFell = S.bDead && S.Death == EBellyDeath::Fell, bLoop = S.bDead && S.Death == EBellyDeath::Loop, bLava = S.bDead && S.Death == EBellyDeath::Lava;
	const bool bSee = Mode != EBellyMode::Show && (!S.bDead || bSnow || bWall || bFell || bLoop || bLava || S.Death == EBellyDeath::Squashed || S.Death == EBellyDeath::None);
	Me->SetActorHiddenInGame(!bSee);
	Fall = 9.f;
	if (!bSee) { bFreshBody = true; }
	else
	{
		ShowBody(Me, Frame_, S.Q, P, bSnow ? FVector::ZeroVector : S.V, S.N, Yaw, (float)S.Slip, S.Steer, (uint8)((S.bGround ? 1 : 0) | (S.bFart ? 2 : 0)), Dt, bFreshBody);
		bFreshBody = false;
		if (S.bDead) FlatT += Dt;
		if (S.bDead && S.Death == EBellyDeath::Squashed) Me->SetActorScale3D(FVector(1.0 + 0.5 * FMath::Min(1.f, FlatT * 12.f), 1.0 + 0.5 * FMath::Min(1.f, FlatT * 12.f), 0.16));
		if (bWall)
		{
			// a pancake that thinks for a moment, and then goes down the wall
			const float Flat = FMath::Min(1.f, FlatT * 14.f), Wob = FMath::Exp(-FlatT * 6.f) * FMath::Sin(FlatT * 38.f), Late = FMath::Max(0.f, FlatT - 0.45f);
			const FQuat R = FQuat(FVector::UpVector, Yaw) * FQuat(FVector::ForwardVector, 0.05 * FMath::Sin(FlatT * 9.f)) * FQuat(FVector::RightVector, -1.15 * Flat);
			Me->SetActorScale3D(FVector(1.0 + 0.45 * Flat + 0.12 * Wob, 1.0 + 0.45 * Flat - 0.12 * Wob, FMath::Lerp(1.f, 0.24f, Flat)));
			Me->SetActorLocationAndRotation((P - FVector(0, 0, 0.9 * Late * Late)) * Cm, R);
		}
		const auto Lie = [&](const FVector& At, const FQuat& R) { Me->SetActorLocationAndRotation(At * Cm - R.RotateVector(FVector(0, 0, FBellyState::Radius * Cm)), R); };
		// a long way down: it turns over and over, and gets smaller
		if (bFell) Lie(P + FVector(0, 0, FBellyState::Radius) + S.V * FlatT - FVector(0, 0, 0.5 * BellySim::Gravity * FlatT * FlatT), FQuat(FVector(0.30, 0.90, 0.25).GetSafeNormal(), -FlatT * 7.0) * FQuat(FVector::UpVector, Yaw));
		// on its back, and still turning
		if (bLoop) Lie(P + FVector(0, 0, 0.30), FQuat(FVector::UpVector, Yaw + 3.4 * (1.0 - FMath::Exp(-FlatT * 1.9))) * FQuat(FVector::ForwardVector, UE_DOUBLE_PI + 0.16 * FMath::Sin(FlatT * 19.f) * FMath::Exp(-FlatT * 1.5f)));
		if (bLava)
		{
			// in, and out again at once, with its tail on fire
			const FVector At = P + FVector(0, 0, HotHop(FlatT));
			Lie(At, FQuat(FVector::UpVector, Yaw + FlatT * 3.0) * FQuat(FVector::RightVector, -0.9 + FlatT * 6.5));
			if (FlatT < 1.15f && (SmellT += Dt) > 0.02f)
			{
				SmellT = 0.f;
				Fx->Steam(At * Cm, 1, 0.55f, 0.9f, FLinearColor(0.07f, 0.06f, 0.055f), 0.55f);
				Fx->Sparks(At * Cm, 3, FLinearColor(1.f, 0.42f, 0.08f), 2.2f, 0.09f, 0.55f);
				Fx->Light(At * Cm, 7.f, FLinearColor(3.f, 1.f, 0.2f));
			}
		}
		if (bSnow)
		{
			// head first, and the feet have an opinion about it
			const FQuat R = FQuat(FVector::UpVector, Yaw + 0.10 * FMath::Sin(FlatT * 21.f)) * FQuat(FVector::RightVector, 1.75 * FMath::Min(1.f, FlatT * 7.f) + 0.12 * FMath::Sin(FlatT * 17.f));
			Me->SetActorLocationAndRotation((P + FVector(0, 0, 0.15)) * Cm - R.RotateVector(FVector(0, 0, FBellyState::Radius * Cm)), R);
		}
		if ((S.bGround || S.bSnow) && !S.bDead) Spray(P, S.V, S.N, (float)S.Slip, (uint8)((S.bScrape ? 1 : 0) | (S.bSnow ? 2 : 0) | 4), DustT, Dt);
		if (S.bFart) Smell(P, S.V, Beak, S.Up(), SmellT, Dt, 1.f);
		if (S.bDrift && S.bGround && !S.bDead) Drifting(P, S.V, S.N, (float)S.Slip, S.DriftT, SparkT, Dt);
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
			if (const double Now = V.Size(); L->bSoar && Now > 1.0) V *= 1.0 - BellySim::Drag(Now) * 0.9 * Dt1 / Now;
			V.Z -= L->Gravity * Dt1;
		}
	}
	ShowRings(P, bFly, bNow);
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
			R.Yaw = bFar || R.S.bTurned != R.Was.bTurned ? R.S.Yaw : Between(R.Was.Yaw, R.S.Yaw, K);
			R.Q = R.S.Q;
			R.Slip = (float)R.S.Slip;
			R.Steer = R.S.Steer;
			R.Way = R.S.Way;
			R.Flags = (uint8)((R.S.bGround ? 1 : 0) | (R.S.bFart ? 2 : 0) | (R.S.bDead ? 4 : 0) | (R.S.bDrift ? 32 : 0));
			bShow = !R.S.bDead;
		}
		else if (R.bGhost)
		{
			const FBellyGhost::FSample Q = OwnRun.At(Mode == EBellyMode::Ready ? 0.0 : S.Run);
			bJump |= FVector::DistSquared(FVector(Q.P), R.P) > 64.0;
			R.P = FVector(Q.P);
			R.V = FVector(Q.V);
			R.N = FVector(Q.N);
			if (Dt > 1e-4f && !bJump) R.Steer += (FMath::Clamp((float)(FMath::FindDeltaAngleRadians(R.Yaw, (double)Q.Yaw) / Dt) / 1.3f, -1.f, 1.f) - R.Steer) * Follow(7.f, Dt);
			R.Yaw = Q.Yaw;
			R.Way = Q.Way;
			R.Flags = Q.Flags;
			R.bDone = S.Run > OwnRun.Time;
			// right on top of you there is nothing to see but fog
			bShow = !(Q.Flags & 4) && S.Run < OwnRun.Time + 1.0 && FVector::Dist(R.P, S.P) > 1.6;
		}
		else bShow = (R.Flags & 16) && !(R.Flags & 4) && R.Silence < 4.f;
		// a ghost only knows where it was, not which way was up there: the road does
		if (R.bGhost) BellySim::FrameAt(*L, R.P, R.Way, R.Q);
		const double Far = FVector::Dist(R.P * Cm, EyeAt) / Cm;
		bShow = bShow && Far < 520.0;
		// somebody between the lens and you is not drawn: you have to see where you go
		if (bShow && Mode != EBellyMode::Show && Far < 4.2)
		{
			const FVector Eye = EyeAt / Cm, Me1 = Mine / Cm, D = (Me1 - Eye).GetSafeNormal(), To = R.P + FVector(0, 0, 0.3) - Eye;
			const double Along = FVector::DotProduct(To, D), Beside = (To - D * Along).Size();
			if (Far < 1.5 || (Along > -0.5 && Along < FVector::Dist(Me1, Eye) - 1.1 && Beside < 1.05)) bShow = false;
		}
		if (bShow != R.bShown) { R.bShown = bShow; R.Body->SetActorHiddenInGame(!bShow); bJump = true; }
		if (!bShow) continue;
		ShowBody(R.Body, R.Frame, R.Q, R.P, R.V, R.N, R.Yaw, R.Slip, R.Steer, R.Flags, Dt, bJump || Far > 170.0);
		R.bFresh = false;
		if (R.bGhost) continue;
		// a friend only tells where the beak points: the rest follows
		if (!R.bDrives && R.V.SizeSquared() > 36.0) R.Slip = (float)FMath::FindDeltaAngleRadians(R.Yaw, YawOf(R.Q.UnrotateVector(R.V)));
		if (R.Flags & 1) Spray(R.P, R.V, R.N, R.Slip, (uint8)(R.bDrives ? (R.S.bScrape ? 1 : 0) | (R.S.bSnow ? 2 : 0) : 0), R.DustT, Dt);
		if (R.Flags & 2) Smell(R.P, R.V, R.Q.RotateVector(Nose(R.Yaw)), R.Q.GetUpVector(), R.SmellT, Dt, 0.8f);
		R.EdgeT = (R.Flags & 32) ? R.EdgeT + Dt : 0.f;
		if ((R.Flags & 33) == 33) Drifting(R.P, R.V, R.N, R.Slip, R.EdgeT, R.SparkT, Dt, 0.7f);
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
		// who jumps right through the beam should not see it from inside
		{
			const FVector To = Eye - G.At;
			const bool bIn = FMath::Abs(FVector::DotProduct(To, G.F)) < 5.5 && FMath::Abs(To.Z) < 3.4;
			if (G.Mesh->IsVisible() == bIn) G.Mesh->SetVisibility(!bIn);
		}
		G.Mat->SetVectorParameterValue("Accent", FLinearColor(0.10f, 1.f, 0.35f));
		G.Mat->SetVectorParameterValue("Live", FLinearColor(1.f, Y, Bright + 0.4f * Y, W));
		G.Mat->SetVectorParameterValue("Race", FLinearColor(0.f, 0.f, Night, 0.f));
	}
	Ice->SetVectorParameterValue("Live", FLinearColor(1.f, 0.f, Bright, 0.f));
	Ice->SetVectorParameterValue("Race", FLinearColor((float)S.Speed(), !bShow && UBellySave::Get()->bLine ? 1.f : 0.f, Night, Sky->North));
	ShowNight(Dt);
	ShowTrails(Dt);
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
bool ABellyStage::Hides(const FVector& A, const FVector& B)
{
	const FVector A1 = A * Cm, B1 = B * Cm;
	if (!bStumps)
	{
		bStumps = true;
		for (const UActorComponent* K : Made)
		{
			const UInstancedStaticMeshComponent* C = Cast<UInstancedStaticMeshComponent>(K);
			if (!C || !C->GetStaticMesh()) continue;
			const FBox Box = C->GetStaticMesh()->GetBoundingBox();
			const FVector Half = Box.GetExtent();
			for (const FInstancedStaticMeshInstanceData& I : C->PerInstanceSMData)
			{
				const FVector Size = I.Transform.GetScaleVector() * Half / Cm;
				if (Size.Z > 0.9) Stumps.Add({ I.Transform.TransformPosition(Box.GetCenter()) / Cm, FMath::Max(Size.X, Size.Y) * 0.6, Size.Z * 0.9 });
			}
		}
	}
	const FVector2D To(B.X - A.X, B.Y - A.Y);
	const double Long2 = FMath::Max(To.SizeSquared(), 1e-6);
	for (const FStump& Q : Stumps)
	{
		const FVector2D Off(Q.C.X - A.X, Q.C.Y - A.Y);
		const double T = FMath::Clamp(FVector2D::DotProduct(Off, To) / Long2, 0.0, 1.0);
		if ((Off - To * T).SizeSquared() < Q.R * Q.R && FMath::Abs(FMath::Lerp(A.Z, B.Z, T) - Q.C.Z) < Q.H) return true;
	}
	// everything else, triangle by triangle
	for (UActorComponent* K : Made)
	{
		UProceduralMeshComponent* C = Cast<UProceduralMeshComponent>(K);
		if (!C || !C->IsVisible() || !FMath::LineBoxIntersection(C->Bounds.GetBox(), A1, B1, B1 - A1)) continue;
		if (const UMaterialInterface* M = C->GetMaterial(0); !M || (M->GetBlendMode() != BLEND_Opaque && M->GetBlendMode() != BLEND_Masked)) continue;
		const FTransform& W = C->GetComponentTransform();
		const FVector O = W.InverseTransformPosition(A1), D = W.InverseTransformPosition(B1) - O;
		for (int32 s = 0; s < C->GetNumSections(); ++s)
		{
			const FProcMeshSection* Q = C->GetProcMeshSection(s);
			if (!Q || !FMath::LineBoxIntersection(Q->SectionLocalBox.ExpandBy(1.0), O, O + D, D)) continue;
			const TArray<FProcMeshVertex>& V = Q->ProcVertexBuffer;
			const TArray<uint32>& I = Q->ProcIndexBuffer;
			for (int32 i = 0; i + 2 < I.Num(); i += 3)
			{
				const FVector& V0 = V[I[i]].Position;
				const FVector E1 = V[I[i + 1]].Position - V0, E2 = V[I[i + 2]].Position - V0, H = FVector::CrossProduct(D, E2);
				const double Det = FVector::DotProduct(E1, H);
				if (FMath::Abs(Det) < 1e-9) continue;
				const FVector S1 = O - V0;
				const double U = FVector::DotProduct(S1, H) / Det;
				if (U < 0.0 || U > 1.0) continue;
				const FVector X = FVector::CrossProduct(S1, E1);
				const double Y = FVector::DotProduct(D, X) / Det, T = FVector::DotProduct(E2, X) / Det;
				if (Y >= 0.0 && U + Y <= 1.0 && T > 0.0 && T < 0.995) return true;
			}
		}
	}
	return false;
}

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
			// not behind the barrier: there stands all sorts of things. Above it nothing ever does
			ShotAt = At.C + At.R * (Side * (At.Half - 0.4)) + FVector(0, 0, FMath::FRandRange(2.1f, 3.8f));
			ShotLong = 14.f;
		}
	}
	const FBellyRacer& R = Others[Star];
	const FVector P = R.P + FVector(0, 0, 0.35);
	Focus = bFreshCam ? P : FMath::Lerp(Focus, P, Follow(Shot == 1 ? 16.f : 9.f, Dt));
	// who goes over the top is filmed from the side, and from far enough away to see all of it
	const bool bOver = R.S.bTurned;
	const float Want = bOver ? CamYaw : (float)FMath::RadiansToDegrees(R.V.Size2D() > 3.0 ? YawOf(R.V) : R.Yaw);
	CamYaw = bFreshCam ? Want : CamYaw + Tip::Turn(CamYaw, Want) * Follow(3.f, Dt);
	const float Slope = bOver ? 0.f : (float)FMath::RadiansToDegrees(FMath::Atan2(R.V.Z, FMath::Max(R.V.Size2D(), 4.0)));
	CamPitch = bFreshCam ? Slope : CamPitch + (Slope - CamPitch) * Follow(3.f, Dt);
	ShotWide = bFreshCam ? (bOver ? 1.f : 0.f) : ShotWide + ((bOver ? 1.f : 0.f) - ShotWide) * Follow(bOver ? 3.5f : 1.6f, Dt);
	float Far = 76.f;
	const auto EyeOf = [&](int32 Which)
	{
		FVector Eye;
		Far = 76.f;
		switch (Which)
		{
		case 1: Eye = ShotAt; Far = FMath::Clamp(2.f * (float)FMath::RadiansToDegrees(FMath::Atan(5.5 / FMath::Max(4.0, FVector::Dist(Eye, Focus)))), 16.f, 84.f); break;
		case 2: Eye = Focus - FRotator(-38.f + CamPitch * 0.4f, CamYaw + 25.f * FMath::Sin(OrbitT * 0.3f), 0).Vector() * 21.0; Far = 62.f; break;
		case 3: Eye = Focus + FRotator(CamPitch * 0.8f - 9.f, CamYaw + 16.f, 0).Vector() * 7.5 + FVector(0, 0, 2.0); Far = 66.f; break;
		default: Eye = Focus - FRotator(CamPitch * 0.8f - 11.f, CamYaw + 26.f * FMath::Sin(OrbitT * 0.21f), 0).Vector() * 6.6; Far = 86.f; break;
		}
		if (ShotWide > 0.01f && Which != 1)
		{
			const FVector Beside = Focus - FRotator(-7.f, CamYaw + 64.f, 0).Vector() * 19.0;
			Eye = FMath::Lerp(Eye, Beside, (double)Smooth(ShotWide, 0.f, 1.f));
			Far = FMath::Lerp(Far, 74.f, ShotWide);
		}
		FVector Hit = FVector::ZeroVector, N = FVector::UpVector;
		if (BellySim::Below(*L, Eye + FVector(0, 0, 4.0), 5.0, Hit, N)) Eye.Z = FMath::Max(Eye.Z, Hit.Z + 0.8);
		if (L->Wet()) Eye.Z = FMath::Max(Eye.Z, 1.5);
		return Eye;
	};
	// nobody broadcasts a wall: if there is anything between the lens and the star, somebody else has a better place
	FVector Eye = EyeOf(Shot);
	if (bFreshCam || (LookT -= Dt) <= 0.f)
	{
		bool bSeen = !Hides(Eye, Focus);
		if (bFreshCam) for (int32 i = 0; i < 3 && !bSeen; ++i)
		{
			Shot = Shot == 0 ? 2 : Shot == 2 ? 3 : 0;
			ShotLong = FMath::Min(ShotLong, 8.f);
			Eye = EyeOf(Shot);
			bSeen = !Hides(Eye, Focus);
		}
		BlindT = bSeen ? 0.f : BlindT + (bFreshCam ? 0.f : 0.05f);
		LookT = 0.05f;
		if (BlindT > 0.19f) { BlindT = 0.f; ShotT = ShotLong + 1.f; }
	}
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

	const FVector P = Mine / Cm;
	const float Speed = (float)S.V.Size();
	// ---- which way is up? On a road that turns over the lens turns with it, a moment later. Everything below is measured in its own flat world
	const bool bOver = S.bTurned && !S.bDead;
	{
		const FQuat Goal1 = bOver ? S.Q : FQuat::Identity;
		if (bFreshCam) CamQ = Goal1;
		else if (bOver || CamQ.AngularDistance(FQuat::Identity) > 0.002)
		{
			const FVector D = CamQ.RotateVector(FRotator(CamPitch, CamYaw, 0).Vector());
			CamQ = FQuat::Slerp(CamQ, Goal1, Follow(bOver ? 13.f : S.bFell || S.bDead ? 6.f : 10.f, Dt));
			// back in the world: it only rolls, and goes on looking to where it looked
			if (!bOver) { const FRotator A = CamQ.UnrotateVector(D).Rotation(); CamYaw = (float)A.Yaw; CamPitch = (float)A.Pitch; }
		}
		else CamQ = FQuat::Identity;
	}
	const bool bTilt = !CamQ.Equals(FQuat::Identity, 1e-6);
	const FVector V = bTilt ? CamQ.UnrotateVector(S.V) : S.V, Top = bTilt ? CamQ.GetUpVector() : FVector::UpVector;
	const double NoseWay = bTilt ? YawOf(CamQ.UnrotateVector(Beak)) : S.Yaw;
	// ---- which way: where it goes, and a little where the track goes
	const FBellySpot Ahead = BellySim::OnWay(*L, S.Way + 6.0 + Speed * 0.42, 0.0, S.Via);
	const double Path = Speed > 5.f ? YawOf(V) : NoseWay;
	double Way = Path;
	float Slope = Speed > 5.f ? (float)FMath::RadiansToDegrees(FMath::Atan2(V.Z, FMath::Max(V.Size2D(), 4.0))) : 0.f, Rises = 0.f;
	if (Ahead)
	{
		const FVector To = bTilt ? CamQ.UnrotateVector(Ahead.C - P) : Ahead.C - P;
		const double D = To.Size2D();
		if (D > 3.0 && !S.bDead)
		{
			Way = Path + FMath::Clamp(FMath::FindDeltaAngleRadians(Path, YawOf(To)), -0.6, 0.6) * 0.42 + FMath::Clamp(FMath::FindDeltaAngleRadians(Path, NoseWay), -0.6, 0.6) * 0.22;
			const float Up = (float)FMath::RadiansToDegrees(FMath::Atan2(To.Z + 0.3, D));
			Slope = FMath::Lerp(Slope, Up, S.bGround ? 0.62f : 0.5f);
			// a road that bends up in front of the eyes: the lens stays where it is above the ice, and only looks up
			if (bOver) { Rises = FMath::Clamp(Up, -10.f, 50.f); Slope = FMath::Clamp(Slope * 0.12f, -6.f, 4.f); }
		}
	}
	const float Want = (float)FMath::RadiansToDegrees(Way), Low = -9.5f + FMath::Clamp(Slope, -42.f, 34.f) * 0.82f;
	if (bFreshCam) { CamYaw = Want; CamPitch = Low; }
	else if (!S.bDead)
	{
		CamYaw = FRotator::NormalizeAxis(CamYaw + Tip::Turn(CamYaw, Want) * Follow(4.5f + Speed * 0.07f, Dt));
		CamPitch += (Low - CamPitch) * Follow(5.5f, Dt);
	}
	else
	{
		CamYaw = FRotator::NormalizeAxis(CamYaw + Dt * 14.f);
		// whoever falls off the world is looked after
		if (S.Death == EBellyDeath::Fell) CamPitch += (-66.f - CamPitch) * Follow(4.5f, Dt);
		// and whoever hops out of the lava has an audience
		if (S.Death == EBellyDeath::Lava) CamPitch += (-11.f - CamPitch) * Follow(9.f, Dt);
	}
	// ---- a look around, as long as somebody wants it
	LookIdle = Keys.Look.IsNearlyZero(0.01) ? LookIdle + Dt : 0.f;
	if (TestLook != FVector2D::ZeroVector) { LookYaw = (float)TestLook.X; LookPitch = (float)TestLook.Y; LookIdle = 0.f; }
	LookYaw = FMath::Clamp(LookYaw + (float)Keys.Look.X, -170.f, 170.f);
	LookPitch = FMath::Clamp(LookPitch + (float)Keys.Look.Y, -45.f, 35.f);
	if (Mode == EBellyMode::Done) { LookYaw = FMath::Min(LookYaw + Dt * 30.f, 200.f); LookPitch += (3.f - LookPitch) * Follow(2.f, Dt); }
	else if (LookIdle > 0.7f) { const float K = Follow(FMath::Min(1.f, LookIdle - 0.7f) * (1.f + Speed * 0.12f), Dt); LookYaw -= LookYaw * K; LookPitch -= LookPitch * K; }

	// ---- from where
	const bool bHot = S.bDead && S.Death == EBellyDeath::Lava;
	const FVector Goal = P + Top * (bOver ? 0.70 : 0.62) + FVector(0, 0, bHot ? FMath::Max(0.0, HotHop(FlatT)) * 0.55 : 0.0);
	if (bFreshCam) { Focus = Goal; CamBack = 3.9f; Fov = T->Fov * 0.86f; CamRoll = 0.f; }
	else
	{
		// hops are felt, not suffered
		const double Late = FVector::DotProduct(Goal - Focus, Top);
		Focus = Goal - Top * (Late * (1.0 - Follow(S.bGround ? (bTilt ? 40.f : 22.f) : 11.f + Speed * 0.12f, Dt)));
	}
	CamBack += ((3.75f + FMath::Min(Speed, 80.f) * 0.010f + (S.bFart ? 0.75f : 0.f)) - CamBack) * Follow(S.bFart ? 5.f : 2.5f, Dt);
	const FRotator R(FMath::Clamp(CamPitch + LookPitch, -70.f, 40.f), CamYaw + LookYaw + (Keys.bBehind ? 180.f : 0.f), 0);
	const FVector Look1 = bTilt ? CamQ.RotateVector(R.Vector()) : R.Vector();
	FVector Eye = Focus - Look1 * CamBack;
	// never inside the ice, and never on the wrong side of a barrier
	if (!S.bDead)
	{
		FBellySpot Road;
		BellySim::Find(*L, Eye, nullptr, &Road, nullptr, nullptr, &S.Way);
		if (Road && Road.H > -3.0 && Road.H < 8.0 && FVector::DotProduct(Road.N, Top) > 0.3)
		{
			const double Over = FMath::Abs(Road.U) - (Road.Half - 0.35);
			if (Over > 0.0 && Over < 6.0 && (Road.U > 0.0 ? Road.RailR : Road.RailL) > 0.02f) Eye -= Road.R * (Road.U > 0.0 ? Over : -Over);
		}
	}
	// feet that wave out of a drift are looked at from above
	else if (S.Death == EBellyDeath::Snow || S.Death == EBellyDeath::Loop) Eye.Z = FMath::Max(Eye.Z, P.Z + 1.7);
	else if (bHot) Eye.Z = FMath::Max(Eye.Z, P.Z + 1.3);
	{
		FVector Hit = FVector::ZeroVector, N = FVector::UpVector;
		if (bTilt)
		{
			FBellySpot Ice1;
			BellySim::Find(*L, Eye + Top * 1.4, &Ice1, nullptr, nullptr, nullptr, &S.Way);
			if (Ice1 && Ice1.H < 2.0 && FVector::DotProduct(Ice1.N, Top) > 0.2) Eye += Ice1.N * (2.0 - Ice1.H);
		}
		else if (BellySim::Below(*L, Eye + FVector(0, 0, 2.5), 3.4, Hit, N)) Eye.Z = FMath::Max(Eye.Z, Hit.Z + 0.55);
	}
	if (L->Wet()) Eye.Z = FMath::Max(Eye.Z, 1.2);
	EyeAt = Eye * Cm;
	EyeRot = (bTilt ? CamQ.UnrotateVector(Focus + Look1 * 2.0 - Eye) : Focus + Look1 * 2.0 - Eye).Rotation();
	{
		// up to where the road goes, but whoever is on it stays in the picture
		const FVector Me1 = EyeRot.UnrotateVector(bTilt ? CamQ.UnrotateVector(P - Eye) : P - Eye);
		const float Below1 = (float)FMath::RadiansToDegrees(FMath::Atan2(-Me1.Z, FMath::Max(Me1.X, 0.1))), HalfV = FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Fov * 0.5f)) * 0.5625f));
		CamAim += ((bOver ? FMath::Clamp(Rises * 0.38f, -5.f, FMath::Max(0.f, HalfV * 0.66f - Below1)) : 0.f) - CamAim) * Follow(bFreshCam ? 1000.f : 7.f, Dt);
	}
	EyeRot.Pitch += CamAim;
	// ---- it leans into corners, and with the track
	const float Lean = FMath::Clamp((float)(S.YawV * Speed) * 0.16f, -4.5f, 4.5f) - FMath::Clamp((float)FVector::DotProduct(bTilt ? CamQ.UnrotateVector(S.N) : S.N, FRotationMatrix(FRotator(0, CamYaw, 0)).GetUnitAxis(EAxis::Y)) * -14.f, -6.f, 6.f);
	CamRoll += ((S.bDead ? 0.f : Lean) - CamRoll) * Follow(4.f, Dt);
	EyeRot.Roll = CamRoll * Calm;
	if (bTilt) EyeRot = (CamQ * EyeRot.Quaternion()).Rotator();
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
	// where the clock runs with the race, it runs smoothly: also when somebody starts again farther back
	const double Hour = TestHour >= 0.0 ? TestHour : L->HourAt(FMath::Clamp(Far / L->Length(), 0.0, 1.0)) + (L->Day.Num() ? 0.0 : FMath::Fmod(SeaClock, 600.0) * 0.05);
	HourNow = HourNow < 0.0 || FMath::Abs(Hour - HourNow) > 60.0 ? Hour : HourNow + (Hour - HourNow) * Follow(2.5f, Dt);
	In.Time = FMath::Fmod(HourNow, 900.0);
	In.Mood = L->Mood;
	In.Storm = L->Storm;
	In.Aurora = L->Aurora;
	In.Meteors = L->Meteors;
	In.Heat = L->Heat;
	In.World = (int32)L->World;
	In.Cave = L->World == EBellyWorld::Cave ? 1.f : 0.f;
	In.Wind = L->World == EBellyWorld::Moon ? FVector::ZeroVector : L->World == EBellyWorld::Deep ? FVector(22, 12, 0) : L->World == EBellyWorld::Cave ? FVector(30, 18, 0) : FVector(160, 90, 0) * (1.f + L->Storm * 3.f);
	const double Wave = tip::waveHeight(EyeAt.X / Cm, EyeAt.Y / Cm, SeaClock, 1.0) * Cm;
	// below zero there is water only where there is a sea
	In.Depth = L->Wet() || L->World == EBellyWorld::Deep ? (float)(Wave - EyeAt.Z) : -1000.f;
	Sea->World = In.World;
	Sky->Step(In, Dt);
	ShowWorld(Dt);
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
	Q.World = In.World;
	Q.Sky = Sky;
	static const bool bStill = FParse::Param(FCommandLine::Get(), TEXT("norush"));          // for tests: without anything that rushes past
	if (Rush > 0.01f && Speed > 3.f && !bStill)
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

	Listen(Dt, Q.bUnder);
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