#include "Audio/TipMusic.h"

#include "Async/Async.h"
#include "Decoders/VorbisAudioInfo.h"
#include "Interfaces/IAudioFormat.h"
#include "Misc/FileHelper.h"
#include "Tip.h"
#include "View/TipAssets.h"

#include <atomic>

namespace
{
	constexpr int32 Rate = 44100;
	using FBytes = TSharedPtr<const TArray<uint8>, ESPMode::ThreadSafe>;

	/** One piece on its way: perhaps a jingle, then the part that never ends */
	struct FDeck
	{
		struct FPart { FBytes File; TUniquePtr<ICompressedAudioInfo> Reader; int64 Frames = 0; float Gain = 1.f; };
		FName Name;
		TArray<FPart> Parts;
		int32 At = 0;
		int64 Left = 0, Done = 0;              // frames: until the part is over; since it began
		float Level = 0.f, Goal = 1.f, Step = 1.f;
		float Beat = 120.f;
		bool bKeep = false;                    // sleeps when it is not needed, and goes on where it was
	};
	using FDeckPtr = TSharedPtr<FDeck, ESPMode::ThreadSafe>;
}

/** Runs wherever the engine makes its sound; is only ever told what to do */
class FTipMusicBox : public ISoundGenerator
{
public:
	std::atomic<float> Level{ 0.f }, Dull{ 0.f }, Thin{ 0.f };
	std::atomic<float> Beats{ -1.f };          // beats since the part began
	std::atomic<double> BeatsAt{ 0.0 };
	std::atomic<float> Tempo{ 120.f };
	std::atomic<int32> Order{ 0 };             // the last thing somebody wanted

	FCriticalSection Lock;                     // for the shelf only
	TMap<FName, FBytes> Shelf;

	void Take(FDeckPtr D, float Fade)
	{
		SynthCommand([this, D, Fade]
		{
			const float Out = 1.f / (FMath::Max(Fade, 0.01f) * Rate);
			for (const FDeckPtr& O : Decks)
			{
				if (D && O->Name == D->Name && D->bKeep && O->bKeep) { O->Goal = 1.f; O->Step = 1.f / (0.5f * Rate); Front = O; continue; }
				O->Goal = 0.f;
				O->Step = Out;
			}
			if (!D) { Front.Reset(); return; }
			if (Front && Front->Name == D->Name && Front->bKeep && Front->Goal > 0.f) return;
			Decks.Add(D);
			Front = D;
		});
	}

	virtual int32 OnGenerateAudio(float* Out, int32 Num) override
	{
		FMemory::Memzero(Out, Num * sizeof(float));
		const int32 Frames = Num / 2;
		Raw.SetNumUninitialized(Num, EAllowShrinking::No);
		for (int32 d = Decks.Num() - 1; d >= 0; --d)
		{
			FDeck& D = *Decks[d];
			if (D.Level <= 0.f && D.Goal <= 0.f) { if (!D.bKeep) Decks.RemoveAt(d); continue; }
			for (int32 Has = 0; Has < Frames;)
			{
				FDeck::FPart& P = D.Parts[D.At];
				const bool bLast = D.At == D.Parts.Num() - 1;
				const int32 N = bLast ? Frames - Has : (int32)FMath::Min<int64>(Frames - Has, D.Left);
				if (N > 0)
				{
					P.Reader->ReadCompressedData((uint8*)Raw.GetData(), bLast, N * 2 * sizeof(int16));
					float* To = Out + Has * 2;
					for (int32 i = 0; i < N; ++i)
					{
						D.Level = D.Level < D.Goal ? FMath::Min(D.Goal, D.Level + D.Step) : FMath::Max(D.Goal, D.Level - D.Step);
						const float K = D.Level * D.Level * P.Gain / 32768.f;
						To[i * 2] += Raw[i * 2] * K;
						To[i * 2 + 1] += Raw[i * 2 + 1] * K;
					}
				}
				Has += N;
				D.Done += N;
				if (!bLast && (D.Left -= N) <= 0) { ++D.At; D.Left = D.Parts[D.At].Frames; D.Done = 0; }
			}
			if (Front.Get() == &D)
			{
				Tempo = D.Beat;
				Beats = D.At == D.Parts.Num() - 1 ? (float)FMath::Fmod((double)D.Done / Rate * D.Beat / 60.0, 65536.0) : -1.f;
				BeatsAt = FPlatformTime::Seconds();
			}
		}
		if (!Front) Beats = -1.f;
		// ---- how it sounds from here. Nothing of it may jump
		const float ToLevel = Level, ToDull = Dull, ToThin = Thin;
		for (int32 i = 0; i < Frames; ++i)
		{
			if ((i & 31) == 0)
			{
				constexpr float K = 32.f / (0.035f * Rate);
				LevelNow += (ToLevel - LevelNow) * K;
				DullNow += (ToDull - DullNow) * K;
				ThinNow += (ToThin - ThinNow) * K;
				LowK = 1.f - FMath::Exp(-UE_TWO_PI * 15000.f * FMath::Pow(0.022f, DullNow) / Rate);
				HighK = 1.f - FMath::Exp(-UE_TWO_PI * 16.f * FMath::Pow(45.f, ThinNow) / Rate);
			}
			const float Dry = FMath::Clamp(1.f - DullNow * 6.f, 0.f, 1.f), Full = FMath::Clamp(1.f - ThinNow * 6.f, 0.f, 1.f);
			for (int32 c = 0; c < 2; ++c)
			{
				float& X = Out[i * 2 + c];
				Low1[c] += (X - Low1[c]) * LowK;
				Low2[c] += (Low1[c] - Low2[c]) * LowK;
				float Y = FMath::Lerp(Low2[c], X, Dry);
				High[c] += (Y - High[c]) * HighK;
				Y -= High[c] * (1.f - Full);
				X = Y * LevelNow;
			}
		}
		return Num;
	}
	virtual int32 GetNumChannels() const override { return 2; }

private:
	TArray<FDeckPtr> Decks;
	FDeckPtr Front;
	TArray<int16> Raw;
	float LevelNow = 0.f, DullNow = 0.f, ThinNow = 0.f, LowK = 1.f, HighK = 0.f;
	float Low1[2] = {}, Low2[2] = {}, High[2] = {};
};

namespace
{
	FString Path(FName Name) { return TipAssets::File(*(FString(TEXT("Data/music/")) + Name.ToString() + TEXT(".ogg"))); }

	/** From the shelf, or from the disk. Any thread but the one that makes the sound */
	FBytes Bytes(FTipMusicBox& P, FName Name)
	{
		{
			FScopeLock L(&P.Lock);
			if (const FBytes* B = P.Shelf.Find(Name)) return *B;
		}
		TArray<uint8> Data;
		if (!FFileHelper::LoadFileToArray(Data, *Path(Name))) { UE_LOG(LogTip, Warning, TEXT("No such music: %s"), *Name.ToString()); return nullptr; }
		FBytes B = MakeShared<TArray<uint8>, ESPMode::ThreadSafe>(MoveTemp(Data));
		FScopeLock L(&P.Lock);
		return P.Shelf.Add(Name, B);
	}

	bool Add(FTipMusicBox& P, FDeck& D, FName Name, float Gain)
	{
		FDeck::FPart Q;
		Q.File = Bytes(P, Name);
		if (!Q.File || !Q.File->Num()) return false;
		Q.Reader = MakeUnique<FVorbisAudioInfo>();
		FSoundQualityInfo Info;
		if (!Q.Reader->ReadCompressedInfo(Q.File->GetData(), Q.File->Num(), &Info) || Info.NumChannels != 2 || Info.SampleRate != Rate)
		{
			UE_LOG(LogTip, Warning, TEXT("Music %s: %d channels, %d Hz, which is not what the player is made for"), *Name.ToString(), Info.NumChannels, Info.SampleRate);
			return false;
		}
		Q.Frames = Info.SampleDataSize / 4;
		Q.Gain = Gain;
		if (!D.Parts.Num()) D.Left = Q.Frames;
		D.Parts.Add(MoveTemp(Q));
		return true;
	}
}

UTipMusic::UTipMusic(const FObjectInitializer& I) : Super(I)
{
	bIsUISound = true;
	bAllowSpatialization = false;
	NumChannels = 2;
	if (HasAnyFlags(RF_ClassDefaultObject)) return;
	Player = MakeShared<FTipMusicBox, ESPMode::ThreadSafe>();
	TArray<FString> Lines;
	FFileHelper::LoadFileToStringArray(Lines, *TipAssets::File(TEXT("Data/music.txt")));
	for (const FString& L : Lines)
	{
		TArray<FString> W;
		if (L.StartsWith(TEXT(";")) || L.ParseIntoArrayWS(W) < 4) continue;
		FPiece& P = All.Add(*W[0]);
		P.Gain = FMath::Pow(10.f, FCString::Atof(*W[1]) / 20.f);
		P.Beat = FMath::Max(FCString::Atof(*W[2]), 1.f);
		for (int32 i = 3; i < W.Num(); ++i) P.Title += (i > 3 ? TEXT(" ") : TEXT("")) + W[i];
	}
}

bool UTipMusic::Init(int32& SampleRate)
{
	SampleRate = Rate;
	NumChannels = 2;
	LoadVorbisLibraries();
	return true;
}

ISoundGeneratorPtr UTipMusic::CreateSoundGenerator(const FSoundGeneratorInitParams&) { return Player; }

void UTipMusic::Fetch(const TArray<FName>& Names)
{
	if (!IsActive()) return;
	{
		FScopeLock L(&Player->Lock);
		for (auto It = Player->Shelf.CreateIterator(); It; ++It) if (!Names.Contains(It.Key())) It.RemoveCurrent();
	}
	Async(EAsyncExecution::ThreadPool, [P = Player, Names] { for (const FName& N : Names) if (!N.IsNone()) Bytes(*P, N); });
}

void UTipMusic::Want(FName Name, FName First, float Fade)
{
	if (Name == Asked) return;
	if (!Name.IsNone() && !All.Contains(Name)) { static TSet<FName> Told; if (!Told.Contains(Name)) { Told.Add(Name); UE_LOG(LogTip, Warning, TEXT("Not in music.txt: %s"), *Name.ToString()); } return; }
	Asked = Name;
	AskedAt = FPlatformTime::Seconds();
	if (!IsActive()) return;
	const int32 Mine = ++Player->Order;
	if (Name.IsNone()) { Player->Take(nullptr, Fade); return; }
	const FPiece Piece = All[Name];
	const FPiece* Before = First.IsNone() ? nullptr : All.Find(First);
	const float Gain0 = Before ? Before->Gain : 1.f;
	Async(EAsyncExecution::ThreadPool, [P = Player, Name, First, Fade, Mine, Piece, bFirst = Before != nullptr, Gain0]
	{
		FDeckPtr D = MakeShared<FDeck, ESPMode::ThreadSafe>();
		D->Name = Name;
		D->Beat = Piece.Beat;
		D->bKeep = Name == "title" || Name == "menu";
		D->Step = 1.f / (0.012f * Rate);
		if (bFirst) Add(*P, *D, First, Gain0);
		// somebody may have changed their mind meanwhile
		if (Add(*P, *D, Name, Piece.Gain) && P->Order == Mine) P->Take(D, Fade);
	});
}

void UTipMusic::Mix(float Level, float Dull, float Thin)
{
	Player->Level = Level;
	Player->Dull = FMath::Clamp(Dull, 0.f, 1.f);
	Player->Thin = FMath::Clamp(Thin, 0.f, 1.f);
}

double UTipMusic::Beats() const

{
	const float B = Player ? Player->Beats.load() : -1.f;
	if (B < 0.f || !IsActive()) return -1.f;
	return B + FMath::Min(FPlatformTime::Seconds() - Player->BeatsAt.load(), 0.2) * Tempo();
}

double UTipMusic::Tempo() const { return Player ? Player->Tempo.load() / 60.0 : 2.0; }
