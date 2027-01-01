#include "Belly/BellyMesh.h"

#include "Async/ParallelFor.h"
#include "Belly/BellyDriver.h"
#include "Misc/FileHelper.h"
#include "ProceduralMeshComponent.h"
#include "View/TipAssets.h"

namespace
{
	using FMore = FBellyGeo::FMore;

	double Dice(int32 Seed, int32 i) { const double S = FMath::Sin(Seed * 78.233 + i * 12.9898) * 43758.5453; return S - FMath::FloorToDouble(S); }
	/** Up and down without a corner, 0..1 */
	double Wavy(double X, int32 Seed) { return 0.5 + 0.25 * (FMath::Sin(X * 0.31 + Seed * 1.7) + FMath::Sin(X * 0.117 + Seed * 4.1)); }
	FVector Level(const FVector& V) { return FVector(V.X, V.Y, 0.0).GetSafeNormal(1e-9, FVector::ForwardVector); }
	FQuat Facing(const FVector& X, const FVector& Z) { return FRotationMatrix::MakeFromXZ(X, Z).ToQuat(); }

	struct FSigns { TMap<FString, FBellySign> All; TArray<FBellySign> Ads, Local[6]; };
	const FSigns& Signs()
	{
		static const FSigns S = []
		{
			FSigns O;
			TArray<FString> Lines;
			FFileHelper::LoadFileToStringArray(Lines, *TipAssets::File(TEXT("Data/signs.txt")));
			for (const FString& Q : Lines)
			{
				TArray<FString> W;
				Q.ParseIntoArray(W, TEXT("|"));
				if (W.Num() < 5) continue;
				const FBellySign X{ FCString::Atoi(*W[0]), FCString::Atoi(*W[1]), FCString::Atoi(*W[2]), FCString::Atoi(*W[3]) };
				O.All.Add(W[4], X);
				if (W[4].StartsWith(TEXT("ad:"))) O.Ads.Add(X);
				// those that hang only in one kind of place: local:<world>:<number>
				if (W[4].StartsWith(TEXT("local:"))) O.Local[FMath::Clamp(FCString::Atoi(*W[4].Mid(6)), 0, 5)].Add(X);
			}
			if (!O.Ads.Num()) O.Ads.Add(FBellySign());
			return O;
		}();
		return S;
	}

	const FBellySign& SignOf(const TCHAR* Key) { static const FBellySign None; const FBellySign* S = BellySigns::Find(Key); return S ? *S : None; }
}

const FBellySign* BellySigns::Find(const FString& Key) { return Signs().All.Find(Key); }
const FBellySign* BellySigns::Banner(int32 i)
{
	static const int32 Many = [] { int32 n = 0; while (Find(FString::Printf(TEXT("fan:%d"), n))) ++n; return n; }();
	return Many ? Find(FString::Printf(TEXT("fan:%d"), (i % Many + Many) % Many)) : nullptr;
}
int32 BellySigns::Ads() { return Signs().Ads.Num(); }
const FBellySign& BellySigns::Ad(int32 i, EBellyWorld Where)
{
	const TArray<FBellySign>& A = Signs().Ads, & B = Signs().Local[(int32)Where];
	// every second one is about the place
	if (B.Num() && (i & 1)) return B[(i >> 1) % B.Num()];
	return A[(i % A.Num() + A.Num()) % A.Num()];
}

// ------------------------------------------------------------------------------------------------ simple things

int32 FBellyGeo::Add(const FVector& P, const FVector& Normal, EBellyLook Look, const FMore& More)
{
	V.Add(P * 100.0);
	N.Add(Normal);
	U0.Add(More.A);
	U1.Add(More.B);
	U2.Add(More.D);
	U3.Add(More.E);
	return C.Add(FLinearColor((float)Look * 8.f / 255.f, More.Top, More.Edge, More.Alpha));
}

void FBellyGeo::Tri(int32 A, int32 B, int32 D)
{
	// the engine wants them this way round
	const FVector F = FVector::CrossProduct(V[B] - V[D], V[A] - V[D]);
	if (FVector::DotProduct(F, N[A] + N[B] + N[D]) >= 0.0) I.Append({ A, B, D });
	else I.Append({ A, D, B });
}

void FBellyGeo::Facet(const FVector& A, const FVector& B, const FVector& D, const FVector& Inside, EBellyLook Look, float Ta, float Tb, float Td)
{
	FVector F = FVector::CrossProduct(B - A, D - A).GetSafeNormal();
	if (F.IsNearlyZero()) return;
	if (FVector::DotProduct(F, (A + B + D) / 3.0 - Inside) < 0.0) F = -F;
	FMore M;
	M.Top = Ta;
	const int32 a = Add(A, F, Look, M);
	M.Top = Tb;
	const int32 b = Add(B, F, Look, M);
	M.Top = Td;
	Tri(a, b, Add(D, F, Look, M));
}

void FBellyGeo::Box(const FVector& At, const FQuat& Rot, const FVector& H, EBellyLook Look, const FLinearColor& Colour, float Number)
{
	static const double F[6][4][3] = { { { 1,-1,-1 },{ 1,1,-1 },{ 1,1,1 },{ 1,-1,1 } }, { { -1,-1,-1 },{ -1,1,-1 },{ -1,1,1 },{ -1,-1,1 } }, { { -1,1,-1 },{ 1,1,-1 },{ 1,1,1 },{ -1,1,1 } },
		{ { -1,-1,-1 },{ 1,-1,-1 },{ 1,-1,1 },{ -1,-1,1 } }, { { -1,-1,1 },{ 1,-1,1 },{ 1,1,1 },{ -1,1,1 } }, { { -1,-1,-1 },{ 1,-1,-1 },{ 1,1,-1 },{ -1,1,-1 } } };
	const auto Q = [&](const double (&K)[3]) { return At + Rot.RotateVector(FVector(K[0] * H.X, K[1] * H.Y, K[2] * H.Z)); };
	FMore M;
	M.B = FVector2D(Colour.R, Colour.G);
	M.D = FVector2D(Colour.B, 0);
	M.E = FVector2D(Number, 0);
	for (int32 f = 0; f < 6; ++f)
	{
		const FVector A = Q(F[f][0]), B = Q(F[f][1]), D = Q(F[f][2]), E = Q(F[f][3]), Out = ((A + D) * 0.5 - At).GetSafeNormal();
		const double W = FVector::Dist(A, B), T = FVector::Dist(B, D);
		M.A = FVector2D(0, 0);
		const int32 a = Add(A, Out, Look, M);
		M.A = FVector2D(W, 0);
		const int32 b = Add(B, Out, Look, M);
		M.A = FVector2D(W, T);
		const int32 d = Add(D, Out, Look, M);
		M.A = FVector2D(0, T);
		Quad(a, b, d, Add(E, Out, Look, M));
	}
}

void FBellyGeo::Sign(const FVector& Middle, const FVector& Right, const FVector& Up, double Wide, double High, const FBellySign& S, float Glow)
{
	const FVector Out = FVector::CrossProduct(Up, Right).GetSafeNormal(), X = Right * (Wide * 0.5), Y = Up * (High * 0.5);
	FMore M;
	M.B = FVector2D(S.X, S.Y);
	M.D = FVector2D(S.W, S.H);
	M.E = FVector2D(Glow, 0);
	M.A = FVector2D(0, 0);
	const int32 a = Add(Middle - X + Y, Out, EBellyLook::Board, M);
	M.A = FVector2D(1, 0);
	const int32 b = Add(Middle + X + Y, Out, EBellyLook::Board, M);
	M.A = FVector2D(1, 1);
	const int32 d = Add(Middle + X - Y, Out, EBellyLook::Board, M);
	M.A = FVector2D(0, 1);
	Quad(a, b, d, Add(Middle - X - Y, Out, EBellyLook::Board, M));
}

void FBellyGeo::Panel(const FVector& Middle, const FVector& Right, const FVector& Up, double Wide, double High, const FBellySign& S, float Glow, bool bBoth)
{
	const FVector Out = FVector::CrossProduct(Up, Right).GetSafeNormal();
	Sign(Middle, Right, Up, Wide, High, S, Glow);
	const double Thick = bBoth ? 0.10 : 0.06;
	Box(Middle - Out * (Thick + 0.01), Facing(Out, Up), FVector(Thick, Wide * 0.5 + 0.07, High * 0.5 + 0.07), EBellyLook::Paint, FLinearColor(0.05f, 0.09f, 0.16f));
	if (bBoth) Sign(Middle - Out * (Thick * 2.0 + 0.02), -Right, Up, Wide, High, S, Glow);
}

void FBellyGeo::Sheet(const FBellyLevel& L, const FVector& At, const FQuat& Rot, double HalfX, double HalfY, EBellyLook Look, const FBellySign* S, float Number)
{
	const int32 Nx = FMath::Max(2, FMath::CeilToInt32(HalfX * 2.0)), Ny = FMath::Max(4, FMath::CeilToInt32(HalfY * 1.6));
	const FVector Up = Rot.GetUpVector();
	const int32 First = V.Num();
	FMore M;
	if (S) { M.B = FVector2D(S->X, S->Y); M.D = FVector2D(S->W, S->H); }
	else M.E = FVector2D(Number, HalfX * 2.0);
	for (int32 x = 0; x <= Nx; ++x) for (int32 y = 0; y <= Ny; ++y)
	{
		const double X = HalfX * (2.0 * x / Nx - 1.0), Y = 2.0 * y / Ny - 1.0;
		const FVector P = At + Rot.RotateVector(FVector(X, Y * HalfY, 1.2));
		FVector Hit = P - Up * 1.2, Nm = Up;
		BellySim::Below(L, P, 4.0, Hit, Nm);
		M.A = S ? FVector2D(Y * 0.5 + 0.5, 0.5 - X / HalfX * 0.5) : FVector2D(X + HalfX, Y);
		Add(Hit + Nm * 0.035, Nm, Look, M);
	}
	for (int32 x = 0; x < Nx; ++x) for (int32 y = 0; y < Ny; ++y) { const int32 A = First + x * (Ny + 1) + y; Quad(A, A + 1, A + Ny + 2, A + Ny + 1); }
}

void FBellyGeo::Tin(double Radius, double High)
{
	constexpr int32 K = 28;
	const FBellySign& S = SignOf(TEXT("beans"));
	// from top to bottom: lid, rim, paper, rim. Radius, height, what it is
	struct FBand { double R0, Z0, R1, Z1; EBellyLook Look; };
	const FBand Bands[] = { { 0.0, 0.455, 0.90, 0.455, EBellyLook::Metal }, { 0.90, 0.455, 0.95, 0.50, EBellyLook::Metal }, { 0.95, 0.50, 1.03, 0.50, EBellyLook::Metal }, { 1.03, 0.50, 1.03, 0.465, EBellyLook::Metal }, { 1.03, 0.465, 1.0, 0.44, EBellyLook::Metal },
		{ 1.0, 0.44, 1.0, -0.44, EBellyLook::Board }, { 1.0, -0.44, 1.03, -0.465, EBellyLook::Metal }, { 1.03, -0.465, 1.03, -0.50, EBellyLook::Metal }, { 1.03, -0.50, 0.0, -0.50, EBellyLook::Metal } };
	for (const FBand& B : Bands) for (int32 k = 0; k < K; ++k)
	{
		int32 Id[4];
		for (int32 c = 0; c < 4; ++c)
		{
			const bool bNext = c == 1 || c == 2, bLow = c > 1;
			const double A = UE_DOUBLE_TWO_PI * (k + (bNext ? 1 : 0)) / K, R = bLow ? B.R1 : B.R0, Z = bLow ? B.Z1 : B.Z0;
			const FVector D(FMath::Cos(A), FMath::Sin(A), 0.0), Slope(B.Z0 - B.Z1, 0, B.R1 - B.R0);
			const FVector Nm = (D * (Slope.X * High) + FVector(0, 0, Slope.Z * Radius)).GetSafeNormal(1e-9, FVector::UpVector);
			FMore M;
			// the paper goes round twice, so that some of it always faces you
			const double U = (double)(k % (K / 2) + (bNext ? 1 : 0)) / (K / 2);
			M.A = FVector2D(1.0 - U, bLow ? 1.0 : 0.0);
			M.B = FVector2D(S.X, S.Y);
			M.D = FVector2D(S.W, S.H);
			Id[c] = Add(D * (R * Radius) + FVector(0, 0, Z * High), Nm, B.Look, M);
		}
		Quad(Id[0], Id[1], Id[2], Id[3]);
	}
}

void FBellyGeo::Ring(double Radius, double Thick, EBellyLook Look, const FLinearColor& Colour, int32 Parts)
{
	constexpr int32 K = 6;
	const int32 First = V.Num();
	FMore M;
	M.B = FVector2D(Colour.R, Colour.G);
	M.D = FVector2D(Colour.B, 0);
	for (int32 i = 0; i <= Parts; ++i) for (int32 k = 0; k <= K; ++k)
	{
		const double A = UE_DOUBLE_TWO_PI * i / Parts, B = UE_DOUBLE_TWO_PI * k / K;
		const FVector D(0, FMath::Cos(A), FMath::Sin(A)), Nm = D * FMath::Cos(B) + FVector(FMath::Sin(B), 0, 0);
		Add(D * Radius + Nm * Thick, Nm, Look, M);
	}
	for (int32 i = 0; i < Parts; ++i) for (int32 k = 0; k < K; ++k) { const int32 A = First + i * (K + 1) + k; Quad(A, A + 1, A + K + 2, A + K + 1); }
}

void FBellyGeo::Disc(double R0, double R1, EBellyLook Look)
{
	constexpr int32 M = 40;
	const int32 First = V.Num();
	for (int32 i = 0; i <= M; ++i)
	{
		const double A = UE_DOUBLE_TWO_PI * i / M;
		const FVector D(FMath::Cos(A), FMath::Sin(A), 0);
		Add(D * R0, FVector::UpVector, Look);
		Add(D * R1, FVector::UpVector, Look);
	}
	for (int32 i = 0; i < M; ++i) { const int32 A = First + i * 2; Quad(A, A + 1, A + 3, A + 2); }
}

void FBellyGeo::Berg(double Radius, double High, int32 Seed)
{
	constexpr int32 Rings = 9, Around = 26;
	const double Px = (Dice(Seed, 1) - 0.5) * 0.7, Py = (Dice(Seed, 2) - 0.5) * 0.7, Qx = (Dice(Seed, 3) - 0.5) * 1.2, Qy = (Dice(Seed, 4) - 0.5) * 1.2;
	const auto At = [&](int32 r, int32 a) -> FVector
	{
		a = (a + Around) % Around;
		const double T = (double)r / Rings, Ang = UE_DOUBLE_TWO_PI * (a + 0.5 * (r % 2)) / Around;
		const double Rough = 1.0 + 0.30 * (Dice(Seed + 7, a / 2) - 0.5) + 0.16 * (Dice(Seed + 8 + r, a) - 0.5);
		const double X = FMath::Cos(Ang) * T * Rough, Y = FMath::Sin(Ang) * T * Rough;
		// two peaks and a lot of broken shoulders
		const double D0 = FMath::Sqrt(FMath::Square(X - Px) + FMath::Square(Y - Py)), D1 = FMath::Sqrt(FMath::Square(X - Qx) + FMath::Square(Y - Qy));
		double H = FMath::Max(1.0 - D0 * 1.25, 0.62 - D1 * 1.1);
		H = FMath::Max(H, 0.10 + 0.10 * Dice(Seed + 20, a / 3));
		H *= 0.86 + 0.28 * Dice(Seed + 30 + r, a);
		if (r == Rings) H = -0.12;
		return FVector(X * Radius, Y * Radius, H * High);
	};
	const FVector In(0, 0, -High);
	const auto T = [&](const FVector& P) { return (float)FMath::Clamp(P.Z / High, 0.0, 1.0); };
	for (int32 r = 0; r < Rings; ++r) for (int32 a = 0; a < Around; ++a)
	{
		const FVector A = At(r, a), B = At(r, a + 1), D = At(r + 1, a), E = At(r + 1, a + 1);
		if (r % 2) { Facet(A, D, E, In, EBellyLook::Berg, T(A), T(D), T(E)); if (r) Facet(A, E, B, In, EBellyLook::Berg, T(A), T(E), T(B)); }
		else { Facet(A, D, B, In, EBellyLook::Berg, T(A), T(D), T(B)); Facet(B, D, E, In, EBellyLook::Berg, T(B), T(D), T(E)); }
	}
}

void FBellyGeo::Move(const FQuat& Rot, const FVector& At)
{
	for (FVector& P : V) P = Rot.RotateVector(P) + At * 100.0;
	for (FVector& P : N) P = Rot.RotateVector(P);
}

void FBellyGeo::Append(const FBellyGeo& G)
{
	const int32 First = V.Num();
	V.Append(G.V);
	N.Append(G.N);
	U0.Append(G.U0);
	U1.Append(G.U1);
	U2.Append(G.U2);
	U3.Append(G.U3);
	C.Append(G.C);
	I.Reserve(I.Num() + G.I.Num());
	for (const int32 k : G.I) I.Add(First + k);
}
void FBellyGeo::Show(UProceduralMeshComponent* To, int32 Section) const
{
	To->CreateMeshSection_LinearColor(Section, V, I, N, U0, U1, U2, U3, C, TArray<FProcMeshTangent>(), false, false);
}

// ------------------------------------------------------------------------------------------------ the track

namespace
{
	/** What is beside the track at one of its points, on one side */
	struct FEdge
	{
		FVector E = FVector::ZeroVector;       // where the ice ends
		double Rail = 0.0;
		FVector Board[4];                      // the barrier: foot, top, top at the back, back
		FVector Snow[5];                       // from behind it down into the country
	};

	struct FRoad
	{
		const FBellyLevel& L;
		const FBellyRibbon& B;
		int32 r, N;
		TArray<double> Curve;                  // 1/m, to the right

		int32 Id(int32 i) const { return B.bLoop ? (i % N + N) % N : FMath::Clamp(i, 0, N - 1); }
		bool Gap(int32 i) const { return !B.bLoop && (i < 0 || i >= N - 1) ? true : B.Points[Id(i)].bGap; }
		/** Something passes below, or nothing at all */
		bool Bridge(int32 i) const { const FBellyRibbon::FPoint& A = B.Points[Id(i)]; return A.bFree || (A.bDeck && B.Points[Id(i + 1)].bDeck); }
		bool Free(int32 i) const { return B.Points[Id(i)].bFree; }
		/** Nobody ever sees a bank of snow here */
		bool Bare(int32 i) const { return Bridge(i - 2) && Bridge(i - 1) && Bridge(i) && Bridge(i + 1); }

		FRoad(const FBellyLevel& InL, int32 InR) : L(InL), B(InL.Ribbons[InR]), r(InR), N(InL.Ribbons[InR].Points.Num())
		{
			Curve.SetNum(N);
			ParallelFor(N, [&](int32 i)
			{
				Curve[i] = FMath::FindDeltaAngleRadians(B.Points[Id(i - 2)].Head(), B.Points[Id(i + 2)].Head()) / 8.0;
			}, N < 200);
		}

		FVector Surface(int32 i, double U) const { const FBellyRibbon::FPoint& Q = B.Points[Id(i)]; return Q.P + Q.R * (Q.Half * U) + Q.U * (Q.Bowl * U * U); }

		/** s: 0 left, 1 right */
		FEdge Edge(int32 i, int32 s) const
		{
			const int32 k = Id(i);
			const FBellyRibbon::FPoint& Q = B.Points[k];
			const double Sg = s ? 1.0 : -1.0, H = s ? Q.RailR : Q.RailL, Full = FMath::Clamp(H / 0.8, 0.0, 1.0);
			const FVector Out = Q.R * Sg, Flat = Level(Out);
			FEdge X;
			X.E = Q.P + Out * Q.Half + Q.U * Q.Bowl;
			X.Rail = H;
			X.Board[0] = X.E - Q.U * 0.06;
			X.Board[1] = X.E + Out * 0.10 + Q.U * H;
			X.Board[2] = X.E + Out * 0.34 + Q.U * H;
			X.Board[3] = X.E + Out * 0.38 + Q.U * (H * 0.45);
			if (Bare(i)) { for (FVector& P : X.Snow) P = X.Board[3]; return X; }
			// ---- how much room there is: less inside a bend, and less if another piece of track is near
			double Room = 11.0;
			if (Curve[k] * Sg > 0.0) Room = FMath::Min(Room, FMath::Max(0.8, (1.0 / FMath::Max(Curve[k] * Sg, 1e-4) - Q.Half) * 0.7));
			for (double D = 1.0; D < Room; D += 1.0)
			{
				bool bStop = false;
				BellySim::Cover(L, X.E + Flat * D, 1.3, r, k, [&](double Z) { bStop |= FMath::Abs(Z - X.E.Z) > 0.45; });
				if (bStop) { Room = FMath::Max(0.5, D - 0.6); break; }
			}
			const double F = Room / 11.0, W0 = Wavy(k, s + r * 2), W1 = Wavy(k * 1.7, s + 5 + r * 2);
			static const double Far[5] = { 0.42, 1.9, 3.9, 6.6, 11.0 };
			for (int32 j = 0; j < 5; ++j)
			{
				const FVector P = X.E + Flat * (j ? Far[j] * F : FMath::Min(Far[0], Room * 0.5));
				const double Ground = L.Land.At(P.X, P.Y) - X.E.Z;
				double Z = 0.0;
				switch (j)
				{
				case 0: Z = H * 0.45 - 0.02 * (1.0 - Full); break;
				case 1: Z = Full * (0.42 + 0.34 * W0) - 0.12 * (1.0 - Full); break;
				case 2: Z = -0.55 + 0.45 * W1 * Full; break;
				case 3: Z = FMath::Min(-2.1 + 0.5 * W0, Ground * 0.55); break;
				default: Z = FMath::Min(-3.6, Ground - 2.6); break;
				}
				Z += X.E.Z;
				// where a way leaves the lap both lie side by side: no snow on either
				BellySim::Cover(L, P, 0.7, r, k, [&](double Other) { if (Other > X.E.Z - 1.6 && Other < X.E.Z + 1.6) Z = FMath::Min(Z, Other - 0.35); });
				X.Snow[j] = FVector(P.X, P.Y, Z);
			}
			return X;
		}
	};

	/** The end of the ice at a hole: a wall down to the bottom. Dir: 1 the hole is ahead, -1 behind */
	void Curtain(FBellyGeo& G, const FRoad& Q, int32 i, double Dir)
	{
		TArray<FVector> Line;
		const FEdge A = Q.Edge(i, 0), B = Q.Edge(i, 1);
		for (int32 k = 4; k > 0; --k) Line.Add(A.Snow[k]);
		for (int32 k = 0; k <= 8; ++k) Line.Add(Q.Surface(i, k / 4.0 - 1.0));
		for (int32 k = 1; k < 5; ++k) Line.Add(B.Snow[k]);
		const FVector F = Level(Q.B.Points[Q.Id(i)].F) * Dir;
		constexpr int32 Rows = 6;
		static const double Share[Rows] = { 0.0, 0.06, 0.22, 0.45, 0.72, 1.0 };
		const auto At = [&](int32 c, int32 k)
		{
			const FVector& P = Line[c];
			const double Deep = FMath::Clamp(P.Z - Q.L.Land.At(P.X + F.X, P.Y + F.Y) + 3.0, 2.0, 60.0);
			return P - FVector(0, 0, Deep * Share[k]) + F * (k ? 0.75 * (Dice(i * 7 + c, k) - 0.30) : 0.0);
		};
		for (int32 c = 0; c + 1 < Line.Num(); ++c) for (int32 k = 0; k + 1 < Rows; ++k)
		{
			const FVector P0 = At(c, k), P1 = At(c + 1, k), P2 = At(c + 1, k + 1), P3 = At(c, k + 1), In = (P0 + P2) * 0.5 - F * 6.0;
			const float T0 = 1.f - (float)Share[k], T1 = 1.f - (float)Share[k + 1];
			const EBellyWorld W = Q.L.World;
			const bool bRock = k > 1 && (W == EBellyWorld::Fire || W == EBellyWorld::Deep || W == EBellyWorld::Moon);
			const int32 First = G.V.Num();
			G.Facet(P0, P1, P2, In, bRock ? EBellyLook::Rock : EBellyLook::Cliff, T0, T0, T1);
			G.Facet(P0, P2, P3, In, bRock ? EBellyLook::Rock : EBellyLook::Cliff, T0, T1, T1);
			if (bRock) for (int32 v = First; v < G.V.Num(); ++v) { const FLinearColor S = BellyMesh::Stone(W); G.U1[v] = FVector2D(S.R, S.G); G.U2[v] = FVector2D(S.B, 0.0); G.U3[v] = FVector2D(0.6, 0.0); }
		}
	}

	/** The end of a road that hangs: ice, broken off */
	void Cap(FBellyGeo& G, const FRoad& Q, int32 i, double Dir)
	{
		const FBellyRibbon::FPoint& P = Q.B.Points[Q.Id(i)];
		const FVector F = P.F * Dir;
		const auto Low = [&](double U) { const double A = FMath::Abs(U); return P.P + P.R * ((P.Half + 0.4) * U) + P.U * (A * (P.Bowl - 1.15) - (1.0 - A) * 1.29); };
		constexpr int32 K = 10;
		for (int32 k = 0; k < K; ++k)
		{
			const double U0 = 2.0 * k / K - 1.0, U1 = 2.0 * (k + 1) / K - 1.0;
			const FVector A = Q.Surface(i, U0), B = Q.Surface(i, U1), D = Low(U1) + F * (0.5 * Dice(i, k + 1)), E = Low(U0) + F * (0.5 * Dice(i, k)), In = (A + D) * 0.5 - F * 5.0;
			G.Facet(A, B, D, In, EBellyLook::Cliff, 1.f, 1.f, 0.4f);
			G.Facet(A, D, E, In, EBellyLook::Cliff, 1.f, 0.4f, 0.4f);
		}
	}

	/** Ice that dripped, and stayed. Down: where to, with its length */
	void Icicle(FBellyGeo& G, const FVector& At, const FVector& Down, double Radius, int32 Seed)
	{
		const FVector D = Down.GetSafeNormal(), X = FVector::CrossProduct(D, FMath::Abs(D.X) < 0.8 ? FVector::ForwardVector : FVector::RightVector).GetSafeNormal(), Y = FVector::CrossProduct(D, X), Tip = At + Down + X * (0.12 * Radius * (Dice(Seed, 9) - 0.5));
		constexpr int32 Sides = 5;
		for (int32 k = 0; k < Sides; ++k)
		{
			const double A = UE_DOUBLE_TWO_PI * k / Sides + Seed, B = UE_DOUBLE_TWO_PI * (k + 1) / Sides + Seed;
			const FVector P0 = At + (X * FMath::Cos(A) + Y * FMath::Sin(A)) * Radius, P1 = At + (X * FMath::Cos(B) + Y * FMath::Sin(B)) * Radius, M0 = FMath::Lerp(P0, Tip, 0.45) - (P0 - At) * 0.16, M1 = FMath::Lerp(P1, Tip, 0.45) - (P1 - At) * 0.16;
			G.Facet(P0, P1, M1, At, EBellyLook::Cliff, 0.5f, 0.5f, 0.75f);
			G.Facet(P0, M1, M0, At, EBellyLook::Cliff, 0.5f, 0.75f, 0.75f);
			G.Facet(M0, M1, Tip, At, EBellyLook::Cliff, 0.75f, 0.75f, 1.f);
		}
	}

	void Bar(FBellyGeo& G, const FVector& A, const FVector& B, double Thick, EBellyLook Look, const FLinearColor& C)
	{
		const FVector D = (B - A).GetSafeNormal();
		G.Box((A + B) * 0.5, Facing(D, FMath::Abs(D.Z) > 0.9 ? FVector::ForwardVector : FVector::UpVector), FVector(FVector::Dist(A, B) * 0.5, Thick, Thick), Look, C);
	}

	/** What is written on the barrier. p counts pieces of four points */
	const FBellySign& BoardOf(const FRoad& Q, int32 i, int32 s)
	{
		static const FBellySign& Right = SignOf(TEXT("chevron:right"));
		static const FBellySign& Left = SignOf(TEXT("chevron:left"));
		static const FBellySign& Hazard = SignOf(TEXT("hazard"));
		static const FBellySign* const Plain[] = { &SignOf(TEXT("plain:0")), &SignOf(TEXT("plain:1")), &SignOf(TEXT("plain:2")), &SignOf(TEXT("plain:3")) };
		if (Q.r) return Hazard;
		const int32 p = i / 4;
		const double K = Q.Curve[Q.Id(p * 4 + 2)];
		if (FMath::Abs(K) > 0.0165 && (K > 0.0) == (s == 0)) return K > 0.0 ? Right : Left;
		const int32 Block = p / 5, Seed = Q.L.Number * 131 + s * 17;
		const double D = Dice(Seed, Block);
		if (D < 0.34) return *Plain[(int32)(Dice(Seed + 3, Block) * 3.999)];
		if (D < 0.62) return BellySigns::Ad((int32)(Dice(Seed + 5, Block) * 997.0), Q.L.World);
		return BellySigns::Ad((int32)(Dice(Seed + 7, p) * 997.0), Q.L.World);
	}

	void Chunk(const FRoad& Q, const FBellyLine& Line, int32 First, int32 Count, FBellyGeo& G)
	{
		constexpr int32 K = 12;
		const FBellyRibbon& B = Q.B;
		const double Ds = Q.r ? 2.0 : Q.L.Lap / Q.N;
		const TArray<FBellyLine::FAt>& Way = Line.On[Q.r];
		// ---- the ice
		TArray<int32> Row;
		for (int32 j = 0; j <= Count; ++j)
		{
			const int32 i = First + j, k0 = Q.Id(i);
			Row.Add(G.V.Num());
			const FBellyRibbon::FPoint& P = B.Points[k0];
			FMore M;
			// more than 200: up is not up here, and the picture of the ice has to go with the road instead of lying in the world
			// and 1000, 3000: its edges shine; what is more than that is the share of the lap
			const double Shines = P.bFree && P.RailL <= 0.05f && P.RailR <= 0.05f ? (P.bTurned ? 3000.0 : 1000.0) + 999.0 * FMath::Frac(P.Way / Q.L.Lap) : 0.0;
			const double Start = Shines > 0.0 ? Shines : P.bTurned ? 200.0 : Q.r ? 120.0 : FMath::Clamp(First == 0 ? i * Ds : First + Count >= Q.N ? (i - Q.N) * Ds : 120.0, -120.0, 120.0);
			const FBellyLine::FAt& W = Way[Q.r ? FMath::Min(k0 + FBellyLine::Before, Way.Num() - 1) : k0];
			M.B = FVector2D(P.Half, W.Side);
			M.D = FVector2D(W.Speed, Start);
			M.E = FVector2D(Q.Curve[k0] * 100.0, P.Kerb);
			M.Top = Q.r ? 0.f : 1.f;
			for (int32 k = 0; k <= K; ++k)
			{
				const double U = 2.0 * k / K - 1.0, Slope = 2.0 * P.Bowl * U / FMath::Max(P.Half, 0.1f);
				// a pattern that repeats after 96 metres goes on from one piece to the next
				M.A = FVector2D(U * P.Half, 2.0 * j + (2 * First) % 96);
				M.Edge = (float)FMath::Abs(U) * (U < 0.0 ? P.RailL : P.RailR);
				G.Add(Q.Surface(i, U), (P.U - P.R * Slope).GetSafeNormal(), EBellyLook::Track, M);
			}
		}
		for (int32 j = 0; j < Count; ++j)
		{
			if (Q.Gap(First + j)) continue;
			for (int32 k = 0; k < K; ++k) G.Quad(Row[j] + k, Row[j] + k + 1, Row[j + 1] + k + 1, Row[j + 1] + k);
		}
		// ---- both sides of it
		for (int32 s = 0; s < 2; ++s)
		{
			TArray<FEdge> E;
			for (int32 j = -1; j <= Count + 1; ++j) E.Add(Q.Edge(First + j, s));
			const double Sg = s ? 1.0 : -1.0;
			TArray<int32> Bank;
			for (int32 j = 0; j <= Count; ++j)
			{
				const FEdge &X = E[j + 1], &Was = E[j], &Then = E[j + 2];
				Bank.Add(G.V.Num());
				for (int32 k = 0; k < 5; ++k)
				{
					const FVector Across = X.Snow[FMath::Min(4, k + 1)] - X.Snow[FMath::Max(0, k - 1)], Along = Then.Snow[k] - Was.Snow[k];
					FVector Nm = FVector::CrossProduct(Along, Across).GetSafeNormal(1e-9, FVector::UpVector);
					if (Nm.Z < 0.0) Nm = -Nm;
					FMore M;
					M.Top = k == 0 ? 0.55f : 1.f;
					// where it is no country of snow: what bellies have thrown there gets less with every metre
					static const double Thrown[5] = { 1.0, 0.95, 0.66, 0.30, 0.0 };
					M.E.X = Thrown[k];
					G.Add(X.Snow[k], Nm, EBellyLook::Snow, M);
				}
			}
			for (int32 j = 0; j < Count; ++j)
			{
				const int32 i = First + j;
				if (Q.Gap(i)) continue;
				const FEdge &X = E[j + 1], &Y = E[j + 2];
				const FBellyRibbon::FPoint &Pi = B.Points[Q.Id(i)], &Pn = B.Points[Q.Id(i + 1)];
				const FVector In = -(Pi.R * Sg), Up = Pi.U;
				const auto Four = [&](const FVector& a, const FVector& b, const FVector& d, const FVector& e, const FVector& Nm, EBellyLook Look, const FMore& M) { const int32 k = G.Add(a, Nm, Look, M); G.Add(b, Nm, Look, M); G.Add(d, Nm, Look, M); G.Add(e, Nm, Look, M); G.Quad(k, k + 1, k + 2, k + 3); };
				if (X.Rail > 0.05 || Y.Rail > 0.05)
				{
					// text runs from left to right for whoever stands on the track and looks at it
					const FBellySign& Text = BoardOf(Q, i, s);
					const double U0 = (i % 4) / 4.0, U1 = U0 + 0.25;
					FMore M;
					M.B = FVector2D(Text.X, Text.Y);
					M.D = FVector2D(Text.W, Text.H);
					const auto At = [&](const FVector& P, double U, double Vv) { M.A = FVector2D(s ? 1.0 - U : U, Vv); return G.Add(P, (In + Up * 0.1).GetSafeNormal(), EBellyLook::Board, M); };
					const int32 a = At(X.Board[0], U0, 1.0), b = At(Y.Board[0], U1, 1.0), d = At(Y.Board[1], U1, 0.0), e = At(X.Board[1], U0, 0.0);
					G.Quad(a, b, d, e);
					FMore Snowy;
					Snowy.E.X = 1.0;
					Four(X.Board[1], Y.Board[1], Y.Board[2], X.Board[2], Up, EBellyLook::Snow, Snowy);
					FMore Back;
					Back.B = FVector2D(0.10, 0.16);
					Back.D = FVector2D(0.26, 0.0);
					Four(X.Board[2], Y.Board[2], Y.Board[3], X.Board[3], -In, EBellyLook::Paint, Back);
				}
				if (!Q.Bridge(i)) for (int32 k = 0; k < 4; ++k) G.Quad(Bank[j] + k, Bank[j] + k + 1, Bank[j + 1] + k + 1, Bank[j + 1] + k);
				else
				{
					// a beam on each side, and the belly of the bridge
					FMore M;
					M.B = FVector2D(0.30, 0.42);
					M.D = FVector2D(0.52, 0.0);
					const FVector Down0 = Pi.U * 1.15, Down1 = Pn.U * 1.15, O0 = X.E + Pi.R * (Sg * 0.40), O1 = Y.E + Pn.R * (Sg * 0.40);
					FMore Dark;
					Dark.Top = 0.25f;
					if (Pi.bFree)
					{
						// ---- it hangs. A beam of ice, and where nothing holds anybody, a line of light that runs with them
						const bool bOpen = X.Rail <= 0.05 && Y.Rail <= 0.05;
						const auto Lit = [&](const FVector& a, const FVector& b, const FVector& d, const FVector& e, const FVector& Nm)
						{
							const FLinearColor C0 = BellyMesh::Glow(Q.L, Pi.Way), C1 = BellyMesh::Glow(Q.L, Pn.Way < Pi.Way ? Pi.Way + Ds : Pn.Way);
							const double W0 = 2.0 * j + (2 * First) % 96;
							const auto At = [&](const FVector& P, double U, double W, const FLinearColor& C) { FMore L1; L1.A = FVector2D(U, W); L1.B = FVector2D(C.R, C.G); L1.D = FVector2D(C.B, 0.0); return G.Add(P, Nm, EBellyLook::Edge, L1); };
							const int32 k0 = At(a, 0.0, W0, C0), k1 = At(b, 0.0, W0 + 2.0, C1), k2 = At(d, 1.0, W0 + 2.0, C1), k3 = At(e, 1.0, W0, C0);
							G.Quad(k0, k1, k2, k3);
						};
						FMore Ice;
						Ice.Top = 0.80f;
						const FVector Mid0 = Down0 * 0.24, Mid1 = Down1 * 0.24;
						if (bOpen)
						{
							const FVector I0 = X.E - Pi.R * (Sg * 0.10) + Pi.U * 0.02, I1 = Y.E - Pn.R * (Sg * 0.10) + Pn.U * 0.02;
							Lit(I0, I1, O1 + Pn.U * 0.02, O0 + Pi.U * 0.02, Up);
							Lit(O0 + Pi.U * 0.02, O1 + Pn.U * 0.02, O1 - Mid1, O0 - Mid0, -In);
						}
						else
						{
							FMore White;
							White.E.X = 1.0;
							Four(X.E, Y.E, O1, O0, Up, EBellyLook::Snow, White);
							Four(O0, O1, O1 - Mid1, O0 - Mid0, -In, EBellyLook::Cliff, Ice);
						}
						Four(O0 - Mid0, O1 - Mid1, O1 - Down1, O0 - Down0, -In, EBellyLook::Cliff, Ice);
						Dark.Top = Q.L.World == EBellyWorld::Sky ? 0.55f : 0.35f;
						Four(O0 - Down0, O1 - Down1, Pn.P - Down1 * 1.12, Pi.P - Down0 * 1.12, -Up, EBellyLook::Cliff, Dark);
						// ---- what drips from it
						if (Pi.U.Z > 0.8 && Q.L.World != EBellyWorld::Fire && Q.L.World != EBellyWorld::Moon && Q.L.World != EBellyWorld::Deep)
							for (int32 k = 0; k < 2; ++k) if (const double D = Dice(i * 3 + s, k + 40); D < 0.55)
							{
								const double T = Dice(i, k + s * 2 + 50), K1 = 0.55 + 0.45 * Dice(i, k + s * 2 + 60), Long = 0.7 + 3.4 * FMath::Pow(Dice(i + 7, k + s * 2), 3.0);
								const FVector Foot = FMath::Lerp(FMath::Lerp(Pi.P, Pn.P, T) - Up * 1.22, FMath::Lerp(O0 - Down0, O1 - Down1, T), K1);
								Icicle(G, Foot + Up * 0.1, FVector(0, 0, -Long), 0.10 + 0.07 * Long, i * 5 + k + s * 2);
							}
					}
					else
					{
						FMore White;
						White.E.X = 1.0;
						Four(X.E, Y.E, O1, O0, Up, EBellyLook::Snow, White);
						Four(O0, O1, O1 - Down1, O0 - Down0, -In, EBellyLook::Steel, M);
						Four(O0 - Down0, O1 - Down1, Pn.P - Down1 * 1.12, Pi.P - Down0 * 1.12, -Up, EBellyLook::Cliff, Dark);
					}
				}
			}
		}
		// ---- where it breaks off
		for (int32 j = 0; j <= Count; ++j)
		{
			const int32 i = First + j;
			if (!B.bLoop && (i == 0 || i == Q.N - 1)) continue;
			const bool bHere = Q.Gap(i), bBefore = Q.Gap(i - 1);
			if (j < Count && bHere && !bBefore) { if (Q.Free(i - 1)) Cap(G, Q, i, 1.0); else Curtain(G, Q, i, 1.0); }
			if (j < Count && !bHere && bBefore) { if (Q.Free(i)) Cap(G, Q, i, -1.0); else Curtain(G, Q, i, -1.0); }
			if (j < Count && !bHere && !bBefore && Q.Bridge(i) != Q.Bridge(i - 1)) Curtain(G, Q, i, Q.Bridge(i) ? 1.0 : -1.0);
		}
		// ---- what holds a road that turns over: a hoop around its back every eight metres, with a lamp at each end
		for (int32 j = 0; j < Count; ++j)
		{
			const int32 i = First + j, k0 = Q.Id(i);
			const FBellyRibbon::FPoint& P = B.Points[k0];
			if (!P.bTurned || !P.bFree || k0 % 4) continue;
			const FQuat Rot = Facing(P.F, P.U);
			const FLinearColor Dark(0.10f, 0.13f, 0.19f), C = BellyMesh::Glow(Q.L, P.Way);
			const FVector Mid = P.P - P.U * 1.42;
			G.Box(Mid, Rot, FVector(0.24, P.Half + 0.80, 0.17), EBellyLook::Steel, Dark);
			for (const double Sg : { -1.0, 1.0 })
			{
				const FVector Side = P.P + P.R * (Sg * (P.Half + 0.62)) + P.U * (P.Bowl * 0.5 - 0.10);
				G.Box(Side, Rot, FVector(0.20, 0.13, 1.32 + P.Bowl * 0.5), EBellyLook::Steel, Dark);
				G.Box(Side + P.U * (1.36 + P.Bowl * 0.5), Rot, FVector(0.22, 0.15, 0.07), EBellyLook::Lamp, C * 0.8f);
				G.Box(Side + P.R * (Sg * 0.14), Rot, FVector(0.07, 0.03, 1.10 + P.Bowl * 0.5), EBellyLook::Lamp, C * 0.45f);
			}
		}
		// ---- and what holds a loop: legs, from where it goes straight up and straight down
		if (Q.L.World != EBellyWorld::Sky) for (int32 j = 0; j < Count; ++j)
		{
			const int32 i = First + j;
			const FBellyRibbon::FPoint& P = B.Points[Q.Id(i)];
			if (!P.bTurned || !P.bFree || FMath::Abs(P.F.Z) < 0.96) continue;
			if (FMath::Abs(B.Points[Q.Id(i - 1)].F.Z) > FMath::Abs(P.F.Z) || FMath::Abs(B.Points[Q.Id(i + 1)].F.Z) >= FMath::Abs(P.F.Z)) continue;
			const FVector Away = Level(-P.U);
			const FLinearColor Dark(0.10f, 0.13f, 0.19f);
			for (const double Sg : { -1.0, 1.0 })
			{
				const FVector Head = P.P + P.R * (Sg * (P.Half + 0.3)) - P.U * 1.5;
				FVector Foot = Head + Away * 7.5 + P.R * (Sg * 1.6);
				bool bRoom = true;
				BellySim::Cover(Q.L, Foot, 1.6, -1, 0, [&](double) { bRoom = false; });
				if (!bRoom) Foot = Head + Away * 1.2;
				Foot.Z = Q.L.Land.At(Foot.X, Foot.Y) - 1.0;
				if (Head.Z - Foot.Z < 4.0 || Head.Z - Foot.Z > 90.0) continue;
				// two booms and what goes to and fro between them
				const FVector Gap = Level(P.R) * 0.55, Half1 = (Head - Foot) * 0.5;
				const int32 Steps = FMath::Clamp(FMath::RoundToInt32((Head.Z - Foot.Z) / 2.6), 3, 24);
				for (const double E : { -1.0, 1.0 }) Bar(G, Foot + Gap * (E * 1.7), Head + Gap * (E * 0.7), 0.17, EBellyLook::Steel, Dark);
				for (int32 k = 0; k < Steps; ++k)
				{
					const double T0 = (double)k / Steps, T1 = (k + 1.0) / Steps, E = k & 1 ? 1.0 : -1.0;
					Bar(G, FMath::Lerp(Foot, Head, T0) + Gap * (E * FMath::Lerp(1.7, 0.7, T0)), FMath::Lerp(Foot, Head, T1) - Gap * (E * FMath::Lerp(1.7, 0.7, T1)), 0.08, EBellyLook::Steel, Dark);
				}
				G.Box(FVector(Foot.X, Foot.Y, Foot.Z + 1.0), Facing(Away, FVector::UpVector), FVector(1.1, 1.4, 0.7), EBellyLook::Cliff);
			}
		}
	}
}

FLinearColor BellyMesh::Glow(const FBellyLevel& L, double Way)
{
	switch (L.World)
	{
	case EBellyWorld::Cave: return FLinearColor(0.10f, 0.62f, 1.f);
	case EBellyWorld::Fire: return FLinearColor(1.f, 0.26f, 0.02f);
	case EBellyWorld::Deep: return FLinearColor(0.03f, 1.f, 0.72f);
	case EBellyWorld::Moon: return FLinearColor(1.f, 0.60f, 0.16f);
	case EBellyWorld::Sky: break;
	default: return FLinearColor(0.25f, 0.75f, 1.f);
	}
	// the colours of the northern lights, one after the other
	static const FLinearColor Hues[5] = { FLinearColor(0.04f, 1.f, 0.34f), FLinearColor(0.03f, 0.66f, 1.f), FLinearColor(0.42f, 0.12f, 1.f), FLinearColor(1.f, 0.10f, 0.52f), FLinearColor(0.03f, 0.80f, 0.86f) };
	const double K = FMath::Frac(Way / L.Lap) * 10.0;
	const int32 i = (int32)K;
	const float T = (float)(K - i);
	return FMath::Lerp(Hues[i % 5], Hues[(i + 1) % 5], T * T * (3.f - 2.f * T));
}

void BellyMesh::Isle(double Radius, double Deep, int32 Seed, FBellyGeo& G)
{
	constexpr int32 Around = 22, Rows = 7;
	const auto Edge = [&](int32 a) { a = (a + Around) % Around; return 0.86 + 0.20 * FMath::Sin(a * 0.9 + Seed) + 0.16 * (Dice(Seed, a) - 0.5); };
	const auto Low = [&](int32 r, int32 a) -> FVector
	{
		a = (a + Around) % Around;
		const double T = (double)r / Rows, A = UE_DOUBLE_TWO_PI * (a + 0.5 * (r & 1)) / Around;
		const double Wide = Radius * Edge(a) * FMath::Pow(1.0 - T, 0.72) * (1.0 + (r ? 0.22 * (Dice(Seed + r, a) - 0.5) : 0.0));
		return FVector(FMath::Cos(A) * Wide, FMath::Sin(A) * Wide, -0.25 - Deep * (T * T * 0.35 + T * 0.65) * (r ? 0.86 + 0.28 * Dice(Seed + 40 + r, a / 2) : 1.0));
	};
	const FVector In(0, 0, -Deep * 0.3), Tip(Radius * 0.15 * (Dice(Seed, 90) - 0.5), Radius * 0.15 * (Dice(Seed, 91) - 0.5), -Deep);
	for (int32 r = 0; r < Rows; ++r) for (int32 a = 0; a < Around; ++a)
	{
		const FVector A = Low(r, a), B = Low(r, a + 1), D = r + 1 < Rows ? Low(r + 1, a) : Tip, E = r + 1 < Rows ? Low(r + 1, a + 1) : Tip;
		const float T0 = 1.f - 0.75f * r / Rows, T1 = 1.f - 0.75f * (r + 1) / Rows;
		if (r & 1) { G.Facet(A, D, E, In, EBellyLook::Cliff, T0, T1, T1); G.Facet(A, E, B, In, EBellyLook::Cliff, T0, T1, T0); }
		else { G.Facet(A, D, B, In, EBellyLook::Cliff, T0, T1, T0); G.Facet(B, D, E, In, EBellyLook::Cliff, T0, T1, T1); }
	}
	// ---- snow on it, a little higher in the middle
	const int32 Mid = G.Add(FVector(0, 0, 0.06 * Radius), FVector::UpVector, EBellyLook::Snow);
	TArray<int32> Ring;
	for (const double K : { 0.62, 1.03 }) for (int32 a = 0; a < Around; ++a)
	{
		const double A = UE_DOUBLE_TWO_PI * a / Around, Wide = Radius * Edge(a) * K;
		const FVector D(FMath::Cos(A), FMath::Sin(A), 0.0);
		Ring.Add(G.Add(D * Wide + FVector(0, 0, K < 1.0 ? 0.035 * Radius : 0.0), (FVector::UpVector + D * (K < 1.0 ? 0.08 : 0.5)).GetSafeNormal(), EBellyLook::Snow));
	}
	for (int32 a = 0; a < Around; ++a)
	{
		const int32 b = (a + 1) % Around;
		G.Tri(Mid, Ring[a], Ring[b]);
		G.Quad(Ring[a], Ring[b], Ring[Around + b], Ring[Around + a]);
		const FVector P0 = G.V[Ring[Around + a]] * 0.01, P1 = G.V[Ring[Around + b]] * 0.01;
		// down, and back in below the edge: from below nobody sees daylight between the snow and the ice
		const FVector Q0 = FVector(P0.X * 0.90, P0.Y * 0.90, P0.Z - 0.9), Q1 = FVector(P1.X * 0.90, P1.Y * 0.90, P1.Z - 0.9);
		G.Facet(P0, P1, Q1, In, EBellyLook::Snow, 1.f, 1.f, 0.6f);
		G.Facet(P0, Q1, Q0, In, EBellyLook::Snow, 1.f, 0.6f, 0.6f);
	}
}

void BellyMesh::Track(const FBellyLevel& L, const FBellyLine& Line, TArray<FPiece>& Out)
{
	Signs();
	TArray<TUniquePtr<FRoad>> Roads;
	struct FJob { int32 r, First, Count; };
	TArray<FJob> Jobs;
	for (int32 r = 0; r < L.Ribbons.Num(); ++r)
	{
		Roads.Add(MakeUnique<FRoad>(L, r));
		const int32 M = L.Ribbons[r].Pieces(), Parts = FMath::Max(1, FMath::RoundToInt32(M / 48.0));
		for (int32 k = 0; k < Parts; ++k) { const int32 A = (int32)((int64)M * k / Parts), B = (int32)((int64)M * (k + 1) / Parts); if (B > A) Jobs.Add({ r, A, B - A }); }
	}
	const int32 Base = Out.Num();
	Out.SetNum(Base + Jobs.Num());
	ParallelFor(Jobs.Num(), [&](int32 k) { Out[Base + k].bShadow = true; Chunk(*Roads[Jobs[k].r], Line, Jobs[k].First, Jobs[k].Count, Out[Base + k].G); }, EParallelForFlags::Unbalanced);
}

// ------------------------------------------------------------------------------------------------ the country

FLinearColor BellyMesh::Stone(EBellyWorld W)
{
	switch (W)
	{
	case EBellyWorld::Fire: return FLinearColor(0.075f, 0.064f, 0.062f);
	case EBellyWorld::Deep: return FLinearColor(0.21f, 0.22f, 0.18f);
	case EBellyWorld::Moon: return FLinearColor(0.24f, 0.235f, 0.23f);
	case EBellyWorld::Cave: return FLinearColor(0.10f, 0.13f, 0.18f);
	default: return FLinearColor(0.17f, 0.175f, 0.19f);
	}
}

namespace
{
	/** The other side of a country: what hangs over it, with holes in it */
	void Ceiling(const FBellyLevel& L, TArray<BellyMesh::FPiece>& Out)
	{
		constexpr int32 Size = 32;
		const FBellyLand& Q = L.Roof;
		if (Q.W < 3 || Q.H < 3) return;
		const int32 Nx = FMath::DivideAndRoundUp(Q.W - 1, Size), Ny = FMath::DivideAndRoundUp(Q.H - 1, Size), Base = Out.Num();
		Out.SetNum(Base + Nx * Ny);
		// More: so many metres wider than the hole itself. The cells are coarse, and a collar covers how they end
		const auto Open = [&](double X, double Y, double More) { for (const FBellyLevel::FHole& H : L.Holes) if (FVector2D::Distance(H.At, FVector2D(X, Y)) < H.Wide(FMath::Atan2(Y - H.At.Y, X - H.At.X)) + More) return true; return false; };
		ParallelFor(Nx * Ny, [&](int32 k)
		{
			const int32 X0 = (k % Nx) * Size, Y0 = (k / Nx) * Size, X1 = FMath::Min(Q.W - 1, X0 + Size), Y1 = FMath::Min(Q.H - 1, Y0 + Size), Wide = X1 - X0 + 1;
			FBellyGeo& G = Out[Base + k].G;
			for (int32 y = Y0; y <= Y1; ++y) for (int32 x = X0; x <= X1; ++x)
			{
				const int32 Xa = FMath::Max(0, x - 1), Xb = FMath::Min(Q.W - 1, x + 1), Ya = FMath::Max(0, y - 1), Yb = FMath::Min(Q.H - 1, y + 1);
				const FVector Nm = FVector((Q.Of(Xa, y) - Q.Of(Xb, y)) / ((Xb - Xa) * Q.Cell), (Q.Of(x, Ya) - Q.Of(x, Yb)) / ((Yb - Ya) * Q.Cell), 1.0).GetSafeNormal() * -1.0;
				const FVector P(Q.Low.X + x * Q.Cell, Q.Low.Y + y * Q.Cell, Q.Of(x, y));
				FMore M;
				M.Top = 1.f;
				M.E = FVector2D(0.0, L.Daylight(P));
				G.Add(P, Nm, EBellyLook::Snow, M);
			}
			for (int32 y = 0; y + 1 < Y1 - Y0 + 1; ++y) for (int32 x = 0; x + 1 < Wide; ++x)
			{
				// what is behind the walls nobody sees
				if (Q.Of(X0 + x, Y0 + y) < L.Land.Of(X0 + x, Y0 + y) - 12.f && Q.Of(X0 + x + 1, Y0 + y + 1) < L.Land.Of(X0 + x + 1, Y0 + y + 1) - 12.f) continue;
				if (Open(Q.Low.X + (X0 + x + 0.5) * Q.Cell, Q.Low.Y + (Y0 + y + 0.5) * Q.Cell, Q.Cell * 0.72)) continue;
				const int32 A = y * Wide + x, B = A + 1, D = A + Wide + 1, E = A + Wide;
				G.Quad(A, B, D, E);
			}
			// ---- what dripped from it for ten thousand years, in groups
			for (int32 y = Y0; y < Y1; ++y) for (int32 x = X0; x < X1; ++x)
			{
				const int32 S = y * Q.W + x;
				if (Dice(S, 3) > 0.030) continue;
				for (int32 i = 0, Many = 1 + (int32)(3.4 * Dice(S, 4)); i < Many; ++i)
				{
					const double X = Q.Low.X + (x + 0.5 + 1.3 * (Dice(S, 10 + i) - 0.5)) * Q.Cell, Y = Q.Low.Y + (y + 0.5 + 1.3 * (Dice(S, 20 + i) - 0.5)) * Q.Cell;
					if (Open(X, Y, 14.0)) continue;
					// the first one is the largest, and the others stand around it
					const double Z = Q.At(X, Y), Room = Z - FMath::Max((double)L.Land.At(X, Y), 0.0), Long = FMath::Min(Room * 0.46, (i ? 0.30 + 0.35 * Dice(S, 30 + i) : 1.0) * (15.0 + 34.0 * FMath::Square(Dice(S, 30))));
					if (Room < 26.0) continue;
					const double R = 0.9 + Long * (0.075 + 0.045 * Dice(S, 40 + i));
					const double Light = L.Daylight(FVector(X, Y, Z - Long * 0.5));
					// three rings and a tip
					constexpr int32 Sides = 7;
					static const double At[4] = { -2.0, 0.12, 0.45, 1.0 }, Thick[4] = { 1.7, 0.92, 0.46, 0.0 };
					int32 Id[4][Sides + 1];
					for (int32 r = 0; r < 4; ++r) for (int32 a = 0; a <= Sides; ++a)
					{
						const double An = UE_DOUBLE_TWO_PI * (a % Sides) / Sides + S;
						const FVector D(FMath::Cos(An), FMath::Sin(An), 0.0);
						FMore M;
						M.Top = 1.f;
						M.E = FVector2D(0.0, Light);
						Id[r][a] = G.Add(FVector(X, Y, r ? Z - Long * At[r] : Z + 2.0) + D * (R * Thick[r] * (1.0 + 0.22 * (Dice(S + r, a % Sides) - 0.5))), (D + FVector(0, 0, -0.10)).GetSafeNormal(), EBellyLook::Snow, M);
					}
					for (int32 r = 0; r < 3; ++r) for (int32 a = 0; a < Sides; ++a) G.Quad(Id[r][a], Id[r][a + 1], Id[r + 1][a + 1], Id[r + 1][a]);
				}
			}
		}, EParallelForFlags::Unbalanced);
		for (int32 k = Out.Num() - 1; k >= Base; --k) if (Out[k].G.Empty()) Out.RemoveAtSwap(k);
		// ---- the edges of the openings: a lip that lies on the ceiling, and a wall that goes up to the daylight
		for (const FBellyLevel::FHole& H : L.Holes)
		{
			FBellyGeo& G = Out.AddDefaulted_GetRef().G;
			constexpr int32 Around = 72;
			struct FRow { double Out, Up; };
			static const FRow Rows[] = { { 15.0, -0.2 }, { 10.0, -0.9 }, { 5.0, -1.5 }, { 1.6, -1.9 }, { 0.0, -0.9 }, { -0.4, 3.0 }, { 0.4, 10.0 }, { 2.2, 19.0 }, { 5.5, 30.0 } };
			constexpr int32 Many = UE_ARRAY_COUNT(Rows);
			TArray<FVector> P;
			P.SetNum(Many * Around);
			for (int32 r = 0; r < Many; ++r) for (int32 a = 0; a < Around; ++a)
			{
				const double A = UE_DOUBLE_TWO_PI * a / Around, W = H.Wide(A) + Rows[r].Out + (r > 3 ? 1.3 * (Dice(a / 2, 200 + r) - 0.5) : 0.0);
				const FVector2D D(FMath::Cos(A), FMath::Sin(A));
				const double Foot = L.Roof.At(H.At.X + D.X * (H.Wide(A) + FMath::Max(0.0, Rows[r].Out)), H.At.Y + D.Y * (H.Wide(A) + FMath::Max(0.0, Rows[r].Out)));
				P[r * Around + a] = FVector(H.At.X + D.X * W, H.At.Y + D.Y * W, Foot + Rows[r].Up);
			}
			const FVector Mid(H.At.X, H.At.Y, H.Z - 30.0);
			for (int32 r = 0; r < Many; ++r) for (int32 a = 0; a < Around; ++a)
			{
				const auto Of = [&](int32 i, int32 k) -> const FVector& { return P[FMath::Clamp(i, 0, Many - 1) * Around + (k + Around) % Around]; };
				FVector Nm = FVector::CrossProduct(Of(r, a + 1) - Of(r, a - 1), Of(r + 1, a) - Of(r - 1, a)).GetSafeNormal();
				if (FVector::DotProduct(Nm, Mid - Of(r, a)) < 0.0) Nm = -Nm;
				FMore M;
				M.Top = 1.f;
				M.E = FVector2D(r > 6 ? 0.8 : 0.0, r > 2 ? 1.0 : L.Daylight(Of(r, a)));
				G.Add(Of(r, a), Nm, EBellyLook::Snow, M);
			}
			for (int32 r = 0; r + 1 < Many; ++r) for (int32 a = 0; a < Around; ++a) G.Quad(r * Around + a, r * Around + (a + 1) % Around, (r + 1) * Around + (a + 1) % Around, (r + 1) * Around + a);
		}
	}

	/** Lava, as a band that lies on the country */
	void Flow(const FBellyLevel& L, const FBellyLevel::FFlow& F, FBellyGeo& G)
	{
		constexpr int32 K = 6;
		double Along = 0.0;
		TArray<int32> Row;
		for (int32 i = 0; i < F.Way.Num(); ++i)
		{
			const FVector &A = F.Way[FMath::Max(0, i - 1)], &B = F.Way[FMath::Min(F.Way.Num() - 1, i + 1)], R = FVector::CrossProduct(FVector::UpVector, Level(B - A));
			if (i) Along += FVector::Dist(F.Way[i], F.Way[i - 1]);
			// it begins narrow and gets wider
			const double Half = F.Half * (F.Speed > 3.0 ? 0.55 + 0.45 * FMath::Min(1.0, i / 14.0) : 1.0) * (0.86 + 0.28 * Dice(i, (int32)F.Way[0].X));
			Row.Add(G.V.Num());
			for (int32 k = 0; k <= K; ++k)
			{
				const double U = 2.0 * k / K - 1.0;
				FVector P = F.Way[i] + R * (U * Half);
				if (F.Speed > 3.0) P.Z = L.Land.At(P.X, P.Y) + 0.9 - 0.75 * U * U;
				FMore M;
				M.A = FVector2D(U, Along);
				M.B = FVector2D(Half, 0.0);
				M.E = FVector2D(F.Speed, 0.0);
				M.Top = F.Heat;
				G.Add(P, (FVector::UpVector + R * (0.3 * U)).GetSafeNormal(), EBellyLook::Lava, M);
			}
		}
		for (int32 i = 0; i + 1 < Row.Num(); ++i) for (int32 k = 0; k < K; ++k) G.Quad(Row[i] + k, Row[i] + k + 1, Row[i + 1] + k + 1, Row[i + 1] + k);
	}
}

void BellyMesh::Land(const FBellyLevel& L, TArray<FPiece>& Out)
{
	constexpr int32 Size = 32;
	const FBellyLand& Q = L.Land;
	for (int32 i = 0; i < L.Isles.Num(); ++i)
	{
		FPiece& P = Out.AddDefaulted_GetRef();
		P.bShadow = true;
		Isle(L.Isles[i].R, L.Isles[i].Deep, L.Number * 71 + i, P.G);
		P.G.Move(FQuat(FVector::UpVector, UE_DOUBLE_TWO_PI * Dice(L.Number, i)), L.Isles[i].At);
	}
	if (L.World == EBellyWorld::Sky) for (int32 i = 0; i < L.Stands.Num(); ++i)
	{
		const FBellyLevel::FStand& S = L.Stands[i];
		const double Back = 0.46 * S.Rows, R = FMath::Sqrt(FMath::Square(S.Long * 0.5) + Back * Back) + 3.5;
		FPiece& P = Out.AddDefaulted_GetRef();
		P.bShadow = true;
		Isle(R, R * 0.95, L.Number * 91 + i, P.G);
		P.G.Move(FQuat(FVector::UpVector, FMath::DegreesToRadians(S.Yaw)), S.At - FQuat(FVector::UpVector, FMath::DegreesToRadians(S.Yaw)).RotateVector(FVector(Back + 1.0, 0, 0)) - FVector(0, 0, 3.6));
	}
	for (const FBellyLevel::FFlow& F : L.Flows) Flow(L, F, Out.AddDefaulted_GetRef().G);
	Ceiling(L, Out);
	if (Q.W < 3 || Q.H < 3) return;
	const float Low = (float)L.Shore();
	const int32 Nx = FMath::DivideAndRoundUp(Q.W - 1, Size), Ny = FMath::DivideAndRoundUp(Q.H - 1, Size), Base = Out.Num();
	Out.SetNum(Base + Nx * Ny);
	ParallelFor(Nx * Ny, [&](int32 k)
	{
		const int32 X0 = (k % Nx) * Size, Y0 = (k / Nx) * Size, X1 = FMath::Min(Q.W - 1, X0 + Size), Y1 = FMath::Min(Q.H - 1, Y0 + Size), Wide = X1 - X0 + 1;
		FBellyGeo& G = Out[Base + k].G;
		float Top = -100.f;
		for (int32 y = Y0; y <= Y1; ++y) for (int32 x = X0; x <= X1; ++x) Top = FMath::Max(Top, Q.Of(x, y));
		if (Top < Low - 2.f) return;
		for (int32 y = Y0; y <= Y1; ++y) for (int32 x = X0; x <= X1; ++x)
		{
			const int32 Xa = FMath::Max(0, x - 1), Xb = FMath::Min(Q.W - 1, x + 1), Ya = FMath::Max(0, y - 1), Yb = FMath::Min(Q.H - 1, y + 1);
			const FVector Nm = FVector((Q.Of(Xa, y) - Q.Of(Xb, y)) / ((Xb - Xa) * Q.Cell), (Q.Of(x, Ya) - Q.Of(x, Yb)) / ((Yb - Ya) * Q.Cell), 1.0).GetSafeNormal();
			const FVector P(Q.Low.X + x * Q.Cell, Q.Low.Y + y * Q.Cell, Q.Of(x, y));
			FMore M;
			M.Top = 1.f;
			if (L.Holes.Num()) M.E = FVector2D(0.0, L.Daylight(P));
			G.Add(P, Nm, EBellyLook::Snow, M);
		}
		for (int32 y = 0; y + 1 < Y1 - Y0 + 1; ++y) for (int32 x = 0; x + 1 < Wide; ++x)
		{
			const int32 A = y * Wide + x, B = A + 1, D = A + Wide + 1, E = A + Wide;
			const float Za = Q.Of(X0 + x, Y0 + y), Zb = Q.Of(X0 + x + 1, Y0 + y), Zd = Q.Of(X0 + x + 1, Y0 + y + 1), Ze = Q.Of(X0 + x, Y0 + y + 1);
			if (FMath::Max(FMath::Max(Za, Zb), FMath::Max(Zd, Ze)) < Low - 2.5f) continue;
			// the shorter way across makes the nicer ridge
			if (FMath::Abs(Za - Zd) < FMath::Abs(Zb - Ze)) G.Quad(A, B, D, E);
			else G.Quad(B, D, E, A);
		}
	}, EParallelForFlags::Unbalanced);
	for (int32 k = Out.Num() - 1; k >= Base; --k) if (Out[k].G.Empty()) Out.RemoveAtSwap(k);
}

// ------------------------------------------------------------------------------------------------ what people have built

void BellyMesh::Stand(const FBellyLevel::FStand& S, int32 Seed, EBellyWorld W, FBellyGeo& G, TArray<FTransform>& Seats)
{
	const FQuat Rot(FVector::UpVector, FMath::DegreesToRadians(S.Yaw));
	const auto At = [&](double X, double Y, double Z) { return S.At + Rot.RotateVector(FVector(X, Y, Z)); };
	const FVector Right = Rot.RotateVector(FVector(0, -1, 0)), Up = FVector::UpVector;
	const FLinearColor Tread(0.42f, 0.47f, 0.54f), Post(0.10f, 0.16f, 0.27f), Red(0.60f, 0.05f, 0.04f), Blue(0.04f, 0.16f, 0.42f);
	const double Half = S.Long * 0.5;
	double Top = 0.0;
	for (int32 r = 0; r < S.Rows; ++r)
	{
		const double X = -0.45 - 0.92 * r;
		Top = 0.75 + 0.44 * r;
		G.Box(At(X, 0, (Top - 9.0) * 0.5), Rot, FVector(0.46, Half, (Top + 9.0) * 0.5), S.bSnow ? EBellyLook::Snow : EBellyLook::Paint, r % 2 ? Tread : Tread * 0.86f);
		for (double Y = -Half + 0.5; Y < Half - 0.4; Y += 0.74)
		{
			const int32 k = r * 131 + (int32)((Y + 200.0) * 10.0);
			if (Dice(Seed, k) < 0.09) continue;
			Seats.Add(FTransform(Rot * FQuat(FVector::UpVector, 0.5 * (Dice(Seed + 1, k) - 0.5)), At(X + 0.16 * (Dice(Seed + 2, k) - 0.5), Y + 0.22 * (Dice(Seed + 3, k) - 0.5), Top) * 100.0, FVector(0.84 + 0.30 * Dice(Seed + 4, k))));
		}
	}
	if (S.bSnow)
	{
		// ---- steps in a drift. Whoever stands in front has brought a sheet and some paint
		G.Box(At(0.36, 0, -4.35), Rot, FVector(0.36, Half + 0.2, 4.85), EBellyLook::Snow);
		for (const double Y : { -Half - 0.35, Half + 0.35 }) G.Box(At(-0.46 * S.Rows, Y, (Top * 0.55 - 9.0) * 0.5), Rot, FVector(0.46 * S.Rows + 0.4, 0.5, (Top * 0.55 + 9.0) * 0.5), EBellyLook::Snow);
		const int32 Sheets = S.Long > 17.0 ? 2 : 1;
		for (int32 i = 0; i < Sheets; ++i)
		{
			const FBellySign* X = BellySigns::Banner((int32)(Dice(Seed + 9, 0) * 997.0) + i * 5);
			const double Y = (i + 0.5 - Sheets * 0.5) * 8.6, High = 0.62;
			if (!X) break;
			G.Panel(At(0.92, Y, High), -Right, Up, 7.4, 0.925, *X, 0.05f);
			for (const double E : { -3.75, 3.75 }) G.Box(At(0.86, Y + E, High - 0.6), Rot, FVector(0.05, 0.05, 1.25), EBellyLook::Paint, FLinearColor(0.34f, 0.24f, 0.15f));
		}
		// ---- and flags
		static const FLinearColor Hues[5] = { FLinearColor(0.80f, 0.05f, 0.03f), FLinearColor(0.95f, 0.60f, 0.03f), FLinearColor(0.04f, 0.28f, 0.78f), FLinearColor(0.05f, 0.45f, 0.20f), FLinearColor(0.80f, 0.10f, 0.42f) };
		for (int32 i = 0; i < 3; ++i)
		{
			const double Y = (i - 1) * Half * 0.86, X = -0.92 * S.Rows - 0.1, High = Top + 2.6 + 0.7 * Dice(Seed + 11, i);
			G.Box(At(X, Y, High * 0.5), Rot, FVector(0.035, 0.035, High * 0.5), EBellyLook::Paint, FLinearColor(0.72f, 0.72f, 0.70f));
			for (int32 k = 0; k < 4; ++k) G.Box(At(X - 0.05 * FMath::Sin(k * 1.6), Y + 0.20 + 0.36 * k, High - 0.42 - 0.03 * k), Rot * FQuat(Up, 0.30 * FMath::Cos(k * 1.6)), FVector(0.012, 0.19, 0.36), EBellyLook::Paint, Hues[(Seed + i) % 5]);
		}
		return;
	}
	// ---- in front of them somebody has paid for the wall
	G.Box(At(0.42, 0, -3.4), Rot, FVector(0.10, Half + 0.1, 4.6), EBellyLook::Paint, Blue);
	const int32 Ads = FMath::Max(1, FMath::FloorToInt32(S.Long / 8.2));
	for (int32 i = 0; i < Ads; ++i) G.Sign(At(0.54, (i + 0.5 - Ads * 0.5) * 8.2, 0.62), -Right, Up, 8.0, 1.0, BellySigns::Ad((int32)(Dice(Seed + 9, i) * 997.0), W));
	if (S.Rows < 6) return;
	// ---- a roof, for those who came to look and not to freeze
	const double Back = -0.92 * S.Rows - 0.2, High = Top + 2.9;
	for (int32 i = 0; i <= FMath::RoundToInt32(S.Long / 11.0); ++i)
	{
		const double Y = FMath::Lerp(-Half + 0.2, Half - 0.2, i / FMath::Max(1.0, FMath::RoundToDouble(S.Long / 11.0)));
		G.Box(At(Back, Y, (High - 9.0) * 0.5), Rot, FVector(0.11, 0.11, (High + 9.0) * 0.5), EBellyLook::Paint, Post);
	}
	const FQuat Tilt = Rot * FQuat(FVector(0, 1, 0), -0.07);
	const double Deep = -Back * 0.5 + 0.7, Mid = Back + Deep - 0.2;
	G.Box(At(Mid, 0, High + 0.25), Tilt, FVector(Deep, Half + 0.5, 0.09), EBellyLook::Paint, Red);
	G.Box(At(Mid, 0, High + 0.38), Tilt, FVector(Deep - 0.05, Half + 0.45, 0.07), EBellyLook::Snow);
	G.Panel(At(Mid + Deep + 0.12, 0, High + 0.75), -Right, Up, 12.8, 1.6, SignOf(TEXT("bellyache")), 0.4f);
	for (const double Y : { -Half - 0.2, Half + 0.2 })
	{
		G.Box(At(Back, Y, High + 1.8), Rot, FVector(0.05, 0.05, 2.2), EBellyLook::Paint, FLinearColor(0.7f, 0.7f, 0.7f));
		G.Box(At(Back - 0.75, Y, High + 3.5), Rot, FVector(0.75, 0.02, 0.42), EBellyLook::Checker);
	}
}

void BellyMesh::Arch(const FBellyLevel& L, double Way, const FBellySign* Text, bool bStart, FBellyGeo& G)
{
	const FBellySpot S = BellySim::OnWay(L, Way);
	const FVector F = Level(S.F), R = FVector::CrossProduct(FVector::UpVector, F), Up = FVector::UpVector;
	const FQuat Rot = Facing(F, Up);
	const double Out = S.Half + 0.95, High = bStart ? 8.2 : 7.0;
	const FVector Mid = S.C + Up * High;
	for (const double Sg : { -1.0, 1.0 })
	{
		const FVector Foot = S.C + S.R * (Out * Sg), Head = Mid + R * (Out * Sg);
		const double Long = Head.Z - Foot.Z + 4.0;
		G.Box(FVector(Head.X, Head.Y, Head.Z - Long * 0.5 + 0.9), Rot, FVector(0.26, 0.26, Long * 0.5 + 0.4), EBellyLook::Stripes, FLinearColor(0.72f, 0.05f, 0.04f));
		G.Box(Head + Up * 1.65, FQuat(F, UE_PI / 4) * Rot, FVector(0.30, 0.30, 0.30), EBellyLook::Lamp, FLinearColor(1.f, 0.62f, 0.12f));
	}
	G.Box(Mid, Rot, FVector(0.20, Out, 0.86), bStart ? EBellyLook::Checker : EBellyLook::Paint, FLinearColor(0.05f, 0.10f, 0.20f));
	if (Text)
	{
		const double Wide = FMath::Min(12.8, Out * 1.7);
		G.Panel(Mid - F * 0.36, R, Up, Wide, Wide / 8.0, *Text, 0.5f);
		G.Panel(Mid + F * 0.36, -R, Up, Wide, Wide / 8.0, *Text, 0.5f);
	}
	G.Box(Mid - Up * 0.98, Rot, FVector(0.10, Out, 0.05), EBellyLook::Lamp, FLinearColor(0.25f, 0.75f, 1.f));
	if (!bStart) return;
	// ---- the lights everybody stares at
	G.Box(Mid - Up * 1.75 - F * 0.1, Rot, FVector(0.16, 2.9, 0.58), EBellyLook::Paint, FLinearColor(0.02f, 0.02f, 0.025f));
	for (int32 i = 0; i < 5; ++i) G.Box(Mid - Up * 1.75 - F * 0.30 + R * ((i - 2) * 1.12), FQuat(F, UE_PI / 4) * Rot, FVector(0.10, 0.30, 0.30), EBellyLook::Lamp, FLinearColor(1.f, 0.05f, 0.02f), (float)(i + 1));
}

void BellyMesh::Boards(const FBellyLevel& L, FBellyGeo& G)
{
	const FVector Up = FVector::UpVector;
	/** Two posts, and one or two boards that face whoever comes along */
	const auto Put = [&](double Way, double Side, std::initializer_list<const FBellySign*> Text, double Wide, double High) -> bool
	{
		const FBellySpot S = BellySim::OnWay(L, Way);
		const FVector R = Level(S.R), At = S.C + S.R * (Side * S.Half) + R * (Side * (1.3 + Wide * 0.5));
		bool bFree = true;
		for (const double K : { -0.5, 0.0, 0.5 }) BellySim::Cover(L, At + R * (K * Wide), 1.2, 0, S.Piece, [&](double Z) { if (Z > S.C.Z - 9.0) bFree = false; });
		if (!bFree) return false;
		const FVector F = Level(S.F).RotateAngleAxis(-12.0 * Side, Up), Right = FVector::CrossProduct(Up, F);
		double Z = High;
		for (const double K : { -0.42, 0.42 }) G.Box(At + Right * (K * Wide) + F * 0.16 + Up * (High * 0.5 - 3.0), Facing(F, Up), FVector(0.08, 0.08, High * 0.5 + 3.5), EBellyLook::Paint, FLinearColor(0.34f, 0.24f, 0.15f));
		for (const FBellySign* X : Text) { if (X) G.Panel(At + Up * Z, Right, Up, Wide, Wide / 8.0, *X, 0.12f); Z += Wide / 8.0 + 0.14; }
		return true;
	};
	for (int32 i = 0; i < L.Places.Num(); ++i)
	{
		const FBellySign* X = BellySigns::Find(TEXT("place:") + L.Places[i].Text);
		if (!X) continue;
		const double Side = i % 2 ? 1.0 : -1.0, Way = L.Places[i].Way - 34.0;
		if (!Put(Way, Side, { X }, 7.2, 3.1)) Put(Way, -Side, { X }, 7.2, 3.1);
	}
	for (int32 r = 1; r < L.Ribbons.Num(); ++r)
	{
		const FBellyRibbon& B = L.Ribbons[r];
		const FBellySpot S = BellySim::OnWay(L, B.From);
		const double Side = FVector::DotProduct(B.Points[FMath::Min(24, B.Points.Num() - 1)].P - S.C, S.R) > 0.0 ? 1.0 : -1.0;
		const int32 Kmh = FMath::Clamp(FMath::CeilToInt32(B.Needs * 3.6f / 10.f) * 10, 60, 320);
		const FBellySign *Name = BellySigns::Find(TEXT("cut:") + B.Name), *Speed = BellySigns::Find(FString::Printf(TEXT("kmh:%d"), Kmh));
		for (const double Back : { 62.0, 74.0, 50.0 }) if (B.Needs > 0.f ? Put(B.From - Back, Side, { Speed, Name }, 8.8, 2.9) : Put(B.From - Back, Side, { Name }, 8.8, 2.9)) break;
		// arrows on the ice, to that side
		for (const double Back : { 46.0, 34.0, 22.0 })
		{
			const FBellySpot At = BellySim::OnWay(L, B.From - Back, Side * S.Half * 0.52);
			if (!At.bGap) G.Sheet(L, At.C, Facing(At.F, At.N), 2.6, 1.7, EBellyLook::Arrow, nullptr, (float)Side);
		}
	}
}
