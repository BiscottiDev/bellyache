// What those five places have that no circuit in the snow has: sunbeams in a cave and in the sea, northern lights one can drive
// through, and whoever lives there.
#include "Belly/BellyStage.h"

#include "Audio/TipSound.h"
#include "Belly/BellyGame.h"
#include "Belly/BellyMesh.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Tip.h"
#include "View/TipAssets.h"
#include "View/TipFx.h"
#include "View/TipModel.h"
#include "View/TipSky.h"

namespace
{
	constexpr double Cm = 100.0;
	double Dice(int32 Seed, int32 i) { const double S1 = FMath::Sin(Seed * 78.233 + i * 12.9898) * 43758.5453; return S1 - FMath::FloorToDouble(S1); }

	/** A barrel that says where a beam may be seen: one metre wide, one metre long, from 0 downwards */
	void Barrel(FBellyGeo& G)
	{
		constexpr int32 K = 26;
		constexpr double Wide = 1.06;
		int32 Id[2][K + 1];
		for (int32 r = 0; r < 2; ++r) for (int32 k = 0; k <= K; ++k)
		{
			const double A = UE_DOUBLE_TWO_PI * (k % K) / K;
			const FVector D(FMath::Cos(A), FMath::Sin(A), 0.0);
			Id[r][k] = G.Add(D * Wide + FVector(0, 0, -(double)r), D, EBellyLook::Paint);
		}
		for (int32 k = 0; k < K; ++k) G.Quad(Id[0][k], Id[0][k + 1], Id[1][k + 1], Id[1][k]);
		for (int32 r = 0; r < 2; ++r)
		{
			const FVector N(0, 0, r ? -1 : 1);
			const int32 Mid = G.Add(FVector(0, 0, -(double)r), N, EBellyLook::Paint);
			TArray<int32> Edge;
			for (int32 k = 0; k <= K; ++k) { const double A = UE_DOUBLE_TWO_PI * (k % K) / K; Edge.Add(G.Add(FVector(FMath::Cos(A) * Wide, FMath::Sin(A) * Wide, -(double)r), N, EBellyLook::Paint)); }
			for (int32 k = 0; k < K; ++k) G.Tri(Mid, Edge[k], Edge[k + 1]);
		}
	}

	/** A curtain that hangs along a way. Id: every one has its own rays */
	void Hang(const TArray<FVector>& Way, double Tall, int32 Id, FBellyGeo& G)
	{
		constexpr int32 Up = 5;
		const int32 M = Way.Num();
		double Along = 1000.0 * Dice(Id, 7);
		for (int32 i = 0; i < M; ++i)
		{
			if (i) Along += FVector::Dist2D(Way[i], Way[i - 1]);
			const FVector D = Way[FMath::Min(M - 1, i + 1)] - Way[FMath::Max(0, i - 1)], N = FVector(-D.Y, D.X, 0.0).GetSafeNormal();
			const double Ends = FMath::Min(1.0, FMath::Min(i, M - 1 - i) / (M * 0.22)), High = Tall * (0.72 + 0.28 * FMath::Sin(Along * 0.0083 + Id));
			for (int32 k = 0; k <= Up; ++k)
			{
				const double T = FMath::Square((double)k / Up) * 0.6 + 0.4 * k / Up;
				FBellyGeo::FMore More;
				More.A = FVector2D(Along, T);
				More.B = FVector2D(High, Id);
				More.Top = (float)(Ends * Ends * (3.0 - 2.0 * Ends));
				// it leans a little, and the folds are deeper at the top
				G.Add(Way[i] + N * (T * 10.0 * FMath::Sin(Along * 0.017 + Id * 1.3)) + FVector(0, 0, High * T), N, EBellyLook::Paint, More);
			}
		}
		for (int32 i = 0; i + 1 < M; ++i) for (int32 k = 0; k < Up; ++k) { const int32 A = i * (Up + 1) + k; G.Quad(A, A + 1, A + Up + 2, A + Up + 1); }
	}

	enum ESwimmer : int32 { Whale, Orca, Jelly, Shoal, Ufo, Gull };
}

/** Something that has a model of its own, as large as somebody wishes */
void ABellyStage::BuildModel(const FBellyLevel::FMark& M)
{
	UTipModel* Q = NewModel(M.Kind.Mid(6));
	const UStaticMesh* Mesh = Q->GetStaticMesh();
	if (!Mesh) { UE_LOG(LogTip, Warning, TEXT("level %d: there is no %s"), L->Number, *M.Kind); return; }
	FVector Shift;
	const double K = Fit(Q, M.Size, Shift);
	const FBox B = Mesh->GetBoundingBox();
	const FQuat Rot(FVector::UpVector, FMath::DegreesToRadians(M.Yaw));
	const FVector Half = B.GetExtent() / Cm * K, Foot = M.At + FVector(0, 0, L->World == EBellyWorld::Cave ? 0.5 : -0.05 * Half.Z);
	Q->SetWorldLocationAndRotation((Foot + Rot.RotateVector(FVector(Shift.X, Shift.Y, -B.Min.Z / Cm * K))) * Cm, Rot);
	Q->SetWorldScale3D(FVector(K));
	Q->State(0.f, 1.f, 0.f, 0.f);
	if (L->World != EBellyWorld::Cave) return;
	// ---- whoever stands around in there has been standing there for a while
	FBellyGeo G;
	const FVector H = Half * 1.14 + FVector(0.7, 0.7, 0.9), Mid = Foot + FVector(0, 0, H.Z - 0.9);
	constexpr int32 N = 7;
	for (int32 f = 0; f < 6; ++f)
	{
		const int32 a = f / 2, b = (a + 1) % 3, c = (a + 2) % 3;
		const double S1 = f & 1 ? 1.0 : -1.0;
		const int32 First = G.V.Num();
		for (int32 x = 0; x <= N; ++x) for (int32 y = 0; y <= N; ++y)
		{
			FVector D;
			D[a] = S1;
			D[b] = 2.0 * x / N - 1.0;
			D[c] = 2.0 * y / N - 1.0;
			// sawn by somebody who was in a hurry: round corners, and no side is quite straight
			const FVector R = D.GetSafeNormal(), P = FMath::Lerp(D, R * 1.32, 0.30), Nm = (FMath::Lerp(FVector(a == 0 ? S1 : 0.0, a == 1 ? S1 : 0.0, a == 2 ? S1 : 0.0), R, 0.40)).GetSafeNormal();
			const double Dent = 1.0 + 0.035 * FMath::Sin(P.X * 3.1 + P.Z * 2.3) + 0.03 * FMath::Sin(P.Y * 4.3 - P.Z * 1.7);
			G.Add(Mid + Rot.RotateVector(P * H * Dent), Rot.RotateVector(Nm), EBellyLook::Paint);
		}
		for (int32 x = 0; x < N; ++x) for (int32 y = 0; y < N; ++y) { const int32 i = First + x * (N + 1) + y; G.Quad(i, i + 1, i + N + 2, i + N + 1); }
	}
	UMaterialInstanceDynamic* Mat = UMaterialInstanceDynamic::Create(TipAssets::Mat(TEXT("M_Block")), this);
	Mats.Add(Mat);
	NewMesh(G, Mat, false);
}

void ABellyStage::BuildWorld()
{
	// ---- light that falls through a hole in the ceiling, or through the surface of the sea
	const auto Beam = [&](const FVector& At, double R, double Long)
	{
		FBellyGeo G;
		Barrel(G);
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(TipAssets::Mat(TEXT("M_Shaft")), this);
		Mats.Add(M);
		FBeam& B = Beams.AddDefaulted_GetRef();
		B.Mesh = NewMesh(G, M, false);
		B.Mat = M;
		B.At = At;
		B.R = R;
		B.Long = Long;
	};
	if (L->World == EBellyWorld::Cave) for (const FBellyLevel::FHole& H : L->Holes) Beam(FVector(H.At.X, H.At.Y, H.Z + 16.0), H.R * 0.92, H.Z + 16.0 - FMath::Max(L->Land.At(H.At.X, H.At.Y), 0.0) + 14.0);
	if (L->World == EBellyWorld::Deep) for (int32 i = 0; i < 16; ++i)
	{
		const FBellySpot Q = BellySim::OnWay(*L, L->Lap * (i + Dice(L->Number, i)) / 16.0);
		const FVector P = Q.C + Q.R * ((Dice(L->Number, i + 40) - 0.5) * 130.0);
		Beam(FVector(P.X, P.Y, -1.0), 5.0 + 9.0 * Dice(L->Number, i + 80), 30.0 - P.Z);
	}

	// ---- whoever lives there
	const auto Enter1 = [&](int32 Kind, const TCHAR* Name, double Long, double R, double Speed, double Bob, const FVector& At, double Phase)
	{
		FSwimmer& Q = Swimmers.AddDefaulted_GetRef();
		Q.Kind = Kind;
		Q.At = At;
		Q.R = R;
		Q.Speed = Speed;
		Q.Bob = Bob;
		Q.Long = Long;
		Q.Phase = Phase;
		if (Kind == Shoal)
		{
			UStaticMesh* Mesh = TipAssets::Mesh(Name);
			if (!Mesh) { Swimmers.Pop(); return; }
			const FBox B = Mesh->GetBoundingBox();
			const double K = Long * Cm / FMath::Max(1.0, B.GetSize().GetMax());
			TArray<FTransform> All;
			const int32 Seed1 = Swimmers.Num() * 31 + L->Number, Many = 110;
			for (int32 i = 0; i < Many; ++i)
			{
				// a ring that is thicker at one side, and everybody looks the way it goes
				const double A = UE_DOUBLE_TWO_PI * Dice(Seed1, i), Far = R * (0.55 + 0.65 * Dice(Seed1, i + 200)), Z = R * 0.55 * (Dice(Seed1, i + 400) - 0.5) * (1.3 + FMath::Sin(A));
				All.Add(FTransform(FRotator(9.0 * (Dice(Seed1, i + 600) - 0.5), FMath::RadiansToDegrees(A) + 90.0 + 12.0 * (Dice(Seed1, i + 700) - 0.5), 0.0), FVector(FMath::Cos(A) * Far, FMath::Sin(A) * Far, Z) * Cm, FVector(K * (0.7 + 0.6 * Dice(Seed1, i + 800)))));
			}
			UInstancedStaticMeshComponent* C = NewCrowd(Mesh, All, 330.0, false, false);
			C->SetNumCustomDataFloats(4);
			for (int32 i = 0; i < Many; ++i) { const float D[4] = { (float)(UE_DOUBLE_TWO_PI * Dice(Seed1, i + 900)), 0.f, (float)(B.GetSize().GetMax() / Cm * 0.10), 1.f }; C->SetCustomData(i, MakeArrayView(D, 4), i == Many - 1); }
			C->SetCustomPrimitiveDataVector4(8, FVector4(0.f, 0.f, (float)(Cm / (B.GetSize().X * 0.7)), (float)(B.Max.X / Cm * 0.4)));
			Q.Many = C;
			return;
		}
		Q.Model = NewModel(Name);
		Q.Scale = Fit(Q.Model, Long, Q.Shift);
		if (Kind == Gull || Kind == Ufo) Q.Model->Each([](UStaticMeshComponent& C) { C.SetCastShadow(false); });
	};
	// a circle at this place that touches nothing: comes back with its height
	const auto Free = [&](const FVector& At, double R, double Air, double Bob)
	{
		double Z = At.Z;
		for (int32 k = 0; k < 28; ++k)
		{
			const double A = UE_DOUBLE_TWO_PI * k / 28;
			const FVector P(At.X + FMath::Cos(A) * R, At.Y + FMath::Sin(A) * R, 0.0);
			Z = FMath::Max(Z, (double)L->Land.At(P.X, P.Y) + Air + Bob);
			for (const FBellyRibbon& B : L->Ribbons) for (int32 i = 0; i < B.Points.Num(); i += 3) if (FVector::DistSquared2D(B.Points[i].P, P) < FMath::Square(B.Points[i].Half + Air)) Z = FMath::Max(Z, B.Points[i].P.Z + Air + 3.0 + Bob);
		}
		return FVector(At.X, At.Y, Z);
	};
	const auto Beside = [&](int32 i, int32 Many, int32 Salt, double Side)
	{
		const FBellySpot Q = BellySim::OnWay(*L, L->Lap * FMath::Fmod((i + 0.8 * Dice(L->Number, i + Salt)) / Many, 1.0));
		return Q.C + FVector(Q.R.X, Q.R.Y, 0.0).GetSafeNormal() * (Side * (Dice(L->Number, i + Salt + 50) < 0.5 ? -1.0 : 1.0));
	};
	switch (L->World)
	{
	case EBellyWorld::Deep:
		for (int32 i = 0; i < 4; ++i) { const double R = 60.0 + 50.0 * Dice(i, 71); Enter1(Whale, TEXT("whale"), 20.0 + 9.0 * Dice(i, 72), R, 4.6, 3.0, Free(Beside(i, 4, 300, R * 0.9), R, 8.0, 3.0), 6.0 * Dice(i, 73)); }
		for (int32 i = 0; i < 5; ++i) { const double R = 24.0 + 26.0 * Dice(i, 81); Enter1(Orca, TEXT("orca"), 6.5 + 1.5 * Dice(i, 82), R, 8.5, 2.0, Free(Beside(i, 5, 320, R), R, 4.0, 2.0), 6.0 * Dice(i, 83)); }
		for (int32 i = 0; i < 44; ++i) { const FVector P = Beside(i, 44, 340, 9.0 + 34.0 * Dice(i, 91)); Enter1(Jelly, TEXT("jellyfish"), 1.6 + 4.2 * FMath::Square(Dice(i, 92)), 1.5, 0.3, 1.4, FVector(P.X, P.Y, FMath::Max(P.Z + 3.0, (double)L->Land.At(P.X, P.Y) + 5.0) + 11.0 * Dice(i, 93)), 6.0 * Dice(i, 94)); }
		for (int32 i = 0; i < 13; ++i) { const FVector P = Beside(i, 13, 400, 13.0 + 26.0 * Dice(i, 101)); Enter1(Shoal, TEXT("fish"), 0.95, 4.5 + 5.0 * Dice(i, 102), 5.0, 0.8, FVector(P.X, P.Y, FMath::Max(P.Z + 4.0, (double)L->Land.At(P.X, P.Y) + 6.0) + 5.0 * Dice(i, 103)), 0.0); }
		break;
	// they have always known the way up here
	case EBellyWorld::Sky:
		for (int32 i = 0; i < 4; ++i) { const double R = 90.0 + 70.0 * Dice(i, 71); Enter1(Whale, TEXT("whale"), 30.0 + 16.0 * Dice(i, 72), R, 6.0, 6.0, Free(Beside(i, 4, 300, R * 0.95), R, 14.0, 6.0), 6.0 * Dice(i, 73)); }
		break;
	case EBellyWorld::Moon:
		for (int32 i = 0; i < 4; ++i) { const double R = 70.0 + 70.0 * Dice(i, 71); Enter1(Ufo, TEXT("find_ufo"), 8.0, R, 26.0 + 10.0 * Dice(i, 72), 5.0, Free(Beside(i, 4, 300, R * 0.8), R, 12.0, 5.0), 6.0 * Dice(i, 73)); }
		break;
	case EBellyWorld::Cave:
		for (int32 i = 0; i < 14 && L->Holes.Num(); ++i)
		{
			// where the light comes in, there is somebody who has found the way in and not the way out
			const FBellyLevel::FHole& H = L->Holes[i % L->Holes.Num()];
			const double R = H.R * (0.45 + 0.75 * Dice(i, 71));
			Enter1(Gull, TEXT("gull"), 1.5, R, 9.0, 2.5, FVector(H.At.X, H.At.Y, H.Z - 12.0 - 26.0 * Dice(i, 72)), 6.0 * Dice(i, 73));
		}
		break;
	default: break;
	}

	// ---- northern lights, as close as nobody has ever been to them
	if (L->World == EBellyWorld::Sky)
	{
		CurtainMat = UMaterialInstanceDynamic::Create(TipAssets::Mat(TEXT("M_Curtain")), this);
		Mats.Add(CurtainMat);
		FBox2D All(ForceInit);
		double Low = 1e9, Top = -1e9;
		for (const FBellyRibbon::FPoint& P : L->Ribbons[0].Points) { All += FVector2D(P.P.X, P.P.Y); Low = FMath::Min(Low, P.P.Z); Top = FMath::Max(Top, P.P.Z); }
		const FVector2D Mid = All.GetCenter(), Ext = All.GetExtent();
		int32 Id = 0;
		const auto Put = [&](const TArray<FVector>& Way, double Tall) { FBellyGeo G; Hang(Way, Tall, ++Id, G); NewMesh(G, CurtainMat, false); };
		TArray<FVector> Way;
		// around all of it
		for (int32 i = 0; i < 7; ++i)
		{
			const double A0 = UE_DOUBLE_TWO_PI * (i + 0.6 * Dice(i, 1)) / 7.0, Wide = 0.95 + 0.55 * Dice(i, 2), Out = 60.0 + 190.0 * Dice(i, 3), Z = Low + 10.0 + 90.0 * Dice(i, 4);
			Way.Reset();
			for (int32 k = 0; k <= 72; ++k)
			{
				const double A = A0 + Wide * k / 72.0, R = Out + 46.0 * FMath::Sin(A * 9.0 + i) + 17.0 * FMath::Sin(A * 23.0 + i * 2.0);
				Way.Add(FVector(Mid.X + FMath::Cos(A) * (Ext.X * 1.12 + R), Mid.Y + FMath::Sin(A) * (Ext.Y * 1.12 + R), Z + 22.0 * FMath::Sin(A * 5.0 + i)));
			}
			Put(Way, 150.0 + 130.0 * Dice(i, 5));
		}
		// right across
		for (int32 i = 0; i < 4; ++i)
		{
			const double A = UE_DOUBLE_PI * (i + 0.7 * Dice(i, 11)) / 4.0, Off = (Dice(i, 12) - 0.5) * 0.9;
			const FVector2D D(FMath::Cos(A), FMath::Sin(A)), N(-D.Y, D.X);
			const double Long = Ext.Size() * 0.95;
			Way.Reset();
			for (int32 k = 0; k <= 80; ++k)
			{
				const double S1 = 2.0 * k / 80.0 - 1.0, Side = Off * Ext.GetMin() + 58.0 * FMath::Sin(S1 * 5.0 + i * 2.0) + 21.0 * FMath::Sin(S1 * 13.0 + i);
				const FVector2D P = Mid + D * (S1 * Long) + N * Side;
				Way.Add(FVector(P.X, P.Y, Top - 6.0 + 26.0 * Dice(i, 13) + 12.0 * FMath::Sin(S1 * 6.0 + i)));
			}
			Put(Way, 120.0 + 90.0 * Dice(i, 14));
		}
		// and beside the road, where a barrier would be if somebody had thought of one
		for (int32 i = 0; i < 11; ++i)
		{
			const double From = L->Lap * (i + 0.8 * Dice(i, 21)) / 11.0, Long = 170.0 + 170.0 * Dice(i, 22), Side = Dice(i, 23) < 0.5 ? -1.0 : 1.0, Far = 20.0 + 26.0 * Dice(i, 24);
			Way.Reset();
			for (double S1 = 0.0; S1 <= Long; S1 += 7.0)
			{
				const FBellySpot Q = BellySim::OnWay(*L, FMath::Fmod(From + S1, L->Lap));
				const FVector R = FVector(Q.F.Y, -Q.F.X, 0.0).GetSafeNormal() * -Side, P = Q.C + R * (Q.Half + Far + 9.0 * FMath::Sin(S1 * 0.045 + i));
				// not where the road turns over: up is somewhere else there
				if (Q.bTurned) { if (Way.Num() > 12) break; Way.Reset(); continue; }
				Way.Add(P - FVector(0, 0, 16.0));
			}
			if (Way.Num() > 12) Put(Way, 46.0 + 40.0 * Dice(i, 25));
		}
	}
}

void ABellyStage::ShowWorld(float Dt)
{
	if (!Sky) return;
	const float Night = 1.f - Sky->Day;
	for (FBeam& B : Beams)
	{
		const FVector D = Sky->LightDir;
		const double Long = B.Long / FMath::Max(D.Z, 0.35);
		B.Mesh->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(D).ToQuat(), B.At * Cm, FVector(B.R, B.R, Long)));
		B.Mat->SetVectorParameterValue("Top", FLinearColor((float)B.At.X, (float)B.At.Y, (float)B.At.Z, (float)B.R));
		B.Mat->SetVectorParameterValue("Way", FLinearColor((float)D.X, (float)D.Y, (float)D.Z, (float)Long));
		const bool bSea = L->World == EBellyWorld::Deep;
		// what falls in is as white as it is outside; the ice, or the water, has not touched it yet
		FLinearColor C = bSea ? Sky->LightColour * FLinearColor(0.42f, 0.60f, 0.62f) : Sky->LightColour * FLinearColor(2.9f, 2.5f, 2.4f) + FLinearColor(0.02f, 0.30f, 0.17f) * (Sky->North * 0.55f);
		C.A = bSea ? 0.030f : 0.0155f;
		B.Mat->SetVectorParameterValue("Tint", C);
		B.Mat->SetScalarParameterValue("Dim", bSea ? 0.011f : 0.0015f);
	}
	if (CurtainMat) CurtainMat->SetScalarParameterValue("Show", L->Aurora * FMath::Lerp(0.20f, 1.f, Night));
	const FVector Eye = EyeAt / Cm;
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bStill = Page == EBellyPage::Pause && !Boss->Online();
	// ---- they swim, and they do not care who wins
	for (FSwimmer& Q : Swimmers)
	{
		if (!bStill) Q.Phase = FMath::Fmod(Q.Phase + Dt * Q.Speed / Q.R, UE_DOUBLE_TWO_PI * 8.0);
		const double A = Q.Phase;
		if (FVector::Dist2D(Q.At, Eye) > 700.0 + Q.R) continue;
		if (Q.Kind == Shoal)
		{
			const FVector P = Q.At + FVector(5.0 * FMath::Sin(A * 0.5), 5.0 * FMath::Cos(A * 0.37), Q.Bob * FMath::Sin(A * 1.3));
			Q.Many->SetWorldLocationAndRotation(P * Cm, FRotator(4.0 * FMath::Sin(A), FMath::RadiansToDegrees(A), 0.0));
			Q.Many->SetCustomPrimitiveDataVector4(4, FVector4((float)FMath::Fmod(Now * 11.0, 1000.0), 0.f, 0.f, -2.2f));
			continue;
		}
		const auto Where = [&](double T) { return Q.At + FVector(FMath::Cos(T) * Q.R, FMath::Sin(T) * Q.R, Q.Bob * FMath::Sin(T * 3.0 + Q.Long)); };
		const FVector P = Where(A), D = (Where(A + 0.02) - P).GetSafeNormal();
		FVector K(Q.Scale);
		FQuat R = FRotationMatrix::MakeFromXZ(D, FVector::UpVector).ToQuat();
		switch (Q.Kind)
		{
		case Whale: case Orca:
		{
			const float Own = (float)(Q.Long / Q.Scale), Beat1 = Q.Kind == Whale ? 0.95f : 3.4f;      // metres of the model from end to end
			Q.Model->SetCustomPrimitiveDataVector4(4, FVector4((float)FMath::Fmod(Now * -Beat1 + Q.Long * 7.0, 1000.0), 0.f, Own * 0.085f, 2.4f / Own));
			Q.Model->SetCustomPrimitiveDataVector4(8, FVector4(0.16f, 0.10f, 1.5f / Own, Own * 0.13f));
			// up there they have a light of their own
			Q.Model->SetCustomPrimitiveDataVector4(12, FVector4(Own * 0.2f, L->World == EBellyWorld::Sky ? 0.5f + 2.5f * Night : 0.f, 0.f, 0.f));
			R = R * FQuat(FVector::ForwardVector, 0.16);
			if (Q.Kind == Whale && FMath::FRand() < Dt * 0.05f && FVector::Dist(P, Eye) < 420.0) Sound->Play("whale", P * Cm, 1.f, FMath::FRandRange(0.82f, 1.08f));
			break;
		}
		case Jelly:
		{
			// it pulls itself together, and rests
			const double B = Now * 1.7 + Q.Long * 9.0, U = B - FMath::FloorToDouble(B / UE_DOUBLE_TWO_PI) * UE_DOUBLE_TWO_PI, W = FMath::Exp(-1.6 * FMath::Square(U - 1.6));
			K = FVector(Q.Scale * (1.0 - 0.20 * W), Q.Scale * (1.0 - 0.20 * W), Q.Scale * (1.0 + 0.26 * W));
			R = FQuat(FVector(FMath::Sin(Q.Long * 5.0), FMath::Cos(Q.Long * 5.0), 0.0), 0.22 * FMath::Sin(Now * 0.4 + Q.Long)) * FQuat(FVector::UpVector, Now * 0.12 + Q.Long);
			Q.Model->State(0.f, 1.f, 0.f, 0.10f + 0.75f * Night);
			break;
		}
		case Ufo:
			R = FQuat(FVector::UpVector, Now * 1.3) * FQuat(FVector::ForwardVector, 0.13);
			Q.Model->State(0.f, 1.f, 0.f, 0.4f + 0.6f * Night);
			if (FVector::Dist(P, Eye) < 500.0) Fx->Dot((P - FVector(0, 0, 1.6)) * Cm, 700.f, FLinearColor(0.25f, 1.f, 0.55f) * (0.35f + 0.5f * Night));
			break;
		default:
		{
			const double Flaps = FMath::Clamp(0.55 + FMath::Sin(Now * 0.7 + Q.Long * 11.0 + A), 0.08, 1.0);
			Q.Model->SetCustomPrimitiveDataVector4(4, FVector4((float)FMath::Fmod(Now * 8.5 + A * 20.0, 1000.0), 0.10f, 0.f, 0.f));
			Q.Model->SetCustomPrimitiveDataVector4(8, FVector4((float)(0.62 * Flaps), (float)(0.40 * Flaps), 0.f, 0.f));
			Q.Model->SetCustomPrimitiveDataVector4(12, FVector4(0.f, 0.f, 0.f, 0.f));
			R = R * FQuat(FVector::ForwardVector, 0.42);
			break;
		}
		}
		Q.Model->SetWorldTransform(FTransform(R, (P + R.RotateVector(Q.Shift)) * Cm, K));
	}
	// ---- what comes out of holes
	for (FVent& Q : Vents)
	{
		const double Far = FVector::Dist(Q.At, Eye);
		if (Far > 420.0 || bStill) continue;
		if (L->World == EBellyWorld::Deep)
		{
			if (Far < 170.0 && FMath::FRand() < Dt * 16.f) Fx->Bubbles((Q.At + FMath::VRand() * (Q.Size * 0.10)) * Cm, 2, 0.07f + 0.05f * Q.Size);
			continue;
		}
		Q.Next -= Dt;
		if (Q.Next < 0.f)
		{
			Q.Burst = FMath::FRandRange(1.1f, 2.4f);
			Q.Next = Q.Burst + FMath::FRandRange(2.5f, 8.f);
			Sound->Play("firework", Q.At * Cm, 0.55f, FMath::FRandRange(0.45f, 0.6f));
		}
		if (FMath::FRand() < Dt * 5.f)
		{
			FTipBit B;
			B.Kind = ETipBit::Smoke;
			B.At = Q.At * Cm; B.V = FVector(140, 80, 330); B.Life = 5.f; B.S0 = Q.Size * 26.f; B.S1 = Q.Size * 150.f; B.A = 0.34f; B.Drag = 0.2f; B.C = FLinearColor(0.07f, 0.06f, 0.06f); B.Spin = FMath::FRandRange(-0.4f, 0.4f);
			Fx->Emit(B);
		}
		if (Q.Burst <= 0.f) continue;
		Q.Burst -= Dt;
		const float Power = FMath::Min(1.f, Q.Burst * 2.f), High = FMath::Sqrt(2.f * 14.f * Q.Size * 4.2f) * (0.55f + 0.45f * Power);
		const int32 Many = (int32)(Dt * 130.f * Power + FMath::FRand());
		for (int32 i = 0; i < Many; ++i)
		{
			FTipBit B;
			B.Kind = i % 3 ? ETipBit::Fire : ETipBit::Glow;
			B.At = Q.At * Cm;
			B.V = (FVector(0, 0, High * FMath::FRandRange(0.6f, 1.05f)) + FMath::VRand() * (High * 0.20)) * Cm;
			B.Fall = 14.f; B.Drag = 0.1f; B.Life = FMath::FRandRange(1.2f, 2.3f); B.S0 = Q.Size * FMath::FRandRange(9.f, 24.f); B.S1 = Q.Size * 3.f; B.Pull = 0.05f;
			B.C = FLinearColor(1.f, FMath::FRandRange(0.18f, 0.46f), 0.03f) * 3.f;
			Fx->Emit(B);
		}
		Fx->Light((Q.At + FVector(0, 0, Q.Size)) * Cm, 14.f + 7.f * Q.Size, FLinearColor(1.f, 0.32f, 0.05f) * (2.4f * Power));
	}
}
