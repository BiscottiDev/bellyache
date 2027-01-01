#include "Audio/TipSound.h"

#include "Audio/TipMusic.h"
#include "AudioDevice.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Game/TipSettings.h"
#include "HAL/IConsoleManager.h"
#include "ISubmixBufferListener.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundSubmix.h"
#include "Sound/SoundWave.h"
#include "SubmixEffects/AudioMixerSubmixEffectDynamicsProcessor.h"
#include "SubmixEffects/AudioMixerSubmixEffectReverb.h"
#include "Test/TipScript.h"
#include "Tip.h"
#include "View/TipAssets.h"

namespace
{
	constexpr int32 MostVoices = 40;
	const FName BusUi("ui"), BusVoice("voice"), BusAir("ambient"), BusSwell("swell"), BusWorld("world");
	// seconds until the loop has taken over from the start sound of each tool
	const float ToolIn[] = { 0.80f, 0.80f, 0.75f, 0.95f, 0.95f, 0.95f, 1.15f };
}

/** Listens to the whole mix, the last thing before the loudspeakers */
class FTipTape : public ISubmixBufferListener
{
public:
	virtual void OnNewSubmixBuffer(const USoundSubmix*, float* Data, int32 Num, int32 Channels, const int32 InRate, double) override
	{
		FScopeLock L(&Lock);
		Hz = InRate;
		Out = Channels;
		for (int32 i = 0; i + Channels <= Num; i += Channels) for (int32 c = 0; c < 2; ++c) All.Add((int16)FMath::RoundToInt32(FMath::Clamp(Data[i + FMath::Min(c, Channels - 1)], -1.f, 1.f) * 32767.f));
	}
	virtual const FString& GetListenerName() const override { static const FString N(TEXT("TipTape")); return N; }
	bool Save(const FString& File)
	{
		FScopeLock L(&Lock);
		TArray<uint8> W;
		const uint32 Size = All.Num() * 2;
		const auto Text4 = [&W](const char* T) { W.Append((const uint8*)T, 4); };
		const auto Num4 = [&W](uint32 V) { W.Append((const uint8*)&V, 4); };
		const auto Num2 = [&W](uint16 V) { W.Append((const uint8*)&V, 2); };
		Text4("RIFF"); Num4(36 + Size); Text4("WAVE"); Text4("fmt "); Num4(16); Num2(1); Num2(2); Num4(Hz); Num4(Hz * 4); Num2(4); Num2(16); Text4("data"); Num4(Size);
		W.Append((const uint8*)All.GetData(), Size);
		All.Reset();
		return FFileHelper::SaveArrayToFile(W, *File);
	}

private:
	FCriticalSection Lock;
	TArray<int16> All;
	int32 Hz = 48000;

public:
	int32 Out = 0;
};

bool ATipSound::Taping() { static const bool b = UTipScript::Active() && FParse::Param(FCommandLine::Get(), TEXT("bellytape")); return b; }

ATipSound::ATipSound()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>("Root");
}

void ATipSound::BeginPlay()
{
	Super::BeginPlay();
	bMute = UTipScript::Active();                  // test runs make no noise
	FAudioDevice* Dev = GetWorld()->GetAudioDeviceRaw();
	if (Taping() && Dev)
	{
		// everything is mixed as always, and the very last step makes silence out of it
		IConsoleVariable* Out = IConsoleManager::Get().FindConsoleVariable(TEXT("au.LinearGainScalarForFinalOutut"));
		if (Out) Out->Set(0.f, ECVF_SetByConsole);
		if (Out && Out->GetFloat() == 0.f)
		{
			bMute = false;
			FApp::SetUnfocusedVolumeMultiplier(1.f);   // several of these run side by side
			Recorder = MakeShared<FTipTape, ESPMode::ThreadSafe>();
			Dev->RegisterSubmixBufferListener(Recorder.ToSharedRef(), Dev->GetMainSubmixObject());
		}
	}
	TArray<FString> Lines;
	FFileHelper::LoadFileToStringArray(Lines, *TipAssets::File(TEXT("Data/sounds.txt")));
	for (const FString& L : Lines)
	{
		TArray<FString> W;
		if (L.StartsWith(TEXT(";")) || L.ParseIntoArrayWS(W) < 7) continue;
		FSpec& S = Specs.Add(*W[0]);
		S.Bus = *W[1];
		S.Volume = FCString::Atof(*W[2]);
		S.Vary = FCString::Atof(*W[3]);
		S.Range = FCString::Atof(*W[4]);
		S.bLoop = W[5] == TEXT("1");
		for (int32 i = 6; i < W.Num(); ++i) S.Files.Add(W[i]);
	}
	// many things can happen at the same moment: a limiter keeps their sum clean
	Limit = NewObject<USubmixEffectDynamicsProcessorPreset>(this, NAME_None, RF_Transient);
	FSubmixEffectDynamicsProcessorSettings D;
	D.DynamicsProcessorType = ESubmixEffectDynamicsProcessorType::Limiter;
	D.PeakMode = ESubmixEffectDynamicsPeakMode::Peak;
	D.LinkMode = ESubmixEffectDynamicsChannelLinkMode::Average;
	D.LookAheadMsec = 4.f;
	D.AttackTimeMsec = 2.f;
	D.ReleaseTimeMsec = 140.f;
	D.ThresholdDb = -2.5f;
	D.KneeBandwidthDb = 4.f;
	Limit->SetSettings(D);
	UAudioMixerBlueprintLibrary::AddMasterSubmixEffect(this, Limit);
	// what comes back from the walls, where there are any
	static TWeakObjectPtr<USoundSubmix> One;
	static uint32 Where = MAX_uint32;
	if (Dev)
	{
		// In a finished game the mixer puts whatever is registered into the root and never takes it out again. If that belonged to
		// this map, the map could never go, and the game would stop dead on the way to the next one. So: one for all maps, and of none
		Echo = Where == Dev->DeviceID ? One.Get() : nullptr;
	}
	if (Dev && !Echo)
	{
		Echo = NewObject<USoundSubmix>(GetTransientPackage(), NAME_None, RF_Transient);
		Echo->ParentSubmix = &Dev->GetMainSubmixObject();
		Dev->RegisterSoundSubmix(Echo, true);
		Room = NewObject<USubmixEffectReverbPreset>(GetTransientPackage(), NAME_None, RF_Transient);
		Room->AddToRoot();
		FSubmixEffectReverbSettings R;
		R.ReflectionsDelay = 0.012f;
		R.ReflectionsGain = 0.55f;
		R.LateDelay = 0.03f;
		R.DecayTime = 2.1f;
		R.DecayHFRatio = 0.62f;
		R.Density = 0.9f;
		R.Diffusion = 0.8f;
		R.LateGain = 1.1f;
		R.WetLevel = 0.8f;
		R.DryLevel = 0.f;
		Room->SetSettings(R);
		UAudioMixerBlueprintLibrary::AddSubmixEffect(this, Echo, Room);
		One = Echo;
		Where = Dev->DeviceID;
	}
	if (Echo) Dev->SetSubmixOutputVolume(Echo, 0.f);
	Tune = NewObject<UTipMusic>(this, NAME_None, RF_Transient);
	Tune->SetupAttachment(RootComponent);
	Tune->RegisterComponent();
	if (Dev) Tune->Start();
}

void ATipSound::Tape(const FString& File)
{
	const UTipSettings* S = UTipSettings::Get();
	if (!Recorder) return;
	const bool bSaved = Recorder->Save(File);      // not inside of the log line: a finished game has none
	UE_LOG(LogTip, Display, TEXT("The tape is %s: %d channels, volume %.2f, ambience %.2f, music %.2f, interface %.2f"), bSaved ? TEXT("written") : TEXT("lost"), Recorder->Out, S->Volume, S->Ambience, S->Swells, S->UiVolume);
}

void ATipSound::Music(FName Piece, FName First, float Level, float Dull, float Thin, float Fade)
{
	if (!Tune) return;
	Tune->Want(Piece, First, Fade);
	Tune->Mix(Level * Bus(BusSwell) * 0.62f, FMath::Max(Dull, !bUnderNow ? 0.f : bFishEars ? 0.10f : 0.7f), Thin);
}

void ATipSound::EndPlay(const EEndPlayReason::Type Why)
{
	if (Limit) UAudioMixerBlueprintLibrary::RemoveMasterSubmixEffect(this, Limit);
	if (FAudioDevice* Dev = GetWorld() ? GetWorld()->GetAudioDeviceRaw() : nullptr)
	{
		if (Recorder) Dev->UnregisterSubmixBufferListener(Recorder.ToSharedRef(), Dev->GetMainSubmixObject());
		if (Echo) Dev->SetSubmixOutputVolume(Echo, 0.f);
	}
	Recorder.Reset();
	Echo = nullptr;
	if (Tune) Tune->Stop();
	for (UAudioComponent* C : Keep) if (C) C->Stop();
	Super::EndPlay(Why);
}

ATipSound::FSpec* ATipSound::Spec(FName Name)
{
	FSpec* S = Specs.Find(Name);
	if (!S) { static TSet<FName> Told; if (!Told.Contains(Name)) { Told.Add(Name); UE_LOG(LogTip, Warning, TEXT("No such sound: %s"), *Name.ToString()); } }
	return S;
}

float ATipSound::Bus(FName B) const
{
	if (bMute) return 0.f;
	// tests: only the music, or everything else
	static const int32 Only = [] { FString V; return !Taping() || !FParse::Value(FCommandLine::Get(), TEXT("bellyonly="), V) ? 0 : V == TEXT("music") ? 1 : 2; }();
	if (Only && (Only == 1) != (B == BusSwell)) return 0.f;
	const UTipSettings* S = UTipSettings::Get();
	// what the ear takes for half as loud is a lot less than half the number
	auto Curve = [](float X) { return X * X; };
	const float All = Curve(S->Volume) * 2.4f;
	if (B == BusUi) return All * Curve(S->UiVolume) * 1.6f;
	if (B == BusAir) return All * Curve(S->Ambience) * 1.4f * Veil * (1.f - 0.35f * Duck);
	if (B == BusSwell) return All * Curve(S->Swells) * 2.2f;
	return All * Veil * (1.f - 0.18f * Duck);
}

UAudioComponent* ATipSound::Fresh(float Range)
{
	UAudioComponent* C = NewObject<UAudioComponent>(this, NAME_None, RF_Transient);
	C->bAutoActivate = false;
	C->bAutoDestroy = false;
	C->bIsUISound = true;
	C->SetupAttachment(RootComponent);
	C->SetUsingAbsoluteLocation(true);
	C->RegisterComponent();
	Keep.Add(C);
	(void)Range;
	return C;
}

namespace
{
	/** Sets up how a sound gets quieter with distance. Range 0: it has no place */
	void Reach(UAudioComponent* C, float Range)
	{
		C->bAllowSpatialization = Range > 0.f;
		C->bOverrideAttenuation = Range > 0.f;
		if (Range <= 0.f) return;
		FSoundAttenuationSettings& A = C->AttenuationOverrides;
		A.bAttenuate = true;
		A.bSpatialize = true;
		A.AttenuationShape = EAttenuationShape::Sphere;
		A.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
		A.dBAttenuationAtMax = -52.f;
		const float Close = FMath::Clamp(Range * 0.05f, 0.8f, 9.f) * 100.f;
		A.AttenuationShapeExtents = FVector(Close, 0.f, 0.f);
		A.FalloffDistance = Range * 100.f;
		// right next to the ear it must not jump from side to side
		A.NonSpatializedRadiusStart = FMath::Min(Close, 160.f);
		A.NonSpatializedRadiusEnd = 30.f;
		// far things lose their treble
		A.bAttenuateWithLPF = true;
		A.LPFRadiusMin = Range * 25.f;
		A.LPFRadiusMax = Range * 100.f;
		A.LPFFrequencyAtMin = 20000.f;
		A.LPFFrequencyAtMax = 2600.f;
	}
}

void ATipSound::Muffle(UAudioComponent* C, FName InBus, bool bPlaced) const
{
	const bool bDull = bUnderNow && InBus != BusUi && InBus != BusSwell && !(InBus == BusAir && !bPlaced);
	C->SetLowPassFilterEnabled(bDull);
	if (bDull) C->SetLowPassFilterFrequency(bFishEars ? 4600.f : 620.f);
}

/** What happens in the world comes back from the walls; what only exists on the screen does not */
void ATipSound::Echoes(UAudioComponent* C, FName InBus) const { if (Echo && (InBus == BusWorld || InBus == BusVoice)) C->SetSubmixSend(Echo, 1.f); }

void ATipSound::Start(FSpec& S, const FVector* At, float Volume, float Pitch, int32 File)
{
	if (!S.Files.Num()) return;
	const float Range = At ? S.Range : 0.f;
	const float Dist = At ? (float)FVector::Dist(*At, EarAt) * 0.01f : 0.f;
	if (At && Range > 0.f && Dist > Range * 1.05f) return;
	int32 i = File >= 0 ? File % S.Files.Num() : FMath::RandHelper(S.Files.Num());
	if (File < 0 && S.Files.Num() > 1 && i == S.Last) i = (i + 1 + FMath::RandHelper(S.Files.Num() - 1)) % S.Files.Num();
	S.Last = i;
	USoundWave* W = TipAssets::Sound(S.Files[i]);
	if (!W) return;
	FVoice* V = Voices.FindByPredicate([this](const FVoice& X) { return Now >= X.Until || !X.C->IsPlaying(); });
	if (!V)
	{
		if (Voices.Num() < MostVoices) { V = &Voices.AddDefaulted_GetRef(); V->C = Fresh(Range); }
		else
		{
			// the one that is closest to its end makes room
			V = &Voices[0];
			for (FVoice& X : Voices) if (X.Until < V->Until) V = &X;
			V->C->Stop();
		}
	}
	V->Base = S.Volume * Volume;
	V->Bus = S.Bus;
	V->bPlaced = Range > 0.f;
	const float P = FMath::Clamp(Pitch * (1.f + FMath::FRandRange(-S.Vary, S.Vary)), 0.25f, 3.f);
	V->Until = Now + W->Duration / P + 0.1;
	UAudioComponent* C = V->C;
	Reach(C, Range);
	if (At) C->SetWorldLocation(*At);
	C->SetSound(W);
	C->SetPitchMultiplier(P);
	C->SetVolumeMultiplier(FMath::Max(V->Base * Bus(S.Bus), 0.0001f));
	Muffle(C, S.Bus, V->bPlaced);
	C->Play();
	Echoes(C, S.Bus);
}

void ATipSound::Play(FName Name, const FVector& At, float Volume, float Pitch, int32 File)
{
	FSpec* S = Spec(Name);
	if (!S || Volume <= 0.f) return;
	// sound needs a while from far away
	const float Dist = (float)FVector::Dist(At, EarAt) * 0.01f;
	if (S->Range > 100.f && Dist > 25.f) { Later.Add({ Name, At, Volume, Pitch, Dist / 340.f, File, true }); return; }
	Start(*S, &At, Volume, Pitch, File);
}

void ATipSound::Near(FName Name, float Volume, float Pitch, int32 File, float Delay)
{
	FSpec* S = Spec(Name);
	if (!S || Volume <= 0.f) return;
	if (Delay > 0.f) { Later.Add({ Name, FVector::ZeroVector, Volume, Pitch, Delay, File, false }); return; }
	// the same little sound twice in one moment is only louder
	if (S->Bus == BusUi && Now - S->At < 0.035) return;
	S->At = Now;
	Start(*S, nullptr, Volume, Pitch, File);
}

void ATipSound::Loop(int32 Id, FName Name, float Volume, float Pitch, const FVector* At, float In, float Out)
{
	FLoop* L = Loops.Find(Id);
	if (L && L->Name != Name) { if (L->C) { L->C->Stop(); L->C->DestroyComponent(); Keep.Remove(L->C); } Loops.Remove(Id); L = nullptr; }
	if (!L)
	{
		FSpec* S = Volume > 0.002f ? Spec(Name) : nullptr;
		if (!S || !S->Files.Num()) return;
		if (At && S->Range > 0.f && FVector::Dist(*At, EarAt) * 0.01 > S->Range) return;
		USoundWave* W = TipAssets::Sound(S->Files[0]);
		if (!W) return;
		L = &Loops.Add(Id);
		L->Name = Name;
		L->Bus = S->Bus;
		L->Base = S->Volume;
		L->bPlaced = At != nullptr && S->Range > 0.f;
		L->C = Fresh(S->Range);
		Reach(L->C, L->bPlaced ? S->Range : 0.f);
		if (At) L->C->SetWorldLocation(*At);
		L->C->SetSound(W);
		L->C->SetVolumeMultiplier(0.0001f);
		L->C->SetPitchMultiplier(FMath::Clamp(Pitch, 0.25f, 3.f));
		// two of the same must not run in step
		L->C->Play(FMath::FRandRange(0.f, FMath::Max(W->Duration - 0.2f, 0.f)));
		Echoes(L->C, L->Bus);
	}
	L->bAsked = true;
	L->Want = Volume;
	L->Pitch = Pitch;
	L->In = In;
	L->Out = Out;
	if (At && L->C) L->C->SetWorldLocation(*At);
}

void ATipSound::Tool(int32 Who, int32 Level, bool bOn, bool bBites, const FVector* At)
{
	FTool* T = Tools.Find(Who);
	if (!T) { if (!bOn) return; T = &Tools.Add(Who); }
	Level = FMath::Clamp(Level, 0, 6);
	auto One = [&](const TCHAR* What) { const FName N(*FString::Printf(TEXT("tool_%d_%s"), T->Level, What)); if (At) Play(N, *At); else Near(N); };
	if (bOn && T->bOn && T->Level != Level) { One(TEXT("stop")); T->bOn = false; }
	if (bOn != T->bOn)
	{
		// letting go for a blink does not start the whole machine again
		if (bOn) { T->Level = Level; if (T->T > 0.12f || T->T == 0.f) One(TEXT("start")); }
		else One(TEXT("stop"));
		T->bOn = bOn;
		T->T = 0.f;
	}
	if (!bOn) return;
	T->Bite += ((bBites ? 1.f : 0.f) - T->Bite) * 0.12f;
	Loop(10000 + Who, *FString::Printf(TEXT("tool_%d_loop"), T->Level), 1.f, FMath::Lerp(1.02f, 0.97f, T->Bite), At, ToolIn[T->Level], 0.1f);
	if (T->Bite > 0.1f) Loop(20000 + Who, "steam_loop", T->Bite, 0.94f + 0.02f * T->Level, At, 0.2f, 0.18f);
}

void ATipSound::Swell(FName Name, float Delay)
{
	if (SwellLeft > 4.f && SwellC && SwellC->IsPlaying()) return;
	SwellNext = Name;
	SwellIn = Delay;
}

void ATipSound::StopSwell(float Fade)
{
	SwellNext = NAME_None;
	if (SwellC && SwellC->IsPlaying()) SwellC->FadeOut(Fade, 0.f);
	SwellLeft = 0.f;
}

void ATipSound::Hush()
{
	for (auto& L : Loops) if (L.Value.C) { L.Value.C->Stop(); L.Value.C->DestroyComponent(); Keep.Remove(L.Value.C); }
	Loops.Reset();
	Tools.Reset();
	Later.Reset();
	for (FVoice& V : Voices) if (V.bPlaced) { V.C->Stop(); V.Until = 0.0; }
}

void ATipSound::Step(const FVector& Ear, bool bUnder, float Dt)
{
	Now += Dt;
	EarAt = Ear;
	const float HallTo = HallNow + (Hall - HallNow) * Tip::Follow(Hall > HallNow ? 7.f : 2.2f, Dt);
	if (Echo && FMath::Abs(HallTo - HallNow) > 1e-4f) if (FAudioDevice* Dev = GetWorld()->GetAudioDeviceRaw()) Dev->SetSubmixOutputVolume(Echo, HallTo < 0.01f ? 0.f : HallTo);
	HallNow = HallTo;
	const bool bDive = bUnder != bUnderNow;
	bUnderNow = bUnder;
	for (auto& T : Tools) T.Value.T += Dt;
	for (int32 i = Later.Num() - 1; i >= 0; --i)
	{
		FLater& L = Later[i];
		if ((L.Left -= Dt) > 0.f) continue;
		const FLater X = L;
		Later.RemoveAtSwap(i);
		if (FSpec* S = Spec(X.Name)) Start(*S, X.bPlaced ? &X.At : nullptr, X.Volume, X.Pitch, X.File);
	}
	for (FVoice& V : Voices) if (Now < V.Until)
	{
		V.C->SetVolumeMultiplier(FMath::Max(V.Base * Bus(V.Bus), 0.0001f));
		if (bDive) Muffle(V.C, V.Bus, V.bPlaced);
	}
	for (auto It = Loops.CreateIterator(); It; ++It)
	{
		FLoop& L = It.Value();
		const float Want = L.bAsked ? L.Want : 0.f;
		// evenly up, so that start sound and loop add up to one
		if (Want > L.Now) L.Now = FMath::Min(Want, L.Now + Dt * FMath::Max(Want, 0.2f) / FMath::Max(L.In, 0.02f));
		else L.Now = FMath::Max(Want, L.Now - Dt * FMath::Max(L.Now, 0.4f) / FMath::Max(L.Out, 0.02f));
		if (!L.bAsked && L.Now <= 0.002f)
		{
			L.C->Stop();
			L.C->DestroyComponent();
			Keep.Remove(L.C);
			It.RemoveCurrent();
			continue;
		}
		L.C->SetVolumeMultiplier(FMath::Max(L.Now * L.Base * Bus(L.Bus), 0.0001f));
		L.C->SetPitchMultiplier(FMath::Clamp(L.Pitch, 0.25f, 3.f));
		Muffle(L.C, L.Bus, L.bPlaced);
		L.bAsked = false;
	}
	// ---- the rare big moments
	if (!SwellNext.IsNone() && (SwellIn -= Dt) <= 0.f)
	{
		if (FSpec* S = Spec(SwellNext))
			if (USoundWave* W = TipAssets::Sound(S->Files[0]))
			{
				if (!SwellC) { SwellC = Fresh(0.f); Reach(SwellC, 0.f); }
				SwellC->Stop();
				SwellC->SetSound(W);
				SwellBase = S->Volume;
				SwellC->SetVolumeMultiplier(FMath::Max(SwellBase * Bus(BusSwell), 0.0001f));
				SwellC->Play();
				SwellLeft = W->Duration;
			}
		SwellNext = NAME_None;
	}
	SwellLeft = FMath::Max(0.f, SwellLeft - Dt);
	Duck += ((SwellLeft > 1.5f ? 1.f : 0.f) - Duck) * Tip::Follow(1.2f, Dt);
	if (SwellC && SwellLeft > 0.f) SwellC->SetVolumeMultiplier(FMath::Max(SwellBase * Bus(BusSwell), 0.0001f));
}
