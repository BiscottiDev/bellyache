#include "Belly/BellyBot.h"

#include "Async/ParallelFor.h"
#include "Belly/BellyGhost.h"
#include "Belly/BellyLevels.h"
#include "Belly/BellyWords.h"
#include "Misc/Parse.h"
#include "Tip.h"

FBellySkill BellyBot::Person(int32 Kind)
{
	FBellySkill K;
	if (Kind == 1) { K.Pace = 0.90f; K.Shaky = 0.035f; K.Hops = 0.9f; K.Nerve = 0.4f; K.Beans = 0.7f; }
	if (Kind == 2) { K.Pace = 0.78f; K.Shaky = 0.09f; K.Hops = 0.4f; K.Nerve = 0.f; K.Beans = 0.4f; }
	return K;
}

FBellyTry BellyBot::Race(const FBellyLevel& L, const FBellyLine& Line, const FBellySkill& Skill, int32 Seed, int32 OnlyCut, bool bFish, bool bKeys, double Most)
{
	FBellyState S;
	BellySim::Begin(L, S, Seed % 8);
	S.Clock = Seed * 1.7;                                               // what moves is somewhere else every time
	FBellyDriver D;
	D.Skill = Skill;
	D.OnlyCut = OnlyCut;
	D.bFish = bFish;
	D.Begin(L, Seed);
	FBellyFingers Fingers;
	while (S.Run < Most && !S.bDone)
	{
		if (S.bDead && S.DeadT > 1.f) { BellySim::Respawn(L, S); D.Begin(L, Seed + S.Deaths * 100, true); }
		FBellyInput In;
		if (!S.bDead) In = D.Drive(L, Line, S);
		if (bKeys) Fingers.Press(In);
		BellySim::Tick(L, S, In);
	}
	FBellyTry O;
	O.bDone = S.bDone;
	O.Time = S.Run;
	O.Way = S.Best;
	O.Deaths = S.Deaths;
	O.Hits = S.Hits;
	O.Cuts = S.Cuts;
	O.Chain = S.BestChain;
	O.Fish = S.FishGot;
	return O;
}

namespace
{
	struct FReach { int32 Ways = 0, Tries = 0; double Slow = 1e9, Fast = 0.0, Near = 1e9; };

	/** Could somebody who knows about it get this fish? Slides past at many speeds, on its side of the track, and jumps at many places */
	FReach Reach(const FBellyLevel& L, const FBellyZone& Z)
	{
		FBellySpot Under;
		BellySim::Find(L, Z.At, nullptr, &Under);
		FReach O;
		for (double Speed = 16.0; Speed <= 64.0; Speed += 4.0) for (int32 k = -1; k < 24; ++k)
		{
			FBellyState S;
			BellySim::Begin(L, S);
			BellySim::Place(L, S, FMath::Max(2.0, Under.Way - 70.0), Under.U * 0.5, Speed);
			S.Best = S.Way;
			const double Press = k * 1.5;                                // metres before it; below zero: no jump at all
			bool bAsked = k < 0;
			++O.Tries;
			for (int32 i = 0; i < 120 * 8 && !S.bDead; ++i)
			{
				const FVector To = Z.At - S.P;
				O.Near = FMath::Min(O.Near, To.Size());
				if (FVector::DotProduct(To, S.V) < 0.0 && To.Size() < 30.0) break;
				const double V = S.V.Size(), Look = FMath::Clamp(3.5 + V * 0.36, 6.0, 34.0), Path = FMath::Atan2(S.V.Y, S.V.X);
				const FVector Aim = BellySim::OnWay(L, FMath::Min(S.Way + Look, FMath::Max(Under.Way, S.Way + 5.0)), Under.U).C - S.P;
				const double A = FMath::FindDeltaAngleRadians(Path, FMath::Atan2(Aim.Y, Aim.X)), Rate = 2.0 * V * FMath::Sin(FMath::Clamp(A, -1.4, 1.4)) / FMath::Max(Aim.Size2D(), 3.0);
				const double Grip = BellySim::Mu * FMath::Max(S.Load, 3.0), Most = FMath::Min(2.7, 1.36 * Grip / FMath::Max(V, 4.0)), Lean = -BellySim::SlipFull * FMath::Clamp(Rate * V / Grip, -1.25, 1.25);
				FBellyInput In;
				In.Steer = (float)FMath::Clamp((Rate + 7.0 * FMath::FindDeltaAngleRadians(S.Yaw, Path - Lean) - 2.0 * S.Slip) / FMath::Max(Most, 0.1), -1.0, 1.0);
				In.Paddle = V < Speed ? 1.f : 0.f;
				if (!bAsked && S.bGround && To.Size2D() <= Press) { bAsked = true; In.bJump = true; }
				BellySim::Tick(L, S, In);
				if (S.FishGot & (1u << Z.Index)) { ++O.Ways; O.Slow = FMath::Min(O.Slow, Speed); O.Fast = FMath::Max(O.Fast, Speed); break; }
			}
		}
		return O;
	}
}

int32 UBellyBotCommandlet::Main(const FString& Params)
{
	int32 Only = 0, Seeds = 6;
	FParse::Value(*Params, TEXT("level="), Only);
	FParse::Value(*Params, TEXT("seeds="), Seeds);
	const double T0 = FPlatformTime::Seconds();
	BellyLevels::Warm();
	UE_LOG(LogTip, Display, TEXT("BOT ten levels made in %.2f s"), FPlatformTime::Seconds() - T0);
	int32 Wrong = 0;
	for (int32 n = 1; n <= BellyLevels::Count; ++n)
	{
		if (Only && n != Only) continue;
		const double T1 = FPlatformTime::Seconds();
		const FBellyLevel& L = BellyLevels::Get(n);
		for (const FString& F : BellyLevels::Check(L)) { ++Wrong; UE_LOG(LogTip, Display, TEXT("BOT %2d LAYOUT %s"), n, *F); }
		FBellyLine Line;
		Line.Make(L);
		// ---- who drives: somebody who does everything right, somebody good, somebody like us, somebody who never jumps
		struct FJob { FBellySkill Skill; int32 Seed = 1, Cut = -1; bool bFish = false, bKeys = false; FBellyTry Out; };
		TArray<FJob> Jobs;
		FBellySkill Kinds[4];
		Kinds[1].Pace = 0.95f; Kinds[1].Shaky = 0.035f; Kinds[1].Hops = 0.9f; Kinds[1].Nerve = 0.4f; Kinds[1].Beans = 0.7f;
		Kinds[2].Pace = 0.82f; Kinds[2].Shaky = 0.09f; Kinds[2].Hops = 0.4f; Kinds[2].Nerve = 0.f; Kinds[2].Beans = 0.4f;
		Kinds[3].Pace = 0.90f; Kinds[3].Hops = 0.f; Kinds[3].Nerve = 0.f; Kinds[3].Beans = 0.5f;
		for (const FBellySkill& K : Kinds) for (int32 i = 0; i < Seeds; ++i) { FJob& J = Jobs.AddDefaulted_GetRef(); J.Skill = K; J.Seed = i + 1; }
		const int32 CutsFrom = Jobs.Num();
		for (int32 c = 1; c < L.Ribbons.Num(); ++c) for (int32 i = 0; i < Seeds; ++i) { FJob& J = Jobs.AddDefaulted_GetRef(); J.Seed = i + 11; J.Cut = c; }
		const int32 FishFrom = Jobs.Num();
		for (int32 c = -1; c < L.Ribbons.Num(); ++c) for (int32 i = 0; i < 2 && c; ++i) { FJob& J = Jobs.AddDefaulted_GetRef(); J.Seed = i + 31; J.Cut = c; J.bFish = true; J.Skill.Pace = 0.85f; }
		// people with a keyboard: somebody who has played for a while, and somebody on the first evening
		const int32 KeysFrom = Jobs.Num();
		for (int32 k = 0; k < 2; ++k) for (int32 i = 0; i < Seeds; ++i) { FJob& J = Jobs.AddDefaulted_GetRef(); J.Skill = BellyBot::Person(k + 1); J.Seed = i + 51; J.bKeys = true; }
		// the seven, in each of their moods
		const int32 RivalsFrom = Jobs.Num();
		for (int32 m = 0; m < BellyRivals::Moods; ++m) for (int32 k = 0; k < BellyRivals::Count; ++k) for (int32 i = 0; i < 3; ++i) { FJob& J = Jobs.AddDefaulted_GetRef(); J.Skill = BellyRivals::Skill(k, m); J.Seed = i + 71; }
		ParallelFor(Jobs.Num(), [&](int32 i) { FJob& J = Jobs[i]; J.Out = BellyBot::Race(L, Line, J.Skill, J.Seed, J.Cut, J.bFish, J.bKeys); });
		// ---- what came of it
		const TCHAR* const Names[4] = { TEXT("best"), TEXT("good"), TEXT("slow"), TEXT("no hops") };
		FString Text;
		for (int32 k = 0; k < 4; ++k)
		{
			TArray<double> Times;
			int32 Deaths = 0, Lost = 0;
			for (int32 i = 0; i < Seeds; ++i) { const FBellyTry& O = Jobs[k * Seeds + i].Out; Times.Add(O.Time); Deaths += O.Deaths; Lost += !O.bDone; }
			Times.Sort();
			Text += FString::Printf(TEXT("%s %.1f (%.1f deaths%s)   "), Names[k], Times[Seeds / 2], (double)Deaths / Seeds, Lost ? *FString::Printf(TEXT(", %d NEVER ARRIVED"), Lost) : TEXT(""));
			Wrong += Lost;
		}
		UE_LOG(LogTip, Display, TEXT("BOT %2d %-26s %5.0f m   %s medals %.0f %.0f %.0f %.0f   (%.1f s)"), n, *L.Name, L.Length(), *Text, L.Medal[0], L.Medal[1], L.Medal[2], L.Medal[3], FPlatformTime::Seconds() - T1);
		{
			const auto Middle = [&](int32 From, int32 N, int32& Fell) { TArray<double> Q; for (int32 i = 0; i < N; ++i) { Q.Add(Jobs[From + i].Out.Time); Fell += Jobs[From + i].Out.Deaths; } Q.Sort(); return Q[N / 2]; };
			int32 Fell[2] = {}, Hits[2] = {}, None = 0;
			const double Old = Middle(KeysFrom, Seeds, Fell[0]), Fresh = Middle(KeysFrom + Seeds, Seeds, Fell[1]);
			for (int32 i = 0; i < Seeds * 2; ++i) Hits[i / Seeds] += Jobs[KeysFrom + i].Out.Hits;
			FString Them;
			for (int32 m = 0; m < BellyRivals::Moods; ++m) { Them += TEXT("   |"); for (int32 k = 0; k < BellyRivals::Count; ++k) Them += FString::Printf(TEXT(" %.0f"), Middle(RivalsFrom + (m * BellyRivals::Count + k) * 3, 3, None)); }
			UE_LOG(LogTip, Display, TEXT("BOT %2d   keyboard: used to it %.0f (%.1f deaths, %.0f barriers), first evening %.0f (%.1f deaths, %.0f barriers)   rivals%s"), n, Old, (double)Fell[0] / Seeds, (double)Hits[0] / Seeds, Fresh, (double)Fell[1] / Seeds, (double)Hits[1] / Seeds, *Them);
		}
		for (int32 c = 1; c < L.Ribbons.Num(); ++c)
		{
			int32 Took = 0, Fell = 0;
			for (int32 i = 0; i < Seeds; ++i) { const FBellyTry& O = Jobs[CutsFrom + (c - 1) * Seeds + i].Out; Took += O.Cuts > 0; Fell += O.Deaths; }
			const bool bBad = Took == 0 || Fell > Seeds;
			Wrong += bBad;
			UE_LOG(LogTip, Display, TEXT("BOT %2d   cut %d %-22s taken in %d of %d races, %d deaths%s"), n, c, *L.Ribbons[c].Name, Took, Seeds, Fell, bBad ? TEXT("   TOO HARD") : TEXT(""));
		}
		uint32 All = 0;
		for (int32 i = FishFrom; i < Jobs.Num(); ++i) All |= Jobs[i].Out.Fish;
		for (const FBellyZone& Z : L.Zones)
		{
			if (Z.Kind != EBellyZone::Fish || (All >> Z.Index) & 1) continue;
			const FReach R = Reach(L, Z);
			const bool bBad = R.Ways < 3;
			Wrong += bBad;
			UE_LOG(LogTip, Display, TEXT("BOT %2d   fish %d at %.0f m: %d of %d tries, from %.0f to %.0f km/h, nearest %.1f m%s"), n, Z.Index + 1, Z.Way, R.Ways, R.Tries, R.Ways ? R.Slow * 3.6 : 0.0, R.Fast * 3.6, R.Near, bBad ? TEXT("   OUT OF REACH") : TEXT(""));
		}
	}
	UE_LOG(LogTip, Display, TEXT("BOT finished, %d problems"), Wrong);
	return Wrong ? 1 : 0;
}