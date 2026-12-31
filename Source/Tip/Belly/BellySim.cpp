#include "Belly/BellySim.h"

namespace BellySimParts
{
	constexpr double R = FBellyState::Radius;

	struct FHit
	{
		FVector N = FVector::UpVector;
		double Depth = 0.0;
		FVector At = FVector::ZeroVector;
	};

	double Smooth01(double K) { K = FMath::Clamp(K, 0.0, 1.0); return K * K * (3.0 - 2.0 * K); }

	/** The nearest point of a slide. Also works a little below its surface, for those who arrive too fast */
	bool TouchRibbon(const FBellyRibbon& B, const FVector& P, FHit& Out, bool& bWall, FHit& Wall)
	{
		const int32 N = B.Points.Num();
		double Best = 1e18;
		bool bGot = false;
		for (int32 c = 0; c < B.Chunks.Num(); ++c)
		{
			if (!B.Chunks[c].IsInsideOrOn(P)) continue;
			const int32 From = c * 16, To = FMath::Min(N - 1, From + 16);
			for (int32 i = From; i < To; ++i)
			{
				const FBellyRibbon::FPoint& A = B.Points[i];
				const FBellyRibbon::FPoint& E = B.Points[i + 1];
				const FVector D = E.P - A.P;
				const double T0 = FVector::DotProduct(P - A.P, D) / FMath::Max(D.SizeSquared(), 1e-9), T = FMath::Clamp(T0, 0.0, 1.0);
				if (T0 < -1.0 || T0 > 2.0) continue;
				const FVector C = A.P + D * T, Side = FMath::Lerp(A.R, E.R, T).GetSafeNormal(), Up = FMath::Lerp(A.U, E.U, T).GetSafeNormal();
				const FVector O = P - C;
				const double Half = FMath::Lerp((double)A.Half, (double)E.Half, T), Bowl = FMath::Lerp((double)A.Bowl, (double)E.Bowl, T);
				const double U = FVector::DotProduct(O, Side), Uc = FMath::Clamp(U, -Half, Half), K = Uc / FMath::Max(Half, 0.01);
				const FVector Q = C + Side * Uc + Up * (Bowl * K * K);
				const FVector Away = P - Q;
				// how far from this piece, so that the right one wins where a slide passes over itself
				const double Far = Away.SizeSquared();
				if (Far >= Best) continue;
				const double Slope = 2.0 * Bowl * K / FMath::Max(Half, 0.01);
				const FVector Normal = (Up - Side * Slope).GetSafeNormal();
				const double V = FVector::DotProduct(Away, Normal);
				const bool bOver = FMath::Abs(U) <= Half && T0 >= -0.02 && T0 <= 1.02;
				if (bOver)
				{
					if (V >= R || V < -1.1) continue;
					Best = Far;
					bGot = true;
					// far below the surface: that is the bottom side of it
					if (V < -0.42) { Out.N = -Normal; Out.Depth = FMath::Max(0.0, 1.1 + V); }
					else { Out.N = Normal; Out.Depth = R - V; }
					Out.At = Q;
				}
				else
				{
					const double L = FMath::Sqrt(Far);
					if (L >= R || L < 1e-6) continue;
					Best = Far;
					bGot = true;
					Out.N = Away / L;
					Out.Depth = R - L;
					Out.At = Q;
				}
				const double Rail = FMath::Lerp((double)A.Rail, (double)E.Rail, T);
				if (Rail > 0.0 && FMath::Abs(U) > Half - R && FMath::Abs(U) < Half + 0.3 && V < Rail + R * 0.6 && T0 >= 0.0 && T0 <= 1.0)
				{
					bWall = true;
					Wall.N = Side * (U > 0.0 ? -1.0 : 1.0);
					Wall.Depth = FMath::Abs(U) - (Half - R);
					Wall.At = Q;
				}
			}
		}
		return bGot;
	}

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
			const double Up = Q.Half.Z - L.Z, Dn = (Q.Half.Z + L.Z) * 1.5;
			double X, Y;
			FVector Nx, Ny;
			if (Q.Shape == EBellyShape::Drum) { const double F = L.Size2D(); X = Q.Half.X - F; Nx = F > 1e-6 ? FVector(L.X / F, L.Y / F, 0) : FVector::ForwardVector; Y = 1e9; Ny = Nx; }
			else { X = Q.Half.X - FMath::Abs(L.X); Nx = FVector(L.X < 0 ? -1 : 1, 0, 0); Y = Q.Half.Y - FMath::Abs(L.Y); Ny = FVector(0, L.Y < 0 ? -1 : 1, 0); }
			const double Least = FMath::Min(FMath::Min(Up * 0.7, Dn), FMath::Min(X, Y));
			if (Least == Up * 0.7) { N = FVector::UpVector; Out.Depth = Up + R; }
			else if (Least == Dn) { N = -FVector::UpVector; Out.Depth = Dn / 1.5 + R; }
			else if (Least == X) { N = Nx; Out.Depth = X + R; }
			else { N = Ny; Out.Depth = Y + R; }
		}
		Out.N = Rot.RotateVector(N);
		Out.At = At + Rot.RotateVector(C);
		return true;
	}
}

using namespace BellySimParts;

// ------------------------------------------------------------------------------------------------ the level

void FBellyLevel::Finish()
{
	for (FBellyRibbon& B : Ribbons)
	{
		B.Chunks.Reset();
		for (int32 i = 0; i + 1 < B.Points.Num(); i += 16)
		{
			FBox X(ForceInit);
			for (int32 k = i; k <= FMath::Min(i + 16, B.Points.Num() - 1); ++k)
			{
				const FBellyRibbon::FPoint& Q = B.Points[k];
				X += Q.P + Q.R * Q.Half + Q.U * Q.Bowl;
				X += Q.P - Q.R * Q.Half + Q.U * Q.Bowl;
				X += Q.P;
			}
			B.Chunks.Add(X.ExpandBy(1.6));
		}
	}
	Slots = 0;
	for (FBellyPart& Q : Parts)
	{
		Q.Slot = Q.Stuff == EBellyStuff::Crumble && Slots < FBellyState::MaxSlots ? Slots++ : -1;
		Q.Reach = (Q.Shape == EBellyShape::Ball ? Q.Half.X : Q.Half.Size()) + Q.Move.Slide.Size() + 2.0 * Q.Move.Pivot.Size() + 1.0;
	}
	Checkpoints = Fish = 0;
	for (FBellyZone& Z : Zones)
	{
		if (Z.Kind == EBellyZone::Checkpoint) Z.Index = Checkpoints++;
		if (Z.Kind == EBellyZone::Fish) Z.Index = Fish++;
	}
	WayAt.Reset();
	double At = 0.0;
	for (int32 i = 0; i < Way.Num(); ++i) { if (i) At += FVector::Dist(Way[i], Way[i - 1]); WayAt.Add(At); }
}

FVector BellySim::OnWay(const FBellyLevel& L, double Metres, FVector* Dir)
{
	if (L.Way.Num() < 2) return L.Start;
	const int32 i = FMath::Clamp((int32)Algo::UpperBound(L.WayAt, Metres) - 1, 0, L.Way.Num() - 2);
	const FVector D = L.Way[i + 1] - L.Way[i];
	if (Dir) *Dir = D.GetSafeNormal();
	return L.Way[i] + D * FMath::Clamp((Metres - L.WayAt[i]) / FMath::Max(L.WayAt[i + 1] - L.WayAt[i], 1e-6), 0.0, 1.0);
}

double BellySim::Along(const FBellyLevel& L, const FVector& P, int32& Guess, double* Off)
{
	// only looks near the last place: a shortcut has to be found by sliding along it, and crossings do not confuse it
	const int32 From = FMath::Max(0, Guess - 14), To = FMath::Min(L.Way.Num() - 2, Guess + 22);
	double Best = 1e18, At = 0.0;
	int32 Got = Guess;
	for (int32 i = From; i <= To; ++i)
	{
		const FVector D = L.Way[i + 1] - L.Way[i];
		const double T = FMath::Clamp(FVector::DotProduct(P - L.Way[i], D) / FMath::Max(D.SizeSquared(), 1e-9), 0.0, 1.0), F = FVector::DistSquared(P, L.Way[i] + D * T);
		if (F < Best) { Best = F; Got = i; At = FMath::Lerp(L.WayAt[i], L.WayAt[i + 1], T); }
	}
	Guess = Got;
	if (Off) *Off = FMath::Sqrt(Best);
	return At;
}

// ------------------------------------------------------------------------------------------------ things that move

void BellySim::Pose(const FBellyPart& Q, double Clock, FVector& At, FQuat& Rot)
{
	At = Q.At;
	Rot = Q.Rot;
	const FBellyMove& M = Q.Move;
	if (M.Spin != 0.f)
	{
		const FQuat T(M.Axis, FMath::DegreesToRadians(FMath::Fmod(Clock * M.Spin + M.Phase * 360.0, 360.0)));
		At = Q.At + M.Pivot - T.RotateVector(M.Pivot);
		Rot = T * Q.Rot;
	}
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
	const double S = FMath::Sin(K * UE_DOUBLE_TWO_PI);
	if (M.Swing != 0.f)
	{
		const FQuat T(M.Axis, FMath::DegreesToRadians(S * M.Swing));
		At = Q.At + M.Pivot - T.RotateVector(M.Pivot);
		Rot = T * Q.Rot;
	}
	else if (Q.Stuff != EBellyStuff::Blink) At += M.Slide * S;
}

bool BellySim::Solid(const FBellyPart& Q, const FBellyState& S, float* There)
{
	float K = 1.f;
	bool b = true;
	if (Q.Stuff == EBellyStuff::Fake) b = false;
	else if (Q.Stuff == EBellyStuff::Blink && Q.Move.Every > 0.f)
	{
		// there for 55 % of the time; the picture warns before it goes
		const double U = FMath::Frac(S.Clock / Q.Move.Every + Q.Move.Phase);
		b = U < 0.55;
		K = b ? (U > 0.43 ? 0.55f + 0.35f * FMath::Sin((float)U * 260.f) : 1.f) : (float)FMath::Max(0.0, 1.0 - (U - 0.55) * 12.0);
		if (U > 0.94) K = (float)((U - 0.94) / 0.06) * 0.4f;
	}
	else if (Q.Slot >= 0)
	{
		const float T = (float)S.Clock - S.Touched[Q.Slot];
		if (T >= CrumbleAfter && T < CrumbleBack) { b = false; K = FMath::Max(0.f, 1.f - (T - CrumbleAfter) * 4.f); }
		else if (T >= 0.f && T < CrumbleAfter) K = 0.99f - 0.3f * T / CrumbleAfter;
	}
	if (There) *There = K;
	return b;
}

float BellySim::Gust(const FBellyZone& Z, double Clock)
{
	if (Z.Every <= 0.f) return 1.f;
	const double U = FMath::Frac(Clock / Z.Every + Z.Phase);
	return (float)(Smooth01(U * 6.0) * (1.0 - Smooth01((U - 0.5) * 8.0)));
}

// ------------------------------------------------------------------------------------------------ one step

void BellySim::Begin(const FBellyLevel& L, FBellyState& S)
{
	const double Clock = S.Clock;
	S = FBellyState();
	S.Clock = Clock;
	S.P = L.Start;
}

void BellySim::Respawn(const FBellyLevel& L, FBellyState& S)
{
	FVector At = L.Start;
	for (const FBellyZone& Z : L.Zones) if (Z.Kind == EBellyZone::Checkpoint && Z.Index == S.Check) At = Z.At + FVector(0, 0, 0.3);
	S.P = At;
	S.V = S.Carry = FVector::ZeroVector;
	S.N = FVector::UpVector;
	S.bDead = S.bGround = S.bDive = false;
	S.Death = EBellyDeath::None;
	S.Air = S.Coyote = S.JumpAsk = S.KickWait = S.Rise = S.Numb = S.PerfectT = 0.f;
	for (float& T : S.Touched) T = -100.f;
	// find the place on the way again, from everywhere
	double Best = 1e18;
	for (int32 i = 0; i < L.Way.Num(); ++i) if (const double D = FVector::DistSquared(L.Way[i], At); D < Best) { Best = D; S.WayI = i; }
	S.Way = L.WayAt.IsValidIndex(S.WayI) ? L.WayAt[S.WayI] : 0.0;
}

void BellySim::Tick(const FBellyLevel& L, FBellyState& S, const FBellyInput& In, TArray<FBellyNote>* Notes)
{
	constexpr double Dt = Step;
	const auto Say = [&](EBellyEvent What, float Power = 0.f, int32 Index = -1) { if (Notes) Notes->Add({ What, Power, S.P, Index }); };
	S.Clock += Dt;
	if (S.bDead) { if (!S.bDone) S.Run += Dt; return; }
	if (!S.bDone) S.Run += Dt;

	const bool bJumpNow = In.bJump && !S.bJumpWas, bFlopNow = In.bFlop && !S.bFlopWas;
	S.bJumpWas = In.bJump;
	S.bFlopWas = In.bFlop;
	S.JumpAsk = bJumpNow ? 0.13f : FMath::Max(0.f, S.JumpAsk - (float)Dt);
	S.Coyote = FMath::Max(0.f, S.Coyote - (float)Dt);
	S.KickWait = FMath::Max(0.f, S.KickWait - (float)Dt);
	S.Numb = FMath::Max(0.f, S.Numb - (float)Dt);
	S.PerfectT = FMath::Max(0.f, S.PerfectT - (float)Dt);
	S.Loop = FMath::Max(0.f, S.Loop - (float)Dt);
	FVector2D Want = In.Want;
	double Wl = Want.Size();
	if (Wl > 1.0) { Want /= Wl; Wl = 1.0; }
	if (S.Numb > 0.f) { Want *= 0.25; Wl *= 0.25; }

	// ---- on the belly: the slope does the work, steering bends it
	const double Sp2 = FVector2D(S.V.X, S.V.Y).Size();
	if (S.bGround)
	{
		S.Air = 0.f;
		S.Coyote = 0.10f;
		S.V.Z -= Gravity * Dt;
		const double Speed = S.V.Size();
		const double Stick = S.On == EBellyStuff::Snow ? 9.0 : S.On == EBellyStuff::Wood ? 2.4 : 0.35;
		const double Drag = S.On == EBellyStuff::Snow ? 0.05 : 0.0110;
		S.V *= FMath::Max(0.0, 1.0 - Stick * Dt / FMath::Max(Speed, 0.4) - Speed * Drag * Dt);
		if (Wl > 0.05)
		{
			const FVector2D Way(S.V.X, S.V.Y);
			if (Sp2 > 0.8)
			{
				const double A = FMath::Atan2(Way.Y, Way.X), B = FMath::Atan2(Want.Y, Want.X), D = FMath::FindDeltaAngleRadians(A, B);
				if (FMath::Abs(D) > 2.2) S.V *= 1.0 - FMath::Min(1.0, 7.5 * Wl * Dt / FMath::Max(Sp2, 1.0));       // both flippers in the snow
				else
				{
					// slow bellies turn at once, fast ones have other plans
					const double Rate = FMath::Lerp(3.9, 1.75, Smooth01((Sp2 - 5.0) / 22.0)) * Wl;
					const double T = FMath::Clamp(D * 6.0, -1.0, 1.0) * Rate * Dt;
					const double C = FMath::Cos(T), Q = FMath::Sin(T);
					S.V = FVector(S.V.X * C - S.V.Y * Q, S.V.X * Q + S.V.Y * C, S.V.Z);
				}
			}
			// paddling with the flippers: enough to get going, not enough to get far
			const double Most = S.On == EBellyStuff::Snow ? 3.6 : 7.0, Along = FVector2D::DotProduct(Way, Want);
			if (Along < Most * Wl) { const FVector T = (FVector(Want.X, Want.Y, 0) - S.N * FVector::DotProduct(FVector(Want.X, Want.Y, 0), S.N)); S.V += T * (S.On == EBellyStuff::Snow ? 17.0 : 9.5) * Dt; }
		}
		if (bFlopNow && S.KickWait <= 0.f)
		{
			const FVector2D Dir = Wl > 0.3 ? Want / Wl : Sp2 > 0.5 ? FVector2D(S.V.X, S.V.Y) / Sp2 : FVector2D::ZeroVector;
			if (!Dir.IsZero())
			{
				const double K = KickSpeed * FMath::GetMappedRangeValueClamped(FVector2D(10, 26), FVector2D(1.0, 0.25), Sp2);
				S.V += FVector(Dir.X, Dir.Y, 0) * K;
				S.KickWait = (float)KickEvery;
				Say(EBellyEvent::Kick, (float)K);
			}
		}
	}
	else if (S.Loop > 0.f)
	{
		// upside down in a loop: nothing to steer with, only speed counts
		S.V.Z -= Gravity * Dt;
		S.V *= 1.0 - S.V.Size() * 0.004 * Dt;
	}
	else
	{
		S.Air += (float)Dt;
		const bool bFloat = In.bJump && S.V.Z > 0.0 && S.Rise > 0.f;
		S.Rise = bFloat ? S.Rise - (float)Dt : 0.f;
		S.V.Z -= (bFloat || S.bDive ? Gravity : S.V.Z > 0.0 ? 23.0 : GravityDown * 0.8) * Dt;
		if (Wl > 0.05)
		{
			const double A = S.bDive ? 8.0 : 13.0;
			FVector2D W(S.V.X, S.V.Y);
			const double Was = W.Size(), Cap = FMath::Max(Was, 7.0);
			W += Want * A * Dt;
			if (const double Now = W.Size(); Now > Cap) W *= Cap / Now;
			S.V.X = W.X;
			S.V.Y = W.Y;
		}
		if (bFlopNow && !S.bDive && S.Air > 0.06f)
		{
			// belly first. There is no taking it back
			S.bDive = true;
			S.V.Z = FMath::Min(S.V.Z, -DiveDown);
			S.V.X *= 0.86;
			S.V.Y *= 0.86;
			Say(EBellyEvent::Dive);
		}
	}
	if (S.JumpAsk > 0.f && S.Coyote > 0.f && !S.bDive)
	{
		// away from the slope a little, so that steep ground can be left
		S.V += S.Carry;
		S.V.Z = FMath::Clamp(S.V.Z, 0.0, 5.0) * 0.5 + JumpSpeed;
		if (S.N.Z < 0.97) { S.V.X += S.N.X * 1.4; S.V.Y += S.N.Y * 1.4; }
		if (S.PerfectT > 0.f) Say(EBellyEvent::Perfect, 1.f);
		S.Carry = FVector::ZeroVector;
		S.bGround = false;
		S.Coyote = S.JumpAsk = 0.f;
		S.Rise = 0.45f;
		S.Air = 0.01f;
		Say(EBellyEvent::Hop);
	}
	if (const double Sp = S.V.Size(); Sp > SlideMax) S.V *= SlideMax / Sp;

	// ---- go there
	const FVector Before = S.V;
	const bool bWas = S.bGround;
	S.P += (S.V + (bWas ? S.Carry : FVector::ZeroVector)) * Dt;
	bool bGround = false;
	FVector Ground = FVector::UpVector, Carry = FVector::ZeroVector;
	EBellyStuff On = S.On;
	bool bBoing = false;

	const auto Meet = [&](const FHit& H, EBellyStuff Stuff, const FVector& Moves, float Punch, bool bDeadly, int32 Index)
	{
		const bool bUp = H.N.Z > 0.35;
		S.P += H.N * FMath::Min(H.Depth, 0.6);
		// speeds against what it hits, not against the world
		const FVector Own = S.V + (bWas ? S.Carry : FVector::ZeroVector), Rel = Own - Moves;
		const double Into = -FVector::DotProduct(Rel, H.N);
		if (bDeadly) { S.bDead = true; S.Death = EBellyDeath::Squashed; ++S.Deaths; Say(EBellyEvent::Dead, 1.f, Index); return; }
		if (Punch > 0.f && Into > -2.0)
		{
			FVector Out = H.N;
			Out.Z = FMath::Max(Out.Z, 0.35);
			Out = Out.GetSafeNormal();
			S.V = Own - H.N * FVector::DotProduct(Own, H.N) * 1.0;
			S.V = S.V * 0.45 + Out * Punch;
			S.bGround = false; S.bDive = false; S.Numb = 0.28f; S.Coyote = 0.f; S.Carry = FVector::ZeroVector;
			bBoing = true;
			Say(EBellyEvent::Punch, Punch, Index);
			return;
		}
		if (Into <= 0.0) { if (bUp && Into > -0.6) { bGround = true; Ground = H.N; Carry = Moves; On = Stuff; } return; }
		if (Stuff == EBellyStuff::Jelly && Into > 1.5)
		{
			// higher when you mean it
			const double Out = bUp ? FMath::Clamp(Into * (S.bDive ? 1.02 : 0.86), 9.5, S.bDive ? 19.0 : 15.5) : FMath::Clamp(Into * 0.9, 7.0, 16.0);
			S.V = Own + H.N * (Into + Out);
			S.bGround = false; S.Carry = FVector::ZeroVector; S.Coyote = 0.f; S.Rise = 0.f;
			S.Numb = bUp ? 0.f : 0.15f;
			S.bDive = false;
			bBoing = true;
			Say(EBellyEvent::Boing, (float)Out, Index);
			return;
		}
		if (bUp && S.bDive && Stuff != EBellyStuff::Snow)
		{
			// the belly bounces: this is how a penguin without knees gets up a wall
			const bool bPerfect = S.JumpAsk > 0.f;
			const double Out = FMath::Clamp(Into * 0.60 * (bPerfect ? 1.14 : 1.0), BoingMin, BoingMax);
			S.V = Own + H.N * Into;
			S.V.Z = Out + FMath::Max(0.0, Moves.Z);
			S.bGround = false; S.bDive = false; S.Carry = FVector::ZeroVector; S.Coyote = 0.f; S.JumpAsk = 0.f; S.Rise = 0.f; S.Air = 0.01f;
			bBoing = true;
			Say(EBellyEvent::Boing, (float)Out, Index);
			if (bPerfect) Say(EBellyEvent::Perfect, (float)Out, Index);
			return;
		}
		if (bUp)
		{
			if (!S.bGround && !bGround && Into > 2.5) Say(EBellyEvent::Land, (float)Into, Index);
			S.V = Rel + H.N * Into;
			S.Carry = Carry = Moves;
			if (!bGround || H.N.Z > Ground.Z) Ground = H.N;
			bGround = true;
			On = Stuff;
			S.bDive = false;
			return;
		}
		if (Index == -1 && Into < 6.0) { S.Loop = 0.07f; S.N = H.N; }
		// a wall, or something from above. It gives a little back, and a sound that everybody hears
		const double Back = Into > 3.0 ? 0.38 : 0.0;
		S.V += H.N * Into * (1.0 + Back);
		if (Into > 4.0) { S.Numb = FMath::Max(S.Numb, 0.12f); Say(EBellyEvent::Bonk, (float)Into, Index); }
	};

	for (int32 Round = 0; Round < 2 && !S.bDead && !bBoing; ++Round)
	{
		bool bAny = false;
		for (const FBellyRibbon& B : L.Ribbons)
		{
			FHit H, W;
			bool bWall = false;
			const bool b = TouchRibbon(B, S.P, H, bWall, W);
			if (b) { Meet(H, B.Stuff, FVector::ZeroVector, 0.f, false, -1); bAny = true; }
			if (bWall && !bBoing) { Meet(W, EBellyStuff::Ice, FVector::ZeroVector, 0.f, false, -2); bAny = true; }
			if (bBoing) break;
		}
		for (int32 i = 0; i < L.Parts.Num() && !bBoing && !S.bDead; ++i)
		{
			const FBellyPart& Q = L.Parts[i];
			if (FVector::DistSquared(Q.At, S.P) > FMath::Square(Q.Reach + R) || !Solid(Q, S)) continue;
			FVector At;
			FQuat Rot;
			Pose(Q, S.Clock, At, Rot);
			FHit H;
			if (!TouchPart(Q, At, Rot, S.P, H)) continue;
			bAny = true;
			FVector Moves = FVector::ZeroVector;
			if (!Q.Move.Still() && Q.Stuff != EBellyStuff::Blink)
			{
				// where was this very spot a moment ago?
				FVector A0;
				FQuat R0;
				Pose(Q, S.Clock - Dt, A0, R0);
				Moves = (H.At - (A0 + R0.RotateVector(Rot.UnrotateVector(H.At - At)))) / Dt;
				if (Moves.SizeSquared() > 3600.0) Moves = FVector::ZeroVector;
			}
			if (Q.Slot >= 0 && H.N.Z > 0.35 && S.Clock - S.Touched[Q.Slot] >= CrumbleBack) { S.Touched[Q.Slot] = (float)S.Clock; Say(EBellyEvent::Crack, 1.f, i); }
			const int32 DeathsWas = S.Deaths;
			Meet(H, Q.Stuff, Moves, Q.Punch, Q.bDeadly && (Q.Move.bLeap || H.N.Z < -0.3), i);
			if (S.Deaths != DeathsWas && Q.Move.bLeap) S.Death = EBellyDeath::Eaten;
		}
		if (!bAny) break;
	}
	if (S.bDead) return;

	// stay on the ground where it bends away, unless it is a real edge or we are really fast
	if (!bGround && !bBoing && bWas && S.V.Z < 3.0 && S.Coyote > 0.05f)
	{
		for (const FBellyRibbon& B : L.Ribbons)
		{
			FHit H, W;
			bool bWall = false;
			const FVector Lower = S.P - S.N * 0.10;
			if (TouchRibbon(B, Lower, H, bWall, W) && H.N.Z > 0.5 && H.Depth < 0.2)
			{
				S.P = Lower + H.N * H.Depth;
				S.V -= H.N * FVector::DotProduct(S.V, H.N);
				bGround = true;
				Ground = H.N;
				On = B.Stuff;
				break;
			}
		}
	}
	if (!bGround && S.bGround) { S.V += S.Carry; S.Carry = FVector::ZeroVector; }
	S.bGround = bGround;
	if (bGround) { S.N = Ground; S.On = On; S.Carry = Carry; S.PerfectT = 0.f; }
	else if (S.Loop <= 0.f) S.N = FMath::Lerp(S.N, FVector::UpVector, 0.02).GetSafeNormal();

	// ---- places where something happens
	for (int32 i = 0; i < L.Zones.Num(); ++i)
	{
		const FBellyZone& Z = L.Zones[i];
		const FVector Q = Z.Rot.UnrotateVector(S.P - Z.At);
		if (FMath::Abs(Q.X) > Z.Half.X || FMath::Abs(Q.Y) > Z.Half.Y || FMath::Abs(Q.Z) > Z.Half.Z) continue;
		// a line has to be crossed on it or above it; falling past it from below is only falling
		if ((Z.Kind == EBellyZone::Checkpoint || Z.Kind == EBellyZone::Finish || Z.Kind == EBellyZone::FakeFinish) && Q.Z < -1.0) continue;
		switch (Z.Kind)
		{
		case EBellyZone::Checkpoint:
			if (Z.Index > S.Check) { S.Check = Z.Index; Say(EBellyEvent::Checkpoint, 1.f, i); }
			break;
		case EBellyZone::Finish:
			if (!S.bDone) { S.bDone = true; Say(EBellyEvent::Finish, 1.f, i); }
			break;
		case EBellyZone::FakeFinish:
			if (S.SignLast != i) { S.SignLast = i; Say(EBellyEvent::FakeFinish, 1.f, i); }
			break;
		case EBellyZone::Launch:
			S.V = Z.Push;
			S.Carry = FVector::ZeroVector;
			S.bGround = S.bDive = false;
			S.Coyote = S.Rise = 0.f;
			S.Air = 0.01f;
			S.Numb = 0.2f;
			S.P += Z.Push.GetSafeNormal() * 0.1;
			if (S.KickWait < 1.f) Say(EBellyEvent::Launch, (float)Z.Push.Size(), i);
			S.KickWait = FMath::Max(S.KickWait, 1.f);
			break;
		case EBellyZone::Wind:
			S.V += Z.Push * Gust(Z, S.Clock) * (S.bGround ? 0.55 : 1.0) * Dt;
			break;
		case EBellyZone::Boost:
		{
			const FVector D = Z.Push.GetSafeNormal();
			const double Now = FVector::DotProduct(S.V, D), Goal = Z.Push.Size();
			if (Now < Goal) { S.V += D * FMath::Min(Goal - Now, 85.0 * Dt); if (S.SignLast != i) { S.SignLast = i; Say(EBellyEvent::Boost, (float)Goal, i); } }
			break;
		}
		case EBellyZone::Fish:
			if (!(S.FishGot & (1u << Z.Index))) { S.FishGot |= 1u << Z.Index; Say(EBellyEvent::Fish, 1.f, i); }
			break;
		case EBellyZone::Sign:
			if (S.SignLast != i) { S.SignLast = i; Say(EBellyEvent::Sign, 1.f, i); }
			break;
		}
	}

	S.Way = Along(L, S.P, S.WayI);
	// falling past it does not count as having been there
	if (S.P.Z > OnWay(L, S.Way).Z - 1.5) S.Best = FMath::Max(S.Best, S.Way);
	if (S.bDone) return;

	// ---- the sea is patient
	double Low = 1e9;
	for (int32 i = FMath::Max(0, S.WayI - 6); i <= FMath::Min(L.Way.Num() - 1, S.WayI + 12); ++i) Low = FMath::Min(Low, L.Way[i].Z);
	const bool bSea = S.P.Z < 0.0;
	if (bSea || S.P.Z < Low - 13.0)
	{
		S.bDead = true;
		S.Death = bSea ? EBellyDeath::Sea : EBellyDeath::Fell;
		++S.Deaths;
		Say(EBellyEvent::Dead, 1.f);
	}
	if (S.P.ContainsNaN() || S.V.ContainsNaN()) { S.P = L.Start; S.V = FVector::ZeroVector; S.bDead = true; }
}

bool BellySim::Below(const FBellyLevel& L, const FBellyState& S, const FVector& From, double Most, FVector& Hit, FVector& Normal)
{
	// a small ball that sinks: rough, but it knows exactly the same world as the penguin
	bool bWall;
	for (double D = 0.0; D < Most; D += 0.30)
	{
		const FVector P = From - FVector(0, 0, D);
		for (const FBellyRibbon& B : L.Ribbons)
		{
			FHit H, W;
			bWall = false;
			if (TouchRibbon(B, P, H, bWall, W) && H.N.Z > 0.3) { Hit = H.At; Normal = H.N; return true; }
		}
		for (const FBellyPart& Q : L.Parts)
		{
			if (FVector::DistSquared(Q.At, P) > FMath::Square(Q.Reach + R) || !Solid(Q, S)) continue;
			FVector At;
			FQuat Rot;
			Pose(Q, S.Clock, At, Rot);
			FHit H;
			if (TouchPart(Q, At, Rot, P, H) && H.N.Z > 0.3) { Hit = H.At; Normal = H.N; return true; }
		}
	}
	return false;
}
