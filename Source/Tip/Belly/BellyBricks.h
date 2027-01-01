// Simple pieces that everything one sees from far away is made of: plates, towers, balls, sticks, hoses. All in metres.
#pragma once

#include "Belly/BellyMesh.h"

namespace BellyBricks
{	using FMore = FBellyGeo::FMore;

	inline double Dice(int32 Seed, int32 i) { const double S = FMath::Sin(Seed * 78.233 + i * 12.9898) * 43758.5453; return S - FMath::FloorToDouble(S); }
	inline FVector Flat(const FVector& V) { return FVector(V.X, V.Y, 0.0).GetSafeNormal(1e-9, FVector::ForwardVector); }

	inline FMore Painted(const FLinearColor& C, float Number = 0.f)
	{
		FMore M;
		M.B = FVector2D(C.R, C.G);
		M.D = FVector2D(C.B, 0);
		M.E = FVector2D(Number, 0);
		return M;
	}

	/** Four corners in a plane, facing away from Inside */
	inline void Plate(FBellyGeo& G, const FVector& A, const FVector& B, const FVector& D, const FVector& E, const FVector& Inside, EBellyLook Look, const FLinearColor& C, float Number = 0.f)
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
	inline void Tower(FBellyGeo& G, const FVector& At, double R0, double R1, double High, EBellyLook Look, const FLinearColor& C, bool bTop = true, int32 Sides = 18)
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

	const FQuat Straight = FQuat::Identity;

	/** A ball, or an egg. Q turns it */
	inline void Globe(FBellyGeo& G, const FVector& At, const FVector& R, EBellyLook Look, const FLinearColor& C, const FQuat& Q = FQuat::Identity, int32 Sides = 16)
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
	inline void Stick(FBellyGeo& G, const FVector& A, const FVector& B, double R, EBellyLook Look, const FLinearColor& C)
	{
		const FVector D = (B - A).GetSafeNormal();
		G.Box((A + B) * 0.5, FRotationMatrix::MakeFromXZ(D, FMath::Abs(D.Z) > 0.9 ? FVector::ForwardVector : FVector::UpVector).ToQuat(), FVector(FVector::Dist(A, B) * 0.5, R, R), Look, C);
	}

	/** Three corners, to be seen from both sides */
	inline void Rag(FBellyGeo& G, const FVector& A, const FVector& B, const FVector& D, const FLinearColor& C)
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

	/** Noise without a texture: -1..1, a bump is about as large as one */
	inline double Wave(const FVector& P, int32 Seed)
	{
		const FVector F(FMath::FloorToDouble(P.X), FMath::FloorToDouble(P.Y), FMath::FloorToDouble(P.Z)), T = P - F, K = T * T * (FVector(3.0) - T * 2.0);
		const auto At = [&](int32 x, int32 y, int32 z) { return Dice(Seed + (int32)(F.X + x) * 7 + (int32)(F.Y + y) * 131, (int32)(F.Z + z) * 17 + (int32)(F.X + x)) * 2.0 - 1.0; };
		const auto Row = [&](int32 y, int32 z) { return FMath::Lerp(At(0, y, z), At(1, y, z), K.X); };
		return FMath::Lerp(FMath::Lerp(Row(0, 0), Row(1, 0), K.Y), FMath::Lerp(Row(0, 1), Row(1, 1), K.Y), K.Z);
	}

	/** A hose along a way, R: how thick it is at every point. Top0, Top1: green of the colour at its beginning and its end */
	inline void Tube(FBellyGeo& G, const TArray<FVector>& Way, const TArray<double>& R, int32 Sides, EBellyLook Look, const FLinearColor& C, float Number = 0.f, float Top0 = 1.f, float Top1 = 1.f)
	{
		const int32 M = Way.Num(), First = G.V.Num();
		FMore Q = Painted(C, Number);
		FVector X(0.31, 0.17, 0.94);
		double Along = 0.0;
		for (int32 i = 0; i < M; ++i)
		{
			const int32 a = FMath::Max(0, i - 1), b = FMath::Min(M - 1, i + 1);
			const FVector D = (Way[b] - Way[a]).GetSafeNormal(1e-9, FVector::UpVector);
			X = (X - D * FVector::DotProduct(X, D)).GetSafeNormal(1e-6, FVector::CrossProduct(D, FVector(0.6, 0.8, 0.0)).GetSafeNormal());
			const FVector Y = FVector::CrossProduct(D, X);
			if (i) Along += FVector::Dist(Way[i], Way[i - 1]);
			const double Slope = (R[b] - R[a]) / FMath::Max(0.01, FVector::Dist(Way[a], Way[b]));
			Q.Top = FMath::Lerp(Top0, Top1, (float)i / FMath::Max(1, M - 1));
			for (int32 k = 0; k <= Sides; ++k)
			{
				const double A = UE_DOUBLE_TWO_PI * (k % Sides) / Sides;
				const FVector Nm = X * FMath::Cos(A) + Y * FMath::Sin(A);
				Q.A = FVector2D(2.0 * k / Sides - 1.0, Along);
				G.Add(Way[i] + Nm * R[i], (Nm - D * Slope).GetSafeNormal(), Look, Q);
			}
		}
		for (int32 i = 0; i + 1 < M; ++i) for (int32 k = 0; k < Sides; ++k) { const int32 a = First + i * (Sides + 1) + k; G.Quad(a, a + 1, a + Sides + 2, a + Sides + 1); }
	}

	/** Takes everything from the corner First and the triangle FirstI on, and lets a few thousand years pass */
	inline void Reform(FBellyGeo& G, int32 First, int32 FirstI, double Amount, double Size, int32 Seed)
	{
		for (int32 i = First; i < G.V.Num(); ++i) { const FVector P = G.V[i] / (100.0 * Size); G.V[i] += G.N[i] * ((Wave(P, Seed) * 0.7 + Wave(P * 2.3, Seed + 5) * 0.3) * Amount * 100.0); }
		// which way it looks now: what lies at the same place belongs together
		TMap<FIntVector, FVector> Sum;
		const auto Key = [&](int32 i) { return FIntVector(FMath::RoundToInt32(G.V[i].X * 0.5), FMath::RoundToInt32(G.V[i].Y * 0.5), FMath::RoundToInt32(G.V[i].Z * 0.5)); };
		for (int32 t = FirstI; t + 2 < G.I.Num(); t += 3)
		{
			const int32 a = G.I[t], b = G.I[t + 1], d = G.I[t + 2];
			FVector F = FVector::CrossProduct(G.V[b] - G.V[a], G.V[d] - G.V[a]);
			if (FVector::DotProduct(F, G.N[a] + G.N[b] + G.N[d]) < 0.0) F = -F;
			for (const int32 i : { a, b, d }) Sum.FindOrAdd(Key(i), FVector::ZeroVector) += F;
		}
		for (int32 i = First; i < G.V.Num(); ++i) if (const FVector* F = Sum.Find(Key(i))) G.N[i] = F->GetSafeNormal(1e-9, G.N[i]);
	}
}