// What bellies leave behind: lines cut into the ice, a wake of snow, light after a row of good landings. And the rings that say when.
#include "Belly/BellyStage.h"

#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Tip.h"
#include "View/TipAssets.h"
#include "View/TipFx.h"

using Tip::Follow;
using Tip::Smooth;

namespace
{
	constexpr double Cm = 100.0;
	/** Knots of a strip, strips for everybody, and for how many there is room */
	constexpr int32 Knots = 54, Strips = 3, Room = 9;
	/** Seconds until ice has healed, and until light is gone */
	constexpr float CutLong = 3.4f, LightLong = 0.75f;
}

/** The colour of a row of good landings: ice, gold, embers, and something that should see a doctor */
FLinearColor BellyHue(int32 Chain)
{
	if (Chain < 10) return FMath::Lerp(FLinearColor(0.10f, 0.55f, 1.f), FLinearColor(1.f, 0.52f, 0.06f), Smooth((float)Chain, 3.f, 9.f));
	return Chain < 18 ? FMath::Lerp(FLinearColor(1.f, 0.45f, 0.05f), FLinearColor(1.f, 0.12f, 0.04f), (Chain - 10) / 8.f) : FLinearColor(0.72f, 0.12f, 1.f);
}

float BellyEdge(const FVector& V, float Slip) { return FMath::Clamp(FMath::Abs(Slip) * (float)V.Size() / 8.5f, 0.f, 1.f); }

void FBellyTrail::Step(const FVector& P, const FVector& N, const FVector& V, float Cut, float Side, int32 Chain, float Dt)
{
	for (FKnot& K : All) K.T += Dt;
	int32 Old = 0;
	while (Old < All.Num() - 1 && All[Old + 1].T > CutLong) ++Old;
	if (Old) All.RemoveAt(0, Old);
	const double Speed = V.Size();
	// somewhere else
	if (All.Num() && FVector::DistSquared(All.Last().P, P) > FMath::Square(4.0 + Speed * Dt * 3.0)) All.Reset();
	if (Speed > 1.0) Dir = V / Speed;
	FKnot H;
	H.P = P;
	H.N = N;
	H.D = Dir;
	H.Cut = Cut;
	H.Side = Side;
	H.Light = Chain < 3 ? 0.f : 0.45f + 0.55f * FMath::Min(1.f, (Chain - 2) / 9.f);
	H.C = BellyHue(Chain);
	// the last knot comes along until it is far enough from the one before
	const double Gap = FMath::Max(0.55, Speed * CutLong / (Knots - 3));
	const bool bNew = All.Num() < 2 || FVector::DistSquared(All.Last(1).P, P) > Gap * Gap;
	if (bNew)
	{
		if (All.Num() >= Knots) All.RemoveAt(0, All.Num() - Knots + 1);
		H.Long = All.Num() ? All.Last().Long + (float)FVector::Dist(All.Last().P, P) : 0.f;
		All.Add(H);
	}
	else
	{
		H.Long = All.Last(1).Long + (float)FVector::Dist(All.Last(1).P, P);
		All.Last() = H;
	}
}

void ABellyStage::BuildTrails()
{
	const auto Fresh = [&](const TCHAR* Mat, TObjectPtr<UMaterialInstanceDynamic>& M)
	{
		M = UMaterialInstanceDynamic::Create(TipAssets::Mat(Mat), this);
		Mats.Add(M);
		UProceduralMeshComponent* C = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetMobility(EComponentMobility::Movable);
		C->SetupAttachment(RootComponent);
		C->SetCastShadow(false);
		C->RegisterComponent();
		Made.Add(C);
		return C;
	};
	// ---- everything at once: strips of a fixed length, whoever needs less of it leaves the rest in one point
	Trails = Fresh(TEXT("M_Trail"), TrailMat);
	{
		const int32 N = Room * Strips * Knots * 2;
		TArray<int32> I;
		I.Reserve(Room * Strips * (Knots - 1) * 6);
		for (int32 s = 0; s < Room * Strips; ++s) for (int32 k = 0; k + 1 < Knots; ++k) { const int32 A = (s * Knots + k) * 2; for (const int32 X : { A, A + 1, A + 2, A + 1, A + 3, A + 2 }) I.Add(X); }
		TArray<FVector2D> U;
		TArray<FLinearColor> C;
		TV.Init(FVector::ZeroVector, N);
		TN.Init(FVector::UpVector, N);
		U.Init(FVector2D::ZeroVector, N);
		C.Init(FLinearColor::Black, N);
		Trails->CreateMeshSection_LinearColor(0, TV, I, TN, U, U, U, U, C, TArray<FProcMeshTangent>(), false);
		Trails->SetMaterial(0, TrailMat);
	}
	MyTrail.All.Reset();
	// ---- the rings: a sheet of nine metres, the rest is drawn
	Rings = Fresh(TEXT("M_Ring"), RingMat);
	{
		constexpr double R = 4.3;
		const TArray<FVector> V = { FVector(-R, -R, 0) * Cm, FVector(R, -R, 0) * Cm, FVector(R, R, 0) * Cm, FVector(-R, R, 0) * Cm };
		const TArray<FVector2D> U = { FVector2D(-R, -R), FVector2D(R, -R), FVector2D(R, R), FVector2D(-R, R) };
		TArray<FVector> N;
		N.Init(FVector::UpVector, 4);
		TArray<FLinearColor> C;
		C.Init(FLinearColor::White, 4);
		Rings->CreateMeshSection_LinearColor(0, V, { 0, 2, 1, 0, 3, 2 }, N, U, U, U, U, C, TArray<FProcMeshTangent>(), false);
		Rings->SetMaterial(0, RingMat);
		Rings->SetVisibility(false);
	}
}

void ABellyStage::ShowTrails(float Dt)
{
	if (!Trails) return;
	const bool bMe = Mode != EBellyMode::Show && !S.bDead;
	if (bMe) MyTrail.Step(Mine / Cm, S.N, S.V, S.bGround ? 0.22f + 0.78f * BellyEdge(S.V, (float)S.Slip) : 0.f, FMath::Clamp((float)S.Slip * 6.f, -1.f, 1.f), S.Chain, Dt);
	else MyTrail.All.Reset();
	for (FBellyRacer& R : Others)
	{
		if (!R.bShown || R.bGhost || FVector::DistSquared(R.P * Cm, EyeAt) > FMath::Square(26000.0)) { R.Trail.All.Reset(); continue; }
		R.Trail.Step(R.P, R.N, R.V, (R.Flags & 1) ? 0.22f + 0.78f * BellyEdge(R.V, R.Slip) : 0.f, FMath::Clamp(R.Slip * 6.f, -1.f, 1.f), R.bDrives ? R.S.Chain : 0, Dt);
	}
	const int32 N = Room * Strips * Knots * 2;
	TV.SetNumUninitialized(N);
	TN.SetNumUninitialized(N);
	TU0.SetNumUninitialized(N);
	TU1.SetNumUninitialized(N);
	TU2.SetNumUninitialized(N);
	TC.SetNumUninitialized(N);
	const FVector Eye = EyeAt / Cm;
	int32 At = 0;
	const auto Nothing = [&](int32 Many) { const FVector Z = Mine; for (int32 i = 0; i < Many; ++i, ++At) { TV[At] = Z; TN[At] = FVector::UpVector; TU0[At] = TU1[At] = TU2[At] = FVector2D::ZeroVector; TC[At] = FLinearColor::Black; } };
	const auto Strip = [&](const FBellyTrail& T, int32 Kind)
	{
		const int32 Many = T.All.Num();
		bool bAny = false;
		if (Many > 1 && Kind) for (const FBellyTrail::FKnot& K : T.All) bAny |= K.Light > 0.f && K.T < LightLong;
		if (Many < 2 || (Kind && !bAny)) { Nothing(Knots * 2); return; }
		const double Out = Kind == 1 ? -0.47 : 0.47;
		for (int32 k = 0; k < Knots; ++k)
		{
			const FBellyTrail::FKnot& K = T.All[FMath::Min(k, Many - 1)];
			const FVector Right = FVector::CrossProduct(K.N, K.D).GetSafeNormal();
			FVector P, W;
			if (Kind == 0) { P = K.P - K.N * (FBellyState::Radius - 0.015); W = Right * 0.40; }
			else
			{
				// a ribbon that shows its face to whoever looks
				P = K.P + Right * Out - K.N * 0.10;
				W = FVector::CrossProduct(K.D, Eye - P).GetSafeNormal() * (0.045 + 0.055 * K.Light);
			}
			const float Age = FMath::Min(1.f, K.T / (Kind ? LightLong : CutLong));
			for (int32 e = -1; e <= 1; e += 2, ++At)
			{
				TV[At] = (P + W * e) * Cm;
				TN[At] = K.N;
				TU0[At] = FVector2D(e, K.Long);
				TU1[At] = FVector2D(Kind ? 1.0 : 0.0, Age);
				TU2[At] = FVector2D(Kind ? K.Light : K.Cut, K.Side);
				TC[At] = K.C;
			}
		}
	};
	Strip(MyTrail, 0);
	Strip(MyTrail, 1);
	Strip(MyTrail, 2);
	int32 Done = 1;
	for (const FBellyRacer& R : Others)
	{
		if (Done >= Room) break;
		if (R.bGhost) continue;
		for (int32 k = 0; k < Strips; ++k) Strip(R.Trail, k);
		++Done;
	}
	Nothing(N - At);
	Trails->UpdateMeshSection_LinearColor(0, TV, TN, TU0, TU1, TU2, TU0, TC, TArray<FProcMeshTangent>(), false);
}

/** Two rings on the ice: the big one shrinks, and when it has the size of the small one, it is time */
void ABellyStage::ShowRings(const FVector& P, bool bFly, bool bNow)
{
	const bool bSee = (bFly && Fall < 2.4f) || bNow;
	if (Rings->IsVisible() != bSee) Rings->SetVisibility(bSee);
	if (!bSee) return;
	FVector Hit = P - S.N * FBellyState::Radius, N = S.N;
	if (bFly && !(BellySim::Below(*L, P, 9.0, Hit, N) && N.Z > 0.6)) { Hit = P - FVector(0, 0, 1.0); N = FVector::UpVector; }
	Rings->SetWorldLocationAndRotation((Hit + N * 0.05) * Cm, FQuat::FindBetweenNormals(FVector::UpVector, N));
	const bool bTime = bNow || Fall <= BellySim::WindowEarly;
	const float Near = bNow ? 1.f : Smooth(Fall, 0.55f, 0.03f), Gone = bNow ? 1.f - S.Ground / BellySim::WindowLate : 0.30f + 0.70f * Smooth(Fall, 1.1f, 0.25f);
	constexpr float Small = 0.64f;
	RingMat->SetVectorParameterValue("Rings", FLinearColor(bNow ? Small + S.Ground * 5.f : FMath::Min(3.5f, Small + Fall * 3.2f), Small, Near, Gone));
	RingMat->SetVectorParameterValue("Tint", bTime ? FLinearColor(2.4f, 1.30f, 0.16f) : FMath::Lerp(FLinearColor(0.42f, 0.85f, 1.25f), FLinearColor(1.5f, 1.05f, 0.45f), Smooth(Fall, 0.22f, 0.08f)));
}

/** Snow that a belly throws up: a veil when it goes straight, a wall of it when it lies on its edge */
void ABellyStage::Spray(const FVector& P, const FVector& V, const FVector& N, float Slip, uint8 How, float& T, float Dt)
{
	const float Speed = (float)V.Size();
	const double Far2 = FVector::DistSquared(P * Cm, EyeAt);
	if (Speed < 5.f || Far2 > FMath::Square(11000.0)) return;
	const float Edge = BellyEdge(V, Slip), Less = Far2 > FMath::Square(4500.0) ? 0.45f : 1.f;
	T += Dt * Less * (5.f + Speed * (0.34f + Edge * 1.9f) + ((How & 1) ? 34.f : 0.f) + ((How & 2) ? 80.f : 0.f));
	int32 n = FMath::Min((int32)T, 7);
	if (n < 1) return;
	T = FMath::Min(T - n, 1.f);
	const FVector Dir = V / Speed, Right = FVector::CrossProduct(N, Dir), Out = Right * (Slip > 0.f ? 1.0 : -1.0);
	// one looks over one's own back: what flies there must not hide it
	const bool bMine = (How & 4) != 0;
	const float Thin = bMine ? 0.42f : 1.f, Wide = bMine ? 1.75f : 1.f;
	for (; n > 0; --n)
	{
		FTipBit B;
		const bool bEdge = FMath::FRand() < Edge * 1.3f;
		const FVector From = P - N * 0.36 - Dir * (FMath::FRand() * Speed * Dt);
		if ((How & 2) && FMath::FRand() < 0.6f)
		{
			// through the bank of snow: it goes up and over
			const double S1 = bMine ? (FMath::RandBool() ? 1.0 : -1.0) * Speed * FMath::FRandRange(0.10f, 0.24f) : 0.0;
			B.At = (From + FMath::VRand() * 0.25 + Right * FMath::Sign(S1) * 0.4) * Cm;
			B.V = (Dir * (Speed * 0.55) + Right * S1 + N * FMath::FRandRange(2.f, 5.5f) + FMath::VRand() * 1.6) * Cm;
			B.Life = FMath::FRandRange(0.5f, 0.95f); B.S0 = 16.f; B.S1 = FMath::FRandRange(70.f, 130.f); B.A = 0.60f * Thin; B.Drag = 1.5f; B.Fall = 9.f;
		}
		else if (bEdge)
		{
			// a fan of ice from the edge, outwards and back
			const float K = FMath::FRand();
			B.At = (From + Out * 0.36) * Cm;
			B.V = (Dir * (Speed * FMath::FRandRange(0.50f, 0.72f)) + Out * (Speed * FMath::FRandRange(0.12f, 0.30f) * Wide * (0.4f + 0.6f * Edge)) + N * (0.8 + Edge * 5.2 * K)) * Cm;
			B.Life = FMath::FRandRange(0.35f, 0.75f) * (0.7f + 0.5f * Edge); B.S0 = 9.f; B.S1 = FMath::FRandRange(45.f, 100.f) * (0.5f + 0.5f * Edge); B.A = (0.26f + 0.34f * Edge) * (bMine ? 0.62f : 1.f); B.Drag = 1.7f; B.Fall = 10.f;
		}
		else
		{
			// what always hangs behind somebody fast
			B.At = (From - Dir * 0.35 + FMath::VRand() * 0.14) * Cm;
			B.V = (Dir * (Speed * 0.40) + Right * FMath::FRandRange(-0.9f, 0.9f) + N * FMath::FRandRange(0.3f, 1.3f)) * Cm;
			B.Life = FMath::FRandRange(0.35f, 0.8f); B.S0 = 9.f; B.S1 = 34.f + FMath::Min(Speed, 70.f) * 0.7f; B.A = 0.13f + 0.0022f * FMath::Min(Speed, 70.f); B.Drag = 2.2f;
		}
		B.Spin = FMath::FRandRange(-1.6f, 1.6f);
		Fx->Emit(B);
	}
	// grains that shine
	if (Edge > 0.25f && FMath::FRand() < Dt * 60.f * Edge * Less)
	{
		FTipBit B;
		B.Kind = ETipBit::Flake;
		B.At = (P - N * 0.32 + Out * 0.38) * Cm;
		B.V = (Dir * (Speed * FMath::FRandRange(0.45f, 0.8f)) + Out * (Speed * FMath::FRandRange(0.10f, 0.34f)) + N * FMath::FRandRange(1.5f, 6.f)) * Cm;
		B.Life = FMath::FRandRange(0.4f, 0.9f); B.S0 = FMath::FRandRange(2.5f, 5.f); B.S1 = 2.f; B.A = 0.95f; B.Drag = 0.7f; B.Fall = 12.f; B.Pull = 0.018f; B.C = FLinearColor(1.5f, 1.55f, 1.6f);
		Fx->Emit(B);
	}
	if (Edge > 0.45f && FMath::FRand() < 0.22f * Less) Fx->Chips((P - N * 0.34 + Out * 0.3) * Cm, 1, 2.5f + Edge * 3.f, 0.035f, 0);
	if (How & 1) Fx->Sparks((P - N * 0.1) * Cm + V * 0.6, 2, FLinearColor(1.f, 0.72f, 0.35f), 3.5f, 0.05f, 0.35f);
}

void ABellyStage::Drifting(const FVector& P, const FVector& V, const FVector& N, float Slip, float Long, float& T, float Dt, float K)
{
	const float Speed = (float)V.Size();
	const double Far2 = FVector::DistSquared(P * Cm, EyeAt);
	if (Speed < 5.f || Far2 > FMath::Square(9000.0)) return;
	// the edge of a belly winds itself up: blue, gold, and pink when there is no more to come
	const float W = FMath::Clamp((Long - BellySim::SwishFrom) / (BellySim::SwishFull - BellySim::SwishFrom), 0.f, 1.f), On = Smooth(Long, 0.f, 0.18f) * K;
	const bool bFull = W >= 1.f;
	const FLinearColor C = bFull ? FLinearColor(1.f, 0.16f, 0.62f) : W > 0.5f ? FLinearColor(1.f, 0.50f, 0.05f) : FLinearColor(0.16f, 0.62f, 1.f);
	const FVector Dir = V / Speed, Right = FVector::CrossProduct(N, Dir), Out = Right * (Slip > 0.f ? 1.0 : -1.0), At = P - N * 0.35 + Out * 0.40;
	T += Dt * On * (Far2 > FMath::Square(4000.0) ? 45.f : 150.f + 70.f * W);
	int32 n = FMath::Min((int32)T, 8);
	T = FMath::Min(T - n, 1.f);
	for (; n > 0; --n)
	{
		const FVector From = At - Dir * (FMath::FRand() * Speed * Dt);
		FTipBit B;
		if (FMath::FRand() < 0.42f)
		{
			// like skates that stop: a wall of snow, away from the corner and never in front of the eyes
			const float H = FMath::FRand();
			B.At = (From + FMath::VRand() * 0.10) * Cm;
			B.V = (Dir * (Speed * FMath::FRandRange(0.62f, 0.80f)) + Out * FMath::FRandRange(5.f, 12.f) + N * (1.2 + 5.5 * H)) * Cm;
			B.Life = FMath::FRandRange(0.28f, 0.58f); B.S0 = 10.f; B.S1 = FMath::FRandRange(42.f, 95.f); B.A = 0.55f * On; B.Drag = 1.6f; B.Fall = 11.f; B.Spin = FMath::FRandRange(-2.f, 2.f);
			B.C = FMath::Lerp(FLinearColor::White, C * 1.5f, 0.10f + 0.22f * W);
		}
		else
		{
			B.Kind = ETipBit::Glow;
			B.At = (From + FMath::VRand() * 0.10) * Cm;
			B.V = (Dir * (Speed * FMath::FRandRange(0.55f, 0.86f)) + Out * FMath::FRandRange(1.5f, 8.f) + N * FMath::FRandRange(1.f, 6.f)) * Cm;
			B.Life = FMath::FRandRange(0.24f, 0.60f); B.S0 = FMath::FRandRange(5.f, 10.f) * (1.f + 0.7f * W); B.S1 = 1.f; B.A = On; B.Pull = 0.030f; B.Fall = 11.f;
			B.C = C * (3.2f + 2.4f * W);
		}
		Fx->Emit(B);
	}
	// the ice below glows with it
	const float Beat1 = bFull ? 0.8f + 0.2f * FMath::Sin(Long * 40.f) : 1.f;
	Fx->Light(At * Cm + N * 25.0, 4.2f, C * ((0.35f + 1.1f * W) * On * Beat1));
	Fx->Dot(At * Cm, (46.f + 60.f * W) * Beat1, C * ((0.35f + 0.75f * W) * On));
}
