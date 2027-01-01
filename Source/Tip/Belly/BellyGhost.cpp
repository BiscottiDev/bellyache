#include "Belly/BellyGhost.h"

#include "Misc/FileHelper.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Core/Items.h"
#include "Tip.h"

void FBellyGhost::Record(const FBellyState& S)
{
	if (S.Run + 1e-6 < Samples.Num() * Every) return;
	Samples.Add({ FVector3f(S.P), FVector3f(S.V), FVector3f(S.N), (float)FMath::UnwindRadians(S.Yaw), (float)S.Best, (uint8)((S.bGround ? 1 : 0) | (S.bFart ? 2 : 0) | (S.bDead ? 4 : 0)) });
}

FBellyGhost::FSample FBellyGhost::At(double Run) const
{
	if (!Samples.Num()) return { FVector3f::ZeroVector, FVector3f::ZeroVector, FVector3f::UpVector, 0.f, 0.f, 0 };
	const double K = FMath::Clamp(Run / Every, 0.0, (double)(Samples.Num() - 1));
	const int32 i = FMath::Min((int32)K, Samples.Num() - 1), j = FMath::Min(i + 1, Samples.Num() - 1);
	const float T = (float)(K - i);
	const FSample& A = Samples[i];
	const FSample& B = Samples[j];
	// back at a checkpoint: jump, do not fly there
	if (FVector3f::DistSquared(A.P, B.P) > 64.f) return T < 0.5f ? A : B;
	return { FMath::Lerp(A.P, B.P, T), FMath::Lerp(A.V, B.V, T), FMath::Lerp(A.N, B.N, T).GetSafeNormal(1e-6f, FVector3f::UpVector), A.Yaw + FMath::FindDeltaAngleRadians(A.Yaw, B.Yaw) * T, FMath::Lerp(A.Way, B.Way, T), T < 0.5f ? A.Flags : B.Flags };
}

double FBellyGhost::TimeAt(double Way) const
{
	const int32 i = Algo::LowerBoundBy(Samples, (float)Way, [](const FSample& S) { return S.Way; });
	return Samples.IsValidIndex(i) ? i * Every : -1.0;
}

void FBellyGhost::Write(FArchive& A)
{
	// 4: rounder corners and more laps. Whoever ran before that ran somewhere else
	uint32 Magic = 0x594C4C42, Version = 4;
	A << Magic << Version;
	if (Magic != 0x594C4C42 || Version != 4) { A.SetError(); return; }
	A << Name << Level << Colour << Deaths << Hat << Time << Fish;
	int32 N = Samples.Num();
	A << N;
	if (N < 0 || N > 200000) { A.SetError(); return; }
	if (A.IsLoading()) Samples.SetNumZeroed(N);
	for (FSample& S : Samples)
	{
		A << S.P;
		int16 V[3], Yaw = (int16)FMath::Clamp(S.Yaw * 10000.f, -32000.f, 32000.f);
		int8 M[3];
		for (int32 i = 0; i < 3; ++i) { V[i] = (int16)FMath::Clamp(S.V[i] * 100.f, -32000.f, 32000.f); M[i] = (int8)FMath::Clamp(S.N[i] * 127.f, -127.f, 127.f); }
		for (int32 i = 0; i < 3; ++i) A << V[i] << M[i];
		A << Yaw << S.Way << S.Flags;
		if (A.IsLoading()) { S.Yaw = Yaw / 10000.f; for (int32 i = 0; i < 3; ++i) { S.V[i] = V[i] / 100.f; S.N[i] = M[i] / 127.f; } }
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
		{ TEXT("Sir Slidealot"), TEXT("crown"), 5, 1.f, 0.55f, 1.f, TEXT("Sir Slidealot has already given three interviews about it."), TEXT("You beat Sir Slidealot. He has asked for a recount.") },
		{ TEXT("Brenda"), TEXT("headphones"), 3, 0.84f, 0.25f, 0.9f, TEXT("Brenda did that during her lunch break."), TEXT("Brenda says she let you win. Brenda is lying.") },
		{ TEXT("Beans McGraw"), TEXT("viking"), 1, 0.70f, 0.70f, 1.f, TEXT("Beans McGraw won. Everybody behind has asked for a window."), TEXT("You passed Beans McGraw on the windy side. That takes courage.") },
		{ TEXT("Captain Flops"), TEXT("pirate"), 4, 0.55f, 0.45f, 0.5f, TEXT("Captain Flops sank everybody today."), TEXT("Captain Flops blames the map. It was upside down.") },
		{ TEXT("Tina Tuna"), TEXT("propeller"), 2, 0.40f, 0.30f, 0.6f, TEXT("Tina Tuna won, and only looked back twice."), TEXT("Tina Tuna wants to know which beans you use.") },
		{ TEXT("Uncle Flo"), TEXT("tophat"), 7, 0.22f, 0.10f, 0.4f, TEXT("Uncle Flo won. He thought it was the queue for the soup."), TEXT("Uncle Flo tips his hat. It is the only thing he moved quickly.") },
		{ TEXT("Sleepy Gary"), TEXT("beanie"), 6, 0.f, 0.05f, 0.2f, TEXT("Gary beat you. Gary was asleep."), TEXT("You beat Gary. Do not tell your parents, they will want it framed.") } };
}

const BellyRivals::FWho& BellyRivals::Who(int32 i) { return Rivals[FMath::Clamp(i, 0, Count - 1)]; }

FBellySkill BellyRivals::Skill(int32 i, int32 Hard, bool bPro)
{
	const FWho& W = Who(i);
	// slowest and fastest of each mood. Measured against fingers on a keyboard (BellyBot): on the first evening somebody beats the
	// slower half of the first mood, after some practice all of it and the slower half of the second. The second row is for the last
	// five circuits: whoever gets there has beaten all of these. In the last mood the first of them goes through corners as hard as
	// the quickest person so far
	struct FRange { float Pace, Shaky, Hops, Beans; };
	static const FRange Low[2][Moods] = { { { 0.55f, 0.135f, 0.00f, 0.00f }, { 0.73f, 0.098f, 0.22f, 0.12f }, { 0.88f, 0.054f, 0.74f, 0.50f } },
		{ { 0.55f, 0.135f, 0.00f, 0.00f }, { 0.80f, 0.076f, 0.48f, 0.32f }, { 0.96f, 0.032f, 0.90f, 0.80f } } };
	static const FRange Top[2][Moods] = { { { 0.77f, 0.090f, 0.28f, 0.20f }, { 0.91f, 0.050f, 0.72f, 0.55f }, { 1.00f, 0.012f, 1.00f, 1.00f } },
		{ { 0.77f, 0.090f, 0.28f, 0.20f }, { 0.97f, 0.028f, 0.90f, 0.82f }, { 1.12f, 0.010f, 1.00f, 1.00f } } };
	const FRange &A = Low[bPro][FMath::Clamp(Hard, 0, Moods - 1)], &B = Top[bPro][FMath::Clamp(Hard, 0, Moods - 1)];
	FBellySkill S;
	S.Name = W.Name;
	S.Hat = W.Hat;
	S.Colour = Tip::Hex(tip::COLORS[(size_t)(W.Colour & 7)]);
	S.Pace = FMath::Lerp(A.Pace, B.Pace, W.Talent);
	S.Shaky = FMath::Lerp(A.Shaky, B.Shaky, W.Talent);
	S.Hops = FMath::Lerp(A.Hops, B.Hops, W.Talent);
	S.Beans = FMath::Lerp(A.Beans, B.Beans, W.Beans);
	S.Nerve = FMath::Min(1.f, W.Nerve * (Hard == 0 ? 0.25f : Hard == 1 ? 0.7f : bPro ? 1.6f : 1.f));
	return S;
}

const TCHAR* BellyRivals::MoodName(int32 Hard) { static const TCHAR* const N[Moods] = { TEXT("Sunday trip"), TEXT("Race day"), TEXT("Blood feud") }; return N[FMath::Clamp(Hard, 0, Moods - 1)]; }
const TCHAR* BellyRivals::MoodLine(int32 Hard) { static const TCHAR* const N[Moods] = { TEXT("They have brought sandwiches"), TEXT("They have brought beans"), TEXT("They have brought lawyers") }; return N[FMath::Clamp(Hard, 0, Moods - 1)]; }