#include "Belly/BellyMesh.h"

#include "ProceduralMeshComponent.h"

namespace
{
	double Dice(int32 Seed, int32 i) { const double S = FMath::Sin(Seed * 78.233 + i * 12.9898) * 43758.5453; return S - FMath::FloorToDouble(S); }
}

EBellyLook FBellyGeo::Of(EBellyStuff S)
{
	switch (S)
	{
	case EBellyStuff::Snow: return EBellyLook::Snow;
	case EBellyStuff::Jelly: return EBellyLook::Jelly;
	case EBellyStuff::Crumble: return EBellyLook::Crumble;
	case EBellyStuff::Blink: return EBellyLook::Blink;
	case EBellyStuff::Fake: return EBellyLook::Fake;
	case EBellyStuff::Prop: return EBellyLook::Pole;
	default: return EBellyLook::Ice;
	}
}

int32 FBellyGeo::Add(const FVector& P, const FVector& Normal, EBellyLook Look, float Top, float Edge, const FVector2D& Along)
{
	V.Add(P * 100.0);
	N.Add(Normal);
	U0.Add(FVector2D(P.X, P.Y));
	U1.Add(FVector2D(P.Z, 0));
	U2.Add(Along);
	return C.Add(FLinearColor((float)Look / 16.f, Top, Edge, 1.f));
}

void FBellyGeo::Tri(int32 A, int32 B, int32 D)
{
	// the engine wants them this way round
	const FVector F = FVector::CrossProduct(V[B] - V[D], V[A] - V[D]);
	if (FVector::DotProduct(F, N[A] + N[B] + N[D]) >= 0.0) I.Append({ A, B, D });
	else I.Append({ A, D, B });
}

void FBellyGeo::Facet(const FVector& A, const FVector& B, const FVector& D, const FVector& Inside, EBellyLook Look, float Ta, float Tb, float Td, float Edge)
{
	FVector F = FVector::CrossProduct(B - A, D - A).GetSafeNormal();
	if (F.IsNearlyZero()) return;
	if (FVector::DotProduct(F, (A + B + D) / 3.0 - Inside) < 0.0) F = -F;
	const int32 a = Add(A, F, Look, Ta, Edge), b = Add(B, F, Look, Tb, Edge), d = Add(D, F, Look, Td, Edge);
	Tri(a, b, d);
}

void FBellyGeo::Facet4(const FVector& A, const FVector& B, const FVector& D, const FVector& E, const FVector& Inside, EBellyLook Look, float Ta, float Tb, float Edge)
{
	Facet(A, B, D, Inside, Look, Ta, Ta, Tb, Edge);
	Facet(A, D, E, Inside, Look, Ta, Tb, Tb, Edge);
}

void FBellyGeo::Ribbon(const FBellyRibbon& B, int32 Seed)
{
	const EBellyLook Look = Of(B.Stuff);
	const int32 M = B.Points.Num();
	if (M < 2) return;
	constexpr int32 Across = 12;
	// ---- the top, smooth
	double Along = 0.0;
	const int32 First = V.Num();
	for (int32 i = 0; i < M; ++i)
	{
		const FBellyRibbon::FPoint& Q = B.Points[i];
		if (i) Along += FVector::Dist(Q.P, B.Points[i - 1].P);
		for (int32 k = 0; k <= Across; ++k)
		{
			const double U = 2.0 * k / Across - 1.0, Slope = 2.0 * Q.Bowl * U / FMath::Max(Q.Half, 0.1f);
			Add(Q.P + Q.R * (Q.Half * U) + Q.U * (Q.Bowl * U * U), (Q.U - Q.R * Slope).GetSafeNormal(), Look, 1.f, (float)FMath::Max(FMath::Pow(FMath::Abs(U), 14.0) * 0.6, i == 0 || i == M - 1 ? 0.7 : 0.0), FVector2D(Along, U));
		}
	}
	for (int32 i = 0; i + 1 < M; ++i) for (int32 k = 0; k < Across; ++k)
	{
		const int32 A = First + i * (Across + 1) + k;
		Tri(A, A + 1, A + Across + 2);
		Tri(A, A + Across + 2, A + Across + 1);
	}
	// ---- walls, sides and keel, in facets, coarser than the top
	struct FCut { FVector L[5], R[5], K; FVector Mid; };
	const auto Cut = [&](int32 i)
	{
		const FBellyRibbon::FPoint& Q = B.Points[i];
		const double End = FMath::Clamp(FMath::Min(i, M - 1 - i) / 6.0, 0.35, 1.0), H = Q.Half, Lip = Q.Rail > 0.02f ? 0.32 : 0.06;
		FCut X;
		const auto Side = [&](FVector (&Out)[5], double Sg, int32 S)
		{
			const FVector E = Q.P + Q.R * (H * Sg) + Q.U * Q.Bowl;
			Out[0] = E;
			Out[1] = E + Q.U * (Q.Rail * (0.86 + 0.28 * Dice(Seed + S, i)) + 0.01) + Q.R * (Sg * 0.05);
			Out[2] = Out[1] + Q.R * (Sg * Lip) - Q.U * 0.05;
			Out[3] = Q.P + Q.R * (Sg * (H * 0.97 + Lip * 0.6 + 0.12 * Dice(Seed + S + 3, i))) - Q.U * (0.34 + 0.2 * Dice(Seed + S + 1, i));
			Out[4] = Q.P + Q.R * (Sg * H * (0.44 + 0.22 * Dice(Seed + S + 2, i))) - Q.U * ((0.65 + 0.55 * Dice(Seed + S + 5, i)) * End + 0.12);
		};
		Side(X.L, -1.0, 11);
		Side(X.R, 1.0, 31);
		X.K = Q.P + Q.R * ((Dice(Seed, i) - 0.5) * H * 0.5) - Q.U * ((0.9 + H * 0.16 + 1.0 * FMath::Square(Dice(Seed + 9, i))) * End + 0.1);
		X.Mid = Q.P - Q.U * 0.3;
		return X;
	};
	int32 Was = 0;
	FCut A = Cut(0);
	const auto Cap = [&](const FCut& X)
	{
		const FVector In = X.Mid + (&X == &A ? B.Points[0].F : -B.Points.Last().F) * 0.5;
		for (int32 s = 0; s < 2; ++s)
		{
			const FVector (&Q)[5] = s ? X.R : X.L;
			Facet4(X.Mid + FVector(0, 0, 0.3), Q[0], Q[3], X.Mid, In, Look, 0.95f, 0.6f, 0.4f);
			Facet(X.Mid, Q[3], Q[4], In, Look, 0.6f, 0.6f, 0.2f);
			Facet(X.Mid, Q[4], X.K, In, Look, 0.6f, 0.2f, 0.05f);
			Facet4(Q[0], Q[1], Q[2], Q[3], In, Look, 0.9f, 0.8f, 0.4f);
		}
	};
	Cap(A);
	while (Was < M - 1)
	{
		const int32 i = FMath::Min(M - 1, Was + 2);
		const FCut E = Cut(i);
		const FVector In = (A.Mid + E.Mid) * 0.5;
		for (int32 s = 0; s < 2; ++s)
		{
			const FVector (&P)[5] = s ? A.R : A.L;
			const FVector (&Q)[5] = s ? E.R : E.L;
			const FBellyRibbon::FPoint& Pi = B.Points[Was];
			if (Pi.Rail > 0.02f || B.Points[i].Rail > 0.02f)
			{
				Facet4(P[0], Q[0], Q[1], P[1], In + Pi.R * (s ? 9.0 : -9.0), Look, 0.95f, 1.f, 0.55f);
				Facet4(P[1], Q[1], Q[2], P[2], In, Look, 1.f, 1.f, 1.f);
			}
			else Facet4(P[0], Q[0], Q[2], P[2], In - FVector(0, 0, 3), Look, 1.f, 1.f, 0.9f);
			Facet4(P[2], Q[2], Q[3], P[3], In, Look, 0.95f, 0.6f, 0.15f);
			Facet4(P[3], Q[3], Q[4], P[4], In, Look, 0.55f, 0.2f);
			Facet4(P[4], Q[4], E.K, A.K, In, Look, 0.2f, 0.03f);
		}
		A = E;
		Was = i;
	}
	{
		const FCut X = A;
		const FVector In = X.Mid - B.Points.Last().F * 0.5;
		for (int32 s = 0; s < 2; ++s)
		{
			const FVector (&Q)[5] = s ? X.R : X.L;
			Facet4(X.Mid + FVector(0, 0, 0.3), Q[0], Q[3], X.Mid, In, Look, 0.95f, 0.6f, 0.4f);
			Facet(X.Mid, Q[3], Q[4], In, Look, 0.6f, 0.6f, 0.2f);
			Facet(X.Mid, Q[4], X.K, In, Look, 0.6f, 0.2f, 0.05f);
			Facet4(Q[0], Q[1], Q[2], Q[3], In, Look, 0.9f, 0.8f, 0.4f);
		}
	}
}

TArray<FVector2D> FBellyGeo::Rect(double X, double Y, int32 Seed)
{
	// cut corners: no ice has right angles
	const double K = FMath::Min(X, Y) * 0.14;
	return { { X, -Y + K }, { X, 0 }, { X, Y - K }, { X - K, Y }, { 0, Y }, { -X + K, Y }, { -X, Y - K }, { -X, 0 }, { -X, -Y + K }, { -X + K, -Y }, { 0, -Y }, { X - K, -Y } };
}

TArray<FVector2D> FBellyGeo::Round(double R, int32 N, int32 Seed)
{
	TArray<FVector2D> Out;
	for (int32 i = 0; i < N; ++i) { const double A = UE_DOUBLE_TWO_PI * i / N, Q = R * (1.0 + 0.06 * (Dice(Seed, i) - 0.5)); Out.Add({ FMath::Cos(A) * Q, FMath::Sin(A) * Q }); }
	return Out;
}

void FBellyGeo::Floe(TConstArrayView<FVector2D> Outline, double TopZ, double LowZ, double Keel, EBellyLook Look, int32 Seed)
{
	const int32 M = Outline.Num();
	const FVector Up(0, 0, 1), In(0, 0, (TopZ + LowZ) * 0.5);
	const int32 Mid = Add(FVector(0, 0, TopZ), Up, Look, 1.f, 0.f);
	TArray<int32> Inner, Outer;
	for (const FVector2D& P : Outline)
	{
		Inner.Add(Add(FVector(P.X * 0.86, P.Y * 0.86, TopZ), Up, Look, 1.f, 0.f));
		Outer.Add(Add(FVector(P.X * 0.985, P.Y * 0.985, TopZ), Up, Look, 1.f, 1.f));
	}
	for (int32 i = 0; i < M; ++i)
	{
		const int32 j = (i + 1) % M;
		Tri(Mid, Inner[i], Inner[j]);
		Tri(Inner[i], Outer[i], Outer[j]);
		Tri(Inner[i], Outer[j], Inner[j]);
	}
	const auto Ring = [&](int32 i, int32 r) -> FVector
	{
		const FVector2D P = Outline[i];
		if (r == 0) return FVector(P.X * 0.985, P.Y * 0.985, TopZ);
		if (r == 1) return FVector(P.X, P.Y, TopZ - 0.05);
		if (r == 2) { const double K = 0.94 + 0.06 * Dice(Seed, i); return FVector(P.X * K, P.Y * K, LowZ + 0.15 * (Dice(Seed + 1, i) - 0.5)); }
		const double K = 0.42 + 0.26 * Dice(Seed + 2, i);
		return FVector(P.X * K, P.Y * K, LowZ - Keel * (0.35 + 0.35 * Dice(Seed + 3, i)));
	};
	const FVector Tip((Dice(Seed, 90) - 0.5) * 0.4, (Dice(Seed, 91) - 0.5) * 0.4, LowZ - Keel);
	static const float Tops[4] = { 1.f, 1.f, 0.55f, 0.18f };
	for (int32 i = 0; i < M; ++i)
	{
		const int32 j = (i + 1) % M;
		for (int32 r = 0; r < 3; ++r) Facet4(Ring(i, r), Ring(j, r), Ring(j, r + 1), Ring(i, r + 1), In, Look, Tops[r], Tops[r + 1], r == 0 ? 1.f : r == 1 ? 0.12f : 0.f);
		Facet(Ring(i, 3), Ring(j, 3), Tip, In, Look, Tops[3], Tops[3], 0.f);
	}
}

void FBellyGeo::Box(const FVector& At, const FQuat& Rot, const FVector& H, EBellyLook Look)
{
	const auto Q = [&](double X, double Y, double Z) { return At + Rot.RotateVector(FVector(X * H.X, Y * H.Y, Z * H.Z)); };
	static const double F[6][4][3] = { { { 1,-1,-1 },{ 1,1,-1 },{ 1,1,1 },{ 1,-1,1 } }, { { -1,-1,-1 },{ -1,1,-1 },{ -1,1,1 },{ -1,-1,1 } }, { { -1,1,-1 },{ 1,1,-1 },{ 1,1,1 },{ -1,1,1 } },
		{ { -1,-1,-1 },{ 1,-1,-1 },{ 1,-1,1 },{ -1,-1,1 } }, { { -1,-1,1 },{ 1,-1,1 },{ 1,1,1 },{ -1,1,1 } }, { { -1,-1,-1 },{ 1,-1,-1 },{ 1,1,-1 },{ -1,1,-1 } } };
	for (int32 f = 0; f < 6; ++f)
	{
		const FVector A = Q(F[f][0][0], F[f][0][1], F[f][0][2]), B = Q(F[f][1][0], F[f][1][1], F[f][1][2]), D = Q(F[f][2][0], F[f][2][1], F[f][2][2]), E = Q(F[f][3][0], F[f][3][1], F[f][3][2]);
		const FVector Out = ((A + D) * 0.5 - At).GetSafeNormal();
		const double W = FVector::Dist(A, B), T = FVector::Dist(B, D);
		const int32 a = Add(A, Out, Look, 1.f, 0.f, FVector2D(0, 0)), b = Add(B, Out, Look, 1.f, 0.f, FVector2D(W / 0.35, 0)), d = Add(D, Out, Look, 1.f, 0.f, FVector2D(W / 0.35, T / 0.35)), e = Add(E, Out, Look, 1.f, 0.f, FVector2D(0, T / 0.35));
		Tri(a, b, d);
		Tri(a, d, e);
	}
}

void FBellyGeo::Disc(double R0, double R1, EBellyLook Look)
{
	constexpr int32 M = 36;
	const int32 First = V.Num();
	for (int32 i = 0; i <= M; ++i)
	{
		const double A = UE_DOUBLE_TWO_PI * i / M;
		const FVector D(FMath::Cos(A), FMath::Sin(A), 0);
		Add(D * R0, FVector::UpVector, Look, 1.f, 0.f);
		Add(D * R1, FVector::UpVector, Look, 1.f, 0.f);
	}
	for (int32 i = 0; i < M; ++i) { const int32 A = First + i * 2; Tri(A, A + 1, A + 3); Tri(A, A + 3, A + 2); }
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
	for (int32 r = 0; r < Rings; ++r) for (int32 a = 0; a < Around; ++a)
	{
		const FVector A = At(r, a), B = At(r, a + 1), D = At(r + 1, a), E = At(r + 1, a + 1);
		const auto T = [&](const FVector& P) { return (float)FMath::Clamp(P.Z / High, 0.0, 1.0); };
		if (r % 2) { Facet(A, D, E, In, EBellyLook::Berg, T(A), T(D), T(E)); if (r) Facet(A, E, B, In, EBellyLook::Berg, T(A), T(E), T(B)); }
		else { Facet(A, D, B, In, EBellyLook::Berg, T(A), T(D), T(B)); Facet(B, D, E, In, EBellyLook::Berg, T(B), T(D), T(E)); }
	}
}

void FBellyGeo::Show(UProceduralMeshComponent* To, int32 Section) const
{
	To->CreateMeshSection_LinearColor(Section, V, I, N, U0, U1, U2, U0, C, TArray<FProcMeshTangent>(), false, false);
}
