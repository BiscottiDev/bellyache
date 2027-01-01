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
		O.bFree = A.bFree;
		O.bDeck = A.bDeck && E.bDeck;
		O.Way = i + 1 < B.Points.Num() ? FMath::Lerp(A.Way, E.Way, T) : A.Way + Long * T;
		if (A.bTurned || E.bTurned) { O.bTurned = true; O.Q = FQuat::Slerp(A.Q, E.Q, T); }
	}

	/** Another idea of up for the same penguin. A small turn takes the beak along; after a big one it points where it pointed before */
	void Turn(FBellyState& S, const FQuat& To, bool bTurned)
	{
		if (S.Q.AngularDistance(To) > 0.2)
		{
			const FVector D = To.UnrotateVector(S.Nose());
			if (D.SizeSquared2D() > 1e-4) S.Yaw = FMath::Atan2(D.Y, D.X);
		}
		S.Q = To;
		S.bTurned = bTurned;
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

double FBellyLevel::Daylight(const FVector& P) const
{
	double Most = 0.0;
	for (const FHole& H : Holes)
	{
		const double Side = FMath::Max(0.0, FVector2D::Distance(H.At, FVector2D(P.X, P.Y)) - H.R * 0.8), Down = FMath::Max(0.0, H.Z - P.Z);
		Most = FMath::Max(Most, FMath::Exp(-Side / 34.0 - Down / 210.0));
	}
	return Most;
}

double FBellyLand::At(double X, double Y) const
{
	const double U = (X - Low.X) / Cell, V = (Y - Low.Y) / Cell;
	const int32 i = FMath::FloorToInt32(U), k = FMath::FloorToInt32(V);
	if (i < 0 || k < 0 || i + 1 >= W || k + 1 >= H) return Out;
	const double A = U - i, B = V - k;
	return FMath::Lerp(FMath::Lerp((double)Of(i, k), (double)Of(i + 1, k), A), FMath::Lerp((double)Of(i, k + 1), (double)Of(i + 1, k + 1), A), B);
}

double FBellyLevel::HourAt(double Share) const
{
	if (Day.Num() < 2) return Hour;
	int32 i = 0;
	while (i + 2 < Day.Num() && Day[i + 1].X <= Share) ++i;
	// slopes that are the same from both sides: the sun never jerks
	const auto Slope = [this](int32 k) { const int32 A = FMath::Max(0, k - 1), B = FMath::Min(Day.Num() - 1, k + 1); return (Day[B].Y - Day[A].Y) / FMath::Max(1e-4f, Day[B].X - Day[A].X); };
	const double Wide = Day[i + 1].X - Day[i].X, T = FMath::Clamp((Share - Day[i].X) / FMath::Max(Wide, 1e-4), 0.0, 1.0);
	return FMath::CubicInterp((double)Day[i].Y, Slope(i) * Wide, (double)Day[i + 1].Y, Slope(i + 1) * Wide, T);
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
				for (double S : { -1.0, 1.0 }) { const FVector E = Q.P + Q.R * (S * (Q.Half + 3.5)); X += FVector2D(E.X, E.Y); if (Q.bTurned) { const FVector In = E + Q.U * 8.0; X += FVector2D(In.X, In.Y); } }
			}
			X = X.ExpandBy(1.5);
			const int32 X0 = FMath::Clamp(FMath::FloorToInt32((X.Min.X - CellLow.X) / Cell), 0, CellW - 1), X1 = FMath::Clamp(FMath::FloorToInt32((X.Max.X - CellLow.X) / Cell), 0, CellW - 1);
			const int32 Y0 = FMath::Clamp(FMath::FloorToInt32((X.Min.Y - CellLow.Y) / Cell), 0, CellH - 1), Y1 = FMath::Clamp(FMath::FloorToInt32((X.Max.Y - CellLow.Y) / Cell), 0, CellH - 1);
			for (int32 y = Y0; y <= Y1; ++y) for (int32 x = X0; x <= X1; ++x) Cells[y * CellW + x].Add({ b, i });
		}
	}
	// ---- bridges: where something else passes below
	for (int32 b = 0; b < Ribbons.Num(); ++b)
	{
		FBellyRibbon& B = Ribbons[b];
		const int32 N = B.Points.Num();
		const auto Id = [&](int32 i) { return B.bLoop ? (i % N + N) % N : FMath::Clamp(i, 0, N - 1); };
		TArray<bool> Raw;
		Raw.SetNum(N);
		ParallelFor(N, [&](int32 i)
		{
			const FBellyRibbon::FPoint& Q = B.Points[i];
			bool bOver = false;
			for (const double U : { -1.0, -0.5, 0.0, 0.5, 1.0 }) BellySim::Cover(*this, Q.P + Q.R * (U * Q.Half), 2.6, b, i, [&](double Z) { bOver |= Z < Q.P.Z - 2.2; }, true);
			Raw[i] = bOver;
		}, N < 200);
		for (int32 i = 0; i < N; ++i)
		{
			bool bOver = false;
			for (int32 k = -2; k <= 2; ++k) bOver |= Raw[Id(i + k)];
			B.Points[i].bDeck = bOver;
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
	bTurns = Ribbons.Num() && Ribbons[0].Points.ContainsByPredicate([](const FBellyRibbon::FPoint& Q) { return Q.bTurned; });
}

void BellySim::Cover(const FBellyLevel& L, const FVector& P, double Margin, int32 Ribbon, int32 Own, TFunctionRef<void(double Z)> What, bool bHoles)
{
	const int32 x = FMath::FloorToInt32((P.X - L.CellLow.X) / FBellyLevel::Cell), y = FMath::FloorToInt32((P.Y - L.CellLow.Y) / FBellyLevel::Cell);
	if (x < 0 || y < 0 || x >= L.CellW || y >= L.CellH) return;
	for (const FBellyLevel::FSpan& Q : L.Cells[y * L.CellW + x])
	{
		const FBellyRibbon& B = L.Ribbons[Q.Ribbon];
		const int32 M = B.Pieces();
		for (int32 i = Q.First; i < FMath::Min(M, Q.First + FBellyLevel::SpanLong); ++i)
		{
			if (Q.Ribbon == Ribbon)
			{
				int32 D = FMath::Abs(i - Own);
				if (B.bLoop) D = FMath::Min(D, M - D);
				if (D < 16) continue;
			}
			const FBellyRibbon::FPoint& A = B.Points[i];
			const FBellyRibbon::FPoint& E = B.Next(i);
			if (A.bGap && !bHoles) continue;
			const double Ga = (P.X - A.P.X) * A.F.X + (P.Y - A.P.Y) * A.F.Y, Gb = (P.X - E.P.X) * E.F.X + (P.Y - E.P.Y) * E.F.Y;
			if (Ga < 0.0 || Gb >= 0.0) continue;
			const double T = Ga / (Ga - Gb), Half = FMath::Lerp((double)A.Half, (double)E.Half, T);
			const FVector C = FMath::Lerp(A.P, E.P, T), Rt = FMath::Lerp(A.R, E.R, T);
			const double U = ((P.X - C.X) * Rt.X + (P.Y - C.Y) * Rt.Y) / FMath::Max(Rt.X * Rt.X + Rt.Y * Rt.Y, 0.2);
			if (FMath::Abs(U) > Half + Margin) continue;
			What(C.Z + Rt.Z * FMath::Clamp(U, -Half, Half) + A.Bowl * FMath::Square(FMath::Min(1.0, FMath::Abs(U) / Half)));
		}
	}
}

void BellySim::Find(const FBellyLevel& L, const FVector& P, FBellySpot* Floor, FBellySpot* Road, FBellySpot* Roof, FBellySpot* Belly, const double* Way)
{
	const double Reach = L.bSoar ? RoadSoar : RailReach;
	const int32 X = FMath::FloorToInt32((P.X - L.CellLow.X) / FBellyLevel::Cell), Y = FMath::FloorToInt32((P.Y - L.CellLow.Y) / FBellyLevel::Cell);
	if (X < 0 || Y < 0 || X >= L.CellW || Y >= L.CellH) return;
	double Low = 1e9, Near = 1e9, High = -45.0;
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
				const bool bHangs = O.bFree || O.bDeck;
				if (Floor && !O.bGap && Out <= 0.05 && O.H > -1.1 && O.H < Low) { Low = O.H; *Floor = O; }
				if (Belly && bHangs && !O.bGap && Out <= 0.3 && O.H <= -1.1 && O.H > -Thick - R) *Belly = O;
				if (Roof && !O.bGap && Out <= -0.25 && O.H <= -1.1 && O.H > High)
				{
					// something that hangs is only a wall for those who meet the end of it, behind a hole
					const int32 N = B.Points.Num();
					const auto Hole = [&](int32 k) { return B.Points[B.bLoop ? (k + N) % N : FMath::Max(0, k)].bGap; };
					if (!bHangs || (O.bFree && O.H > -2.0 && (Hole(i - 1) || Hole(i - 2)))) { High = O.H; *Roof = O; }
				}
				// beside another road one is only if one is on none, and what hangs overhead is no road at all if there is one below
				if (const double Off = FMath::Abs(O.H - R) + (Out > 0.0 ? 4.0 + 2.0 * Out : 0.0) + (bHangs && O.H < -1.0 ? 50.0 : 0.0) + (Way && L.bSoar && FMath::Abs(FMath::Frac((O.Way - *Way) / L.Lap + 0.5) - 0.5) * L.Lap > 70.0 ? 60.0 : 0.0); Road && Out <= 2.8 && O.H > -7.0 && O.H < Reach && Off < Near) { Near = Off; *Road = O; }
			}
			A = E;
			Ga = Gb;
		}
	}
	// whoever lies on something is there and nowhere else
	if (Road && Floor && *Floor && Floor->H < 1.5) *Road = *Floor;
}

double BellySim::WayOf(const FBellyLevel& L, const FVector& P, double Way)
{
	const TArray<FBellyRibbon::FPoint>& B = L.Ribbons[0].Points;
	const int32 N = B.Num();
	const double Ds = L.Lap / N;
	int32 Best = 0;
	double Near = UE_DOUBLE_BIG_NUMBER;
	const auto Try = [&](int32 i) { i = (i % N + N) % N; if (const double D = FVector::DistSquared(B[i].P, P); D < Near) { Near = D; Best = i; } };
	const auto Away = [&] { return Near > FMath::Square(B[Best].Half + 6.0); };
	// around there first: the way into a loop and the way out of it lie side by side. Whoever was put back is somewhere else
	const int32 From = (int32)FMath::FloorToDouble(Way / Ds), Wide = FMath::CeilToInt32(35.0 / Ds);
	for (int32 i = From - Wide; i <= From + Wide; ++i) Try(i);
	if (Away())
	{
		for (int32 i = 0; i < N; i += 4) Try(i);
		for (int32 i = Best - 3, e = Best + 3; i <= e; ++i) Try(i);
		if (Away()) return -1.0;
	}
	const double On = B[Best].Way + FMath::Clamp(FVector::DotProduct(P - B[Best].P, B[Best].F), -Ds, Ds);
	return On < 0.0 ? On + L.Lap : On;
}

bool BellySim::FrameAt(const FBellyLevel& L, const FVector& P, double Way, FQuat& Q)
{
	Q = FQuat::Identity;
	if (!L.bTurns) return false;
	const double At = WayOf(L, P, Way);
	if (At < 0.0) return false;
	const FBellySpot O = OnWay(L, At);
	if (!O.bTurned || FVector::DistSquared(O.C, P) > FMath::Square(O.Half + 6.0)) return false;
	Q = O.Q;
	return true;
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
	const double Z = L.Ground(From.X, From.Y);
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

BellySim::FHold BellySim::Hold(const FBellyState& S, double Speed, bool bDrift)
{
	const double Lean = FMath::Abs((double)S.Steer);
	if (!S.bGround) return { Wing, WingFull, FMath::Min(TurnMost, TurnIn * Wing / FMath::Max(Speed, 8.0)), FMath::Lerp(3.0, BellySim::Back, Lean), 0.06, Scrub };
	const double Grip = FMath::Min(GripMost, Mu * FMath::Clamp(S.Load, 0.0, 75.0)) * (bDrift ? DriftHold : 1.0);
	// slow bellies turn at once, fast ones have to ask the ice. The beak may turn a little more than the ice can follow, and what the
	// two differ in is a slide
	return { Grip, bDrift ? SlipFull * 2.0 : SlipFull, FMath::Min(TurnMost, (bDrift ? 1.15 : 1.0) * TurnIn * FMath::Max(Grip, 8.0) / FMath::Max(Speed, 4.0)), bDrift ? 0.7 : FMath::Lerp(3.8, BellySim::Back, Lean), 0.05 + 0.0006 * Speed, bDrift ? DriftScrub : Scrub };
}

double BellySim::Leads(const FBellyState& S, double Speed)
{
	if (S.Bends == 0.f || Speed < 6.0) return 0.0;
	const double Against = S.Bends * S.Steer < 0.f ? 1.0 - FMath::Min(1.0, 2.2 * FMath::Abs(S.Steer)) : 1.0;
	if (S.bTurned) return FMath::Clamp(S.Bends * Speed * Speed, -LeadOver, LeadOver) / Speed * (0.35 + 0.65 * Against);
	return FMath::Clamp(LeadShare * S.Bends * Speed * Speed, -Lead, Lead) / Speed * Against;
}

double BellySim::KeyFor(const FBellyState& S, double Path, double Rate)
{
	const double V = S.V.Size();
	Rate -= Leads(S, V);
	const FHold H = Hold(S, V);
	// the ice gives something only to those whose beak points into the corner a little
	const double Lean = -H.Full * FMath::Clamp(Rate * V / FMath::Max(H.Grip, 4.0), -1.25, 1.25);
	return FMath::Clamp(Unbend((Rate + 8.0 * FMath::FindDeltaAngleRadians(S.Yaw, Path - Lean) - H.Back * S.Slip) / FMath::Max(H.Most, 0.1)), -1.0, 1.0);
}
// ------------------------------------------------------------------------------------------------ one step

void BellySim::Place(const FBellyLevel& L, FBellyState& S, double Way, double Side, double Speed)
{
	const FBellySpot O = OnWay(L, Way, Side);
	S.P = O.C + O.N * (R + 0.02);
	S.N = O.N;
	S.V = O.F * Speed;
	S.Q = O.Q;
	S.bTurned = O.bTurned;
	S.bFell = false;
	S.Yaw = S.HeadOf(O.F);
	S.YawV = S.Slip = 0.0;
	S.Load = Gravity;
	S.Way = Way;
	S.Via = 0;
	S.bGround = true;
	S.bDead = S.bFart = S.bDrift = S.bScrape = S.bSnow = S.bFresh = false;
	S.Death = EBellyDeath::None;
	S.Air = S.Numb = S.RailT = S.PadT = S.DeadT = S.LostT = S.DeepT = S.Cool = S.Steer = S.DriftT = S.Bends = 0.f;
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
	const double Sense = S.Numb > 0.f ? 0.3 : 1.0, Pull1 = L.Gravity, Rest = Gravity - Pull1;          // where things weigh less, a belly holds as well as ever
	{
		// a body has to lean over before it turns
		const float W = FMath::Clamp(In.Steer, -1.f, 1.f) * (float)Sense, Rate = W * S.Steer < 0.f || FMath::Abs(W) < FMath::Abs(S.Steer) ? 14.f : FMath::Abs(S.Steer) < 0.5f ? 9.f : 4.5f;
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
	const FVector Fwd = S.bGround ? (Nose - S.N * FVector::DotProduct(Nose, S.N)).GetSafeNormal() : Nose, Rgt = S.bGround ? FVector::CrossProduct(S.N, Fwd) : S.bTurned ? FVector::CrossProduct(S.Up(), Nose) : FVector(-Nose.Y, Nose.X, 0.0);
	const double Sp = S.V.Size(), Brake = FMath::Clamp((double)In.Brake, 0.0, 1.0) * Sense, Air = Drag(Sp) * (1.0 - 0.42 * FMath::Clamp((double)In.Tow, 0.0, 1.0));
	const FVector Dir = Sp > 0.02 ? S.V / Sp : FVector::ZeroVector;
	const bool bDrifted = S.bDrift;
	/** The way follows the beak. Beta: how far it is to the right of it */
	const auto Carve = [&](const FHold& H, const FVector& Right, double Vr, double Beta)
	{
		const double A = FMath::Abs(Beta), Pull = H.Grip * FMath::Min(1.0, A / H.Full) * (1.0 - 0.16 * Smooth01((A - 0.45) / 0.6));
		const double Side = FMath::Clamp(Vr, -Pull * Dt, Pull * Dt), Was = S.V.Size();
		S.V -= Right * Side;
		const double Now = S.V.Size();
		if (Now < 0.5 || Now >= Was) return;
		// as fast as before, unless it slides quite sideways: then it only rubs
		const double Kept = FMath::Lerp(Was, Now, Smooth01((A - 0.55) / 0.6));
		S.V *= FMath::Max(0.0, Kept - FMath::Max(0.0, FMath::Abs(Side) / Dt - Free) * H.Cost * Dt) / Now;
	};
	S.bDrift = false;
	S.Top = FMath::Max(S.Top, (float)Sp);
	if (S.bGround)
	{
		S.Ground += Dtf;
		const double Vf = FVector::DotProduct(S.V, Fwd), Vr = FVector::DotProduct(S.V, Rgt), Beta = FMath::Atan2(Vr, FMath::Max(FMath::Abs(Vf), 1.5));
		S.Slip = Beta;
		S.bDrift = Brake > 0.3 && FMath::Abs(S.Steer) > 0.35f && Sp > 9.0;
		FHold H = Hold(S, Sp, S.bDrift);
		if (S.bTurned) H.Cost *= 0.2;              // pressed into the ice like that nobody slides

		// ---- the beak. Left alone it comes back by itself
		S.YawV += (Bend(S.Steer) * H.Most + H.Back * Beta - S.YawV) * (1.0 - FMath::Exp(-Dt / H.Slow));

		Carve(H, Rgt, Vr, Beta);

		// ---- on the edge of the belly. Who lets go in time is pushed out of the corner
		if (S.bDrift) S.DriftT += Dtf * FMath::Clamp((float)FMath::Abs(Beta) * 5.f, 0.3f, 1.f);
		else if (bDrifted || S.DriftT > 0.f)
		{
			if (Brake < 0.3 && S.DriftT > SwishFrom)
			{
				const double K = FMath::Clamp((S.DriftT - SwishFrom) / (SwishFull - SwishFrom), 0.f, 1.f), Much = FMath::Lerp(SwishLeast, SwishMost, K);
				S.V += Fwd * (Much * FMath::Clamp((SpeedMost - Sp) / 22.0, 0.06, 1.0));
				Say(EBellyEvent::Swish, Much, FMath::RoundToInt32(K * 100.0));
				S.DriftT = 0.f;
			}
			else if (Brake < 0.3 || (S.DriftT -= Dtf * 2.f) < 0.f) S.DriftT = 0.f;
		}

		// ---- along
		const double Firm = FMath::Clamp(S.Load / Gravity, 0.0, 1.7);
		S.V -= Dir * FMath::Min(Sp, (Rub * S.Load + Air + BrakePull * Brake * Firm * (S.bDrift ? 0.30 : 1.0)) * Dt);          // sideways, a belly slides more than it stops
		if (In.Paddle > 0.f && Brake < 0.1 && Vf < PaddleTop) S.V += Fwd * (PaddlePull * In.Paddle * Sense * (1.0 - FMath::Max(Vf, 0.0) / PaddleTop) * FMath::Min(Firm, 1.0) * Dt);
		if (Brake > 0.5 && Sp < 2.5) S.V -= Fwd * (6.0 * Dt);
		S.V.Z -= Pull1 * Dt;

		// ---- speed that nobody renews gets cold
		if (S.Ground > CoolAfter && S.Chain > 0 && !S.bDrift) { S.Cool += Dtf; if (S.Cool >= CoolEvery) { S.Cool = 0.f; --S.Chain; } }
	}
	else
	{
		S.Air += Dtf;
		if (S.Air > 0.06f) S.Ground = 0.f;
		const double Beta = FMath::Atan2(FVector::DotProduct(S.V, Rgt), FMath::Max(FMath::Abs(FVector::DotProduct(S.V, Fwd)), 1.5));
		S.Slip = Beta;
		S.DriftT = 0.f;
		FHold H = Hold(S, Sp);
		if (L.bSoar) H.Cost *= FMath::Lerp(0.6, 0.12, Smooth01((S.Air - 0.3) / 0.5));
		S.YawV += (Bend(S.Steer) * H.Most + H.Back * Beta - S.YawV) * (1.0 - FMath::Exp(-Dt / H.Slow));
		S.V -= Dir * (Air * 0.9 * Dt);
		// ---- flippers out: the way it flies follows the beak as well
		if (S.bTurned)
		{
			const FVector Top = S.Up();
			const double Up = FVector::DotProduct(S.V, Top);
			S.V -= Top * Up;
			Carve(H, Rgt, FVector::DotProduct(S.V, Rgt), Beta);
			S.V += Top * (Up - (Dive * Brake + Magnet * S.Hug) * Dt);
			S.V.Z -= Pull1 * Dt;
		}
		else
		{
			const double Up = S.V.Z;
			S.V.Z = 0.0;
			Carve(H, Rgt, FVector::DotProduct(S.V, Rgt), Beta);
			S.V.Z = Up;
			S.V.Z -= (Pull1 + Dive * Brake) * Dt;
		}
	}
	if (const double Lead1 = Leads(S, Sp) * Sense * Dt; Lead1 != 0.0)
	{
		if (S.bTurned) S.V = FQuat(S.Up(), Lead1).RotateVector(S.V);
		else
		{
			const double C = FMath::Cos(Lead1), Si = FMath::Sin(Lead1);
			S.V = FVector(S.V.X * C - S.V.Y * Si, S.V.X * Si + S.V.Y * C, S.V.Z);
		}
		S.Yaw += Lead1;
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
	FBellySpot Floor, Road, Belly;
	Find(L, S.P, &Floor, &Road, nullptr, &Belly, &S.Way);
	bool bOn = false;
	if (Belly && !(Floor && Floor.H < 1.0))
	{
		// a bridge is as hard from below as from above
		S.P -= Belly.N * (Belly.H + Thick + R);
		if (const double Into = FVector::DotProduct(S.V, Belly.N); Into > 0.0)
		{
			S.V -= Belly.N * (Into * 1.3);
			if (Into > 1.5)
			{
				S.V *= 0.94;
				S.Chain = FMath::Max(0, S.Chain - 2);
				++S.Hits;
				Say(EBellyEvent::Bonk, Into);
			}
		}
	}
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
				const double Whole = Floor.bTurned && Vn < 0.0 ? S.V.Size() : 0.0;
				S.V -= Floor.N * Vn;
				// a road that turns over takes nothing for it; who falls into it loses a good part, but not everything
				if (const double Now = S.V.Size(); Whole > 0.0 && Now > 1.0) S.V *= FMath::Min(Whole, Now * (bWas ? 1.05 : 1.18)) / Now;
				S.N = Floor.N;
				bOn = true;
				if (bWas) S.Load += (FMath::Clamp(-Vn / Dt + Rest * Floor.N.Z, 0.0, 90.0) - S.Load) * 0.12;
				else
				{
					const double Hit = -Vn;
					S.Load = Gravity;
					if (S.Air > 0.2f)
					{
						// the belly bites: at once it goes a good deal more where the beak points
						const FVector To = (S.Nose() - S.N * FVector::DotProduct(S.Nose(), S.N)).GetSafeNormal(), Side = FVector::CrossProduct(S.N, To);
						const double Was = S.V.Size();
						S.V -= Side * FMath::Clamp(FVector::DotProduct(S.V, Side) * 0.50, -9.0, 9.0);
						S.V *= FMath::Min(1.03, Was / FMath::Max(S.V.Size(), 0.5));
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
	if (L.bTurns)
	{
		// ---- which way is up? On a road that turns over it tells, and as long as one is close to it. Then the world does again
		const FBellySpot& At = bOn ? Floor : Road;
		if (At && At.bTurned && (bOn || (At.H < 3.5 && At.H > -0.5 && FMath::Abs(At.U) < At.Half + 0.6)))
		{
			Turn(S, At.Q, true);
			const TArray<FBellyRibbon::FPoint>& Q = L.Ribbons[At.Ribbon].Points;
			const double Least = Q[FMath::Clamp(At.Piece, 0, Q.Num() - 1)].Least;
			S.Hug = Least > 1.0 ? (float)Smooth01((S.V.Size() / Least - 0.72) / 0.16) : 1.f;
		}
		else if (S.bTurned)
		{
			S.bFell |= S.Up().Z < 0.35;
			Turn(S, FQuat::Identity, false);
		}
	}
	if (!bOn)
	{
		S.N = FMath::Lerp(S.N, S.Up(), 0.012).GetSafeNormal();
		S.Load *= 0.97;
	}

	// ---- how it goes on
	S.Bends = 0.f;
	if (Road && Road.H < 7.0)
	{
		const FBellyRibbon& B = L.Ribbons[Road.Ribbon];
		const int32 N = B.Points.Num(), i = Road.Piece + FMath::RoundToInt32(FMath::Min(3.0, S.V.Size() * 0.03));
		const auto At = [&](int32 k) -> const FBellyRibbon::FPoint& { return B.Points[B.bLoop ? (k % N + N) % N : FMath::Clamp(k, 0, N - 1)]; };
		const FBellyRibbon::FPoint& A = At(i - 3);
		const FBellyRibbon::FPoint& E = At(i + 4);
		// backwards round the lap there is nothing that leads
		if (FVector::DotProduct(S.V, Road.F) > 0.0) S.Bends = (float)(FMath::FindDeltaAngleRadians(A.Head(), E.Head()) / FMath::Max(A.bTurned || E.bTurned ? 7.0 * L.Lap / N : FVector::Dist2D(A.P, E.P), 1.0) * (1.0 - Smooth01((Road.H - 3.0) / 4.0)));
	}

	// ---- barriers
	S.bScrape = S.bSnow = false;
	if (Road && Road.H > -1.5 && Road.H < (L.bSoar ? RailSoar : RailReach)) for (int32 k = 0; k < 2; ++k)
	{
		const double Side = k ? 1.0 : -1.0, Over = Road.U * Side - (Road.Half - R);
		if ((k ? Road.RailR : Road.RailL) <= 0.02f || Over <= -Bank || Over > 1.3) continue;
		const FVector Out = Road.R * Side;
		if (const double To = FVector::DotProduct(S.V, Out), Deep = FMath::Min(1.0, 1.0 + Over / Bank); To > -1.0 && (S.bGround || Road.H < 6.0))
		{
			// it turns the way, and takes only a little of the speed
			const double Was = S.V.Size();
			S.V -= Out * FMath::Min(BankPush * Deep * Dt, To + 1.0);
			if (const double Now = S.V.Size(); Now > 1.0) S.V *= FMath::Lerp(Now, Was, 0.8) / Now * (1.0 - 0.10 * Deep * Dt);
			S.bSnow = To > 0.5 && Was > 6.0;
		}
		if (Over <= 0.0) continue;
		S.P -= Out * Over;
		const double Into = FVector::DotProduct(S.V, Out);
		if (Into <= 0.0) continue;
		S.V -= Out * (Into * 1.22);
		S.DriftT = 0.f;
		if (S.RailT <= 0.f && Into > 1.2)
		{
			// a kiss costs next to nothing, head first a third
			S.V *= 1.0 - FMath::Clamp(0.015 + 0.009 * Into, 0.0, 0.34);
			S.Chain = FMath::Max(0, S.Chain - (Into > 9.0 ? 3 : Into > 4.0 ? 2 : 1));
			// the wall turns the beak the right way
			const double D = FMath::FindDeltaAngleRadians(S.Yaw, S.HeadOf(Road.F));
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
			if (S.PadT > 0.f)
			{
				// one right after the other: no second push, but still nobody leaves it too slow
				if (L.bSoar && Z.Least > 0.f) { const FVector To = Z.Push.GetSafeNormal(); S.V += To * FMath::Max(0.0, Z.Least - FVector::DotProduct(S.V, To)); }
				break;
			}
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
		if (FMath::Abs(D) < 45.0 || (Cut && D > Cut->From - Cut->To - 40.0 && D < Cut->To - Cut->From + 150.0)) { S.Way += D; S.LostT = 0.f; }          // off a cut one may also fall back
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
	// beside the track is a bank of snow, as high as the track. Beside a bridge there is nothing
	const bool bBank = !S.bGround && Road && !Floor && !Road.bGap && !Road.bDeck && !Road.bFree && FMath::Abs(Road.U) > Road.Half + 0.3 && Road.H < 0.3 && Road.H > -3.0;
	// whoever comes down in front of the far side of a hole finds a wall there. The ice begins at its upper end
	FBellySpot Roof;
	if (!S.bGround && !Floor && !bBank) Find(L, S.P, nullptr, nullptr, &Roof);
	if (L.bSoar && Roof && Roof.H > -2.2 && FMath::Abs(Roof.U) < Roof.Half && FVector::DotProduct(S.V, Roof.F) > 12.0)
	{
		// by the tip of the beak. It costs a good part of the speed, and everybody has seen it
		S.P = Roof.C + Roof.N * R;
		S.V = (S.V - Roof.N * FVector::DotProduct(S.V, Roof.N)) * 0.70;
		S.N = Roof.N;
		S.Load = Gravity;
		S.bGround = true;
		S.bFresh = false;
		S.Air = S.Ground = 0.f;
		S.Asks = 0;
		S.Ask = 99.f;
		S.Chain = 0;
		++S.Hits;
		Say(EBellyEvent::Bonk, Scraped);
		Roof = FBellySpot();
	}
	const bool bWall = (bool)Roof && FVector::DotProduct(S.V, Roof.F) != 0.0;
	// where there is nothing below, somebody has to say when it is over: no road in sight for a while, and far below the last one
	S.DeepT = !S.bGround && (!Road || Road.H < -6.0) ? S.DeepT + Dtf : 0.f;
	const bool bDeep = L.World == EBellyWorld::Sky && S.DeepT > 0.5f && S.P.Z < OnWay(L, S.Way).C.Z - 12.0, bLoop = S.bFell && (S.bGround || bBank);
	const bool bSea = L.Wet() && S.P.Z < 0.1, bSnow = bBank || (!S.bGround && S.P.Z < Deep + 0.25), bLost = S.LostT > 0.35f || (!S.bGround && S.Air > 6.0 * Gravity / Pull1) || S.P.ContainsNaN() || S.V.ContainsNaN();
	if (bSea || bSnow || bLost || bWall || bDeep || bLoop)
	{
		if (S.P.ContainsNaN()) S.P = L.Ribbons[0].Points[0].P;
		if (bWall && !bSea && !bLost)
		{
			// flat against it, and not in it
			const FVector Dir1 = S.V.GetSafeNormal2D();
			S.P -= S.V * Dt + Dir1 * 0.35;
			S.N = -Dir1;
		}
		if (bLost || bWall || bLoop) S.V = FVector::ZeroVector;
		S.bDead = true;
		S.DeadT = 0.f;
		S.Death = bSea ? L.World == EBellyWorld::Fire ? EBellyDeath::Lava : EBellyDeath::Sea : bLoop ? EBellyDeath::Loop : bDeep ? EBellyDeath::Fell : bLost ? EBellyDeath::Lost : bWall ? EBellyDeath::Wall : L.World == EBellyWorld::Fire && !bBank && S.P.Z < OnWay(L, S.Way).C.Z - 4.0 ? EBellyDeath::Lava : EBellyDeath::Snow;
		if (!S.bDone) ++S.Deaths;
		if (S.bFart) { S.bFart = false; Say(EBellyEvent::FartEnd, S.FartT); }
		Say(EBellyEvent::Dead, 1.0);
	}
}
