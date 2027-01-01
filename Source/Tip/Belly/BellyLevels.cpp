#include "Belly/BellyLevels.h"

#include "Async/ParallelFor.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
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
	/** How long the way up a ramp is, and the way down behind the hole */
	double RunOf(const FBellyKick& K) { return 2.0 * K.Up / (K.Steep > 0.f ? (double)K.Steep : RampOf(K.Up)); }
	double OutOf(const FBellyKick& K) { return FMath::Max(14.0, 2.0 * K.Land / (K.Down > 0.f ? (double)K.Down : LandSlope)); }
	/** Even softer than Ease: nothing jerks at either end */
	double Ease5(double K) { K = FMath::Clamp(K, 0.0, 1.0); return K * K * K * (K * (K * 6.0 - 15.0) + 10.0); }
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
	int32 N = FMath::RoundToInt32(Sum / Ds);
	double Step = Sum / N;
	L.Lap = Sum;
	TArray<FVector> P, Ups;
	TArray<double> Z, Curve, Bank, Wide;
	P.SetNum(N);
	Z.SetNum(N);
	for (int32 i = 0, k = 0; i < N; ++i)
	{
		const double W = i * Step;
		while (k + 2 < Fine.Num() && At[k + 1] <= W) ++k;
		P[i] = FMath::Lerp(Fine[k], Fine[k + 1], (W - At[k]) / FMath::Max(At[k + 1] - At[k], 1e-9));
		Z[i] = P[i].Z * Rise;
	}
	Blur(Z, 7, 2, true);
	Loosen(P, Step, Tightest);
	if (Stunts.Num())
	{
		for (int32 i = 0; i < N; ++i) P[i].Z = Z[i];
		Fold(P, Sum, Ups);
		N = P.Num();
		Step = Sum / N;
		L.Lap = Sum;
		Z.SetNum(N);
		for (int32 i = 0; i < N; ++i) Z[i] = P[i].Z;
	}
	else Ups.Init(FVector::ZeroVector, N);
	Curve.SetNum(N);
	Bank.SetNum(N);
	Wide.SetNum(N);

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
	for (int32 i = 0; i < N; ++i) Curve[i] = Ups[i].IsZero() ? FMath::FindDeltaAngleRadians(Head(i - 3), Head(i + 3)) / (6.0 * Step) : 0.0;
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
	TArray<double> Edge;
	Edge.Init(0.0, N);
	for (int32 i = 0; i < N; ++i) for (const FRange& R : Walls)
		if (const double K = Within(i * Step, R.From, R.To, Sum, 32.0); K > 0.0)
		{
			Bank[i] = FMath::Lerp(Bank[i], (double)R.Value, K);
			Edge[i] = Bank[i] * K;
			// its lower edge stays where the road was
			Z[i] += Wide[i] * FMath::Abs(FMath::Sin(FMath::DegreesToRadians(Edge[i]))) * 0.96;
		}

	// ---- ramps and holes
	TArray<bool> Holes;
	Holes.Init(false, N);
	for (const FBellyKick& K : Kicks)
	{
		const int32 Lip = FMath::RoundToInt32(K.At / Step), Long = FMath::Max(1, FMath::RoundToInt32(K.Gap / Step));
		const double Run = RunOf(K), Out = OutOf(K);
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
		Q.RailL = Q.RailR = Holes[i] && L.bSoar ? 0.f : 0.9f;
		Q.Kerb = FMath::Abs(Curve[i]) > 0.0105 ? (Curve[i] > 0.0 ? 1.f : -1.f) : 0.f;
		Q.Way = i * Step;
		// to the right it leans to the right
		const double A = FMath::DegreesToRadians(Bank[i]), H = Head(i);
		Q.U = FVector(-FMath::Sin(H) * FMath::Sin(A), FMath::Cos(H) * FMath::Sin(A), FMath::Cos(A));
		if (!Ups[i].IsZero()) { Q.U = Ups[i]; Q.bFree = true; Q.Kerb = 0.f; }
		for (const FStunt& S : Stunts) Q.Bowl = FMath::Max(Q.Bowl, (float)(0.7 * Within(i * Step, S.From, S.To, Sum, 24.0)));
		if (Edge[i] != 0.0) { const double E = FMath::DegreesToRadians(Edge[i]); Ups[i] = FVector(-FMath::Sin(H) * FMath::Sin(E), FMath::Cos(H) * FMath::Sin(E), FMath::Cos(E)); }
		const double W = i * Step;
		for (const FRange& R : Bowls) Q.Bowl = FMath::Max(Q.Bowl, (float)(R.Value * Within(W, R.From, R.To, Sum, 30.0)));
		for (const FRange& R : Opens) if (Within(W, R.From, R.To, Sum, 0.5) > 0.5) { if (R.Value <= 0.f) Q.RailL = 0.f; if (R.Value >= 0.f) Q.RailR = 0.f; }
		for (const FRange& R : Frees) if (Within(W, R.From, R.To, Sum, 0.5) > 0.5) Q.bFree = true;
	}
	Aim(B);
	Carry(B, Ups);
}

// ------------------------------------------------------------------------------------------------ roads that leave the ground

void FBellyTrack::Fold(TArray<FVector>& P, double& Sum, TArray<FVector>& Ups)
{
	const int32 M = P.Num();
	const double Step = Sum / M, Total = Sum;
	/** Metres after one, and before it, in which the road finds back to where it would have been without */
	constexpr double Fade = 74.0, Dense = 0.25;
	const auto Base = [&](double W)
	{
		W = W / Step;
		const double F = FMath::FloorToDouble(W), T = W - F, T2 = T * T, T3 = T2 * T;
		const auto Q = [&](int32 k) -> const FVector& { return P[((int32)F + k + 4 * M) % M]; };
		const FVector &A = Q(-1), &B = Q(0), &C = Q(1), &D = Q(2);
		return (B * 2.0 + (C - A) * T + (A * 2.0 - B * 5.0 + C * 4.0 - D) * T2 + (B * 3.0 - A - C * 3.0 + D) * T3) * 0.5;
	};
	const auto Dir = [&](double W) { const FVector D = Base(W + 1.0) - Base(W - 1.0); return FVector(D.X, D.Y, 0.0).GetSafeNormal(); };
	const auto HalfAt = [&](double W) { double H = Half0; for (const FRange& R : Wides) H = FMath::Lerp(H, (double)R.Value, Within(W, R.From, R.To, Total * 4.0, 30.0)); return H; };

	Stunts.Sort([](const FStunt& A, const FStunt& B) { return A.Way < B.Way; });
	TArray<FVector> D, U;                  // the new line, a point every few centimetres, and which way is up there
	TArray<double> Way;
	double Long = 0.0, From = 0.0, More = 0.0;
	FVector After = FVector::ZeroVector, Lean = FVector::ZeroVector, Before = FVector::ZeroVector;
	bool bAfter = false;
	const auto Put = [&](const FVector& Q, const FVector& Up)
	{
		if (D.Num()) { const FVector X = Q - D.Last(); Long += Up.IsZero() ? X.Size2D() : X.Size(); }
		D.Add(Q);
		U.Add(Up);
		Way.Add(Long);
	};
	const auto Moved = [&](double W, double Next)
	{
		FVector O = FVector::ZeroVector;
		const double Room = FMath::Min(Fade, Next - From);
		if (const double T = (W - From) / Room; bAfter && T < 1.0) { const double T2 = T * T, T3 = T2 * T; O += After * (2 * T3 - 3 * T2 + 1) + Lean * (Room * (T3 - 2 * T2 + T)); }
		if (const double T = 1.0 - (Next - W) / Room; T > 0.0) O += Before * Ease5(T);
		return O;
	};
	for (int32 j = 0; j <= Stunts.Num(); ++j)
	{
		FStunt* S = Stunts.IsValidIndex(j) ? &Stunts[j] : nullptr;
		const double To = S ? FMath::Max(From + 1.0, S->Way - More) : Total;
		FVector F = FVector::ForwardVector, R = FVector::RightVector;
		double Shift = 0.0;
		Before = FVector::ZeroVector;
		if (S)
		{
			F = Dir(To);
			R = FVector(-F.Y, F.X, 0.0);
			if (S->Kind == 0) { Shift = (2.0 * HalfAt(S->Way) + 3.4) * S->Side; Before = R * (Shift * -0.5); }
		}
		for (double W = From + (j ? Dense : 0.0); W < To; W += Dense) Put(Base(W) + Moved(W, To), FVector::ZeroVector);
		if (!S) break;
		const FVector At = Base(To) + Moved(To, To);
		S->From = Long;
		double End = 0.0;
		if (S->Kind == 0)
		{
			// ---- it bends more and more, up to the top, and less and less behind it: whoever goes through it never feels an edge
			const double All = UE_DOUBLE_PI * UE_DOUBLE_PI * S->Size;
			const int32 K = FMath::CeilToInt32(All / Dense);
			double X = 0.0, Up = 0.0;
			for (int32 i = 0; i < K; ++i)
			{
				const double T = (i + 0.5) / K, A = UE_DOUBLE_PI * (1.0 - FMath::Cos(UE_DOUBLE_PI * T)), A1 = UE_DOUBLE_PI * (1.0 - FMath::Cos(UE_DOUBLE_PI * (i + 1.0) / K));
				X += FMath::Cos(A) * All / K;
				Up += FMath::Sin(A) * All / K;
				Put(At + F * X + R * (Shift * Ease5(((i + 1.0) / K - 0.15) / 0.7)) + FVector(0, 0, Up), (FVector::UpVector * FMath::Cos(A1) - F * FMath::Sin(A1)).GetSafeNormal());
			}
			End = X;
		}
		else
		{
			const int32 K = FMath::CeilToInt32(S->Long / Dense);
			for (int32 i = 1; i <= K; ++i)
			{
				const double A = UE_DOUBLE_TWO_PI * Ease5((double)i / K), High = S->Size;
				Put(At + F * (S->Long * i / K) + R * (High * FMath::Sin(A) * S->Side) + FVector(0, 0, High * (1.0 - FMath::Cos(A))), (FVector::UpVector * FMath::Cos(A) - R * (FMath::Sin(A) * S->Side)).GetSafeNormal());
			}
			End = S->Long;
		}
		S->To = Long;
		More += (S->To - S->From) - End;
		// ---- and on, where the lap goes on
		From = To + End;
		After = D.Last() - Base(From);
		Lean = F - Dir(From);
		bAfter = true;
	}
	Long += FVector::Dist2D(D.Last(), D[0]);
	D.Add(FVector(D[0]));
	U.Add(FVector::ZeroVector);
	Way.Add(Long);
	// ---- cut into equal pieces again
	const int32 N = FMath::RoundToInt32(Long / Ds);
	Sum = Long;
	P.SetNum(N);
	Ups.SetNum(N);
	for (int32 i = 0, k = 0; i < N; ++i)
	{
		const double W = i * Long / N;
		while (k + 2 < D.Num() && Way[k + 1] <= W) ++k;
		const double T = (W - Way[k]) / FMath::Max(Way[k + 1] - Way[k], 1e-9);
		P[i] = FMath::Lerp(D[k], D[k + 1], T);
		Ups[i] = U[k].IsZero() || U[k + 1].IsZero() ? FVector::ZeroVector : FMath::Lerp(U[k], U[k + 1], T).GetSafeNormal();
	}
}

void FBellyTrack::Carry(FBellyRibbon& B, const TArray<FVector>& Ups) const
{
	TArray<FBellyRibbon::FPoint>& P = B.Points;
	const int32 N = P.Num();
	const double Step = L.Lap / N;
	for (int32 i = 1; i < N; ++i)
	{
		if (Ups[i].IsZero()) continue;
		int32 e = i;
		while (e < N - 1 && !Ups[e].IsZero()) ++e;
		FQuat Q = FQuat::Identity;
		FVector Was = FVector::UpVector;
		for (int32 k = i; k <= e; ++k)
		{
			const FVector Now = k < e ? Ups[k] : FVector::UpVector;
			Q = FQuat::FindBetweenNormals(Was, Now) * Q;
			Q.Normalize();
			P[k].Q = Q;
			P[k].bTurned = k < e;
			Was = Now;
		}
		// it comes back upright, but it may look somewhere else: a little of that in every piece, and nobody notices
		const FVector X = P[e].Q.RotateVector(FVector::ForwardVector);
		const double Rest = FMath::Atan2(X.Y, X.X);
		for (int32 k = i; k <= e; ++k) P[k].Q = P[k].Q * FQuat(FVector::UpVector, -Rest * (k - i + 1) / (e - i + 1));
		P[e].Q = FQuat::Identity;
		i = e;
	}
	// ---- how fast one has to be not to fall off: backwards from the end, up and down again
	const auto Id = [&](int32 k) { return (k % N + N) % N; };
	for (const FStunt& S : Stunts)
	{
		const int32 A = FMath::FloorToInt32(S.From / Step), E = FMath::CeilToInt32(S.To / Step);
		double V2 = 100.0;
		for (int32 k = E; k >= A; --k)
		{
			const FBellyRibbon::FPoint& Q = P[Id(k)];
			const double Bent = FVector::DotProduct(P[Id(k + 1)].F - P[Id(k - 1)].F, Q.U) / (2.0 * Step), Hold = L.Gravity * Q.U.Z;
			const double Least = Hold > 1.5 ? 25.0 : (1.5 - Hold) / FMath::Max(Bent, 1e-3);
			V2 = FMath::Max(Least, V2 + 2.0 * Step * (L.Gravity * Q.F.Z + BellySim::Rub * FMath::Min(90.0, V2 * FMath::Max(0.0, Bent)) + BellySim::Drag(FMath::Sqrt(V2))));
			P[Id(k)].Least = (float)FMath::Sqrt(V2);
		}
		for (int32 k = 1; k <= 30; ++k) P[Id(A - k)].Least = P[Id(A)].Least;
	}
}

// ------------------------------------------------------------------------------------------------ ways to cut it short


int32 FBellyTrack::Cut(const TCHAR* Name, float From, float To, float Half, std::initializer_list<FBellyKick> Ramps, float Arch)
{
	TArray<FBellyKick> Jumps(Ramps);
#if WITH_EDITOR
	// another way, to try it out: -cut1=from,to   1 is the first short cut of the circuit
	if (FString Other; FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("cut%d="), L.Ribbons.Num()), Other, false))
	{
		FString A, B;
		if (Other.Split(TEXT(","), &A, &B)) { From = FCString::Atof(*A); To = FCString::Atof(*B); }
	}
	// and other ramps: -kicks1=at,gap,up,land,steep,down/at,gap,...
	if (FString Other; FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("kicks%d="), L.Ribbons.Num()), Other, false))
	{
		TArray<FString> Each;
		Other.ParseIntoArray(Each, TEXT("/"));
		Jumps.Reset();
		for (const FString& E : Each)
		{
			TArray<FString> V;
			E.ParseIntoArray(V, TEXT(","));
			const auto Of = [&V](int32 i) { return V.IsValidIndex(i) ? FCString::Atof(*V[i]) : 0.f; };
			Jumps.Add({ Of(0), Of(1), Of(2), Of(3), Of(4), Of(5) });
		}
	}
#endif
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
		const double Run = RunOf(J), Out = OutOf(J);
		CutKicks.Add({ Index, Lip, Hole, Run });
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
	if (bBare) for (int32 k = Ja + 1; k < Jb; ++k) if ((k - Ja) * Ds > 20.0 && (Jb - k) * Ds > 20.0) { C.Points[k].RailL = C.Points[k].RailR = 0.f; C.Points[k].bFree = true; }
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
		for (double V = 6.0; V < 90.0; V += 0.5) { const double T = Far / V; if (Up * Far + BellySim::HopUp * T - 0.5 * L.Gravity * T * T >= To1.Z) { C.Needs = FMath::Max(C.Needs, (float)V); break; } }
	}
	// there the ice itself sees to it that one is fast enough
	if (L.Number > BellyLevels::Easy) C.Needs = 0.f;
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
	if (L.World == EBellyWorld::Sky)
	{
		// nothing. That is what makes it hard
		for (FBellyRibbon& B : L.Ribbons) for (FBellyRibbon::FPoint& Q : B.Points) Q.bFree = true;
		L.Land = FBellyLand();
		L.Land.Low = All.Min;
		L.Land.Out = -1.0e5;
		return;
	}

	const EBellyWorld World = L.World;
	FBellyLand& G = L.Land;
	G.Cell = 7.0;
	G.Low = All.Min - FVector2D(C.Margin, C.Margin);
	G.W = FMath::CeilToInt32((All.Max.X - All.Min.X + 2.0 * C.Margin) / G.Cell) + 1;
	G.H = FMath::CeilToInt32((All.Max.Y - All.Min.Y + 2.0 * C.Margin) / G.Cell) + 1;
	G.Z.Init(0.f, G.W * G.H);

	struct FNear { float Far = 1e6f, Cap = 1e6f, Least = -1e6f, Dam = -1e6f, High = -1e6f; double Sum = 0.0, All = 0.0; };
	// how steep it may go up beside the road
	const double CapA = World == EBellyWorld::Cave ? 1.5 : World == EBellyWorld::Fire ? 0.95 : 0.75, CapB = World == EBellyWorld::Cave ? 0.020 : 0.004;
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
				K.Cap = FMath::Min(K.Cap, (float)(Edge + Off * CapA + Off * Off * CapB));
				K.High = FMath::Max(K.High, (float)(Q.P.Z + 40.0 - FMath::Max(0.0, Off - 20.0) * 0.5));
				if (Q.bFree) continue;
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

	const auto NearAt = [&](double X, double Y) -> const FNear& { return Near[FMath::Clamp(FMath::RoundToInt32((Y - G.Low.Y) / G.Cell), 0, G.H - 1) * G.W + FMath::Clamp(FMath::RoundToInt32((X - G.Low.X) / G.Cell), 0, G.W - 1)]; };
	/** Metres from a place to the lap, also far away from it */
	const auto Away = [&](double X, double Y) { const float Has = NearAt(X, Y).Far; if (Has < 1e5f) return (double)Has; double Best = 1e18; for (const FFew& F : Few) Best = FMath::Min(Best, FMath::Square(X - F.X) + FMath::Square(Y - F.Y)); return FMath::Sqrt(Best); };
	// ---- things that stand, or lie, where nobody drives: columns in a cave, rocks in the sea, craters on the moon. Value: how high, or how deep
	struct FBig { double X, Y, R, Value; };
	TArray<FBig> Bigs;
	if (World == EBellyWorld::Cave || World == EBellyWorld::Deep || World == EBellyWorld::Moon)
	{
		const double Grid = World == EBellyWorld::Cave ? 104.0 : World == EBellyWorld::Deep ? 128.0 : 96.0;
		for (int32 y = 0; y * Grid < (G.H - 1) * G.Cell; ++y) for (int32 x = 0; x * Grid < (G.W - 1) * G.Cell; ++x)
		{
			const double X = G.Low.X + (x + 0.15 + 0.7 * Dice(x, y, C.Seed + 21)) * Grid, Y = G.Low.Y + (y + 0.15 + 0.7 * Dice(x, y, C.Seed + 22)) * Grid, Room = Away(X, Y) - Half0 - 13.0, D = Dice(x, y, C.Seed + 23);
			if (D > (World == EBellyWorld::Moon ? 0.86 : 0.74)) continue;
			const double Most = World == EBellyWorld::Moon ? 16.0 + 62.0 * D * D : 26.0 + 26.0 * D, R = FMath::Min(Most, Room);
			if (R < 15.0) continue;
			Bigs.Add({ X, Y, R, World == EBellyWorld::Deep ? 14.0 + 44.0 * Dice(x, y, C.Seed + 24) : R });
		}
	}
	// ---- the volcano: where there is the most room for it
	FBig Peak { 0.0, 0.0, 0.0, 0.0 };
	if (World == EBellyWorld::Fire)
	{
		double Best = -1.0;
		for (double Y = G.Low.Y + 210.0; Y < G.Low.Y + (G.H - 1) * G.Cell - 210.0; Y += 35.0) for (double X = G.Low.X + 210.0; X < G.Low.X + (G.W - 1) * G.Cell - 210.0; X += 35.0)
			if (const double D = Away(X, Y); D > Best) { Best = D; Peak = { X, Y, FMath::Clamp(D * 1.35, 150.0, 330.0), 0.0 }; }
		double Top = 0.0;
		for (const FFew& F : Few) Top = FMath::Max(Top, F.Z);
		Peak.Value = FMath::Max(Peak.R * 0.72, Top + 38.0);
	}
	// ---- openings in a ceiling: one after the other round the lap, a little beside it
	if (World == EBellyWorld::Cave)
	{
		constexpr int32 Many = 11;
		for (int32 i = 0; i < Many && L.Holes.Num() < 8; ++i)
		{
			const FBellySpot S = BellySim::OnWay(L, L.Lap * (i + 0.25 + 0.5 * Dice(i, C.Seed, 25)) / Many);
			const FVector P = S.C + S.R * ((Dice(i, C.Seed, 26) - 0.5) * 50.0);
			if (L.Holes.ContainsByPredicate([&](const FBellyLevel::FHole& H) { return FVector2D::Distance(H.At, FVector2D(P.X, P.Y)) < 135.0; })) continue;
			L.Holes.Add({ FVector2D(P.X, P.Y), 25.0 + 16.0 * Dice(i, C.Seed, 27) });
		}
		L.Roof = G;
	}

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
			const double Off = Ease((D - 16.0) / 170.0), Big = Rolling(X / 330.0, Y / 330.0, C.Seed) - 0.42, Small = Rolling(X / 74.0, Y / 74.0, C.Seed + 50) - 0.5;
			double Z = FMath::Lerp(Close, Far - 1.0, Ease((D - 30.0) / 80.0)) + Off * C.Hills * 3.2 * Big + (0.25 + 0.75 * Off) * C.Rough * 9.0 * Small;
			const double Rim = FMath::Min(FMath::Min((double)x, (double)(G.W - 1 - x)), FMath::Min((double)y, (double)(G.H - 1 - y))) * G.Cell;
			double Over = 0.0;
			switch (World)
			{
			case EBellyWorld::Cave:
			{
				// a hall: the floor, walls that go up, and a ceiling with columns under it
				double Top = 92.0 + 66.0 * Rolling(X / 260.0, Y / 260.0, C.Seed + 60) + 24.0 * Small - 16.0 * FMath::Square(Rolling(X / 61.0, Y / 61.0, C.Seed + 61));
				for (const FBig& B : Bigs)
				{
					const double T = 1.0 - FMath::Sqrt(FMath::Square(X - B.X) + FMath::Square(Y - B.Y)) / (B.R * (0.86 + 0.34 * Rolling(X / 17.0, Y / 17.0, C.Seed + 62)));
					if (T <= 0.0) continue;
					const double Pull = FMath::Min(1.0, 1.32 * FMath::Pow(T, 1.9)) * 0.56 * (Top - Z);
					Z += Pull;
					Top -= Pull;
				}
				Top = FMath::Max(Top, (double)K.High);
				for (const FBellyLevel::FHole& H : L.Holes) Top += 34.0 * Ease((H.R * 2.1 - FVector2D::Distance(H.At, FVector2D(X, Y))) / (H.R * 1.05));
				L.Roof.Of(x, y) = (float)Top;
				Z = FMath::Lerp(Top + 26.0, Z, Ease((Rim + 52.0 * Small + 22.0 * Big - 9.0) / 58.0));
				break;
			}
			case EBellyWorld::Fire:
			{
				// an island in a lake of lava, the lake in a crater, and beside it the one that did all this
				const double In = Rim + 60.0 * Small + 40.0 * Big;
				Z = FMath::Lerp(-9.0, Z, Ease((In - 196.0) / 104.0));
				Z = FMath::Lerp(Z, 74.0 + 120.0 * Rolling(X / 120.0, Y / 120.0, C.Seed + 63), Ease((112.0 - In) / 92.0));
				const double T = FMath::Sqrt(FMath::Square(X - Peak.X) + FMath::Square(Y - Peak.Y)) / Peak.R + 0.10 * Small;
				if (T < 1.0)
				{
					constexpr double Mouth = 0.125;
					const double Cone = Peak.Value * FMath::Pow(1.0 - FMath::Max(T, Mouth), 1.42) / FMath::Pow(1.0 - Mouth, 1.42) + 7.0 * Small * (1.0 - T);
					Z = FMath::Max(Z, Cone - 30.0 * Ease((Mouth - T) / 0.055));
				}
				break;
			}
			case EBellyWorld::Moon:
				// all of it lies in a crater, and there are smaller ones in it
				Z = FMath::Lerp(52.0 + 120.0 * Rolling(X / 170.0, Y / 170.0, C.Seed + 64), Z, Ease((Rim + 80.0 * Small) / C.Shore));
				for (const FBig& B : Bigs)
				{
					const double T = FMath::Sqrt(FMath::Square(X - B.X) + FMath::Square(Y - B.Y)) / B.R;
					if (T < 1.9) Over += B.R * (0.125 * FMath::Exp(-9.0 * FMath::Square(T - 0.80)) - (T < 0.80 ? 0.30 * (1.0 - FMath::Square(T / 0.80)) : 0.0));
				}
				Z += Over;
				break;
			case EBellyWorld::Deep:
				for (const FBig& B : Bigs)
				{
					const double T = 1.0 - FMath::Sqrt(FMath::Square(X - B.X) + FMath::Square(Y - B.Y)) / (B.R * (0.80 + 0.45 * Rolling(X / 21.0, Y / 21.0, C.Seed + 65)));
					if (T > 0.0) Z += B.Value * FMath::Min(1.0, 1.5 * FMath::Pow(T, 1.7));
				}
				// a reef all around it: nobody looks over the edge
				Z = FMath::Lerp(FMath::Min(-9.0, -44.0 + 66.0 * Rolling(X / 150.0, Y / 150.0, C.Seed + 66)), Z, Ease((Rim + 40.0 * Small + 20.0 * Big) / C.Shore));
				break;
			default:
				// into the sea at the rim
				Z = FMath::Lerp((double)C.Rim, Z, Ease((Rim + 40.0 * Small) / C.Shore));
				break;
			}
			Z = FMath::Max(Z, (double)K.Least);
			for (const FFew& W : Wet) Z = FMath::Lerp(Z, World == EBellyWorld::Deep ? Z - 9.0 : -7.0, Ease((W.Z - FMath::Sqrt(FMath::Square(X - W.X) + FMath::Square(Y - W.Y)) + 30.0 * Small) / 28.0));
			Z = FMath::Max(Z, (double)K.Dam);
			Z = FMath::Min(Z, (double)K.Cap);
			for (const FGorge& O : Gorges)
			{
				const FVector To(X - O.P.X, Y - O.P.Y, 0.0);
				const double Side = FVector::DotProduct(To, O.R), On = FMath::Sqrt(FMath::Max(0.0, To.SizeSquared2D() - Side * Side));
				if (FMath::Abs(Side) > 90.0 || On > FMath::Max(60.0, O.Long * 0.5 + 30.0)) continue;
				const double Wide = O.Long * 0.5 + 3.0 + 0.10 * FMath::Abs(Side), Deep = FMath::Max(16.0, O.Long * 0.45) * (1.0 - Ease((FMath::Abs(Side) - 35.0) / 55.0));
				Z = FMath::Min(Z, O.P.Z - 2.0 - Deep * (1.0 - Ease((On - Wide) / 7.0)) + FMath::Max(0.0, On - Wide - 7.0) * 3.0);
			}
			G.Of(x, y) = (float)Z;
		}
	});

	for (FBellyLevel::FHole& H : L.Holes) { H.Z = 0.0; for (int32 a = 0; a < 8; ++a) { const double A = UE_DOUBLE_TWO_PI * a / 8.0, W = H.Wide(A); H.Z += L.Roof.At(H.At.X + FMath::Cos(A) * W, H.At.Y + FMath::Sin(A) * W) / 8.0; } }
	if (World == EBellyWorld::Fire)
	{
		L.Crater = FVector(Peak.X, Peak.Y, G.At(Peak.X, Peak.Y));
		UE_LOG(LogTip, Verbose, TEXT("level %d: the volcano stands at (%.0f, %.0f), %.0f m high, %.0f m from the ice"), L.Number, Peak.X, Peak.Y, Peak.Value, Away(Peak.X, Peak.Y));
		for (int32 i = 0; i < 9; ++i)
		{
			const double A = UE_DOUBLE_TWO_PI * (i + 0.6 * Dice(i, C.Seed, 28)) / 9.0;
			Pour(FVector(Peak.X + FMath::Cos(A) * Peak.R * 0.135, Peak.Y + FMath::Sin(A) * Peak.R * 0.135, 0.0), 2.6f + 3.4f * (float)Dice(i, C.Seed, 29), 90);
		}
		// over the edge of the great crater ...
		const FVector2D Wide((G.W - 1) * G.Cell * 0.5, (G.H - 1) * G.Cell * 0.5);
		for (int32 i = 0; i < 16; ++i)
		{
			const double A = UE_DOUBLE_TWO_PI * (i + 0.7 * Dice(i, C.Seed, 35)) / 16.0;
			const FVector2D D(FMath::Cos(A), FMath::Sin(A)), Mid1 = G.Low + Wide;
			const double Edge = FMath::Min(Wide.X / FMath::Max(FMath::Abs(D.X), 1e-3), Wide.Y / FMath::Max(FMath::Abs(D.Y), 1e-3)) - 24.0;
			Pour(FVector(Mid1.X + D.X * Edge, Mid1.Y + D.Y * Edge, 0.0), 4.f + 5.f * (float)Dice(i, C.Seed, 36), 60);
		}
		// ... and wherever else it likes
		for (int32 i = 0; i < 34; ++i)
		{
			const FBellySpot S = BellySim::OnWay(L, L.Lap * (i + Dice(i, C.Seed, 31)) / 34.0);
			const FVector P = S.C + S.R * ((Dice(i, C.Seed, 32) < 0.5 ? -1.0 : 1.0) * (S.Half + 19.0 + 40.0 * Dice(i, C.Seed, 33)));
			Pour(P, 1.6f + 2.6f * (float)Dice(i, C.Seed, 34), 70);
		}
		// what people jump over here is no water
		for (const FGorge& O : Gorges)
		{
			const FVector R = FVector(O.R.X, O.R.Y, 0.0).GetSafeNormal();
			FBellyLevel::FFlow& F = L.Flows.AddDefaulted_GetRef();
			F.Half = (float)FMath::Clamp(O.Long * 0.5 + 8.0, 10.0, 46.0);
			F.Heat = 0.92f;
			F.Speed = 2.2f;
			const double Low1 = G.At(O.P.X, O.P.Y) + 3.4;
			for (double S = -88.0; S <= 88.1; S += 11.0) F.Way.Add(FVector(O.P.X + R.X * S, O.P.Y + R.Y * S, FMath::Max(Low1, 0.3)));
		}
	}

	// ---- trees, where there is room
	const double Every = 8.0;
	// or what else grows there, or lies around: how high it can be
	const FVector2D Tall = World == EBellyWorld::Cave ? FVector2D(1.2, 8.5) : World == EBellyWorld::Deep ? FVector2D(3.5, 16.0) : World == EBellyWorld::Snow ? FVector2D(4.5, 10.5) : FVector2D(0.45, 3.4);
	const double Few1 = World == EBellyWorld::Snow ? 2.0 : World == EBellyWorld::Deep ? 2.0 : 5.0;
	const int32 Tx = (int32)((All.Max.X - All.Min.X + 300.0) / Every), Ty = (int32)((All.Max.Y - All.Min.Y + 300.0) / Every);
	for (int32 y = 0; y < Ty; ++y) for (int32 x = 0; x < Tx; ++x)
	{
		const double X = All.Min.X - 150.0 + (x + 0.15 + 0.7 * Dice(x, y, C.Seed + 7)) * Every, Y = All.Min.Y - 150.0 + (y + 0.15 + 0.7 * Dice(x, y, C.Seed + 8)) * Every;
		if (Rolling(X / 120.0, Y / 120.0, C.Seed + 90) > 0.28 + 0.44 * C.Forest || Dice(x, y, C.Seed + 9) > 0.35 + 0.65 * C.Forest) continue;
		const int32 Gx = FMath::RoundToInt32((X - G.Low.X) / G.Cell), Gy = FMath::RoundToInt32((Y - G.Low.Y) / G.Cell);
		if (Gx < 1 || Gy < 1 || Gx >= G.W - 1 || Gy >= G.H - 1) continue;
		const float Far = Near[Gy * G.W + Gx].Far;
		if (Far < Half0 + 9.f || Far > 150.f) continue;
		if (L.Flows.Num() && L.Flows.ContainsByPredicate([&](const FBellyLevel::FFlow& F) { return F.Way.ContainsByPredicate([&](const FVector& Q) { return FMath::Square(Q.X - X) + FMath::Square(Q.Y - Y) < FMath::Square(F.Half + 3.0); }); })) continue;
		const double Z = G.At(X, Y), Steep = FMath::Max(FMath::Abs(G.Of(Gx + 1, Gy) - G.Of(Gx - 1, Gy)), FMath::Abs(G.Of(Gx, Gy + 1) - G.Of(Gx, Gy - 1))) / (2.0 * G.Cell);
		if (Z < L.Shore() + 1.2 || Steep > 0.9) continue;
		L.Trees.Add({ FVector(X, Y, Z - (World == EBellyWorld::Snow ? 0.3 : 0.15)), (float)FMath::Lerp(Tall.X, Tall.Y, FMath::Pow(Dice(x, y, C.Seed + 11), Few1)), (int32)(Dice(x, y, C.Seed + 12) * 4.0) });
	}
}

void FBellyTrack::Pour(FVector From, float Half, int32 Most)
{
	const FBellyLand& G = L.Land;
	FBellyLevel::FFlow F;
	F.Half = Half;
	F.Speed = 3.4f;
	FVector2D D = FVector2D::ZeroVector;
	for (int32 i = 0; i < Most; ++i)
	{
		From.Z = G.At(From.X, From.Y);
		if (From.Z < -1.0) break;
		double Room = 1e9;
		for (const FBellyRibbon& B : L.Ribbons) for (int32 k = 0; k < B.Points.Num(); k += 3) Room = FMath::Min(Room, FVector::Dist2D(B.Points[k].P, From) - B.Points[k].Half);
		if (Room < Half + 9.0) break;
		F.Way.Add(From);
		constexpr double E = 9.0;
		const FVector2D Down(G.At(From.X - E, From.Y) - G.At(From.X + E, From.Y), G.At(From.X, From.Y - E) - G.At(From.X, From.Y + E));
		if (Down.SizeSquared() < 1e-4) break;
		// it is heavy, and does not turn at once
		D = (D * 0.55 + Down.GetSafeNormal() * 0.45).GetSafeNormal();
		From += FVector(D.X, D.Y, 0.0) * 5.5;
	}
	if (F.Way.Num() > 6) L.Flows.Add(MoveTemp(F));
}

void FBellyTrack::Isle(float Way, float Side, float Far, float Radius, float Up, float Deep)
{
	const FBellySpot S = Spot(Way);
	const FVector Out = FVector(S.R.X, S.R.Y, 0.0).GetSafeNormal() * (Side > 0.f ? 1.0 : -1.0);
	L.Isles.Add({ S.C + Out * (Far > 0.f ? S.Half + Far + Radius : 0.0) + FVector(0, 0, Up), Radius, Deep > 0.f ? Deep : Radius * 1.15f });
}

void FBellyTrack::Isles(int32 Many)
{
	int32 Has = 0;
	for (int32 i = 0; i < 700 && Has < Many; ++i)
	{
		const FBellySpot S = Spot((float)(L.Lap * Dice(i, L.Number, 121)));
		const double A = UE_DOUBLE_TWO_PI * Dice(i, L.Number, 122), R = 7.0 + 26.0 * FMath::Square(Dice(i, L.Number, 123)), Far = 22.0 + R + 150.0 * Dice(i, L.Number, 124), Deep = R * (0.9 + 0.7 * Dice(i, L.Number, 126));
		const FVector At = S.C + FVector(FMath::Cos(A) * Far, FMath::Sin(A) * Far, FMath::Lerp(-46.0, 34.0, (double)Dice(i, L.Number, 125)));
		bool bFree = true;
		// nobody flies through them, and nobody lands on them
		for (const FBellyRibbon& B : L.Ribbons) for (const FBellyRibbon::FPoint& Q : B.Points) { const double D = FVector::Dist2D(Q.P, At); if (D < R + Q.Half + 9.0 && Q.P.Z > At.Z - Deep - 14.0 && Q.P.Z < At.Z + 26.0) { bFree = false; break; } }
		for (const FBellyLevel::FIsle& Q : L.Isles) if (FVector::Dist(Q.At, At) < Q.R + R + 16.0) bFree = false;
		if (!bFree) continue;
		L.Isles.Add({ At, (float)R, (float)Deep });
		++Has;
	}
	if (Has < Many) UE_LOG(LogTip, Verbose, TEXT("level %d: air for %d of %d islands"), L.Number, Has, Many);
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

double FBellyTrack::Throw(const FBellySpot& From, const FBellySpot& Far) const
{
	const double Wide1 = FVector::Dist2D(From.C, Far.C) + 1.0, High = Far.C.Z - From.C.Z + 0.4;
	constexpr double Dt = 0.02;
	for (double V = 12.0; V < 90.0; V += 0.5)
	{
		FVector2D P(0.0, 0.0), W(From.F.Size2D() * V, From.F.Z * V);
		while (P.X < Wide1 && P.Y > High - 80.0) { const double Now = W.Size(); W -= W * (BellySim::Drag(Now) * 0.9 * Dt / Now); W.Y -= L.Gravity * Dt; P += W * Dt; }
		if (P.X >= Wide1 && P.Y >= High) return V;
	}
	return 90.0;
}

/** How fast the last strip makes everybody: the longer the way through the air, the more somebody can waste on it */
static float Takeoff(double Least, double Gap) { return (float)(Least * (1.04 + 0.0005 * FMath::Clamp(Gap - 50.0, 0.0, 160.0)) + 1.0); }

FVector FBellyTrack::Flight(float Kick, float Share, float Hop, int32 Cut, FVector& To) const
{
	FBellySpot From, Far;
	if (Cut > 0)
	{
		const FCutKick* K = CutKicks.FindByPredicate([&](const FCutKick& Q) { return Q.Ribbon == Cut && Kick-- < 1.f; });
		if (!K) return FVector::ZeroVector;
		const TArray<FBellyRibbon::FPoint>& P = L.Ribbons[Cut].Points;
		From.C = P[K->Lip].P; From.F = P[K->Lip].F; From.N = P[K->Lip].U;
		Far.C = P[FMath::Min(P.Num() - 1, K->Lip + K->Hole)].P;
	}
	else
	{
		const FBellyKick* K = nullptr;
		for (const FBellyKick& Q : Kicks) if (!K || FMath::Abs(Apart(Q.At, Kick, L.Lap)) < FMath::Abs(Apart(K->At, Kick, L.Lap))) K = &Q;
		if (!K) return FVector::ZeroVector;
		From = Spot(K->At - 0.5);
		Far = Spot(K->At + K->Gap + 1.0);
	}
	constexpr double Dt = 0.01;
	const double Gap = FVector::Dist2D(From.C, Far.C), Off = Takeoff(Throw(From, Far), Gap), Long = Gap * Share;
	FVector P = From.C + From.N * FBellyState::Radius, W = From.F * Off + From.N * (Hop * BellySim::HopUp);
	for (double T = 0.0; T < 20.0 && FVector::Dist2D(P, From.C) < Long; T += Dt) { const double Now = W.Size(); W -= W * (BellySim::Drag(Now) * 0.9 * Dt / Now); W.Z -= L.Gravity * Dt; P += W * Dt; }
	To = W.GetSafeNormal();
	return P;
}

void FBellyTrack::Hoop(float Kick, float Share, float Radius)
{
	FVector To;
	const FVector At = Flight(Kick, Share, 0.35f, 0, To);
	L.Marks.Add({ TEXT("hoop"), At, (float)YawOf(FVector(To.X, To.Y, 0.0)), Radius });
}

void FBellyTrack::FishOver(float Kick, float Share, float Hop, int32 Cut)
{
	FVector To;
	const FVector At = Flight(Kick, Share, Hop, Cut, To);
	FBellyZone& Z = L.Zones.AddDefaulted_GetRef();
	Z.Kind = EBellyZone::Fish;
	Z.At = At;
	Z.Rot = Facing(FVector(To.X, To.Y, 0.0).GetSafeNormal(), FVector::UpVector);
	Z.Half = FVector(1.2, 1.2, 1.2);
	if (L.Number > BellyLevels::Easy) Z.Half = FVector(1.7, 1.7, 1.7);          // at seventy metres a second nobody aims at a spot
	FBellySpot Under;
	BellySim::Find(L, At, nullptr, &Under);
	Z.Way = Under ? Under.Way : Kick;
}

void FBellyTrack::Strips()
{
	if (L.Number > BellyLevels::Easy)
	{
		for (const FCutKick& K : CutKicks)
		{
			// the same for the ramps of the short cuts
			TArray<FBellyRibbon::FPoint>& Q = L.Ribbons[K.Ribbon].Points;
			FBellySpot From, Far;
			From.C = Q[K.Lip].P; From.F = Q[K.Lip].F;
			Far.C = Q[FMath::Min(Q.Num() - 1, K.Lip + K.Hole)].P;
			double V = Throw(From, Far);
			const float Off = Takeoff(V, FVector::Dist2D(From.C, Far.C));
			const int32 Foot = FMath::Max(2, K.Lip - FMath::RoundToInt32((K.Run + 5.0) / Ds));
			for (int32 k = K.Lip; k > FMath::Max(1, Foot - 2); --k)
			{
				Q[k].Least = (float)V;
				const double Dip = K.Run > 1.0 ? FMath::Max(0.0, (Q[K.Lip].F.Z - Q[Foot].F.Z) / K.Run) : 0.0;
				V = FMath::Sqrt(V * V + 2.0 * Ds * FMath::Max(-4.0, L.Gravity * Q[k - 1].F.Z + BellySim::Rub * (20.0 + V * V * Dip) + BellySim::Drag(V)));
			}
			for (int32 k = 2; k < 16 && Foot - k > 0; ++k) { if (Q[Foot - k].bGap) break; if (Q[Foot - k].Least <= 0.f) Q[Foot - k].Least = FMath::Max(8.f, (float)V - 0.9f * (k - 2)); }
			for (int32 k = 0; k < 2; ++k)
			{
				const FBellyRibbon::FPoint& S = Q[k ? K.Lip - 2 : Foot];
				FBellyZone& Z = L.Zones.AddDefaulted_GetRef();
				Z.Kind = EBellyZone::Boost;
				Z.At = S.P + S.U * 2.0;
				Z.Rot = Facing(S.F, S.U);
				Z.Half = FVector(k ? 1.6 : 2.6, S.Half, 3.0);
				Z.Push = S.F * 3.0;
				Z.Least = k ? Off : (float)V * 1.05f + 1.5f;
				Z.Way = S.Way;
			}
		}
		// far, and with the wind in the face: this has to be right, or nobody ever gets to the other side
		TArray<FBellyRibbon::FPoint>& P = L.Ribbons[0].Points;
		const int32 N = P.Num();
		const double Step = L.Lap / N;
		for (const FBellyKick& K : Kicks)
		{
			const double Run = RunOf(K);
			const int32 Lip = FMath::RoundToInt32(K.At / Step), Foot = FMath::RoundToInt32((K.At - Run - 5.0) / Step);
			double V = Throw(Spot(K.At - 0.5), Spot(K.At + K.Gap + 1.0));
			const float Off = Takeoff(V, K.Gap);
			for (int32 k = Lip; k > Foot - 3; --k)
			{
				P[(k + N) % N].Least = (float)V;
				const double Dip = 2.0 * K.Up / (Run * Run);
				V = FMath::Sqrt(V * V + 2.0 * Step * (L.Gravity * P[(k - 1 + N) % N].F.Z + BellySim::Rub * (20.0 + V * V * Dip) + BellySim::Drag(V)));
			}
			for (int32 k = 3; k < 24; ++k) if (float& Has = P[(Foot - k + N) % N].Least; Has <= 0.f) Has = FMath::Max(8.f, (float)V - 0.45f * (k - 3));
			// one at the foot of the ramp, and for a long way over one more at its end
			for (int32 k = 0; k < (K.Gap > 24.f ? 2 : 1); ++k)
			{
				const FBellySpot S = Spot(k ? K.At - 4.0 : Foot * Step);
				FBellyZone& Z = L.Zones.AddDefaulted_GetRef();
				Z.Kind = EBellyZone::Boost;
				Z.At = S.C + S.N * 2.0;
				Z.Rot = Facing(S.F, S.N);
				Z.Half = FVector(2.6, S.Half, 3.0);
				Z.Push = S.F * 3.0;
				Z.Least = k ? Off : (float)V * 1.05f + 1.5f;
				Z.Way = S.Way;
			}
		}
	}
	else for (const FBellyKick& K : Kicks)
	{
		const double Run = RunOf(K);
		const FBellySpot S = Spot(K.At - Run - 5.0), Lip = Spot(K.At - 0.5), Far = Spot(K.At + K.Gap + 1.0);
		// without a jump, and with something to spare
		double Need = 12.0;
		for (; Need < 60.0; Need += 0.5) { const double X = K.Gap + 1.5, T = X / Need; if (Lip.F.Z / FMath::Max(Lip.F.Size2D(), 0.1) * X - 0.5 * L.Gravity * T * T >= Far.C.Z - Lip.C.Z) break; }
		FBellyZone& Z = L.Zones.AddDefaulted_GetRef();
		Z.Kind = EBellyZone::Boost;
		Z.At = S.C + S.N * 2.0;
		Z.Rot = Facing(S.F, S.N);
		Z.Half = FVector(2.6, S.Half, 3.0);
		Z.Push = S.F * 3.0;
		Z.Least = (float)FMath::Sqrt(Need * Need * 1.12 + 2.0 * L.Gravity * FMath::Max(0.0, Lip.C.Z - S.C.Z));
		Z.Way = S.Way;
	}
	for (const FStunt& Q : Stunts)
	{
		const FBellySpot S = Spot((float)Q.From - 7.f);
		FBellyZone& Z = L.Zones.AddDefaulted_GetRef();
		Z.Kind = EBellyZone::Boost;
		Z.At = S.C + S.N * 2.0;
		Z.Rot = Facing(S.F, S.N);
		Z.Half = FVector(2.6, S.Half, 3.0);
		Z.Push = S.F * 3.0;
		Z.Least = L.Ribbons[0].Points[FMath::Clamp(S.Piece, 0, L.Ribbons[0].Points.Num() - 1)].Least * (Q.Kind ? 1.30f : 1.12f) + 2.f;
		Z.Way = S.Way;
	}
	// nobody walks up a wall: whoever is too slow there slides off it, and after a fall everybody would be
	TArray<FBellyRibbon::FPoint>& P = L.Ribbons[0].Points;
	const int32 N = P.Num();
	const double Step = L.Lap / N;
	for (const FRange& Q : Walls)
	{
		const int32 A = FMath::RoundToInt32(Q.From / Step), E = FMath::RoundToInt32(Q.To / Step);
		double Bent = 0.0;
		for (int32 k = A; k + 8 < E; ++k) Bent = FMath::Max(Bent, FMath::Abs(FMath::FindDeltaAngleRadians(P[(k + N) % N].Head(), P[(k + 8) % N].Head())) / (8.0 * Step));
		const float Fast = (float)FMath::Sqrt(0.75 * L.Gravity / FMath::Max(Bent, 1.0 / 140.0));
		for (int32 k = A - FMath::RoundToInt32(42.0 / Step); k <= E; ++k) { float& Has = P[(k + N) % N].Least; Has = FMath::Max(Has, Fast); }
		const FBellySpot S = Spot(Q.From - 46.f);
		FBellyZone& Z = L.Zones.AddDefaulted_GetRef();
		Z.Kind = EBellyZone::Boost;
		Z.At = S.C + S.N * 2.0;
		Z.Rot = Facing(S.F, S.N);
		Z.Half = FVector(2.6, S.Half, 3.0);
		Z.Push = S.F * 3.0;
		Z.Least = Fast * 1.10f + 2.f;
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

/** Some things are higher than they are wide */
static float FootOf(const FString& Kind, float Size)
{
	static const TMap<FString, float> Shares = { { TEXT("rocket"), 0.46f }, { TEXT("idol"), 0.52f }, { TEXT("ship"), 0.56f }, { TEXT("temple"), 0.95f }, { TEXT("dish"), 0.50f }, { TEXT("vent"), 0.8f }, { TEXT("dome"), 1.25f } };
	const float* K = Shares.Find(Kind);
	return K ? Size * *K : Size;
}

bool FBellyTrack::Mark(const TCHAR* Kind, float From, float To, float Far, float Size1, float Tall, float Mound)
{
	FBellyLand& G = L.Land;
	const float Size = FootOf(Kind, Size1);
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
		if (Base < L.Shore() + 2.0) return;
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
	L.Marks.Add({ Kind, FVector(At.X, At.Y, G.At(At.X, At.Y)), (float)YawOf(Best->Out * -1.0), Size1 });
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
		if (Z < L.Shore() + 1.8) continue;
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
	const float Foot = FootOf(Kind, Size);
	for (const FBellyRibbon& B : L.Ribbons) for (const FBellyRibbon::FPoint& Q : B.Points) if (FVector::Dist2D(Q.P, At) < Q.Half + FMath::Min(Out - 0.6f, Foot * 0.6f)) { if (IsRunningCommandlet()) UE_LOG(LogTip, Display, TEXT("BOT mark level %d: no place for a %s at %.0f"), L.Number, Kind, Way); return; }
	L.Trees.RemoveAll([&](const FBellyLevel::FTree& T) { return FVector::Dist2D(T.At, At) < FMath::Max(3.f, Foot * 0.7f); });
	if (Out >= 8.f) Raise(At, S.C.Z - 0.9, Foot * 0.8);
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
void FBellyTrack::Over(const TCHAR* Kind, float From, float To, float Every, int32 Cut)
{
	for (float W = From; W <= To; W += Every)
	{
		if (Cut > 0)
		{
			const FBellySpot S = Spot(W, 0.f, Cut);
			if (S && !S.bGap) L.Marks.Add({ Kind, S.C, (float)YawOf(FVector(S.F.X, S.F.Y, 0.0)), (float)S.Half + 0.55f });
			continue;
		}
		// not where somebody flies through it, and not at an arch
		bool bFree = true;
		for (const FBellyKick& K : Kicks) { const double D = Apart(W, K.At, L.Lap); if (D > -12.0 && D < K.Gap + 40.0) bFree = false; }
		for (int32 c = 0; c < L.Checks.Num(); c += L.Gate) if (FMath::Abs(Apart(W, L.Checks[c], L.Lap)) < 9.0) bFree = false;
		if (!bFree) continue;
		const FBellySpot S = Spot(W);
		// what stands beside a road that hangs in the air, or turns over, stands on nothing. Only the gates of the sky may
		if ((S.bFree || S.bTurned) && L.World != EBellyWorld::Sky) continue;
		if (S.bTurned) continue;
		// where a cut runs beside the lap its posts would stand on the ice
		for (int32 r = 1; r < L.Ribbons.Num() && bFree; ++r) for (const FBellyRibbon::FPoint& Q : L.Ribbons[r].Points) for (const double Sg : { -1.0, 1.0 }) if (FVector::Dist2D(Q.P, S.C + S.R * (Sg * (S.Half + 1.3))) < Q.Half + 0.8) bFree = false;
		if (bFree) L.Marks.Add({ Kind, S.C, (float)YawOf(FVector(S.F.X, S.F.Y, 0.0)), (float)S.Half + 0.55f });
	}
}

void FBellyTrack::Perch(const TCHAR* Kind, float Way, float Side, float Far, float Radius, float Size, float Up, float Turn)
{
	const FBellySpot S = Spot(Way);
	const FVector Out = FVector(S.R.X, S.R.Y, 0.0).GetSafeNormal() * (Side > 0.f ? 1.0 : -1.0), At = S.C + Out * (S.Half + Far + Radius) + FVector(0, 0, Up);
	for (const FBellyRibbon& B : L.Ribbons) for (const FBellyRibbon::FPoint& Q : B.Points)
		if (FVector::Dist2D(Q.P, At) < Radius + Q.Half + 3.0 && Q.P.Z > At.Z - Radius * 1.3 - 4.0 && Q.P.Z < At.Z + 30.0) { UE_LOG(LogTip, Display, TEXT("level %d: no air for a %s at %.0f"), L.Number, Kind, Way); return; }
	for (const FBellyLevel::FIsle& Q : L.Isles) if (FVector::Dist(Q.At, At) < Q.R + Radius + 2.0) { UE_LOG(LogTip, Display, TEXT("level %d: an island is in the way of a %s at %.0f"), L.Number, Kind, Way); return; }
	L.Isles.Add({ At, Radius, Radius * 1.15f });
	L.Marks.Add({ Kind, At - FVector(0, 0, 0.15), (float)YawOf(Out * -1.0) + Turn, Size });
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
		if (i) for (int32 Try = 0; Try < (L.Number > BellyLevels::Easy ? 160 : 40); ++Try)
		{
			// whoever starts again there needs a run-up for the next hole
			bool bBad = false;
			for (const FBellyKick& K : Kicks) { const double D = Apart(W, K.At, L.Lap); if (D > -85.0 && D < K.Gap + 45.0) bBad = true; }
			for (const FStunt& K : Stunts) { const double D = Apart(W, K.From, L.Lap); if (D > -60.0 && D < K.To - K.From + 40.0) bBad = true; }
			for (const FRange& K : Walls) { const double D = Apart(W, K.From, L.Lap); if (D > -60.0 && D < K.To - K.From + 40.0) bBad = true; }
			if (!bBad) break;
			W += 6.0;
		}
		L.Checks.Add(FMath::Min(W, L.Lap - 40.0));
	}
}

// ------------------------------------------------------------------------------------------------ the ten, and five more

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
		// far enough apart that nobody who is fast meets the next ramp from below
		T.Cut(TEXT("Yacht Hopping"), 1583, 2309, 3.f, { { 100, 22, 1.8f, 0.9f }, { 228, 22, 1.8f, 0.9f }, { 346, 22, 1.8f, 0.9f } }, 7.f);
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
		// first below the bridge, then the ramp: the other way round everybody meets the bridge
		const int32 C = T.Cut(TEXT("The Chopstick"), 1414, 1938, 3.2f, { { 108, 16, 1.6f, 0.8f } });
		T.Cut(TEXT("The Other Chopstick"), 819, 1396, 3.2f, { { 26, 20, 1.7f, 0.8f }, { 160, 20, 1.6f, 0.8f } });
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

	// -------------------------------------------------------------------------------------------- and five for people who have finished those

	void Level11(FBellyLevel& L)
	{
		L.Name = TEXT("Interglacios");
		L.World = EBellyWorld::Cave;
		L.Tune = TEXT("cavern");
		L.Motto = TEXT("Inside an iceberg. It floats. Mostly.");
		// in through the holes comes the morning, then the evening, and then something green
		L.Day = { { 0.f, 95.f }, { 0.20f, 190.f }, { 0.42f, 350.f }, { 0.55f, 432.f }, { 0.66f, 500.f }, { 0.80f, 610.f }, { 1.f, 720.f } };
		L.IceTop = FLinearColor(0.58f, 0.89f, 1.f);
		L.IceDeep = FLinearColor(0.03f, 0.28f, 0.62f);
		L.Laps = 2;
		FBellyTrack T(L);
		T.Tightest = 20.0;
		T.Roomy = 0.15;
		T.Ring(TEXT("interlagos"), 5.8f, 1.f, 18.f);
		T.Heights({ { 0, 46 }, { 150, 43 }, { 260, 28 }, { 390, 8 }, { 470, 4 }, { 560, 12 }, { 690, 30 }, { 772, 16 }, { 890, 16 }, { 985, 29 }, { 1100, 12 }, { 1200, 6 }, { 1290, 4 }, { 1430, 22 }, { 1478, 22 }, { 1620, 22 }, { 1700, 14 }, { 1800, 4 },
			{ 1920, 27 }, { 2040, 8 }, { 2130, 22 }, { 2250, 34 }, { 2330, 24 }, { 2430, 5 }, { 2520, 13 }, { 2630, 24 }, { 2760, 30 }, { 2900, 42 }, { 3060, 54 }, { 3180, 48 } });
		T.Kick(150, 46, 3.2f, 1.f, 0.23f, 0.2f);
		T.Loop(772, 12);
		T.Kick(985, 58, 3.f, 1.f, 0.22f, 0.24f);
		T.Roll(1478, 130, 7.5f);
		T.Kick(2520, 22, 1.8f, 0.8f, 0.18f, 0.2f);
		T.Kick(3064, 40, 2.6f, 1.f, 0.2f, 0.2f);
		T.Wall(510, 650, -62);
		T.Bowl(1700, 1815, 2.6f);
		T.Open(2484, 2596);
		T.Free(2484, 2596);
		T.Lay();
		T.bBare = true;
		const int32 C = T.Cut(TEXT("The Crevasse"), 1928, 2410, 2.9f, { { 74, 44, 1.9f, 0.9f } });
		Common(T, { 26.f, 1.f, 0.30f, 170.f, 21, 7.f }, 3);
		L.Aurora = 1.f;
		for (float W : { 440.f, 1330.f, 1905.f, 2130.f, 2690.f }) T.Pad(W, 0.f);
		int32 n = 0;
		for (float W : { 250.f, 470.f, 700.f, 1130.f, 1300.f, 1660.f, 1850.f, 2160.f, 2320.f, 2660.f, 2860.f, 3180.f }) T.Beans(W, n++ % 2 ? -3.6f : 3.6f);
		T.Fish(590, 3.4f, 0.8f);
		T.FishOver(985, 0.55f, 1.f);
		T.FishOver(0, 0.5f, 1.f, C);
		T.Seal(1250, -2.6f);
		T.Seal(2820, 2.6f);
		T.Slider(TEXT("find_fridge"), 1150, 0.9f, 3.8f, 3.2f);
		T.Slider(TEXT("find_boombox"), 2930, 0.9f, 3.8f, 2.8f);
		T.Place(330, TEXT("S do Sardine"));
		T.Place(505, TEXT("Curva do Cold"));
		T.Place(700, TEXT("Reta Frosta"));
		T.Place(1215, TEXT("Descida do Frio"));
		T.Place(1385, TEXT("Ferra-brr-dura"));
		T.Place(1700, TEXT("Frozen Orange"));
		T.Place(1985, TEXT("Pinguinhinho"));
		T.Place(2235, TEXT("Bico de Penguin"));
		T.Place(2360, TEXT("Mergulp"));
		T.Place(2615, TEXT("Juncold"));
		T.Place(2790, TEXT("Subida dos Blocks"));
		T.Place(3150, TEXT("Arcticbancadas"));
		T.Say(30, TEXT("Welcome inside. Please do not lick the walls."));
		T.Say(440, TEXT("In a moment the wall is the road. Be nice to it."));
		T.Say(735, TEXT("A loop. Somebody stopped at the top once. He is that mammoth."));
		T.Say(1430, TEXT("The corkscrew. If you feel sick: that is the beans."));
		T.Say(2440, TEXT("No barriers here. The budget melted."));
		T.Say(2960, TEXT("Daylight! No. Just another hole in the roof."));
		T.Fan(1240, 1, TEXT("cheer"));
		T.Fan(1960, -1, TEXT("wave"));
		T.Fan(2700, 1, TEXT("facepalm"));
		T.Fan(3010, -1, TEXT("dance"));
		T.Stand(1160, 1, 26.f, 5);
		T.Stand(2700, -1, 26.f, 5);
		// ---- somebody was here before
		T.Thing(TEXT("ship"), 1120, -1, 30.f, 42.f, 62.f);
		T.Thing(TEXT("model:find_mammoth"), 700, 1, 13.f, 8.f, 20.f);
		T.Thing(TEXT("model:find_mammoth"), 2200, -1, 13.f, 7.f, -30.f);
		T.Mark(TEXT("idol"), 1850, 2950, 26.f, 27.f, 27.f, 3.f);
		T.Over(TEXT("fangs"), 1236, 1346, 22);
		T.Over(TEXT("fangs"), 2766, 2960, 24);
		T.Over(TEXT("rib"), 318, 440, 13);
		T.Over(TEXT("rib"), 1830, 1890, 12);
		T.Over(TEXT("flags"), 22, 112, 30);
		T.Over(TEXT("flags"), 3190, 3250, 30);
		T.Over(TEXT("fangs"), 14, 150, 24, C);
		T.Row(TEXT("gems"), 230, 480, 42, 0, 7.5f, 5.f);
		T.Row(TEXT("gems"), 660, 760, 34, 0, 9.f, 8.f);
		T.Row(TEXT("gems"), 1060, 1200, 40, 0, 9.f, 7.f);
		T.Row(TEXT("gems"), 1640, 1980, 44, 0, 8.f, 6.f);
		T.Row(TEXT("gems"), 2110, 2460, 46, 0, 8.5f, 7.f);
		T.Row(TEXT("igloo"), 3110, 3240, 32, 1, 11.f, 3.6f);
		T.Row(TEXT("igloo"), 60, 130, 34, -1, 12.f, 3.6f);
		T.Thing(TEXT("snowman"), 1560, 1, 11.f, 7.f);
		T.Thing(TEXT("snowman"), 2720, 1, 10.f, 6.f);
		T.Terraces(9);
	}

	void Level12(FBellyLevel& L)
	{
		L.Name = TEXT("Mount Panoramagma");
		L.World = EBellyWorld::Fire;
		L.Tune = TEXT("magma");
		L.Motto = TEXT("Ice on a volcano. The insurance company laughed, then it cried.");
		L.Day = { { 0.f, 330.f }, { 0.16f, 410.f }, { 0.28f, 452.f }, { 0.40f, 505.f }, { 0.55f, 640.f }, { 0.74f, 790.f }, { 0.90f, 885.f }, { 1.f, 920.f } };
		L.IceTop = FLinearColor(0.78f, 0.90f, 0.96f);
		L.IceDeep = FLinearColor(0.07f, 0.27f, 0.46f);
		L.Laps = 2;
		FBellyTrack T(L);
		T.Tightest = 20.0;
		T.Roomy = 0.15;
		T.Ring(TEXT("bathurst"), 5.6f, 1.f, 17.f);
		T.Heights({ { 0, 10 }, { 150, 9 }, { 207, 10 }, { 330, 21 }, { 400, 22 }, { 600, 34 }, { 718, 34 }, { 860, 52 }, { 980, 62 }, { 1090, 66 }, { 1230, 98 }, { 1290, 102 }, { 1400, 94 }, { 1500, 111 }, { 1600, 103 }, { 1720, 119 }, { 1850, 125 }, { 1950, 116 }, { 2060, 127 },
			{ 2180, 104 }, { 2300, 90 }, { 2400, 66 }, { 2469, 58 }, { 2600, 60 }, { 2760, 58 }, { 2900, 33 }, { 3030, 20 }, { 3120, 30 }, { 3230, 18 }, { 3310, 14 }, { 3440, 19 }, { 3560, 8 }, { 3700, 15 }, { 3800, 10 } });
		T.Kick(330, 64, 4.f, 1.5f, 0.26f, 0.2f);
		T.Loop(600, 12, -1);
		T.Kick(2040, 26, 1.4f, 0.8f, 0.12f, 0.2f);
		T.Kick(2790, 110, 6.f, 2.f, 0.26f, 0.26f);
		T.Kick(3120, 40, 2.5f, 1.f, 0.18f, 0.2f);
		T.Open(3305, 3432);
		T.Free(3305, 3432);
		T.Lay();
		T.bBare = true;
		const int32 C = T.Cut(TEXT("The Chimney"), 984, 1514, 2.9f, { { 84, 26, 1.8f, 0.9f }, { 186, 28, 1.8f, 0.9f } });
		const int32 D = T.Cut(TEXT("The Lava Tube"), 2152, 3034, 2.9f, { { 110, 34, 1.9f, 0.9f }, { 262, 42, 2.f, 0.9f }, { 420, 46, 2.1f, 0.9f } });
		Common(T, { 40.f, 1.4f, 0.55f, 330.f, 22, 7.f }, 4);
		for (float W : { 1060.f, 1340.f, 1700.f, 2110.f, 2500.f, 3570.f }) T.Pad(W, 0.f);
		int32 n = 0;
		for (float W : { 260.f, 470.f, 800.f, 1020.f, 1270.f, 1450.f, 1660.f, 1900.f, 2200.f, 2420.f, 2620.f, 3040.f, 3480.f, 3760.f }) T.Beans(W, n++ % 2 ? -3.5f : 3.5f);
		T.Fish(1600, 4.4f);
		T.FishOver(2790, 0.5f, 1.f);
		T.FishOver(1, 0.5f, 1.f, D);
		T.Seal(1440, 2.5f);
		T.Slider(TEXT("find_meteor"), 890, 1.0f, 3.8f, 2.8f);
		T.Slider(TEXT("find_toaster"), 1880, 0.9f, 3.8f, 3.0f);
		T.Slider(TEXT("find_meteor"), 2700, 1.1f, 3.8f, 2.4f);
		T.Place(225, TEXT("Hell Corner. Literally."));
		T.Place(450, TEXT("Molten Straight"));
		T.Place(990, TEXT("Griffins Singe"));
		T.Place(1150, TEXT("The Cooking"));
		T.Place(1370, TEXT("Reheat Park"));
		T.Place(1520, TEXT("Sulphur Park"));
		T.Place(1735, TEXT("McFlammy Park"));
		T.Place(1960, TEXT("Fryline"));
		T.Place(2130, TEXT("The Ashes"));
		T.Place(2320, TEXT("The Deep Fryer"));
		T.Place(2480, TEXT("Burnt Elbow"));
		T.Place(2660, TEXT("Hot Rod Straight"));
		T.Place(3300, TEXT("The Cheese (Melted)"));
		T.Place(3820, TEXT("Curry's Corner"));
		T.Say(30, TEXT("Ice, on a volcano. Nobody asked how."));
		T.Say(560, TEXT("The loop. It has a nice view of the lava. Twice."));
		T.Say(745, TEXT("Whoever this was, it did not brake."));
		T.Say(1080, TEXT("Up to the crater. It gets warmer. Everything gets warmer."));
		T.Say(1935, TEXT("The ice up here is fresh every morning. So is the lava."));
		T.Say(2100, TEXT("Down through the Deep Fryer. Keep your flippers inside."));
		T.Say(2690, TEXT("One hundred and ten metres of nothing. Eat something first."));
		T.Say(3260, TEXT("No barriers. They melted."));
		T.Fan(1310, 1, TEXT("wave"));
		T.Fan(1810, -1, TEXT("cheer"));
		T.Fan(2580, 1, TEXT("point"));
		T.Fan(3620, -1, TEXT("dance"));
		T.Stand(1420, -1, 30.f, 6);
		T.Stand(2600, -1, 30.f, 6);
		T.Stand(3700, 1, 26.f, 5);
		// ---- what lives on a volcano, or did
		T.Over(TEXT("bones"), 756, 936, 8.5f);
		T.Thing(TEXT("skull"), 958, -1, 11.f, 12.f, 40.f);
		T.Thing(TEXT("skull"), 958, 1, 11.f, 12.f, -40.f);
		T.Over(TEXT("bow"), 1120, 1230, 52);
		T.Over(TEXT("bow"), 2210, 2330, 58);
		T.Over(TEXT("bow"), 3480, 3570, 44);
		T.Over(TEXT("bones"), 170, 240, 8.5f, D);
		T.Row(TEXT("torch"), 24, 184, 20, 0, 2.4f, 1.3f);
		T.Row(TEXT("torch"), 2520, 2770, 24, 0, 2.4f, 1.3f);
		T.Row(TEXT("torch"), 3590, 3890, 26, 0, 2.4f, 1.3f);
		T.Row(TEXT("torch"), 1780, 1930, 24, 0, 2.4f, 1.2f);
		T.Row(TEXT("vent"), 420, 590, 56, 0, 18.f, 4.4f);
		T.Row(TEXT("vent"), 1000, 1500, 90, 0, 16.f, 3.8f);
		T.Row(TEXT("vent"), 2900, 3280, 74, 0, 17.f, 4.6f);
		T.Row(TEXT("gems"), 260, 560, 60, 0, 8.f, 6.f);
		T.Row(TEXT("gems"), 1560, 2040, 66, 0, 8.f, 6.f);
		T.Row(TEXT("gems"), 2640, 3260, 74, 0, 8.f, 7.f);
		T.Mark(TEXT("idol"), 1500, 3300, 32.f, 32.f, 32.f, 6.f);
		T.Over(TEXT("flags"), 3850, 3890, 30);
		T.Terraces(12);
	}

	void Level13(FBellyLevel& L)
	{
		L.Name = TEXT("Road Atlantis");
		L.World = EBellyWorld::Deep;
		L.Tune = TEXT("abyss");
		L.Motto = TEXT("Good location, terrible drainage.");
		L.Day = { { 0.f, 205.f }, { 0.22f, 300.f }, { 0.44f, 415.f }, { 0.55f, 465.f }, { 0.68f, 560.f }, { 0.86f, 690.f }, { 1.f, 745.f } };
		L.IceTop = FLinearColor(0.56f, 0.95f, 0.94f);
		L.IceDeep = FLinearColor(0.02f, 0.36f, 0.44f);
		L.Gravity = 15.0;
		L.Laps = 2;
		FBellyTrack T(L);
		T.Tightest = 21.0;
		T.Roomy = 0.15;
		T.Ring(TEXT("roadatlanta"), 5.8f, 1.f, 17.f);
		T.Heights({ { 0, 42 }, { 100, 40 }, { 200, 28 }, { 330, 22 }, { 470, 52 }, { 560, 56 }, { 670, 42 }, { 760, 58 }, { 880, 46 }, { 1000, 28 }, { 1100, 38 }, { 1180, 20 }, { 1320, 30 }, { 1438, 30 }, { 1560, 18 }, { 1700, 12 }, { 1780, 24 }, { 1890, 37 }, { 1980, 34 },
			{ 2141, 32 }, { 2270, 45 }, { 2420, 22 }, { 2560, 8 }, { 2700, 12 }, { 2996, 12 }, { 3110, 22 }, { 3230, 36 }, { 3300, 27 }, { 3400, 50 }, { 3480, 60 }, { 3600, 47 }, { 3700, 43 } });
		T.Kick(110, 44, 3.f, 1.f, 0.22f, 0.2f);
		T.Loop(1320, 12);
		T.Wall(1722, 1768, 70);
		T.Roll(1990, 140, 7.5f, -1);
		T.Kick(2290, 130, 7.f, 2.f, 0.26f, 0.28f);
		T.Loop(2700, 12, 1);
		T.Loop(2878, 12, -1);
		T.Open(3330, 3432);
		T.Free(3330, 3432);
		T.Lay();
		T.bBare = true;
		const int32 C = T.Cut(TEXT("The Whale's Throat"), 952, 1642, 2.9f, { { 180, 60, 2.4f, 1.f } });
		const int32 D = T.Cut(TEXT("The Drain"), 3160, 3722, 2.9f, { { 130, 34, 1.9f, 0.9f }, { 286, 38, 2.f, 0.9f } });
		Common(T, { 26.f, 1.f, 0.75f, 330.f, 23, -88.f }, 4);
		for (float W : { 440.f, 820.f, 1230.f, 1920.f, 2560.f, 3320.f }) T.Pad(W, 0.f);
		int32 n = 0;
		for (float W : { 230.f, 480.f, 720.f, 940.f, 1140.f, 1530.f, 1820.f, 2180.f, 2520.f, 3040.f, 3200.f, 3450.f, 3700.f }) T.Beans(W, n++ % 2 ? -3.6f : 3.6f);
		T.Fish(1745, -3.4f, 0.8f);
		T.FishOver(2290, 0.5f, 1.f);
		T.FishOver(0, 0.5f, 1.f, D);
		T.Seal(540, 2.6f);
		T.Seal(2600, -2.6f);
		T.Slider(TEXT("jellyfish"), 900, 1.1f, 3.8f, 3.0f);
		T.Slider(TEXT("find_anchor"), 1580, 1.0f, 3.8f, 2.8f);
		T.Slider(TEXT("jellyfish"), 3080, 1.1f, 3.8f, 2.6f, 0.4f);
		T.Place(345, TEXT("Squid Pro Quo"));
		T.Place(610, TEXT("Kelp Yourself"));
		T.Place(840, TEXT("The Eels"));
		T.Place(1180, TEXT("Neptune's Knee"));
		T.Place(1500, TEXT("The Blowhole"));
		T.Place(1700, TEXT("Wall of Wet"));
		T.Place(1890, TEXT("Doric Dip"));
		T.Place(2230, TEXT("Mariana Flop"));
		T.Place(2620, TEXT("Double Bubble"));
		T.Place(3050, TEXT("Anchor Management"));
		T.Place(3465, TEXT("Porpoise-Built Bend"));
		T.Place(3635, TEXT("Last Gasp"));
		T.Say(30, TEXT("Atlantis. You can hold your breath for four laps. It is two."));
		T.Say(290, TEXT("Do not touch the arms. They touch back."));
		T.Say(1275, TEXT("The loop. Bubbles go up. You go everywhere."));
		T.Say(1945, TEXT("This corkscrew was a narwhal's idea."));
		T.Say(2235, TEXT("One hundred and thirty metres through open water. Technically you swim."));
		T.Say(2640, TEXT("Two loops. One for science, one out of spite."));
		T.Say(3295, TEXT("No barriers. The current took them."));
		T.Fan(560, 1, TEXT("wave"));
		T.Fan(1240, -1, TEXT("cheer"));
		T.Fan(2540, 1, TEXT("nope"));
		T.Fan(3560, -1, TEXT("clap"));
		T.Stand(520, -1, 28.f, 6);
		T.Stand(1860, 1, 26.f, 5);
		T.Stand(3560, 1, 26.f, 5);
		// ---- there was a city here once. Its owners say it is only closed
		T.Over(TEXT("arm"), 318, 400, 14);
		T.Thing(TEXT("squid"), 356, 1, 15.f, 13.f);
		T.Thing(TEXT("squid"), 356, -1, 15.f, 13.f);
		T.Over(TEXT("pylon"), 22, 92, 34);
		T.Over(TEXT("pylon"), 850, 1130, 40);
		T.Over(TEXT("pylon"), 1480, 1690, 42);
		T.Over(TEXT("pylon"), 2450, 2620, 42);
		// it swallows one before the jump and lets one out a long way after it
		T.Over(TEXT("bones"), 22, 166, 7.5f, C);
		T.Over(TEXT("bones"), 330, 520, 7.5f, C);
		T.Row(TEXT("column"), 180, 300, 17, 0, 3.6f, 9.f);
		T.Row(TEXT("column"), 1200, 1300, 17, 0, 3.6f, 10.f);
		T.Row(TEXT("column"), 2440, 2680, 21, 0, 4.f, 10.f);
		T.Row(TEXT("column"), 3500, 3750, 25, 0, 3.6f, 9.f);
		T.Mark(TEXT("temple"), 2420, 3100, 24.f, 22.f, 16.f, 5.f);
		T.Mark(TEXT("temple"), 500, 1200, 24.f, 18.f, 14.f, 4.f);
		T.Mark(TEXT("idol"), 1500, 3400, 28.f, 28.f, 28.f, 3.f);
		T.Mark(TEXT("ship"), 1440, 2440, 30.f, 44.f, 40.f, 3.f);
		T.Thing(TEXT("model:find_submarine"), 1600, 1, 22.f, 20.f, 60.f);
		T.Thing(TEXT("model:find_anchor"), 3260, 1, 14.f, 14.f, 20.f);
		T.Thing(TEXT("model:find_chest"), 700, 1, 10.f, 6.f);
		T.Thing(TEXT("model:find_moai"), 1010, 1, 11.f, 11.f);
		T.Thing(TEXT("model:find_moai"), 1035, 1, 14.f, 13.f, 8.f);
		T.Thing(TEXT("model:find_moai"), 1062, 1, 11.f, 10.f, -8.f);
		T.Thing(TEXT("model:find_fridge"), 2110, -1, 10.f, 6.f, 25.f);
		T.Thing(TEXT("clam"), 640, -1, 9.f, 5.f);
		T.Thing(TEXT("clam"), 1560, -1, 10.f, 6.f);
		T.Thing(TEXT("clam"), 2500, 1, 10.f, 6.f);
		T.Thing(TEXT("clam"), 3600, -1, 9.f, 5.f);
		T.Row(TEXT("vent"), 420, 1180, 95, 0, 13.f, 3.2f);
		T.Row(TEXT("vent"), 2360, 3000, 90, 0, 14.f, 3.6f);
		T.Terraces(8);
	}

	void Level14(FBellyLevel& L)
	{
		L.Name = TEXT("Moonza");
		L.World = EBellyWorld::Moon;
		L.Tune = TEXT("orbit");
		L.Motto = TEXT("No air, no rules, no toilets.");
		// up there a day takes four weeks. We have made it shorter
		L.Day = { { 0.f, 9.f }, { 0.12f, 60.f }, { 0.34f, 215.f }, { 0.52f, 395.f }, { 0.60f, 448.f }, { 0.72f, 560.f }, { 0.90f, 690.f }, { 1.f, 740.f } };
		L.IceTop = FLinearColor(0.78f, 0.90f, 1.f);
		L.IceDeep = FLinearColor(0.07f, 0.30f, 0.66f);
		L.Gravity = 9.0;
		L.Laps = 2;
		FBellyTrack T(L);
		T.Tightest = 22.0;
		T.Roomy = 0.2;
		T.Ring(TEXT("monza"), 6.6f, 1.f, 17.f);
		T.Heights({ { 0, 30 }, { 120, 28 }, { 367, 28 }, { 470, 20 }, { 600, 34 }, { 720, 30 }, { 880, 30 }, { 1000, 40 }, { 1110, 30 }, { 1172, 32 }, { 1290, 18 }, { 1460, 14 }, { 1600, 32 }, { 1740, 22 }, { 1880, 40 }, { 2040, 44 }, { 2130, 34 }, { 2190, 37 }, { 2380, 24 }, { 2540, 14 },
			{ 2730, 30 }, { 2820, 18 }, { 2990, 34 }, { 3180, 34 }, { 3290, 22 }, { 3507, 22 }, { 3640, 12 }, { 3860, 34 }, { 3990, 24 }, { 4050, 26 }, { 4220, 20 }, { 4380, 30 } });
		T.Loop(120, 25);
		T.Wall(910, 1110, 55);
		T.Kick(1172, 110, 3.5f, 1.f, 0.15f, 0.2f);
		T.Kick(2190, 190, 8.f, 2.f, 0.22f, 0.22f);
		T.Roll(2990, 190, 9.f);
		T.Loop(3290, 22, -1);
		T.Wall(3770, 3950, 72);
		T.Kick(4050, 170, 5.f, 2.f, 0.18f, 0.2f);
		T.Lay();
		T.bBare = true;
		const int32 C = T.Cut(TEXT("The Dark Side"), 1432, 2138, 3.2f, { { 96, 52, 2.4f, 1.f }, { 270, 36, 1.8f, 1.f } });
		const int32 D = T.Cut(TEXT("Zero G Lane"), 3544, 4282, 3.2f, { { 90, 56, 2.4f, 1.f }, { 230, 36, 1.8f, 1.f } });
		Common(T, { 26.f, 1.f, 0.5f, 330.f, 24, 14.f }, 4);
		for (float W : { 470.f, 700.f, 1400.f, 1560.f, 2060.f, 2660.f, 2950.f, 3620.f }) T.Pad(W, 0.f);
		int32 n = 0;
		for (float W : { 440.f, 660.f, 860.f, 1140.f, 1380.f, 1640.f, 1920.f, 2120.f, 2560.f, 2760.f, 2940.f, 3240.f, 3680.f, 4000.f, 4400.f }) T.Beans(W, n++ % 2 ? -4.f : 4.f);
		T.Fish(1012, 5.4f, 0.8f);
		T.FishOver(2190, 0.5f, 1.f);
		T.FishOver(0, 0.5f, 1.f, D);
		T.Seal(1590, -3.f);
		T.Slider(TEXT("find_ufo"), 800, 1.2f, 4.2f, 3.f);
		T.Slider(TEXT("find_meteor"), 2640, 1.1f, 4.4f, 2.6f);
		T.Slider(TEXT("find_meteor"), 2700, 1.1f, 4.4f, 2.6f, 0.5f);
		T.Place(600, TEXT("Variante del Crater"));
		T.Place(760, TEXT("Curva Gravity"));
		T.Place(900, TEXT("Curva Basalto"));
		T.Place(1130, TEXT("One Small Step"));
		T.Place(1470, TEXT("Variante della Rocket"));
		T.Place(1720, TEXT("Lesmo Gravity"));
		T.Place(2130, TEXT("Giant Leap"));
		T.Place(2750, TEXT("Variante Asteroidi"));
		T.Place(2985, TEXT("The Docking Manoeuvre"));
		T.Place(3260, TEXT("Orbit"));
		T.Place(3780, TEXT("Parabolica. Literally."));
		T.Say(30, TEXT("The Moon. If you fly too high, wave to your mother."));
		T.Say(90, TEXT("This loop is more than sixty metres high. On the Moon that is medium."));
		T.Say(1105, TEXT("One small step for a penguin. One hundred and ten metres."));
		T.Say(2120, TEXT("One giant leap. Close your beak, there is no air."));
		T.Say(2610, TEXT("Asteroids. They have the right of way."));
		T.Say(3730, TEXT("The Parabolica. For once the name is physics."));
		T.Say(3985, TEXT("Houston, we have a penguin."));
		T.Fan(660, 1, TEXT("wave"));
		T.Fan(1420, -1, TEXT("cheer"));
		T.Fan(2070, 1, TEXT("point"));
		T.Fan(3700, -1, TEXT("dance"));
		T.Stand(700, -1, 30.f, 6);
		T.Stand(1660, 1, 30.f, 6);
		T.Stand(2920, -1, 30.f, 6);
		T.Stand(3700, 1, 30.f, 6);
		// ---- somebody lives here, and it is not cheese. Or is it
		T.Mark(TEXT("rocket"), 3900, 4470, 18.f, 54.f, 54.f, 2.f);
		T.Mark(TEXT("rocket"), 400, 1000, 26.f, 44.f, 44.f, 2.f);
		T.Mark(TEXT("dish"), 1300, 2100, 20.f, 26.f, 24.f, 4.f);
		T.Mark(TEXT("dish"), 2500, 3300, 24.f, 30.f, 28.f, 4.f);
		T.Thing(TEXT("lander"), 1330, 1, 11.f, 10.f, 15.f);
		T.Thing(TEXT("banner"), 1318, 1, 6.5f, 7.f, 90.f);
		T.Thing(TEXT("rover"), 1352, 1, 9.f, 5.f, 60.f);
		T.Thing(TEXT("lander"), 2450, -1, 12.f, 10.f, -20.f);
		T.Thing(TEXT("banner"), 2436, -1, 6.5f, 7.f, 90.f);
		T.Thing(TEXT("rover"), 3640, -1, 9.f, 5.f, -50.f);
		T.Thing(TEXT("monolith"), 2560, 1, 13.f, 15.f, 12.f);
		T.Thing(TEXT("cheese"), 2625, -1, 14.f, 13.f, 30.f);
		T.Thing(TEXT("cheese"), 1230, -1, 14.f, 10.f, 70.f);
		T.Row(TEXT("dome"), 400, 540, 46, 1, 20.f, 11.f);
		T.Row(TEXT("dome"), 4360, 4460, 44, 1, 38.f, 12.f);
		T.Row(TEXT("dome"), 3600, 3690, 44, 1, 24.f, 10.f);
		T.Row(TEXT("solar"), 380, 470, 11, -1, 4.6f, 4.6f);
		T.Row(TEXT("solar"), 2520, 2620, 11, 1, 4.6f, 4.6f);
		T.Row(TEXT("solar"), 3990, 4040, 11, -1, 4.6f, 4.6f);
		T.Row(TEXT("gems"), 1400, 1700, 58, 0, 9.f, 6.f);
		T.Row(TEXT("gems"), 2060, 2180, 50, 0, 9.f, 7.f);
		T.Row(TEXT("gems"), 3520, 3760, 60, 0, 9.f, 7.f);
		T.Over(TEXT("bow"), 1590, 1680, 46);
		T.Over(TEXT("flags"), 22, 100, 28);
		T.Over(TEXT("flags"), 4400, 4460, 30);
		T.Hoop(1172, 0.5f, 9.f);
		T.Hoop(2190, 0.25f, 10.f);
		T.Hoop(2190, 0.5f, 11.f);
		T.Hoop(2190, 0.75f, 11.f);
		T.Hoop(4050, 0.3f, 10.f);
		T.Hoop(4050, 0.65f, 11.f);
		T.Terraces(10);
	}

	void Level15(FBellyLevel& L)
	{
		L.Name = TEXT("The Auroradrome");
		L.World = EBellyWorld::Sky;
		L.Tune = TEXT("aurora");
		L.Motto = TEXT("No walls. No floor. No refunds.");
		// from the last light to the first
		L.Day = { { 0.f, 432.f }, { 0.08f, 456.f }, { 0.20f, 520.f }, { 0.40f, 650.f }, { 0.62f, 765.f }, { 0.80f, 862.f }, { 0.90f, 896.f }, { 1.f, 925.f } };
		L.IceTop = FLinearColor(0.64f, 0.92f, 1.f);
		L.IceDeep = FLinearColor(0.11f, 0.20f, 0.66f);
		L.Laps = 2;
		FBellyTrack T(L);
		T.Tightest = 20.0;
		T.Roomy = 0.2;
		T.Ring(TEXT("aurora"), 5.6f, 1.f, 20.f);
		T.Heights({ { 0, 88 }, { 90, 86 }, { 150, 78 }, { 240, 73 }, { 317, 74 }, { 400, 70 }, { 855, 70 }, { 1034, 84 }, { 1112, 84 }, { 1282, 80 }, { 1678, 36 }, { 2008, 30 }, { 2130, 48 }, { 2230, 60 }, { 2366, 84 }, { 2420, 88 }, { 2600, 17 }, { 2640, 14 },
			{ 2750, 26 }, { 2910, 8 }, { 3060, 2 }, { 3186, 6 }, { 3393, 20 }, { 3584, 30 }, { 3640, 34 }, { 3870, 52 }, { 4015, 60 }, { 4433, 86 }, { 4560, 91 } });
		T.Kick(90, 50, 3.f, 1.f, 0.22f, 0.2f);
		T.Loop(400, 11, 1);
		T.Loop(558, 12, -1);
		T.Loop(727, 13, 1);
		T.Roll(1720, 120, 7.f, 1);
		T.Roll(1868, 120, 7.f, -1);
		T.Kick(2760, 150, 8.f, 3.f, 0.30f, 0.35f);
		T.Wall(3200, 3380, 78);
		T.Kick(4080, 22, 1.7f, 1.2f, 0.18f, 0.2f);
		T.Kick(4190, 24, 1.8f, 1.2f, 0.18f, 0.2f);
		T.Kick(4310, 26, 1.9f, 1.2f, 0.18f, 0.2f);
		T.Open(0, 1e5f);
		T.Lay();
		Common(T, { 26.f, 1.f, 0.f, 330.f, 25, 60.f }, 4);
		L.Aurora = 1.f;
		for (float W : { 330.f, 1120.f, 2240.f, 3480.f, 3640.f, 4020.f }) T.Pad(W, 0.f);
		int32 n = 0;
		for (float W : { 200.f, 360.f, 690.f, 960.f, 1200.f, 1430.f, 1690.f, 2010.f, 2260.f, 2560.f, 3000.f, 3420.f, 3660.f, 3900.f, 4260.f, 4480.f }) T.Beans(W, n++ % 2 ? -2.2f : 2.2f);
		T.Fish(1480, 4.2f, 0.8f);
		T.FishOver(2760, 0.5f, 1.f);
		T.FishOver(4190, 0.5f, 1.f);
		T.Slider(TEXT("find_ufo"), 920, 1.1f, 2.6f, 3.2f);
		T.Place(245, TEXT("First Regret"));
		T.Place(385, TEXT("Loop de Loop de Loop"));
		T.Place(1040, TEXT("Hairpin of No Return"));
		T.Place(1290, TEXT("The Plughole"));
		T.Place(1705, TEXT("Corkscrew the Elder"));
		T.Place(2040, TEXT("The Ribbons"));
		T.Place(2300, TEXT("The Edge"));
		T.Place(2390, TEXT("The Drop"));
		T.Place(2720, TEXT("The Leap of Fish"));
		T.Place(3190, TEXT("The Wall"));
		T.Place(3590, TEXT("Dislocated Elbow"));
		T.Place(3740, TEXT("Slalom of Sorrow"));
		T.Place(4030, TEXT("Stairway to Aurora"));
		T.Place(4440, TEXT("Home. Almost."));
		T.Say(30, TEXT("No walls. No floor. No refunds."));
		T.Say(365, TEXT("Three loops. After the second one you will know what you had for breakfast."));
		T.Say(1255, TEXT("The Plughole. Everything goes down here. Hopes first."));
		T.Say(1690, TEXT("Two corkscrews. The first one is the older one."));
		T.Say(2320, TEXT("The Edge. After it there is no more edge."));
		T.Say(2640, TEXT("The Leap of Fish. Believe in something. Beans, for example."));
		T.Say(3150, TEXT("Finally a wall. You are on it."));
		T.Say(3985, TEXT("The Stairway to Aurora. Mind the gaps. There are three."));
		T.Say(4440, TEXT("Do not look down. Do not look up either. Just steer."));
		T.Stand(1160, 1, 26.f, 5);
		T.Stand(2270, -1, 26.f, 5);
		T.Stand(3610, -1, 26.f, 5);
		T.Stand(4450, 1, 26.f, 5);
		// ---- who would live up here? Nearly everybody
		T.Perch(TEXT("light"), 300, -1, 16.f, 13.f, 24.f);
		T.Perch(TEXT("temple"), 1230, 1, 26.f, 26.f, 20.f, -4.f);
		T.Perch(TEXT("idol"), 2420, 1, 44.f, 24.f, 34.f, -34.f);
		T.Perch(TEXT("idol"), 3480, -1, 40.f, 22.f, 30.f, -6.f);
		T.Perch(TEXT("igloo"), 1000, -1, 14.f, 8.f, 4.f);
		T.Perch(TEXT("igloo"), 1090, 1, 13.f, 7.f, 3.6f, -1.5f);
		T.Perch(TEXT("igloo"), 2150, 1, 12.f, 8.f, 4.f, -1.f);
		T.Perch(TEXT("snowman"), 2090, -1, 12.f, 7.f, 8.f, -1.f);
		T.Perch(TEXT("palm"), 3850, 1, 12.f, 7.f, 9.f, -1.f);
		T.Perch(TEXT("palm"), 3930, -1, 13.f, 7.f, 9.f, -1.f);
		T.Perch(TEXT("model:find_moai"), 3780, -1, 16.f, 9.f, 12.f, -2.f);
		T.Perch(TEXT("model:find_moai"), 3060, 1, 18.f, 9.f, 13.f, 2.f);
		T.Perch(TEXT("light"), 4180, 1, 22.f, 13.f, 26.f, -8.f);
		T.Perch(TEXT("house"), 4060, -1, 18.f, 11.f, 5.f, -3.f);
		T.Perch(TEXT("snowman"), 4540, -1, 12.f, 7.f, 8.f, -1.f);
		T.Perch(TEXT("gems"), 180, 1, 12.f, 8.f, 11.f, -2.f);
		T.Perch(TEXT("gems"), 1900, 1, 18.f, 8.f, 12.f, 2.f);
		T.Perch(TEXT("gems"), 2620, -1, 22.f, 9.f, 13.f, 2.f);
		T.Perch(TEXT("gems"), 3560, 1, 12.f, 8.f, 11.f, -2.f);
		T.Over(TEXT("pearl"), 24, 60, 40);
		T.Over(TEXT("pearl"), 4452, 4600, 34);
		T.Hoop(90, 0.5f, 9.f);
		for (float K : { 0.2f, 0.45f, 0.7f }) T.Hoop(2760, K, 11.f);
		T.Hoop(4080, 0.5f, 8.f);
		T.Hoop(4190, 0.5f, 8.f);
		T.Hoop(4310, 0.5f, 8.f);
		T.Balloons(9);
		T.Flyers(2);
		T.Isles(56);
	}
	TArray<TUniquePtr<FBellyLevel>>& Shelf()
	{
		static TArray<TUniquePtr<FBellyLevel>> All;
		if (!All.Num()) All.SetNum(BellyLevels::Count);
		return All;
	}

	/** From the drivers of BellyBot. Platinum: a little slower than the best of them, short cuts and all. Gold: a tenth slower than a
	 *  good one. Silver: somebody who still misses every third landing. Bronze: a little slower than somebody who never hops.
	 *  The last five are for people who are quicker than the best of them: platinum is what he needs when he goes through the corners
	 *  an eighth harder than he likes to (bot.ps1 -Fast), gold is a good one without a mistake */
	constexpr float Medals[BellyLevels::Count][4] = {
		{ 129, 144, 183, 271 }, { 117, 134, 172, 242 }, { 139, 164, 209, 285 }, { 108, 130, 160, 219 }, { 129, 152, 192, 273 },
		{ 191, 215, 288, 430 }, { 128, 149, 186, 258 }, { 114, 132, 175, 249 }, { 134, 151, 204, 315 }, { 159, 188, 269, 360 },
		{ 110, 126, 150, 212 }, { 106, 128, 154, 235 }, { 128, 148, 178, 240 }, { 158, 178, 208, 255 }, { 147, 160, 184, 260 } };
	void Make(int32 i)
	{
		void (*const How[BellyLevels::Count])(FBellyLevel&) = { Level1, Level2, Level3, Level4, Level5, Level6, Level7, Level8, Level9, Level10, Level11, Level12, Level13, Level14, Level15 };
		TUniquePtr<FBellyLevel> L = MakeUnique<FBellyLevel>();
		L->Number = i + 1;
		L->bSoar = i >= BellyLevels::Easy;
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
		if (Q.bTurned) continue;
		if (!Q.bGap) { const double S = Q.F.Z / FMath::Max(Q.F.Size2D(), 0.1); if (S > Up) { Up = S; UpAt = Q.Way; } if (S < Down) { Down = S; DownAt = Q.Way; } }
		// does it run into another part of itself?
		for (int32 k = i + 24; k < N; k += 2)
		{
			if (i + N - k < 24) break;
			if (B.Points[k].bTurned) continue;
			const FVector D = B.Points[k].P - Q.P;
			if (D.Size2D() < Q.Half + B.Points[k].Half + 3.0 && FMath::Abs(D.Z) < 5.0) { Say(FString::Printf(TEXT("runs into itself: metre %.0f and %.0f, %.1f m apart, %.1f m up"), Q.Way, B.Points[k].Way, D.Size2D(), D.Z)); i += 12; break; }
		}
	}
	double Least = 1e9, LeastAt = 0.0;
	for (int32 i = 0; i < N; ++i)
	{
		if (B.Points[(i + N - 8) % N].bTurned || B.Points[i].bTurned || B.Points[(i + 8) % N].bTurned) continue;
		const FVector P = B.Points[(i + N - 8) % N].P, Q = B.Points[i].P, W = B.Points[(i + 8) % N].P;
		const double a = FVector::Dist2D(P, Q), b = FVector::Dist2D(Q, W), c = FVector::Dist2D(P, W), Area = FMath::Abs((Q.X - P.X) * (W.Y - P.Y) - (Q.Y - P.Y) * (W.X - P.X)) * 0.5;
		if (const double R1 = a * b * c / FMath::Max(4.0 * Area, 1e-6); R1 < Least) { Least = R1; LeastAt = B.Points[i].Way; }
	}
	const bool bPro = L.Number > BellyLevels::Easy;
	if (Least < BellyLevels::Tightest * (bPro ? 0.60 : 0.75)) Say(FString::Printf(TEXT("too tight: a circle of %.1f m at metre %.0f"), Least, LeastAt));
	if (Up > (bPro ? 0.62 : 0.34) || Down < (bPro ? -0.80 : -0.40)) Say(FString::Printf(TEXT("too steep: up %.0f%% at %.0f, down %.0f%% at %.0f"), Up * 100.0, UpAt, Down * 100.0, DownAt));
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
