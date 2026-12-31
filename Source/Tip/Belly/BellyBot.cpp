#include "Belly/BellyBot.h"

#include "Async/ParallelFor.h"
#include "Belly/BellyLevels.h"
#include "HAL/FileManager.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Tip.h"

namespace
{
	constexpr int32 Ticks = 24;                                        // a fifth of a second per decision
	constexpr float Angles[] = { 0.f, -14.f, 14.f, -38.f, 38.f, -80.f, 80.f, 180.f };
	constexpr int32 Presses = 3;                                       // nothing, jump, flop

	FBellyInput Decide(const FBellyLevel& L, const FBellyState& S, int32 Action, int32 Tick)
	{
		// ahead on the way, farther when fast
		const double Look = FMath::Clamp(FVector2D(S.V.X, S.V.Y).Size() * 0.35, 1.6, 7.0);
		const FVector To = BellySim::OnWay(L, S.Way + Look) - S.P;
		const double A = FMath::Atan2(To.Y, To.X) + FMath::DegreesToRadians((double)Angles[Action / Presses]);
		FBellyInput In;
		In.Want = FVector2D(FMath::Cos(A), FMath::Sin(A));
		const int32 Press = Action % Presses;
		In.bJump = Press == 1;
		In.bFlop = Press == 2 && Tick < Ticks - 1;                     // let go in between, so that it can be pressed again
		return In;
	}

	struct FNode { FBellyState S; int32 From = -1; int16 Action = 0; double Score = 0.0; };
	struct FStep { int32 From; int16 Action; };

	double Rate(const FBellyLevel& L, const FBellyState& S, const FBellyPlan& Plan, const TArray<double>& FishAt)
	{
		if (S.bDone) return 1e9 - S.Run * 1000.0;
		int32 Guess = S.WayI;
		double Off = 0.0;
		BellySim::Along(L, S.P, Guess, &Off);
		FVector Dir = FVector::ForwardVector;
		BellySim::OnWay(L, S.Way + 1.0, &Dir);
		double K = S.Way + 0.30 * FVector::DotProduct(S.V, Dir) - FMath::Max(0.0, Off - 2.5) * 0.7;
		if (Plan.Pace > 0.0) { const double Goal = Plan.Pace * S.Run + 3.0; if (K > Goal) K = Goal - (K - Goal) * 0.6; }
		if (Plan.bFish)
			for (int32 i = 0; i < L.Zones.Num(); ++i)
			{
				const FBellyZone& Z = L.Zones[i];
				if (Z.Kind != EBellyZone::Fish) continue;
				if (S.FishGot & (1u << Z.Index)) { K += 40.0; continue; }
				const double D = FVector::Dist(Z.At, S.P);
				if (D < 14.0 && FMath::Abs(Z.At.Z - S.P.Z) < 7.0 && S.Way < FishAt[i] + 2.0) K += (14.0 - D) * 1.2;       // not the one a storey below, nor one that was missed
			}
		return K;
	}
}

FBellyResult BellyBot::Solve(const FBellyLevel& L, const FBellyPlan& Plan)
{
	FBellyResult Out;
	constexpr int32 Actions = UE_ARRAY_COUNT(Angles) * Presses;
	TArray<FNode> Beam, Next;
	TArray<TArray<FStep>> Story;
	{
		FNode& N = Beam.AddDefaulted_GetRef();
		N.S.Clock = Plan.Clock;
		BellySim::Begin(L, N.S);
	}
	TArray<double> FishAt;                                             // how far along the way each of them is
	for (const FBellyZone& Z : L.Zones)
	{
		double Near = 1e18, At = 0.0;
		for (int32 i = 0; i < L.Way.Num(); ++i) if (const double D = FVector::DistSquared(L.Way[i], Z.At); D < Near) { Near = D; At = L.WayAt[i]; }
		FishAt.Add(At);
	}
	FRandomStream Dice(L.Number * 77 + Plan.Width);
	int32 Winner = -1;
	double Farthest = 0.0;
	const int32 MostSteps = FMath::CeilToInt32(Plan.Most / (Ticks * BellySim::Step));
	for (int32 d = 0; d < MostSteps && Winner < 0; ++d)
	{
		Next.SetNum(Beam.Num() * Actions, EAllowShrinking::No);
		ParallelFor(Beam.Num(), [&](int32 b)
		{
			for (int32 a = 0; a < Actions; ++a)
			{
				FNode& N = Next[b * Actions + a];
				N.S = Beam[b].S;
				N.From = b;
				N.Action = (int16)a;
				for (int32 t = 0; t < Ticks && !N.S.bDead && !N.S.bDone; ++t) BellySim::Tick(L, N.S, Decide(L, N.S, a, t));
				N.Score = N.S.bDead ? -1e9 : Rate(L, N.S, Plan, FishAt);
			}
		});
		Out.Ticks += (int64)Next.Num() * Ticks;

		TArray<int32> Order;
		Order.Reserve(Next.Num());
		for (int32 i = 0; i < Next.Num(); ++i)
		{
			const FNode& N = Next[i];
			if (N.S.Best > Farthest + 0.5) { Farthest = N.S.Best; Out.Stuck = N.S.P; Out.Ends.Reset(); }
			if (N.S.bDead) { if (N.S.Best > Farthest - 6.0) ++Out.Ends.FindOrAdd(FString::Printf(TEXT("death %d"), (int32)N.S.Death)); continue; }
			Order.Add(i);
		}
		if (!Order.Num()) break;
		Order.Sort([&](int32 A, int32 B) { return Next[A].Score != Next[B].Score ? Next[A].Score > Next[B].Score : A < B; });

		// similar runs count as one: a beam full of twins finds nothing
		TArray<FNode> Kept;
		TArray<FStep> Steps;
		TMap<uint64, int32> Seen;
		const auto Keep = [&](int32 i, int32 Twins)
		{
			const FBellyState& S = Next[i].S;
			const uint64 Key = ((uint64)(uint32)HashCombine(GetTypeHash(FIntVector(FMath::FloorToInt32(S.P.X / 0.7), FMath::FloorToInt32(S.P.Y / 0.7), FMath::FloorToInt32(S.P.Z / 0.7))),
				GetTypeHash(FIntVector(FMath::FloorToInt32(S.V.X / 2.2), FMath::FloorToInt32(S.V.Y / 2.2), FMath::FloorToInt32(S.V.Z / 3.0))))) << 3 | (S.bGround ? 1 : 0) | (S.bDive ? 2 : 0) | (S.KickWait > 0.f ? 4 : 0);
			int32& C = Seen.FindOrAdd(Key);
			if (C >= Twins) return;
			++C;
			Kept.Add(Next[i]);
			Steps.Add({ Next[i].From, Next[i].Action });
		};
		const int32 Best = Plan.Width * 2 / 3;
		int32 k = 0;
		for (; k < Order.Num() && Kept.Num() < Best; ++k) Keep(Order[k], 1);
		// the rest by chance: somebody has to wait for the orca
		for (int32 Try = 0; Try < Plan.Width * 6 && Kept.Num() < Plan.Width && k < Order.Num(); ++Try) Keep(Order[Dice.RandRange(k, Order.Num() - 1)], 1);
		Beam = MoveTemp(Kept);
		Story.Add(MoveTemp(Steps));
		double First = 1e18;
		for (int32 i = 0; i < Beam.Num(); ++i) if (Beam[i].S.bDone && (Winner < 0 || Beam[i].S.Run < First)) { Winner = i; First = Beam[i].S.Run; }
	}
	Out.Reached = Farthest;
	if (Winner < 0) return Out;

	// play it once more from the beginning: only what comes out the same way counts
	TArray<int32> Plays;
	for (int32 d = Story.Num() - 1, i = Winner; d >= 0; --d) { Plays.Insert(Story[d][i].Action, 0); i = Story[d][i].From; }
	FBellyState S;
	S.Clock = Plan.Clock;
	BellySim::Begin(L, S);
	Out.Ghost.Level = L.Number;
	Out.Ghost.Began = (float)Plan.Clock;
	Out.Ghost.Record(S);
	for (const int32 a : Plays)
		for (int32 t = 0; t < Ticks && !S.bDead && !S.bDone; ++t)
		{
			const FBellyInput In = Decide(L, S, a, t);
			Out.Inputs.Add(In);
			BellySim::Tick(L, S, In);
			Out.Ghost.Record(S);
		}
	Out.bDone = S.bDone && !S.bDead;
	Out.Time = Out.Ghost.Time = (float)S.Run;
	Out.Ghost.Fish = S.FishGot;
	Out.Fish = FMath::CountBits(S.FishGot);
	return Out;
}

// ------------------------------------------------------------------------------------------------ somebody like us

namespace
{
	struct FClumsyRun { bool bDone = false; double Time = 0.0; int32 Deaths = 0; TMap<int32, int32> At; };

	/** Sees everything 0.2 s late, steers with a shaky hand, jumps when the ground ends, knows nothing about timing */
	FClumsyRun Clumsy(const FBellyLevel& L, int32 Seed, double Most, double Near = -1.0)
	{
		constexpr int32 Late = 24;
		FRandomStream R(Seed * 7919 + L.Number);
		FBellyState S;
		BellySim::Begin(L, S);
		TArray<FBellyState> Seen;
		Seen.Init(S, Late);
		FClumsyRun Out;
		FBellyInput In;
		double Shaky = 0.0, Goal = 15.0, Mark = 0.0, MarkAt = 0.0, DeadFor = 0.0;
		int32 Jump = 0, Flop = 0, Plan = 0, Shown = 0;
		for (int32 t = 0; S.Run < Most; ++t)
		{
			const FBellyState D = Seen[t % Late];
			Seen[t % Late] = S;
			if (S.bDead)
			{
				if ((DeadFor += BellySim::Step) > 0.85) { ++Out.At.FindOrAdd((int32)(S.Best / 10.0) * 10); BellySim::Respawn(L, S); Seen.Init(S, Late); DeadFor = 0.0; Plan = Jump = Flop = 0; Mark = S.Way; MarkAt = S.Run; }
				BellySim::Tick(L, S, FBellyInput());
				continue;
			}
			if (t % 40 == 0) { Shaky = R.FRandRange(-14.f, 14.f); Goal = R.FRandRange(11.f, 18.f); }
			const double V = D.V.Size2D();
			if (t % 12 == 0)
			{
				const auto Firm = [&](double Metres) { FVector H, N; return BellySim::Below(L, D, BellySim::OnWay(L, Metres) + FVector(0, 0, 0.6), 1.3, H, N); };
				FVector2D Wish;
				if (!D.bGround && D.Air > 0.05f)
				{
					// in the air: for the middle of the next thing that can be landed on, like anybody who looks at the ring
					double Aim = D.Way + 24.0;
					for (double m = 0.0; m < 24.0; m += 0.5) if (Firm(D.Way + m) && Firm(D.Way + m + 1.0)) { Aim = D.Way + m + 0.8; break; }
					const FVector To = BellySim::OnWay(L, Aim) - D.P;
					const double Fall = (D.V.Z + FMath::Sqrt(D.V.Z * D.V.Z + 44.0 * FMath::Max(0.0, -To.Z))) / 22.0;
					Wish = FVector2D(To.X, To.Y) / FMath::Clamp(Fall, 0.25, 1.2) - FVector2D(D.V.X, D.V.Y);
				}
				else
				{
					// on the ice: hold the stick forward, let go of the speed only before bends and gaps
					FVector D0, D1;
					BellySim::OnWay(L, D.Way + 1.0, &D0);
					double Most1 = Goal;
					bool bSteep = false, bCare = false;
					for (double m = 1.0; m <= 12.0; m += 1.0)
					{
						BellySim::OnWay(L, D.Way + m, &D1);
						bSteep |= FMath::Abs(D1.Z) > 0.5 && Firm(D.Way + m);
						if (m <= 9.0 && !Firm(D.Way + m)) { Most1 = FMath::Min(Most1, 8.0); bCare = true; }
					}
					if (!bSteep && FVector::DotProduct(D0.GetSafeNormal2D(), D1.GetSafeNormal2D()) < 0.85) { Most1 = FMath::Min(Most1, 11.0); bCare = true; }
					if (bSteep) { Most1 = 30.0; bCare = false; }
					// a gap, and nothing behind it yet: wait for the ice to come back
					bool bGap = false, bBeyond = false;
					for (double m = 0.5; m <= 9.0; m += 0.5) { const bool b = Firm(D.Way + m); if (!b && m <= 4.0) bGap = true; if (bGap && b) bBeyond = true; }
					if (bGap && !bBeyond && !bSteep) { Most1 = 0.0; bCare = true; }
					const FVector To = BellySim::OnWay(L, D.Way + 2.5 + V * 0.4) - D.P;
					const FVector2D Ahead = FVector2D(To.X, To.Y).GetSafeNormal();
					Wish = V > Most1 && !bCare ? Ahead * 5.0 : Ahead * Most1 - FVector2D(D.V.X, D.V.Y);
				}
				In.Want = (Wish / 5.0).GetRotated(Shaky);
			}
			// ---- the ground ends, or a wall begins
			if (D.bGround && S.bGround && Plan == 0 && t % 6 == 0)
			{
				const FVector Dir = V > 1.0 ? D.V.GetSafeNormal2D() : (BellySim::OnWay(L, D.Way + 2.0) - D.P).GetSafeNormal2D(), Here = D.P + D.V * 0.2;
				FVector Hit, N;
				const bool bHole = !BellySim::Below(L, D, Here + Dir * (0.6 + V * 0.10) + FVector(0, 0, 0.5), 3.2, Hit, N);
				const double Up = BellySim::OnWay(L, D.Way + 3.0 + V * 0.15).Z - D.P.Z;
				if (Up > 1.35) { Plan = 1; Jump = 40; }
				else if (bHole && !In.Want.IsNearlyZero(0.05) && FVector2D::DotProduct(In.Want, FVector2D(Dir.X, Dir.Y)) > -0.5) Jump = R.RandRange(25, 54);
			}
			if (Plan == 1 && !S.bGround && D.V.Z < 0.0) { Plan = 2; Flop = 60; }
			// falling, with the next thing too high up and something underneath: that wants a slam
			if (Plan == 0 && !S.bGround && !S.bDive && D.V.Z < -1.0 && t % 6 == 0)
			{
				FVector Hit, N;
				const double Up = BellySim::OnWay(L, D.Way + 7.0).Z - D.P.Z;
				if (Up > 1.0 && BellySim::Below(L, D, D.P, 5.0, Hit, N)) { Plan = 2; Flop = 40; }
			}
			if (Plan == 2)
			{
				FVector Hit, N;
				if (R.FRand() < 0.10f && BellySim::Below(L, D, D.P, 1.6, Hit, N)) { Jump = 40; Plan = 3; }
				if (S.bGround) Plan = 3;
			}
			if (Plan == 3 && S.bGround && S.Air <= 0.f && D.bGround) Plan = 0;
			if (S.Way > Mark + 1.0 || S.Way < Mark - 6.0) { Mark = S.Way; MarkAt = S.Run; }
			else if (S.Run - MarkAt > 3.0 && Plan == 0) { Plan = 1; Jump = 40; MarkAt = S.Run; }
			In.bJump = Jump > 0; Jump = FMath::Max(0, Jump - 1);
			In.bFlop = Flop > 0; Flop = FMath::Max(0, Flop - 1);
			if (Near >= 0.0 && t % 10 == 0 && FMath::Abs(S.Way - Near) < 16.0 && Shown < 75 && ++Shown) UE_LOG(LogTip, Display, TEXT("BOT trace t %.2f way %.1f z %.2f (way z %.2f) v %.1f %.1f ground %d dive %d plan %d jump %d flop %d"), S.Run, S.Way, S.P.Z, BellySim::OnWay(L, S.Way).Z, S.V.Size2D(), S.V.Z, S.bGround, S.bDive, Plan, Jump, Flop);
			BellySim::Tick(L, S, In);
			if (S.bDone) { Out.bDone = true; break; }
		}
		Out.Time = S.Run;
		Out.Deaths = S.Deaths;
		return Out;
	}

	void ClumsyReport(const FBellyLevel& L)
	{
		TArray<int32> Deaths;
		TArray<double> Times;
		TMap<int32, int32> At;
		int32 Done = 0;
		constexpr int32 Runs = 12;
		for (int32 i = 0; i < Runs; ++i)
		{
			const FClumsyRun R = Clumsy(L, i + 1, 240.0);
			Done += R.bDone;
			Deaths.Add(R.Deaths);
			if (R.bDone) Times.Add(R.Time);
			for (const auto& E : R.At) At.FindOrAdd(E.Key) += E.Value;
		}
		Deaths.Sort();
		Times.Sort();
		At.ValueSort([](int32 A, int32 B) { return A > B; });
		FString Where;
		int32 n = 0;
		for (const auto& E : At) if (++n <= 5) Where += FString::Printf(TEXT(" %dm x%d"), E.Key, E.Value);
		UE_LOG(LogTip, Display, TEXT("BOT %2d clumsy: home %d of %d, deaths %d (%d to %d), middle time %.0f s, falls at%s   of %.0f m"), L.Number, Done, Runs, Deaths[Runs / 2], Deaths[0], Deaths.Last(), Times.Num() ? Times[Times.Num() / 2] : -1.0, *Where, L.Length());
	}
}
int32 UBellyBotCommandlet::Main(const FString& Params)
{
	int32 Only = 0, Width = 400;
	FParse::Value(*Params, TEXT("level="), Only);
	FParse::Value(*Params, TEXT("width="), Width);
	const bool bWrite = FParse::Param(*Params, TEXT("write"));
	int32 Bad = 0;
	for (int32 n = 1; n <= BellyLevels::Count; ++n)
	{
		if (Only && n != Only) continue;
		const FBellyLevel& L = BellyLevels::Get(n);
		for (const FString& F : BellyLevels::Check(L)) { ++Bad; UE_LOG(LogTip, Display, TEXT("BOT %2d LAYOUT %s"), n, *F); }
		const auto Say = [&](const TCHAR* What, const FBellyResult& R, double Took)
		{
			FString Ends;
			for (const auto& E : R.Ends) Ends += FString::Printf(TEXT(" %s x%d"), *E.Key, E.Value);
			if (R.bDone) UE_LOG(LogTip, Display, TEXT("BOT %2d %-6s ok   %6.2f s for %4.0f m, %d fish   (%.1f s, %.2f us a tick)"), n, What, R.Time, L.Length(), R.Fish, Took, Took * 1e6 / FMath::Max(R.Ticks, 1))
			else UE_LOG(LogTip, Display, TEXT("BOT %2d %-6s STUCK at metre %.1f of %.0f (%.1f %.1f %.1f)%s   (%.1f s)"), n, What, R.Reached, L.Length(), R.Stuck.X, R.Stuck.Y, R.Stuck.Z, *Ends, Took);
			Bad += !R.bDone;
		};
		if (float Near = -1.f; FParse::Value(*Params, TEXT("near="), Near)) { Clumsy(L, 1, 120.0, Near); continue; }
		if (FParse::Param(*Params, TEXT("clumsy"))) { ClumsyReport(L); continue; }
		double T0 = FPlatformTime::Seconds();
		FBellyPlan Plan;
		Plan.Width = Width;
		const FBellyResult Fast = BellyBot::Solve(L, Plan);
		Say(TEXT("fast"), Fast, FPlatformTime::Seconds() - T0);
		if (!Fast.bDone) continue;

		T0 = FPlatformTime::Seconds();
		FBellyPlan Hungry = Plan;
		Hungry.bFish = true;
		Hungry.Pace = L.Length() / Fast.Time * 0.75;
		FBellyResult Fish = BellyBot::Solve(L, Hungry);
		for (const double K : { 0.68, 0.82, 0.60 }) { if (Fish.bDone && Fish.Fish == L.Fish) break; Hungry.Pace = L.Length() / Fast.Time * K; Fish = BellyBot::Solve(L, Hungry); }
		Say(TEXT("fish"), Fish, FPlatformTime::Seconds() - T0);
		if (Fish.bDone && Fish.Fish < L.Fish) { ++Bad; UE_LOG(LogTip, Display, TEXT("BOT %2d FISH out of reach, got only %d (mask %u)"), n, Fish.Fish, Fish.Ghost.Fish); }

		if (!bWrite) continue;
		for (int32 i = 0; i < BellyRivals::Count; ++i)
		{
			const BellyRivals::FWho& W = BellyRivals::Who(i);
			FBellyResult R = Fast;
			if (W.Pace < 1.f)
			{
				FBellyPlan Q = Plan;
				Q.Width = Width / 2;
				Q.Pace = L.Length() / Fast.Time * W.Pace;
				T0 = FPlatformTime::Seconds();
				R = BellyBot::Solve(L, Q);
				// moving things may never be in the right place at exactly this pace: a little faster or slower, then
				for (const double K : { 1.06, 0.94, 1.12, 0.88 }) { if (R.bDone) break; Q.Pace = L.Length() / Fast.Time * W.Pace * K; Q.Width = Width; R = BellyBot::Solve(L, Q); }
				Say(W.Name, R, FPlatformTime::Seconds() - T0);
				if (!R.bDone) continue;
			}
			R.Ghost.Name = W.Name;
			R.Ghost.Hat = W.Hat;
			R.Ghost.Colour = W.Colour;
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(BellyRivals::File(n, i)), true);
			if (!R.Ghost.Save(BellyRivals::File(n, i))) { ++Bad; UE_LOG(LogTip, Error, TEXT("cannot write %s"), *BellyRivals::File(n, i)); }
		}
	}
	UE_LOG(LogTip, Display, TEXT("BOT finished, %d problems"), Bad);
	return Bad ? 1 : 0;
}
