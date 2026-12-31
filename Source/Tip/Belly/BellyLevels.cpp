#include "Belly/BellyLevels.h"

#include "Async/ParallelFor.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Tip.h"

namespace
{
	constexpr double Ds = 2.0;             // metres between two points of a ribbon

	double Ease(double K) { K = FMath::Clamp(K, 0.0, 1.0); return K * K * (3.0 - 2.0 * K); }
	/** One in the middle, nothing at both ends */
	double Bump(double D, double Long) { const double K = FMath::Abs(D) / FMath::Max(Long * 0.5, 0.01); return K >= 1.0 ? 0.0 : FMath::Square(FMath::Cos(K * UE_DOUBLE_HALF_PI)); }
	/** The short way round from B to A */
	double Apart(double A, double B, double Lap) { const double D = A - B; return D - Lap * FMath::RoundToDouble(D / Lap); }
	/** One between two places of the lap, nothing outside, and Soft metres to get from one to the other */
	double Within(double Way, double From, double To, double Lap, double Soft)
	{
		if (To < From) To += Lap;
		return Ease(((To - From) * 0.5 + Soft - FMath::Abs(Apart(Way, (From + To) * 0.5, Lap))) / Soft);
	}

	double Dice(int32 X, int32 Y, int32 Seed)
	{
		uint32 H = (uint32)X * 374761393u + (uint32)Y * 668265263u + (uint32)Seed * 1442695041u;
		H = (H ^ (H >> 13)) * 1274126177u;
		return ((H ^ (H >> 16)) & 0xffffffu) / 16777215.0;
	}

	double Noise(double X, double Y, int32 Seed)
	{
		const double Fx = FMath::FloorToDouble(X), Fy = FMath::FloorToDouble(Y);
		const int32 x = (int32)Fx, y = (int32)Fy;
		const auto Q = [](double T) { return T * T * T * (T * (T * 6.0 - 15.0) + 10.0); };
		const double A = Q(X - Fx), B = Q(Y - Fy);
		return FMath::Lerp(FMath::Lerp(Dice(x, y, Seed), Dice(x + 1, y, Seed), A), FMath::Lerp(Dice(x, y + 1, Seed), Dice(x + 1, y + 1, Seed), A), B);
	}

	/** Half on average, about 0.2 to 0.8 */
	double Rolling(double X, double Y, int32 Seed)
	{
		double S = 0.0, A = 0.5, F = 1.0;
		for (int32 i = 0; i < 5; ++i) { S += A * Noise(X * F, Y * F, Seed + i * 17); A *= 0.5; F *= 2.03; }
		return S / 0.96875;
	}

	/** Averages with the neighbours, round and round */
	void Blur(TArray<double>& V, int32 Reach, int32 Times, bool bLoop)
	{
		const int32 N = V.Num();
		TArray<double> O;
		for (int32 t = 0; t < Times; ++t)
		{
			O = V;
			for (int32 i = 0; i < N; ++i)
			{
				double S = 0.0;
				for (int32 k = -Reach; k <= Reach; ++k) S += O[bLoop ? (i + k + N * 4) % N : FMath::Clamp(i + k, 0, N - 1)];
				V[i] = S / (2 * Reach + 1);
			}
		}
	}

	/** The same loop, just as long, but nowhere tighter than a circle of so many metres: a wire that does not want to be bent any
	 *  further. Where it is wide enough already it stays where it was */
	void Loosen(TArray<FVector>& P, double Step, double Least)
	{
		const int32 N = P.Num();
		if (N < 100 || Least <= 0.0) return;
		TArray<FVector2D> Q, From, Off;
		for (const FVector& V : P) Q.Add(FVector2D(V.X, V.Y));
		From = Off = Q;
		// two places that are so far apart along a circle are so far apart as the crow flies. Anywhere closer, and it is too tight
		TArray<TPair<int32, double>> Reach;
		for (int32 k = 3; k * Step < UE_DOUBLE_HALF_PI * Least; k += FMath::Max(1, k / 3)) Reach.Add({ k, 2.0 * Least * FMath::Sin(k * Step / Least) });
		TArray<bool> Busy;
		constexpr int32 Rounds = 1600;
		for (int32 Round = 0; Round < Rounds; ++Round)
		{
			bool bAny = false;
			// first the big picture, at the end only what has to be
			const double Soft = FMath::Clamp(1.0 - Round / (Rounds * 0.7), 0.0, 1.0);
			Busy.Init(false, N);
			for (const TPair<int32, double>& R : Reach)
				for (int32 i = 0; i < N; ++i)
				{
					FVector2D& A = Q[(i - R.Key + N) % N];
					FVector2D& B = Q[(i + R.Key) % N];
					const FVector2D D = B - A;
					const double Far = D.Size();
					if (Far >= R.Value || Far < 0.01) continue;
					const FVector2D Push = D * ((R.Value - Far) / Far * 0.18);
					A -= Push;
					B += Push;
					if (Far < R.Value * 0.995) bAny = true;
				}
			// home, as far as it is let, and slowly: what moves aside in a corner has moved aside long before it
			for (int32 i = 0; i < N; ++i) Off[i] = Q[i] - From[i];
			for (int32 i = 0; i < N; ++i) Q[i] += (Off[(i + 10) % N] + Off[(i + N - 10) % N] - Off[i] * 2.0) * (0.12 * Soft) - Off[i] * (0.0025 * Soft);
			for (int32 Twice = 0; Twice < 3; ++Twice)
				for (int32 Odd = 0; Odd < 2; ++Odd)
					for (int32 i = Odd; i < N; i += 2)
					{
						FVector2D& A = Q[i];
						FVector2D& B = Q[(i + 1) % N];
						const FVector2D D = B - A;
						const double Far = D.Size(), K = Far > 0.01 ? (Far - Step) / Far * 0.5 : 0.0;
						A += D * K;
						B -= D * K;
					}
			if (!bAny && Soft <= 0.0) break;
		}
		// and no sharp points in between
		TArray<double> X, Y;
		for (const FVector2D& V : Q) { X.Add(V.X); Y.Add(V.Y); }
		Blur(X, 4, 2, true);
		Blur(Y, 4, 2, true);
		for (int32 i = 0; i < N; ++i) { P[i].X = X[i]; P[i].Y = Y[i]; }
	}

	FQuat Facing(const FVector& F, const FVector& Up) { return FRotationMatrix::MakeFromXZ(F, Up).ToQuat(); }
	double YawOf(const FVector& D) { return FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)); }

	constexpr double LandSlope = 0.11;
	/** The higher a ramp, the steeper its end */
	double RampOf(double Up) { return FMath::Clamp(0.10 + 0.045 * Up, 0.12, 0.21); }
}

// ------------------------------------------------------------------------------------------------ the lap

void FBellyTrack::Ring(const TCHAR* File, float Half, float InRise, float Lean)
{
	Half0 = Half;
	Rise = InRise;
	LeanMost = Lean;
	TArray<FString> Lines, W;
	FFileHelper::LoadFileToStringArray(Lines, *(FPaths::ProjectContentDir() / TEXT("Data/rings") / (FString(File) + TEXT(".txt"))));
	for (const FString& Line : Lines)
	{
		if (Line.IsEmpty() || Line[0] == TEXT('#')) continue;
		W.Reset();
		Line.ParseIntoArray(W, TEXT(" "));
		if (W.Num() >= 3) Raw.Add(FVector(FCString::Atod(*W[0]), FCString::Atod(*W[1]), FCString::Atod(*W[2])));
	}
	// without its file it is only round
	if (Raw.Num() < 8) { Raw.Reset(); for (int32 i = 0; i < 400; ++i) { const double A = i * UE_DOUBLE_TWO_PI / 400.0; Raw.Add(FVector(250.0 * FMath::Cos(A), 250.0 * FMath::Sin(A), 0.0)); } }
}

/** Directions from places: forward along the line, one-sided where there is a hole */
void FBellyTrack::Aim(FBellyRibbon& B) const
{
	TArray<FBellyRibbon::FPoint>& Q = B.Points;
	const int32 N = Q.Num();
	const auto At = [&](int32 i) { return B.bLoop ? (i + N) % N : FMath::Clamp(i, 0, N - 1); };
	for (int32 i = 0; i < N; ++i)
	{
		const bool bIn = B.bLoop || i > 0, bOut = B.bLoop || i + 1 < N;
		const bool bLip = !bOut || Q[i].bGap, bFar = !bIn || Q[At(i - 1)].bGap;
		FVector D;
		if (bLip && !bFar) D = (Q[i].P - Q[At(i - 1)].P) * 1.5 - (Q[At(i - 1)].P - Q[At(i - 2)].P) * 0.5;
		else if (bFar && !bLip) D = (Q[At(i + 1)].P - Q[i].P) * 1.5 - (Q[At(i + 2)].P - Q[At(i + 1)].P) * 0.5;
		else D = Q[At(i + 1)].P - Q[At(i - 1)].P;
		Q[i].F = D.GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector);
		Q[i].R = FVector::CrossProduct(Q[i].U, Q[i].F).GetSafeNormal();
		Q[i].U = FVector::CrossProduct(Q[i].F, Q[i].R);
	}
}

void FBellyTrack::Lay()
{
	// ---- a smooth curve through all the points, cut into equal pieces
	const int32 M = Raw.Num();
	TArray<FVector> Fine;
	TArray<double> At;
	double Sum = 0.0;
	for (int32 i = 0; i < M; ++i)
	{
		const FVector A = Raw[(i + M - 1) % M], B = Raw[i], C = Raw[(i + 1) % M], D = Raw[(i + 2) % M];
		for (int32 k = 0; k < 8; ++k)
		{
			const double T = k / 8.0;
			const FVector P = (B * 2.0 + (C - A) * T + (A * 2.0 - B * 5.0 + C * 4.0 - D) * (T * T) + (B * 3.0 - A - C * 3.0 + D) * (T * T * T)) * 0.5;
			if (Fine.Num()) Sum += FVector::Dist2D(P, Fine.Last());
			Fine.Add(P);
			At.Add(Sum);
		}
	}
	Sum += FVector::Dist2D(Fine.Last(), Fine[0]);
	Fine.Add(FVector(Fine[0]));
	At.Add(Sum);
	const int32 N = FMath::RoundToInt32(Sum / Ds);
	const double Step = Sum / N;
	L.Lap = Sum;
	TArray<FVector> P;
	TArray<double> Z, Curve, Bank, Wide;
	P.SetNum(N);
	Z.SetNum(N);
	Curve.SetNum(N);
	Bank.SetNum(N);
	Wide.SetNum(N);
	for (int32 i = 0, k = 0; i < N; ++i)
	{
		const double W = i * Step;
		while (k + 2 < Fine.Num() && At[k + 1] <= W) ++k;
		P[i] = FMath::Lerp(Fine[k], Fine[k + 1], (W - At[k]) / FMath::Max(At[k + 1] - At[k], 1e-9));
		Z[i] = P[i].Z * Rise;
	}
	Blur(Z, 7, 2, true);
	Loosen(P, Step, Tightest);

	// ---- hills by hand
	if (Wave.Num() > 1)
	{
		const int32 K = Wave.Num();
		const auto Way = [&](int32 i) { return Wave[(i + K) % K].X + (i < 0 ? -Sum : i >= K ? Sum : 0.0); };
		const auto High = [&](int32 i) { return Wave[(i + K) % K].Y; };
		// flat on top of every hill and at the bottom of every valley, so that nothing gets higher than it was told to
		const auto Slope = [&](int32 i) { const double A = (High(i) - High(i - 1)) / FMath::Max(Way(i) - Way(i - 1), 1.0), B = (High(i + 1) - High(i)) / FMath::Max(Way(i + 1) - Way(i), 1.0); return A * B <= 0.0 ? 0.0 : 2.0 * A * B / (A + B); };
		for (int32 i = 0; i < N; ++i)
		{
			const double W = i * Step;
			int32 k = -1;
			while (k + 1 < K && Way(k + 1) <= W) ++k;
			const double Long = Way(k + 1) - Way(k), T = (W - Way(k)) / FMath::Max(Long, 1e-6), T2 = T * T, T3 = T2 * T;
			Z[i] += High(k) * (2 * T3 - 3 * T2 + 1) + Slope(k) * Long * (T3 - 2 * T2 + T) + High(k + 1) * (3 * T2 - 2 * T3) + Slope(k + 1) * Long * (T3 - T2);
		}
		Blur(Z, 5, 2, true);
	}
	for (int32 i = 0; i < N; ++i) for (const FHill& H : Hills) Z[i] += H.Up * Bump(Apart(i * Step, H.Way, Sum), H.Long);

	// ---- how much it turns, and how much it leans because of that
	const auto Head = [&](int32 i) { const FVector D = P[(i + 1 + N) % N] - P[(i - 1 + N) % N]; return FMath::Atan2(D.Y, D.X); };
	for (int32 i = 0; i < N; ++i) Curve[i] = FMath::FindDeltaAngleRadians(Head(i - 3), Head(i + 3)) / (6.0 * Step);
	Blur(Curve, 2, 2, true);
	for (int32 i = 0; i < N; ++i)
	{
		const double W = i * Step, K = Curve[i] * 40.0;
		Bank[i] = LeanMost * K / FMath::Sqrt(1.0 + K * K);
		Wide[i] = Half0 * (1.0 + Roomy * FMath::Clamp((FMath::Abs(K) - 0.35) / 0.9, 0.0, 1.0));
		for (const FRange& R : Leans) Bank[i] = FMath::Lerp(Bank[i], (double)R.Value, Within(W, R.From, R.To, Sum, 26.0));
		for (const FRange& R : Wides) Wide[i] = FMath::Lerp(Wide[i], (double)R.Value, Within(W, R.From, R.To, Sum, 30.0));
		for (const FBellyKick& K1 : Kicks) Bank[i] *= 1.0 - Within(W, K1.At - 8.0, K1.At + K1.Gap + 14.0, Sum, 26.0);
	}
	Blur(Bank, 6, 3, true);
	Blur(Wide, 8, 3, true);

	// ---- ramps and holes
	TArray<bool> Holes;
	Holes.Init(false, N);
	for (const FBellyKick& K : Kicks)
	{
		const int32 Lip = FMath::RoundToInt32(K.At / Step), Long = FMath::Max(1, FMath::RoundToInt32(K.Gap / Step));
		const double Run = 2.0 * K.Up / RampOf(K.Up), Out = FMath::Max(14.0, 2.0 * K.Land / LandSlope);
		for (int32 i = 0; i * Step < Run; ++i) Z[(Lip - i + N) % N] += K.Up * FMath::Square(1.0 - i * Step / Run);
		for (int32 i = 1; i < Long; ++i) Z[(Lip + i) % N] += FMath::Lerp(K.Up, K.Land, (double)i / Long);
		for (int32 i = 0; i * Step < Out; ++i) Z[(Lip + Long + i) % N] += K.Land * FMath::Square(1.0 - i * Step / Out);
		for (int32 i = 0; i < Long; ++i) Holes[(Lip + i) % N] = true;
	}

	FBellyRibbon& B = L.Ribbons.AddDefaulted_GetRef();
	B.bLoop = true;
	B.Points.SetNum(N);
	for (int32 i = 0; i < N; ++i)
	{
		FBellyRibbon::FPoint& Q = B.Points[i];
		Q.P = FVector(P[i].X, P[i].Y, Z[i]);
		Q.bGap = Holes[i];
		Q.Half = (float)Wide[i];
		Q.RailL = Q.RailR = 0.9f;
		Q.Kerb = FMath::Abs(Curve[i]) > 0.0105 ? (Curve[i] > 0.0 ? 1.f : -1.f) : 0.f;
		Q.Way = i * Step;
		// to the right it leans to the right
		const double A = FMath::DegreesToRadians(Bank[i]), H = Head(i);
		Q.U = FVector(-FMath::Sin(H) * FMath::Sin(A), FMath::Cos(H) * FMath::Sin(A), FMath::Cos(A));
	}
	Aim(B);
}

// ------------------------------------------------------------------------------------------------ ways to cut it short


int32 FBellyTrack::Cut(const TCHAR* Name, float From, float To, float Half, std::initializer_list<FBellyKick> Jumps, float Arch)
{
	const FBellySpot A0 = BellySim::OnWay(L, From), B0 = BellySim::OnWay(L, To);
	const FVector2D Fa = FVector2D(A0.F.X, A0.F.Y).GetSafeNormal(), Fb = FVector2D(B0.F.X, B0.F.Y).GetSafeNormal(), Ra(-Fa.Y, Fa.X), Rb(-Fb.Y, Fb.X);
	const FBellyRibbon& Lap = L.Ribbons[0];
	const int32 N = Lap.Points.Num();
	const double Step = L.Lap / N;

	double Bow = 1.0;
	const auto Draw = [&](double Ua, double Ub)
	{
		const FVector2D A = FVector2D(A0.C.X, A0.C.Y) + Ra * Ua, B = FVector2D(B0.C.X, B0.C.Y) + Rb * Ub;
		const double M = FVector2D::Distance(A, B) * Bow;
		TArray<FVector2D> Out;
		double Sum = 0.0;
		FVector2D Last = A;
		Out.Add(A);
		for (int32 i = 1; i <= 2000; ++i)
		{
			const double T = i / 2000.0, T2 = T * T, T3 = T2 * T;
			const FVector2D Q = A * (2 * T3 - 3 * T2 + 1) + Fa * (M * (T3 - 2 * T2 + T)) + B * (3 * T2 - 2 * T3) + Fb * (M * (T3 - T2));
			Sum += FVector2D::Distance(Q, Last);
			Last = Q;
			if (Sum >= Ds) { Out.Add(Q); Sum -= Ds; }
		}
		return Out;
	};
	/** The tightest bend between two of its points */
	const auto Bent = [](const TArray<FVector2D>& Q, int32 a, int32 b)
	{
		double Most = 0.0;
		for (int32 i = FMath::Max(a, 3); i <= FMath::Min(b, Q.Num() - 4); ++i)
		{
			const FVector2D U = Q[i] - Q[i - 3], V = Q[i + 3] - Q[i];
			Most = FMath::Max(Most, FMath::Abs(FMath::Atan2(U.X * V.Y - U.Y * V.X, U.X * V.X + U.Y * V.Y)) / (0.5 * (U.Size() + V.Size())));
		}
		return Most;
	};
	/** Where a point is on the lap, looking only near a place that is known */
	const auto Near = [&](const FVector2D& P, double Guess, double& W, double& U)
	{
		const int32 g = FMath::RoundToInt32(Guess / Step);
		double Best = 1e18;
		for (int32 k = g - 12; k <= g + 12; ++k)
		{
			const FBellyRibbon::FPoint& Q = Lap.Points[(k % N + N) % N];
			const double D = FMath::Square(P.X - Q.P.X) + FMath::Square(P.Y - Q.P.Y);
			if (D >= Best) continue;
			Best = D;
			const FVector2D F = FVector2D(Q.F.X, Q.F.Y).GetSafeNormal(), O(P.X - Q.P.X, P.Y - Q.P.Y);
			const double S = O.X * F.X + O.Y * F.Y;
			W = k * Step + S;
			U = O.Y * F.X - O.X * F.Y;
		}
	};
	const auto HalfAt = [&](double W) { return (double)Lap.Points[(FMath::RoundToInt32(W / Step) % N + N) % N].Half; };
	/** Follows it from one end until it has left the lap. Gives back the side on which it did */
	const auto Follow = [&](const TArray<FVector2D>& Q, bool bBack, double Clear, TArray<FVector2D>& Where, int32& End)
	{
		double W = bBack ? To : From, U = 0.0;
		Where.Reset();
		for (int32 k = 0; k < Q.Num(); ++k)
		{
			const FVector2D& P = Q[bBack ? Q.Num() - 1 - k : k];
			Near(P, W + (k ? (bBack ? -Ds : Ds) : 0.0), W, U);
			Where.Add(FVector2D(W, U));
			if (FMath::Abs(U) >= HalfAt(W) + Clear) { End = k; return U > 0.0 ? 1.0 : -1.0; }
		}
		End = Q.Num() - 1;
		return 0.0;
	};

	TArray<FVector2D> Q = Draw(0.0, 0.0), InA, InB;
	int32 Ja = 0, Jb = 0;
	const double SideA = Follow(Q, false, 0.0, InA, Ja), SideB = Follow(Q, true, 0.0, InB, Jb);
	const double Oa = SideA * (HalfAt(From) - Half), Ob = SideB * (HalfAt(To) - Half);
	{
		// as gentle as it can be
		double Best = 1e9, Got = 1.0;
		for (Bow = 0.7; Bow < 2.0; Bow += 0.1) { const TArray<FVector2D> W = Draw(Oa, Ob); if (const double B = Bent(W, 0, W.Num()); B < Best) { Best = B; Got = Bow; } }
		Bow = Got;
	}
	Q = Draw(Oa, Ob);
	Follow(Q, false, Half + 0.4, InA, Ja);
	Follow(Q, true, Half + 0.4, InB, Jb);
	Jb = Q.Num() - 1 - Jb;
	const int32 Index = L.Ribbons.Num();
	if (SideA == 0.0 || SideB == 0.0 || Jb - Ja < 10) { UE_LOG(LogTemp, Error, TEXT("Belly: the cut %s never leaves the lap"), Name); Left.Add(0.0); Lips.Add(0.0); L.Ribbons.AddDefaulted_GetRef().Name = Name; return Index; }

	// ---- on the lap it lies flat on it, a finger above; in between it does what it wants
	FBellyRibbon C;
	C.Name = Name;
	C.Points.SetNum(Q.Num());
	const auto OnLap = [&](const FVector2D& At, FBellyRibbon::FPoint& O)
	{
		const double H = HalfAt(At.X), U = FMath::Clamp(At.Y, -H + 0.1, H - 0.1);
		const FBellySpot S = BellySim::OnWay(L, At.X, U);
		O.P = S.C + S.R * (At.Y - S.U) + S.N * 0.03;
		O.U = S.N;
		O.Way = At.X;
	};
	for (int32 k = 0; k <= Ja; ++k) OnLap(InA[k], C.Points[k]);
	for (int32 k = Jb; k < Q.Num(); ++k) OnLap(InB[Q.Num() - 1 - k], C.Points[k]);
	const double Long = (Jb - Ja) * Ds, Za = C.Points[Ja].P.Z, Zb = C.Points[Jb].P.Z, Sa = (Za - C.Points[FMath::Max(0, Ja - 3)].P.Z) / (3.0 * Ds) * Long, Sb = (C.Points[FMath::Min(Q.Num() - 1, Jb + 3)].P.Z - Zb) / (3.0 * Ds) * Long;
	const FVector Ua = C.Points[Ja].U, Ub = C.Points[Jb].U;
	for (int32 k = Ja + 1; k < Jb; ++k)
	{
		const double T = (double)(k - Ja) / (Jb - Ja), T2 = T * T, T3 = T2 * T;
		FBellyRibbon::FPoint& O = C.Points[k];
		O.P.Z = Za * (2 * T3 - 3 * T2 + 1) + Sa * (T3 - 2 * T2 + T) + Zb * (3 * T2 - 2 * T3) + Sb * (T3 - T2) + Arch * 4.0 * T * (1.0 - T);
		O.U = (FVector::UpVector + (Ua - FVector::UpVector) * (1.0 - Ease((k - Ja) * Ds / 14.0)) + (Ub - FVector::UpVector) * (1.0 - Ease((Jb - k) * Ds / 14.0))).GetSafeNormal();
		O.Way = FMath::Lerp(C.Points[Ja].Way, C.Points[Jb].Way, T);
	}
	for (int32 k = 0; k < Q.Num(); ++k)
	{
		FBellyRibbon::FPoint& O = C.Points[k];
		O.P.X = Q[k].X;
		O.P.Y = Q[k].Y;
		O.Half = Half;
	}
	double First = -1.0;
	for (const FBellyKick& J : Jumps)
	{
		const int32 Hole = FMath::Max(1, FMath::RoundToInt32(J.Gap / Ds));
		const int32 Lip = FMath::Clamp(Ja + FMath::RoundToInt32(J.At / Ds), Ja + 1, FMath::Max(Ja + 1, Jb - Hole - 2));
		if (First < 0.0) First = (Lip - Ja) * Ds;
		const double Run = 2.0 * J.Up / RampOf(J.Up), Out = FMath::Max(14.0, 2.0 * J.Land / LandSlope);
		for (int32 i = 0; i * Ds < Run && Lip - i > Ja; ++i) C.Points[Lip - i].P.Z += J.Up * FMath::Square(1.0 - i * Ds / Run);
		for (int32 i = 1; i < Hole && Lip + i < Jb; ++i) C.Points[Lip + i].P.Z += FMath::Lerp(J.Up, J.Land, (double)i / Hole);
		for (int32 i = 0; i * Ds < Out && Lip + Hole + i < Jb; ++i) C.Points[Lip + Hole + i].P.Z += J.Land * FMath::Square(1.0 - i * Ds / Out);
		for (int32 i = 0; i < Hole && Lip + i < Jb; ++i) C.Points[Lip + i].bGap = true;
	}
	Aim(C);

	// ---- barriers: its own begin where it leaves the ice of the lap, and there the lap has a hole in its own
	const auto Rails = [&](int32 k, const FVector2D& At, double Side)
	{
		const double H = HalfAt(At.X), U = FMath::Abs(At.Y);
		// it is there a little earlier than the hole in the other one: nobody slips out between the two
		(Side > 0.0 ? C.Points[k].RailR : C.Points[k].RailL) = U + Half > H - 0.9 ? 0.8f : 0.f;
		(Side > 0.0 ? C.Points[k].RailL : C.Points[k].RailR) = U - Half > H - 0.1 ? 0.8f : 0.f;
		if (U + Half > H + 0.1 && U - Half < H + 0.2)
			for (int32 m = FMath::FloorToInt32((At.X - 1.5) / Step); m <= FMath::CeilToInt32((At.X + 1.5) / Step); ++m)
				(Side > 0.0 ? L.Ribbons[0].Points[(m % N + N) % N].RailR : L.Ribbons[0].Points[(m % N + N) % N].RailL) = 0.f;
	};
	for (int32 k = 0; k <= Ja; ++k) Rails(k, InA[k], SideA);
	for (int32 k = Jb; k < Q.Num(); ++k) Rails(k, InB[Q.Num() - 1 - k], SideB);
	for (int32 k = Ja + 1; k < Jb; ++k) C.Points[k].RailL = C.Points[k].RailR = 0.8f;
	for (int32 k = 0; k < Q.Num(); ++k) if (C.Points[k].bGap) { C.Points[k].RailL = C.Points[k].RailR = 0.f; if (k + 1 < Q.Num()) C.Points[k + 1].RailL = C.Points[k + 1].RailR = 0.f; }
	C.From = C.Points[Ja].Way;
	C.To = C.Points[Jb].Way;

	// ---- how fast one has to be: thrown off the lip with a hop, it has to come down behind the hole
	for (int32 k = 0; k + 1 < Q.Num(); ++k)
	{
		if (!C.Points[k].bGap || (k > 0 && C.Points[k - 1].bGap)) continue;
		int32 e = k;
		while (e + 1 < Q.Num() && C.Points[e].bGap) ++e;
		const FVector To1 = C.Points[e].P - C.Points[k].P;
		const double Far = To1.Size2D() + 0.6, Up = C.Points[k].F.Z / FMath::Max(C.Points[k].F.Size2D(), 0.1);
		for (double V = 6.0; V < 90.0; V += 0.5) { const double T = Far / V; if (Up * Far + BellySim::HopUp * T - 0.5 * BellySim::Gravity * T * T >= To1.Z) { C.Needs = FMath::Max(C.Needs, (float)V); break; } }
	}
	Left.Add(Ja * Ds);
	Lips.Add(FMath::Max(First, 0.0));
	L.Ribbons.Add(MoveTemp(C));
	return Index;
}

// ------------------------------------------------------------------------------------------------ the land

void FBellyTrack::Country(const FCountry& C)
{
	// ---- the lowest place of all is so high above the sea
	double Low = 1e9;
	for (const FBellyRibbon& B : L.Ribbons) for (const FBellyRibbon::FPoint& Q : B.Points) Low = FMath::Min(Low, Q.P.Z);
	FBox2D All(ForceInit);
	for (FBellyRibbon& B : L.Ribbons) for (FBellyRibbon::FPoint& Q : B.Points) { Q.P.Z += C.Sea - Low; All += FVector2D(Q.P.X, Q.P.Y); }

	FBellyLand& G = L.Land;
	G.Cell = 7.0;
	G.Low = All.Min - FVector2D(C.Margin, C.Margin);
	G.W = FMath::CeilToInt32((All.Max.X - All.Min.X + 2.0 * C.Margin) / G.Cell) + 1;
	G.H = FMath::CeilToInt32((All.Max.Y - All.Min.Y + 2.0 * C.Margin) / G.Cell) + 1;
	G.Z.Init(0.f, G.W * G.H);

	struct FNear { float Far = 1e6f, Cap = 1e6f, Least = -1e6f, Dam = -1e6f; double Sum = 0.0, All = 0.0; };
	TArray<FNear> Near;
	Near.SetNum(G.W * G.H);
	constexpr double Reach = 110.0;
	for (const FBellyRibbon& B : L.Ribbons)
		for (const FBellyRibbon::FPoint& Q : B.Points)
		{
			const int32 X0 = FMath::Max(0, FMath::CeilToInt32((Q.P.X - Reach - G.Low.X) / G.Cell)), X1 = FMath::Min(G.W - 1, FMath::FloorToInt32((Q.P.X + Reach - G.Low.X) / G.Cell));
			const int32 Y0 = FMath::Max(0, FMath::CeilToInt32((Q.P.Y - Reach - G.Low.Y) / G.Cell)), Y1 = FMath::Min(G.H - 1, FMath::FloorToInt32((Q.P.Y + Reach - G.Low.Y) / G.Cell));
			// below the lower one of its two edges
			const double Edge = Q.P.Z - FMath::Abs(Q.R.Z) * Q.Half - 2.4;
			for (int32 y = Y0; y <= Y1; ++y) for (int32 x = X0; x <= X1; ++x)
			{
				FNear& K = Near[y * G.W + x];
				const double D2 = FMath::Square(G.Low.X + x * G.Cell - Q.P.X) + FMath::Square(G.Low.Y + y * G.Cell - Q.P.Y), D = FMath::Sqrt(D2), Off = FMath::Max(0.0, D - Q.Half - 9.0), W = 1.0 / FMath::Square(D2 + 60.0);
				if (D > Reach) continue;
				K.Far = FMath::Min(K.Far, (float)D);
				K.Cap = FMath::Min(K.Cap, (float)(Edge + Off * 0.75 + Off * Off * 0.004));
				float& Low1 = B.bLoop ? K.Dam : K.Least;
				Low1 = FMath::Max(Low1, (float)(Edge - 2.5 - Off * 0.45 - Off * Off * 0.012));
				K.Sum += W * Q.P.Z;
				K.All += W;
			}
		}

	// ---- holes in the track are there for a reason: something runs through
	struct FGorge { FVector P, R; double Long; };
	TArray<FGorge> Gorges;
	for (const FBellyRibbon& B : L.Ribbons)
		for (int32 i = 0; i < B.Pieces(); ++i)
		{
			if (!B.Points[i].bGap || (i > 0 && B.Points[i - 1].bGap)) continue;
			int32 e = i;
			while (e < B.Points.Num() - 1 && B.Points[e].bGap) ++e;
			Gorges.Add({ (B.Points[i].P + B.Points[e].P) * 0.5, B.Points[i].R, FVector::Dist2D(B.Points[i].P, B.Points[e].P) });
		}

	struct FFew { double X, Y, Z; };
	TArray<FFew> Few;
	for (int32 i = 0; i < L.Ribbons[0].Points.Num(); i += 12) { const FVector& P = L.Ribbons[0].Points[i].P; Few.Add({ P.X, P.Y, P.Z }); }

	TArray<FFew> Wet;
	for (const FRange& W : Lakes) { const FBellySpot S = BellySim::OnWay(L, W.From); const FVector P = S.C + S.R * W.To; Wet.Add({ P.X, P.Y, W.Value }); }

	ParallelFor(G.H, [&](int32 y)
	{
		for (int32 x = 0; x < G.W; ++x)
		{
			const double X = G.Low.X + x * G.Cell, Y = G.Low.Y + y * G.Cell;
			const FNear& K = Near[y * G.W + x];
			double Sum = 0.0, Al = 0.0;
			for (const FFew& F : Few) { const double W = 1.0 / FMath::Square(FMath::Square(X - F.X) + FMath::Square(Y - F.Y) + 2500.0); Sum += W * F.Z; Al += W; }
			const double Far = Sum / Al, Close = K.All > 0.0 ? K.Sum / K.All - 3.0 : Far, D = K.Far < 1e5f ? K.Far : 200.0;
			const double Away = Ease((D - 16.0) / 170.0), Big = Rolling(X / 330.0, Y / 330.0, C.Seed) - 0.42, Small = Rolling(X / 74.0, Y / 74.0, C.Seed + 50) - 0.5;
			double Z = FMath::Lerp(Close, Far - 1.0, Ease((D - 30.0) / 80.0)) + Away * C.Hills * 3.2 * Big + (0.25 + 0.75 * Away) * C.Rough * 9.0 * Small;
			// into the sea at the rim
			const double Rim = FMath::Min(FMath::Min((double)x, (double)(G.W - 1 - x)), FMath::Min((double)y, (double)(G.H - 1 - y))) * G.Cell;
			Z = FMath::Lerp(-24.0, Z, Ease((Rim + 40.0 * Small) / 190.0));
			Z = FMath::Max(Z, (double)K.Least);
			for (const FFew& W : Wet) Z = FMath::Lerp(Z, -7.0, Ease((W.Z - FMath::Sqrt(FMath::Square(X - W.X) + FMath::Square(Y - W.Y)) + 30.0 * Small) / 28.0));
			Z = FMath::Max(Z, (double)K.Dam);
			Z = FMath::Min(Z, (double)K.Cap);
			for (const FGorge& O : Gorges)
			{
				const FVector To(X - O.P.X, Y - O.P.Y, 0.0);
				const double Side = FVector::DotProduct(To, O.R), On = FMath::Sqrt(FMath::Max(0.0, To.SizeSquared2D() - Side * Side));
				if (FMath::Abs(Side) > 90.0 || On > 60.0) continue;
				const double Wide = O.Long * 0.5 + 3.0 + 0.10 * FMath::Abs(Side), Deep = 16.0 * (1.0 - Ease((FMath::Abs(Side) - 35.0) / 55.0));
				Z = FMath::Min(Z, O.P.Z - 2.0 - Deep * (1.0 - Ease((On - Wide) / 7.0)) + FMath::Max(0.0, On - Wide - 7.0) * 3.0);
			}
			G.Of(x, y) = (float)Z;
		}
	});

	// ---- trees, where there is room
	const double Every = 8.0;
	const int32 Tx = (int32)((All.Max.X - All.Min.X + 300.0) / Every), Ty = (int32)((All.Max.Y - All.Min.Y + 300.0) / Every);
	for (int32 y = 0; y < Ty; ++y) for (int32 x = 0; x < Tx; ++x)
	{
		const double X = All.Min.X - 150.0 + (x + 0.15 + 0.7 * Dice(x, y, C.Seed + 7)) * Every, Y = All.Min.Y - 150.0 + (y + 0.15 + 0.7 * Dice(x, y, C.Seed + 8)) * Every;
		if (Rolling(X / 120.0, Y / 120.0, C.Seed + 90) > 0.28 + 0.44 * C.Forest || Dice(x, y, C.Seed + 9) > 0.35 + 0.65 * C.Forest) continue;
		const int32 Gx = FMath::RoundToInt32((X - G.Low.X) / G.Cell), Gy = FMath::RoundToInt32((Y - G.Low.Y) / G.Cell);
		if (Gx < 1 || Gy < 1 || Gx >= G.W - 1 || Gy >= G.H - 1) continue;
		const float Far = Near[Gy * G.W + Gx].Far;
		if (Far < Half0 + 9.f || Far > 150.f) continue;
		const double Z = G.At(X, Y), Steep = FMath::Max(FMath::Abs(G.Of(Gx + 1, Gy) - G.Of(Gx - 1, Gy)), FMath::Abs(G.Of(Gx, Gy + 1) - G.Of(Gx, Gy - 1))) / (2.0 * G.Cell);
		if (Z < 1.2 || Steep > 0.9) continue;
		L.Trees.Add({ FVector(X, Y, Z - 0.3), (float)FMath::Lerp(4.5, 10.5, FMath::Square(Dice(x, y, C.Seed + 11))), (int32)(Dice(x, y, C.Seed + 12) * 4.0) });
	}
}

// ------------------------------------------------------------------------------------------------ things on it

FBellySpot FBellyTrack::Spot(float Way, float Side, int32 Cut) const
{
	if (Cut <= 0) return BellySim::OnWay(L, Way, Side);
	const FBellyRibbon& B = L.Ribbons[Cut];
	if (B.Points.Num() < 2) return FBellySpot();
	const double At = FMath::Clamp((Left[Cut - 1] + Way) / Ds, 0.0, B.Points.Num() - 1.001);
	const int32 i = (int32)At;
	return BellySim::OnWay(L, FMath::Lerp(B.Points[i].Way, B.Points[i + 1].Way, At - i), Side, Cut);
}

void FBellyTrack::Pad(float Way, float Side, float Push, int32 Cut)
{
	const FBellySpot S = Spot(Way, Side, Cut);
	FBellyZone& Z = L.Zones.AddDefaulted_GetRef();
	Z.Kind = EBellyZone::Boost;
	Z.At = S.C + S.N * 0.4;
	Z.Rot = Facing(S.F, S.N);
	Z.Half = FVector(3.2, 1.7, 0.9);
	Z.Push = S.F * Push;
	Z.Way = S.Way;
}

void FBellyTrack::Strips()
{
	for (const FBellyKick& K : Kicks)
	{
		const double Run = 2.0 * K.Up / RampOf(K.Up);
		const FBellySpot S = Spot(K.At - Run - 5.0), Lip = Spot(K.At - 0.5), Far = Spot(K.At + K.Gap + 1.0);
		// without a jump, and with something to spare
		double Need = 12.0;
		for (; Need < 60.0; Need += 0.5) { const double X = K.Gap + 1.5, T = X / Need; if (Lip.F.Z / FMath::Max(Lip.F.Size2D(), 0.1) * X - 0.5 * BellySim::Gravity * T * T >= Far.C.Z - Lip.C.Z) break; }
		FBellyZone& Z = L.Zones.AddDefaulted_GetRef();
		Z.Kind = EBellyZone::Boost;
		Z.At = S.C + S.N * 2.0;
		Z.Rot = Facing(S.F, S.N);
		Z.Half = FVector(2.6, S.Half, 3.0);
		Z.Push = S.F * 3.0;
		Z.Least = (float)FMath::Sqrt(Need * Need * 1.12 + 2.0 * BellySim::Gravity * FMath::Max(0.0, Lip.C.Z - S.C.Z));
		Z.Way = S.Way;
	}
}

void FBellyTrack::Beans(float Way, float Side, int32 Cut)
{
	const FBellySpot S = Spot(Way, Side, Cut);
	FBellyZone& Z = L.Zones.AddDefaulted_GetRef();
	Z.Kind = EBellyZone::Beans;
	Z.At = S.C + S.N * 0.75;
	Z.Rot = Facing(S.F, S.N);
	Z.Half = FVector(0.9, 1.15, 1.3);
	Z.Way = S.Way;
}

void FBellyTrack::Fish(float Way, float Side, float Up, int32 Cut)
{
	const FBellySpot S = Spot(Way, Side, Cut);
	FBellyZone& Z = L.Zones.AddDefaulted_GetRef();
	Z.Kind = EBellyZone::Fish;
	Z.At = S.C + S.N * Up;
	Z.Rot = Facing(S.F, S.N);
	Z.Half = FVector(1.2, 1.2, 1.2);
	Z.Way = S.Way;
}

void FBellyTrack::Wind(float Way, float Long, float Side, float Every, float Phase)
{
	// a corner would be cut off by a box, so it takes several
	const int32 N = FMath::Max(1, FMath::RoundToInt32(Long / 24.f));
	for (int32 i = 0; i < N; ++i)
	{
		const FBellySpot S = Spot(Way + (i + 0.5f) * Long / N);
		FBellyZone& Z = L.Zones.AddDefaulted_GetRef();
		Z.Kind = EBellyZone::Wind;
		Z.At = S.C + S.N * 3.0;
		Z.Rot = Facing(S.F, S.N);
		Z.Half = FVector(Long / N * 0.5, S.Half + 2.0, 6.0);
		Z.Push = S.R * Side;
		Z.Every = Every;
		Z.Phase = Phase;
		Z.Way = S.Way;
	}
}

void FBellyTrack::Seal(float Way, float Side)
{
	const FBellySpot S = Spot(Way, Side);
	FBellyPart& Q = L.Parts.AddDefaulted_GetRef();
	Q.Half = FVector(0.85, 0.85, 0.85);
	Q.At = S.C + S.N * 0.45;
	Q.Rot = Facing((S.F * -1.0 + S.R * (Side > 0.f ? -0.4 : 0.4)).GetSafeNormal(), S.N);
	Q.Punch = 3.f;
	Q.Model = TEXT("seal");
	Q.ModelShift = FVector(0, 0, -0.45);
	Q.ModelScale = 1.25f;
}

void FBellyTrack::Orca(float Way, float High, float Every, float Phase)
{
	const FBellySpot S = Spot(Way);
	FBellyPart& Q = L.Parts.AddDefaulted_GetRef();
	Q.Half = FVector(1.15, 1.15, 1.15);
	Q.At = S.C - FVector(0, 0, 9.0);
	Q.Move.bLeap = true;
	Q.Move.Slide = S.R * (S.Half + 9.0) + FVector(0, 0, High + 9.0);
	Q.Move.Slide.Z = High + 9.0;
	Q.Move.Every = Every;
	Q.Move.Phase = Phase;
	Q.Punch = 5.f;
	Q.Model = TEXT("orca");
}

void FBellyTrack::Slider(const TCHAR* Model, float Way, float Radius, float Far, float Every, float Phase, float Scale)
{
	const FBellySpot S = Spot(Way);
	FBellyPart& Q = L.Parts.AddDefaulted_GetRef();
	Q.Half = FVector(Radius, Radius, Radius);
	Q.At = S.C + S.N * Radius;
	Q.Rot = Facing(S.F * -1.0, S.N);
	Q.Move.Slide = S.R * Far;
	Q.Move.Every = Every;
	Q.Move.Phase = Phase;
	Q.Punch = 3.f;
	Q.Model = Model;
	Q.ModelScale = Scale;
	Q.ModelShift = FVector(0, 0, -Radius);
}

void FBellyTrack::Stand(float Way, float Side, float Long, int32 Rows)
{
	const FBellySpot S = Spot(Way);
	const FVector Out = FVector(S.R.X, S.R.Y, 0.0).GetSafeNormal() * (Side > 0.f ? 1.0 : -1.0);
	L.Stands.Add({ S.C + Out * (S.Half + 5.5) + FVector(0, 0, 0.3), (float)YawOf(Out * -1.0), Long, Rows });
}

bool FBellyTrack::Mark(const TCHAR* Kind, float From, float To, float Far, float Size, float Tall, float Mound)
{
	FBellyLand& G = L.Land;
	const auto RoomAt = [&](const FVector& At)
	{
		double Room = 1e9;
		for (const FBellyRibbon& B : L.Ribbons) for (int32 i = 0; i < B.Points.Num(); i += 2) Room = FMath::Min(Room, FVector::Dist2D(B.Points[i].P, At) - B.Points[i].Half - 1.0);
		for (const FBellyLevel::FMark& M : L.Marks) Room = FMath::Min(Room, FVector::Dist2D(M.At, At) - M.Size);
		return Room;
	};
	// ---- how much of it does one see from the lap?
	struct FEye { FVector P, F; };
	TArray<FEye> Eyes;
	for (double W = 0.0; W < L.Lap; W += 30.0) { const FBellySpot S = Spot((float)W); Eyes.Add({ S.C + FVector(0, 0, 2.0), S.F }); }
	const auto Seen = [&](const FVector& Foot)
	{
		const FVector Top = Foot + FVector(0, 0, Tall * 0.72);
		double Sum = 0.0;
		for (const FEye& E : Eyes)
		{
			const FVector D = Top - E.P;
			const double Long = D.Size();
			if (Long > 900.0 || FVector::DotProduct(D, E.F) < 0.77 * Long) continue;
			bool bFree = true;
			for (double K = 0.06; K < 0.9 && bFree; K += FMath::Max(0.03, 9.0 / Long)) { const FVector Q = E.P + D * K; bFree = G.At(Q.X, Q.Y) + 2.5 < Q.Z; }
			if (bFree) Sum += FMath::Min(0.4, Tall / Long);
		}
		return Sum;
	};
	struct FTry { FVector At = FVector::ZeroVector, Out = FVector::ForwardVector; double Room = 0.0, Score = -1.0; };
	TArray<FTry> Tries;
	for (double W = From; W <= To; W += 45.0) for (const double Sg : { -1.0, 1.0 })
	{
		const FBellySpot S = Spot((float)W);
		const FVector Out = FVector(S.R.X, S.R.Y, 0.0).GetSafeNormal() * Sg;
		for (double D = Far; D < Far + 130.0; D += 18.0) { FTry& T = Tries.AddDefaulted_GetRef(); T.At = S.C + Out * D; T.Out = Out; }
	}
	ParallelFor(Tries.Num(), [&](int32 i)
	{
		FTry& T = Tries[i];
		const double Base = G.At(T.At.X, T.At.Y);
		if (Base < 2.0) return;
		T.Room = RoomAt(T.At);
		if (T.Room < Size + 7.0) return;
		T.At.Z = Base + Mound;
		T.Score = Seen(T.At);
	}, EParallelForFlags::Unbalanced);
	const FTry* Best = nullptr;
	for (const FTry& T : Tries) if (T.Score >= 0.0 && (!Best || T.Score > Best->Score)) Best = &T;
	if (!Best) { UE_LOG(LogTip, Warning, TEXT("level %d: no room for a %s"), L.Number, Kind); return false; }
	// ---- its hill
	const FVector At = Best->At;
	const double Foot = FMath::Min(Size * 2.6, Best->Room - 3.0);
	if (Mound > 0.f)
	{
		for (int32 y = FMath::Max(0, (int32)((At.Y - Foot - G.Low.Y) / G.Cell)); y <= FMath::Min(G.H - 1, (int32)((At.Y + Foot - G.Low.Y) / G.Cell) + 1); ++y)
			for (int32 x = FMath::Max(0, (int32)((At.X - Foot - G.Low.X) / G.Cell)); x <= FMath::Min(G.W - 1, (int32)((At.X + Foot - G.Low.X) / G.Cell) + 1); ++x)
			{
				const double Away = FMath::Sqrt(FMath::Square(G.Low.X + x * G.Cell - At.X) + FMath::Square(G.Low.Y + y * G.Cell - At.Y));
				const double K = Ease((Foot - Away) / FMath::Max(4.0, Foot - Size * 0.8)), Z = G.Of(x, y);
				G.Of(x, y) = (float)FMath::Lerp(Z, FMath::Max(Z, At.Z), K);
			}
	}
	L.Trees.RemoveAll([&](const FBellyLevel::FTree& T) { return FVector::Dist2D(T.At, At) < Size + 2.5; });
	if (Mound > 0.f) for (FBellyLevel::FTree& T : L.Trees) if (FVector::Dist2D(T.At, At) < Foot + 8.0) T.At.Z = G.At(T.At.X, T.At.Y) - 0.3;
	L.Marks.Add({ Kind, FVector(At.X, At.Y, G.At(At.X, At.Y)), (float)YawOf(Best->Out * -1.0), Size });
	UE_LOG(LogTip, Display, TEXT("level %d: a %s at (%.0f, %.0f, %.0f), %.0f m from the ice, seen %.1f"), L.Number, Kind, At.X, At.Y, At.Z, Best->Room, Best->Score);
	return true;
}
void FBellyTrack::Village(float Way, float Side, float Far, float Wide, int32 Many)
{
	const FBellySpot S = Spot(Way);
	const FVector Out = FVector(S.R.X, S.R.Y, 0.0).GetSafeNormal() * (Side > 0.f ? 1.0 : -1.0), Mid = S.C + Out * Far;
	int32 Has = 0;
	for (int32 i = 0; i < 900 && Has < Many; ++i)
	{
		const double A = UE_DOUBLE_TWO_PI * Dice(i, Many, 71), R = Wide * FMath::Sqrt((double)Dice(i, Many, 72)), Size = i ? 4.4 + 1.6 * Dice(i, Many, 73) : 7.5;
		const FVector At = Mid + FVector(FMath::Cos(A), FMath::Sin(A), 0.0) * R;
		const double Z = L.Land.At(At.X, At.Y);
		if (Z < 1.8) continue;
		double Room = 1e9;
		for (const FBellyRibbon& B : L.Ribbons) for (const FBellyRibbon::FPoint& Q : B.Points) Room = FMath::Min(Room, FVector::Dist2D(Q.P, At) - Q.Half);
		for (const FBellyLevel::FMark& M : L.Marks) Room = FMath::Min(Room, FVector::Dist2D(M.At, At) - M.Size);
		if (Room < Size + 3.0) continue;
		L.Trees.RemoveAll([&](const FBellyLevel::FTree& T) { return FVector::Dist2D(T.At, At) < Size + 1.5; });
		L.Marks.Add({ Has ? TEXT("house") : TEXT("church"), FVector(At.X, At.Y, Z), (float)(360.0 * Dice(i, Many, 74)), (float)Size });
		++Has;
	}
}

void FBellyTrack::Balloons(int32 Many)
{
	for (int32 i = 0; i < Many; ++i)
	{
		const FBellySpot S = Spot((float)(L.Lap * (i + 0.2 + 0.6 * Dice(i, L.Number, 81)) / Many));
		const FVector Out = FVector(S.R.X, S.R.Y, 0.0).GetSafeNormal() * (Dice(i, L.Number, 82) > 0.5 ? 1.0 : -1.0);
		const FVector At = S.C + Out * (55.0 + 110.0 * Dice(i, L.Number, 83)) + S.F * 60.0;
		L.Marks.Add({ TEXT("balloon"), FVector(At.X, At.Y, FMath::Max(L.Land.At(At.X, At.Y), 0.f) + 38.0 + 46.0 * Dice(i, L.Number, 84)), (float)(360.0 * Dice(i, L.Number, 85)), 7.f + 3.f * (float)Dice(i, L.Number, 86) });
	}
}

void FBellyTrack::Raise(const FVector& At, double Z, double Flat1)
{
	FBellyLand& G = L.Land;
	double Room = 1e9;
	for (const FBellyRibbon& B : L.Ribbons) for (const FBellyRibbon::FPoint& Q : B.Points) Room = FMath::Min(Room, FVector::Dist2D(Q.P, At) - Q.Half);
	const double Foot = FMath::Min(Flat1 + 13.0, Room - 1.2);
	if (Foot < 3.0) return;
	const double Top = FMath::Min(Flat1, Foot * 0.7);
	for (int32 y = FMath::Max(0, (int32)((At.Y - Foot - G.Low.Y) / G.Cell)); y <= FMath::Min(G.H - 1, (int32)((At.Y + Foot - G.Low.Y) / G.Cell) + 1); ++y)
		for (int32 x = FMath::Max(0, (int32)((At.X - Foot - G.Low.X) / G.Cell)); x <= FMath::Min(G.W - 1, (int32)((At.X + Foot - G.Low.X) / G.Cell) + 1); ++x)
		{
			const double Away = FMath::Sqrt(FMath::Square(G.Low.X + x * G.Cell - At.X) + FMath::Square(G.Low.Y + y * G.Cell - At.Y)), Has = G.Of(x, y);
			G.Of(x, y) = (float)FMath::Lerp(Has, FMath::Max(Has, Z), Ease((Foot - Away) / FMath::Max(2.0, Foot - Top)));
		}
	for (FBellyLevel::FTree& T : L.Trees) if (FVector::Dist2D(T.At, At) < Foot + 8.0) T.At.Z = G.At(T.At.X, T.At.Y) - 0.3;
}
void FBellyTrack::Thing(const TCHAR* Kind, float Way, float Side, float Out, float Size, float Turn)
{
	const FBellySpot S = Spot(Way);
	const FVector D = FVector(S.R.X, S.R.Y, 0.0).GetSafeNormal() * (Side > 0.f ? 1.0 : -1.0), At = S.C + D * (S.Half + Out);
	for (const FBellyRibbon& B : L.Ribbons) for (const FBellyRibbon::FPoint& Q : B.Points) if (FVector::Dist2D(Q.P, At) < Q.Half + FMath::Min(Out - 0.6f, Size * 0.6f)) { UE_LOG(LogTip, Verbose, TEXT("level %d: no place for a %s at %.0f"), L.Number, Kind, Way); return; }
	L.Trees.RemoveAll([&](const FBellyLevel::FTree& T) { return FVector::Dist2D(T.At, At) < FMath::Max(3.f, Size * 0.7f); });
	if (Out >= 8.f) Raise(At, S.C.Z - 0.9, Size * 0.8);
	// next to the barrier the bank of snow is higher than the country
	const double Bank = Out < 6.f ? S.C.Z + S.R.Z * (S.Half + Out) * (Side > 0.f ? 1.0 : -1.0) - 0.35 * Out : -1e9;
	L.Marks.Add({ Kind, FVector(At.X, At.Y, FMath::Max(Bank, L.Land.At(At.X, At.Y))), (float)YawOf(D * -1.0) + Turn, Size });
}

void FBellyTrack::Row(const TCHAR* Kind, float From, float To, float Every, float Side, float Out, float Size)
{
	int32 i = 0;
	for (float W = From; W <= To; W += Every, ++i)
	{
		const float Sg = Side != 0.f ? Side : i & 1 ? 1.f : -1.f;
		Thing(Kind, W + Every * 0.25f * (float)(Dice(i, L.Number, 91) - 0.5), Sg, Out, Size * (0.85f + 0.3f * (float)Dice(i, L.Number, 92)), 360.f * (float)Dice(i, L.Number, 93));
	}
}

void FBellyTrack::Street(float From, float To, float Side, float Out)
{
	int32 i = 0;
	for (float W = From; W < To; ++i)
	{
		const float Wide = 11.f + 7.f * (float)Dice(i, L.Number * 2 + (Side > 0.f ? 1 : 0), 111);
		Thing(TEXT("flats"), W + Wide * 0.5f, Side, Out + 2.5f * (float)Dice(i, L.Number, 112), Wide);
		// a lane to the next, now and then
		W += Wide + 1.2f + (Dice(i, L.Number, 113) > 0.72 ? 9.f : 0.f);
	}
}
void FBellyTrack::Over(const TCHAR* Kind, float From, float To, float Every)
{
	for (float W = From; W <= To; W += Every)
	{
		// not where somebody flies through it, and not at an arch
		bool bFree = true;
		for (const FBellyKick& K : Kicks) { const double D = Apart(W, K.At, L.Lap); if (D > -12.0 && D < K.Gap + 40.0) bFree = false; }
		for (int32 c = 0; c < L.Checks.Num(); c += L.Gate) if (FMath::Abs(Apart(W, L.Checks[c], L.Lap)) < 9.0) bFree = false;
		if (!bFree) continue;
		const FBellySpot S = Spot(W);
		// where a cut runs beside the lap its posts would stand on the ice
		for (int32 r = 1; r < L.Ribbons.Num() && bFree; ++r) for (const FBellyRibbon::FPoint& Q : L.Ribbons[r].Points) for (const double Sg : { -1.0, 1.0 }) if (FVector::Dist2D(Q.P, S.C + S.R * (Sg * (S.Half + 1.3))) < Q.Half + 0.8) bFree = false;
		if (bFree) L.Marks.Add({ Kind, S.C, (float)YawOf(FVector(S.F.X, S.F.Y, 0.0)), (float)S.Half + 0.55f });
	}
}

void FBellyTrack::Yachts(float Way, float Far, int32 Many)
{
	const FVector Mid = Spot(Way).C;
	int32 Has = 0;
	for (int32 i = 0; i < 1400 && Has < Many; ++i)
	{
		const double A = UE_DOUBLE_TWO_PI * Dice(i, Many, 61), R = Far * FMath::Sqrt((double)Dice(i, Many, 62)), Size = 15.0 + 15.0 * Dice(Has, L.Number, 63);
		const FVector At(Mid.X + FMath::Cos(A) * R, Mid.Y + FMath::Sin(A) * R, 0.0);
		bool bFree = true;
		for (int32 k = 0; k < 8 && bFree; ++k) { const double B = UE_DOUBLE_TWO_PI * k / 8; bFree = L.Land.At(At.X + FMath::Cos(B) * Size * 0.55, At.Y + FMath::Sin(B) * Size * 0.55) < -1.2; }
		for (const FBellyRibbon& B : L.Ribbons) for (const FBellyRibbon::FPoint& Q : B.Points) if (FVector::Dist2D(Q.P, At) < Q.Half + Size * 0.55 + 3.0) { bFree = false; break; }
		for (const FBellyLevel::FMark& M : L.Marks) if (FVector::Dist2D(M.At, At) < (M.Size + Size) * 0.55) bFree = false;
		if (!bFree) continue;
		// they all lie with their noses to the wind
		L.Marks.Add({ TEXT("yacht"), At, 28.f + 16.f * (float)(Dice(Has, L.Number, 64) - 0.5) + (Dice(Has, L.Number, 65) > 0.8 ? 180.f : 0.f), (float)Size });
		++Has;
	}
	if (Has < Many) UE_LOG(LogTip, Verbose, TEXT("level %d: water for %d of %d ships"), L.Number, Has, Many);
}

void FBellyTrack::Terraces(int32 Many)
{
	struct FTry { double Way, Side, Score; };
	TArray<FTry> Tries;
	for (double W = 120.0; W < L.Lap - 90.0; W += 12.0)
	{
		const FBellySpot A = Spot((float)(W - 14.0)), B = Spot((float)(W + 14.0));
		const double Bend = FMath::FindDeltaAngleRadians(FMath::Atan2(A.F.Y, A.F.X), FMath::Atan2(B.F.Y, B.F.X));
		// outside of the bend, and rather where it begins: that is where one looks
		Tries.Add({ W, Bend > 0.0 ? -1.0 : 1.0, FMath::Abs(Bend) + 0.05 * Dice((int32)W, L.Number, 95) });
	}
	Tries.Sort([](const FTry& A, const FTry& B) { return A.Score > B.Score; });
	TArray<double> Has;
	for (const FTry& T : Tries)
	{
		if (Has.Num() >= Many) break;
		if (Has.ContainsByPredicate([&](double W) { return FMath::Abs(Apart(W, T.Way, L.Lap)) < 105.0; })) continue;
		const FBellySpot S = Spot((float)T.Way);
		if (S.bGap) continue;
		const int32 Rows = 4 + (int32)(1.99 * Dice((int32)T.Way, L.Number, 96));
		const float Long = 13.f + 8.f * (float)Dice((int32)T.Way, L.Number, 97);
		const FVector Out = FVector(S.R.X, S.R.Y, 0.0).GetSafeNormal() * T.Side, Along(-Out.Y, Out.X, 0.0), At = S.C + S.R * (T.Side * S.Half) + Out * 5.6;
		bool bFree = true;
		// boards with something to read stand there already, and arches
		for (const FBellyLevel::FWord& P : L.Places) if (FMath::Abs(Apart(P.Way - 34.0, T.Way, L.Lap)) < Long * 0.5 + 8.0) bFree = false;
		for (int32 r = 1; r < L.Ribbons.Num(); ++r) for (const double Back : { 62.0, 74.0, 50.0 }) if (FMath::Abs(Apart(L.Ribbons[r].From - Back, T.Way, L.Lap)) < Long * 0.5 + 8.0) bFree = false;
		for (const FBellyLevel::FStand& Q : L.Stands) if (FVector::Dist2D(Q.At, At) < (Q.Long + Long) * 0.5 + 6.0) bFree = false;
		for (const FBellyLevel::FMark& M : L.Marks) if (FVector::Dist2D(M.At, At) < FMath::Min(M.Size, 26.f) + Long * 0.5 && M.Kind != TEXT("balloon")) bFree = false;
		for (const FBellyLevel::FFan& F : L.Fans) if (FVector::Dist2D(F.At, At) < Long * 0.5 + 3.0) bFree = false;
		for (double X = -0.5; X <= 0.51 && bFree; X += 0.125) for (const double D : { -2.6, 0.0, 2.5, 5.2 })
		{
			const FVector P = At + Along * (X * (Long + 1.0)) + Out * D;
			// no other piece of the track below it, above it or through it, and ground that is not too deep down
			for (const FBellyRibbon& B : L.Ribbons) for (const FBellyRibbon::FPoint& Q : B.Points) if (FVector::DistSquared2D(Q.P, P) < FMath::Square(Q.Half + 1.1)) { bFree = false; break; }
			if (S.C.Z - L.Land.At(P.X, P.Y) > 9.0 || L.Land.At(P.X, P.Y) > S.C.Z + 1.0) bFree = false;
			if (!bFree) break;
		}
		if (!bFree) continue;
		Has.Add(T.Way);
		FBellyLevel::FStand Q { FVector(At.X, At.Y, S.C.Z + S.R.Z * T.Side * S.Half - 0.55), (float)YawOf(Out * -1.0), Long, Rows };
		Q.bSnow = true;
		L.Stands.Add(Q);
		L.Trees.RemoveAll([&](const FBellyLevel::FTree& X) { return FVector::Dist2D(X.At, At + Out * 2.0) < Long * 0.5 + 2.5; });
	}
	if (Has.Num() < Many) UE_LOG(LogTip, Verbose, TEXT("level %d: %d of %d terraces"), L.Number, Has.Num(), Many);
}
void FBellyTrack::Flyers(int32 Many)
{
	FBox All(ForceInit);
	for (const FBellyRibbon::FPoint& Q : L.Ribbons[0].Points) All += Q.P;
	const FVector Mid = All.GetCenter(), Wide = All.GetExtent();
	for (int32 i = 0; i < Many; ++i)
	{
		const double A = UE_DOUBLE_TWO_PI * (i + 0.4 * Dice(i, L.Number, 101)) / Many;
		L.Marks.Add({ TEXT("flyer"), FVector(Mid.X + FMath::Cos(A) * Wide.X * 0.35, Mid.Y + FMath::Sin(A) * Wide.Y * 0.35, All.Max.Z + 14.0 + 9.0 * i), (float)(360.0 * Dice(i, L.Number, 102)), (float)(FMath::Min(Wide.X, Wide.Y) * (0.42 + 0.3 * Dice(i, L.Number, 103))) });
	}
}

void FBellyTrack::Fan(float Way, float Side, const TCHAR* Clip)
{
	const FBellySpot S = Spot(Way);
	const double K = Side > 0.f ? 1.0 : -1.0;
	const FVector Out = FVector(S.R.X, S.R.Y, 0.0).GetSafeNormal() * K;
	// looks where they come from
	L.Fans.Add({ S.C + S.R * (K * S.Half) + Out * 1.7 + FVector(0, 0, 0.12), (float)YawOf(Out * -1.0 - S.F * 0.7), Clip });
}

void FBellyTrack::Checks(int32 Gates)
{
	L.Gate = FMath::Max(1, FMath::RoundToInt32(L.Lap / Gates / 190.0));
	const int32 N = Gates * L.Gate;
	for (int32 i = 0; i < N; ++i)
	{
		double W = i * L.Lap / N;
		if (i) for (int32 Try = 0; Try < 40; ++Try)
		{
			// whoever starts again there needs a run-up for the next hole
			bool bBad = false;
			for (const FBellyKick& K : Kicks) { const double D = Apart(W, K.At, L.Lap); if (D > -85.0 && D < K.Gap + 45.0) bBad = true; }
			if (!bBad) break;
			W += 6.0;
		}
		L.Checks.Add(FMath::Min(W, L.Lap - 40.0));
	}
}

// ------------------------------------------------------------------------------------------------ the ten

namespace
{
	/** What every one of them has: a start with stands, and a country */
	void Common(FBellyTrack& T, const FBellyTrack::FCountry& C, int32 Gates)
	{
		T.Country(C);
		T.Checks(Gates);
		T.Strips();
		T.Stand(-24, 1, 46, 8);
		T.Stand(-24, -1, 46, 5);
		T.Stand(34, 1, 30, 6);
	}

	void Level1(FBellyLevel& L)
	{
		L.Name = TEXT("Daytuna");
		L.Tune = TEXT("sunny");
		L.Motto = TEXT("Turn left. Congratulations, you know the whole track.");
		L.Hour = 190.0;
		L.Laps = 4;
		FBellyTrack T(L);
		T.Ring(TEXT("daytona"), 8.5f, 1.f, 24.f);
		T.Heights({ { 0, 22 }, { 170, 16 }, { 330, 12 }, { 480, 4 }, { 640, 10 }, { 800, 24 }, { 940, 36 }, { 1270, 6 }, { 1450, 2 }, { 1620, 9 }, { 1820, 18 } });
		T.Kick(885, 11, 1.1f, 0.6f);
		T.Kick(1090, 14, 1.4f, 0.8f);
		T.Lay();
		const int32 C = T.Cut(TEXT("The Tin Opener"), 117, 343, 3.4f, { { 26, 16, 1.7f, 0.8f } });
		Common(T, { 24.f, 1.f, 0.35f, 330.f, 11, 9.f }, 3);
		T.Pad(712, 0.f);
		T.Pad(1860, 0.f);
		T.Beans(420, -5.5f);
		T.Beans(1010, -5.f);
		T.Beans(1560, 6.f);
		T.Fish(T.Lip(C) + 9, 0.f, 3.4f, C);
		T.Fish(1114, 0.f, 5.4f);
		T.Fish(1690, 7.2f);
		T.Place(110, TEXT("Tin Opener Chicane"));
		T.Place(430, TEXT("Big Can"));
		T.Place(870, TEXT("The Brine"));
		T.Place(1430, TEXT("Small Can"));
		T.Say(20, TEXT("Welcome to the race. Jump again the moment you land. Not before. Not after. The moment."));
		T.Say(105, TEXT("There is a ramp on the right. It is not for you. It is for people with speed."));
		T.Say(560, TEXT("Banked corner. Trust the bank. Penguins have never been let down by a bank."));
		T.Say(930, TEXT("Downhill from here. This is where you use the beans."));
		T.Say(1840, TEXT("That was a lap. Now do it like you mean it."));
		T.Fan(520, -1, TEXT("wave"));
		T.Over(TEXT("flags"), 24, 100, 25);
		T.Row(TEXT("palm"), 885, 1230, 24, 0, 2.7f, 7.4f);
		T.Row(TEXT("palm"), 1470, 1950, 30, 0, 2.7f, 7.8f);
		T.Row(TEXT("palm"), 560, 640, 26, 1, 3.f, 7.f);
		T.Balloons(5);
		T.Flyers(2);
		T.Terraces(7);
		T.Fan(1240, 1, TEXT("cheer"));
		T.Fan(1700, -1, TEXT("clap"));
	}

	void Level2(FBellyLevel& L)
	{
		L.Name = TEXT("Brrrands Hatch");
		L.Tune = TEXT("street");
		L.Motto = TEXT("Bring a scarf. Bring a second scarf.");
		L.Hour = 240.0;
		L.Laps = 3;
		FBellyTrack T(L);
		T.Ring(TEXT("brands"), 7.f, 2.3f, 15.f);
		T.Kick(985, 15, 1.6f, 0.8f);
		T.Kick(1230, 11, 1.1f, 0.6f);
		T.Kick(1795, 11, 1.1f, 0.6f);
		T.Lay();
		const int32 C = T.Cut(TEXT("The Scarf"), 343, 708, 3.2f, { { 103, 18, 1.7f, 0.8f } });
		Common(T, { 24.f, 1.f, 0.6f, 330.f, 12, 9.f }, 3);
		T.Pad(800, 0.f);
		T.Pad(2080, 0.f);
		T.Beans(250, 4.5f);
		T.Beans(860, -4.f);
		T.Beans(1580, 4.5f);
		T.Fish(T.Lip(C) + 10, 0.f, 3.4f, C);
		T.Fish(1012, 0.f, 5.2f);
		T.Fish(1395, -5.6f);
		T.Place(140, TEXT("Paddle Hill"));
		T.Place(310, TEXT("Fluids"));
		T.Place(500, TEXT("Graham Chill Bend"));
		T.Place(690, TEXT("Sweatys"));
		T.Place(820, TEXT("Pilchard Straight"));
		T.Place(1170, TEXT("West Freeze"));
		T.Place(1540, TEXT("Shiver Curve"));
		T.Place(1690, TEXT("Stir Me Not"));
		T.Place(1990, TEXT("Last Fish Before Motorway"));
		T.Say(90, TEXT("The track goes away here. It comes back lower down."));
		T.Say(300, TEXT("Hairpin. Brake first, steer second, scream third."));
		T.Say(780, TEXT("Long straight ahead. Hop. Hop. Hop. Do not think about it."));
		T.Say(1480, TEXT("The barriers are soft. That is a lie. They are barriers."));
		T.Fan(210, 1, TEXT("cheer"));
		T.Over(TEXT("flags"), 22, 100, 26);
		T.Over(TEXT("flags"), 1900, 1990, 30);
		T.Village(1330, 1, 78.f, 55.f, 11);
		T.Thing(TEXT("snowman"), 560, -1, 9.f, 6.5f, 10.f);
		T.Balloons(3);
		T.Terraces(8);
		T.Fan(720, -1, TEXT("facepalm"));
		T.Fan(1380, 1, TEXT("wave"));
	}

	void Level3(FBellyLevel& L)
	{
		L.Name = TEXT("Slipperstone");
		L.Tune = TEXT("raceway");
		L.Motto = TEXT("An old airfield. Penguins finally have a use for one.");
		L.Hour = 160.0;
		L.Laps = 3;
		FBellyTrack T(L);
		T.Ring(TEXT("silverstone"), 7.5f, 1.f, 14.f);
		T.Heights({ { 0, 14 }, { 170, 6 }, { 330, 16 }, { 470, 10 }, { 560, 14 }, { 740, 36 }, { 910, 10 }, { 1010, 5 }, { 1180, 17 }, { 1320, 32 }, { 1490, 11 }, { 1640, 24 }, { 1790, 12 }, { 1910, 22 }, { 2045, 40 }, { 2400, 6 }, { 2490, 3 }, { 2620, 17 }, { 2760, 8 } });
		T.Kick(748, 15, 1.6f, 0.8f);
		T.Kick(1302, 13, 1.3f, 0.7f);
		T.Kick(2070, 18, 1.9f, 0.9f);
		T.Lay();
		const int32 C = T.Cut(TEXT("Gate 13"), 319, 717, 3.2f, { { 26, 18, 1.7f, 0.8f } });
		T.Cut(TEXT("The Service Road"), 2184, 2674, 3.3f, { { 159, 22, 1.9f, 0.9f } });
		Common(T, { 14.f, 1.f, 0.2f, 330.f, 13, 7.f }, 3);
		T.Pad(565, 0.f);
		T.Pad(1110, 0.f);
		T.Pad(1520, 0.f);
		T.Pad(2140, 0.f);
		T.Beans(300, 5.f);
		T.Beans(1215, -4.f);
		T.Beans(1900, 5.f);
		T.Beans(2590, -5.f);
		T.Fish(T.Lip(C) + 10, 0.f, 3.4f, C);
		T.Fish(2098, 0.f, 5.8f);
		T.Fish(990, -6.4f);
		T.Wind(1520, 150, 7.f, 4.f);
		T.Place(140, TEXT("Flabby"));
		T.Place(390, TEXT("Chillage"));
		T.Place(600, TEXT("Wet Wellington Straight"));
		T.Place(890, TEXT("Bricklands"));
		T.Place(1430, TEXT("Cops"));
		T.Place(1750, TEXT("Maggots and Buckets"));
		T.Place(2050, TEXT("Hangover Straight"));
		T.Place(2440, TEXT("Stowaway"));
		T.Place(2700, TEXT("Club Seal"));
		T.Say(110, TEXT("Runway in use. Penguins, please remain grounded. They will not."));
		T.Say(1510, TEXT("Crosswind. Somebody left the door open."));
		T.Say(1740, TEXT("Right, left, right, left. Like dancing, but with consequences."));
		T.Say(2040, TEXT("Hangover Straight. Everybody is hopping. Nobody knows why."));
		T.Fan(440, 1, TEXT("nope"));
		T.Over(TEXT("flags"), 24, 90, 22);
		T.Thing(TEXT("plane"), 236, 1, 13.f, 1.6f, 48.f);
		T.Thing(TEXT("plane"), 1130, -1, 13.f, 1.7f, -40.f);
		T.Thing(TEXT("plane"), 1985, 1, 13.f, 1.6f, 44.f);
		T.Thing(TEXT("plane"), 2340, -1, 13.f, 1.6f, -44.f);
		T.Flyers(4);
		T.Thing(TEXT("sock"), 600, -1, 6.f, 3.f, 120.f);
		T.Thing(TEXT("sock"), 1500, 1, 6.f, 3.f, 120.f);
		T.Thing(TEXT("sock"), 2200, 1, 6.f, 3.f, 120.f);
		T.Balloons(5);
		T.Terraces(9);
		T.Fan(1450, -1, TEXT("cheer"));
		T.Fan(2470, -1, TEXT("clap"));
	}

	void Level4(FBellyLevel& L)
	{
		L.Name = TEXT("Laguna Freezeca");
		L.Tune = TEXT("highway");
		L.Motto = TEXT("The Corkscrew. Like the one for bottles, but you are the cork.");
		L.Hour = 260.0;
		L.Mood = 1;
		L.IceTop = FLinearColor(0.90f, 0.80f, 1.f);
		L.IceDeep = FLinearColor(0.30f, 0.24f, 0.72f);
		L.Laps = 3;
		FBellyTrack T(L);
		T.Ring(TEXT("laguna"), 6.5f, 2.1f, 16.f);
		T.Hill(840, 8.f, 260.f);
		T.Kick(2125, 12, 1.3f, 0.7f);
		T.Kick(835, 13, 1.4f, 0.8f);
		T.Kick(540, 11, 1.1f, 0.6f);
		T.Lay();
		const int32 C = T.Cut(TEXT("The Bottle"), 1366, 1931, 3.3f, { { 54, 20, 1.7f, 0.8f }, { 164, 18, 1.5f, 0.8f } });
		T.Cut(TEXT("The Cork"), 280, 827, 3.2f, { { 82, 18, 1.7f, 0.8f } });
		Common(T, { 34.f, 1.2f, 0.25f, 330.f, 14, 9.f }, 3);
		T.Pad(712, 0.f);
		T.Pad(1256, 0.f);
		T.Pad(2165, 0.f);
		T.Beans(600, -4.f);
		T.Beans(1390, 4.f);
		T.Beans(1960, -4.f);
		T.Fish(T.Lip(C) + 12, 0.f, 3.6f, C);
		T.Fish(860, 0.f, 5.4f);
		T.Fish(305, 5.4f);
		T.Seal(1120, -3.f);
		T.Seal(1960, 3.4f);
		T.Place(270, TEXT("Antarctic Hairpin"));
		T.Place(480, TEXT("Regret"));
		T.Place(660, TEXT("More Regret"));
		T.Place(960, TEXT("Seal Beach"));
		T.Place(1470, TEXT("The Corkscrewed"));
		T.Place(1690, TEXT("Rainy Curve"));
		T.Place(1850, TEXT("Popsicle"));
		T.Place(2020, TEXT("Sunburn"));
		T.Say(1090, TEXT("There is a seal on the track. It was here first. By about nine hours."));
		T.Say(1430, TEXT("Blind crest. Then it goes down like a bathtub. Good luck."));
		T.Say(1840, TEXT("If your stomach is still up there, somebody will send it after you."));
		T.Fan(330, -1, TEXT("laugh"));
		T.Over(TEXT("flags"), 24, 100, 25);
		T.Mark(TEXT("light"), 0, 2200, 34.f, 6.f, 26.f, 4.f);
		T.Row(TEXT("palm"), 960, 1240, 28, 0, 2.7f, 7.4f);
		T.Row(TEXT("palm"), 2150, 2260, 26, 0, 2.7f, 7.f);
		T.Balloons(4);
		T.Terraces(8);
		T.Fan(1530, 1, TEXT("facepalm"));
		T.Fan(2040, 1, TEXT("cheer"));
	}

	void Level5(FBellyLevel& L)
	{
		L.Name = TEXT("Flockenheim");
		L.Tune = TEXT("roadway");
		L.Motto = TEXT("Through the woods. The woods are not insured.");
		L.Hour = 90.0;
		L.IceTop = FLinearColor(0.70f, 1.f, 0.90f);
		L.IceDeep = FLinearColor(0.08f, 0.50f, 0.52f);
		L.Laps = 3;
		FBellyTrack T(L);
		T.Ring(TEXT("hockenheim"), 7.f, 1.f, 14.f);
		T.Heights({ { 0, 12 }, { 170, 24 }, { 330, 9 }, { 500, 22 }, { 620, 16 }, { 740, 34 }, { 890, 12 }, { 990, 26 }, { 1200, 10 }, { 1300, 8 }, { 1400, 24 }, { 1520, 8 }, { 1660, 16 }, { 1760, 8 }, { 1870, 26 }, { 2010, 9 }, { 2130, 20 }, { 2240, 13 }, { 2400, 18 }, { 2520, 6 } });
		T.Kick(1062, 16, 1.6f, 0.8f);
		T.Kick(1868, 14, 1.4f, 0.8f);
		T.Kick(2084, 12, 1.2f, 0.7f);
		T.Lay();
		T.Cut(TEXT("The Woodcutter"), 287, 685, 3.2f, { { 96, 16, 1.5f, 0.8f } });
		const int32 C = T.Cut(TEXT("Grandmother's House"), 1461, 1789, 3.2f, { { 33, 20, 1.8f, 0.8f } });
		Common(T, { 18.f, 1.f, 1.f, 330.f, 15, 7.f }, 3);
		T.Pad(250, 0.f);
		T.Pad(690, 0.f);
		T.Pad(1290, 0.f);
		T.Pad(2572, 0.f);
		T.Beans(340, -4.5f);
		T.Beans(1180, 4.5f);
		T.Beans(1480, 4.5f);
		T.Beans(2380, -4.f);
		T.Fish(T.Lip(C) + 11, 0.f, 3.6f, C);
		T.Fish(1090, 0.f, 5.6f);
		T.Fish(2230, -5.8f);
		T.Seal(260, 3.f);
		T.Seal(940, -3.4f);
		T.Slider(TEXT("find_fridge"), 1430, 0.9f, 4.5f, 3.4f);
		T.Place(140, TEXT("Nordic Curve"));
		T.Place(470, TEXT("Moss"));
		T.Place(700, TEXT("Parabellyka"));
		T.Place(1190, TEXT("Spits-Careful"));
		T.Place(1640, TEXT("Seal Arena"));
		T.Place(2190, TEXT("Socks Corner"));
		T.Place(2420, TEXT("Fishodrome"));
		T.Say(240, TEXT("Deep dark woods. If you see a wolf, overtake on the left."));
		T.Say(680, TEXT("Hide behind somebody. The wind likes them less than you."));
		T.Say(1400, TEXT("A fridge. In the woods. Keep moving."));
		T.Say(2560, TEXT("Finish line in sight. Please extinguish all beans."));
		T.Fan(560, 1, TEXT("point"));
		T.Over(TEXT("flags"), 24, 100, 25);
		T.Village(1560, 1, 62.f, 48.f, 8);
		T.Village(700, -1, 70.f, 45.f, 6);
		T.Thing(TEXT("snowman"), 1010, 1, 9.f, 7.5f, -14.f);
		T.Thing(TEXT("snowman"), 2300, -1, 9.f, 6.f, 12.f);
		T.Balloons(4);
		T.Terraces(9);
		T.Fan(1270, -1, TEXT("laugh"));
		T.Fan(2480, 1, TEXT("dance"));
	}

	void Level6(FBellyLevel& L)
	{
		L.Name = TEXT("Le Manchot");
		L.Tune = TEXT("neon");
		L.Motto = TEXT("The twenty-four hours, in about three minutes.");
		// four in the afternoon, a long night, and four in the afternoon again
		L.Day = { { 0.f, 392.f }, { 0.12f, 434.f }, { 0.20f, 460.f }, { 0.27f, 492.f }, { 0.62f, 860.f }, { 0.70f, 890.f }, { 0.78f, 908.f }, { 0.90f, 952.f }, { 1.f, 1010.f } };
		L.Aurora = 1.f;
		L.IceTop = FLinearColor(0.70f, 0.88f, 1.f);
		L.IceDeep = FLinearColor(0.10f, 0.33f, 0.72f);
		L.Laps = 2;
		FBellyTrack T(L);
		T.Ring(TEXT("lemans"), 7.5f, 2.4f, 15.f);
		T.Hill(1400, 16.f, 380.f);
		T.Hill(1780, 14.f, 340.f);
		T.Hill(2130, 18.f, 360.f);
		T.Hill(2560, 20.f, 420.f);
		T.Hill(2960, 14.f, 340.f);
		T.Hill(3990, 12.f, 320.f);
		T.Hill(5040, 14.f, 300.f);
		T.Kick(1405, 16, 1.6f, 0.8f);
		T.Kick(2140, 20, 2.f, 0.9f);
		T.Kick(2575, 22, 2.2f, 1.f);
		T.Kick(4000, 16, 1.6f, 0.8f);
		T.Kick(5046, 14, 1.4f, 0.8f);
		T.Kick(5935, 14, 1.4f, 0.8f);
		T.Lay();
		T.Cut(TEXT("The Baguette"), 230, 569, 3.4f, { { 26, 12, 1.2f, 0.7f } });
		const int32 C = T.Cut(TEXT("The Pit Stop"), 4396, 4969, 3.3f, { { 68, 22, 1.9f, 0.9f } }, 5.f);
		Common(T, { 24.f, 1.f, 0.7f, 330.f, 16, 9.f }, 6);
		for (float W : { 960.f, 1900.f, 3605.f, 4740.f, 5770.f, 6130.f }) T.Pad(W, 0.f);
		for (float W : { 300.f, 830.f, 1650.f, 2360.f, 3180.f, 4180.f, 5350.f }) T.Beans(W, W > 2000.f && W < 4000.f ? -4.5f : 4.5f);
		T.Fish(T.Lip(C) + 14, 0.f, 3.9f, C);
		T.Fish(2608, 0.f, 6.2f);
		T.Fish(3512, 6.4f);
		T.Seal(1240, -3.6f);
		T.Seal(2800, 3.6f);
		T.Seal(4150, -3.6f);
		T.Slider(TEXT("find_boombox"), 1990, 0.8f, 5.f, 3.f);
		T.Slider(TEXT("find_toaster"), 5200, 0.9f, 5.f, 3.4f, 0.4f);
		T.Place(260, TEXT("Flop Bridge"));
		T.Place(620, TEXT("The Esses"));
		T.Place(880, TEXT("Tartare Rouge"));
		T.Place(1150, TEXT("Les Sardini\u00E8res"));
		T.Place(3460, TEXT("Moule-sanne"));
		T.Place(4440, TEXT("Indianapples"));
		T.Place(4640, TEXT("Carnage"));
		T.Place(5260, TEXT("Brioche Curves"));
		T.Place(6080, TEXT("Fjord Chicane"));
		T.Say(1000, TEXT("Two and a half kilometres straight on. Find the rhythm. Marry the rhythm."));
		T.Say(1950, TEXT("Somebody is moving house. On the racing line."));
		T.Say(3330, TEXT("Brake. Earlier than that."));
		T.Say(5150, TEXT("Night. Brioche. More night."));
		T.Fan(420, 1, TEXT("cheer"));
		T.Fan(3540, -1, TEXT("nap"));
		T.Fan(4660, 1, TEXT("shrug"));
		T.Stand(1130, -1, 30.f, 6);
		T.Stand(3300, 1, 34.f, 6);
		T.Stand(5180, -1, 30.f, 5);
		T.Over(TEXT("flags"), 22, 200, 30);
		T.Over(TEXT("flags"), 3000, 3240, 40);
		T.Over(TEXT("flags"), 5000, 5030, 30);
		T.Mark(TEXT("wheel"), 0, 1300, 46.f, 24.f, 48.f, 3.f);
		T.Village(2380, 1, 90.f, 70.f, 9);
		T.Village(4060, -1, 80.f, 60.f, 7);
		T.Thing(TEXT("snowman"), 3380, -1, 10.f, 8.f, 8.f);
		T.Balloons(5);
		T.Terraces(18);
	}

	void Level7(FBellyLevel& L)
	{
		L.Name = TEXT("Monacold");
		L.Tune = TEXT("stadium");
		L.Motto = TEXT("Too narrow, too twisty, too expensive. Mind the yachts.");
		L.Hour = 300.0;
		L.Mood = 3;
		L.IceTop = FLinearColor(1.f, 0.80f, 0.92f);
		L.IceDeep = FLinearColor(0.46f, 0.36f, 0.80f);
		L.Laps = 3;
		FBellyTrack T(L);
		T.Ring(TEXT("monaco"), 5.3f, 1.45f, 13.f);
		T.Kick(292, 10, 1.f, 0.6f);
		T.Kick(1680, 12, 1.2f, 0.7f);
		T.Lay();
		const int32 C = T.Cut(TEXT("The Balcony"), 903, 1078, 2.8f, { { 40, 16, 1.5f, 0.8f } }, 1.f);
		T.Cut(TEXT("Yacht Hopping"), 1583, 2309, 3.f, { { 117, 22, 1.8f, 0.9f }, { 217, 22, 1.8f, 0.9f }, { 317, 22, 1.8f, 0.9f } }, 7.f);
		T.Lake(1905, -150, 118.f);
		T.Lake(2060, -170, 110.f);
		T.Lake(1950, -290, 130.f);
		Common(T, { 40.f, 1.f, 0.2f, 330.f, 17, 5.f }, 3);
		T.Pad(225, 0.f);
		T.Pad(1304, 0.f);
		T.Pad(2310, 0.f);
		T.Beans(540, 3.2f);
		T.Beans(1360, -3.2f);
		T.Beans(2010, 3.f);
		T.Fish(T.Lip(C) + 9, 0.f, 3.3f, C);
		T.Fish(1704, 0.f, 4.8f);
		T.Fish(668, -4.2f);
		T.Orca(1790, 3.f, 5.2f, 0.f);
		T.Orca(2040, 3.f, 4.6f, 0.5f);
		T.Seal(440, 2.4f);
		T.Place(170, TEXT("Sainte-Flotte"));
		T.Place(300, TEXT("Beau Riv-froid"));
		T.Place(610, TEXT("Casi-no"));
		T.Place(870, TEXT("Mira-brrr"));
		T.Place(935, TEXT("Grand Igloo Hairpin"));
		T.Place(1040, TEXT("Portion"));
		T.Place(1200, TEXT("Tunnel of Toots"));
		T.Place(1580, TEXT("Nouvelle Chicken"));
		T.Place(1790, TEXT("Tabasco"));
		T.Place(1960, TEXT("Swimming Pool (Frozen)"));
		T.Place(2190, TEXT("La Rascasse"));
		T.Say(200, TEXT("Uphill, between buildings that cost more than you."));
		T.Say(860, TEXT("Slowest corner in the world. You will still miss it."));
		T.Say(1700, TEXT("Harbour. The whales here have captains."));
		T.Fan(690, 1, TEXT("clap"));
		T.Over(TEXT("flags"), 20, 110, 22);
		T.Over(TEXT("flags"), 560, 640, 26);
		T.Thing(TEXT("casino"), 622, 1, 13.f, 28.f);
		T.Street(205, 292, 1, 9.f);
		T.Street(330, 585, 1, 9.f);
		T.Street(215, 610, -1, 9.f);
		T.Street(655, 830, -1, 9.f);
		T.Street(1960, 2110, 1, 9.5f);
		T.Over(TEXT("rib"), 1185, 1400, 7.5f);
		T.Row(TEXT("palm"), 1420, 1575, 22, 0, 2.6f, 7.f);
		T.Row(TEXT("palm"), 2120, 2360, 24, 0, 2.6f, 7.f);
		T.Yachts(1905, 250.f, 13);
		T.Balloons(3);
		T.Terraces(8);
		T.Fan(960, -1, TEXT("laugh"));
		T.Fan(2235, 1, TEXT("wave"));
	}

	void Level8(FBellyLevel& L)
	{
		L.Name = TEXT("Suzukold");
		L.Tune = TEXT("blossom");
		L.Motto = TEXT("It crosses itself. So will you.");
		L.Hour = 60.0;
		L.Mood = 3;
		L.IceTop = FLinearColor(1.f, 0.86f, 0.90f);
		L.IceDeep = FLinearColor(0.50f, 0.34f, 0.66f);
		L.Leaf = FLinearColor(0.80f, 0.20f, 0.36f, 0.42f);
		L.Laps = 2;
		FBellyTrack T(L);
		T.Ring(TEXT("suzuka"), 6.5f, 2.1f, 14.f);
		T.Hill(2890, 10.f, 560.f);
		T.Hill(1900, 9.f, 260.f);
		T.Kick(130, 14, 1.5f, 0.8f);
		T.Kick(2736, 18, 1.8f, 0.9f);
		T.Kick(3482, 14, 1.4f, 0.8f);
		T.Lay();
		const int32 C = T.Cut(TEXT("The Chopstick"), 1414, 1938, 3.2f, { { 47, 16, 1.6f, 0.8f } });
		T.Cut(TEXT("The Other Chopstick"), 819, 1396, 3.2f, { { 26, 20, 1.7f, 0.8f }, { 126, 20, 1.6f, 0.8f } });
		Common(T, { 26.f, 1.f, 0.55f, 330.f, 18, 9.f }, 4);
		T.Pad(1064, 0.f);
		T.Pad(1945, 0.f);
		T.Pad(2400, 0.f);
		T.Pad(3365, 0.f);
		T.Beans(210, 4.f);
		T.Beans(740, -4.f);
		T.Beans(1330, 4.f);
		T.Beans(2060, -4.f);
		T.Beans(3060, 4.f);
		T.Fish(T.Lip(C) + 9, 0.f, 3.4f, C);
		T.Fish(2766, 0.f, 5.8f);
		T.Fish(1690, -5.4f);
		T.Seal(980, 3.f);
		T.Seal(1960, -3.f);
		T.Seal(3290, 3.f);
		T.Slider(TEXT("find_duck"), 2545, 0.9f, 4.5f, 2.6f);
		T.Place(300, TEXT("Worst Curve"));
		T.Place(560, TEXT("Wasabi Esses"));
		T.Place(950, TEXT("Downflop"));
		T.Place(1290, TEXT("Deg-Never"));
		T.Place(1660, TEXT("Hairpin, No Hair"));
		T.Place(2170, TEXT("Soup Spoon"));
		T.Place(2860, TEXT("130 Brrr"));
		T.Place(3180, TEXT("Onigiri Triangle"));
		T.Say(540, TEXT("Esses. Do not fight them. Sway. You are seaweed."));
		T.Say(1440, TEXT("There is a bridge up there. You will be on it later, if things go well."));
		T.Say(2500, TEXT("A very large duck. It is having a day."));
		T.Say(2840, TEXT("Flat out. That is not advice, that is a description."));
		T.Fan(400, -1, TEXT("wave"));
		T.Over(TEXT("flags"), 22, 90, 22);
		T.Over(TEXT("torii"), 520, 700, 15);
		T.Over(TEXT("torii"), 2150, 2150, 10);
		T.Over(TEXT("torii"), 3040, 3100, 15);
		T.Mark(TEXT("wheel"), 0, 3400, 44.f, 24.f, 48.f, 3.f);
		T.Village(1560, 1, 66.f, 50.f, 7);
		T.Balloons(4);
		T.Terraces(11);
		T.Fan(1700, 1, TEXT("clap"));
		T.Fan(3250, -1, TEXT("cheer"));
	}

	void Level9(FBellyLevel& L)
	{
		L.Name = TEXT("Spa-Frozenchamps");
		L.Tune = TEXT("jungle");
		L.Motto = TEXT("Sun on one end, blizzard on the other. Pack for both.");
		L.Hour = 220.0;
		L.Mood = 4;
		L.Storm = 0.3f;
		L.IceTop = FLinearColor(0.82f, 0.92f, 0.94f);
		L.IceDeep = FLinearColor(0.20f, 0.42f, 0.46f);
		L.Laps = 2;
		FBellyTrack T(L);
		T.Ring(TEXT("spa"), 7.f, 1.8f, 15.f);
		T.Hill(570, -12.f, 420.f);
		T.Kick(1010, 18, 1.9f, 0.9f);
		T.Kick(2432, 14, 1.4f, 0.8f);
		T.Kick(2085, 12, 1.2f, 0.7f);
		T.Lay();
		const int32 C = T.Cut(TEXT("The Waffle"), 1222, 1696, 3.2f, { { 47, 18, 1.7f, 0.8f } }, 8.f);
		T.Cut(TEXT("Missed the Bus"), 3915, 4194, 3.2f, { { 33, 12, 1.2f, 0.7f } });
		Common(T, { 34.f, 1.1f, 0.85f, 330.f, 19, 9.f }, 4);
		T.Pad(252, 0.f);
		T.Pad(720, 0.f);
		T.Pad(1930, 0.f);
		T.Pad(3100, 0.f);
		T.Pad(4010, 0.f);
		T.Beans(430, 4.5f);
		T.Beans(880, -4.5f);
		T.Beans(1250, 4.5f);
		T.Beans(1930, -4.5f);
		T.Beans(2560, 4.5f);
		T.Beans(3560, -4.5f);
		T.Fish(T.Lip(C) + 10, 0.f, 3.5f, C);
		T.Fish(1040, 0.f, 6.f);
		T.Fish(1745, -5.6f);
		T.Seal(330, -3.f);
		T.Seal(1180, 3.4f);
		T.Seal(2570, -3.f);
		T.Seal(3480, 3.f);
		T.Slider(TEXT("find_moai"), 3700, 1.f, 4.6f, 3.6f);
		T.Wind(2640, 230, -8.f, 4.4f);
		T.Wind(780, 110, 8.f, 3.6f, 0.4f);
		T.Place(130, TEXT("La Sauce"));
		T.Place(500, TEXT("Eau Froide"));
		T.Place(640, TEXT("Raidillion"));
		T.Place(790, TEXT("Camel Straight"));
		T.Place(1310, TEXT("Les Bombes"));
		T.Place(1500, TEXT("Mal de Mer"));
		T.Place(1680, TEXT("Brussels Sprout"));
		T.Place(2180, TEXT("Double Gauche, No Money"));
		T.Place(2600, TEXT("Lasagnes"));
		T.Place(2860, TEXT("Starve-a-lot"));
		T.Place(3380, TEXT("Blanchi-moan"));
		T.Place(3880, TEXT("Bus Stop, No Bus"));
		T.Say(420, TEXT("Down, and then very suddenly up. Keep the beak closed."));
		T.Say(780, TEXT("The wind here has won more races than you."));
		T.Say(1700, TEXT("Weather report: yes."));
		T.Say(3660, TEXT("That stone head has right of way. It always has."));
		T.Fan(170, 1, TEXT("cheer"));
		T.Over(TEXT("flags"), 22, 90, 22);
		T.Village(560, 1, 72.f, 55.f, 10);
		T.Village(2980, -1, 70.f, 55.f, 9);
		T.Village(1760, 1, 74.f, 45.f, 6);
		T.Thing(TEXT("snowman"), 1480, -1, 9.f, 7.f, 6.f);
		T.Thing(TEXT("snowman"), 3400, 1, 9.f, 8.5f, -10.f);
		T.Terraces(13);
		T.Fan(620, -1, TEXT("wave"));
		T.Fan(1740, 1, TEXT("facepalm"));
		T.Fan(2960, -1, TEXT("clap"));
	}

	void Level10(FBellyLevel& L)
	{
		L.Name = TEXT("The N\u00FCrbergring");
		L.Tune = TEXT("darkness");
		L.Climax = 6790.0;                     // out of the Carousseal
		L.Motto = TEXT("They called it the Green Hell. Then somebody ate beans.");
		// the sun comes up at the start and again at the end, and in between it is where it is dark
		L.Day = { { 0.f, 14.f }, { 0.07f, 48.f }, { 0.22f, 180.f }, { 0.36f, 345.f }, { 0.44f, 428.f }, { 0.50f, 456.f }, { 0.555f, 490.f }, { 0.86f, 862.f }, { 0.93f, 892.f }, { 1.f, 914.f } };
		L.Aurora = 1.f;
		L.IceTop = FLinearColor(0.62f, 0.90f, 1.f);
		L.IceDeep = FLinearColor(0.05f, 0.36f, 0.50f);
		L.Laps = 1;
		FBellyTrack T(L);
		T.Ring(TEXT("nordschleife"), 6.4f, 1.9f, 15.f);
		T.Lean(6745, 6815, -28.f);
		T.Hill(1840, 7.f, 240.f);
		T.Hill(2360, 8.f, 300.f);
		T.Hill(8300, 8.f, 220.f);
		T.Hill(9950, 14.f, 420.f);
		T.Kick(205, 14, 1.4f, 0.8f);
		T.Kick(1642, 14, 1.4f, 0.8f);
		T.Kick(1830, 13, 1.3f, 0.8f);
		T.Kick(2372, 14, 1.4f, 0.8f);
		T.Kick(2992, 16, 1.2f, 0.9f);
		T.Kick(5826, 14, 1.4f, 0.8f);
		T.Kick(9950, 20, 2.f, 0.9f);
		T.Lay();
		T.Cut(TEXT("Hatzenshortcut"), 751, 1129, 3.2f, { { 82, 20, 1.8f, 0.9f } });
		T.Cut(TEXT("The Fox Hole"), 2492, 3019, 3.2f, { { 173, 22, 1.8f, 0.9f } });
		const int32 C = T.Cut(TEXT("Over the Village"), 3768, 4188, 3.2f, { { 124, 24, 1.9f, 0.9f } });
		T.Cut(TEXT("The Garden Fence"), 7703, 8104, 3.2f, { { 26, 22, 1.8f, 0.9f } });
		T.Cut(TEXT("The Swallow Dive"), 8854, 9465, 3.2f, { { 68, 24, 1.9f, 0.9f } });
		Common(T, { 34.f, 1.1f, 1.f, 330.f, 20, 9.f }, 10);
		for (float W : { 2036.f, 2820.f, 3490.f, 4920.f, 5576.f, 6276.f, 6832.f, 7290.f, 8098.f, 8545.f, 9620.f }) T.Pad(W, 0.f);
		int32 n = 0;
		for (float W : { 420.f, 1080.f, 1720.f, 2240.f, 3280.f, 3730.f, 4380.f, 5060.f, 5720.f, 6320.f, 7040.f, 7680.f, 8480.f, 8860.f, 9560.f, 10120.f }) T.Beans(W, n++ % 2 ? -3.8f : 3.8f);
		T.Fish(T.Lip(C) + 15, 0.f, 4.f, C);
		T.Fish(2398, 0.f, 5.4f);
		T.Fish(6780, 5.2f);
		T.Seal(560, 3.f);
		T.Seal(2140, -3.f);
		T.Seal(3640, 3.f);
		T.Seal(5560, 0.f);
		T.Seal(6260, -3.f);
		T.Seal(8640, 3.f);
		T.Slider(TEXT("find_toaster"), 3150, 0.9f, 4.2f, 3.2f);
		T.Slider(TEXT("find_fridge"), 5960, 0.9f, 4.2f, 3.6f);
		T.Slider(TEXT("find_ufo"), 9780, 1.2f, 4.4f, 3.f);
		T.Wind(9640, 260, 7.f, 4.2f);
		T.Place(330, TEXT("Tear Garden"));
		T.Place(740, TEXT("Hohenfreeze"));
		T.Place(1040, TEXT("Hatzenback"));
		T.Place(1460, TEXT("Hoch-Eichen-Ouch"));
		T.Place(1770, TEXT("Fluffplatz"));
		T.Place(2120, TEXT("Sweaty Cross"));
		T.Place(2650, TEXT("Brrremberg"));
		T.Place(2850, TEXT("The Fishr\u00F6hre"));
		T.Place(3380, TEXT("Adenauer Frost"));
		T.Place(3930, TEXT("Fallenhard"));
		T.Place(4260, TEXT("Wehr-Slippen"));
		T.Place(4680, TEXT("Bratscheid"));
		T.Place(5180, TEXT("Icebergwerk"));
		T.Place(5480, TEXT("Kettlechen"));
		T.Place(6560, TEXT("Steep Stretch"));
		T.Place(6740, TEXT("The Carousseal"));
		T.Place(7140, TEXT("Hohe Ouch"));
		T.Place(7420, TEXT("Slippermann"));
		T.Place(7820, TEXT("Brrr\u00FCnnchen"));
		T.Place(8060, TEXT("Eiskurve. Finally."));
		T.Place(8240, TEXT("Flopsgarten"));
		T.Place(8900, TEXT("Swallowtail"));
		T.Place(9330, TEXT("Gallows Head"));
		T.Place(9640, TEXT("Tootinger H\u00F6he"));
		T.Say(30, TEXT("Ten kilometres. One lap. Seventy-something corners. Nobody has counted twice."));
		T.Say(1760, TEXT("Fluffplatz. It means airport. You will see why."));
		T.Say(2800, TEXT("The Fishr\u00F6hre. Down. Just down."));
		T.Say(4650, TEXT("The lowest point. Of the track. And emotionally."));
		T.Say(5420, TEXT("Now all of it back up again."));
		T.Say(6700, TEXT("The Carousseal. Stay low, hold the wall, think of soup."));
		T.Say(7100, TEXT("The highest point. From here you can see your mistakes."));
		T.Say(9620, TEXT("Tootinger H\u00F6he. Everything you have left. Everything you ate."));
		T.Fan(790, 1, TEXT("cheer"));
		T.Fan(1900, -1, TEXT("wave"));
		T.Fan(2720, 1, TEXT("facepalm"));
		T.Fan(3420, -1, TEXT("laugh"));
		T.Fan(4700, 1, TEXT("nap"));
		T.Fan(6800, 1, TEXT("dance"));
		T.Fan(7160, -1, TEXT("clap"));
		T.Fan(8400, 1, TEXT("cheer"));
		T.Fan(9500, -1, TEXT("point"));
		T.Stand(6700, -1, 30.f, 6);
		T.Stand(7900, 1, 34.f, 6);
		T.Stand(8390, 1, 30.f, 5);
		T.Mark(TEXT("castle"), 5700, 9900, 62.f, 26.f, 40.f, 17.f);
		T.Village(3960, 1, 60.f, 90.f, 16);
		T.Village(1500, -1, 90.f, 60.f, 6);
		T.Over(TEXT("flags"), 22, 180, 28);
		T.Over(TEXT("flags"), 7860, 7930, 35);
		T.Over(TEXT("flags"), 10040, 10130, 30);
		T.Thing(TEXT("snowman"), 1190, 1, 9.f, 7.f, 10.f);
		T.Thing(TEXT("snowman"), 4980, -1, 9.f, 8.f, -8.f);
		T.Thing(TEXT("snowman"), 8980, 1, 9.f, 6.5f, 10.f);
		T.Balloons(7);
		T.Terraces(30);
	}
	TArray<TUniquePtr<FBellyLevel>>& Shelf()
	{
		static TArray<TUniquePtr<FBellyLevel>> All;
		if (!All.Num()) All.SetNum(BellyLevels::Count);
		return All;
	}

	/** From the drivers of BellyBot. Platinum: a little slower than the best of them, short cuts and all. Gold: a tenth slower than a
	 *  good one. Silver: somebody who still misses every third landing. Bronze: a little slower than somebody who never hops */
	constexpr float Medals[BellyLevels::Count][4] = {
		{ 129, 144, 183, 271 }, { 117, 134, 172, 242 }, { 139, 164, 209, 285 }, { 108, 130, 160, 219 }, { 129, 152, 192, 273 },
		{ 191, 215, 288, 430 }, { 128, 149, 186, 258 }, { 114, 132, 175, 249 }, { 134, 151, 204, 315 }, { 159, 188, 269, 360 } };
	void Make(int32 i)
	{
		void (*const How[BellyLevels::Count])(FBellyLevel&) = { Level1, Level2, Level3, Level4, Level5, Level6, Level7, Level8, Level9, Level10 };
		TUniquePtr<FBellyLevel> L = MakeUnique<FBellyLevel>();
		L->Number = i + 1;
		How[i](*L);
		for (int32 k = 0; k < 4; ++k) L->Medal[k] = Medals[i][k];
		L->Finish();
		Shelf()[i] = MoveTemp(L);
	}
}


const FBellyLevel& BellyLevels::Get(int32 Number)
{
	const int32 i = FMath::Clamp(Number, 1, Count) - 1;
	if (!Shelf()[i]) Make(i);
	return *Shelf()[i];
}

void BellyLevels::Warm()
{
	Shelf();
	ParallelFor(Count, [](int32 i) { if (!Shelf()[i]) Make(i); });
}

TArray<FString> BellyLevels::Check(const FBellyLevel& L)
{
	TArray<FString> Out;
	const auto Say = [&](const FString& S) { Out.Add(S); };
	if (L.Fish != 3) Say(FString::Printf(TEXT("%d fish instead of 3"), L.Fish));
	if (L.Beans > 63) Say(FString::Printf(TEXT("%d tins of beans, 63 is the most"), L.Beans));
	const FBellyRibbon& B = L.Ribbons[0];
	const int32 N = B.Points.Num();
	double Up = 0.0, Down = 0.0, UpAt = 0.0, DownAt = 0.0;
	for (int32 i = 0; i < N; ++i)
	{
		const FBellyRibbon::FPoint& Q = B.Points[i];
		if (!Q.bGap) { const double S = Q.F.Z / FMath::Max(Q.F.Size2D(), 0.1); if (S > Up) { Up = S; UpAt = Q.Way; } if (S < Down) { Down = S; DownAt = Q.Way; } }
		// does it run into another part of itself?
		for (int32 k = i + 24; k < N; k += 2)
		{
			if (i + N - k < 24) break;
			const FVector D = B.Points[k].P - Q.P;
			if (D.Size2D() < Q.Half + B.Points[k].Half + 3.0 && FMath::Abs(D.Z) < 5.0) { Say(FString::Printf(TEXT("runs into itself: metre %.0f and %.0f, %.1f m apart, %.1f m up"), Q.Way, B.Points[k].Way, D.Size2D(), D.Z)); i += 12; break; }
		}
	}
	double Least = 1e9, LeastAt = 0.0;
	for (int32 i = 0; i < N; ++i)
	{
		const FVector P = B.Points[(i + N - 8) % N].P, Q = B.Points[i].P, W = B.Points[(i + 8) % N].P;
		const double a = FVector::Dist2D(P, Q), b = FVector::Dist2D(Q, W), c = FVector::Dist2D(P, W), Area = FMath::Abs((Q.X - P.X) * (W.Y - P.Y) - (Q.Y - P.Y) * (W.X - P.X)) * 0.5;
		if (const double R1 = a * b * c / FMath::Max(4.0 * Area, 1e-6); R1 < Least) { Least = R1; LeastAt = B.Points[i].Way; }
	}
	if (Least < BellyLevels::Tightest * 0.75) Say(FString::Printf(TEXT("too tight: a circle of %.1f m at metre %.0f"), Least, LeastAt));
	if (Up > 0.34 || Down < -0.40) Say(FString::Printf(TEXT("too steep: up %.0f%% at %.0f, down %.0f%% at %.0f"), Up * 100.0, UpAt, Down * 100.0, DownAt));
	for (int32 b = 1; b < L.Ribbons.Num(); ++b)
	{
		const FBellyRibbon& C = L.Ribbons[b];
		if (C.Points.Num() < 4) { Say(FString::Printf(TEXT("the cut %s does not exist"), *C.Name)); continue; }
		{
			// between the two there has to be room for two barriers and some snow, unless one is high above the other
			double Close = 1e9, CloseAt = 0.0, CloseUp = 0.0;
			for (int32 i = 0; i < C.Points.Num(); i += 2)
			{
				const FBellyRibbon::FPoint& Q = C.Points[i];
				if (Q.Way <= C.From + 30.0 || Q.Way >= C.To - 30.0) continue;
				for (int32 k = 0; k < N; k += 2)
				{
					const FVector D = B.Points[k].P - Q.P;
					if (const double Room = D.Size2D() - Q.Half - B.Points[k].Half; Room < Close && D.Z > -9.0 && D.Z < 9.0) { Close = Room; CloseAt = B.Points[k].Way; CloseUp = D.Z; }
				}
			}
			if (Close < 3.0 && FMath::Abs(CloseUp) < 5.0) Say(FString::Printf(TEXT("the cut %s comes as close as %.1f m to the lap at metre %.0f (%.1f m up)"), *C.Name, Close, CloseAt, CloseUp));
		}
		for (int32 i = 0; i < C.Points.Num(); i += 2)
		{
			const FBellyRibbon::FPoint& Q = C.Points[i];
			if (Q.Way <= C.From + 0.1 || Q.Way >= C.To - 0.1) continue;
			for (int32 k = 0; k < N; k += 2)
			{
				const FVector D = B.Points[k].P - Q.P;
				if (D.Size2D() < Q.Half + B.Points[k].Half - 0.4 && FMath::Abs(D.Z) < 3.4) { Say(FString::Printf(TEXT("the cut %s hits the lap at metre %.0f (%.1f m up)"), *C.Name, B.Points[k].Way, D.Z)); i += 12; break; }
			}
		}
	}
	return Out;
}
