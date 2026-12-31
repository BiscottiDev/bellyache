#include "Anim/TipTools.h"

#include "Tip.h"
#include "View/TipModel.h"

void FTipToolWork::Step(UTipModel& Tool, float Fire, float Dt)
{
	Clock += Dt;
	Spin += (Fire - Spin) * Tip::Follow(Fire > Spin ? 9.f : 1.6f, Dt);
	Heat += (Fire - Heat) * Tip::Follow(Fire > Heat ? 5.f : 0.7f, Dt);
	Angle = FMath::Fmod(Angle + Dt * Spin, 100000.f);
	Pump = FMath::Fmod(Pump + Dt * (0.15f + Spin * 5.5f), 2.f * PI);
	Jitter = Spin * (FMath::Sin(Clock * 61.f) * 0.6f + FMath::Sin(Clock * 97.f + 1.f) * 0.4f);
	for (const UTipModel::FPart& P : TArray<UTipModel::FPart>(Tool.Rests))
	{
		const FTipSocket& S = Tool.Socket(P.Name);
		const FString N = P.Name.ToString();
		auto Turn = [&](float Degrees) { return FQuat(S.To, FMath::DegreesToRadians(FMath::Fmod(Degrees, 360.f))); };
		if (N.StartsWith(TEXT("fan"))) Tool.Pose(P.Name, Turn(Angle * 2700.f));
		else if (N.StartsWith(TEXT("dial"))) Tool.Pose(P.Name, Turn(-130.f + Heat * 235.f + Jitter * 1.5f));
		else if (N.StartsWith(TEXT("pump"))) Tool.Pose(P.Name, FQuat::Identity, S.To * ((0.5f - 0.5f * FMath::Cos(Pump)) * S.Number("travel", 0.03) * 100.0) * FMath::Min(1.f, Spin * 2.f));
		else if (N.StartsWith(TEXT("valve"))) Tool.Pose(P.Name, Turn(Spin * 215.f + Jitter * 2.f));
		else if (N.StartsWith(TEXT("lid"))) Tool.Pose(P.Name, FQuat(FVector::YAxisVector, FMath::DegreesToRadians(FMath::Max(0.f, Jitter) * 5.f)) * FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Jitter * 2.4f)), FVector(0, 0, FMath::Max(0.f, FMath::Sin(Clock * 43.f)) * 0.55f * Spin));
		else if (N.StartsWith(TEXT("lens"))) Tool.Pose(P.Name, Turn(Clock * 9.f + Angle * 260.f));
		else if (N.StartsWith(TEXT("ring")))
		{
			// a real gimbal: every ring hangs in the one outside it and is carried along by its turning
			const int32 i = FMath::Clamp(FCString::Atoi(*N.Mid(4)), 0, 7);
			FQuat Q = FQuat::Identity;
			for (int32 j = 0; j <= i; ++j)
			{
				const float Degrees = (Clock * 26.f + Angle * 300.f) * (j % 2 ? -1.f : 1.f) * (1.f + j * 0.37f) + j * 50.f;
				Q = Q * FQuat(Tool.Socket(*FString::Printf(TEXT("ring%d"), j)).To, FMath::DegreesToRadians(FMath::Fmod(Degrees, 360.f)));
			}
			Tool.Pose(P.Name, Q);
		}
		else if (N.StartsWith(TEXT("sun")))
		{
			const float K = 1.f + 0.025f * FMath::Sin(Clock * 2.1f) + Heat * 0.10f + Jitter * 0.012f;
			Tool.Pose(P.Name, FQuat(FVector(0.3, 0.2, 0.93).GetSafeNormal(), Clock * 0.5f), FVector::ZeroVector, FVector(K));
		}
	}
}
