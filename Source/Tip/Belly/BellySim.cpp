#include "Belly/BellySim.h"

namespace
{
	constexpr double R = FBellyState::Radius;

	double Smooth01(double K) { K = FMath::Clamp(K, 0.0, 1.0); return K * K * (3.0 - 2.0 * K); }

	/** One piece of a ribbon, seen from P. Ga, Gb: how far P is past the planes through its two ends */
	void Look(const FBellyRibbon& B, int32 Ribbon, int32 i, const FVector& P, double Ga, double Gb, FBellySpot& O)
	{
		const FBellyRibbon::FPoint& A = B.Points[i];
		const FBellyRibbon::FPoint& E = B.Next(i);
		const double Long = FVector::Dist(A.P, E.P);
		double T = FMath::Clamp(Ga / FMath::Max(Ga - Gb, 1e-9), 0.0, 1.0);
		FVector C, D;
		for (int32 k = 0; k < 2; ++k)
		{
			// a curve through both points that has the right direction at both of them: no edges, however fast you are
			const double T2 = T * T, T3 = T2 * T;
			C = A.P * (2.0 * T3 - 3.0 * T2 + 1.0) + A.F * (Long * (T3 - 2.0 * T2 + T)) + E.P * (3.0 * T2 - 2.0 * T3) + E.F * (Long * (T3 - T2));
			D = (E.P - A.P) * (6.0 * T - 6.0 * T2) + A.F * (Long * (3.0 * T2 - 4.0 * T + 1.0)) + E.F * (Long * (3.0 * T2 - 2.0 * T));
			if (k == 0) T = FMath::Clamp(T + FVector::DotProduct(P - C, D) / FMath::Max(D.SizeSquared(), 1e-9), 0.0, 1.0);
		}
		O.Ribbon = Ribbon;
		O.Piece = i;
		O.T = T;
		O.F = D.GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, A.F);
		O.R = FMath::Lerp(A.R, E.R, T);
		O.R = (O.R - O.F * FVector::DotProduct(O.R, O.F)).GetSafeNormal();
		const FVector Up = FVector::CrossProduct(O.F, O.R), Off = P - C;
		O.Half = FMath::Lerp((double)A.Half, (double)E.Half, T);
		O.U = FVector::DotProduct(Off, O.R);
		const double Bowl = FMath::Lerp((double)A.Bowl, (double)E.Bowl, T), K = FMath::Clamp(O.U / FMath::Max(O.Half, 0.1), -1.0, 1.0), Curl = Bowl * K * K, Slope = 2.0 * Bowl * K / FMath::Max(O.Half, 0.1);
		O.N = (Up - O.R * Slope).GetSafeNormal();
		O.H = (FVector::DotProduct(Off, Up) - Curl) * FVector::DotProduct(O.N, Up);
		O.C = C + O.R * O.U + Up * Curl;
		O.RailL = FMath::Min(A.RailL, E.RailL);
		O.RailR = FMath::Min(A.RailR, E.RailR);
		O.bGap = A.bGap;
		O.Way = i + 1 < B.Points.Num() ? FMath::Lerp(A.Way, E.Way, T) : A.Way + Long * T;
	}

	struct FHit { FVector N = FVector::UpVector; double Depth = 0.0; FVector At = FVector::ZeroVector; };

	bool TouchPart(const FBellyPart& Q, const FVector& At, const FQuat& Rot, const FVector& P, FHit& Out)
	{
		const FVector L = Rot.UnrotateVector(P - At);
		if (Q.Shape == EBellyShape::Ball)
		{
			const double D = L.Size(), Most = Q.Half.X + R;
			if (D >= Most) return false;
			Out.N = D > 1e-6 ? (P - At) / D : FVector::UpVector;
			Out.Depth = Most - D;
			Out.At = At + Out.N * Q.Half.X;
			return true;
		}
		FVector C;
		if (Q.Shape == EBellyShape::Drum)
		{
			const double D = L.Size2D(), K = D > Q.Half.X ? Q.Half.X / D : 1.0;
			C = FVector(L.X * K, L.Y * K, FMath::Clamp(L.Z, -Q.Half.Z, Q.Half.Z));
		}
		else C = FVector(FMath::Clamp(L.X, -Q.Half.X, Q.Half.X), FMath::Clamp(L.Y, -Q.Half.Y, Q.Half.Y), FMath::Clamp(L.Z, -Q.Half.Z, Q.Half.Z));
		const FVector D = L - C;
		const double S = D.Size();
		if (S >= R) return false;
		FVector N;
		if (S > 1e-6) { N = D / S; Out.Depth = R - S; }
		else
		{
			// the middle is inside: out by the nearest side, with a liking for the top
			const double Up = Q.Half.Z - L.Z;
			double X, Y;
			FVector Nx, Ny;
			if (Q.Shape == EBellyShape::Drum) { const double F = L.Size2D(); X = Q.Half.X - F; Nx = F > 1e-6 ? FVector(L.X / F, L.Y / F, 0) : FVector::ForwardVector; Y = 1e9; Ny = Nx; }
			else { X = Q.Half.X - FMath::Abs(L.X); Nx = FVector(L.X < 0 ? -1 : 1, 0, 0); Y = Q.Half.Y - FMath::Abs(L.Y); Ny = FVector(0, L.Y < 0 ? -1 : 1, 0); }
			const double Least = FMath::Min(Up * 0.7, FMath::Min(X, Y));
			if (Least == Up * 0.7) { N = FVector::UpVector; Out.Depth = Up + R; }
			else if (Least == X) { N = Nx; Out.Depth = X + R; }
			else { N = Ny; Out.Depth = Y + R; }
		}
		Out.N = Rot.RotateVector(N);
		Out.At = At + Rot.RotateVector(C);
		return true;
	}
}

// ------------------------------------------------------------------------------------------------ the level

double FBellyLand::At(double X, double Y) const
{
	const double U = (X - Low.X) / Cell, V = (Y - Low.Y) / Cell;
	const int32 i = FMath::FloorToInt32(U), k = FMath::FloorToInt32(V);
	if (i < 0 || k < 0 || i + 1 >= W || k + 1 >= H) return -40.0;
	const double A = U - i, B = V - k;
	return FMath::Lerp(FMath::Lerp((double)Of(i, k), (double)Of(i + 1, k), A), FMath::Lerp((double)Of(i, k + 1), (double)Of(i + 1, k + 1), A), B);
}

void FBellyLevel::Finish()
{
	// ---- a grid that knows which pieces of track are where
	FBox2D All(ForceInit);
	for (const FBellyRibbon& B : Ribbons) for (const FBellyRibbon::FPoint& Q : B.Points) for (double S : { -1.0, 1.0 }) All += FVector2D(Q.P.X + Q.R.X * Q.Half * S, Q.P.Y + Q.R.Y * Q.Half * S);
	All = All.ExpandBy(12.0);
	CellLow = All.Min;
	CellW = FMath::CeilToInt32((All.Max.X - All.Min.X) / Cell) + 1;
	CellH = FMath::CeilToInt32((All.Max.Y - All.Min.Y) / Cell) + 1;
	Cells.Reset();
	Cells.SetNum(CellW * CellH);
	for (int32 b = 0; b < Ribbons.Num(); ++b)
	{
		const FBellyRibbon& B = Ribbons[b];
		for (int32 i = 0; i < B.Pieces(); i += SpanLong)
		{
			FBox2D X(ForceInit);
			for (int32 k = i; k <= FMath::Min(i + SpanLong, B.Pieces()); ++k)
			{
				const FBellyRibbon::FPoint& Q = B.Points[k % B.Points.Num()];
				for (double S : { -1.0, 1.0 }) { const FVector E = Q.P + Q.R * (S * (Q.Half + 3.5)); X += FVector2D(E.X, E.Y); }
			}
			X = X.ExpandBy(1.5);
			const int32 X0 = FMath::Clamp(FMath::FloorToInt32((X.Min.X - CellLow.X) / Cell), 0, CellW - 1), X1 = FMath::Clamp(FMath::FloorToInt32((X.Max.X - CellLow.X) / Cell), 0, CellW - 1);
			const int32 Y0 = FMath::Clamp(FMath::FloorToInt32((X.Min.Y - CellLow.Y) / Cell), 0, CellH - 1), Y1 = FMath::Clamp(FMath::FloorToInt32((X.Max.Y - CellLow.Y) / Cell), 0, CellH - 1);
			for (int32 y = Y0; y <= Y1; ++y) for (int32 x = X0; x <= X1; ++x) Cells[y * CellW + x].Add({ b, i });
		}
	}
	for (FBellyPart& Q : Parts) Q.Reach = (Q.Shape == EBellyShape::Ball ? Q.Half.X : Q.Half.Size()) + Q.Move.Slide.Size() + 1.0;
	Fish = Beans = 0;
	for (FBellyZone& Z : Zones)
	{
		if (Z.Kind == EBellyZone::Fish) Z.Index = Fish++;
		if (Z.Kind == EBellyZone::Beans) Z.Index = Beans++;
	}
	if (!Checks.Num()) Checks.Add(0.0);
	Checks.Sort();
}

void BellySim::Find(const FBellyLevel& L, const FVector& P, FBellySpot* Floor, FBellySpot* Road)
{
	const int32 X = FMath::FloorToInt32((P.X - L.CellLow.X) / FBellyLevel::Cell), Y = FMath::FloorToInt32((P.Y - L.CellLow.Y) / FBellyLevel::Cell);
	if (X < 0 || Y < 0 || X >= L.CellW || Y >= L.CellH) return;
	double Low = 1e9, Near = 1e9;
	for (const FBellyLevel::FSpan& Sp : L.Cells[Y * L.CellW + X])
	{
		const FBellyRibbon& B = L.Ribbons[Sp.Ribbon];
		const int32 End = FMath::Min(Sp.First + FBellyLevel::SpanLong, B.Pieces());
		const FBellyRibbon::FPoint* A = &B.Points[Sp.First];
		double Ga = FVector::DotProduct(P - A->P, A->F);
		for (int32 i = Sp.First; i < End; ++i)
		{
			const FBellyRibbon::FPoint* E = &B.Next(i);
			const double Gb = FVector::DotProduct(P - E->P, E->F);
			if (Ga >= 0.0 && Gb < 0.0 && FMath::Abs(FVector::DotProduct(P - A->P, A->R)) < A->Half + 5.0)
			{
				FBellySpot O;
				Look(B, Sp.Ribbon, i, P, Ga, Gb, O);
				const double Out = FMath::Abs(O.U) - O.Half;
				if (Floor && !O.bGap && Out <= 0.05 && O.H > -1.1 && O.H < Low) { Low = O.H; *Floor = O; }
				if (Road && Out <= 2.8 && O.H > -7.0 && O.H < RailReach && FMath::Abs(O.H - R) < Near) { Near = FMath::Abs(O.H - R); *Road = O; }
			}
			A = E;
			Ga = Gb;
		}
	}
	// whoever lies on something is there and nowhere else
	if (Road && Floor && *Floor && Floor->H < 1.5) *Road = *Floor;
}

FBellySpot BellySim::OnWay(const FBellyLevel& L, double Way, double Side, int32 Ribbon)
{
	FBellySpot O;
	if (!L.Ribbons.IsValidIndex(Ribbon) || L.Ribbons[Ribbon].Points.Num() < 2) return O;
	const FBellyRibbon& B = L.Ribbons[Ribbon];
	if (B.bLoop) Way -= L.Lap * FMath::FloorToDouble(Way / L.Lap);
	int32 A = 0, E = B.Points.Num();
	while (E - A > 1) { const int32 M = (A + E) / 2; if (B.Points[M].Way <= Way) A = M; else E = M; }
	A = FMath::Min(A, B.Pieces() - 1);
	const FBellyRibbon::FPoint& Q = B.Points[A];
	const FBellyRibbon::FPoint& W = B.Next(A);
	const double Long = A + 1 < B.Points.Num() ? W.Way - Q.Way : L.Lap - Q.Way, T = FMath::Clamp((Way - Q.Way) / FMath::Max(Long, 1e-6), 0.0, 1.0);
	Look(B, Ribbon, A, FMath::Lerp(Q.P, W.P, T), T, T - 1.0, O);
	if (Side != 0.0)
	{
		const FVector P = O.C + O.R * Side;
		const FBellySpot Mid = O;
		Look(B, Ribbon, A, P, T, T - 1.0, O);
		if (FMath::Abs(O.U - Side) > 1.0) O = Mid;
	}
	O.Way = Way;
	return O;
}

bool BellySim::Below(const FBellyLevel& L, const FVector& From, double Most, FVector& Hit, FVector& Normal)
{
	FBellySpot F;
	Find(L, From, &F);
	if (F && F.H < Most) { Hit = F.C; Normal = F.N; return true; }
	const double Z = FMath::Max(L.Land.At(From.X, From.Y), 0.0);
	if (From.Z - Z > Most) return false;
	Hit = FVector(From.X, From.Y, Z);
	Normal = FVector(L.Land.At(From.X - 2.0, From.Y) - L.Land.At(From.X + 2.0, From.Y), L.Land.At(From.X, From.Y - 2.0) - L.Land.At(From.X, From.Y + 2.0), 4.0).GetSafeNormal();
	return true;
}

// ------------------------------------------------------------------------------------------------ things that move

void BellySim::Pose(const FBellyPart& Q, double Clock, FVector& At, FQuat& Rot)
{
	At = Q.At;
	Rot = Q.Rot;
	const FBellyMove& M = Q.Move;
	if (M.Spin != 0.f) Rot = FQuat(M.Axis, FMath::DegreesToRadians(FMath::Fmod(Clock * M.Spin + M.Phase * 360.0, 360.0))) * Q.Rot;
	if (M.Every <= 0.f) return;
	const double K = Clock / M.Every + M.Phase;
	if (M.bLeap)
	{
		// the first 45 % of the time in the air, the rest under water
		const double U = (K - FMath::FloorToDouble(K)) / 0.45, X = U * 2.0 - 1.0;
		if (U >= 1.0) { At += FVector(0, 0, -30.0); return; }
		At += FVector(M.Slide.X * X, M.Slide.Y * X, M.Slide.Z * (1.0 - X * X));
		const FVector2D Flat(M.Slide.X, M.Slide.Y);
		const double Nose = FMath::Atan2(-2.0 * X * M.Slide.Z, FMath::Max(Flat.Size(), 0.1));
		Rot = FRotator(FMath::RadiansToDegrees(Nose), FMath::RadiansToDegrees(FMath::Atan2(M.Slide.Y, M.Slide.X)), 0.0).Quaternion();
		return;
	}
	At += M.Slide * FMath::Sin(K * UE_DOUBLE_TWO_PI);
}

float BellySim::Gust(const FBellyZone& Z, double Clock)
{
	if (Z.Every <= 0.f) return 1.f;
	const double U = FMath::Frac(Clock / Z.Every + Z.Phase);
	return (float)(Smooth01(U * 6.0) * (1.0 - Smooth01((U - 0.5) * 8.0)));
}

// ------------------------------------------------------------------------------------------------ numbers

double BellySim::Push(int32 Chain, bool bPerfect)
{
	const int32 n = FMath::Max(Chain, 1);
	return (PushFirst + PushMore * FMath::Min(n, ChainFull) + 0.35 * FMath::Max(0, n - ChainFull)) * (bPerfect ? PushPerfect : 1.0);
}

double BellySim::Drag(double Speed)
{
	const double Over = FMath::Max(0.0, Speed - DragFrom);
	return DragLow * Speed * Speed + DragHigh * Over * Over;
}

// ------------------------------------------------------------------------------------------------ one step

void BellySim::Place(const FBellyLevel& L, FBellyState& S, double Way, double Side, double Speed)
{
	const FBellySpot O = OnWay(L, Way, Side);
	S.P = O.C + O.N * (R + 0.02);
	S.N = O.N;
	S.V = O.F * Speed;
	S.Yaw = FMath::Atan2(O.F.Y, O.F.X);
	S.YawV = S.Slip = 0.0;
	S.Load = Gravity;
	S.Way = Way;
	S.Via = 0;
	S.bGround = true;
	S.bDead = S.bFart = S.bDrift = S.bScrape = S.bFresh = false;
	S.Death = EBellyDeath::None;
	S.Air = S.Numb = S.RailT = S.PadT = S.DeadT = S.LostT = S.Cool = S.Steer = 0.f;
	S.Ground = 1.f;
	S.Ask = 99.f;
	S.Asks = 0;
	S.Chain = 0;
}

void BellySim::Begin(const FBellyLevel& L, FBellyState& S, int32 Slot)
{
	const double Clock = S.Clock;
	S = FBellyState();
	S.Clock = Clock;
	const FVector2D At = FBellyLevel::Slot(Slot);
	Place(L, S, At.X, At.Y, 0.0);
	S.Best = At.X;
	S.Ground = 0.f;
	S.bFresh = true;
}

void BellySim::Respawn(const FBellyLevel& L, FBellyState& S)
{
	if (S.Check < 0) { Place(L, S, -5.0, 0.0, 12.0); return; }
	Place(L, S, L.CheckWay(S.Check) + 0.5, 0.0, 17.0);
}

double BellySim::BumpInto(FBellyState& A, const FVector& P, const FVector& V)
{
	FVector D = P - A.P;
	const double Far = D.Size(), Most = 2.0 * R * 1.08;
	if (Far >= Most || Far < 1e-6) return 0.0;
	D /= Far;
	A.P -= D * (Most - Far) * 0.5;
	const double Into = FVector::DotProduct(A.V - V, D);
	if (Into <= 0.0) return 0.0;
	A.V -= D * (Into * 0.72);
	return Into;
}

double BellySim::Bump(FBellyState& A, FBellyState& B)
{
	if (A.bDead || B.bDead) return 0.0;
	const FVector P = A.P, V = A.V;
	const double K = BumpInto(A, B.P, B.V);
	if (FVector::DistSquared(P, B.P) < FMath::Square(2.0 * R * 1.08)) BumpInto(B, P, V);
	return K;
}

double BellySim::Tow(const FBellyState& A, const FVector& P, const FVector& V)
{
	const FVector To = P - A.P;
	const double Far = To.Size(), Sp = A.V.Size();
	if (Far < 1.2 || Far > 22.0 || Sp < 12.0 || V.SizeSquared() < 144.0) return 0.0;
	const double Line = FVector::DotProduct(To / Far, A.V / Sp);
	return Smooth01((Line - 0.93) / 0.055) * (1.0 - Smooth01((Far - 9.0) / 13.0));
}

void BellySim::Tick(const FBellyLevel& L, FBellyState& S, const FBellyInput& In, TArray<FBellyNote>* Notes)
{
	constexpr double Dt = Step;
	constexpr float Dtf = (float)Step;
	const auto Say = [&](EBellyEvent What, double Power = 0.0, int32 Index = -1) { if (Notes) Notes->Add({ What, (float)Power, S.P, Index }); };
	S.Clock += Dt;
	if (!S.bDone) S.Run += Dt;
	if (S.bDead) { S.DeadT += Dtf; return; }

	const bool bPress = In.bJump && !S.bJumpWas;
	S.bJumpWas = In.bJump;
	S.Numb = FMath::Max(0.f, S.Numb - Dtf);
	S.RailT = FMath::Max(0.f, S.RailT - Dtf);
	S.PadT = FMath::Max(0.f, S.PadT - Dtf);
	S.Ask = FMath::Min(99.f, S.Ask + Dtf);
	const double Sense = S.Numb > 0.f ? 0.3 : 1.0;
	{
		// a body has to lean over before it turns
		const float W = FMath::Clamp(In.Steer, -1.f, 1.f) * (float)Sense, Rate = W * S.Steer < 0.f || FMath::Abs(W) < FMath::Abs(S.Steer) ? 9.f : 5.5f;
		S.Steer += FMath::Clamp(W - S.Steer, -Rate * Dtf, Rate * Dtf);
	}

	// ---- beans, and what they lead to
	if (S.bFart)
	{
		S.Gas -= Dtf / FartLong;
		S.FartT += Dtf;
		if (S.Gas <= 0.f || (!In.bFart && S.FartT > 0.35f)) { S.Gas = FMath::Max(S.Gas, 0.f); S.bFart = false; Say(EBellyEvent::FartEnd, S.FartT); }
	}
	else
	{
		S.Gas = FMath::Min(1.f, S.Gas + Dtf / FartBack);
		if (In.bFart && !S.bFartWas)
		{
			if (S.Gas >= FartLeast) { S.bFart = true; S.FartT = 0.f; Say(EBellyEvent::Fart, S.Gas); }
			else Say(EBellyEvent::Dry, S.Gas);
		}
	}
	S.bFartWas = In.bFart;

	const FVector Nose = S.Nose();
	const FVector Fwd = S.bGround ? (Nose - S.N * FVector::DotProduct(Nose, S.N)).GetSafeNormal() : Nose, Rgt = S.bGround ? FVector::CrossProduct(S.N, Fwd) : FVector(-Nose.Y, Nose.X, 0.0);
	const double Sp = S.V.Size(), Brake = FMath::Clamp((double)In.Brake, 0.0, 1.0) * Sense, Air = Drag(Sp) * (1.0 - 0.42 * FMath::Clamp((double)In.Tow, 0.0, 1.0));
	const FVector Dir = Sp > 0.02 ? S.V / Sp : FVector::ZeroVector;
	S.bDrift = false;
	S.Top = FMath::Max(S.Top, (float)Sp);
	if (S.bGround)
	{
		S.Ground += Dtf;
		const double Vf = FVector::DotProduct(S.V, Fwd), Vr = FVector::DotProduct(S.V, Rgt), Beta = FMath::Atan2(Vr, FMath::Max(FMath::Abs(Vf), 1.5));
		const double Grip = Mu * FMath::Clamp(S.Load, 0.0, 75.0);
		S.Slip = Beta;
		S.bDrift = Brake > 0.3 && FMath::Abs(S.Steer) > 0.35f && Sp > 9.0;

		// ---- the beak: slow bellies turn at once, fast ones have to ask the ice. It may turn a little more than the ice can follow,
		// and what the two differ in is a slide. Left alone it comes back by itself
		const double Most = FMath::Min(2.7, (S.bDrift ? 2.05 : 1.36) * FMath::Max(Grip, 3.0) / FMath::Max(Sp, 4.0));
		const double Align = S.bDrift ? 0.55 : FMath::Lerp(3.4, 1.3, (double)FMath::Abs(S.Steer));
		S.YawV += (S.Steer * Most + Align * Beta - S.YawV) * (1.0 - FMath::Exp(-Dt / (0.085 + 0.0016 * Sp)));

		// ---- hold on sideways
		const double A = FMath::Abs(Beta), Hold = Grip * FMath::Min(1.0, A / SlipFull) * (1.0 - 0.16 * Smooth01((A - 0.35) / 0.6)) * (S.bDrift ? 0.95 : 1.0) * Dt;
		S.V -= Rgt * FMath::Clamp(Vr, -Hold, Hold);

		// ---- along
		const double Firm = FMath::Clamp(S.Load / Gravity, 0.0, 1.7);
		S.V -= Dir * FMath::Min(Sp, (Rub * S.Load + Air + BrakePull * Brake * Firm * (S.bDrift ? 0.35 : 1.0)) * Dt);          // sideways, a belly slides more than it stops
		if (In.Paddle > 0.f && Brake < 0.1 && Vf < PaddleTop) S.V += Fwd * (PaddlePull * In.Paddle * Sense * (1.0 - FMath::Max(Vf, 0.0) / PaddleTop) * FMath::Min(Firm, 1.0) * Dt);
		if (Brake > 0.5 && Sp < 2.5) S.V -= Fwd * (6.0 * Dt);
		S.V.Z -= Gravity * Dt;

		// ---- speed that nobody renews gets cold
		if (S.Ground > CoolAfter && S.Chain > 0) { S.Cool += Dtf; if (S.Cool >= CoolEvery) { S.Cool = 0.f; --S.Chain; } }
	}
	else
	{
		S.Air += Dtf;
		if (S.Air > 0.06f) S.Ground = 0.f;
		const double Beta = FMath::Atan2(FVector::DotProduct(S.V, Rgt), FMath::Max(FMath::Abs(FVector::DotProduct(S.V, Fwd)), 1.5));
		S.Slip = Beta;
		S.YawV += (S.Steer * FMath::Lerp(2.4, 1.5, FMath::Min(1.0, Sp / 50.0)) + 0.8 * Beta - S.YawV) * (1.0 - FMath::Exp(-Dt / 0.10));
		S.V -= Dir * (Air * 0.9 * Dt);
		S.V += Rgt * (S.Steer * 3.5 * Dt);
		S.V.Z -= (Gravity + 15.0 * Brake) * Dt;
	}
	if (S.bFart) S.V += Fwd * (FartPull * FMath::Clamp((SpeedMost - Sp) / 20.0, 0.0, 1.0) * Dt);
	S.Yaw = FMath::UnwindRadians(S.Yaw + S.YawV * Dt);

	// ---- jumping
	const auto Hop = [&]
	{
		S.V += S.N * FMath::Max(0.0, HopUp + 0.04 * FMath::Min(S.Chain, ChainFull) - FMath::Min(0.0, FVector::DotProduct(S.V, S.N)));
		S.bGround = S.bFresh = false;
		S.Air = 0.f;
		S.Asks = 0;
		S.Ask = 99.f;
		Say(EBellyEvent::Hop, S.Chain);
	};
	/** Off: seconds between the ice and the key, below zero: the key was first */
	const auto Timed = [&](float Off)
	{
		const bool bPerfect = Off >= -PerfectEarly && Off <= PerfectLate;
		S.Chain = FMath::Min(S.Chain + 1, ChainMost);
		S.BestChain = FMath::Max(S.BestChain, S.Chain);
		S.Cool = 0.f;
		const FVector To = (S.Nose() - S.N * FVector::DotProduct(S.Nose(), S.N)).GetSafeNormal();
		S.V += To * (Push(S.Chain, bPerfect) * FMath::Clamp((SpeedMost - S.V.Size()) / 22.0, 0.06, 1.0));
		S.Gas = FMath::Min(1.f, S.Gas + (bPerfect ? 0.012f : 0.005f));
		Say(bPerfect ? EBellyEvent::Perfect : EBellyEvent::Good, S.Chain, FMath::RoundToInt32(Off * 1000.f));
	};
	if (bPress)
	{
		if (S.bGround)
		{
			if (S.bFresh && S.Ground <= WindowLate) Timed(S.Ground);
			else if (S.bFresh && S.Ground < 0.40f && S.Chain > 0) { --S.Chain; Say(EBellyEvent::Late, S.Ground); }
			Hop();
		}
		else if (S.Air < 0.09f && S.Ground > 0.f && S.Asks == 0 && S.Ask > 50.f) Hop();        // the edge was already behind you: forgiven
		else if (S.Air > 0.10f) { S.Ask = 0.f; ++S.Asks; }
	}

	// ---- go there
	const bool bWas = S.bGround;
	S.P += S.V * Dt;
	FBellySpot Floor, Road;
	Find(L, S.P, &Floor, &Road);
	bool bOn = false;
	if (Floor)
	{
		const double Deep = Floor.H - R, Vn = FVector::DotProduct(S.V, Floor.N);
		// the ground falls away slowly enough to follow it
		const bool bStick = bWas && Deep < 0.12 && Vn < 4.5 * Dt + 0.02;
		if (Deep <= 0.0 || bStick)
		{
			S.P -= Floor.N * Deep;
			if (Vn <= 0.6 || bStick)
			{
				S.V -= Floor.N * Vn;
				S.N = Floor.N;
				bOn = true;
				if (bWas) S.Load += (FMath::Clamp(-Vn / Dt, 0.0, 90.0) - S.Load) * 0.12;
				else
				{
					const double Hit = -Vn;
					S.Load = Gravity;
					if (S.Air > 0.2f)
					{
						// the belly bites: a part of what goes sideways is gone at once
						const FVector To = (S.Nose() - S.N * FVector::DotProduct(S.Nose(), S.N)).GetSafeNormal(), Side = FVector::CrossProduct(S.N, To);
						S.V -= Side * FMath::Clamp(FVector::DotProduct(S.V, Side) * 0.45, -6.0, 6.0);
						if (Hit > 13.0) S.V *= FMath::Max(0.80, 1.0 - 0.012 * (Hit - 13.0));
						S.Ground = 0.f;
						S.bGround = true;
						Say(EBellyEvent::Land, Hit, FMath::RoundToInt32(S.Air * 1000.f));
						const int32 Asks = S.Asks;
						const float Ask = S.Ask;
						S.Asks = 0;
						S.Ask = 99.f;
						if (Asks == 1 && Ask <= WindowEarly) { Timed(-Ask); Hop(); bOn = false; }
						else if (Asks > 0)
						{
							// a little too early is a pity; hitting the key again and again in the hope that one of them is right is punished
							S.bFresh = false;
							S.Chain = Asks == 1 && Ask <= NearlyEarly ? FMath::Max(0, S.Chain - 3) : 0;
							if (Asks > 1) S.V *= 0.96;
							Say(EBellyEvent::Early, Ask);
						}
						else S.bFresh = true;
					}
					else { S.Asks = 0; S.Ask = 99.f; }
				}
			}
		}
	}
	if (bWas && !bOn) S.Air = FMath::Max(S.Air, 0.001f);
	if (bOn) S.Air = 0.f;
	S.bGround = bOn;
	if (!bOn)
	{
		S.N = FMath::Lerp(S.N, FVector::UpVector, 0.012).GetSafeNormal();
		S.Load *= 0.97;
	}

	// ---- barriers
	S.bScrape = false;
	if (Road && Road.H > -1.5 && Road.H < RailReach) for (int32 k = 0; k < 2; ++k)
	{
		const double Side = k ? 1.0 : -1.0, Over = Road.U * Side - (Road.Half - R);
		if ((k ? Road.RailR : Road.RailL) <= 0.02f || Over <= 0.0 || Over > 1.3) continue;
		const FVector Out = Road.R * Side;
		S.P -= Out * Over;
		const double Into = FVector::DotProduct(S.V, Out);
		if (Into <= 0.0) continue;
		S.V -= Out * (Into * 1.22);
		if (S.RailT <= 0.f && Into > 0.8)
		{
			S.V *= 1.0 - FMath::Clamp(0.035 + 0.011 * Into, 0.0, 0.42);
			S.Chain = FMath::Max(0, S.Chain - (Into > 3.0 ? 2 : 1));
			// the wall turns the beak the right way
			const double D = FMath::FindDeltaAngleRadians(S.Yaw, FMath::Atan2(Road.F.Y, Road.F.X));
			if (FMath::Abs(D) < 1.9) S.Yaw = FMath::UnwindRadians(S.Yaw + D * FMath::Clamp(0.25 + 0.02 * Into, 0.0, 0.7));
			S.YawV *= 0.3;
			S.RailT = 0.30f;
			++S.Hits;
			Say(EBellyEvent::Rail, Into, k);
		}
		else { S.V *= 1.0 - 0.16 * Dt; S.bScrape = true; }
	}

	// ---- things in the way
	for (int32 i = 0; i < L.Parts.Num(); ++i)
	{
		const FBellyPart& Q = L.Parts[i];
		if (FVector::DistSquared(Q.At, S.P) > FMath::Square(Q.Reach + R)) continue;
		FVector At;
		FQuat Rot;
		Pose(Q, S.Clock, At, Rot);
		FHit H;
		if (!TouchPart(Q, At, Rot, S.P, H)) continue;
		if (Q.bDeadly) { S.bDead = true; S.Death = Q.Move.bLeap ? EBellyDeath::Eaten : EBellyDeath::Squashed; ++S.Deaths; Say(EBellyEvent::Dead, 1.0, i); return; }
		FVector Moves = FVector::ZeroVector;
		if (!Q.Move.Still())
		{
			FVector A0;
			FQuat R0;
			Pose(Q, S.Clock - Dt, A0, R0);
			Moves = (H.At - (A0 + R0.RotateVector(Rot.UnrotateVector(H.At - At)))) / Dt;
			if (Moves.SizeSquared() > 3600.0) Moves = FVector::ZeroVector;
		}
		S.P += H.N * FMath::Min(H.Depth, 0.6);
		const double Into = -FVector::DotProduct(S.V - Moves, H.N);
		if (Into <= 0.3) continue;
		S.V += H.N * (Into * 1.1);
		if (Into > 2.0)
		{
			// it costs a third of the speed and a little dignity, but nobody is thrown over the barriers
			S.V *= 0.68;
			S.V += H.N * Q.Punch;
			S.V.Z = FMath::Clamp(S.V.Z, 3.2, 6.0);
			S.bGround = false;
			S.Chain = FMath::Max(0, S.Chain - 3);
			S.Numb = 0.3f;
			S.YawV += (i % 2 ? 1.0 : -1.0) * FMath::Min(5.0, Into * 0.25);
			++S.Hits;
			Say(EBellyEvent::Bonk, Into, i);
		}
	}

	// ---- places where something happens
	for (int32 i = 0; i < L.Zones.Num(); ++i)
	{
		const FBellyZone& Z = L.Zones[i];
		if (FVector::DistSquared(Z.At, S.P) > Z.Half.SizeSquared() + 1.0) continue;
		const FVector Q = Z.Rot.UnrotateVector(S.P - Z.At);
		if (FMath::Abs(Q.X) > Z.Half.X || FMath::Abs(Q.Y) > Z.Half.Y || FMath::Abs(Q.Z) > Z.Half.Z) continue;
		switch (Z.Kind)
		{
		case EBellyZone::Boost:
			if (S.PadT > 0.f) break;
			S.V += Z.Push * FMath::Clamp((SpeedMost - S.V.Size()) / 22.0, 0.06, 1.0);
			if (Z.Least > 0.f) { const FVector To = Z.Push.GetSafeNormal(); S.V += To * FMath::Max(0.0, Z.Least - FVector::DotProduct(S.V, To)); }
			S.PadT = 0.7f;
			Say(EBellyEvent::Boost, Z.Push.Size(), i);
			break;
		case EBellyZone::Beans:
			if (S.BeansGot & (1ull << (Z.Index & 63))) break;
			S.BeansGot |= 1ull << (Z.Index & 63);
			S.Gas = FMath::Min(1.f, S.Gas + BeansFill);
			Say(EBellyEvent::Beans, S.Gas, i);
			break;
		case EBellyZone::Fish:
			if (S.FishGot & (1u << (Z.Index & 31))) break;
			S.FishGot |= 1u << (Z.Index & 31);
			Say(EBellyEvent::Fish, 1.0, i);
			break;
		case EBellyZone::Wind:
			S.V += Z.Push * (Gust(Z, S.Clock) * (S.bGround ? 0.5 : 1.0) * Dt);
			break;
		}
	}

	// ---- how far. Only what was really slid counts: nobody gets from here to there without the track or a cut that leads there
	if (Road)
	{
		double D = Road.Way - (S.Way - L.Lap * FMath::FloorToDouble(S.Way / L.Lap));
		D -= L.Lap * FMath::RoundToDouble(D / L.Lap);
		const FBellyRibbon* Cut = S.Via > 0 ? &L.Ribbons[S.Via] : nullptr;
		if (FMath::Abs(D) < 45.0 || (Cut && D > 0.0 && D < Cut->To - Cut->From + 150.0)) { S.Way += D; S.LostT = 0.f; }
		else if (S.bGround) S.LostT += Dtf;
		if (S.bGround && S.LostT <= 0.f)
		{
			if (Cut && (Road.Ribbon == 0 || Road.Way >= Cut->To - 1.0))
			{
				// back on the lap, and nearer to its end than to where it began
				double Now = S.Way - (Cut->From + Cut->To) * 0.5;
				Now -= L.Lap * FMath::RoundToDouble(Now / L.Lap);
				if (Now > 0.0 && Now < 0.5 * (Cut->To - Cut->From) + 60.0) { ++S.Cuts; Say(EBellyEvent::Cut, Cut->To - Cut->From, S.Via); }
			}
			// where a cut still lies on the lap it is the lap
			const FBellyRibbon& Now1 = L.Ribbons[Road.Ribbon];
			S.Via = Road.Ribbon > 0 && Road.Way > Now1.From + 1.0 && Road.Way < Now1.To - 1.0 ? Road.Ribbon : 0;
		}
	}
	S.Best = FMath::Max(S.Best, S.Way);
	while (!S.bDone && S.Check + 1 < L.CheckCount() && S.Way >= L.CheckWay(S.Check + 1))
	{
		++S.Check;
		if (S.Check > 0 && S.Check % L.Checks.Num() == 0) { S.BeansGot = 0; Say(EBellyEvent::Lap, S.Check / L.Checks.Num(), S.Check); }
		else Say(EBellyEvent::Checkpoint, S.Check % L.Gate == 0 ? 1.0 : 0.0, S.Check);
	}
	if (!S.bDone && S.Way >= L.Length())
	{
		S.bDone = true;
		S.Run -= (S.Way - L.Length()) / FMath::Max(1.0, S.V.Size());
		Say(EBellyEvent::Finish, 1.0);
	}

	// ---- and how it ends when there is nothing below
	const double Deep = L.Land.At(S.P.X, S.P.Y);
	// beside the track is a bank of snow, as high as the track
	const bool bBank = !S.bGround && Road && !Road.bGap && FMath::Abs(Road.U) > Road.Half + 0.3 && Road.H < 0.3 && Road.H > -3.0;
	const bool bSea = S.P.Z < 0.1, bSnow = bBank || (!S.bGround && S.P.Z < Deep + 0.25), bLost = S.LostT > 0.35f || (!S.bGround && S.Air > 6.f) || S.P.ContainsNaN() || S.V.ContainsNaN();
	if (bSea || bSnow || bLost)
	{
		if (S.P.ContainsNaN()) S.P = L.Ribbons[0].Points[0].P;
		if (bLost) S.V = FVector::ZeroVector;
		S.bDead = true;
		S.DeadT = 0.f;
		S.Death = bSea ? EBellyDeath::Sea : bSnow ? EBellyDeath::Snow : EBellyDeath::Lost;
		if (!S.bDone) ++S.Deaths;
		if (S.bFart) { S.bFart = false; Say(EBellyEvent::FartEnd, S.FartT); }
		Say(EBellyEvent::Dead, 1.0);
	}
}
