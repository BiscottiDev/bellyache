// What makes a night a night, and what one sees from far away: lamps on masts and the light they throw, a wheel, a castle, houses, balloons.
#include "Belly/BellyMesh.h"

#include "Async/ParallelFor.h"

namespace
{
	using FMore = FBellyGeo::FMore;

	double Dice(int32 Seed, int32 i) { const double S = FMath::Sin(Seed * 78.233 + i * 12.9898) * 43758.5453; return S - FMath::FloorToDouble(S); }
	FVector Flat(const FVector& V) { return FVector(V.X, V.Y, 0.0).GetSafeNormal(1e-9, FVector::ForwardVector); }

	FMore Painted(const FLinearColor& C, float Number = 0.f)
	{
		FMore M;
		M.B = FVector2D(C.R, C.G);
		M.D = FVector2D(C.B, 0);
		M.E = FVector2D(Number, 0);
		return M;
	}

	/** Four corners in a plane, facing away from Inside */
	void Plate(FBellyGeo& G, const FVector& A, const FVector& B, const FVector& D, const FVector& E, const FVector& Inside, EBellyLook Look, const FLinearColor& C, float Number = 0.f)
	{
		FVector F = FVector::CrossProduct(B - A, D - A).GetSafeNormal();
		if (F.IsNearlyZero()) F = FVector::CrossProduct(D - A, E - A).GetSafeNormal();
		if (FVector::DotProduct(F, (A + B + D + E) * 0.25 - Inside) < 0.0) F = -F;
		FMore M = Painted(C, Number);
		const double W = FVector::Dist(A, B), H = FVector::Dist(B, D);
		M.A = FVector2D(0, 0);
		const int32 a = G.Add(A, F, Look, M);
		M.A = FVector2D(W, 0);
		const int32 b = G.Add(B, F, Look, M);
		M.A = FVector2D(W, H);
		const int32 d = G.Add(D, F, Look, M);
		M.A = FVector2D(0, H);
		G.Quad(a, b, d, G.Add(E, F, Look, M));
	}

	/** Round, from R0 at the foot to R1 at the top. R1 = 0: a pointed roof */
	void Tower(FBellyGeo& G, const FVector& At, double R0, double R1, double High, EBellyLook Look, const FLinearColor& C, bool bTop = true, int32 Sides = 18)
	{
		FMore M = Painted(C);
		const int32 First = G.V.Num();
		for (int32 i = 0; i <= Sides; ++i)
		{
			const double A = UE_DOUBLE_TWO_PI * i / Sides;
			const FVector D(FMath::Cos(A), FMath::Sin(A), 0.0), N = (D * High + FVector(0, 0, R0 - R1)).GetSafeNormal();
			M.A = FVector2D(A * R0, 0);
			G.Add(At + D * R0, N, Look, M);
			M.A = FVector2D(A * R0, High);
			G.Add(At + D * R1 + FVector(0, 0, High), N, Look, M);
		}
		for (int32 i = 0; i < Sides; ++i) { const int32 k = First + i * 2; G.Quad(k, k + 2, k + 3, k + 1); }
		if (!bTop || R1 < 0.05) return;
		const int32 Mid = G.Add(At + FVector(0, 0, High), FVector::UpVector, EBellyLook::Snow);
		for (int32 i = 0; i <= Sides; ++i) { const double A = UE_DOUBLE_TWO_PI * i / Sides; G.Add(At + FVector(FMath::Cos(A) * R1, FMath::Sin(A) * R1, High), FVector::UpVector, EBellyLook::Snow); }
		for (int32 i = 0; i < Sides; ++i) G.Tri(Mid, Mid + 1 + i, Mid + 2 + i);
	}

	/** Teeth on top of a wall, all around */
	void Crown(FBellyGeo& G, const FVector& At, double R, int32 Many, const FLinearColor& C)
	{
		for (int32 i = 0; i < Many; ++i)
		{
			const double A = UE_DOUBLE_TWO_PI * (i + 0.5) / Many;
			const FQuat Q(FVector::UpVector, A);
			G.Box(At + Q.RotateVector(FVector(R, 0, 0.45)), Q, FVector(0.28, UE_DOUBLE_PI * R / Many * 0.56, 0.62), EBellyLook::Paint, C);
			G.Box(At + Q.RotateVector(FVector(R, 0, 1.10)), Q, FVector(0.32, UE_DOUBLE_PI * R / Many * 0.60, 0.07), EBellyLook::Snow);
		}
	}

	/** A roof with snow on it and two gables. Along X; At: the middle, where the walls end */
	void Roof(FBellyGeo& G, const FVector& At, const FQuat& Q, double HalfX, double HalfY, double High, const FLinearColor& Wall)
	{
		const auto P = [&](double X, double Y, double Z) { return At + Q.RotateVector(FVector(X, Y, Z)); };
		const double Over = 0.45, Y1 = HalfY + Over, Z1 = -High * Over / HalfY, X1 = HalfX + Over;
		for (const double S : { -1.0, 1.0 })
		{
			Plate(G, P(-X1, S * Y1, Z1 + 0.30), P(X1, S * Y1, Z1 + 0.30), P(X1, 0, High + 0.34), P(-X1, 0, High + 0.34), P(0, 0, -20), EBellyLook::Snow, FLinearColor::White);
			Plate(G, P(-X1, S * Y1, Z1), P(X1, S * Y1, Z1), P(X1, S * Y1, Z1 + 0.30), P(-X1, S * Y1, Z1 + 0.30), P(0, 0, 0), EBellyLook::Snow, FLinearColor::White);
			Plate(G, P(-X1, S * Y1, Z1), P(X1, S * Y1, Z1), P(X1, 0, High), P(-X1, 0, High), P(0, 0, 40), EBellyLook::Paint, FLinearColor(0.10f, 0.06f, 0.04f));
			Plate(G, P(S * HalfX, -HalfY, 0), P(S * HalfX, HalfY, 0), P(S * HalfX, 0, High), P(S * HalfX, 0, High), P(0, 0, 0), EBellyLook::Paint, Wall);
			for (const double T : { -1.0, 1.0 }) Plate(G, P(S * X1, T * Y1, Z1), P(S * X1, T * Y1, Z1 + 0.30), P(S * X1, 0, High + 0.34), P(S * X1, 0, High), P(0, 0, 0), EBellyLook::Snow, FLinearColor::White);
		}
	}

	/** A window with a frame. Out: which way it looks */
	void Window(FBellyGeo& G, FBellyGeo& Lamp, const FVector& At, const FVector& Out, double W, double H, int32 Seed)
	{
		const FQuat Q = FRotationMatrix::MakeFromXZ(Out, FVector::UpVector).ToQuat();
		G.Box(At, Q, FVector(0.05, W * 0.5 + 0.10, H * 0.5 + 0.10), EBellyLook::Paint, FLinearColor(0.55f, 0.52f, 0.48f));
		// nobody goes to bed at the same time
		Lamp.Box(At + Out * 0.03, Q, FVector(0.05, W * 0.5, H * 0.5), EBellyLook::Lamp, FLinearColor(1.f, 0.56f + 0.12f * (float)Dice(Seed, 3), 0.20f), 4.f + (float)FMath::FloorToDouble(Dice(Seed, 7) * 12.0));
	}
}

// ------------------------------------------------------------------------------------------------ lamps on masts

void BellyMesh::Masts(const FBellyLevel& L, TArray<FBellyMast>& Out)
{
	Out.Reset();
	const int32 N = FMath::RoundToInt32(L.Lap / 46.0);
	for (int32 i = 0; i < N; ++i)
	{
		for (int32 Try = 0; Try < 6; ++Try)
		{
			const double Way = L.Lap * (i + 0.5) / N + (Try / 2) * 7.0, Side = ((i + Try) & 1) ? 1.0 : -1.0;
			const FBellySpot S = BellySim::OnWay(L, Way);
			if (!S || S.bGap) continue;
			bool bFree = true;
			for (const double W : L.Checks) if (FMath::Abs(FMath::Fmod(Way - W + L.Lap * 1.5, L.Lap) - L.Lap * 0.5) < 5.0) bFree = false;
			const FVector R = Flat(S.R) * Side, Edge = S.C + S.R * (Side * S.Half);
			FBellyMast M;
			M.Way = Way;
			M.Side = Side;
			M.Foot = FVector(Edge.X + R.X * 1.9, Edge.Y + R.Y * 1.9, Edge.Z - 1.2);
			M.Head = Edge - R * 0.4 + FVector(0, 0, 8.8);
			M.Aim = S.C + S.R * (Side * S.Half * 0.10);
			for (const FBellyLevel::FStand& T : L.Stands) if (FVector::Dist2D(T.At, M.Foot) < T.Long * 0.5 + 3.0) bFree = false;
			// is there more track where it would stand, or above the lamp?
			for (int32 r = 0; r < L.Ribbons.Num() && bFree; ++r)
			{
				const FBellyRibbon& B = L.Ribbons[r];
				for (int32 k = 0; k < B.Points.Num(); ++k)
				{
					const FBellyRibbon::FPoint& Q = B.Points[k];
					if (r == 0) { const int32 D = FMath::Abs(k - S.Piece); if (FMath::Min(D, B.Points.Num() - D) < 16) continue; }
					const double Far = FMath::Min(FVector::Dist2D(Q.P, M.Foot), FVector::Dist2D(Q.P, M.Head)) - Q.Half;
					if (Far < 1.6 && Q.P.Z > M.Foot.Z - 14.0) { bFree = false; break; }
				}
			}
			if (!bFree) continue;
			Out.Add(M);
			break;
		}
	}
}

void BellyMesh::Mast(const FBellyMast& M, int32 i, FBellyGeo& Steel, FBellyGeo& Lamp, FBellyGeo& Halo, FBellyGeo& Beam)
{
	const FVector Up = FVector::UpVector, In = Flat(M.Aim - M.Foot), Top(M.Foot.X, M.Foot.Y, M.Head.Z + 0.35), To = (M.Aim - M.Head).GetSafeNormal();
	const FLinearColor Dark(0.16f, 0.19f, 0.24f), Warm(1.f, 0.74f, 0.42f);
	const FQuat Q = FRotationMatrix::MakeFromXZ(In, Up).ToQuat();
	const double High = Top.Z - M.Foot.Z + 3.0;
	Tower(Steel, Top - Up * High, 0.17, 0.09, High, EBellyLook::Steel, Dark, false, 8);
	const FVector Arm = M.Head + Up * 0.22;
	Steel.Box((Top + Arm) * 0.5, FRotationMatrix::MakeFromXZ((Arm - Top).GetSafeNormal(), Up).ToQuat(), FVector(FVector::Dist(Top, Arm) * 0.5, 0.055, 0.055), EBellyLook::Steel, Dark);
	const FQuat Tilt = FRotationMatrix::MakeFromZX(-To, In).ToQuat();
	Steel.Box(M.Head, Tilt, FVector(0.24, 0.52, 0.13), EBellyLook::Steel, Dark);
	Steel.Box(M.Head - To * 0.19, Tilt, FVector(0.22, 0.50, 0.05), EBellyLook::Snow);
	Lamp.Box(M.Head + To * 0.14, Tilt, FVector(0.19, 0.47, 0.03), EBellyLook::Lamp, Warm * 1.6f, 6.f + (float)(i % 5));
	// ---- light that one can see. Halo: a sheet of paper that always faces you, size in U1
	{
		FMore H;
		H.B = FVector2D(3.4, 0.0);
		H.E = FVector2D(6.0 + i % 5, 0.0);
		int32 Id[4];
		const FVector2D Corner[4] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
		for (int32 k = 0; k < 4; ++k) { H.A = Corner[k]; Id[k] = Halo.Add(M.Head + To * 0.2, Up, EBellyLook::Lamp, H); Halo.C.Last() = FLinearColor(Warm.R, Warm.G, Warm.B, 1.f); }
		Halo.I.Append({ Id[0], Id[1], Id[2], Id[0], Id[2], Id[3] });
	}
	{
		constexpr int32 Sides = 20;
		const double Long = FMath::Min(9.6, FVector::Dist(M.Head, M.Aim) * 0.98), R0 = 0.35, R1 = 5.4;
		const FVector X = Tilt.GetAxisX(), Y = Tilt.GetAxisY();
		const int32 First = Beam.V.Num();
		for (int32 k = 0; k <= Sides; ++k) for (int32 e = 0; e < 2; ++e)
		{
			const double A = UE_DOUBLE_TWO_PI * k / Sides;
			const FVector D = X * FMath::Cos(A) + Y * FMath::Sin(A);
			FMore H;
			H.A = FVector2D((double)k / Sides, e);
			H.B = FVector2D(0.0, 1.0);
			H.E = FVector2D(6.0 + i % 5, 0.0);
			Beam.Add(M.Head + To * (0.2 + e * Long) + D * (e ? R1 : R0), (D * Long - To * (R1 - R0)).GetSafeNormal(), EBellyLook::Lamp, H);
			Beam.C.Last() = FLinearColor(Warm.R, Warm.G, Warm.B, 1.f);
		}
		for (int32 k = 0; k < Sides; ++k) { const int32 a = First + k * 2; Beam.Quad(a, a + 1, a + 3, a + 2); }
	}
}

void BellyMesh::Shine(const TArray<FBellyMast>& Masts, FBellyGeo& G)
{
	if (!Masts.Num() || G.Empty()) return;
	// only those that can be seen from here
	FBox All(ForceInit);
	for (const FVector& P : G.V) All += P * 0.01;
	TArray<const FBellyMast*, TInlineAllocator<16>> Near;
	for (const FBellyMast& M : Masts) if (All.ComputeSquaredDistanceToPoint(M.Head) < FMath::Square(34.0)) Near.Add(&M);
	if (!Near.Num()) return;
	for (int32 i = 0; i < G.V.Num(); ++i)
	{
		const FVector P = G.V[i] * 0.01;
		double Sum = 0.0;
		for (const FBellyMast* M : Near)
		{
			const FVector D = M->Head - P;
			const double Far2 = D.SizeSquared();
			if (Far2 > 34.0 * 34.0) continue;
			const FVector To = D / FMath::Sqrt(Far2), Axis = (M->Head - M->Aim).GetSafeNormal();
			const double Cone = FMath::Clamp((FVector::DotProduct(To, Axis) - 0.34) / 0.48, 0.0, 1.0);
			Sum += FMath::Max(0.0, FVector::DotProduct(To, G.N[i])) * Cone * Cone * (3.0 - 2.0 * Cone) * 78.0 / FMath::Max(Far2, 20.0) * FMath::Square(1.0 - Far2 / (34.0 * 34.0));
		}
		G.C[i].A = (float)FMath::Min(1.0, FMath::Max((double)G.C[i].A, Sum));
	}
}

// ------------------------------------------------------------------------------------------------ what one sees from far away

void BellyMesh::Wheel(double R, FBellyGeo& G, FBellyGeo& Frame)
{
	const FLinearColor White(0.62f, 0.66f, 0.72f), Hues[4] = { FLinearColor(1.f, 0.10f, 0.05f), FLinearColor(1.f, 0.62f, 0.06f), FLinearColor(0.08f, 0.45f, 1.f), FLinearColor(0.95f, 0.10f, 0.75f) };
	constexpr int32 Arms = 16;
	for (const double X : { -1.5, 1.5 })
	{
		for (const double Q : { 1.0, 0.86, 0.40 }) { FBellyGeo Rim; Rim.Ring(R * Q, Q > 0.9 ? 0.17 : 0.10, EBellyLook::Paint, White, Q > 0.5 ? 72 : 40); Rim.Move(FQuat::Identity, FVector(X, 0, 0)); G.Append(Rim); }
		for (int32 i = 0; i < Arms; ++i)
		{
			const FQuat Q(FVector::ForwardVector, UE_DOUBLE_TWO_PI * i / Arms);
			G.Box(FVector(X, 0, 0) + Q.RotateVector(FVector(0, 0, R * 0.5)), Q, FVector(0.09, 0.09, R * 0.5), EBellyLook::Paint, White);
			// bulbs: the light runs outwards
			for (int32 k = 2; k < 13; ++k) G.Box(FVector(X * 1.10, 0, 0) + Q.RotateVector(FVector(0, 0, R * k / 13.5)), Q, FVector(0.09, 0.20, 0.20), EBellyLook::Fair, Hues[i & 3], (float)(k + (i % 4) * 2));
		}
		for (int32 i = 0; i < 96; ++i)
		{
			const FQuat Q(FVector::ForwardVector, UE_DOUBLE_TWO_PI * i / 96);
			G.Box(FVector(X * 1.13, 0, 0) + Q.RotateVector(FVector(0, 0, R)), Q, FVector(0.10, 0.22, 0.22), EBellyLook::Fair, Hues[(i / 6) & 3], (float)(i % 24));
		}
	}
	G.Box(FVector::ZeroVector, FQuat::Identity, FVector(2.3, 1.2, 1.2), EBellyLook::Paint, Hues[0]);
	for (const double X : { -3.0, 3.0 })
	{
		for (const double Y : { -1.0, 1.0 })
		{
			const FVector A(X, 0, 0), B(X * 1.5, Y * R * 0.52, -R - 4.5), D = (B - A).GetSafeNormal();
			Frame.Box((A + B) * 0.5, FRotationMatrix::MakeFromXZ(D, FVector::ForwardVector).ToQuat(), FVector(FVector::Dist(A, B) * 0.5, 0.32, 0.32), EBellyLook::Paint, FLinearColor(0.08f, 0.16f, 0.40f));
		}
		Frame.Box(FVector(X, 0, 0), FQuat(FVector::ForwardVector, UE_PI / 4), FVector(0.4, 1.3, 1.3), EBellyLook::Fair, Hues[1], 3.f);
	}
	Frame.Box(FVector(0, 0, -R - 2.4), FQuat::Identity, FVector(3.2, 7.0, 0.35), EBellyLook::Paint, FLinearColor(0.50f, 0.05f, 0.05f));
	Frame.Box(FVector(0, 0, -R - 2.02), FQuat::Identity, FVector(3.1, 6.9, 0.05), EBellyLook::Snow);
}

void BellyMesh::Cabin(int32 i, FBellyGeo& G)
{
	const FLinearColor Hues[4] = { FLinearColor(0.75f, 0.06f, 0.04f), FLinearColor(0.90f, 0.46f, 0.03f), FLinearColor(0.04f, 0.26f, 0.72f), FLinearColor(0.06f, 0.48f, 0.22f) };
	const FLinearColor& C = Hues[i & 3];
	G.Box(FVector(0, 0, -1.75), FQuat::Identity, FVector(1.05, 1.05, 0.55), EBellyLook::Paint, C);
	for (const double X : { -0.95, 0.95 }) for (const double Y : { -0.95, 0.95 }) G.Box(FVector(X, Y, -0.85), FQuat::Identity, FVector(0.05, 0.05, 0.55), EBellyLook::Paint, FLinearColor(0.7f, 0.7f, 0.7f));
	G.Box(FVector(0, 0, -0.28), FQuat::Identity, FVector(1.15, 1.15, 0.10), EBellyLook::Paint, C);
	G.Box(FVector(0, 0, -0.14), FQuat::Identity, FVector(1.10, 1.10, 0.06), EBellyLook::Snow);
	G.Box(FVector(0, 0, -0.42), FQuat::Identity, FVector(0.30, 0.30, 0.05), EBellyLook::Fair, FLinearColor(1.f, 0.70f, 0.30f), 0.f);
}

void BellyMesh::Castle(FBellyGeo& G, FBellyGeo& Lamp)
{
	const FLinearColor Stone(0.30f, 0.29f, 0.29f), Light(0.40f, 0.385f, 0.37f), Slate(0.10f, 0.12f, 0.17f);
	constexpr int32 Corners = 6;
	constexpr double Wide = 19.0, Tall = 7.5;
	FVector P[Corners];
	for (int32 i = 0; i < Corners; ++i) { const double A = UE_DOUBLE_TWO_PI * (i + 0.5) / Corners; P[i] = FVector(FMath::Cos(A) * Wide, FMath::Sin(A) * Wide * 0.86, 0.0); }
	for (int32 i = 0; i < Corners; ++i)
	{
		// ---- a wall, and a tower at its end
		const FVector A = P[i], B = P[(i + 1) % Corners], D = (B - A).GetSafeNormal(), Mid = (A + B) * 0.5, Out = Mid.GetSafeNormal();
		const FQuat Q = FRotationMatrix::MakeFromXZ(D, FVector::UpVector).ToQuat();
		const double Long = FVector::Dist(A, B) * 0.5;
		G.Box(Mid + FVector(0, 0, Tall * 0.5 - 6.0), Q, FVector(Long, 0.8, Tall * 0.5 + 6.0), EBellyLook::Paint, Stone);
		G.Box(Mid + FVector(0, 0, Tall + 0.04), Q, FVector(Long, 0.75, 0.06), EBellyLook::Snow);
		for (double X = -Long + 1.2; X < Long - 1.0; X += 1.75)
		{
			G.Box(Mid + D * X + Out * 0.55 + FVector(0, 0, Tall + 0.55), Q, FVector(0.50, 0.24, 0.55), EBellyLook::Paint, Light);
			G.Box(Mid + D * X + Out * 0.55 + FVector(0, 0, Tall + 1.14), Q, FVector(0.54, 0.28, 0.07), EBellyLook::Snow);
		}
		for (int32 k = -1; k <= 1; ++k) Window(G, Lamp, Mid + D * (k * Long * 0.5) + Out * 0.82 + FVector(0, 0, 4.4), Out, 0.55, 1.3, i * 10 + k);
		const double High = i % 2 ? 11.5 : 14.0;
		Tower(G, A - FVector(0, 0, 12), 2.9, 2.6, High + 12.0, EBellyLook::Paint, Stone);
		if (i % 2) Crown(G, A + FVector(0, 0, High), 2.55, 9, Light);
		else
		{
			Tower(G, A + FVector(0, 0, High), 3.2, 0.0, 5.6, EBellyLook::Paint, Slate);
			Tower(G, A + FVector(0, 0, High + 1.6), 2.42, 0.0, 4.15, EBellyLook::Snow, Slate);
		}
		for (int32 k = 0; k < 3; ++k) { const FVector W = FQuat(FVector::UpVector, (k - 1) * 0.9).RotateVector(A.GetSafeNormal()); Window(G, Lamp, A + W * 2.72 + FVector(0, 0, High - 2.6 - k * 1.1), W, 0.5, 1.1, i * 17 + k + 60); }
	}
	// ---- the gate, on the side of the track
	const FVector Front = (P[0] + P[Corners - 1]) * 0.5;
	for (const double Y : { -2.9, 2.9 }) { Tower(G, Front + FVector(0.6, Y, -10), 1.7, 1.6, 20.5, EBellyLook::Paint, Light); Crown(G, Front + FVector(0.6, Y, 10.5), 1.55, 7, Light); }
	Lamp.Box(Front + FVector(1.0, 0, 1.6), FQuat::Identity, FVector(0.08, 1.35, 2.2), EBellyLook::Lamp, FLinearColor(1.f, 0.50f, 0.16f), 5.f);
	// ---- the keep: a tower one can see from half the lap
	const FVector Keep(-5.0, -2.0, 0.0);
	Tower(G, Keep - FVector(0, 0, 8), 5.6, 5.1, 32.0, EBellyLook::Paint, Stone, true, 24);
	Tower(G, Keep + FVector(0, 0, 23.2), 5.7, 5.7, 1.1, EBellyLook::Paint, Light, true, 24);
	Crown(G, Keep + FVector(0, 0, 24.3), 5.45, 14, Light);
	Tower(G, Keep + FVector(0, 0, 24.0), 1.9, 1.8, 5.5, EBellyLook::Paint, Light);
	Tower(G, Keep + FVector(0, 0, 29.5), 2.2, 0.0, 4.6, EBellyLook::Paint, Slate);
	G.Box(Keep + FVector(0, 0, 36.2), FQuat::Identity, FVector(0.05, 0.05, 2.4), EBellyLook::Paint, FLinearColor(0.7f, 0.7f, 0.7f));
	G.Box(Keep + FVector(0, 1.25, 37.7), FQuat::Identity, FVector(0.03, 1.2, 0.75), EBellyLook::Paint, FLinearColor(0.75f, 0.06f, 0.04f));
	for (int32 i = 0; i < 18; ++i)
	{
		const double A = i * 2.4, Z = 5.0 + i * 0.98;
		const FVector W(FMath::Cos(A), FMath::Sin(A), 0.0);
		Window(G, Lamp, Keep + W * (5.62 - 0.0156 * (Z + 8.0)) + FVector(0, 0, Z), W, 0.6, 1.25, i + 200);
	}
	// ---- where they eat
	const FQuat Turned(FVector::UpVector, 1.05);
	const FVector Hall(5.0, 6.0, 0.0);
	G.Box(Hall + FVector(0, 0, 2.0), Turned, FVector(7.2, 3.6, 7.0), EBellyLook::Paint, Light);
	Roof(G, Hall + FVector(0, 0, 9.0), Turned, 7.2, 3.6, 4.6, Light);
	for (int32 i = 0; i < 6; ++i) for (const double S : { -1.0, 1.0 }) for (const double Z : { 3.2, 6.6 }) Window(G, Lamp, Hall + Turned.RotateVector(FVector((i - 2.5) * 2.2, S * 3.62, Z)), Turned.RotateVector(FVector(0, S, 0)), 0.8, 1.5, i * 4 + (int32)Z + 300);
	// ---- somebody has pointed lamps at it, from below
	for (int32 i = 0; i < G.V.Num(); ++i) { const double Z = G.V[i].Z * 0.01; G.C[i].A = (float)FMath::Clamp((0.22 + 0.85 * FMath::Exp(-FMath::Max(0.0, Z) / 11.0)) * (0.55 + 0.45 * (1.0 - FMath::Max(0.0, G.N[i].Z))), 0.0, 1.0); }
}

void BellyMesh::House(double Size, bool bChurch, int32 Seed, FBellyGeo& G, FBellyGeo& Lamp)
{
	static const FLinearColor Walls[6] = { FLinearColor(0.42f, 0.07f, 0.05f), FLinearColor(0.50f, 0.34f, 0.12f), FLinearColor(0.10f, 0.22f, 0.34f), FLinearColor(0.44f, 0.42f, 0.38f), FLinearColor(0.16f, 0.30f, 0.20f), FLinearColor(0.30f, 0.17f, 0.09f) };
	const FLinearColor Wall = bChurch ? FLinearColor(0.62f, 0.60f, 0.56f) : Walls[(int32)(Dice(Seed, 1) * 5.99)];
	const double X = Size * 0.62, Y = Size * (bChurch ? 0.42 : 0.46), H = Size * (bChurch ? 0.95 : 0.52 + 0.12 * Dice(Seed, 2));
	const FQuat Q = FQuat::Identity;
	G.Box(FVector(0, 0, H * 0.5 - 2.0), Q, FVector(X, Y, H * 0.5 + 2.0), EBellyLook::Paint, Wall);
	Roof(G, FVector(0, 0, H), Q, X, Y, Y * (bChurch ? 1.5 : 0.95), Wall);
	const int32 Many = bChurch ? 4 : 3;
	for (int32 i = 0; i < Many; ++i) for (const double S : { -1.0, 1.0 })
		if (bChurch || Dice(Seed + 5, i * 2 + (S > 0.0 ? 1 : 0)) < 0.85) Window(G, Lamp, FVector((i - (Many - 1) * 0.5) * X * 1.5 / Many, S * (Y + 0.02), H * 0.52), FVector(0, S, 0), bChurch ? 0.7 : 0.85, bChurch ? 2.6 : 0.95, Seed * 31 + i * 2 + (S > 0.0 ? 1 : 0));
	for (const double S : { -1.0, 1.0 }) Window(G, Lamp, FVector(S * (X + 0.02), 0, H * 1.10), FVector(S, 0, 0), 0.7, 0.8, Seed * 31 + 90 + (S > 0.0 ? 1 : 0));
	if (bChurch)
	{
		const FVector T(X + Size * 0.16, 0, 0);
		const double W = Size * 0.22, High = Size * 2.1;
		G.Box(T + FVector(0, 0, High * 0.5 - 2.0), Q, FVector(W, W, High * 0.5 + 2.0), EBellyLook::Paint, Wall);
		Tower(G, T + FVector(0, 0, High), W * 1.5, 0.0, Size * 1.15, EBellyLook::Paint, FLinearColor(0.10f, 0.20f, 0.20f), false, 4);
		for (const FVector& O : { FVector(1, 0, 0), FVector(0, 1, 0), FVector(0, -1, 0), FVector(-1, 0, 0) }) Window(G, Lamp, T + O * (W + 0.02) + FVector(0, 0, High - 1.5), O, 0.9, 1.6, Seed + 400 + (int32)(O.X * 3 + O.Y * 7));
	}
	else
	{
		const FVector C(X * 0.45, Y * 0.45, H + Y * 0.8);
		G.Box(C, Q, FVector(0.34, 0.34, 1.1), EBellyLook::Paint, FLinearColor(0.24f, 0.12f, 0.09f));
		G.Box(C + FVector(0, 0, 1.15), Q, FVector(0.38, 0.38, 0.07), EBellyLook::Snow);
		G.Box(FVector(X + 0.04, Y * 0.35, 1.0), Q, FVector(0.05, 0.5, 1.0), EBellyLook::Paint, FLinearColor(0.12f, 0.07f, 0.05f));
	}
	// the lamp in the street
	for (int32 i = 0; i < G.V.Num(); ++i) G.C[i].A = FMath::Max(G.C[i].A, (float)(0.42 * FMath::Exp(-FMath::Max(0.0, G.V[i].Z * 0.01) / (Size * 0.6)) * FMath::Max(0.25, G.N[i].X)));
}

void BellyMesh::Balloon(double R, int32 Seed, FBellyGeo& G)
{
	static const FLinearColor Sets[6][3] = {
		{ FLinearColor(0.80f, 0.05f, 0.03f), FLinearColor(0.90f, 0.88f, 0.84f), FLinearColor(0.95f, 0.45f, 0.02f) }, { FLinearColor(0.02f, 0.20f, 0.70f), FLinearColor(0.95f, 0.70f, 0.05f), FLinearColor(0.90f, 0.88f, 0.84f) },
		{ FLinearColor(0.50f, 0.04f, 0.50f), FLinearColor(0.95f, 0.30f, 0.30f), FLinearColor(0.95f, 0.75f, 0.10f) }, { FLinearColor(0.02f, 0.42f, 0.28f), FLinearColor(0.90f, 0.88f, 0.84f), FLinearColor(0.02f, 0.22f, 0.45f) },
		{ FLinearColor(0.95f, 0.42f, 0.02f), FLinearColor(0.10f, 0.12f, 0.20f), FLinearColor(0.95f, 0.80f, 0.20f) }, { FLinearColor(0.85f, 0.10f, 0.35f), FLinearColor(0.10f, 0.55f, 0.80f), FLinearColor(0.92f, 0.90f, 0.86f) } };
	const FLinearColor* Set = Sets[(int32)(Dice(Seed, 1) * 5.99)];
	const int32 Style = (int32)(Dice(Seed, 2) * 2.99);
	constexpr int32 Gores = 16, Rows = 18;
	const auto Out = [&](double T, double& Wide, double& Z)
	{
		// a drop that stands on its tip
		const double A = T * UE_DOUBLE_PI * 0.94;
		Z = -FMath::Cos(A) * (T < 0.5 ? 1.24 : 1.0);
		Wide = FMath::Sin(A) * (T < 0.5 ? FMath::Lerp(0.86, 1.0, T * 2.0) : 1.0) + (1.0 - T) * 0.10;
	};
	for (int32 g = 0; g < Gores; ++g)
	{
		int32 Row[2] = { -1, -1 };
		for (int32 r = 0; r <= Rows; ++r)
		{
			const double T = (double)r / Rows;
			double W0, Z0, W1, Z1, Wide, Z;
			Out(FMath::Max(0.0, T - 0.02), W0, Z0);
			Out(FMath::Min(1.0, T + 0.02), W1, Z1);
			Out(T, Wide, Z);
			for (int32 Part = 0; Part < 2; ++Part)
			{
				// each row twice: it may change its colour there
				if ((r == 0 && Part == 0) || (r == Rows && Part == 1)) continue;
				const int32 Band = Part ? r : r - 1, Which = Style == 0 ? g % 3 : Style == 1 ? (g + Band / 2) % 3 : Band > 6 && Band < 12 ? 1 + (g & 1) : 0;
				FMore M = Painted(Set[Which]);
				int32 Id[2];
				for (int32 e = 0; e < 2; ++e)
				{
					const double A = UE_DOUBLE_TWO_PI * (g + e) / Gores, Mid = UE_DOUBLE_TWO_PI * (g + 0.5) / Gores;
					const FVector D(FMath::Cos(A), FMath::Sin(A), 0.0), Soft = FMath::Lerp(D, FVector(FMath::Cos(Mid), FMath::Sin(Mid), 0.0), -0.9);
					Id[e] = G.Add(D * (Wide * R) + FVector(0, 0, Z * R), (Soft * (Z1 - Z0) + FVector(0, 0, W0 - W1)).GetSafeNormal(1e-9, FVector::UpVector), EBellyLook::Paint, M);
					G.C.Last().A = (float)(0.85 * FMath::Exp(-T * 2.6) + 0.12);
				}
				if (Part == 0) G.Quad(Row[0], Row[1], Id[1], Id[0]);
				Row[0] = Id[0];
				Row[1] = Id[1];
			}
		}
	}
	const FLinearColor Wicker(0.26f, 0.15f, 0.07f);
	const double Low = -R * 1.24 - R * 0.42, B = R * 0.10;
	G.Box(FVector(0, 0, Low), FQuat::Identity, FVector(B, B, B * 0.85), EBellyLook::Paint, Wicker);
	for (const double X : { -1.0, 1.0 }) for (const double Y : { -1.0, 1.0 })
	{
		const FVector P0(X * B * 0.95, Y * B * 0.95, Low), P1(X * R * 0.12, Y * R * 0.12, -R * 1.20);
		G.Box((P0 + P1) * 0.5, FRotationMatrix::MakeFromXZ((P1 - P0).GetSafeNormal(), FVector::ForwardVector).ToQuat(), FVector(FVector::Dist(P0, P1) * 0.5, 0.03, 0.03), EBellyLook::Paint, Wicker);
	}
}

// ------------------------------------------------------------------------------------------------ what stands around

namespace
{
	const FQuat Straight = FQuat::Identity;

	/** A ball, or an egg. Q turns it */
	void Globe(FBellyGeo& G, const FVector& At, const FVector& R, EBellyLook Look, const FLinearColor& C, const FQuat& Q = FQuat::Identity, int32 Sides = 16)
	{
		const FMore M = Painted(C);
		const int32 Rows = Sides / 2, First = G.V.Num();
		for (int32 r = 0; r <= Rows; ++r) for (int32 i = 0; i <= Sides; ++i)
		{
			const double A = UE_DOUBLE_TWO_PI * i / Sides, B = UE_DOUBLE_PI * r / Rows;
			const FVector D(FMath::Cos(A) * FMath::Sin(B), FMath::Sin(A) * FMath::Sin(B), FMath::Cos(B));
			G.Add(At + Q.RotateVector(D * R), Q.RotateVector((D / R).GetSafeNormal()), Look, M);
		}
		for (int32 r = 0; r < Rows; ++r) for (int32 i = 0; i < Sides; ++i) { const int32 a = First + r * (Sides + 1) + i; G.Quad(a, a + Sides + 1, a + Sides + 2, a + 1); }
	}

	/** A stick from A to B */
	void Stick(FBellyGeo& G, const FVector& A, const FVector& B, double R, EBellyLook Look, const FLinearColor& C)
	{
		const FVector D = (B - A).GetSafeNormal();
		G.Box((A + B) * 0.5, FRotationMatrix::MakeFromXZ(D, FMath::Abs(D.Z) > 0.9 ? FVector::ForwardVector : FVector::UpVector).ToQuat(), FVector(FVector::Dist(A, B) * 0.5, R, R), Look, C);
	}

	/** Three corners, to be seen from both sides */
	void Rag(FBellyGeo& G, const FVector& A, const FVector& B, const FVector& D, const FLinearColor& C)
	{
		const FVector F = FVector::CrossProduct(B - A, D - A).GetSafeNormal();
		const FMore M = Painted(C);
		for (const double S : { -1.0, 1.0 })
		{
			const FVector O = F * (S * 0.004);
			const int32 a = G.Add(A + O, F * S, EBellyLook::Paint, M), b = G.Add(B + O, F * S, EBellyLook::Paint, M), d = G.Add(D + O, F * S, EBellyLook::Paint, M);
			G.Tri(a, b, d);
		}
	}

	/** Somebody has brought it from the south, and nobody has told it */
	void Palm(double High, int32 Seed, FBellyGeo& G)
	{
		const FLinearColor Bark(0.23f, 0.145f, 0.085f), Leaf(0.045f, 0.27f, 0.085f), Under(0.03f, 0.16f, 0.06f);
		const double Bent = High * (0.05 + 0.20 * Dice(Seed, 1)), Turn = UE_DOUBLE_TWO_PI * Dice(Seed, 2);
		const FVector Way(FMath::Cos(Turn), FMath::Sin(Turn), 0.0);
		constexpr int32 Rows = 15, Sides = 8;
		const auto At = [&](double T) { return Way * (Bent * FMath::Max(0.0, T) * FMath::Max(0.0, T)) + FVector(0, 0, High * T); };
		const FMore M = Painted(Bark);
		const int32 First = G.V.Num();
		for (int32 r = 0; r <= Rows; ++r) for (int32 i = 0; i <= Sides; ++i)
		{
			const double T = -0.55 + 1.55 * r / Rows, A = UE_DOUBLE_TWO_PI * i / Sides, R = FMath::Lerp(0.27, 0.15, FMath::Max(0.0, T)) * (r & 1 ? 1.16 : 0.94);
			const FVector D(FMath::Cos(A), FMath::Sin(A), 0.0);
			G.Add(At(T) + D * R, (D + FVector(0, 0, r & 1 ? 0.4 : -0.2)).GetSafeNormal(), EBellyLook::Paint, M);
		}
		for (int32 r = 0; r < Rows; ++r) for (int32 i = 0; i < Sides; ++i) { const int32 a = First + r * (Sides + 1) + i; G.Quad(a, a + 1, a + Sides + 2, a + Sides + 1); }
		const FVector Head = At(1.0);
		for (int32 i = 0; i < 3; ++i) { const double A = Turn + i * 2.1; Globe(G, Head + FVector(FMath::Cos(A) * 0.24, FMath::Sin(A) * 0.24, -0.20), FVector(0.17, 0.17, 0.19), EBellyLook::Paint, FLinearColor(0.16f, 0.09f, 0.04f), Straight, 8); }
		constexpr int32 Fronds = 11, Steps = 6;
		for (int32 f = 0; f < Fronds; ++f)
		{
			const double A = Turn + UE_DOUBLE_TWO_PI * (f + 0.35 * Dice(Seed, f + 10)) / Fronds, Long = High * (0.36 + 0.13 * Dice(Seed, f + 30)), Lift = 0.20 + 0.55 * Dice(Seed, f + 50);
			const FVector D(FMath::Cos(A), FMath::Sin(A), 0.0), Side(-D.Y, D.X, 0.0);
			const auto Mid = [&](double T) { return Head + D * (Long * T * (1.0 - 0.16 * T)) + FVector(0, 0, Long * (Lift * T - (0.42 + Lift) * T * T)); };
			const auto Wide = [&](double T) { return Long * 0.15 * FMath::Sin(UE_DOUBLE_PI * (0.10 + 0.90 * T)) + 0.02; };
			for (int32 k = 0; k < Steps; ++k)
			{
				const double T0 = (double)k / Steps, T1 = (double)(k + 1) / Steps;
				const FVector P0 = Mid(T0), P1 = Mid(T1), Below(0, 0, -40);
				for (const double S : { -1.0, 1.0 })
				{
					const auto Edge = [&](const FVector& P, double T, double K) { return P + Side * (S * Wide(T) * K) - FVector(0, 0, Wide(T) * K * 0.55); };
					Plate(G, P0, P1, Edge(P1, T1, 1.0), Edge(P0, T0, 1.0), P0 + Below, EBellyLook::Paint, Leaf);
					Plate(G, P0, P1, Edge(P1, T1, 1.0), Edge(P0, T0, 1.0), P0 - Below, EBellyLook::Paint, Under);
					// and it has snowed on it
					if (k < Steps - 1) Plate(G, P0 + FVector(0, 0, 0.05), P1 + FVector(0, 0, 0.05), Edge(P1, T1, 0.62) + FVector(0, 0, 0.03), Edge(P0, T0, 0.62) + FVector(0, 0, 0.03), P0 + Below, EBellyLook::Snow, FLinearColor::White);
				}
			}
		}
	}

	/** Two posts and two beams, as red as it gets. Across Y */
	void Torii(double Half, FBellyGeo& G)
	{
		const FLinearColor Red(0.70f, 0.055f, 0.022f), Black(0.022f, 0.022f, 0.026f), Gold(0.85f, 0.52f, 0.10f);
		const double High = 7.4;
		for (const double S : { -1.0, 1.0 })
		{
			Tower(G, FVector(0, S * (Half + 0.25), -6.0), 0.46, 0.36, High + 6.0, EBellyLook::Paint, Red, false, 14);
			Tower(G, FVector(0, S * (Half + 0.25), -6.0), 0.56, 0.56, 7.0, EBellyLook::Paint, Black, true, 14);
			G.Box(FVector(0, S * Half, High * 0.80), Straight, FVector(0.24, 0.62, 0.34), EBellyLook::Paint, Red);
		}
		G.Box(FVector(0, 0, High * 0.80), Straight, FVector(0.15, Half + 1.35, 0.27), EBellyLook::Paint, Red);
		G.Box(FVector(0, 0, High * 0.80 + 0.29), Straight, FVector(0.14, Half + 1.33, 0.03), EBellyLook::Snow);
		G.Box(FVector(0, 0, High * 0.90), Straight, FVector(0.12, 0.42, 0.55), EBellyLook::Paint, Gold);
		// the upper one bends up at its ends
		constexpr int32 Parts = 12;
		const double Out = Half + 2.3;
		const auto Z = [&](double Y) { return High + 0.70 * FMath::Pow(FMath::Abs(Y) / Out, 2.4); };
		for (int32 i = 0; i < Parts; ++i)
		{
			const double Y0 = FMath::Lerp(-Out, Out, (double)i / Parts), Y1 = FMath::Lerp(-Out, Out, (double)(i + 1) / Parts);
			const FVector A(0, Y0, Z(Y0)), B(0, Y1, Z(Y1)), D = (B - A).GetSafeNormal(), Up = FVector::CrossProduct(FVector::ForwardVector, D);
			const FQuat Q = FRotationMatrix::MakeFromXZ(D, Up).ToQuat();
			const double Long = FVector::Dist(A, B) * 0.5 + 0.02;
			const FVector Mid = (A + B) * 0.5;
			G.Box(Mid, Q, FVector(Long, 0.30, 0.26), EBellyLook::Paint, Red);
			G.Box(Mid + Up * 0.44, Q, FVector(Long, 0.44, 0.19), EBellyLook::Paint, Black);
			G.Box(Mid + Up * 0.68, Q, FVector(Long, 0.42, 0.07), EBellyLook::Snow);
		}
	}

	/** Two pairs of wings, one owner, no licence. Looks along X, stands on Z = 0 */
	void Plane(double K, int32 Seed, FBellyGeo& G)
	{
		static const FLinearColor Sets[3][2] = { { FLinearColor(0.95f, 0.50f, 0.02f), FLinearColor(0.03f, 0.14f, 0.45f) }, { FLinearColor(0.72f, 0.05f, 0.03f), FLinearColor(0.85f, 0.84f, 0.80f) }, { FLinearColor(0.05f, 0.40f, 0.60f), FLinearColor(0.95f, 0.75f, 0.10f) } };
		const FLinearColor *Set = Sets[Seed % 3], Dark(0.05f, 0.05f, 0.06f), Wood(0.32f, 0.18f, 0.08f);
		// it sits on its tail
		const FQuat Sit(FVector(0, 1, 0), 0.17);
		const auto P = [&](double X, double Y, double Z) { return Sit.RotateVector(FVector(X, Y, Z)) * K + FVector(0, 0, 1.45 * K); };
		Globe(G, P(-0.7, 0, 0.1), FVector(3.6, 0.62, 0.70) * K, EBellyLook::Paint, Set[0], Sit, 20);
		Globe(G, P(2.35, 0, 0.12), FVector(0.72, 0.78, 0.80) * K, EBellyLook::Paint, Set[1], Sit, 18);
		for (const double Z : { -0.35, 1.45 })
		{
			G.Box(P(Z > 0 ? 1.15 : 0.75, 0, Z), Sit, FVector(0.68, 4.6, 0.055) * K, EBellyLook::Paint, Set[1]);
			G.Box(P(Z > 0 ? 1.15 : 0.75, 0, Z + 0.07), Sit, FVector(0.62, 4.55, 0.035) * K, Z > 0 ? EBellyLook::Snow : EBellyLook::Paint, Set[1]);
			for (const double Y : { -3.9, 3.9 }) G.Box(P(Z > 0 ? 1.15 : 0.75, Y, Z + 0.075), Sit, FVector(0.63, 0.5, 0.04) * K, EBellyLook::Paint, Set[0]);
		}
		for (const double Y : { -3.4, -1.7, 1.7, 3.4 }) for (const double X : { -0.4, 0.4 }) Stick(G, P(0.75 + X, Y, -0.35), P(1.15 + X, Y, 1.45), 0.035 * K, EBellyLook::Paint, Wood);
		for (const double Y : { -0.45, 0.45 }) Stick(G, P(1.0, Y, 0.5), P(1.15, Y * 1.4, 1.45), 0.035 * K, EBellyLook::Paint, Wood);
		G.Box(P(-3.7, 0, 0.35), Sit, FVector(0.55, 1.55, 0.05) * K, EBellyLook::Paint, Set[1]);
		G.Box(P(-3.8, 0, 0.95), Sit, FVector(0.50, 0.05, 0.70) * K, EBellyLook::Paint, Set[1]);
		Globe(G, P(-0.15, 0, 0.78), FVector(0.42, 0.34, 0.22) * K, EBellyLook::Paint, Dark, Sit, 12);
		Globe(G, P(3.12, 0, 0.12), FVector(0.26, 0.20, 0.20) * K, EBellyLook::Paint, Set[0], Sit, 10);
		const FQuat Blade = Sit * FQuat(FVector::ForwardVector, 0.7 + Seed);
		G.Box(P(3.16, 0, 0.12), Blade, FVector(0.04, 1.25, 0.13) * K, EBellyLook::Paint, Wood);
		for (const double Y : { -0.85, 0.85 })
		{
			const FVector W(1.35 * K, Y * K, 0.40 * K);
			Globe(G, W, FVector(0.40, 0.13, 0.40) * K, EBellyLook::Paint, Dark, Straight, 14);
			Stick(G, W, P(0.9, Y * 0.5, -0.45), 0.05 * K, EBellyLook::Paint, Wood);
		}
	}

	/** Where the wind comes from, for those who cannot feel it any more */
	void Sock(FBellyGeo& G)
	{
		Tower(G, FVector(0, 0, -3), 0.12, 0.07, 12.0, EBellyLook::Paint, FLinearColor(0.72f, 0.72f, 0.72f), false, 8);
		FVector A(0.15, 0, 8.6);
		for (int32 i = 0; i < 6; ++i)
		{
			const double R0 = 0.62 - 0.065 * i, R1 = 0.62 - 0.065 * (i + 1);
			const FVector B = A + FVector(0.95, 0.06, -0.05 - 0.045 * i);
			FBellyGeo T;
			Tower(T, FVector::ZeroVector, R0, R1, FVector::Dist(A, B), EBellyLook::Paint, i & 1 ? FLinearColor(0.86f, 0.86f, 0.84f) : FLinearColor(0.90f, 0.16f, 0.02f), false, 12);
			T.Move(FRotationMatrix::MakeFromZX((B - A).GetSafeNormal(), FVector::UpVector).ToQuat(), A);
			G.Append(T);
			A = B;
		}
	}

	void Lighthouse(double High, FBellyGeo& G)
	{
		const FLinearColor White(0.80f, 0.80f, 0.78f), Red(0.72f, 0.05f, 0.035f), Dark(0.06f, 0.07f, 0.09f);
		constexpr int32 Bands = 7;
		const double R0 = High * 0.135, R1 = High * 0.085;
		Tower(G, FVector(0, 0, -9), R0 * 1.25, R0 * 1.18, 9.8, EBellyLook::Paint, FLinearColor(0.32f, 0.31f, 0.30f), true, 24);
		for (int32 i = 0; i < Bands; ++i) Tower(G, FVector(0, 0, 0.8 + High * i / Bands), FMath::Lerp(R0, R1, (double)i / Bands), FMath::Lerp(R0, R1, (i + 1.0) / Bands), High / Bands, EBellyLook::Paint, i & 1 ? White : Red, false, 28);
		const FVector Top(0, 0, High + 0.8);
		Tower(G, Top, R1 * 1.5, R1 * 1.5, 0.35, EBellyLook::Paint, Dark, true, 24);
		for (int32 i = 0; i < 16; ++i) { const double A = UE_DOUBLE_TWO_PI * i / 16; const FVector D(FMath::Cos(A) * R1 * 1.42, FMath::Sin(A) * R1 * 1.42, 0.3); Stick(G, Top + D, Top + D + FVector(0, 0, 1.0), 0.04, EBellyLook::Paint, Dark); }
		FBellyGeo Rail;
		Rail.Ring(R1 * 1.42, 0.05, EBellyLook::Paint, Dark, 24);
		Rail.Move(FQuat(FVector(0, 1, 0), UE_DOUBLE_HALF_PI), Top + FVector(0, 0, 1.3));
		G.Append(Rail);
		Tower(G, Top + FVector(0, 0, 0.35), R1 * 0.72, R1 * 0.72, 2.3, EBellyLook::Lamp, FLinearColor(1.f, 0.80f, 0.45f) * 1.8f, false, 16);
		for (int32 i = 0; i < 8; ++i) { const double A = UE_DOUBLE_TWO_PI * i / 8; const FVector D(FMath::Cos(A) * R1 * 0.78, FMath::Sin(A) * R1 * 0.78, 0.3); Stick(G, Top + D, Top + D + FVector(0, 0, 2.4), 0.06, EBellyLook::Paint, Dark); }
		Tower(G, Top + FVector(0, 0, 2.65), R1 * 1.05, 0.0, 1.9, EBellyLook::Paint, Red, false, 20);
		Tower(G, Top + FVector(0, 0, 3.25), R1 * 0.76, 0.0, 1.42, EBellyLook::Snow, White, false, 20);
	}

	/** Looks along X. It was here before the track and will melt after it */
	void Snowman(double High, int32 Seed, FBellyGeo& G)
	{
		static const FLinearColor Wool[4] = { FLinearColor(0.75f, 0.05f, 0.03f), FLinearColor(0.04f, 0.28f, 0.70f), FLinearColor(0.90f, 0.42f, 0.03f), FLinearColor(0.05f, 0.42f, 0.20f) };
		const FLinearColor Coal(0.02f, 0.02f, 0.022f), Twig(0.16f, 0.09f, 0.05f), &Scarf = Wool[Seed & 3];
		const double K = High / 6.0;
		const auto P = [&](double X, double Y, double Z) { return FVector(X, Y, Z) * K; };
		Globe(G, P(0, 0, 1.15), FVector(1.62, 1.62, 1.45) * K, EBellyLook::Snow, FLinearColor::White, Straight, 24);
		Globe(G, P(0, 0, 3.05), FVector(1.18, 1.18, 1.06) * K, EBellyLook::Snow, FLinearColor::White, Straight, 22);
		Globe(G, P(0.05, 0, 4.55), FVector(0.84, 0.84, 0.78) * K, EBellyLook::Snow, FLinearColor::White, Straight, 20);
		for (const double Y : { -0.30, 0.30 }) Globe(G, P(0.80, Y, 4.80), FVector(0.10, 0.11, 0.13) * K, EBellyLook::Paint, Coal, Straight, 8);
		for (int32 i = -2; i <= 2; ++i) Globe(G, P(0.84 - 0.02 * i * i, i * 0.15, 4.27 + 0.035 * i * i), FVector(0.06, 0.06, 0.06) * K, EBellyLook::Paint, Coal, Straight, 6);
		for (int32 i = 0; i < 3; ++i) Globe(G, P(1.16 - 0.04 * i * i, 0, 3.55 - 0.42 * i), FVector(0.10, 0.10, 0.10) * K, EBellyLook::Paint, Coal, Straight, 8);
		FBellyGeo Nose;
		Tower(Nose, FVector::ZeroVector, 0.14 * K, 0.0, 0.95 * K, EBellyLook::Paint, FLinearColor(0.95f, 0.30f, 0.02f), false, 10);
		Nose.Move(FQuat(FVector(0, 1, 0), 1.62), P(0.80, 0, 4.56));
		G.Append(Nose);
		// ---- a scarf, and a hat that belonged to somebody better
		Tower(G, P(0, 0, 3.86), 0.86 * K, 0.80 * K, 0.30 * K, EBellyLook::Paint, Scarf, false, 20);
		G.Box(P(0.84, 0.34, 3.40), FQuat(FVector(0, 1, 0), -0.22), P(0.07, 0.19, 0.58), EBellyLook::Paint, Scarf);
		const FQuat Tip = FQuat(FVector::ForwardVector, 0.16);
		FBellyGeo Hat;
		Tower(Hat, FVector::ZeroVector, 0.95 * K, 0.95 * K, 0.09 * K, EBellyLook::Paint, Coal, true, 20);
		Tower(Hat, P(0, 0, 0.09), 0.60 * K, 0.64 * K, 1.05 * K, EBellyLook::Paint, Coal, true, 20);
		Tower(Hat, P(0, 0, 0.10), 0.625 * K, 0.635 * K, 0.22 * K, EBellyLook::Paint, Scarf, false, 20);
		Hat.Move(Tip, P(0, 0, 5.16));
		G.Append(Hat);
		for (const double S : { -1.0, 1.0 })
		{
			const FVector A = P(0, S * 1.05, 3.35), B = P(0.35, S * 2.15, 4.25 + 0.35 * S);
			Stick(G, A, B, 0.065 * K, EBellyLook::Paint, Twig);
			for (int32 i = -1; i <= 1; ++i) Stick(G, B, B + P(0.12, S * (0.30 + 0.05 * i), 0.18 + 0.24 * i), 0.035 * K, EBellyLook::Paint, Twig);
		}
	}

	/** More expensive than the lap. Looks along X, floats on Z = 0 */
	void Yacht(double Long, int32 Seed, FBellyGeo& G, FBellyGeo& Lamp)
	{
		static const FLinearColor Trim[4] = { FLinearColor(0.02f, 0.10f, 0.30f), FLinearColor(0.45f, 0.03f, 0.05f), FLinearColor(0.03f, 0.03f, 0.04f), FLinearColor(0.02f, 0.24f, 0.24f) };
		const FLinearColor White(0.86f, 0.86f, 0.84f), Glass(0.03f, 0.05f, 0.08f), Teak(0.38f, 0.22f, 0.10f), &T = Trim[Seed & 3];
		const double H = Long * 0.5, W = Long * 0.125, Deck = Long * 0.085;
		// ---- the hull, in slices from the back to the tip
		constexpr int32 Slices = 10;
		const auto Rib = [&](int32 i, double S, double Z) { const double K = (double)i / Slices, Full = K < 0.55 ? 0.90 + 0.10 * K / 0.55 : FMath::Sqrt(FMath::Max(0.0, 1.0 - FMath::Square((K - 0.55) / 0.45))); return FVector(FMath::Lerp(-H, H, K) + Z * 0.6 * K * K, S * W * Full * (0.80 + 0.20 * Z), -0.7 + (Deck + 0.7 + Long * 0.035 * K * K) * Z); };
		for (int32 i = 0; i < Slices; ++i)
		{
			for (const double S : { -1.0, 1.0 })
			{
				Plate(G, Rib(i, S, 0.0), Rib(i + 1, S, 0.0), Rib(i + 1, S, 0.72), Rib(i, S, 0.72), FVector(0, 0, 0), EBellyLook::Paint, White);
				Plate(G, Rib(i, S, 0.72), Rib(i + 1, S, 0.72), Rib(i + 1, S, 0.86), Rib(i, S, 0.86), FVector(0, 0, 0), EBellyLook::Paint, T);
				Plate(G, Rib(i, S, 0.86), Rib(i + 1, S, 0.86), Rib(i + 1, S, 1.0), Rib(i, S, 1.0), FVector(0, 0, 0), EBellyLook::Paint, White);
			}
			Plate(G, Rib(i, -1, 1.0), Rib(i + 1, -1, 1.0), Rib(i + 1, 1, 1.0), Rib(i, 1, 1.0), FVector(0, 0, -30), i < 3 ? EBellyLook::Paint : EBellyLook::Snow, Teak);
		}
		Plate(G, Rib(0, -1, 0.0), Rib(0, 1, 0.0), Rib(0, 1, 1.0), Rib(0, -1, 1.0), FVector(0, 0, 0), EBellyLook::Paint, White);
		// ---- floors for people with too much money
		double Z = Deck;
		for (int32 i = 0; i < 3; ++i)
		{
			const double L0 = H * (0.62 - 0.17 * i), X = -H * (0.12 + 0.05 * i), Y = W * (0.80 - 0.13 * i), D = Long * 0.030;
			G.Box(FVector(X, 0, Z + D), Straight, FVector(L0, Y, D), EBellyLook::Paint, White);
			G.Box(FVector(X, 0, Z + D * 1.05), Straight, FVector(L0 + 0.03, Y + 0.03, D * 0.52), EBellyLook::Paint, Glass);
			for (int32 k = 0; k < 4; ++k) for (const double S : { -1.0, 1.0 }) if (Dice(Seed + i, k * 3 + (S > 0 ? 1 : 0)) < 0.7) Lamp.Box(FVector(X + L0 * (k - 1.5) * 0.42, S * (Y + 0.04), Z + D * 1.05), Straight, FVector(L0 * 0.12, 0.02, D * 0.36), EBellyLook::Lamp, FLinearColor(1.f, 0.70f, 0.34f), 5.f + (float)((k + i) % 7));
			Z += D * 2.0;
			G.Box(FVector(X + L0 * 0.06, 0, Z + 0.06), Straight, FVector(L0 * 1.10, Y * 1.08, 0.07), EBellyLook::Snow);
		}
		Stick(G, FVector(-H * 0.2, 0, Z), FVector(-H * 0.26, 0, Z + Long * 0.13), 0.07, EBellyLook::Paint, White);
		Rag(G, FVector(-H * 0.98, 0, Deck + 2.4), FVector(-H * 0.98, 0, Deck + 1.5), FVector(-H * 1.13, 0.2, Deck + 1.9), T);
		Stick(G, FVector(-H * 0.97, 0, Deck), FVector(-H * 0.98, 0, Deck + 2.5), 0.03, EBellyLook::Paint, White);
	}

	/** A line with little flags, from one side of the track to the other. Across Y; Size: half the width of the ice */
	void Flags(double Half, int32 Seed, FBellyGeo& G, FBellyGeo& Lamp)
	{
		static const FLinearColor Hues[6] = { FLinearColor(0.85f, 0.05f, 0.03f), FLinearColor(0.95f, 0.62f, 0.03f), FLinearColor(0.04f, 0.30f, 0.80f), FLinearColor(0.88f, 0.88f, 0.86f), FLinearColor(0.05f, 0.50f, 0.22f), FLinearColor(0.85f, 0.10f, 0.45f) };
		const double Out = Half + 1.35, High = 6.9, Sag = 1.05;
		for (const double S : { -1.0, 1.0 })
		{
			Tower(G, FVector(0, S * Out, -7.0), 0.11, 0.075, High + 7.4, EBellyLook::Paint, FLinearColor(0.78f, 0.78f, 0.76f), false, 8);
			Globe(G, FVector(0, S * Out, High + 0.5), FVector(0.16, 0.16, 0.16), EBellyLook::Paint, Hues[1], Straight, 8);
		}
		const auto At = [&](double K) { return FVector(0.0, FMath::Lerp(-Out, Out, K), High - Sag * 4.0 * K * (1.0 - K)); };
		const int32 Many = FMath::RoundToInt32(Out * 2.0 / 0.62);
		for (int32 i = 0; i < Many; ++i)
		{
			const FVector A = At((double)i / Many), B = At((i + 1.0) / Many);
			Stick(G, A, B, 0.012, EBellyLook::Paint, FLinearColor(0.1f, 0.1f, 0.1f));
			// each hangs as the last gust has left it
			const double Lift = 0.10 + 0.34 * Dice(Seed, i);
			Rag(G, A + (B - A) * 0.12, B - (B - A) * 0.12, (A + B) * 0.5 + FVector(FMath::Sin(Lift), 0, -FMath::Cos(Lift)) * 0.62, Hues[(i + Seed) % 6]);
			if (i % 3 == 1) Lamp.Box(A, Straight, FVector(0.055, 0.055, 0.075), EBellyLook::Lamp, FLinearColor(1.f, 0.72f, 0.36f), 4.f + (float)(i % 9));
		}
	}
}

namespace
{
	/** Sea view, no heating. The front looks along X */
	void Flats(double Size, int32 Seed, FBellyGeo& G, FBellyGeo& Lamp)
	{
		static const FLinearColor Walls[7] = { FLinearColor(0.80f, 0.42f, 0.36f), FLinearColor(0.86f, 0.64f, 0.30f), FLinearColor(0.42f, 0.66f, 0.54f), FLinearColor(0.84f, 0.76f, 0.60f), FLinearColor(0.42f, 0.58f, 0.76f), FLinearColor(0.72f, 0.33f, 0.18f), FLinearColor(0.80f, 0.56f, 0.62f) };
		const FLinearColor &Wall = Walls[(int32)(Dice(Seed, 1) * 6.99)], White(0.84f, 0.83f, 0.80f), Glass(0.03f, 0.05f, 0.08f), Roof1(0.50f, 0.16f, 0.08f), Shut = Walls[(int32)(Dice(Seed, 9) * 6.99)] * 0.55f;
		const int32 Floors = 3 + (int32)(Dice(Seed, 2) * 3.4), Rooms = FMath::Max(2, FMath::RoundToInt32(Size / 3.3));
		const double X = 4.4, Y = Size * 0.5, F = 3.0, H = Floors * F + 0.6;
		G.Box(FVector(-X, 0, (H - 10.0) * 0.5), Straight, FVector(X, Y, (H + 10.0) * 0.5), EBellyLook::Paint, Wall);
		G.Box(FVector(-X, 0, 0.45), Straight, FVector(X + 0.10, Y + 0.10, 0.45), EBellyLook::Paint, White * 0.8f);
		for (int32 f = 0; f < Floors; ++f)
		{
			const double Z = 0.6 + f * F;
			// a band round the house, and balconies nobody dares to use
			G.Box(FVector(-X, 0, Z + F - 0.08), Straight, FVector(X + 0.12, Y + 0.12, 0.10), EBellyLook::Paint, White);
			const bool bBalcony = f > 0 && Dice(Seed, f + 20) < 0.75;
			if (bBalcony)
			{
				G.Box(FVector(0.62, 0, Z - 0.02), Straight, FVector(0.62, Y * 0.92, 0.09), EBellyLook::Paint, White);
				G.Box(FVector(0.62, 0, Z + 0.10), Straight, FVector(0.60, Y * 0.91, 0.05), EBellyLook::Snow);
				G.Box(FVector(1.20, 0, Z + 0.98), Straight, FVector(0.035, Y * 0.92, 0.035), EBellyLook::Paint, FLinearColor(0.08f, 0.09f, 0.11f));
				for (int32 i = 0; i <= Rooms * 3; ++i) G.Box(FVector(1.20, Y * 0.92 * (2.0 * i / (Rooms * 3) - 1.0), Z + 0.50), Straight, FVector(0.02, 0.025, 0.50), EBellyLook::Paint, FLinearColor(0.08f, 0.09f, 0.11f));
			}
			for (int32 i = 0; i < Rooms; ++i)
			{
				const double Yy = Y * (2.0 * (i + 0.5) / Rooms - 1.0);
				const double Tall = bBalcony ? 1.05 : 0.78, Zm = Z + (bBalcony ? 1.12 : 1.42);
				G.Box(FVector(0.02, Yy, Zm), Straight, FVector(0.05, 0.62, Tall + 0.10), EBellyLook::Paint, White);
				G.Box(FVector(0.05, Yy, Zm), Straight, FVector(0.05, 0.52, Tall), EBellyLook::Paint, Glass);
				for (const double S : { -1.0, 1.0 }) G.Box(FVector(0.06, Yy + S * 0.90, Zm), Straight, FVector(0.04, 0.26, Tall + 0.04), EBellyLook::Paint, Shut);
				if (Dice(Seed + f * 7, i + 40) < 0.62) Lamp.Box(FVector(0.09, Yy, Zm), Straight, FVector(0.03, 0.46, Tall * 0.94), EBellyLook::Lamp, FLinearColor(1.f, 0.66f, 0.30f) * 0.8f, 4.f + (float)((Seed + f * 3 + i * 5) % 12));
				// and at the sides
				if (i < 2) for (const double S : { -1.0, 1.0 }) G.Box(FVector(-X + (i - 0.5) * 3.6, S * (Y + 0.03), Z + 1.42), Straight, FVector(0.52, 0.04, 0.78), EBellyLook::Paint, Glass);
			}
		}
		// ---- on top: tiles, or a terrace; and snow in any case
		if (Dice(Seed, 3) < 0.6)
		{
			Roof(G, FVector(-X, 0, H), FQuat(FVector::UpVector, UE_DOUBLE_HALF_PI), Y, X, X * 0.62, Roof1);
			G.Box(FVector(-X * 1.3, Y * 0.4, H + X * 0.75), Straight, FVector(0.35, 0.5, 1.1), EBellyLook::Paint, Wall * 0.8f);
		}
		else
		{
			for (const double S : { -1.0, 1.0 }) G.Box(FVector(-X, S * Y, H + 0.35), Straight, FVector(X + 0.1, 0.14, 0.45), EBellyLook::Paint, White);
			for (const double S : { -1.0, 1.0 }) G.Box(FVector(-X + S * X, 0, H + 0.35), Straight, FVector(0.14, Y + 0.1, 0.45), EBellyLook::Paint, White);
			G.Box(FVector(-X, 0, H + 0.12), Straight, FVector(X - 0.1, Y - 0.1, 0.22), EBellyLook::Snow);
			// a sunshade. One has to believe in something
			const FVector U(-X + 1.4, Y * (Dice(Seed, 5) - 0.5), H + 0.3);
			Stick(G, U, U + FVector(0, 0, 2.2), 0.04, EBellyLook::Paint, White);
			Tower(G, U + FVector(0, 0, 2.0), 1.3, 0.0, 0.55, EBellyLook::Paint, FLinearColor(0.85f, 0.08f, 0.06f), false, 8);
		}
	}

	/** Rien ne va plus: the fish are frozen */
	void Casino(FBellyGeo& G, FBellyGeo& Lamp)
	{
		const FLinearColor Cream(0.82f, 0.70f, 0.48f), White(0.86f, 0.84f, 0.80f), Gold(0.90f, 0.58f, 0.14f), Copper(0.16f, 0.42f, 0.36f), Glass(0.03f, 0.05f, 0.08f);
		G.Box(FVector(-7, 0, -0.5), Straight, FVector(7, 15, 9.5), EBellyLook::Paint, Cream);
		G.Box(FVector(-7, 0, 9.1), Straight, FVector(7.4, 15.4, 0.35), EBellyLook::Paint, White);
		G.Box(FVector(-7, 0, 9.5), Straight, FVector(7.2, 15.2, 0.10), EBellyLook::Snow);
		for (int32 i = 0; i < 8; ++i)
		{
			const double Y = -13.1 + 26.2 * i / 7.0;
			for (const double Z : { 2.4, 6.6 })
			{
				G.Box(FVector(0.03, Y, Z), Straight, FVector(0.06, 0.95, 1.55), EBellyLook::Paint, White);
				G.Box(FVector(0.07, Y, Z), Straight, FVector(0.05, 0.78, 1.38), EBellyLook::Paint, Glass);
				if ((i + (Z > 4.0 ? 1 : 0)) % 3) Lamp.Box(FVector(0.11, Y, Z), Straight, FVector(0.03, 0.70, 1.28), EBellyLook::Lamp, FLinearColor(1.f, 0.68f, 0.28f), 4.f + (float)(i % 5));
			}
			Tower(G, FVector(0.35, Y + 1.87 * (i < 7 ? 1.0 : 0.0), 0.0), 0.24, 0.20, 8.9, EBellyLook::Paint, White, false, 10);
		}
		for (const double S : { -1.0, 1.0 })
		{
			const FVector T(-2.2, S * 12.2, 9.4);
			G.Box(T + FVector(0, 0, 2.2), Straight, FVector(2.3, 2.3, 2.4), EBellyLook::Paint, Cream);
			G.Box(T + FVector(0, 0, 4.7), Straight, FVector(2.6, 2.6, 0.18), EBellyLook::Paint, White);
			Globe(G, T + FVector(0, 0, 4.8), FVector(2.3, 2.3, 2.9), EBellyLook::Paint, Copper, Straight, 18);
			Tower(G, T + FVector(0, 0, 7.4), 0.35, 0.05, 2.4, EBellyLook::Paint, Gold, false, 8);
			for (int32 k = 0; k < 3; ++k) Lamp.Box(T + FVector(2.32, (k - 1) * 1.2, 2.3), Straight, FVector(0.03, 0.36, 1.2), EBellyLook::Lamp, FLinearColor(1.f, 0.68f, 0.28f), 6.f);
		}
		Globe(G, FVector(-5, 0, 9.4), FVector(4.6, 5.4, 4.2), EBellyLook::Paint, Copper, Straight, 24);
		if (const FBellySign* X = BellySigns::Find(TEXT("place:Casi-no"))) G.Panel(FVector(1.1, 0, 11.2), FVector(0, -1, 0), FVector::UpVector, 13.0, 1.75, *X, 0.8f);
		for (int32 i = 0; i < 27; ++i) for (const double Z : { 10.1, 12.3 }) Lamp.Box(FVector(1.25, -6.7 + 13.4 * i / 26.0, Z), Straight, FVector(0.09, 0.09, 0.09), EBellyLook::Fair, FLinearColor(1.f, 0.62f, 0.20f), (float)i + 1.f);
	}

	/** A rib of ice over the lap, with a lamp in its crown: twenty of them, and one calls it a tunnel. Across Y */
	void Rib(double Half, int32 Seed, FBellyGeo& G, FBellyGeo& Lamp)
	{
		constexpr int32 Parts = 18;
		const double W = Half + 0.75, High = 8.2, Lean = 0.05 * (Dice(Seed, 1) - 0.5);
		const auto At = [&](double K) { const double A = UE_DOUBLE_PI * K, Z = FMath::Pow(FMath::Max(0.0, FMath::Sin(A)), 0.62) * High; return FVector(Z * Lean, -FMath::Cos(A) * W, Z); };
		for (const double S : { -1.0, 1.0 }) G.Box(FVector(0, S * W, -2.4), Straight, FVector(0.42, 0.42, 2.6), EBellyLook::Cliff);
		for (int32 i = 0; i < Parts; ++i)
		{
			const FVector A = At((double)i / Parts), B = At((i + 1.0) / Parts), D = (B - A).GetSafeNormal();
			const double Thick = 0.34 + 0.12 * Dice(Seed, i + 3);
			G.Box((A + B) * 0.5, FRotationMatrix::MakeFromXZ(D, FVector::CrossProduct(FVector::ForwardVector, D)).ToQuat(), FVector(FVector::Dist(A, B) * 0.5 + 0.10, Thick, Thick), EBellyLook::Cliff);
			// what dripped, and stayed
			if (i > 4 && i < Parts - 5) for (int32 k = 0; k < 2; ++k)
			{
				const FVector P = FMath::Lerp(A, B, (double)Dice(Seed + i, k)) + FVector(0.3 * (k - 0.5), 0, -Thick * 0.8);
				FBellyGeo Drop;
				Tower(Drop, FVector::ZeroVector, 0.085, 0.0, 0.5 + 0.9 * Dice(Seed + i, k + 5), EBellyLook::Cliff, FLinearColor::White, false, 5);
				Drop.Move(FQuat(FVector::ForwardVector, UE_DOUBLE_PI), P);
				G.Append(Drop);
			}
		}
		for (const double S : { -1.0, 1.0 })
		{
			const FVector P = At(0.5 + S * 0.16);
			Lamp.Box(P - FVector(0, 0, 0.55), Straight, FVector(0.10, 0.75, 0.05), EBellyLook::Lamp, FLinearColor(1.f, 0.66f, 0.32f) * 1.5f);
		}
	}
}
bool BellyMesh::Scenery(const FString& Kind, double Size, int32 Seed, FBellyGeo& G, FBellyGeo& Lamp)
{
	if (Kind == TEXT("palm")) Palm(Size, Seed, G);
	else if (Kind == TEXT("torii")) Torii(Size, G);
	else if (Kind == TEXT("plane")) Plane(Size, Seed, G);
	else if (Kind == TEXT("sock")) Sock(G);
	else if (Kind == TEXT("light")) Lighthouse(Size, G);
	else if (Kind == TEXT("snowman")) Snowman(Size, Seed, G);
	else if (Kind == TEXT("yacht")) Yacht(Size, Seed, G, Lamp);
	else if (Kind == TEXT("flags")) Flags(Size, Seed, G, Lamp);
	else if (Kind == TEXT("flats")) Flats(Size, Seed, G, Lamp);
	else if (Kind == TEXT("casino")) Casino(G, Lamp);
	else if (Kind == TEXT("rib")) Rib(Size, Seed, G, Lamp);
	else return false;
	return true;
}
