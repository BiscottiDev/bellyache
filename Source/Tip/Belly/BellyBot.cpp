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
	FBellyTry Result;
	while (S.Run < Most && !S.bDone)
	{
		if (S.bDead && S.DeadT == 0.f) Result.Ends.Add({ (float)(S.Way - L.Lap * FMath::FloorToDouble(S.Way / L.Lap)), (uint8)S.Death });
		if (GTrace.bDeaths)
		{
			if (S.bDead && S.DeadT == 0.f) { for (const FString& T : Tail) UE_LOG(LogTip, Display, TEXT("BOT death %d cut %d seed %d: %s"), L.Number, OnlyCut, Seed, *T); UE_LOG(LogTip, Display, TEXT("BOT death %d cut %d seed %d: reason %d at %.2f s, way %.0f, via %d, height %.1f, land %.1f"), L.Number, OnlyCut, Seed, (int32)S.Death, S.Run, S.Way, S.Via, S.P.Z, L.Land.At(S.P.X, S.P.Y)); }
			if (!S.bDead && FMath::RoundToInt32(S.Run / BellySim::Step) % 18 == 0)
			{
				FBellySpot F, R1;
				BellySim::Find(L, S.P, &F, &R1);
				Tail.Add(FString::Printf(TEXT("%.2f s way %.0f ribbon %d %s, %.1f of %.1f beside, %.1f up, %.0f km/h, falls %.0f m/s, steer %.2f brake"), S.Run, S.Way, R1.Ribbon, S.bGround ? TEXT("ice") : TEXT("air"), R1.U, R1.Half, R1.H, S.V.Size() * 3.6, -S.V.Z, S.Steer));
				if (Tail.Num() > (OnlyCut > 0 ? 22 : 9)) Tail.RemoveAt(0);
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
		if (const float Lap1 = (float)(S.Way - L.Lap * FMath::FloorToDouble(S.Way / L.Lap)); S.Run > 6.0 && !S.bDead && S.V.SizeSquared() < 280.0)
		{
			if (!Result.Crawls.Num() || FMath::Abs(Result.Crawls.Last().Key - Lap1) > 220.f) Result.Crawls.Add({ Lap1, 0.f });
			Result.Crawls.Last().Value += (float)BellySim::Step;
		}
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
	Result.bDone = S.bDone;
	Result.Time = S.Run;
	Result.Way = S.Best;
	Result.Deaths = S.Deaths;
	Result.Hits = S.Hits;
	Result.Cuts = S.Cuts;
	Result.Chain = S.BestChain;
	Result.Fish = S.FishGot;
	return Result;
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
		// over a wide hole: from in front of it, and the jump counts from the lip
		double Back = 70.0, Hole = 0.0;
		if (L.Number > BellyLevels::Easy && Under.Ribbon == 0) while (Hole < 200.0 && BellySim::OnWay(L, Under.Way - Hole).bGap) Hole += 1.0;
		Back += Hole;
		for (double Speed = 16.0; Speed <= 64.0; Speed += 4.0) for (int32 k = -1; k < 24; ++k)
		{
			FBellyState S;
			BellySim::Begin(L, S);
			BellySim::Place(L, S, FMath::Max(2.0, Under.Way - Back), Under.U * 0.5, Speed);
			S.Best = S.Way;
			const double Press = k * 1.5;                                // metres before it; below zero: no jump at all
			bool bAsked = k < 0;
			++O.Tries;
			for (int32 i = 0; i < 120 * 8 && !S.bDead; ++i)
			{
				const FVector To = Z.At - S.P;
				O.Near = FMath::Min(O.Near, To.Size());
				if (FVector::DotProduct(To, S.V) < 0.0 && To.Size() < 30.0 && S.Way > Under.Way - 20.0) break;
				const double V = S.V.Size(), Look = FMath::Clamp(3.5 + V * 0.36, 6.0, 34.0), Path = FMath::Atan2(S.V.Y, S.V.X);
				const FVector Aim = BellySim::OnWay(L, FMath::Min(S.Way + Look, FMath::Max(Under.Way, S.Way + 5.0)), Under.U).C - S.P;
				const double A = FMath::FindDeltaAngleRadians(Path, FMath::Atan2(Aim.Y, Aim.X)), Rate = 2.0 * V * FMath::Sin(FMath::Clamp(A, -1.4, 1.4)) / FMath::Max(Aim.Size2D(), 3.0);
				FBellyInput In;
				In.Steer = (float)BellySim::KeyFor(S, Path, Rate);
				In.Paddle = V < Speed ? 1.f : 0.f;
				if (!bAsked && S.bGround && To.Size2D() - Hole <= Press) { bAsked = true; In.bJump = true; }
				BellySim::Tick(L, S, In);
				if (S.FishGot & (1u << Z.Index)) { ++O.Ways; O.Slow = FMath::Min(O.Slow, Speed); O.Fast = FMath::Max(O.Fast, Speed); break; }
			}
		}
		return O;
	}
}

namespace
{
	/** Over every ramp there is, at every speed there is, with and without a hop, from many places of the ramp: what does one hit? Whoever is too
	 *  slow or too fast may pay for it. But nobody may end up on another part of the lap, and what is overhead has to stay overhead */
	int32 Jumps(const FBellyLevel& L, bool bAll)
	{
		struct FLip { int32 Ribbon, Point; };
		TArray<FLip> Lips;
		for (int32 r = 0; r < L.Ribbons.Num(); ++r) for (int32 i = 1; i < L.Ribbons[r].Points.Num(); ++i) if (L.Ribbons[r].Points[i].bGap && !L.Ribbons[r].Points[i - 1].bGap) Lips.Add({ r, i });
		struct FTry { int32 Lip; double Speed, Press; EBellyDeath Death = EBellyDeath::None; bool bBonk = false, bSwitch = false, bEdge = false; double Far = 0.0, Bonk = 0.0; };
		TArray<FTry> Tries;
		for (int32 k = 0; k < Lips.Num(); ++k) for (double V = 20.0; V <= 90.0; V += 2.0) for (const double Press : { -1.0, 0.5, 4.0, 8.0, 12.0, 16.0, 22.0, 28.0 }) Tries.Add({ k, V, Press });
		ParallelFor(Tries.Num(), [&](int32 t)
		{
			FTry& T = Tries[t];
			const FLip& Q = Lips[T.Lip];
			const FBellyRibbon& B = L.Ribbons[Q.Ribbon];
			const FBellyRibbon::FPoint& Lip = B.Points[Q.Point];
			const auto On = [&](double Way) { return Q.Ribbon && Way < B.To ? BellySim::OnWay(L, Way, 0.0, Q.Ribbon) : BellySim::OnWay(L, Way); };
			const double Per = Q.Ribbon ? (B.Points.Last().Way - B.Points[0].Way) / ((B.Points.Num() - 1) * 2.0) : 1.0;          // metres of the lap for a metre of this
			const FBellySpot From = On(Lip.Way - 34.0 * Per);
			FBellyState S;
			BellySim::Begin(L, S);
			BellySim::Place(L, S, From.Way, 0.0, T.Speed);
			S.P = From.C + From.N * (FBellyState::Radius + 0.02);
			S.N = From.N;
			S.V = From.F * T.Speed;
			S.Yaw = S.HeadOf(From.F);
			S.Best = S.Way;
			S.Via = Q.Ribbon;
			bool bAsked = T.Press < 0.0, bFlew = false;
			for (int32 i = 0; i < 120 * 5 && !S.bDead; ++i)
			{
				const double V = S.V.Size(), To = FVector::DotProduct(Lip.P - S.P, Lip.F);
				// the speed is given: this is not about how to get it
				if (S.bGround && !bFlew && V > 1.0) S.V *= T.Speed / V;
				const FVector Aim = On(S.Way + FMath::Clamp(3.5 + V * 0.36, 6.0, 34.0) * Per).C - S.P;
				const double Path = S.HeadOf(S.V), A = FMath::FindDeltaAngleRadians(Path, S.HeadOf(Aim));
				FBellyInput In;
				In.Steer = (float)BellySim::KeyFor(S, Path, 2.0 * V * FMath::Sin(FMath::Clamp(A, -1.4, 1.4)) / FMath::Max(Aim.Size2D(), 3.0));
				if (!bAsked && S.bGround && To <= T.Press) { bAsked = true; In.bJump = true; }
				TArray<FBellyNote> Notes;
				BellySim::Tick(L, S, In, &Notes);
				for (const FBellyNote& N : Notes) if (N.What == EBellyEvent::Bonk && N.Index < 0) { if (N.Power == (float)BellySim::Scraped) T.bEdge = true; else { T.bBonk = true; T.Bonk = N.Power; } }
				bFlew |= To < -1.0 && !S.bGround;
				if (S.LostT > 0.f) T.bSwitch = true;
				if (bFlew && S.bGround && S.Ground > 0.5f) break;
			}
			T.Death = S.bDead ? S.Death : EBellyDeath::None;
			T.Far = -FVector::DotProduct(Lip.P - S.P, Lip.F);
		});
		int32 Bad = 0;
		if (bAll) for (int32 r = 1; r < L.Ribbons.Num(); ++r)
		{
			// every short cut from one end to the other
			const FBellyRibbon& B = L.Ribbons[r];
			FString Text;
			int32 Left = 0, Back = 0;
			for (int32 i = 0; i < B.Points.Num(); ++i) { if (B.Points[i].Way <= B.From + 0.01) Left = i; if (B.Points[i].Way < B.To) Back = i + 1; }
			for (int32 i = Left; i < Back; i += 10)
			{
				double Low = 1e9;
				BellySim::Cover(L, B.Points[i].P, 0.5, r, i, [&](double Z) { if (Z > B.Points[i].P.Z + 2.0) Low = FMath::Min(Low, Z); }, true);
				Text += FString::Printf(TEXT(" %d:%.0f%s%s"), (i - Left) * 2, B.Points[i].P.Z, B.Points[i].bGap ? TEXT("gap") : TEXT(""), Low < 1e8 ? *FString::Printf(TEXT("[+%.0f]"), Low - B.Points[i].P.Z) : TEXT(""));
			}
			UE_LOG(LogTip, Display, TEXT("BOT %2d   %s, %d m instead of %.0f, metres and heights:%s"), L.Number, *B.Name, (Back - Left) * 2, B.To - B.From, *Text);
		}
		for (int32 k = 0; k < Lips.Num(); ++k)
		{
			int32 Ends[12] = {}, Good = 0, Bonks = 0, Lost = 0, Edges = 0, All = 0;
			double BonkFrom = 1e9, BonkTo = 0.0, LostFrom = 1e9, LostTo = 0.0;
			for (const FTry& T : Tries)
			{
				if (T.Lip != k) continue;
				++All;
				++Ends[(int32)T.Death];
				Good += T.Death == EBellyDeath::None;
				Edges += T.bEdge;
				if (T.bBonk) { ++Bonks; BonkFrom = FMath::Min(BonkFrom, T.Speed); BonkTo = FMath::Max(BonkTo, T.Speed); }
				if (T.bSwitch || T.Death == EBellyDeath::Lost) { ++Lost; LostFrom = FMath::Min(LostFrom, T.Speed); LostTo = FMath::Max(LostTo, T.Speed); }
			}
			Bad += Lost > 0;
			const FBellyRibbon& B = L.Ribbons[Lips[k].Ribbon];
			if (bAll)
			{
				// what hangs over the flight, and how much room there is below it
				FString Over;
				double Last = -100.0;
				for (int32 i = 0; i < 110; ++i)
				{
					const int32 p = B.bLoop ? (Lips[k].Point + i) % B.Points.Num() : FMath::Min(Lips[k].Point + i, B.Points.Num() - 1);
					const FBellyRibbon::FPoint& P = B.Points[p];
					double Low = 1e9;
					BellySim::Cover(L, P.P, 0.5, Lips[k].Ribbon, p, [&](double Z) { if (Z > P.P.Z + 2.0) Low = FMath::Min(Low, Z); }, true);
					if (Low < 1e8 && i * 2.0 - Last > 7.0) { Last = i * 2.0; Over += FString::Printf(TEXT("  %.0f m on: %.1f m up (%.1f above the lip)"), Last, Low - P.P.Z, Low - B.Points[Lips[k].Point].P.Z); }
				}
				if (!Over.IsEmpty()) UE_LOG(LogTip, Display, TEXT("BOT %2d   overhead at %.0f m:%s"), L.Number, B.Points[Lips[k].Point].Way, *Over);
				// which speeds are the right ones, without and with a hop at the end
				TMap<int32, FIntVector4> By;
				for (const FTry& T : Tries)
				{
					if (T.Lip != k) continue;
					FIntVector4& W = By.FindOrAdd(FMath::RoundToInt32(T.Speed * 3.6), FIntVector4(0, 0, 0, 0));
					const int32 At = T.Press > 0.0 ? 2 : 0;
					++W[At + 1];
					W[At] += T.Death == EBellyDeath::None;
				}
				By.KeySort(TLess<int32>());
				// one figure for every speed: how many of its tries were fine. A star: all of them
				FString Roll, Jump;
				for (const TPair<int32, FIntVector4>& W : By)
				{
					Roll += W.Value[0] == W.Value[1] ? TEXT("*") : *FString::FromInt(W.Value[0]);
					Jump += W.Value[2] == W.Value[3] ? TEXT("*") : *FString::FromInt(W.Value[2]);
				}
				UE_LOG(LogTip, Display, TEXT("BOT %2d   speeds at %4.0f m (%s), 72 to 324 km/h in steps of 7:  without a hop %s   with one %s"), L.Number, B.Points[Lips[k].Point].Way, Lips[k].Ribbon ? *B.Name : TEXT("lap"), *Roll, *Jump);
			}
			if (bAll || Lost || Bonks) UE_LOG(LogTip, Display, TEXT("BOT %2d   jump at %.0f m (%s): %d tries, %d fine, %d sea, %d snow, %d wall, %d fell; %d only just over the edge; %d hit something overhead%s; %d came down on another road%s"), L.Number, B.Points[Lips[k].Point].Way, Lips[k].Ribbon ? *B.Name : TEXT("lap"), All, Good, Ends[1], Ends[2], Ends[6], Ends[7],
				Edges, Bonks, Bonks ? *FString::Printf(TEXT(" (%.0f to %.0f km/h)"), BonkFrom * 3.6, BonkTo * 3.6) : TEXT(""), Lost, Lost ? *FString::Printf(TEXT(" (%.0f to %.0f km/h)   WRONG ROAD"), LostFrom * 3.6, LostTo * 3.6) : TEXT(""));
		}
		return Bad;
	}

	/** What a lap is like, every so many metres: how high, how steep, how tight, how fast */
	void Profile(const FBellyLevel& L, double Every)
	{
		FBellyLine Line;
		Line.Make(L);
		const TArray<FBellyRibbon::FPoint>& P = L.Ribbons[0].Points;
		const int32 N = P.Num();
		const double Pace = L.Lap / N;
		double Sum = 0.0;
		for (int32 i = 0; i < N; ++i) Sum += Pace / FMath::Max(5.0, (double)Line.On[0][i].Speed);
		UE_LOG(LogTip, Display, TEXT("BOT %2d %s: %.0f m a lap, %.1f s at the best"), L.Number, *L.Name, L.Lap, Sum);
		for (double W = 0.0; W < L.Lap; W += Every)
		{
			const int32 a = (int32)(W / Pace), b = FMath::Min(N - 1, (int32)((W + Every) / Pace));
			double Up = -9.0, Down = 9.0, Bend = 0.0, Slow = 1e9, Least = 0.0;
			FString Has;
			for (int32 i = a; i <= b; ++i)
			{
				const double S = P[i].F.Z / FMath::Max(0.05, P[i].F.Size2D());
				if (!P[i].bTurned) { Up = FMath::Max(Up, S); Down = FMath::Min(Down, S); }
				const double K = FMath::FindDeltaAngleRadians(P[(i + N - 3) % N].Head(), P[(i + 3) % N].Head()) / (6.0 * Pace);
				if (FMath::Abs(K) > FMath::Abs(Bend)) Bend = K;
				Slow = FMath::Min(Slow, (double)Line.On[0][i].Speed);
				Least = FMath::Max(Least, (double)P[i].Least);
				if (P[i].bGap && !Has.Contains(TEXT("gap"))) Has += TEXT(" gap");
				if (P[i].bTurned && !Has.Contains(TEXT("turned"))) Has += TEXT(" turned");
				if (P[i].RailL <= 0.f && P[i].RailR <= 0.f && !Has.Contains(TEXT("open"))) Has += TEXT(" open");
				if (P[i].bDeck && !Has.Contains(TEXT("deck"))) Has += TEXT(" deck");
				if (P[i].Bowl > 0.f && !Has.Contains(TEXT("bowl"))) Has += TEXT(" bowl");
			}
			UE_LOG(LogTip, Display, TEXT("BOT %5.0f m  height %5.1f  slope %4.0f%% .. %4.0f%%  radius %5.0f %s  line %3.0f km/h %s%s"), W, P[a].P.Z, Down > 8.0 ? 0.0 : Down * 100.0, Up < -8.0 ? 0.0 : Up * 100.0, FMath::Min(9999.0, 1.0 / FMath::Max(1e-4, FMath::Abs(Bend))), Bend > 0.002 ? TEXT("right") : Bend < -0.002 ? TEXT("left ") : TEXT("     "), Slow * 3.6, Least > 0.0 ? *FString::Printf(TEXT("(needs %.0f)"), Least * 3.6) : TEXT(""), *Has);
		}
	}

	/** Where could a short cut go? From everywhere to everywhere, as Cut would draw it: does it run into the lap, and how much time does it save? */
	void Shortcuts(const FBellyLevel& L, float Half)
	{
		FBellyLevel Bare;
		Bare.Number = L.Number;
		Bare.World = L.World;
		Bare.Gravity = L.Gravity;
		Bare.Lap = L.Lap;
		Bare.Ribbons.Add(L.Ribbons[0]);
		Bare.bTurns = L.bTurns;
		FBellyLine Line;
		Line.Make(Bare);
		const TArray<FBellyRibbon::FPoint>& P = L.Ribbons[0].Points;
		const int32 N = P.Num();
		const double Pace = L.Lap / N;
		struct FTry { float From, To; double Saves = -1.0, Long = 0.0, Rise = 0.0, Slow = 0.0; };
		TArray<FTry> Tries;
		for (float A = 40.f; A < L.Lap - 200.f; A += 16.f) for (float B = A + 130.f; B < FMath::Min(A + 900.0, L.Lap - 40.0); B += 16.f)
		{
			// nowhere near a ramp or anything that turns over, and not where it would save nothing
			const auto Bad = [&](double W, double Back, double On) { for (double D = -Back; D <= On; D += 4.0) { const FBellyRibbon::FPoint& Q = P[((int32)((W + D) / Pace) % N + N) % N]; if (Q.bGap || Q.bTurned || Q.bFree) return true; } return false; };
			if (Bad(A, 40.0, 60.0) || Bad(B, 60.0, 40.0)) continue;
			if (FVector::Dist2D(P[(int32)(A / Pace)].P, P[(int32)(B / Pace)].P) > (B - A) * 0.84) continue;
			Tries.Add({ A, B });
		}
		ParallelFor(Tries.Num(), [&](int32 t)
		{
			FTry& T = Tries[t];
			FBellyLevel C = Bare;
			FBellyTrack K(C);
			K.Cut(TEXT("x"), T.From, T.To, Half, {});
			if (C.Ribbons[1].Points.Num() < 30) return;
			const FBellyRibbon& Q = C.Ribbons[1];
			T.Long = (Q.Points.Num() - 1) * 2.0;
			// its own bends, and everything it could run into
			for (int32 i = 6; i + 6 < Q.Points.Num(); ++i)
			{
				const FVector2D U(Q.Points[i].P.X - Q.Points[i - 6].P.X, Q.Points[i].P.Y - Q.Points[i - 6].P.Y), V(Q.Points[i + 6].P.X - Q.Points[i].P.X, Q.Points[i + 6].P.Y - Q.Points[i].P.Y);
				if (FMath::Abs(FMath::Atan2(U.X * V.Y - U.Y * V.X, U.X * V.X + U.Y * V.Y)) / 12.0 > 1.0 / 26.0) return;
				T.Rise = FMath::Max(T.Rise, FMath::Abs((Q.Points[i + 6].P.Z - Q.Points[i - 6].P.Z) / 24.0));
			}
			if (T.Rise > 0.45) return;
			for (int32 i = 0; i < Q.Points.Num(); i += 3)
			{
				const FBellyRibbon::FPoint& O = Q.Points[i];
				if (O.Way <= Q.From + 0.1 || O.Way >= Q.To - 0.1) continue;
				const bool bMid = O.Way > Q.From + 30.0 && O.Way < Q.To - 30.0;
				for (int32 k = 0; k < N; k += 2)
				{
					const FVector D = P[k].P - O.P;
					if (const double Far = D.Size2D() - O.Half - P[k].Half; Far < (bMid ? 3.2 : -0.4) && FMath::Abs(D.Z) < (bMid ? 5.6 : 3.4)) return;
				}
			}
			FBellyLine Way = Line;
			Way.Make(C, 0.93, 1);
			double Mine = 0.0, Theirs = 0.0;
			T.Slow = 1e9;
			for (int32 i = 0; i < Way.On[1].Num(); ++i) { Mine += 2.0 / FMath::Max(5.0, (double)Way.On[1][i].Speed); if (i > FBellyLine::Before && i < Way.On[1].Num() - FBellyLine::After) T.Slow = FMath::Min(T.Slow, (double)Way.On[1][i].Speed); }
			const int32 In = (int32)(Q.Points[0].Way / Pace) - FBellyLine::Before, Out = (int32)(Q.Points.Last().Way / Pace) + FBellyLine::After;
			for (int32 k = In; k < Out; ++k) Theirs += Pace / FMath::Max(5.0, (double)Line.On[0][(k % N + N) % N].Speed);
			T.Saves = Theirs - Mine;
		}, EParallelForFlags::Unbalanced);
		Tries.RemoveAll([](const FTry& T) { return T.Saves < 0.4; });
		Tries.Sort([](const FTry& A, const FTry& B) { return A.Saves > B.Saves; });
		TArray<FTry> Shown;
		for (const FTry& T : Tries)
		{
			if (Shown.Num() >= 14) break;
			if (Shown.ContainsByPredicate([&](const FTry& S) { return FMath::Abs(S.From - T.From) < 70.f && FMath::Abs(S.To - T.To) < 70.f; })) continue;
			Shown.Add(T);
			UE_LOG(LogTip, Display, TEXT("BOT %2d   a cut from %.0f to %.0f: %.0f m instead of %.0f, saves %.1f s, slowest place %.0f km/h, slope up to %.0f%%"), L.Number, T.From, T.To, T.Long, T.To - T.From, T.Saves, T.Slow * 3.6, T.Rise * 100.0);
		}
		if (!Shown.Num()) UE_LOG(LogTip, Display, TEXT("BOT %2d   no place for a cut"), L.Number);
	}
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
		int32 Hands = 2, Kind = 3, Seed = 1;
		FParse::Value(*Params, TEXT("seed="), Seed);
		FParse::Value(*Params, TEXT("hands="), Hands);
		FParse::Value(*Params, TEXT("person="), Kind);
		const FBellyLevel& L = BellyLevels::Get(GTrace.Level);
		FBellyLine Line;
		Line.Make(L);
		FBellySkill Who = BellyBot::Person(Kind);
		FParse::Value(*Params, TEXT("pace="), Who.Pace);
		BellyBot::Race(L, Line, Who, Seed, -1, false, !FParse::Param(*Params, TEXT("fine")), 900.0, nullptr, (EBellyHands)Hands);
		return 0;
	}
	if (FString Folder; FParse::Value(*Params, TEXT("runs="), Folder)) { BellyLevels::Warm(); ReadRuns(Folder, FParse::Param(*Params, TEXT("all"))); return 0; }
	if (FParse::Param(*Params, TEXT("wild"))) { BellyLevels::Warm(); int32 Hands = 0, Kind = 3; FParse::Value(*Params, TEXT("hands="), Hands); FParse::Value(*Params, TEXT("person="), Kind); for (int32 i = 1; i <= 3; ++i) ReadRuns(FString(), FParse::Param(*Params, TEXT("all")), i, (EBellyHands)Hands, Kind); return 0; }
	int32 Only = 0, Seeds = 6;
	FParse::Value(*Params, TEXT("level="), Only);
	FParse::Value(*Params, TEXT("seeds="), Seeds);
	if (FParse::Param(*Params, TEXT("jumps")))
	{
		BellyLevels::Warm();
		int32 Bad = 0;
		for (int32 n = 1; n <= BellyLevels::Count; ++n) if (!Only || n == Only) Bad += Jumps(BellyLevels::Get(n), Only != 0);
		UE_LOG(LogTip, Display, TEXT("BOT jumps finished, %d ramps lead to another road"), Bad);
		return Bad ? 1 : 0;
	}
	if (FParse::Param(*Params, TEXT("profile"))) { float Every = 50.f; FParse::Value(*Params, TEXT("every="), Every); Profile(BellyLevels::Get(FMath::Max(1, Only)), Every); return 0; }
	if (FParse::Param(*Params, TEXT("marks")))
	{
		// what stands where: metres along the lap, metres beside the middle, how much higher
		const FBellyLevel& L = BellyLevels::Get(FMath::Max(1, Only));
		TMap<FString, FString> All;
		for (const FBellyLevel::FMark& M : L.Marks)
		{
			double Best = 1e18, At = 0.0, Up = 0.0;
			for (double W = 0.0; W < L.Lap; W += 4.0) { const FBellySpot S = BellySim::OnWay(L, W); if (const double D = FVector::Dist2D(S.C, M.At); D < Best) { Best = D; At = W; Up = M.At.Z - S.C.Z; } }
			All.FindOrAdd(M.Kind) += FString::Printf(TEXT("  %.0f/%.0f/%+.0f(%.0f)"), At, Best, Up, M.Size);
		}
		for (const TPair<FString, FString>& P : All) UE_LOG(LogTip, Display, TEXT("BOT mark %s:%s"), *P.Key, *P.Value);
		UE_LOG(LogTip, Display, TEXT("BOT mark stands %d, fans %d, trees %d, isles %d, terraces and the like %d"), L.Stands.Num(), L.Fans.Num(), L.Trees.Num(), L.Isles.Num(), L.Marks.Num());
		return 0;
	}
	if (FParse::Param(*Params, TEXT("cuts"))) { float Half = 3.2f; FParse::Value(*Params, TEXT("half="), Half); Shortcuts(BellyLevels::Get(FMath::Max(1, Only)), Half); return 0; }
	const double T0 = FPlatformTime::Seconds();
	BellyLevels::Warm();
	UE_LOG(LogTip, Display, TEXT("BOT all levels made in %.2f s"), FPlatformTime::Seconds() - T0);
	int32 Wrong = 0;
	for (int32 n = 1; n <= BellyLevels::Count; ++n)
	{
		if (Only && n != Only) continue;
		const double T1 = FPlatformTime::Seconds();
		const FBellyLevel& L = BellyLevels::Get(n);
		for (const FString& F : BellyLevels::Check(L)) { ++Wrong; UE_LOG(LogTip, Display, TEXT("BOT %2d LAYOUT %s"), n, *F); }
		FBellyLine Line;
		Line.Make(L);
		if (FParse::Param(*Params, TEXT("fast")))
		{
			// how fast can it be at all? The best driver many times over, taking corners harder and harder
			for (const float Pace : { 1.f, 1.04f, 1.08f, 1.12f, 1.18f, 1.25f })
			{
				TArray<FBellyTry> Tries;
				Tries.SetNum(FMath::Max(10, Seeds));
				FBellySkill K;
				K.Pace = Pace;
				ParallelFor(Tries.Num(), [&](int32 i) { Tries[i] = BellyBot::Race(L, Line, K, i + 201); });
				TArray<double> Times;
				double Deaths = 0.0, Hits = 0.0;
				for (const FBellyTry& O : Tries) { Times.Add(O.Time); Deaths += (double)O.Deaths / Tries.Num(); Hits += (double)O.Hits / Tries.Num(); }
				{
					// where somebody who does everything right goes slower than 60 km/h all the same: every 50 metres, seconds a race
					TMap<int32, float> Slow;
					for (const FBellyTry& O : Tries) for (const TPair<float, float>& C : O.Crawls) Slow.FindOrAdd((int32)(C.Key / 50.f) * 50) += C.Value;
					Slow.KeySort(TLess<int32>());
					FString Text;
					for (const TPair<int32, float>& C : Slow) if (C.Value > 0.15f * Tries.Num()) Text += FString::Printf(TEXT("  at %d m %.1f s"), C.Key, C.Value / Tries.Num());
					if (Text.Len()) UE_LOG(LogTip, Display, TEXT("BOT %2d   crawls a race:%s"), n, *Text);
				}
				if (FParse::Param(*Params, TEXT("each"))) { FString Each; for (int32 i = 0; i < Tries.Num(); ++i) Each += FString::Printf(TEXT(" %d:%.0f/%d/%d"), i + 201, Tries[i].Time, Tries[i].Cuts, Tries[i].Hits); UE_LOG(LogTip, Display, TEXT("BOT each%s"), *Each); }
				Times.Sort();
				UE_LOG(LogTip, Display, TEXT("BOT %2d   corners x%.2f: fastest %.1f, one in ten below %.1f, half below %.1f, %.1f deaths, %.0f barriers"), n, Pace, Times[0], Times[Times.Num() / 10], Times[Times.Num() / 2], Deaths, Hits);
			}
			continue;
		}
		// ---- who drives: somebody who does everything right, somebody good, somebody like us, somebody who never jumps
		struct FJob { FBellySkill Skill; int32 Seed = 1, Cut = -1; bool bFish = false, bKeys = false; EBellyHands Hands = EBellyHands::Holds; FBellyTry Out; };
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
		for (int32 m = 0; m < BellyRivals::Moods; ++m) for (int32 k = 0; k < BellyRivals::Count; ++k) for (int32 i = 0; i < 3; ++i) { FJob& J = Jobs.AddDefaulted_GetRef(); J.Skill = BellyRivals::Skill(k, m, L.bSoar); J.Seed = i + 71; }
		// the same two with a thumb on a stick, where it matters
		const int32 PadFrom = Jobs.Num();
		if (n > BellyLevels::Easy) for (int32 k = 0; k < 2; ++k) for (int32 i = 0; i < Seeds; ++i) { FJob& J = Jobs.AddDefaulted_GetRef(); J.Skill = BellyBot::Person(k + 1); J.Seed = i + 91; J.bKeys = true; J.Hands = EBellyHands::Stick; }
		ParallelFor(Jobs.Num(), [&](int32 i) { FJob& J = Jobs[i]; J.Out = BellyBot::Race(L, Line, J.Skill, J.Seed, J.Cut, J.bFish, J.bKeys, 900.0, nullptr, J.Hands); });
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
		if (PadFrom < Jobs.Num())
		{
			const auto Middle = [&](int32 From, double& Fell) { TArray<double> Q; Fell = 0.0; for (int32 i = 0; i < Seeds; ++i) { Q.Add(Jobs[From + i].Out.Time); Fell += (double)Jobs[From + i].Out.Deaths / Seeds; } Q.Sort(); return Q[Seeds / 2]; };
			double A = 0.0, B = 0.0;
			const double Old = Middle(PadFrom, A), Fresh = Middle(PadFrom + Seeds, B);
			UE_LOG(LogTip, Display, TEXT("BOT %2d   gamepad: used to it %.0f (%.1f deaths), first evening %.0f (%.1f deaths)"), n, Old, A, Fresh, B);
		}
		if (Only)
		{
			// where they end, and how: places that are close together count as one
			static const TCHAR* const How[] = { TEXT("?"), TEXT("sea"), TEXT("snow"), TEXT("squashed"), TEXT("eaten"), TEXT("lost"), TEXT("wall"), TEXT("fell"), TEXT("loop"), TEXT("lava") };
			const auto Where = [&](const TCHAR* Who, int32 From, int32 To)
			{
				TArray<TPair<float, uint8>> All;
				for (int32 i = From; i < To; ++i) All.Append(Jobs[i].Out.Ends);
				if (!All.Num()) return;
				All.Sort([](const TPair<float, uint8>& A, const TPair<float, uint8>& B) { return A.Key < B.Key; });
				FString Out;
				for (int32 i = 0; i < All.Num();)
				{
					int32 e = i, Kinds1[12] = {};
					while (e < All.Num() && All[e].Key - All[i].Key < 45.f) ++Kinds1[FMath::Min(11, (int32)All[e++].Value)];
					FString What;
					for (int32 k = 0; k < UE_ARRAY_COUNT(How); ++k) if (Kinds1[k]) What += FString::Printf(TEXT(" %d %s"), Kinds1[k], How[k]);
					Out += FString::Printf(TEXT("  [%.0f..%.0f:%s]"), All[i].Key, All[e - 1].Key, *What);
					i = e;
				}
				UE_LOG(LogTip, Display, TEXT("BOT %2d   where they end, %s, %d races:%s"), n, Who, To - From, *Out);
			};
			Where(TEXT("best and good"), 0, Seeds * 2);
			Where(TEXT("slow and no hops"), Seeds * 2, Seeds * 4);
			Where(TEXT("keyboard, used to it"), KeysFrom, KeysFrom + Seeds);
			Where(TEXT("keyboard, first evening"), KeysFrom + Seeds, KeysFrom + Seeds * 2);
			Where(TEXT("rivals"), RivalsFrom, PadFrom);
			Where(TEXT("gamepad, used to it"), PadFrom, FMath::Min(Jobs.Num(), PadFrom + Seeds));
			Where(TEXT("gamepad, first evening"), FMath::Min(Jobs.Num(), PadFrom + Seeds), Jobs.Num());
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