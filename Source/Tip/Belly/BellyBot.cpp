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
	if (Kind == 2) K.Edge = 0.f;
	if (Kind == 4) K.Edge = 1.6f;                       // goes round every corner on the edge, because it can
	if (Kind == 3) { K.Shaky = 0.030f; K.Nerve = 0.3f; K.Beans = 0.8f; K.Edge = 0.f; K.bWild = true; }
	if (Kind == 4) { K.Pace = 1.12f; K.Shaky = 0.030f; K.Nerve = 0.3f; K.Beans = 0.8f; }
	if (Kind == 5) { K.Shaky = 0.030f; K.Nerve = 0.3f; K.Beans = 0.8f; K.bWild = true; }
	return K;
}

namespace
{
	/** -trace=2:250:420 tells step by step how somebody gets from one metre of a lap to another */
	struct FTrace { int32 Level = 0; double From = 0.0, To = 0.0; bool bDeaths = false; } GTrace;
}

FBellyTry BellyBot::Race(const FBellyLevel& L, const FBellyLine& Line, const FBellySkill& Skill, int32 Seed, int32 OnlyCut, bool bFish, bool bKeys, double Most, FBellyGhost* Record, EBellyHands Hands)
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
	Fingers.Kind = Hands;
	TArray<FString> Tail;
	while (S.Run < Most && !S.bDone)
	{
		if (GTrace.bDeaths && OnlyCut > 0)
		{
			if (S.bDead && S.DeadT == 0.f) { for (const FString& T : Tail) UE_LOG(LogTip, Display, TEXT("BOT death %d cut %d seed %d: %s"), L.Number, OnlyCut, Seed, *T); UE_LOG(LogTip, Display, TEXT("BOT death %d cut %d seed %d: reason %d at %.2f s, way %.0f, via %d, height %.1f, land %.1f"), L.Number, OnlyCut, Seed, (int32)S.Death, S.Run, S.Way, S.Via, S.P.Z, L.Land.At(S.P.X, S.P.Y)); }
			if (!S.bDead && FMath::RoundToInt32(S.Run / BellySim::Step) % 18 == 0)
			{
				FBellySpot F, R1;
				BellySim::Find(L, S.P, &F, &R1);
				Tail.Add(FString::Printf(TEXT("%.2f s way %.0f ribbon %d %s, %.1f of %.1f beside, %.1f up, %.0f km/h, falls %.0f m/s, steer %.2f brake"), S.Run, S.Way, R1.Ribbon, S.bGround ? TEXT("ice") : TEXT("air"), R1.U, R1.Half, R1.H, S.V.Size() * 3.6, -S.V.Z, S.Steer));
				if (Tail.Num() > 22) Tail.RemoveAt(0);
			}
			if (S.bDead) Tail.Reset();
		}
		if (S.bDead && S.DeadT > 1.f) { BellySim::Respawn(L, S); D.Begin(L, Seed + S.Deaths * 100, true); }
		FBellyInput In;
		if (!S.bDead) In = D.Drive(L, Line, S);
		if (bKeys) Fingers.Press(In);
		if (Record) Record->Record(S);
		const int32 Hits = S.Hits;
		BellySim::Tick(L, S, In);
		if (GTrace.Level == L.Number && S.Way > GTrace.From && S.Way < GTrace.To && (FMath::RoundToInt32(S.Run / BellySim::Step) % 6 == 0 || S.Hits != Hits))
		{
			const FBellySpot O = BellySim::OnWay(L, S.Way);
			const FBellyLine::FAt& A = Line.On[0][FMath::Clamp((int32)(S.Way / L.Lap * Line.On[0].Num()), 0, Line.On[0].Num() - 1)];
			const double V = S.V.Size(), Path = FMath::Atan2(S.V.Y, S.V.X), Road = FMath::Atan2(O.F.Y, O.F.X), U = FVector::DotProduct(S.P - O.C, O.R);
			UE_LOG(LogTip, Display, TEXT("BOT trace %6.2f s  %5.0f m  beside %5.1f of %4.1f (line %5.1f)  %3.0f km/h  way %5.0f deg off the road, beak %4.0f off the way  key %5.2f steer %5.2f brake %.1f  %s %4.1f m up  bend asks %5.1f m/s2 %s"), S.Run, S.Way, U, O.Half, A.Side, V * 3.6,
				FMath::RadiansToDegrees(FMath::FindDeltaAngleRadians(Road, Path)), FMath::RadiansToDegrees(-S.Slip), In.Steer, S.Steer, In.Brake, S.bGround ? TEXT("ice") : TEXT("air"), FVector::DotProduct(S.P - O.C, O.N), A.Curve * V * V, S.Hits != Hits ? TEXT("BARRIER") : TEXT(""));
		}
	}
	if (Record) { Record->Level = L.Number; Record->Time = (float)S.Run; Record->Deaths = S.Deaths; }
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
				FBellyInput In;
				In.Steer = (float)BellySim::KeyFor(S, Path, Rate);
				In.Paddle = V < Speed ? 1.f : 0.f;
				if (!bAsked && S.bGround && To.Size2D() <= Press) { bAsked = true; In.bJump = true; }
				BellySim::Tick(L, S, In);
				if (S.FishGot & (1u << Z.Index)) { ++O.Ways; O.Slow = FMath::Min(O.Slow, Speed); O.Fast = FMath::Max(O.Fast, Speed); break; }
			}
		}
		return O;
	}
}

namespace
{
	/** Looks at races that people really drove (the ghosts of the game), or somebody who drives like them, and says where they met the
	 *  barriers, and what the corners asked for */
	void ReadRuns(const FString& Folder, bool bAll, int32 Seed = 0, EBellyHands Hands = EBellyHands::Holds, int32 Kind = 3)
	{
		int32 Corners = 0, Hit = 0, AllTouches = 0;
		double AllTime = 0.0, AllLost = 0.0;
		TArray<double> Asked;
		TArray<FBellyLine> Lines;
		TArray<FBellyGhost> Ghosts;
		Lines.SetNum(BellyLevels::Count);
		Ghosts.SetNum(BellyLevels::Count);
		ParallelFor(BellyLevels::Count, [&](int32 i)
		{
			const FBellyLevel& L = BellyLevels::Get(i + 1);
			Lines[i].Make(L);
			if (Seed) BellyBot::Race(L, Lines[i], BellyBot::Person(Kind), Seed, -1, false, true, 900.0, &Ghosts[i], Hands);
			else Ghosts[i].Load(Folder / FString::Printf(TEXT("%02d.run"), i + 1));
		});
		for (int32 n = 1; n <= BellyLevels::Count; ++n)
		{
			const FBellyGhost& G = Ghosts[n - 1];
			if (G.Samples.Num() < 40) continue;
			const FBellyLevel& L = BellyLevels::Get(n);
			const FBellyLine& Line = Lines[n - 1];
			const TArray<FBellyLine::FAt>& A = Line.On[0];
			const double StepLap = L.Lap / A.Num();
			struct FHere { double Way, U, Half, Speed; bool bRail, bAir; };
			TArray<FHere> H;
			int32 Touches = 0, Air = 0;
			double Lost = 0.0, Sum = 0.0;
			for (const FBellyGhost::FSample& S : G.Samples)
			{
				FBellySpot Road;
				BellySim::Find(L, FVector(S.P), nullptr, &Road);
				const double V = S.V.Size();
				H.Add({ Road ? Road.Way : -1.0, Road ? Road.U : 0.0, Road ? Road.Half : 99.0, V, Road && FMath::Abs(Road.U) > Road.Half - FBellyState::Radius - 0.10, !(S.Flags & 1) });
				Air += !(S.Flags & 1);
				Sum += V;
			}
			for (int32 i = 1; i < H.Num(); ++i) if (H[i].bRail && !H[i - 1].bRail) { ++Touches; double Low = H[i].Speed; for (int32 k = i; k < H.Num() && k < i + 8; ++k) Low = FMath::Min(Low, H[k].Speed); Lost += FMath::Max(0.0, H[i - 1].Speed - Low); }
			// ---- corner by corner: where the best line bends more than once round 260 m
			struct FCorner { int32 From = 0, To = 0; double Most = 0.0; };
			TArray<FCorner> C;
			for (int32 i = 0; i < A.Num(); ++i)
			{
				const double K = A[i].Curve;
				if (FMath::Abs(K) < 1.0 / 220.0) continue;
				if (!C.Num() || i - C.Last().To > 6 || C.Last().Most * K < 0.0) C.Add({ i, i, K });
				C.Last().To = i;
				if (FMath::Abs(K) > FMath::Abs(C.Last().Most)) C.Last().Most = K;
			}
			C.RemoveAll([&](const FCorner& Q) { return (Q.To - Q.From) * StepLap < 10.0; });
			int32 Mine = 0, Bad = 0;
			TArray<double> Need;
			FString Text;
			for (const FCorner& Q : C)
			{
				double In = 0.0, Low = 1e9, Out = 0.0;
				bool bAny = false, bRail = false;
				for (int32 i = 1; i < H.Num(); ++i)
				{
					if (H[i].Way < Q.From * StepLap - 4.0 || H[i].Way > Q.To * StepLap + 12.0) { if (bAny && L.Laps > 1) { bAny = false; } continue; }
					if (!bAny) { ++Mine; In = H[i - 1].Speed; Low = 1e9; bRail = false; bAny = true; Need.Add(In * In * FMath::Abs(Q.Most) / 60.0); }
					Low = FMath::Min(Low, H[i].Speed);
					Out = H[i].Speed;
					if (H[i].bRail && !bRail) { bRail = true; ++Bad; }
				}
				if (bAll) Text += FString::Printf(TEXT("\n   %5.0f m, radius %4.0f m: in %3.0f km/h, slowest %3.0f, out %3.0f, best line %3.0f %s"), Q.From * StepLap, 1.0 / FMath::Abs(Q.Most), In * 3.6, Low * 3.6, Out * 3.6, A[(Q.From + Q.To) / 2].Speed * 3.6, bRail ? TEXT(" BARRIER") : TEXT(""));
			}
			Need.Sort();
			Corners += Mine;
			Hit += Bad;
			AllTouches += Touches;
			AllLost += Lost;
			AllTime += G.Time;
			Asked.Append(Need);
			if (!Seed || bAll) UE_LOG(LogTip, Display, TEXT("BOT run %2d  %.1f s (bronze %.0f), %d deaths, mean %.0f km/h, %.0f%% in the air; %d barriers, %.0f km/h lost there; %d of %d corners end in one; they ask for a grip of x%.1f (half of them), x%.1f (80%%), x%.1f (most)%s"),
				n, G.Time, L.Medal[3], G.Deaths, Sum / G.Samples.Num() * 3.6, 100.0 * Air / G.Samples.Num(), Touches, Lost * 3.6, Bad, Mine, Need.Num() ? Need[Need.Num() / 2] : 0.0, Need.Num() ? Need[Need.Num() * 4 / 5] : 0.0, Need.Num() ? Need.Last() : 0.0, *Text);
		}
		Asked.Sort();
		if (Asked.Num()) UE_LOG(LogTip, Display, TEXT("BOT runs together: %.0f s, %d barriers, %.0f km/h lost at each, %d of %d corners end in one; asked for: x%.2f (25%%), x%.2f (50%%), x%.2f (75%%), x%.2f (90%%)"), AllTime, AllTouches, AllLost * 3.6 / FMath::Max(1, AllTouches), Hit, Corners, Asked[Asked.Num() / 4], Asked[Asked.Num() / 2], Asked[Asked.Num() * 3 / 4], Asked[Asked.Num() * 9 / 10]);
	}
}

int32 UBellyBotCommandlet::Main(const FString& Params)
{
	// ---- trying numbers without building:  -set=Mu:2.4,Wing:38
	if (FString Set; FParse::Value(*Params, TEXT("set="), Set, false))
	{
		TArray<FString> All;
		Set.ParseIntoArray(All, TEXT(","));
		struct FNumber { const TCHAR* Name; double* To; };
		const FNumber Numbers[] = { { TEXT("Mu"), &BellySim::Mu }, { TEXT("SlipFull"), &BellySim::SlipFull }, { TEXT("Wing"), &BellySim::Wing }, { TEXT("TurnMost"), &BellySim::TurnMost }, { TEXT("TurnIn"), &BellySim::TurnIn }, { TEXT("Back"), &BellySim::Back }, { TEXT("WingFull"), &BellySim::WingFull }, { TEXT("Free"), &BellySim::Free }, { TEXT("Scrub"), &BellySim::Scrub }, { TEXT("GripMost"), &BellySim::GripMost }, { TEXT("Racing"), &BellySim::Racing }, { TEXT("Lead"), &BellySim::Lead }, { TEXT("LeadShare"), &BellySim::LeadShare }, { TEXT("Bank"), &BellySim::Bank }, { TEXT("BankPush"), &BellySim::BankPush }, { TEXT("DriftHold"), &BellySim::DriftHold }, { TEXT("DriftScrub"), &BellySim::DriftScrub }, { TEXT("SwishLeast"), &BellySim::SwishLeast }, { TEXT("SwishMost"), &BellySim::SwishMost }, { TEXT("Tightest"), &BellyLevels::Tightest }, { TEXT("Roomy"), &BellyLevels::Roomy } };
		for (const FString& One : All) for (const FNumber& N : Numbers) if (FString A, B; One.Split(TEXT(":"), &A, &B) && A == N.Name) { *N.To = FCString::Atod(*B); UE_LOG(LogTip, Display, TEXT("BOT %s is %.3f"), N.Name, *N.To); }
	}
	GTrace.bDeaths = FParse::Param(*Params, TEXT("deaths"));
	if (FString Where; FParse::Value(*Params, TEXT("trace="), Where))
	{
		TArray<FString> W;
		Where.ParseIntoArray(W, TEXT(":"));
		if (W.Num() == 3) GTrace = { FCString::Atoi(*W[0]), FCString::Atod(*W[1]), FCString::Atod(*W[2]) };
		int32 Hands = 2, Kind = 3;
		FParse::Value(*Params, TEXT("hands="), Hands);
		FParse::Value(*Params, TEXT("person="), Kind);
		const FBellyLevel& L = BellyLevels::Get(GTrace.Level);
		FBellyLine Line;
		Line.Make(L);
		BellyBot::Race(L, Line, BellyBot::Person(Kind), 1, -1, false, true, 900.0, nullptr, (EBellyHands)Hands);
		return 0;
	}
	if (FString Folder; FParse::Value(*Params, TEXT("runs="), Folder)) { BellyLevels::Warm(); ReadRuns(Folder, FParse::Param(*Params, TEXT("all"))); return 0; }
	if (FParse::Param(*Params, TEXT("wild"))) { BellyLevels::Warm(); int32 Hands = 0, Kind = 3; FParse::Value(*Params, TEXT("hands="), Hands); FParse::Value(*Params, TEXT("person="), Kind); for (int32 i = 1; i <= 3; ++i) ReadRuns(FString(), FParse::Param(*Params, TEXT("all")), i, (EBellyHands)Hands, Kind); return 0; }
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