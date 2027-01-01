#include "Belly/BellyDriver.h"

using namespace BellySim;

namespace
{
	double Apart(double A, double B, double Lap) { const double D = A - B; return D - Lap * FMath::RoundToDouble(D / Lap); }

	/** Metres between two points of a ribbon */
	double StepOf(const FBellyLevel& L, int32 Ribbon) { return Ribbon == 0 ? L.Lap / L.Ribbons[0].Points.Num() : 2.0; }

	using FPoint = FBellyRibbon::FPoint;
	/** From one point to the next, seen from above; and where the road turns over, on the ice */
	FVector2D Stride(const FPoint& A, const FPoint& B, double Long)
	{
		if (!A.bTurned && !B.bTurned) return FVector2D(B.P.X - A.P.X, B.P.Y - A.P.Y);
		const double H = A.Head() + 0.5 * FMath::FindDeltaAngleRadians(A.Head(), B.Head());
		return FVector2D(FMath::Cos(H), FMath::Sin(H)) * Long;
	}
	/** To the right, in the same world */
	FVector2D Beside(const FPoint& A) { const FVector R = A.bTurned ? A.Q.UnrotateVector(A.R) : A.R; return FVector2D(R.X, R.Y); }
}

FVector2D FBellyLine::Rolled(const FBellyLevel& L, double Way, double Side) const
{
	const TArray<FPoint>& P = L.Ribbons[0].Points;
	const int32 N = P.Num();
	const double K = Way / StepOf(L, 0), F = FMath::FloorToDouble(K), T = K - F;
	const int32 i = (int32)F, Laps = FMath::FloorToInt32((double)i / N), a = i - Laps * N, b = (a + 1) % N;
	const FVector2D A = Flat[a] + Whole * Laps, B = Flat[b] + Whole * (Laps + (a + 1 == N ? 1 : 0));
	return FMath::Lerp(A, B, T) + FMath::Lerp(Beside(P[a]), Beside(P[b]), T) * Side;
}

// ------------------------------------------------------------------------------------------------ the line

void FBellyLine::Make(const FBellyLevel& L, double Grip, int32 First)
{
	On.SetNum(L.Ribbons.Num());
	const TArray<FBellyRibbon::FPoint>& Lap = L.Ribbons[0].Points;
	const int32 NLap = Lap.Num();
	const double StepLap = StepOf(L, 0);
	const bool bTurns = L.bTurns;
	if (bTurns)
	{
		Flat.SetNum(NLap);
		FVector2D At(Lap[0].P.X, Lap[0].P.Y);
		for (int32 k = 0; k < NLap; ++k) { Flat[k] = At; At += Stride(Lap[k], Lap[(k + 1) % NLap], StepLap); }
		Whole = At - Flat[0];
	}
	for (int32 r = First; r < L.Ribbons.Num(); ++r)
	{
		const FBellyRibbon& B = L.Ribbons[r];
		TArray<FAt>& A = On[r];
		A.Reset();
		if (B.Points.Num() < 4) continue;
		const bool bLoop = r == 0;
		const double Pace1 = StepOf(L, r);

		// ---- the points it leads over, and how far beside the middle
		TArray<const FBellyRibbon::FPoint*> O;
		TArray<double> U;
		const auto OnLap = [&](int32 k) { k = (k % NLap + NLap) % NLap; O.Add(&Lap[k]); U.Add(bLoop ? 0.0 : (double)On[0][k].Side); };
		const int32 In = bLoop ? 0 : FMath::RoundToInt32(B.Points[0].Way / StepLap), Out = bLoop ? 0 : FMath::RoundToInt32(B.Points.Last().Way / StepLap);
		if (bLoop) for (int32 k = 0; k < NLap; ++k) OnLap(k);
		else
		{
			for (int32 k = -Before; k < 0; ++k) OnLap(In + k);
			for (const FBellyRibbon::FPoint& Q : B.Points) { O.Add(&Q); U.Add(0.0); }
			for (int32 k = 1; k <= After; ++k) OnLap(Out + k);
		}
		const int32 N = O.Num();
		A.SetNum(N);
		const auto Id = [&](int32 i) { return bLoop ? (i % N + N) % N : FMath::Clamp(i, 0, N - 1); };
		// where nothing turns over, the flat world is simply the view from above
		TArray<FVector2D> Mid;
		if (bTurns && bLoop) Mid = Flat;
		else if (bTurns)
		{
			Mid.SetNum(N);
			FVector2D At(O[0]->P.X, O[0]->P.Y);
			for (int32 k = 0; k < N; ++k) { Mid[k] = At; if (k + 1 < N) At += Stride(*O[k], *O[k + 1], StepLap); }
		}
		const auto MidOf = [&](int32 k) { const int32 j = Id(k); if (!bTurns) return FVector2D(O[j]->P.X, O[j]->P.Y); return bLoop ? Mid[j] + Whole * ((k - j) / N) : Mid[j]; };
		const auto SideOf = [&](int32 j) { return bTurns ? Beside(*O[j]) : FVector2D(O[j]->R.X, O[j]->R.Y); };
		const auto Turned = [&](int32 k) { return bTurns && O[Id(k)]->bTurned; };

		// ---- how far to the side it may go. Nobody can steer in the air: over a ramp the line stays near the middle, and so does the landing
		TArray<double> Room;
		Room.SetNum(N);
		for (int32 i = 0; i < N; ++i) Room[i] = FMath::Max(0.3, O[i]->Half - 1.25);
		// without a barrier it takes some respect, and on the ceiling one stays in the middle
		if (L.Number > 10) for (int32 i = 0; i < N; ++i) { if (FMath::Min(O[i]->RailL, O[i]->RailR) < 0.02f && !O[i]->bGap) Room[i] = FMath::Max(0.3, Room[i] - 2.3); if (Turned(i)) Room[i] = FMath::Min(Room[i], O[i]->Half * 0.45); }
		for (int32 i = 0; i < N; ++i)
			if (O[i]->bGap && !O[Id(i - 1)]->bGap)
			{
				int32 Hole = 0;
				while (Hole < 200 && O[Id(i + Hole)]->bGap) ++Hole;
				const int32 End = Hole > 14 ? Hole * 3 / 2 + 30 : 36;
				for (int32 k = -9; k <= End; ++k)
					if (const int32 j = Id(i + k); bLoop || j == i + k) Room[j] = FMath::Min(Room[j], FMath::Max(0.3, O[j]->Half * FMath::Lerp(0.26, 0.55, FMath::Max(0.0, (double)k / End))));
			}

		// ---- as straight as it gets: pull every point to where its neighbours want it, first far apart, then close
		for (const int32 Wide : { 16, 8, 4, 2, 1 })
		{
			for (int32 Round = 0; Round < (Wide > 2 ? 160 : 40); ++Round)
				for (int32 s = 0; s < Wide; ++s) for (int32 i = s; i < N; i += Wide)
				{
					if (!bLoop && (i < 2 * Wide || i + 2 * Wide >= N)) continue;
					const auto Q = [&](int32 k) { const int32 j = Id(k); const FVector2D M = MidOf(k), Rt = SideOf(j); return FVector2D(M.X + Rt.X * U[j], M.Y + Rt.Y * U[j]); };
					const FVector2D Goal = (Q(i - Wide) + Q(i + Wide)) * (4.0 / 6.0) - (Q(i - 2 * Wide) + Q(i + 2 * Wide)) * (1.0 / 6.0);
					const FVector2D R = SideOf(i), Here = MidOf(i);
					const double Most = Room[i], W = ((Goal.X - Here.X) * R.X + (Goal.Y - Here.Y) * R.Y) / FMath::Max(R.X * R.X + R.Y * R.Y, 0.2);
					U[i] = FMath::Clamp(U[i] + (W - U[i]) * 1.25, -Most, Most);
				}
		}
		for (int32 i = 0; i < N; ++i) { A[i].Side = (float)U[i]; A[i].P = O[i]->P + O[i]->R * U[i]; }

		// ---- how fast it can be taken
		TArray<double> V, Slope, Dips;
		V.SetNum(N);
		Slope.SetNum(N);
		Dips.SetNum(N);
		for (int32 i = 0; i < N; ++i)
		{
			const FVector P0 = A[Id(i - 4)].P, P1 = A[i].P, P2 = A[Id(i + 4)].P;
			double Xa = P1.X - P0.X, Ya = P1.Y - P0.Y, Xb = P2.X - P1.X, Yb = P2.Y - P1.Y;
			const bool bOver = Turned(i - 4) || Turned(i) || Turned(i + 4);
			if (bOver)
			{
				const auto Q = [&](int32 k) { return MidOf(k) + SideOf(Id(k)) * U[Id(k)]; };
				const FVector2D Da = Q(i) - Q(i - 4), Db = Q(i + 4) - Q(i);
				Xa = Da.X; Ya = Da.Y; Xb = Db.X; Yb = Db.Y;
			}
			const double La = FMath::Sqrt(Xa * Xa + Ya * Ya), Lb = FMath::Sqrt(Xb * Xb + Yb * Yb);
			const bool bEnd = La < 1.0 || Lb < 1.0;
			const double K = !bEnd ? 2.0 * FMath::Atan2(Xa * Yb - Ya * Xb, Xa * Xb + Ya * Yb) / (La + Lb) : 0.0;
			A[i].Curve = (float)K;
			Slope[i] = (P2.Z - P0.Z) / FMath::Max(La + Lb, 0.5);
			const double Dip = !bEnd ? 2.0 * ((P2.Z - P1.Z) / FMath::Max(Lb, 0.5) - (P1.Z - P0.Z) / FMath::Max(La, 0.5)) / (La + Lb) : 0.0;
			Dips[i] = Dip;
			// the same sums as in BellySim::Tick: what the bank gives, what the load gives
			const FVector Rh = FVector(O[i]->R.X, O[i]->R.Y, 0.0).GetSafeNormal();
			const double Sign = K < 0.0 ? -1.0 : 1.0, Ab = FMath::Abs(K), M = Racing / Gravity * Grip;
			const double Need = Ab * FVector::DotProduct(O[i]->R, Rh) - M * (Ab * Sign * FVector::DotProduct(O[i]->U, Rh) + FMath::Max(Dip, -FMath::Min(0.01, Ab * 0.7)));
			const double Have = Gravity * (M * O[i]->U.Z - Sign * O[i]->R.Z);
			V[i] = Need < 1e-5 ? SpeedMost : FMath::Min(SpeedMost, FMath::Sqrt(FMath::Max(9.0, Have / Need)));
			// where it turns over, the road presses as hard as anybody could wish
			if (bOver) { V[i] = FMath::Min(SpeedMost, FMath::Sqrt(Racing * 1.3 / FMath::Max(Ab, 1e-4))); Dips[i] = 0.0; }
		}
		// the way over a cut leads back to the lap, and there the lap decides
		if (!bLoop) V[N - 1] = FMath::Min(V[N - 1], (double)On[0][((Out + After) % NLap + NLap) % NLap].Speed);
		/** The fastest one may leave a ramp without coming down in the next hole, in a barrier or too fast for what follows */
		const double Long1 = 5.0 * Gravity / L.Gravity;
		const auto OffRamp = [&](int32 Lip)
		{
			const FVector To = (A[Lip].P - A[Id(Lip - 2)].P).GetSafeNormal();
			for (double Sp = V[Lip]; Sp > 14.0; Sp -= 1.0)
			{
				FVector P = A[Lip].P, W = To * Sp;
				int32 k = Lip;
				for (double T = 0.0; T < Long1; T += 0.04)
				{
					W.Z -= L.Gravity * 0.04;
					W -= W * (Drag(W.Size()) * 0.9 * 0.04 / FMath::Max(1.0, W.Size()));
					P += W * 0.04;
					while (k < Lip + 260 && FVector::DotProduct(P - O[Id(k + 1)]->P, O[Id(k + 1)]->F) > 0.0) ++k;
					const FBellyRibbon::FPoint& Q = *O[Id(k)];
					if (O[Id(k)]->bGap && FVector::DotProduct(P - Q.P, Q.U) > -2.0) continue;
					if (FVector::DotProduct(P - Q.P, Q.U) > 0.0) continue;
					// here it comes down
					if (!Q.bGap && FMath::Abs(FVector::DotProduct(P - Q.P, Q.R)) < Q.Half - 1.0 && W.Size2D() < V[Id(k + 3)] + 1.5) return Sp;
					break;
				}
			}
			return 14.0;
		};
		for (int32 i = (bLoop ? 2 * N : N) - 2; i >= 0; --i)
		{
			if (O[Id(i)]->bGap && !O[Id(i - 1)]->bGap && (bLoop || i > 2)) V[Id(i)] = FMath::Min(V[Id(i)], OffRamp(Id(i)));
			const int32 a = Id(i), b = Id(i + 1);
			// who is busy turning can only brake a little: more than that, and the tail comes round
			const double Next = V[b], Busy = FMath::Clamp((Next * Next * FMath::Abs((double)A[a].Curve) / Racing - 0.30) / 0.40, 0.0, 1.0);
			// and who is thrown up by a crest can hardly brake at all, nor can anybody in the air
			const double Firm = O[a]->bGap ? 0.0 : FMath::Clamp(1.0 + Next * Next * Dips[a] / Gravity, 0.15, 1.3);
			const double Pull = (BrakePull * FMath::Lerp(0.80, 0.26, Busy) + Rub * Gravity) * Firm + Drag(Next) + L.Gravity * (O[a]->bGap ? 0.0 : Slope[a]);
			V[a] = FMath::Min(V[a], FMath::Sqrt(FMath::Max(25.0, Next * Next + 2.0 * Pace1 * Pull)));
			if (O[a]->Least > 0.f) V[a] = FMath::Max(V[a], Turned(a) || Turned(a + 30) ? O[a]->Least * 1.12 + 2.0 : O[a]->Least * 1.03 + 1.0);          // nobody brakes on the ceiling, nor in front of a hole
		}
		for (int32 i = 0; i < N; ++i) A[i].Speed = (float)V[i];
	}
}
// ------------------------------------------------------------------------------------------------ the driver

void FBellyDriver::Begin(const FBellyLevel& L, int32 Seed, bool bAgain)
{
	Scared = bAgain ? Cut : 0;
	Luck.Initialize(Seed * 7919 + L.Number * 31);
	Here = FPlace();
	Cut = Asked = 0;
	bOver = false;
	AskedWay = -1e9;
	Miss = Hold = Shift = 0.f;
	bEdge = false;
	Rest = 0.f;
	// on the grid everybody waits for the light, and nobody has the same nerves
	bMissSet = !bAgain;
	Miss = 0.02f + Skill.Shaky * 3.f * Luck.FRand();
	bWants = bWasGround = true;
}

FBellyDriver::FPlace FBellyDriver::Go(const FBellyLevel& L, FPlace P, double Metres) const
{
	P.At += Metres;
	if (P.Ribbon > 0)
	{
		const FBellyRibbon& B = L.Ribbons[P.Ribbon];
		const double Long = (B.Points.Num() - 1) * 2.0;
		if (P.At > Long + FBellyLine::After * 2.0 - 4.0) { P.At = B.Points.Last().Way + P.At - Long; P.Ribbon = 0; }
	}
	return P;
}

const FBellyRibbon::FPoint& FBellyDriver::Point(const FBellyLevel& L, const FPlace& P) const
{
	double Way = P.At;
	if (P.Ribbon > 0)
	{
		const FBellyRibbon& B = L.Ribbons[P.Ribbon];
		const double Long = (B.Points.Num() - 1) * 2.0;
		if (P.At >= 0.0 && P.At < Long) return B.Points[(int32)(P.At / 2.0)];
		Way = P.At < 0.0 ? B.Points[0].Way + P.At : B.Points.Last().Way + P.At - Long;
	}
	const TArray<FBellyRibbon::FPoint>& Q = L.Ribbons[0].Points;
	const int32 N = Q.Num();
	return Q[(FMath::FloorToInt32(Way / StepOf(L, 0)) % N + N) % N];
}

FBellyLine::FAt FBellyDriver::Look(const FBellyLevel& L, const FBellyLine& Line, const FPlace& P) const
{
	const TArray<FBellyLine::FAt>& A = Line.On[P.Ribbon];
	const int32 N = A.Num();
	const double K = P.Ribbon ? P.At / 2.0 + FBellyLine::Before : P.At / StepOf(L, 0), F = FMath::FloorToDouble(K), T = K - F;
	const auto Id = [&](int32 i) { return P.Ribbon == 0 ? (i % N + N) % N : FMath::Clamp(i, 0, N - 1); };
	const FBellyLine::FAt& X = A[Id((int32)F)];
	const FBellyLine::FAt& Y = A[Id((int32)F + 1)];
	FBellyLine::FAt O;
	O.P = FMath::Lerp(X.P, Y.P, T);
	O.Side = FMath::Lerp(X.Side, Y.Side, (float)T);
	O.Curve = FMath::Lerp(X.Curve, Y.Curve, (float)T);
	O.Speed = FMath::Lerp(X.Speed, Y.Speed, (float)T);
	return O;
}
bool FBellyDriver::Turns(const FBellyLevel& L, const FPlace& From, double Metres) const
{
	if (!L.bTurns) return false;
	for (double D = 0.0; D <= Metres; D += 6.0) if (Point(L, Go(L, From, D)).bTurned) return true;
	return false;
}

FVector FBellyDriver::Toward(const FBellyLevel& L, const FBellyLine& Line, const FBellyState& S, const FPlace& P, const FBellyLine::FAt& To) const
{
	if (!S.bTurned || P.Ribbon || Here.Ribbon) return S.Flat(To.P - S.P);
	const FBellySpot O = OnWay(L, Here.At);
	const FVector2D D = Line.Rolled(L, P.At, To.Side) - Line.Rolled(L, Here.At, FVector::DotProduct(S.P - O.C, O.R));
	return FVector(D.X, D.Y, 0.0);
}

bool FBellyDriver::Fine(const FBellyLevel& L, const FBellyLine& Line, const FBellyState& S, double Extra, bool bHop, double* Took) const
{
	// nobody hops into a loop, and there is no point in hopping in one
	if (bHop && Turns(L, Here, S.V.Size() * 1.35 + 12.0)) return false;
	if (Skill.bWild) return true;
	const FVector Nose = S.Nose(), N = S.bGround ? S.N : FVector::UpVector;
	FVector P = S.P, V = S.V;
	if (!S.bGround)
	{
		// not down yet: it will be, in a moment
		FBellySpot F;
		Find(L, P, &F);
		if (F) { V -= F.N * FMath::Min(0.0, FVector::DotProduct(V, F.N)); P = F.C + F.N * FBellyState::Radius; }
	}
	V += Nose * Extra;
	if (bHop) V += N * HopUp;
	constexpr double Dt = 0.03;
	const FPlace Then0 = Go(L, Here, 0.0);
	for (double T = 0.0; T < (L.Number > 10 ? 6.5 : 2.6); T += Dt)
	{
		{
			// it will steer on the way
			const double Sp = FMath::Max(V.Size2D(), 5.0);
			const FVector To = Look(L, Line, Go(L, Here, Sp * (T + 0.36))).P - P;
			const double Turn = FMath::Clamp(FMath::FindDeltaAngleRadians(FMath::Atan2(V.Y, V.X), FMath::Atan2(To.Y, To.X)), -1.0, 1.0) * (T < 0.10 ? 0.4 : 1.0), Can = FMath::Min(Wing * 0.72, Racing) / Sp * Dt, Now = FMath::Clamp(Turn, -Can, Can), C = FMath::Cos(Now), Si = FMath::Sin(Now);
			V = FVector(V.X * C - V.Y * Si, V.X * Si + V.Y * C, V.Z);
		}
		P += V * Dt;
		V.Z -= L.Gravity * Dt;
		if (T < 0.12) continue;
		FBellySpot F, R;
		Find(L, P, &F, &R);
		if (F && F.H <= FBellyState::Radius + 0.05)
		{
			if (Took) *Took = T;
			if (FMath::Abs(F.U) > F.Half - 0.9) return false;
			const double Sp = V.Size2D();
			const FPlace At = Go(L, Here, Sp * T);
			// nobody wants to come down right in front of a hole on a narrow way
			if (bHop && (At.Ribbon > 0 || Then0.Ribbon > 0)) for (double D = -8.0; D < 36.0; D += 4.0) if (Point(L, Go(L, At, D)).bGap) return false;			// after it there has to be room to slow down, and it has to go about the right way
			const FBellyLine::FAt Then = Look(L, Line, Go(L, Here, Sp * (T + 0.10)));
			if (Sp > Then.Speed * Skill.Pace * Mood + 0.8) return false;
			const FBellyLine::FAt Ahead = Look(L, Line, Go(L, At, FMath::Max(8.0, Sp * 0.45)));
			const FVector To = Ahead.P - P;
			const double A = FMath::FindDeltaAngleRadians(FMath::Atan2(V.Y, V.X), FMath::Atan2(To.Y, To.X)), Can = Racing / FMath::Max(Sp, 5.0);
			return FMath::Abs(A) < FMath::Clamp(Can * 0.40, 0.06, 0.40);
		}
		if (P.Z < S.P.Z - (L.Number > 10 ? 110.0 : 60.0)) break;
	}
	return false;
}

void FBellyFingers::Press(FBellyInput& In)
{
	const float Want = Hands[At % Late];
	Hands[At % Late] = In.Steer;
	if (Kind == EBellyHands::Stick)
	{
		// 0.14 s from one side to the other
		Thumb += FMath::Clamp(Want - Thumb, -0.12f, 0.12f);
		In.Steer = Thumb;
	}
	else
	{
		const float Beat = (At % 14) / 14.f;
		In.Steer = FMath::Abs(Want) > (Kind == EBellyHands::Taps ? 0.10f + 0.75f * Beat : 0.30f) ? FMath::Sign(Want) : 0.f;
		In.Brake = In.Brake > 0.6f || (In.Brake > 0.15f && At / 9 % 3 == 0) ? 1.f : 0.f;
		In.Paddle = In.Paddle > 0.5f ? 1.f : 0.f;
	}
	++At;
}

FBellyInput FBellyDriver::Drive(const FBellyLevel& L, const FBellyLine& Line, const FBellyState& S, TConstArrayView<FBellyOther> Others)
{
	FBellyInput In;
	constexpr float Dt = (float)Step;
	const float Keen = FMath::Clamp(1.f - (1.f - Mood) * 7.f, 0.f, 1.f);          // whoever waits for somebody does not hop
	const double V = S.V.Size();
	Rest = FMath::Max(0.f, Rest - Dt);

	// ---- where it is
	const double Way = S.Way - L.Lap * FMath::FloorToDouble(S.Way / L.Lap);
	if (S.Via > 0)
	{
		const FBellyRibbon& B = L.Ribbons[S.Via];
		if (Here.Ribbon != S.Via) Here.At = 0.0;
		Cut = Here.Ribbon = S.Via;           // meant to or not
		bOver = true;
		double Best = 1e18;
		const int32 g = FMath::RoundToInt32(Here.At / 2.0);
		for (int32 i = FMath::Clamp(g - 20, 0, B.Points.Num() - 1); i <= FMath::Min(B.Points.Num() - 1, FMath::Max(g, 0) + 40); ++i)
			if (const double D = FVector::DistSquared2D(B.Points[i].P, S.P); D < Best) { Best = D; Here.At = i * 2.0 + FVector::DotProduct(S.P - B.Points[i].P, B.Points[i].F); }
	}
	else if (Cut > 0)
	{
		const FBellyRibbon& B = L.Ribbons[Cut];
		const double Into = Apart(Way, B.Points[0].Way, L.Lap), Past = Apart(Way, B.Points.Last().Way, L.Lap);
		Here = { Cut, bOver ? (B.Points.Num() - 1) * 2.0 + Past : Into };
		// missed it, or long past it
		if (bOver ? Past < -120.0 || Past > FBellyLine::After * 2.0 - 12.0 : Into > B.From - B.Points[0].Way + 12.0 || Into < -FBellyLine::Before * 2.0) Cut = 0;
		// so slow that the ramp would only be embarrassing
		else if (!bOver && Into > -60.0 && Into < -35.0 && V < B.Needs + 1.0) Cut = 0;
	}
	if (Cut == 0) Here = { 0, Way };
	// ---- a way to cut it short is coming: do we dare?
	if (Cut == 0 || (bOver && S.Via == 0))
		for (int32 c = 1; c < L.Ribbons.Num(); ++c)
		{
			const FBellyRibbon& B = L.Ribbons[c];
			if (B.Points.Num() < 4 || c == Cut) continue;
			const double D = Apart(B.Points[0].Way, Way, L.Lap);
			if (Scared == c) { if (D < -60.0 && D > -400.0) Scared = 0; else continue; }
			if (D < 60.0 || D > FBellyLine::Before * 2.0 - 6.0 || (Asked == c && FMath::Abs(S.Way - AskedWay) < 340.0)) continue;
			Asked = c;
			AskedWay = S.Way;
			if (OnlyCut >= 0 ? OnlyCut == c : Luck.FRand() < Skill.Nerve) { Cut = c; bOver = false; Here = { c, -D }; }
		}
	// ---- things to go for, and things to go around
	const double See = FMath::Clamp(V * 1.1, 14.0, 60.0);
	float Goal = 0.f;
	double Close = 1e9;
	const auto Aside = [&](const FVector& P, double Room, bool bAt, double Keen1 = 1.0)
	{
		const FVector To = P - S.P;
		const double Far = To.Size2D();
		if (Far > See * Keen1 || Far < 2.0 || Far > Close || FVector::DotProduct(To, S.V) < 0.0) return;
		const FBellyLine::FAt A = Look(L, Line, Go(L, Here, Far));
		const FBellyRibbon::FPoint& O = Point(L, Go(L, Here, Far));
		const double U = FVector::DotProduct(P - O.P, O.R), Off = U - A.Side;
		if (bAt) { if (FMath::Abs(Off) < Room) { Close = Far; Goal = (float)Off; } return; }
		if (FMath::Abs(Off) > Room) return;
		Close = Far;
		double Way1 = Off > 0.0 ? Off - Room : Off + Room;
		if (FMath::Abs(A.Side + Way1) > O.Half - 0.8) Way1 = Off > 0.0 ? Off + Room : Off - Room;
		Goal = (float)Way1;
	};
	for (const FBellyPart& Q : L.Parts)
	{
		if (FVector::DistSquared(Q.At, S.P) > FMath::Square(See + 25.0)) continue;
		FVector At;
		FQuat Rot;
		Pose(Q, S.Clock + FVector::Dist2D(Q.At, S.P) / FMath::Max(V, 8.0), At, Rot);
		if (At.Z < S.P.Z + 9.0 && At.Z > S.P.Z - 9.0) Aside(At, Q.Half.X + 1.0, false);
	}
	for (const FBellyOther& O : Others) if (FVector::DotProduct(S.V - O.V, O.P - S.P) > 0.0) Aside(O.P + O.V * 0.3, 1.5, false);
	if (Close > 1e8)
		for (const FBellyZone& Z : L.Zones)
		{
			const double Keen1 = bFish && L.Number > 10 && Z.Kind == EBellyZone::Fish ? 2.4 : 1.0;
			if (FVector::DistSquared(Z.At, S.P) > FMath::Square(See * Keen1)) continue;
			if (Z.Kind == EBellyZone::Boost && Here.Ribbon == 0 && Z.Least <= 0.f) Aside(Z.At, 5.0, true);
			else if (Z.Kind == EBellyZone::Beans && !(S.BeansGot & (1ull << (Z.Index & 63))) && S.Gas < 0.8f && Skill.Beans > 0.3f) Aside(Z.At, 4.0, true);
			else if (Z.Kind == EBellyZone::Fish && bFish && !(S.FishGot & (1u << Z.Index))) Aside(Z.At, 14.0, true, Keen1);
		}
	{
		// nobody changes lanes in front of a ramp: where the beak points there is where one lands
		bool bSoon = false;
		for (const double T : { 0.25, 0.45, 0.65 }) bSoon |= Point(L, Go(L, Here, FMath::Max(3.0, V * T))).bGap;
		const float Rate = (bSoon ? 0.6f : 3.6f) * Dt;
		Shift += FMath::Clamp(Goal - Shift, -Rate, Rate);
	}

	const auto Aim = [&](const FPlace& P)
	{
		FBellyLine::FAt A = Look(L, Line, P);
		if (FMath::Abs(Shift) > 0.02f)
		{
			const FBellyRibbon::FPoint& Q = Point(L, P);
			const double U = FMath::Clamp((double)A.Side + Shift, -Q.Half + 0.8, Q.Half - 0.8);
			A.P += Q.R * (U - A.Side);
			A.Side = (float)U;
		}
		return A;
	};

	const double PathAt = V > 2.0 ? S.HeadOf(S.V) : S.Yaw;
	// ---- how fast
	double Goal1 = 1e9;
	for (const double T : { 0.05, 0.12, 0.2 }) Goal1 = FMath::Min(Goal1, (double)Look(L, Line, Go(L, Here, V * T)).Speed);
	Goal1 = Skill.bWild ? 1e9 : Goal1 * Skill.Pace * Mood;
	if (const float Least = Point(L, Here).Least; Least > 0.f) Goal1 = FMath::Max(Goal1, Least * 1.03 + 1.0);
	if (S.bGround)
	{
		// ---- steering
		const double Far = FMath::Clamp(3.5 + V * 0.36, 6.0, 34.0);
		const FPlace Then1 = Go(L, Here, Far);
		const FVector To = Toward(L, Line, S, Then1, Aim(Then1));
		const double A = FMath::FindDeltaAngleRadians(PathAt, FMath::Atan2(To.Y, To.X)), Rate = 2.0 * V * FMath::Sin(FMath::Clamp(A, -1.4, 1.4)) / FMath::Max(To.Size2D(), 3.0);
		In.Steer = (float)KeyFor(S, PathAt, Rate);

		if (V > Goal1 + 0.3) In.Brake = (float)FMath::Clamp((V - Goal1) * 0.5, 0.0, 1.0);
		else In.Paddle = 1.f;
		if (FMath::Abs(S.Steer) > 0.33f) In.Brake = FMath::Min(In.Brake, 0.29f);       // no drifting by mistake
		// ---- too fast for this one: on the edge, until the beak points out of it
		const double Ask = FMath::Abs(Rate) * V / FMath::Max(BellySim::Hold(S, V).Grip, 10.0);
		bEdge = Skill.Edge > 0.f && V > 13.0 && (bEdge ? Ask > 0.62 || (Skill.Edge > 1.f && EdgeT < 2.4f) : Ask > FMath::Lerp(1.9, 1.10, (double)Skill.Edge));
		EdgeT = bEdge ? EdgeT + Dt : 0.f;
		if (bEdge) { In.Brake = 1.f; In.Paddle = 0.f; In.Steer = Rate > 0.0 ? 1.f : -1.f; }
	}
	else
	{
		// ---- in the air it follows the beak as well, a little less willingly
		const double Far = FMath::Clamp(4.0 + V * 0.42, 7.0, 40.0);
		const FPlace Then1 = Go(L, Here, Far);
		const FVector To = Toward(L, Line, S, Then1, Aim(Then1));
		const double A = FMath::FindDeltaAngleRadians(PathAt, FMath::Atan2(To.Y, To.X)), Rate = 2.0 * V * FMath::Sin(FMath::Clamp(A, -1.4, 1.4)) / FMath::Max(To.Size2D(), 3.0);
		In.Steer = (float)KeyFor(S, PathAt, Rate);
		// down, where the brakes are
		if (V > Goal1 + 3.0 && !Point(L, Go(L, Here, V * 0.25)).bGap && !Point(L, Go(L, Here, V * 0.1)).bGap) In.Brake = 1.f;
	}

	// ---- jumping
	if (S.bGround != bWasGround)
	{
		if (!S.bGround)
		{
			// nobody hits it exactly, and nobody misses it by the same amount twice
			const float A = Luck.FRand(), B = Luck.FRand();
			Miss = 0.014f + Skill.Shaky * FMath::Sqrt(-2.f * FMath::Loge(FMath::Max(A, 1e-6f))) * FMath::Cos(UE_TWO_PI * B);
			bMissSet = true;
			bWants = Luck.FRand() < Skill.Hops * Keen;
		}
		bWasGround = S.bGround;
	}
	if (Hold > 0.f) { Hold -= Dt; In.bJump = Hold > 0.f; }
	else if (bEdge && S.bGround) {}
	else if (S.Run < 0.3 && S.bFresh && bMissSet && S.bGround)
	{
		if (S.Ground >= Miss) { bMissSet = false; if (Skill.Hops > 0.f && Miss < WindowLate) { In.bJump = true; Hold = 0.10f; } }
	}
	else if (V > 9.0)
	{
		const bool bCutAhead = Cut > 0 && !bOver && Here.At > V * -0.7;
		if (S.bGround)
		{
			// is there a hole, and will it be long enough without a jump?
			if (Point(L, Go(L, Here, FMath::Max(1.2, V * 0.045))).bGap)
			{
				bool bHigh = false;
				if (bFish) for (const FBellyZone& Z : L.Zones) if (Z.Kind == EBellyZone::Fish && !(S.FishGot & (1u << Z.Index)) && FVector::DotProduct(Z.At - S.P, S.V) > 0.0 && (L.Number > 10 ? FVector::Dist2D(Z.At, S.P) < 140.0 : FVector::Dist2D(Z.At, S.P) < 45.0 && Z.At.Z > S.P.Z + 2.4)) bHigh = true;
				if (bHigh || !Fine(L, Line, S, 0.0, false)) { In.bJump = true; Hold = 0.10f; }
			}
			else if (bMissSet && S.bFresh && S.Ground >= Miss && S.Ground <= WindowLate + 0.05f)
			{
				bMissSet = false;
				if (bWants && !bCutAhead && Fine(L, Line, S, S.Ground <= WindowLate ? Push(S.Chain + 1, true) : 0.0, true)) { In.bJump = true; Hold = 0.10f; }
			}
			else if (!S.bFresh || S.Ground > 0.25f)
			{
				// from the ground: only if there will be room for a second one
				if (Rest <= 0.f && Skill.Hops > 0.f && !bCutAhead && S.Via == 0)
				{
					Rest = 0.12f;
					double T = 0.6;
					if (Fine(L, Line, S, 0.0, true, &T) && Luck.FRand() < Skill.Hops * Keen)
					{
						const FBellyLine::FAt Then = Look(L, Line, Go(L, Here, V * T * 2.3));
						if (Skill.bWild || Then.Speed * Skill.Pace * Mood > V + Push(S.Chain + 1, true) + 1.0) { In.bJump = true; Hold = 0.10f; }
					}
				}
			}
		}
		else if (bMissSet && Miss < 0.f && S.Air > 0.15f && S.V.Z < 0.0)
		{
			FBellySpot F;
			Find(L, S.P, &F);
			if (F && (F.H - FBellyState::Radius) / FMath::Max(1.0, -FVector::DotProduct(S.V, F.N)) <= -Miss)
			{
				bMissSet = false;
				if (bWants && !bCutAhead && Fine(L, Line, S, Push(S.Chain + 1, true), true)) { In.bJump = true; Hold = 0.10f; }
			}
		}
	}

	// ---- beans, where it is straight for a while
	{
		double Room = 1e9;
		for (const double T : { 0.4, 0.8, 1.2, 1.6 }) Room = FMath::Min(Room, (double)Look(L, Line, Go(L, Here, (V + 6.0) * T)).Speed * Skill.Pace * Mood);
		if (S.bFart) In.bFart = V < Room - 3.0;
		else In.bFart = Keen > 0.7f && S.Gas > FMath::Lerp(0.95f, 0.45f, Skill.Beans) && V < Room - 14.0 && V > 8.0 && FMath::Abs(S.Slip) < 0.2;
	}
	return In;
}
