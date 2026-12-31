#include "Belly/BellyGhost.h"

#include "Belly/BellyLevels.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

void FBellyGhost::Record(const FBellyState& S)
{
	if (S.Run + 1e-6 < Samples.Num() * Every) return;
	Samples.Add({ FVector3f(S.P), FVector3f(S.V + S.Carry), FVector3f(S.N), (uint8)((S.bGround ? 1 : 0) | (S.bDive ? 2 : 0) | (S.bDead ? 4 : 0)) });
}

FBellyGhost::FSample FBellyGhost::At(double Run) const
{
	if (!Samples.Num()) return { FVector3f::ZeroVector, FVector3f::ZeroVector, FVector3f::UpVector, 0 };
	const double K = FMath::Clamp(Run / Every, 0.0, (double)(Samples.Num() - 1));
	const int32 i = FMath::Min((int32)K, Samples.Num() - 1), j = FMath::Min(i + 1, Samples.Num() - 1);
	const float T = (float)(K - i);
	const FSample& A = Samples[i];
	const FSample& B = Samples[j];
	// back at a checkpoint: jump, do not fly there
	if (FVector3f::DistSquared(A.P, B.P) > 16.f) return T < 0.5f ? A : B;
	return { FMath::Lerp(A.P, B.P, T), FMath::Lerp(A.V, B.V, T), FMath::Lerp(A.N, B.N, T).GetSafeNormal(1e-6f, FVector3f::UpVector), T < 0.5f ? A.Flags : B.Flags };
}

void FBellyGhost::Write(FArchive& A)
{
	uint32 Magic = 0x594C4C42, Version = 2;
	A << Magic << Version;
	if (Magic != 0x594C4C42 || Version != 2) { A.SetError(); return; }
	A << Name << Level << Colour << Deaths << Hat << Time << Began << Fish;
	int32 N = Samples.Num();
	A << N;
	if (N < 0 || N > 200000) { A.SetError(); return; }
	if (A.IsLoading()) Samples.SetNumZeroed(N);
	for (FSample& S : Samples)
	{
		A << S.P;
		int16 V[3];
		int8 M[3];
		for (int32 i = 0; i < 3; ++i) { V[i] = (int16)FMath::Clamp(S.V[i] * 100.f, -32000.f, 32000.f); M[i] = (int8)FMath::Clamp(S.N[i] * 127.f, -127.f, 127.f); }
		for (int32 i = 0; i < 3; ++i) A << V[i] << M[i];
		A << S.Flags;
		if (A.IsLoading()) for (int32 i = 0; i < 3; ++i) { S.V[i] = V[i] / 100.f; S.N[i] = M[i] / 127.f; }
		if (A.IsError()) return;
	}
}

bool FBellyGhost::Load(const FString& File)
{
	TArray<uint8> Data;
	if (!FFileHelper::LoadFileToArray(Data, *File, FILEREAD_Silent)) return false;
	FMemoryReader A(Data);
	Write(A);
	if (A.IsError()) { Samples.Reset(); return false; }
	return Samples.Num() > 0;
}

bool FBellyGhost::Save(const FString& File) const
{
	TArray<uint8> Data;
	FMemoryWriter A(Data);
	const_cast<FBellyGhost*>(this)->Write(A);
	return FFileHelper::SaveArrayToFile(Data, *File);
}

namespace
{
	const BellyRivals::FWho Rivals[BellyRivals::Count] = {
		{ TEXT("Sleepy Gary"), TEXT("beanie"), 6, 0.60f, TEXT("Gary beat you. Gary was asleep."), TEXT("You beat Gary. Do not tell your parents, they will want it framed.") },
		{ TEXT("Brenda"), TEXT("headphones"), 3, 0.80f, TEXT("Brenda did that during her lunch break."), TEXT("Brenda says she let you win. Brenda is lying.") },
		{ TEXT("Sir Slidealot"), TEXT("crown"), 5, 1.f, TEXT("Sir Slidealot practised this 400 times at once. Literally."), TEXT("You beat Sir Slidealot. He has asked for a recount.") } };

	struct FSet { bool bRead = false; FBellyGhost Runs[BellyRivals::Count]; bool bHas[BellyRivals::Count] = {}; float Medals[4] = { 60.f, 75.f, 100.f, 160.f }; };
	FSet Sets[BellyLevels::Count];

	FSet& Of(int32 Level)
	{
		FSet& S = Sets[FMath::Clamp(Level, 1, BellyLevels::Count) - 1];
		if (!S.bRead)
		{
			S.bRead = true;
			for (int32 i = 0; i < BellyRivals::Count; ++i) S.bHas[i] = S.Runs[i].Load(BellyRivals::File(Level, i));
			if (S.bHas[2])
			{
				// the best run anybody could find is just out of reach; the medals are what a person can do
				const float T = S.Runs[2].Time;
				S.Medals[0] = T * 1.12f + 1.f;
				S.Medals[1] = T * 1.40f + 2.f;
				S.Medals[2] = T * 1.90f + 4.f;
				S.Medals[3] = T * 3.20f + 10.f;
			}
		}
		return S;
	}
}

const BellyRivals::FWho& BellyRivals::Who(int32 i) { return Rivals[FMath::Clamp(i, 0, Count - 1)]; }
const FBellyGhost* BellyRivals::Run(int32 Level, int32 i) { FSet& S = Of(Level); return S.bHas[FMath::Clamp(i, 0, Count - 1)] ? &S.Runs[FMath::Clamp(i, 0, Count - 1)] : nullptr; }
const float* BellyRivals::Medals(int32 Level) { return Of(Level).Medals; }
FString BellyRivals::File(int32 Level, int32 i) { return FPaths::ProjectContentDir() / FString::Printf(TEXT("Data/rivals/%02d_%d.run"), Level, i); }
void BellyRivals::Forget() { for (FSet& S : Sets) S.bRead = false; }
