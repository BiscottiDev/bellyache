// What stands around in the five places where nobody should have built a circuit: a ship in the ice, bones over the road, a temple
// under water, a rocket with a beak, the gates of heaven. Metres; everything looks along X, or spans the road across Y.
#include "Belly/BellyMesh.h"

#include "Belly/BellyBricks.h"

using namespace BellyBricks;

namespace
{
	using FPath = TArray<FVector>;
	const FLinearColor Ivory(0.66f, 0.58f, 0.44f), Marble(0.60f, 0.57f, 0.50f), Gold(0.86f, 0.53f, 0.12f), Iron(0.09f, 0.10f, 0.12f), White(0.80f, 0.81f, 0.82f), Coal(0.022f, 0.023f, 0.027f), Orange(0.95f, 0.34f, 0.02f);
	constexpr EBellyLook Rock = EBellyLook::Rock, Paint = EBellyLook::Paint;

	/** What crystals look like there */
	FLinearColor Gem(EBellyWorld W, int32 Seed)
	{
		static const FLinearColor All[6][3] = {
			{ FLinearColor(0.08f, 0.45f, 0.95f), FLinearColor(0.10f, 0.80f, 0.90f), FLinearColor(0.40f, 0.25f, 0.95f) },
			{ FLinearColor(0.05f, 0.62f, 0.95f), FLinearColor(0.85f, 0.10f, 0.72f), FLinearColor(0.36f, 0.16f, 0.95f) },
			{ FLinearColor(0.98f, 0.17f, 0.02f), FLinearColor(0.98f, 0.44f, 0.04f), FLinearColor(0.70f, 0.03f, 0.06f) },
			{ FLinearColor(0.04f, 0.80f, 0.58f), FLinearColor(0.10f, 0.52f, 0.95f), FLinearColor(0.88f, 0.26f, 0.62f) },
			{ FLinearColor(0.32f, 0.58f, 1.00f), FLinearColor(0.75f, 0.82f, 1.00f), FLinearColor(0.50f, 0.28f, 0.98f) },
			{ FLinearColor(0.07f, 0.95f, 0.45f), FLinearColor(0.64f, 0.14f, 0.98f), FLinearColor(0.05f, 0.66f, 0.92f) } };
		return All[FMath::Clamp((int32)W, 0, 5)][((Seed % 3) + 3) % 3];
	}

	/** One crystal: six sides and a slanted point */
	void Prism(FBellyGeo& G, const FVector& Foot, const FVector& Way, double Long, double R, int32 Seed, const FLinearColor& C, float Shine = 1.5f)
	{
		const FVector D = Way.GetSafeNormal();
		const FQuat Q = FRotationMatrix::MakeFromZX(D, FVector(Dice(Seed, 1) - 0.5, Dice(Seed, 2) - 0.5, 0.05)).ToQuat();
		const auto P = [&](int32 k, double Z, double K) { const double A = UE_DOUBLE_TWO_PI * (k % 6) / 6 + 0.45 * (Dice(Seed, k % 6 + 5) - 0.5); return Foot + Q.RotateVector(FVector(FMath::Cos(A) * R * K, FMath::Sin(A) * R * K, Z)); };
		const auto End = [&](int32 k) { return Long - R * (1.2 + 1.3 * Dice(Seed, k % 6 + 20)); };
		const FVector Mid = Foot + D * (Long * 0.5), Tip = Foot + Q.RotateVector(FVector(R * 0.5 * (Dice(Seed, 31) - 0.5), R * 0.5 * (Dice(Seed, 32) - 0.5), Long));
		for (int32 k = 0; k < 6; ++k)
		{
			Plate(G, P(k, -R, 0.84), P(k + 1, -R, 0.84), P(k + 1, End(k + 1), 1.0), P(k, End(k), 1.0), Mid, EBellyLook::Crystal, C, Shine);
			Plate(G, P(k, End(k), 1.0), P(k + 1, End(k + 1), 1.0), Tip, Tip, Mid, EBellyLook::Crystal, C, Shine);
		}
	}

	/** A family of them */
	void Gems(double High, int32 Seed, EBellyWorld W, FBellyGeo& G)
	{
		const int32 Many = 6 + (int32)(Dice(Seed, 1) * 4.0);
		const FLinearColor C = Gem(W, Seed);
		for (int32 i = 0; i < Many; ++i)
		{
			const double A = UE_DOUBLE_TWO_PI * (i + 0.5 * Dice(Seed, i + 10)) / (Many - 1), Lean = i ? 0.28 + 0.66 * Dice(Seed, i + 20) : 0.10, Long = High * (i ? 0.36 + 0.44 * Dice(Seed, i + 30) : 1.0);
			const FVector Out(FMath::Cos(A), FMath::Sin(A), 0.0), D = Out * FMath::Sin(Lean) + FVector(0, 0, FMath::Cos(Lean));
			Prism(G, Out * (i ? High * 0.09 : 0.0) - D * (High * 0.07), D, Long, Long * (0.085 + 0.045 * Dice(Seed, i + 40)), Seed * 31 + i, C * (0.75f + 0.5f * (float)Dice(Seed, i + 50)));
		}
	}

	/** Crystals that lean over the road from both sides, like fingers that nearly touch */
	void Fangs(double Half, int32 Seed, EBellyWorld W, FBellyGeo& G)
	{
		const FLinearColor C = Gem(W, Seed);
		for (const double S : { -1.0, 1.0 }) for (int32 i = 0; i < 5; ++i)
		{
			static const double Leans[5] = { 0.64, 0.44, 0.20, -0.20, 0.05 }, Longs[5] = { 11.5, 12.8, 9.0, 5.5, 6.5 };
			const int32 K = i + (S > 0.0 ? 10 : 30);
			const double Lean = Leans[i] + 0.10 * (Dice(Seed, K) - 0.5), Long = Longs[i] * (0.85 + 0.3 * Dice(Seed, K + 5));
			const FVector D = FVector(0.5 * (Dice(Seed, K + 40) - 0.5) + (i == 3 ? 0.35 : i == 4 ? -0.35 : 0.0), -S * FMath::Sin(Lean), FMath::Cos(Lean)).GetSafeNormal();
			Prism(G, FVector((i - 1.0) * 1.15 * (i & 1 ? 1.0 : -1.0), S * (Half + 3.3 + 0.35 * i), -0.5) - D * 2.4, D, Long + 2.4, 0.60 + 0.30 * Dice(Seed, K + 60), Seed * 31 + K, C * (0.75f + 0.5f * (float)Dice(Seed, K + 70)));
		}
	}

	/** Stone that has not fallen down yet */
	void Bow(double Half, int32 Seed, EBellyWorld W, FBellyGeo& G)
	{
		const double Wide = Half + 3.4, High = 10.5 + 3.0 * Dice(Seed, 1);
		FPath Way;
		TArray<double> R;
		for (int32 i = 0; i <= 24; ++i)
		{
			const double A = UE_DOUBLE_PI * (i / 24.0 * 1.16 - 0.08), S = FMath::Sin(A);
			Way.Add(FVector(1.7 * FMath::Sin(A * 2.0 + Seed), -FMath::Cos(FMath::Clamp(A, 0.0, UE_DOUBLE_PI)) * Wide, S > 0.0 ? FMath::Pow(S, 0.62) * High : S * High * 1.6));
			R.Add(1.35 + 0.95 * FMath::Pow(FMath::Abs(FMath::Cos(A)), 1.6) + 0.35 * Dice(Seed, i + 9));
		}
		const int32 First = G.V.Num(), FirstI = G.I.Num();
		Tube(G, Way, R, 11, Rock, BellyMesh::Stone(W) * 1.25f, 0.8f);
		// what hangs down from it
		for (int32 i = 0; i < 6; ++i)
		{
			const int32 k = 8 + (int32)(Dice(Seed, i + 60) * 8.0);
			const double L1 = 1.2 + 2.0 * Dice(Seed, i + 70);
			const FVector Q = Way[k] + FVector(0.9 * (Dice(Seed, i + 80) - 0.5), 0.8 * (Dice(Seed, i + 85) - 0.5), -R[k] * 0.7);
			Tube(G, { Q, Q - FVector(0, 0, L1 * 0.5), Q - FVector(0, 0, L1) }, { 0.34, 0.20, 0.03 }, 6, Rock, BellyMesh::Stone(W) * 1.25f, 0.8f);
		}
		Reform(G, First, FirstI, 0.85, 2.7, Seed);
	}

	/** One pair of ribs and what holds them together. Whoever it was, it was large */
	void Bones(double Half, int32 Seed, FBellyGeo& G)
	{
		const double Wide = Half + 2.3, High = 10.4 + 2.2 * FMath::Sin(Seed * 0.42);
		const int32 First = G.V.Num(), FirstI = G.I.Num();
		Globe(G, FVector(0, 0, High + 0.35), FVector(1.75, 0.80, 0.74), Rock, Ivory, Straight, 14);
		Tube(G, { FVector(0.2, 0, High + 0.6), FVector(-0.4, 0, High + 1.7), FVector(-1.4, 0, High + 2.9) }, { 0.52, 0.32, 0.04 }, 8, Rock, Ivory, 0.3f);
		for (const double S : { -1.0, 1.0 })
		{
			Tube(G, { FVector(0, S * 0.4, High + 0.4), FVector(-0.2, S * 1.5, High + 0.9) }, { 0.42, 0.12 }, 7, Rock, Ivory, 0.3f);
			FPath Way;
			TArray<double> R;
			for (int32 i = 0; i <= 18; ++i)
			{
				const double T = i / 18.0, A = T * 2.6, Q = A - UE_DOUBLE_HALF_PI;
				Way.Add(FVector(-1.9 * T * T, S * Wide * (Q < 0.0 ? FMath::Pow(FMath::Max(0.02, FMath::Sin(A)), 0.85) : 1.0 - 0.05 * Q * Q), Q < 0.0 ? High * (0.45 + 0.55 * FMath::Cos(A)) : High * 0.45 * (1.0 - Q * 1.42)));
				R.Add(0.30 + 0.26 * FMath::Sin(UE_DOUBLE_PI * FMath::Min(1.0, T * 1.25 + 0.05)));
			}
			Tube(G, Way, R, 9, Rock, Ivory, 0.3f);
		}
		Reform(G, First, FirstI, 0.14, 0.8, Seed);
	}

	/** Its owner. Something still burns in there */
	void Skull(double K, int32 Seed, EBellyWorld W, FBellyGeo& G, FBellyGeo& Lamp)
	{
		const int32 First = G.V.Num(), FirstI = G.I.Num();
		Globe(G, FVector(0, 0, 0.44) * K, FVector(0.40, 0.37, 0.36) * K, Rock, Ivory, Straight, 30);
		for (const double S : { -1.0, 1.0 }) Globe(G, FVector(0.16, S * 0.24, 0.26) * K, FVector(0.16, 0.12, 0.14) * K, Rock, Ivory, Straight, 14);
		// a beak, open: it was surprised
		FPath Up, Low;
		TArray<double> R0, R1;
		for (int32 i = 0; i <= 8; ++i)
		{
			const double T = i / 8.0;
			Up.Add(FVector(0.24 + 0.66 * T, 0, 0.40 - 0.10 * T * T - 0.05 * T) * K);
			R0.Add(K * (0.185 * (1.0 - T) + 0.012));
			Low.Add(FVector(0.20 + 0.52 * T, 0, 0.17 - 0.10 * T) * K);
			R1.Add(K * (0.115 * (1.0 - T) + 0.010));
		}
		Tube(G, Up, R0, 12, Rock, Ivory * FLinearColor(0.95f, 0.80f, 0.58f), 0.2f);
		Tube(G, Low, R1, 10, Rock, Ivory * FLinearColor(0.95f, 0.80f, 0.58f), 0.2f);
		Reform(G, First, FirstI, K * 0.030, K * 0.16, Seed);
		const FLinearColor Glow = W == EBellyWorld::Fire ? FLinearColor(1.f, 0.30f, 0.03f) : Gem(W, 0);
		for (const double S : { -1.0, 1.0 })
		{
			const FVector At = FVector(0.265, S * 0.185, 0.52) * K;
			Globe(G, At, FVector(0.100, 0.095, 0.105) * K, Paint, Coal * 0.4f, Straight, 14);
			Globe(Lamp, At + FVector(0.062, S * 0.016, 0.0) * K, FVector(0.048, 0.048, 0.048) * K, EBellyLook::Lamp, Glow * 2.2f, Straight, 10);
		}
	}

	/** A bowl, and in it a fire that nobody had to light */
	void Torch(double K, int32 Seed, EBellyWorld W, FBellyGeo& G)
	{
		const FLinearColor C = BellyMesh::Stone(W) * 1.5f;
		Tower(G, FVector(0, 0, -3.0), 0.66 * K, 0.38 * K, 3.0 + 2.0 * K, Rock, C, false, 8);
		Tower(G, FVector(0, 0, 2.0 * K), 0.40 * K, 1.05 * K, 0.72 * K, Rock, C, false, 10);
		Tower(G, FVector(0, 0, 2.72 * K), 1.05 * K, 0.92 * K, 0.10 * K, Rock, C, false, 10);
		for (int32 i = 0; i < 7; ++i)
		{
			const double A = UE_DOUBLE_TWO_PI * i / 6.0, Far = i < 6 ? 0.46 * K : 0.0, High = K * (i < 6 ? 0.9 + 1.0 * Dice(Seed, i) : 2.5), Turn = 0.35 * K * (Dice(Seed, i + 9) - 0.5);
			FPath Way;
			TArray<double> R;
			for (int32 k = 0; k <= 6; ++k)
			{
				const double T = k / 6.0;
				Way.Add(FVector(FMath::Cos(A) * Far * (1.0 - 0.75 * T) + Turn * FMath::Sin(T * 4.0), FMath::Sin(A) * Far * (1.0 - 0.75 * T) + Turn * FMath::Cos(T * 5.0), 2.66 * K + High * T));
				R.Add(K * (i < 6 ? 0.34 : 0.46) * FMath::Sin(UE_DOUBLE_PI * (0.30 + 0.70 * T)) + 0.01);
			}
			Tube(G, Way, R, 9, EBellyLook::Lava, FLinearColor(0.7f, 0.f, 0.f), 3.5f + (float)(i % 3), 1.f, 0.62f);
		}
	}

	/** Some of them have been standing for a long time. Some not any more */
	void Column(double High, int32 Seed, const FLinearColor& C, bool bWhole, FBellyGeo& G)
	{
		const double R = High * 0.080;
		const bool bBroken = !bWhole && Dice(Seed, 1) < 0.45;
		const double H = bBroken ? High * (0.26 + 0.42 * Dice(Seed, 2)) : High * 0.88;
		G.Box(FVector(0, 0, -1.2), Straight, FVector(R * 1.6, R * 1.6, 1.2 + R * 0.4), Rock, C, 0.9f);
		const int32 Drums = FMath::Max(1, FMath::RoundToInt32(H / (High * 0.17)));
		for (int32 i = 0; i < Drums; ++i)
		{
			const double T0 = (double)i / Drums * H / High, T1 = (i + 0.975) / Drums * H / High;
			Tower(G, FVector(R * 0.10 * (Dice(Seed, i + 20) - 0.5), R * 0.10 * (Dice(Seed, i + 30) - 0.5), R * 0.4 + High * T0), R * (1.0 - 0.20 * T0), R * (1.0 - 0.20 * T1), High * (T1 - T0), Rock, C * (0.86f + 0.28f * (float)Dice(Seed, i + 40)), true, 16);
		}
		if (!bBroken)
		{
			Tower(G, FVector(0, 0, R * 0.4 + H), R * 0.82, R * 1.35, R * 0.75, Rock, C, false, 16);
			G.Box(FVector(0, 0, R * 1.35 + H), Straight, FVector(R * 1.5, R * 1.5, R * 0.22), Rock, C, 0.9f);
			return;
		}
		// the rest of it lies beside
		const double A = UE_DOUBLE_TWO_PI * Dice(Seed, 3);
		FBellyGeo T;
		Tower(T, FVector::ZeroVector, R * 0.95, R * 0.88, High * 0.26, Rock, C, true, 16);
		T.Move(FQuat(FVector::UpVector, A) * FQuat(FVector(0, 1, 0), 1.50), FVector(FMath::Cos(A) * R * 2.2, FMath::Sin(A) * R * 2.2, R * 0.62));
		G.Append(T);
	}

	/** For the god of fish. Wide: across the front */
	void Temple(double Wide, int32 Seed, const FLinearColor& C, FBellyGeo& G, FBellyGeo& Lamp)
	{
		const double Y = Wide * 0.5, X = Wide * 0.80, H = Wide * 0.42, Z = 1.35;
		for (int32 i = 0; i < 3; ++i) G.Box(FVector(0, 0, Z - 0.45 * (i + 1) - 1.6), Straight, FVector(X + 1.4 + i * 0.75, Y + 1.4 + i * 0.75, 1.6 + 0.45), Rock, C * (0.95f - 0.08f * i), 1.f);
		int32 n = 0;
		const auto Put = [&](double Px, double Py, bool bWhole) { FBellyGeo T; Column(H, Seed * 13 + ++n, C, bWhole, T); T.Move(Straight, FVector(Px, Py, Z)); G.Append(T); };
		for (int32 i = 0; i < 6; ++i) { const double P = Y * (2.0 * i / 5.0 - 1.0); Put(X, P, true); Put(-X, P, false); }
		for (int32 i = 1; i < 8; ++i) for (const double S : { -1.0, 1.0 }) Put(X * (1.0 - 2.0 * i / 8.0), S * Y, i < 3);
		// what is left of the roof
		const double T0 = Z + H * 1.02, Q = Y + 1.2, Peak = Wide * 0.17;
		G.Box(FVector(X, 0, T0 + 0.55), Straight, FVector(0.95, Q, 0.55), Rock, C, 0.9f);
		for (const double S : { -1.0, 1.0 }) G.Box(FVector(X * 0.74, S * Y, T0 + 0.55), Straight, FVector(X * 0.26, 0.95, 0.55), Rock, C, 0.9f);
		const auto P = [&](double Px, double Py, double Pz) { return FVector(Px, Py, T0 + 1.1 + Pz); };
		const FVector In(X, 0, T0 + 1.1 + Peak * 0.3);
		for (const double S : { -1.0, 1.0 })
		{
			const double Px = X + S * 0.85;
			Plate(G, P(Px, -Q, 0), P(Px, Q, 0), P(Px, 0, Peak), P(Px, 0, Peak), In, Rock, C, 0.9f);
			Plate(G, P(X - 0.85, S * Q, 0), P(X + 0.85, S * Q, 0), P(X + 0.85, 0, Peak), P(X - 0.85, 0, Peak), In, Rock, C, 0.9f);
		}
		Globe(G, P(X + 0.95, 0, Peak * 0.36), FVector(0.25, Peak * 0.42, Peak * 0.20), Paint, Gold, Straight, 14);
		// and there it is, still shining
		const FVector F(0, 0, Z + 2.9);
		G.Box(FVector(0, 0, Z + 0.7), Straight, FVector(1.5, 1.5, 0.9), Rock, C, 0.9f);
		Globe(Lamp, F, FVector(0.55, 1.7, 0.85), EBellyLook::Lamp, FLinearColor(1.f, 0.62f, 0.16f) * 1.3f, Straight, 16);
		for (const double S : { -1.0, 1.0 }) Globe(Lamp, F + FVector(0, -1.95, S * 0.45), FVector(0.15, 0.62, 0.34), EBellyLook::Lamp, FLinearColor(1.f, 0.62f, 0.16f) * 1.3f, FQuat(FVector::ForwardVector, -S * 0.8), 10);
	}

	/** Two columns and what they carried, over the road */
	void Pylon(double Half, int32 Seed, const FLinearColor& C, FBellyGeo& G)
	{
		const double H = 9.6;
		const bool bWhole = Dice(Seed, 5) < 0.72;
		for (const double S : { -1.0, 1.0 }) { FBellyGeo T; Column(H, Seed * 7 + (S > 0.0 ? 1 : 0), C, bWhole || S < 0.0, T); T.Move(Straight, FVector(0, S * (Half + 1.6), -0.4)); G.Append(T); }
		if (!bWhole) return;
		const int32 First = G.V.Num(), FirstI = G.I.Num();
		constexpr int32 Parts = 7;
		for (int32 i = 0; i < Parts; ++i) G.Box(FVector(0, (Half + 2.9) * (2.0 * (i + 0.5) / Parts - 1.0), H + 0.45), Straight, FVector(1.0, (Half + 2.9) / Parts * 0.985, 0.62), Rock, C * (0.88f + 0.24f * (float)Dice(Seed, i + 60)), 1.f);
		Reform(G, First, FirstI, 0.05, 1.0, Seed);
		G.Box(FVector(0, 0, H + 1.22), Straight, FVector(1.3, Half + 3.25, 0.16), Rock, C, 1.f);
	}

	/** She had a good time until somebody said that ice is only water. Long: from end to end */
	void Ship(double Long, int32 Seed, EBellyWorld W, FBellyGeo& All, FBellyGeo& Lamps)
	{
		const FLinearColor Wood(0.170f, 0.094f, 0.050f), Dark(0.030f, 0.020f, 0.015f), Cloth = W == EBellyWorld::Deep ? FLinearColor(0.16f, 0.24f, 0.19f) : FLinearColor(0.46f, 0.42f, 0.34f);
		FBellyGeo G, Lamp;
		constexpr int32 Slices = 20, Planks = 9;
		const double Beam = Long * 0.135, Deep = Long * 0.17;
		// the hull: K along (0 stern, 1 bow), U up along a rib (0 keel, 1 rail)
		const auto Hull = [&](double K, double S, double U, double In = 0.0)
		{
			const double Full = K < 0.62 ? 0.74 + 0.26 * FMath::Sin(UE_DOUBLE_HALF_PI * K / 0.62) : FMath::Sqrt(FMath::Max(0.0, 1.0 - FMath::Square((K - 0.62) / 0.385))), Sheer = Deep * (0.10 + 0.42 * FMath::Square(2.0 * K - 0.92));
			return FVector(Long * (K - 0.5) + U * Long * (K > 0.62 ? 0.11 * (K - 0.62) / 0.38 : -0.05 * (1.0 - K / 0.62)), S * FMath::Max(0.0, Beam * Full * FMath::Pow(U, 0.40) * (1.0 - 0.10 * U) - In), (Deep + Sheer) * U);
		};
		for (int32 i = 0; i < Slices; ++i) for (const double S : { -1.0, 1.0 }) for (int32 u = 0; u < Planks; ++u)
		{
			const double K0 = (double)i / Slices, K1 = (i + 1.0) / Slices, U0 = (double)u / Planks, U1 = (u + 0.95) / Planks;
			const FVector Mid = Hull((K0 + K1) * 0.5, 0, 0.6);
			// the dark inside, and planks on it. Some are gone
			Plate(G, Hull(K0, S, U0, 0.22), Hull(K1, S, U0, 0.22), Hull(K1, S, U1, 0.22), Hull(K0, S, U1, 0.22), Mid, Paint, Dark);
			const int32 Id = i / 2 * 40 + u + (S > 0.0 ? 1000 : 0);
			if (u > 1 && Dice(Seed, Id) < 0.13) continue;
			const bool bStripe = u == Planks - 2;
			Plate(G, Hull(K0, S, U0), Hull(K1, S, U0), Hull(K1, S, U1), Hull(K0, S, U1), Mid, Paint, (bStripe ? FLinearColor(0.42f, 0.055f, 0.035f) : Wood) * (0.65f + 0.7f * (float)Dice(Seed + 1, Id)));
		}
		for (int32 i = 0; i < Slices; ++i)
		{
			const double K0 = (double)i / Slices, K1 = (i + 1.0) / Slices;
			if (Dice(Seed + 2, i) > 0.12) Plate(G, Hull(K0, -1, 0.86), Hull(K1, -1, 0.86), Hull(K1, 1, 0.86), Hull(K0, 1, 0.86), FVector(0, 0, -99), Paint, Wood * (0.8f + 0.5f * (float)Dice(Seed + 3, i)));
			for (const double S : { -1.0, 1.0 }) Stick(G, Hull(K0, S, 1.0), Hull(K1, S, 1.0), 0.17, Paint, Wood * 0.7f);
		}
		// ---- the stern: a cabin with windows, and whoever is in there has left the light on
		Plate(G, Hull(0, -1, 0.05), Hull(0, 1, 0.05), Hull(0, 1, 1.0), Hull(0, -1, 1.0), FVector::ZeroVector, Paint, Wood * 0.8f);
		const FVector Cabin = Hull(0.085, 0, 1.0) + FVector(0, 0, Deep * 0.15);
		G.Box(Cabin, Straight, FVector(Long * 0.085, Beam * 0.72, Deep * 0.22), Paint, Wood * 1.1f);
		G.Box(Cabin + FVector(0, 0, Deep * 0.24), Straight, FVector(Long * 0.095, Beam * 0.80, 0.12), Paint, Wood * 0.6f);
		for (int32 i = -1; i <= 1; ++i)
		{
			const FVector P = Cabin + FVector(-Long * 0.0855, i * Beam * 0.44, 0.0);
			G.Box(P, Straight, FVector(0.05, Beam * 0.17, Deep * 0.12), Paint, Gold);
			Lamp.Box(P - FVector(0.05, 0, 0), Straight, FVector(0.04, Beam * 0.13, Deep * 0.09), EBellyLook::Lamp, FLinearColor(1.f, 0.60f, 0.20f), 4.f + i);
			for (const double S : { -1.0, 1.0 }) Lamp.Box(Cabin + FVector(i * Long * 0.05, S * Beam * 0.725, 0.0), Straight, FVector(Long * 0.014, 0.05, Deep * 0.09), EBellyLook::Lamp, FLinearColor(1.f, 0.60f, 0.20f), 5.f + i);
		}
		// ---- masts, yards, and what is left of the sails
		for (int32 m = 0; m < 3; ++m)
		{
			static const double Where[3] = { 0.26, 0.50, 0.76 }, Tall[3] = { 0.44, 0.60, 0.50 };
			const FVector Foot = Hull(Where[m], 0, 0.80);
			const bool bBroken = m == (int32)(Dice(Seed, 7) * 2.99);
			const double H = Long * Tall[m] * (bBroken ? 0.42 : 1.0);
			Tube(G, { Foot, Foot + FVector(-0.01 * H, 0, H * 0.5), Foot + FVector(-0.03 * H, 0, H) }, { Long * 0.0115, Long * 0.0095, Long * 0.0060 }, 9, Paint, Wood * 0.8f);
			if (bBroken) { const FVector T = Foot + FVector(-0.03 * H, 0, H); Tube(G, { T + FVector(0, 0.2, -0.3), T + FVector(Long * 0.10, Beam * 1.6, -H * 0.42) }, { Long * 0.0078, Long * 0.0040 }, 8, Paint, Wood * 0.8f); }
			for (int32 y = 0; y < (bBroken ? 1 : 2); ++y)
			{
				const double Z = H * (bBroken ? 0.80 : y ? 0.93 : 0.60), Wide = Long * (y ? 0.105 : 0.150), Drop = H * (bBroken ? 0.5 : y ? 0.27 : 0.40);
				const FVector At = Foot + FVector(0.25, 0, Z);
				Stick(G, At - FVector(0, Wide, 0), At + FVector(0, Wide, 0), Long * 0.0050, Paint, Wood * 0.7f);
				constexpr int32 Cx = 6, Cz = 4;
				const auto Sail = [&](int32 a, int32 b) { const double Q = 2.0 * a / Cx - 1.0, T = (double)b / Cz; return At + FVector(0.9 + Long * 0.035 * FMath::Sin(UE_DOUBLE_PI * T) * (1.0 - Q * Q * 0.5), Wide * Q * (1.0 - 0.06 * T), -Drop * T); };
				for (int32 a = 0; a < Cx; ++a) for (int32 b = 0; b < Cz; ++b)
				{
					if (Dice(Seed + m * 3 + y, a * 7 + b) < 0.10 + 0.17 * b) continue;
					const FLinearColor T = Cloth * (0.8f + 0.35f * (float)Dice(Seed + 9, a + b * 9));
					Rag(G, Sail(a, b), Sail(a + 1, b), Sail(a + 1, b + 1), T);
					Rag(G, Sail(a, b), Sail(a + 1, b + 1), Sail(a, b + 1), T);
				}
				// what has dripped from it, in the cold
				if (W != EBellyWorld::Deep) for (int32 k = 0; k < 9; ++k)
				{
					const FVector D = At + FVector(0, Wide * (2.0 * Dice(Seed + y, k + 60) - 1.0), 0);
					Tube(G, { D, D - FVector(0, 0, Long * (0.012 + 0.030 * Dice(Seed + m, k + 70))) }, { Long * 0.0052, 0.01 }, 6, EBellyLook::Cliff, White);
				}
			}
		}
		Tube(G, { Hull(1.0, 0, 0.96), Hull(1.0, 0, 1.0) + FVector(Long * 0.17, 0, Long * 0.075) }, { Long * 0.0085, Long * 0.0040 }, 8, Paint, Wood * 0.8f);
		for (const double S : { -1.0, 1.0 }) for (const double K : { 0.30, 0.44, 0.58, 0.72 }) { const FVector P = Hull(K, S, 0.66, -0.1); G.Box(P, Straight, FVector(Long * 0.011, 0.10, Long * 0.011), Paint, Dark); }
		// it lies as it was left: on its side, a little lower at the front
		const FQuat Lie = FQuat(FVector::ForwardVector, 0.30 + 0.12 * Dice(Seed, 8)) * FQuat(FVector(0, 1, 0), 0.10);
		G.Move(Lie, FVector(0, 0, -Deep * 0.30));
		Lamp.Move(Lie, FVector(0, 0, -Deep * 0.30));
		All.Append(G);
		Lamps.Append(Lamp);
	}

	/** Blocks of snow, and it is warm inside. R: how wide */
	void Igloo(double R, int32 Seed, FBellyGeo& G, FBellyGeo& Lamp)
	{
		const FLinearColor Ice1(0.70f, 0.82f, 0.95f);
		Globe(G, FVector::ZeroVector, FVector(R * 0.965, R * 0.965, R * 0.965), Paint, FLinearColor(0.10f, 0.24f, 0.42f), Straight, 22);
		constexpr int32 Rows = 7;
		for (int32 r = 0; r < Rows; ++r)
		{
			const double B0 = UE_DOUBLE_HALF_PI * r / Rows, B1 = UE_DOUBLE_HALF_PI * (r + 0.93) / Rows;
			const int32 N = FMath::Max(5, (int32)(17 * FMath::Cos(B0)));
			for (int32 k = 0; k < N; ++k)
			{
				const double A0 = UE_DOUBLE_TWO_PI * (k + 0.5 * (r & 1)) / N, A1 = A0 + UE_DOUBLE_TWO_PI * 0.955 / N;
				const auto P = [&](double A, double B) { return FVector(FMath::Cos(A) * FMath::Cos(B), FMath::Sin(A) * FMath::Cos(B), FMath::Sin(B)) * R; };
				Plate(G, P(A0, B0), P(A1, B0), P(A1, B1), P(A0, B1), FVector::ZeroVector, Paint, Ice1 * (0.84f + 0.26f * (float)Dice(Seed + r, k)));
			}
		}
		// the way in
		constexpr int32 Parts = 7;
		const double W = R * 0.36, X0 = R * 0.70, X1 = R * 1.42;
		for (int32 k = 0; k < Parts; ++k)
		{
			const double A0 = UE_DOUBLE_PI * k / Parts, A1 = UE_DOUBLE_PI * (k + 0.95) / Parts;
			const auto P = [&](double X, double A, double K) { return FVector(X, -FMath::Cos(A) * W * K, FMath::Sin(A) * W * 1.15 * K); };
			for (int32 x = 0; x < 2; ++x) { const double Xa = FMath::Lerp(X0, X1, x * 0.5), Xb = FMath::Lerp(X0, X1, x * 0.5 + 0.48); Plate(G, P(Xa, A0, 1.0), P(Xb, A0, 1.0), P(Xb, A1, 1.0), P(Xa, A1, 1.0), FVector(X1, 0, 0), Paint, Ice1 * (0.84f + 0.26f * (float)Dice(Seed + 20 + x, k))); }
			Plate(G, P(X1, A0, 0.76), P(X1, UE_DOUBLE_PI * (k + 1) / Parts, 0.76), P(X1, UE_DOUBLE_PI * (k + 1) / Parts, 1.0), P(X1, A0, 1.0), FVector::ZeroVector, Paint, Ice1);
			Plate(G, P(X1, A0, 0.76), P(X0, A0, 0.76), P(X0, UE_DOUBLE_PI * (k + 1) / Parts, 0.76), P(X1, UE_DOUBLE_PI * (k + 1) / Parts, 0.76), FVector(X0, 0, 99), Paint, Ice1 * 0.6f);
			Plate(Lamp, P(X0 + 0.15, A0, 0.76), P(X0 + 0.15, UE_DOUBLE_PI * (k + 1) / Parts, 0.76), FVector(X0 + 0.15, 0, 0), FVector(X0 + 0.15, 0, 0), FVector::ZeroVector, EBellyLook::Lamp, FLinearColor(1.f, 0.55f, 0.18f) * 1.2f, 4.f + (float)(Seed % 5));
		}
	}

	/** An arm. There are seven more where this one comes from */
	void Arm(double Half, int32 Seed, FBellyGeo& G)
	{
		const FLinearColor Skin(0.62f, 0.07f, 0.13f), Pale(0.90f, 0.46f, 0.42f);
		const double S = Seed & 1 ? 1.0 : -1.0, W = Half + 3.4, High = 10.5 + 2.0 * Dice(Seed, 1);
		FPath Way;
		TArray<double> R;
		constexpr int32 N = 34;
		for (int32 i = 0; i <= N; ++i)
		{
			const double T = (double)i / N;
			FVector P;
			if (T < 0.62) { const double A = T / 0.62 * 1.72 - 0.15; P = FVector(0, W - (W + 1.0) * (1.0 - FMath::Cos(FMath::Max(0.0, A))) * 0.92, High * FMath::Sin(A)); }
			else
			{
				// the end rolls up, as they do when they think
				const double K = (T - 0.62) / 0.38, A = 1.57 + K * 6.6, Q = 2.35 * (1.0 - 0.80 * K);
				const FVector Hub(0, W - (W + 1.0) * (1.0 - FMath::Cos(1.57)) * 0.92, High - 2.35);
				P = Hub + FVector(0, -FMath::Cos(A) * -Q, FMath::Sin(A) * Q);
			}
			Way.Add(FVector(1.3 * FMath::Sin(T * 5.0 + Seed), S * P.Y, P.Z));
			R.Add(1.30 * FMath::Pow(1.0 - T, 0.75) + 0.10);
		}
		Tube(G, Way, R, 14, EBellyLook::Plant, Skin, 0.8f, 0.35f, 1.f);
		for (int32 i = 3; i < N - 2; ++i)
		{
			// suckers, on the side that holds on to things
			const FVector D = (Way[i + 1] - Way[i - 1]).GetSafeNormal(), In = FVector::CrossProduct(D, FVector::ForwardVector).GetSafeNormal() * (-S);
			for (const double X : { -0.42, 0.42 })
			{
				const FVector At = Way[i] + In * (R[i] * 0.86) + FVector(X * R[i], 0, 0);
				Globe(G, At, FVector(0.30, 0.30, 0.16) * R[i], EBellyLook::Plant, Pale, FRotationMatrix::MakeFromZX(In, FVector::ForwardVector).ToQuat(), 8);
			}
		}
	}

	/** And this is who it belongs to. It only wants to watch */
	void Squid(double K, int32 Seed, FBellyGeo& G, FBellyGeo& Lamp)
	{
		const FLinearColor Skin(0.62f, 0.07f, 0.13f), Pale(0.90f, 0.46f, 0.42f);
		Tube(G, { FVector(0.10, 0, 0.06) * K, FVector(0.04, 0, 0.24) * K, FVector(-0.05, 0, 0.42) * K, FVector(-0.17, 0, 0.62) * K, FVector(-0.32, 0, 0.82) * K, FVector(-0.46, 0, 0.98) * K, FVector(-0.54, 0, 1.06) * K },
			{ 0.12 * K, 0.185 * K, 0.215 * K, 0.21 * K, 0.155 * K, 0.07 * K, 0.004 * K }, 24, EBellyLook::Plant, Skin, 0.6f, 0.45f, 1.f);
		for (const double S : { -1.0, 1.0 })
		{
			Globe(G, FVector(-0.36, S * 0.17, 0.84) * K, FVector(0.03, 0.19, 0.13) * K, EBellyLook::Plant, Skin, FQuat(FVector::ForwardVector, S * 0.5) * FQuat(FVector(0, 1, 0), -0.8), 14);
			const FVector Eye = FVector(0.14, S * 0.135, 0.27) * K;
			Globe(G, Eye, FVector(0.085, 0.085, 0.095) * K, Paint, FLinearColor(0.92f, 0.88f, 0.70f), Straight, 18);
			Globe(Lamp, Eye + FVector(0.036, S * 0.010, 0.0) * K, FVector(0.060, 0.060, 0.066) * K, EBellyLook::Lamp, FLinearColor(1.f, 0.72f, 0.10f) * 0.8f, Straight, 16);
			G.Box(Eye + FVector(0.098, S * 0.026, 0.0) * K, FQuat(FVector::UpVector, S * 0.25), FVector(0.006, 0.016, 0.050) * K, Paint, Coal);
		}
		for (int32 i = 0; i < 9; ++i)
		{
			const double A = 0.35 + (UE_DOUBLE_TWO_PI - 0.7) * i / 8.0 + 0.2 * (Dice(Seed, i) - 0.5), Long = K * (0.7 + 0.5 * Dice(Seed, i + 10)), Curl = Dice(Seed, i + 20) - 0.5;
			FPath Way;
			TArray<double> R;
			for (int32 k = 0; k <= 16; ++k)
			{
				const double T = k / 16.0, B = A + Curl * 2.4 * T * T;
				Way.Add(FVector(0.05, 0, 0.09) * K + FVector(FMath::Cos(B), FMath::Sin(B), 0.0) * (Long * T) + FVector(0, 0, K * (0.05 * FMath::Sin(T * 7.0 + i) * T + 0.20 * FMath::Pow(T, 6.0) - 0.05 * T)));
				R.Add(K * (0.062 * FMath::Pow(1.0 - T, 0.8) + 0.004));
			}
			Tube(G, Way, R, 10, EBellyLook::Plant, FMath::Lerp(Skin, Pale, 0.15f), 0.8f, 0.3f, 1.f);
		}
	}

	/** Two shells, and the reason why somebody will reach in */
	void Clam(double K, int32 Seed, FBellyGeo& G, FBellyGeo& Lamp)
	{
		const FLinearColor C = Dice(Seed, 1) < 0.5 ? FLinearColor(0.62f, 0.40f, 0.46f) : FLinearColor(0.50f, 0.42f, 0.62f);
		constexpr int32 Na = 30, Nt = 8;
		for (int32 s = 0; s < 2; ++s)
		{
			const FQuat Q(FVector(0, 1, 0), s ? -0.95 : 0.12);
			for (const double Skin1 : { -1.0, 1.0 })
			{
				const int32 First = G.V.Num();
				const FMore M = Painted(Skin1 * (s ? -1.0 : 1.0) > 0.0 ? FLinearColor(0.86f, 0.74f, 0.70f) : C);
				const auto P = [&](double A, double T) { const double Rib1 = 1.0 + 0.055 * FMath::Cos(A * 22.0) * T, R = K * T * Rib1 * (0.80 + 0.20 * FMath::Cos(A)); return FVector(FMath::Cos(A) * R - 0.06 * K, FMath::Sin(A) * R * 1.12, (s ? 1.0 : -1.0) * K * (0.30 * FMath::Sin(UE_DOUBLE_PI * FMath::Min(1.0, T * 0.62 + 0.20)) + 0.018 * FMath::Cos(A * 22.0) * T)); };
				for (int32 a = 0; a <= Na; ++a) for (int32 t = 0; t <= Nt; ++t)
				{
					const double A = FMath::Lerp(-1.45, 1.45, (double)a / Na), T = (double)t / Nt;
					const FVector Nm = FVector::CrossProduct(P(A + 0.01, T + 0.01) - P(A - 0.01, T + 0.01), P(A, T + 0.02) - P(A, T)).GetSafeNormal(1e-12, FVector::UpVector);
					const FVector N1 = (Nm.Z < 0.0 ? -Nm : Nm) * Skin1;
					G.Add(Q.RotateVector(P(A, T) + N1 * 0.02), Q.RotateVector(N1), Paint, M);
				}
				for (int32 a = 0; a < Na; ++a) for (int32 t = 0; t < Nt; ++t) { const int32 i = First + a * (Nt + 1) + t; G.Quad(i, i + 1, i + Nt + 2, i + Nt + 1); }
			}
		}
		Globe(Lamp, FVector(0.42, 0, 0.13) * K, FVector(0.15, 0.15, 0.15) * K, EBellyLook::Lamp, FLinearColor(0.75f, 0.92f, 1.f) * 1.2f, Straight, 18);
	}

	/** A stone chimney. Something comes out of it */
	void Vent(double High, int32 Seed, EBellyWorld W, FBellyGeo& G)
	{
		const int32 First = G.V.Num(), FirstI = G.I.Num();
		const FLinearColor C = BellyMesh::Stone(W) * 1.2f;
		for (int32 i = 0; i < 3; ++i)
		{
			const double A = i * 2.2 + Seed, H = High * (i ? 0.45 + 0.25 * Dice(Seed, i) : 1.0), R = High * (i ? 0.20 : 0.30);
			const FVector P = i ? FVector(FMath::Cos(A), FMath::Sin(A), 0.0) * (High * 0.40) : FVector::ZeroVector;
			Tube(G, { P - FVector(0, 0, 1.5), P, P + FVector(0.03 * H, 0, H * 0.45), P + FVector(0, 0.03 * H, H * 0.88), P + FVector(0, 0, H), P + FVector(0, 0, H * 0.9) }, { R * 1.5, R * 1.35, R * 0.72, R * 0.50, R * 0.40, R * 0.10 }, 12, Rock, C, 0.8f);
		}
		Reform(G, First, FirstI, High * 0.05, High * 0.16, Seed);
		if (W == EBellyWorld::Fire) Globe(G, FVector(0, 0, High * 0.93), FVector(0.105, 0.105, 0.04) * High, EBellyLook::Lava, FLinearColor(0.5f, 0.f, 0.f), Straight, 12);
	}

	/** Somebody very large, very calm, with both flippers wide open. High: without what it stands on */
	void Idol(double H, int32 Seed, EBellyWorld W, FBellyGeo& G, FBellyGeo& Lamp)
	{
		const bool bIce = W == EBellyWorld::Cave || W == EBellyWorld::Snow;
		const FLinearColor Dress = bIce ? FLinearColor(0.10f, 0.42f, 0.80f) : W == EBellyWorld::Fire ? FLinearColor(0.045f, 0.040f, 0.045f) : Marble * 0.75f, Belly = bIce ? FLinearColor(0.55f, 0.86f, 1.f) : W == EBellyWorld::Fire ? FLinearColor(0.26f, 0.22f, 0.21f) : Marble * 1.3f;
		const EBellyLook Look = bIce ? EBellyLook::Crystal : Rock;
		const float Shine = bIce ? 0.45f : 0.8f;
		for (int32 i = 0; i < 2; ++i) Tower(G, FVector(0, 0, i ? H * 0.03 : -H * 0.12), H * (i ? 0.24 : 0.30), H * (i ? 0.23 : 0.28), i ? H * 0.05 : H * 0.15, Rock, bIce ? FLinearColor(0.30f, 0.42f, 0.55f) : Marble * 0.8f, true, 28);
		const FVector Up(0, 0, H * 0.08);
		const auto P = [&](double X, double Y, double Z) { return FVector(X, Y, Z) * H + Up; };
		Globe(G, P(0, 0, 0.32), FVector(0.185, 0.205, 0.32) * H, Look, Dress, Straight, 32);
		Globe(G, P(0.045, 0, 0.29), FVector(0.160, 0.165, 0.27) * H, Look, Belly, Straight, 30);
		Globe(G, P(0.01, 0, 0.72), FVector(0.135, 0.135, 0.130) * H, Look, Dress, Straight, 26);
		for (const double S : { -1.0, 1.0 })
		{
			Globe(G, P(0.055, S * 0.052, 0.735), FVector(0.088, 0.068, 0.082) * H, Look, Belly, Straight, 18);
			Globe(Lamp, P(0.133, S * 0.050, 0.750), FVector(0.016, 0.019, 0.022) * H, EBellyLook::Lamp, FLinearColor(1.f, 0.85f, 0.55f) * 1.5f, Straight, 10);
			// wide open
			const FQuat Q = FQuat(FVector::ForwardVector, -S * 0.12);
			Globe(G, P(0, S * 0.335, 0.50), FVector(0.045, 0.250, 0.075) * H, Look, Dress, Q, 20);
			Globe(G, P(0.09, S * 0.10, 0.015), FVector(0.13, 0.075, 0.030) * H, Look, bIce ? FLinearColor(0.95f, 0.45f, 0.08f) : Marble, Straight, 14);
		}
		Tube(G, { P(0.11, 0, 0.705), P(0.19, 0, 0.695), P(0.265, 0, 0.665) }, { 0.050 * H, 0.032 * H, 0.004 * H }, 14, Look, bIce ? FLinearColor(0.95f, 0.45f, 0.08f) : W == EBellyWorld::Fire ? FLinearColor(0.80f, 0.20f, 0.02f) : Gold, Shine);
	}
}

// ------------------------------------------------------------------------------------------------ the moon, and further up

namespace
{
	/** Turned on a lathe: how wide it is at which height. Every side can have a colour of its own */
	void Lathe(FBellyGeo& G, const FVector& At, const TArray<FVector2D>& Shape, int32 Sides, TFunctionRef<FLinearColor(double Angle, double Z)> Hue, EBellyLook Look = Paint)
	{
		for (int32 r = 0; r + 1 < Shape.Num(); ++r) for (int32 k = 0; k < Sides; ++k)
		{
			const FVector2D &P = Shape[r], &Q = Shape[r + 1], Slope = (Q - P).GetSafeNormal();
			const FMore M = Painted(Hue(UE_DOUBLE_TWO_PI * (k + 0.5) / Sides, (P.Y + Q.Y) * 0.5));
			int32 Id[4];
			for (int32 c = 0; c < 4; ++c)
			{
				const double A = UE_DOUBLE_TWO_PI * ((k + (c == 1 || c == 2 ? 1 : 0)) % Sides) / Sides;
				const FVector D(FMath::Cos(A), FMath::Sin(A), 0.0);
				const FVector2D& S = c > 1 ? Q : P;
				Id[c] = G.Add(At + D * S.X + FVector(0, 0, S.Y), (D * Slope.Y - FVector(0, 0, Slope.X)).GetSafeNormal(), Look, M);
			}
			G.Quad(Id[0], Id[1], Id[2], Id[3]);
		}
	}

	/** One small step for a penguin. All steps are small */
	void Lander(double K, int32 Seed, FBellyGeo& G, FBellyGeo& Lamp)
	{
		const FLinearColor Foil(0.86f, 0.46f, 0.08f), Grey(0.42f, 0.43f, 0.45f);
		const auto P = [&](double X, double Y, double Z) { return FVector(X, Y, Z) * K; };
		Lathe(G, P(0, 0, 0.24), { { 0.02 * K, 0.0 }, { 0.30 * K, 0.0 }, { 0.32 * K, 0.03 * K }, { 0.32 * K, 0.17 * K }, { 0.29 * K, 0.20 * K }, { 0.02 * K, 0.20 * K } }, 8, [&](double A, double) { return Foil * (0.75f + 0.5f * (float)Dice(Seed, (int32)(A * 10.0))); });
		Lathe(G, P(0, 0, 0.10), { { 0.11 * K, 0.0 }, { 0.05 * K, 0.14 * K } }, 16, [&](double, double) { return Coal; });
		for (int32 i = 0; i < 4; ++i)
		{
			const double A = UE_DOUBLE_HALF_PI * i + 0.785;
			const FVector D(FMath::Cos(A), FMath::Sin(A), 0.0), Foot = D * (0.52 * K);
			Stick(G, D * (0.30 * K) + P(0, 0, 0.42), Foot + P(0, 0, 0.03), 0.018 * K, Paint, Foil);
			for (const double S : { -1.0, 1.0 }) Stick(G, D * (0.27 * K) + FVector(-D.Y, D.X, 0) * (S * 0.12 * K) + P(0, 0, 0.26), Foot + P(0, 0, 0.14) - D * (0.06 * K), 0.010 * K, Paint, Grey);
			Tower(G, Foot, 0.075 * K, 0.055 * K, 0.025 * K, Paint, Foil, false, 12);
		}
		// where they live
		Lathe(G, P(0, 0, 0.44), { { 0.02 * K, 0.0 }, { 0.19 * K, 0.0 }, { 0.24 * K, 0.07 * K }, { 0.24 * K, 0.20 * K }, { 0.17 * K, 0.31 * K }, { 0.05 * K, 0.33 * K }, { 0.0, 0.33 * K } }, 9, [&](double A, double) { return (((int32)(A * 1.43)) & 1 ? White : Grey) * 0.95f; });
		for (const double S : { -1.0, 1.0 })
		{
			G.Box(P(0.205, S * 0.085, 0.63), FQuat(FVector(0, 1, 0), -0.4), P(0.02, 0.055, 0.055), Paint, Coal);
			Lamp.Box(P(0.224, S * 0.085, 0.632), FQuat(FVector(0, 1, 0), -0.4), P(0.004, 0.040, 0.040), EBellyLook::Lamp, FLinearColor(1.f, 0.80f, 0.42f), 5.f);
		}
		for (int32 i = 0; i < 9; ++i) Stick(G, P(0.34 + 0.012 * i, -0.06, 0.42 - 0.045 * i), P(0.34 + 0.012 * i, 0.06, 0.42 - 0.045 * i), 0.006 * K, Paint, Grey);
		Stick(G, P(0, 0, 0.76), P(0.05, 0.10, 1.02), 0.006 * K, Paint, Grey);
		Globe(G, P(0.05, 0.10, 1.02), P(0.05, 0.05, 0.02), Paint, White, FQuat(FVector::ForwardVector, 0.6), 12);
		Lamp.Box(P(0, 0, 0.785), Straight, P(0.014, 0.014, 0.014), EBellyLook::Fair, FLinearColor(1.f, 0.05f, 0.03f), 3.f);
	}

	/** The flag of a great nation: black, white, and a beak. Stiff: there is no wind */
	void Banner(double High, FBellyGeo& G)
	{
		const double W = High * 0.62, H = High * 0.40, Z0 = High * 0.56;
		Stick(G, FVector(0, 0, -2), FVector(0, 0, High), 0.045, Paint, White);
		Stick(G, FVector(0, 0, High * 0.965), FVector(0, W, High * 0.965), 0.03, Paint, White);
		constexpr int32 N = 9;
		const auto P = [&](double U, double T) { return FVector(0.07 * FMath::Sin(U * 11.0), W * U, Z0 + H * T); };
		for (int32 i = 0; i < N; ++i)
		{
			const double A = (double)i / N, B = (i + 1.0) / N;
			for (int32 k = 0; k < 2; ++k) { const FLinearColor C = k ? Coal : White; Rag(G, P(A, k * 0.5), P(B, k * 0.5), P(B, k * 0.5 + 0.5), C); Rag(G, P(A, k * 0.5), P(B, k * 0.5 + 0.5), P(A, k * 0.5 + 0.5), C); }
		}
		for (const double S : { -1.0, 1.0 })
		{
			const FVector O(S * 0.09, 0, 0);
			Rag(G, P(0.40, 0.56) + O, P(0.60, 0.56) + O, P(0.50, 0.22) + O, Orange);
			for (const double U : { 0.34, 0.66 }) Globe(G, P(U, 0.74) + O, FVector(0.02, W * 0.055, H * 0.085), Paint, White, Straight, 10);
		}
	}

	/** Fastest thing up here, until today */
	void Rover(double K, FBellyGeo& G, FBellyGeo& Lamp)
	{
		const auto P = [&](double X, double Y, double Z) { return FVector(X, Y, Z) * K; };
		G.Box(P(0, 0, 0.25), Straight, P(0.46, 0.20, 0.035), Paint, FLinearColor(0.45f, 0.46f, 0.48f));
		G.Box(P(-0.36, 0, 0.35), Straight, P(0.11, 0.18, 0.07), Paint, Gold);
		for (const double X : { -0.36, 0.36 }) for (const double S : { -1.0, 1.0 })
		{
			Globe(G, P(X, S * 0.29, 0.17), P(0.17, 0.07, 0.17), Paint, FLinearColor(0.16f, 0.16f, 0.17f), Straight, 16);
			Globe(G, P(X, S * 0.31, 0.17), P(0.08, 0.065, 0.08), Paint, White, Straight, 10);
			G.Box(P(X, S * 0.29, 0.36), Straight, P(0.18, 0.08, 0.012), Paint, Orange);
		}
		for (const double S : { -1.0, 1.0 })
		{
			G.Box(P(-0.03, S * 0.11, 0.33), Straight, P(0.09, 0.08, 0.02), Paint, Iron);
			G.Box(P(-0.13, S * 0.11, 0.45), FQuat(FVector(0, 1, 0), -0.2), P(0.015, 0.08, 0.13), Paint, Iron);
			Lamp.Box(P(0.475, S * 0.13, 0.27), Straight, P(0.012, 0.045, 0.03), EBellyLook::Lamp, FLinearColor(1.f, 0.92f, 0.75f) * 1.6f, 4.f);
		}
		Stick(G, P(0.36, 0, 0.28), P(0.36, 0, 0.92), 0.012 * K, Paint, White);
		Globe(G, P(0.36, 0, 0.94), P(0.17, 0.17, 0.05), Paint, FLinearColor(0.85f, 0.60f, 0.22f), FQuat(FVector(0, 1, 0), 0.7), 18);
	}

	/** Somebody lives here, and has a garden. R: how wide */
	void Dome(double R, int32 Seed, FBellyGeo& G, FBellyGeo& Lamp)
	{
		static const FLinearColor Lights[4] = { FLinearColor(1.f, 0.66f, 0.28f), FLinearColor(0.42f, 0.95f, 0.45f), FLinearColor(0.36f, 0.72f, 1.f), FLinearColor(1.f, 0.42f, 0.62f) };
		Lathe(G, FVector(0, 0, -2.5), { { R * 1.07, 0.0 }, { R * 1.07, 3.3 }, { R * 0.99, 3.7 }, { R * 0.90, 3.7 } }, 40, [&](double A, double) { return ((int32)(A * 6.366)) % 5 == 0 ? Orange : White * 0.9f; });
		constexpr int32 Nk = 24, Nr = 9;
		const int32 First = G.V.Num();
		FMore M = Painted(Lights[Seed & 3], 1.f);
		for (int32 r = 0; r <= Nr; ++r) for (int32 k = 0; k <= Nk; ++k)
		{
			const double A = UE_DOUBLE_TWO_PI * (k % Nk) / Nk, B = UE_DOUBLE_HALF_PI * r / Nr;
			const FVector D(FMath::Cos(A) * FMath::Cos(B), FMath::Sin(A) * FMath::Cos(B), FMath::Sin(B) * 0.86);
			M.A = FVector2D(k * 0.5, r * 0.5);
			G.Add(D * (R * 0.985) + FVector(0, 0, 1.0), FVector(D.X, D.Y, D.Z * 1.2).GetSafeNormal(), EBellyLook::Glass, M);
		}
		for (int32 r = 0; r < Nr; ++r) for (int32 k = 0; k < Nk; ++k) { const int32 a = First + r * (Nk + 1) + k; G.Quad(a, a + 1, a + Nk + 2, a + Nk + 1); }
		// the door, for those who can wait
		G.Box(FVector(R * 1.18, 0, 1.1), Straight, FVector(R * 0.16, 1.9, 1.7), Paint, White * 0.9f);
		G.Box(FVector(R * 1.18, 0, 2.9), Straight, FVector(R * 0.14, 1.7, 0.12), Paint, Orange);
		Lamp.Box(FVector(R * 1.345, 0, 1.0), Straight, FVector(0.03, 0.95, 1.2), EBellyLook::Lamp, FLinearColor(1.f, 0.72f, 0.36f), 5.f + (float)(Seed % 6));
		Lamp.Box(FVector(0, 0, R * 0.85 + 1.2), Straight, FVector(0.16, 0.16, 0.22), EBellyLook::Fair, FLinearColor(1.f, 0.05f, 0.03f), (float)(Seed % 12) + 1.f);
	}

	/** Listens whether somebody out there has fish. K: across */
	void Dish(double K, int32 Seed, FBellyGeo& G, FBellyGeo& Lamp)
	{
		const FLinearColor Grey(0.44f, 0.45f, 0.47f);
		const double High = K * 0.62;
		Tower(G, FVector(0, 0, -3), K * 0.24, K * 0.20, 3.0 + K * 0.10, Paint, White * 0.8f, true, 20);
		for (int32 i = 0; i < 6; ++i) { const double A = UE_DOUBLE_TWO_PI * i / 6; const FVector D(FMath::Cos(A), FMath::Sin(A), 0.0); Stick(G, D * (K * 0.18) + FVector(0, 0, K * 0.08), D * (K * 0.05) + FVector(0, 0, High), K * 0.012, Paint, Grey); }
		const FQuat Q(FVector(0, 1, 0), 0.62 + 0.3 * Dice(Seed, 1));
		const FVector Hub(0, 0, High);
		constexpr int32 Nr = 7, Nk = 36;
		for (const double S : { -1.0, 1.0 })
		{
			const int32 First = G.V.Num();
			for (int32 r = 0; r <= Nr; ++r) for (int32 k = 0; k <= Nk; ++k)
			{
				const double A = UE_DOUBLE_TWO_PI * (k % Nk) / Nk, T = (double)r / Nr;
				const FVector D(FMath::Cos(A), FMath::Sin(A), 0.0), N = (FVector(0, 0, 1) - D * (T * 0.72)).GetSafeNormal() * S;
				G.Add(Hub + Q.RotateVector(D * (K * 0.5 * T) + FVector(0, 0, K * 0.18 * T * T) + N * 0.06), Q.RotateVector(N), Paint, Painted(S > 0 ? (k % 6 == 0 && r % 2 ? Grey : White) : Grey * 0.7f));
			}
			for (int32 r = 0; r < Nr; ++r) for (int32 k = 0; k < Nk; ++k) { const int32 a = First + r * (Nk + 1) + k; G.Quad(a, a + 1, a + Nk + 2, a + Nk + 1); }
		}
		const FVector Tip = Hub + Q.RotateVector(FVector(0, 0, K * 0.42));
		for (int32 i = 0; i < 3; ++i) { const double A = UE_DOUBLE_TWO_PI * i / 3; Stick(G, Hub + Q.RotateVector(FVector(FMath::Cos(A) * K * 0.36, FMath::Sin(A) * K * 0.36, K * 0.095)), Tip, K * 0.007, Paint, Grey); }
		Globe(G, Tip, FVector(0.030, 0.030, 0.030) * K, Paint, Orange, Straight, 12);
		Lamp.Box(Tip + Q.RotateVector(FVector(0, 0, K * 0.035)), Q, FVector(0.010, 0.010, 0.010) * K, EBellyLook::Fair, FLinearColor(1.f, 0.05f, 0.03f), 2.f);
	}

	/** It has a beak because it needs a point. High: without the pad */
	void Rocket(double H, FBellyGeo& G, FBellyGeo& Lamp)
	{
		const double R = H * 0.105, Z = H * 0.13;
		const auto Hue = [&](double A, double Y) { const double Front = FMath::Cos(A), Edge = 0.30 + 0.55 * FMath::Square(FMath::Clamp((Y / H - 0.46) / 0.34, 0.0, 1.0)); return Y > H * 0.80 ? Coal : Front > Edge ? White : Coal; };
		Lathe(G, FVector(0, 0, Z), { { R * 0.62, 0.0 }, { R * 0.90, H * 0.04 }, { R * 1.10, H * 0.14 }, { R * 1.20, H * 0.26 }, { R * 1.18, H * 0.38 }, { R * 1.06, H * 0.50 }, { R * 0.92, H * 0.60 }, { R * 0.86, H * 0.68 }, { R * 0.80, H * 0.76 }, { R * 0.66, H * 0.83 }, { R * 0.44, H * 0.88 } }, 40, Hue);
		Lathe(G, FVector(0, 0, Z), { { R * 0.46, H * 0.88 }, { R * 0.30, H * 0.94 }, { R * 0.10, H * 0.99 }, { 0.0, H * 1.01 } }, 28, [&](double, double) { return Orange; });
		Lathe(G, FVector(0, 0, Z), { { R * 1.215, H * 0.225 }, { R * 1.225, H * 0.255 } }, 40, [&](double, double) { return Orange; });
		// eyes, that is: windows
		for (const double S : { -1.0, 1.0 })
		{
			const FQuat Q(FVector::UpVector, S * 0.52);
			const FVector D = Q.RotateVector(FVector::ForwardVector), P = D * (R * 0.83) + FVector(0, 0, Z + H * 0.735);
			Globe(G, P, FVector(0.10, 0.27, 0.30) * R, Paint, White, Q, 20);
			Globe(Lamp, P + D * (R * 0.06), FVector(0.08, 0.17, 0.20) * R, EBellyLook::Lamp, FLinearColor(0.45f, 0.85f, 1.f), Q, 16);
		}
		// flippers, and feet
		for (int32 i = 0; i < 4; ++i)
		{
			const FQuat Q(FVector::UpVector, UE_DOUBLE_HALF_PI * i + 0.785);
			const auto P = [&](double X, double Y, double Z1) { return Q.RotateVector(FVector(X * R, Y, 0)) + FVector(0, 0, H * Z1); };
			for (const double S : { -1.0, 1.0 }) { Plate(G, P(0.85, S * 0.16, 0.36), P(2.05, S * 0.10, 0.17), P(2.25, S * 0.10, 0.02), P(1.95, S * 0.10, 0.02), P(1.4, 0, 0.18), Paint, Orange); Plate(G, P(0.85, S * 0.16, 0.36), P(1.95, S * 0.10, 0.02), P(0.8, S * 0.16, 0.17), P(0.8, S * 0.16, 0.17), P(1.2, 0, 0.18), Paint, Orange); }
			Plate(G, P(0.85, -0.16, 0.36), P(0.85, 0.16, 0.36), P(2.05, 0.10, 0.17), P(2.05, -0.10, 0.17), P(1.0, 0, 0.1), Paint, Orange);
			Plate(G, P(2.05, -0.10, 0.17), P(2.05, 0.10, 0.17), P(2.25, 0.10, 0.02), P(2.25, -0.10, 0.02), P(1.0, 0, 0.1), Paint, Orange);
			Tower(G, P(0.42, 0, 0.055), R * 0.36, R * 0.18, H * 0.085, Paint, Iron, false, 14);
		}
		// ---- the pad, and what holds it so that it does not leave without a pilot
		Lathe(G, FVector(0, 0, -4), { { R * 4.2, 0.0 }, { R * 3.9, 4.6 }, { 0.0, 4.6 } }, 36, [&](double A, double) { return (int32)(A * 5.73) & 1 ? FLinearColor(0.40f, 0.40f, 0.41f) : FLinearColor(0.33f, 0.33f, 0.34f); });
		const FVector T0(-R * 2.9, 0, 0.5);
		const double W = R * 0.52, Top = H * 0.86;
		constexpr int32 Floors = 11;
		for (int32 f = 0; f <= Floors; ++f)
		{
			const double Z0 = Top * f / Floors, Z1 = Top * (f + 1) / Floors;
			const FLinearColor C = f & 1 ? White * 0.9f : FLinearColor(0.72f, 0.05f, 0.03f);
			for (int32 k = 0; k < 4; ++k)
			{
				const auto Corner = [&](int32 q) { return T0 + FVector(q == 0 || q == 3 ? W : -W, q < 2 ? W : -W, 0); };
				const FVector A = Corner(k), B = Corner((k + 1) % 4);
				Stick(G, A + FVector(0, 0, Z0), B + FVector(0, 0, Z0), 0.13, Paint, C);
				if (f == Floors) continue;
				Stick(G, A + FVector(0, 0, Z0), A + FVector(0, 0, Z1), 0.17, Paint, C);
				Stick(G, A + FVector(0, 0, Z0), B + FVector(0, 0, Z1), 0.08, Paint, C);
				if (k == 0) Lamp.Box(A + FVector(0.2, 0, Z0 + 0.4), Straight, FVector(0.14, 0.14, 0.22), EBellyLook::Lamp, FLinearColor(1.f, 0.62f, 0.25f) * 1.4f, 4.f + (float)f);
			}
			if (f == 5 || f == 9) { G.Box(T0 + FVector(R * 1.25, 0, Z0), Straight, FVector(R * 0.85, W * 0.45, 0.25), Paint, White * 0.9f); G.Box(T0 + FVector(R * 1.25, 0, Z0 + 1.3), Straight, FVector(R * 0.85, W * 0.45, 0.10), Paint, C); }
		}
		Lamp.Box(T0 + FVector(0, 0, Top + 1.2), Straight, FVector(0.35, 0.35, 0.6), EBellyLook::Fair, FLinearColor(1.f, 0.05f, 0.03f), 1.f);
	}

	/** So it was true all the time */
	void Cheese(double K, int32 Seed, FBellyGeo& G)
	{
		const FLinearColor C(0.92f, 0.55f, 0.07f), Hole(0.55f, 0.27f, 0.02f), Rind(0.80f, 0.32f, 0.03f);
		const auto P = [&](double X, double Y, double Z) { return FVector(X, Y, Z) * K; };
		const FVector In = P(0, 0, 0.2);
		const FVector2D T(0.62, 0.0), B0(-0.42, -0.40), B1(-0.42, 0.40);
		const auto At = [&](const FVector2D& Q, double Z) { return P(Q.X, Q.Y, Z); };
		Plate(G, At(T, 0.46), At(B0, 0.46), At(B1, 0.46), At(B1, 0.46), In, Paint, C);
		Plate(G, At(T, -0.15), At(B0, -0.15), At(B0, 0.46), At(T, 0.46), In, Paint, C);
		Plate(G, At(T, -0.15), At(B1, -0.15), At(B1, 0.46), At(T, 0.46), In, Paint, C);
		Plate(G, At(B0, -0.15), At(B1, -0.15), At(B1, 0.46), At(B0, 0.46), In, Paint, Rind);
		for (const double S : { -1.0, 1.0 }) for (int32 i = 0; i < 6; ++i)
		{
			const double U = 0.12 + 0.72 * Dice(Seed, i + (S > 0 ? 10 : 0)), R = 0.035 + 0.055 * Dice(Seed, i + 20);
			const FVector2D Q = FMath::Lerp(T, S > 0 ? B1 : B0, U);
			const FVector Out = FVector(0.38, S * 0.92, 0.0).GetSafeNormal();
			Globe(G, At(Q, 0.05 + 0.33 * Dice(Seed, i + 30)), FVector(0.012, R, R) * K, Paint, Hole, FRotationMatrix::MakeFromXZ(Out, FVector::UpVector).ToQuat(), 14);
		}
		for (int32 i = 0; i < 5; ++i) { const double X = 0.30 - 0.60 * Dice(Seed, i + 40), R = 0.04 + 0.05 * Dice(Seed, i + 60); Globe(G, P(X, (0.55 - X) * 0.62 * (Dice(Seed, i + 50) - 0.5), 0.46), FVector(R, R, 0.012) * K, Paint, Hole, Straight, 14); }
	}

	/** Blue panels that look for the sun */
	void Solar(double K, FBellyGeo& G)
	{
		Stick(G, FVector(0, 0, -1.5), FVector(0, 0, K * 0.55), 0.07, Paint, White);
		const FQuat Q(FVector(0, 1, 0), -0.75);
		G.Box(FVector(0, 0, K * 0.58), Q, FVector(K * 0.34, K * 0.72, 0.05), Paint, FLinearColor(0.30f, 0.31f, 0.34f));
		for (int32 x = -1; x <= 1; ++x) for (int32 y = -3; y <= 3; ++y) G.Box(FVector(0, 0, K * 0.58) + Q.RotateVector(FVector(x * K * 0.215, y * K * 0.200, 0.045)), Q, FVector(K * 0.098, K * 0.090, 0.03), EBellyLook::Glass, FLinearColor(0.03f, 0.10f, 0.42f), 0.25f);
	}

	/** Please wipe your feet. Over the road, across Y */
	void Pearl(double Half, int32 Seed, FBellyGeo& G, FBellyGeo& Lamp)
	{
		const double W = Half + 1.7, H = 9.5;
		for (const double S : { -1.0, 1.0 })
		{
			FBellyGeo T;
			Column(H, Seed * 3 + (S > 0 ? 1 : 0), FLinearColor(0.86f, 0.84f, 0.80f), true, T);
			T.Move(Straight, FVector(0, S * W, 0));
			G.Append(T);
			Globe(G, FVector(0, S * W, H + 0.95), FVector(0.75, 0.75, 0.75), Paint, Gold, Straight, 18);
			// clouds at their feet
			for (int32 i = 0; i < 7; ++i) { const double A = UE_DOUBLE_TWO_PI * i / 7 + S, R = 0.9 + 0.7 * Dice(Seed, i + (S > 0 ? 20 : 0)); Globe(G, FVector(FMath::Cos(A) * 1.7, S * (W + 0.9) + FMath::Sin(A) * 1.0, -0.5 + 0.35 * R), FVector(R, R, R * 0.8), EBellyLook::Snow, White, Straight, 14); }
			// a wing of the gate, wide open
			const FQuat Q(FVector::UpVector, S * 0.55);
			for (int32 i = 0; i < 9; ++i)
			{
				const double U = (i + 0.5) / 9.0, Tall = H * (0.62 + 0.24 * FMath::Sin(UE_DOUBLE_HALF_PI * U));
				const FVector P = FVector(0, S * W, 0) + Q.RotateVector(FVector(0.0, S * (0.9 + 4.2 * U), 0.0));
				Stick(G, P + FVector(0, 0, -0.5), P + FVector(0, 0, Tall), 0.065, Paint, Gold);
				Globe(G, P + FVector(0, 0, Tall + 0.12), FVector(0.13, 0.13, 0.22), Paint, Gold, Straight, 8);
			}
			for (const double Z : { 0.9, 3.4, 5.6 }) Stick(G, FVector(0, S * W, Z) + Q.RotateVector(FVector(0, S * 0.8, 0)), FVector(0, S * W, Z) + Q.RotateVector(FVector(0, S * 5.2, 0)), 0.09, Paint, Gold);
		}
		// what spans it, and it shines
		FPath Way;
		TArray<double> R;
		for (int32 i = 0; i <= 20; ++i) { const double A = UE_DOUBLE_PI * i / 20.0; Way.Add(FVector(0, -FMath::Cos(A) * W, H + 1.2 + 2.6 * FMath::Sin(A))); R.Add(0.20); }
		Tube(G, Way, R, 9, Paint, Gold);
		for (int32 i = 1; i < 20; ++i) for (const double S : { -1.0, 1.0 }) Lamp.Box(Way[i] + FVector(S * 0.24, 0, 0.0), Straight, FVector(0.08, 0.11, 0.11), EBellyLook::Fair, FLinearColor(1.f, 0.86f, 0.52f), (float)i + 1.f);
	}

	/** To be flown through. Around X */
	void Hoop(double R, int32 Seed, EBellyWorld W, FBellyGeo& G, FBellyGeo& Lamp)
	{
		G.Ring(R, 0.26, Paint, White, 48);
		G.Ring(R - 0.42, 0.10, Paint, Gold, 48);
		const FLinearColor C = Gem(W, Seed);
		constexpr int32 N = 44;
		for (int32 i = 0; i < N; ++i)
		{
			const double A = UE_DOUBLE_TWO_PI * i / N;
			for (const double S : { -1.0, 1.0 }) Lamp.Box(FVector(S * 0.27, FMath::Cos(A) * R, FMath::Sin(A) * R), FQuat(FVector::ForwardVector, A), FVector(0.07, 0.16, 0.16), EBellyLook::Fair, C, (float)(i % 22) + 1.f);
		}
	}
}

bool BellyMesh::Sights(const FString& Kind, double Size, int32 Seed, EBellyWorld World, FBellyGeo& G, FBellyGeo& Lamp)
{
	const FLinearColor Old = World == EBellyWorld::Deep ? FLinearColor(0.46f, 0.47f, 0.40f) : Marble * 1.25f;
	if (Kind == TEXT("gems")) Gems(Size, Seed, World, G);
	else if (Kind == TEXT("fangs")) Fangs(Size, Seed, World, G);
	else if (Kind == TEXT("bow")) Bow(Size, Seed, World, G);
	else if (Kind == TEXT("bones")) Bones(Size, Seed, G);
	else if (Kind == TEXT("skull")) Skull(Size, Seed, World, G, Lamp);
	else if (Kind == TEXT("torch")) Torch(Size, Seed, World, G);
	else if (Kind == TEXT("column")) Column(Size, Seed, Old, false, G);
	else if (Kind == TEXT("temple")) Temple(Size, Seed, Old, G, Lamp);
	else if (Kind == TEXT("pylon")) Pylon(Size, Seed, Old, G);
	else if (Kind == TEXT("ship")) Ship(Size, Seed, World, G, Lamp);
	else if (Kind == TEXT("igloo")) Igloo(Size, Seed, G, Lamp);
	else if (Kind == TEXT("arm")) Arm(Size, Seed, G);
	else if (Kind == TEXT("squid")) Squid(Size, Seed, G, Lamp);
	else if (Kind == TEXT("clam")) Clam(Size, Seed, G, Lamp);
	else if (Kind == TEXT("vent")) Vent(Size, Seed, World, G);
	else if (Kind == TEXT("idol")) Idol(Size, Seed, World, G, Lamp);
	else if (Kind == TEXT("lander")) Lander(Size, Seed, G, Lamp);
	else if (Kind == TEXT("banner")) Banner(Size, G);
	else if (Kind == TEXT("rover")) Rover(Size, G, Lamp);
	else if (Kind == TEXT("dome")) Dome(Size, Seed, G, Lamp);
	else if (Kind == TEXT("dish")) Dish(Size, Seed, G, Lamp);
	else if (Kind == TEXT("rocket")) Rocket(Size, G, Lamp);
	else if (Kind == TEXT("monolith")) G.Box(FVector(0, 0, Size * 0.45), Straight, FVector(Size / 18.0, Size * 4.0 / 18.0, Size * 0.5), Paint, FLinearColor(0.006f, 0.006f, 0.008f));
	else if (Kind == TEXT("cheese")) Cheese(Size, Seed, G);
	else if (Kind == TEXT("solar")) Solar(Size, G);
	else if (Kind == TEXT("pearl")) Pearl(Size, Seed, G, Lamp);
	else if (Kind == TEXT("hoop")) Hoop(Size, Seed, World, G, Lamp);
	else return false;
	return true;
}
