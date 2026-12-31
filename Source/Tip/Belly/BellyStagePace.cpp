// What comes next: every corner of the lap, what it looks like from above, and how fast somebody who knows it goes round.
#include "Belly/BellyStage.h"

#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Tip.h"

namespace
{
	/** What somebody with fingers manages of what is possible */
	constexpr double Human = 0.90;
}

void ABellyStage::BuildBends()
{
	Bends.Reset();
	const TArray<FBellyLine::FAt>& A = Line.On[0];
	const TArray<FBellyRibbon::FPoint>& P = L->Ribbons[0].Points;
	const int32 N = P.Num();
	if (N < 60 || A.Num() < N) return;
	const double Ds = L->Lap / N;
	const auto Id = [N](int32 i) { return ((i % N) + N) % N; };
	const auto Yaw = [&](int32 i) { const FVector& F = P[Id(i)].F; return FMath::Atan2(F.Y, F.X); };
	const int32 R = FMath::Max(1, FMath::RoundToInt32(7.0 / Ds)), Rest = FMath::Max(1, FMath::RoundToInt32(18.0 / Ds));
	TArray<double> K;
	for (int32 i = 0; i < N; ++i) K.Add(FMath::FindDeltaAngleRadians(Yaw(i - R), Yaw(i + R)) / (2.0 * R * Ds));
	// it begins to look where the track is straight, so that no corner is cut in two
	int32 Zero = 0;
	for (int32 i = 1; i < N; ++i) if (FMath::Abs(K[i]) < FMath::Abs(K[Zero]) * 0.5) Zero = i;
	constexpr double Least = 1.0 / 135.0;
	struct FPiece { int32 From, To; double Sign; };
	TArray<FPiece> All;
	for (int32 j = 0; j < N; ++j)
	{
		const double C = K[Id(Zero + j)];
		if (FMath::Abs(C) < Least) continue;
		const double Sign = C > 0.0 ? 1.0 : -1.0;
		if (All.Num() && All.Last().Sign == Sign && j - All.Last().To <= Rest) All.Last().To = j;
		else All.Add({ j, j, Sign });
	}
	for (const FPiece& Q : All)
	{
		FBend B;
		double Most = 0.0, Tight = 0.0;
		int32 Apex = Q.From;
		for (int32 j = Q.From; j <= Q.To; ++j)
		{
			const int32 i = Id(Zero + j);
			B.Turn += (float)(K[i] * Ds);
			Tight = FMath::Max(Tight, FMath::Abs(K[i]));
			if (FMath::Abs((double)A[i].Curve) > Most) { Most = FMath::Abs((double)A[i].Curve); Apex = j; }
		}
		if (FMath::Abs(B.Turn) < FMath::DegreesToRadians(24.0)) continue;
		B.From = FMath::Fmod((Zero + Q.From) * Ds, L->Lap);
		B.ToApex = (float)((Apex - Q.From) * Ds);
		B.Long = (float)((Q.To - Q.From) * Ds);
		B.Radius = (float)(1.0 / Tight);
		B.Speed = 1e9f;
		for (int32 j = Apex - 3; j <= Apex + 3; ++j) B.Speed = FMath::Min(B.Speed, A[Id(Zero + j)].Speed * (float)Human);
		// ---- its shape: one comes from below
		const int32 S0 = Q.From - FMath::RoundToInt32(20.0 / Ds), S1 = Q.To + FMath::RoundToInt32(16.0 / Ds);
		const FVector O = P[Id(Zero + S0)].P;
		const double Y0 = Yaw(Zero + S0), Co = FMath::Cos(Y0), Si = FMath::Sin(Y0);
		FVector2f Low(1e9f, 1e9f), High(-1e9f, -1e9f);
		constexpr int32 Many = 22;
		for (int32 k = 0; k <= Many; ++k)
		{
			const FVector D = P[Id(Zero + S0 + (S1 - S0) * k / Many)].P - O;
			const FVector2f X((float)(-D.X * Si + D.Y * Co), (float)-(D.X * Co + D.Y * Si));
			B.Shape.Add(X);
			Low = FVector2f(FMath::Min(Low.X, X.X), FMath::Min(Low.Y, X.Y));
			High = FVector2f(FMath::Max(High.X, X.X), FMath::Max(High.Y, X.Y));
		}
		const float Size = FMath::Max3(High.X - Low.X, High.Y - Low.Y, 1.f);
		for (FVector2f& X : B.Shape) X = (X - (Low + High) * 0.5f) / Size;
		Bends.Add(MoveTemp(B));
	}
	Bends.Sort([](const FBend& X, const FBend& Y) { return X.From < Y.From; });
	if (FParse::Param(FCommandLine::Get(), TEXT("bends")))
		for (const FBend& B : Bends) UE_LOG(LogTip, Display, TEXT("BEND level %d at %5.0f m, %4.0f m long, %5.0f degrees, radius %4.0f m, %3.0f km/h: %s"), L->Number, B.From, B.Long, FMath::RadiansToDegrees(B.Turn), B.Radius, B.Speed * 3.6f, *B.Name());
}

FString ABellyStage::FBend::Name() const
{
	const float Deg = FMath::RadiansToDegrees(FMath::Abs(Turn));
	const TCHAR* Side = Turn > 0.f ? TEXT("RIGHT") : TEXT("LEFT");
	const TCHAR* What = Deg > 140.f && Radius < 48.f ? TEXT("HAIRPIN ") : Radius < 34.f && Deg > 50.f ? TEXT("SHARP ") : Long > 150.f ? TEXT("LONG ") : Radius > 85.f ? TEXT("EASY ") : TEXT("");
	return FString(What) + Side;
}

const ABellyStage::FBend* ABellyStage::NextBend(float& Away, int32 Skip) const
{
	if (!Bends.Num() || S.Via != 0) return nullptr;
	const double Here = FMath::Fmod(FMath::Max(0.0, S.Way), L->Lap);
	const FBend* Best = nullptr;
	double Least = 1e9;
	for (int32 i = 0; i < Bends.Num(); ++i)
	{
		// one is through as soon as the middle of it lies behind
		const FBend& B = Bends[i];
		double D = B.From + B.ToApex - Here;
		if (D < 0.0) D += L->Lap;
		if (D < Least) { Least = D; Best = &B; }
	}
	if (Best && Skip > 0) Best = &Bends[(int32)(Best - Bends.GetData() + Skip) % Bends.Num()];
	double D = Best->From - Here;
	if (D < -Best->ToApex - 1.0) D += L->Lap;
	// not after the last line of the race
	if (S.Way + FMath::Max(0.0, D) > L->Length()) return nullptr;
	Away = (float)D;
	return Best;
}

float ABellyStage::TooFast() const
{
	const TArray<FBellyLine::FAt>& A = Line.On[0];
	if (!A.Num() || S.Via != 0) return 0.f;
	// where one is in a moment: nobody can do anything about now. And nobody is as good as the line
	const double V = S.Speed(), At = FMath::Fmod(FMath::Max(0.0, S.Way) + V * 0.35, L->Lap);
	return (float)(V / Human / FMath::Max(8.f, A[FMath::Clamp((int32)(At / L->Lap * A.Num()), 0, A.Num() - 1)].Speed));
}
