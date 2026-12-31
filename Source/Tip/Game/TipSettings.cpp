#include "Game/TipSettings.h"

#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Guid.h"
#include "Misc/Parse.h"
#include "RHI.h"
#include "Tip.h"

UTipSettings* UTipSettings::Get()
{
	UTipSettings* S = GetMutableDefault<UTipSettings>();
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		if (S->Id.IsEmpty()) { S->Id = FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower(); S->Store(); }
		// several test players on one computer share this file
		FParse::Value(FCommandLine::Get(), TEXT("tipname="), S->Name);
		FParse::Value(FCommandLine::Get(), TEXT("tipid="), S->Id);
		FParse::Value(FCommandLine::Get(), TEXT("tipcolour="), S->Colour);
		FParse::Value(FCommandLine::Get(), TEXT("tiphat="), S->Hat);
		FParse::Value(FCommandLine::Get(), TEXT("tipquality="), S->Quality);
	}
	return S;
}

FString UTipSettings::NiceName() const
{
	FString N = Name.TrimStartAndEnd().Left(16);
	return N.IsEmpty() ? TEXT("Penguin") : N;
}

const FString& UTipSettings::Pid() const { return Id; }

void UTipSettings::Store()
{
	// tests never write into the player's own settings
	if (FCString::Strifind(FCommandLine::Get(), TEXT("-bellytest"))) return;
	SaveConfig();
}

void UTipSettings::Apply(bool bWindow)
{
	UGameUserSettings* G = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!G) return;
	const int32 Q = Level();
	G->ValidateSettings();                         // on a first start this throws everything away: before the values are set
	G->SetViewDistanceQuality(Q);
	G->SetAntiAliasingQuality(FMath::Max(1, Q));
	G->SetShadowQuality(FMath::Max(1, Q));        // without any the ice shines from all sides
	G->SetPostProcessingQuality(FMath::Max(1, Q));
	G->SetTextureQuality(3);
	G->SetVisualEffectQuality(Q);
	G->SetFoliageQuality(Q);
	G->SetShadingQuality(Q);
	G->SetReflectionQuality(Q);
	G->SetVSyncEnabled(bVSync);
	G->SetFrameRateLimit((float)FrameLimit);
	if (bWindow)
	{
		const EWindowMode::Type M = WindowMode == 0 ? EWindowMode::Fullscreen : WindowMode == 1 ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed;
		G->SetFullscreenMode(M);
		if (M != EWindowMode::Windowed) G->SetScreenResolution(G->GetDesktopResolution());
		G->ApplyResolutionSettings(false);
	}
	G->ApplyNonResolutionSettings();
	auto Put = [](const TCHAR* Name, float To) { if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name)) V->Set(To, ECVF_SetByCode); };
	Put(TEXT("r.ScreenPercentage"), FMath::Clamp(RenderScale, 40.f, 100.f));
	// the good way to smooth edges takes a third of the whole time on small graphics cards
	Put(TEXT("r.AntiAliasingMethod"), Q == 0 ? 2.f : 4.f);
	Put(TEXT("r.AmbientOcclusionLevels"), Q == 0 ? 0.f : -1.f);
	if (!FCString::Strifind(FCommandLine::Get(), TEXT("-bellytest"))) G->SaveSettings();
	// on a first start the engine has just thrown away the file in which both live
	Store();
}

void UTipSettings::Start()
{
	static bool bOnce = false;
	if (bOnce) return;
	bOnce = true;
	const UGameUserSettings* G = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	const EWindowMode::Type M = WindowMode == 0 ? EWindowMode::Fullscreen : WindowMode == 1 ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed;
	const bool bGiven = FCString::Strifind(FCommandLine::Get(), TEXT("-windowed")) || FCString::Strifind(FCommandLine::Get(), TEXT("-fullscreen"));
	Apply(G && !bGiven && G->GetFullscreenMode() != M);
}

void UTipSettings::Measure(float Dt, float Share)
{
	static float Seen = 0.f;
	static bool bFree = false;
	static TArray<float> Took;
	if (Quality >= 0 || Dt < 0.f)
	{
		if (bFree) { bFree = false; Apply(false); }
		Seen = 0.f;
		Took.Reset();
		return;
	}
	// not before everything is on the screen and all shaders are there
	Seen += FMath::Min(Dt, 0.1f);
	if (Seen < 1.f) return;
	UGameUserSettings* G = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!G) return;
	if (!bFree)
	{
		// a graphics card that waits for the screen slows down and would look worse than it is
		bFree = true;
		G->SetVSyncEnabled(false);
		G->SetFrameRateLimit(0.f);
		G->ApplyNonResolutionSettings();
	}
	if (Seen < 2.2f) return;
	const float Gpu = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
	Took.Add(Gpu > 0.05f ? Gpu : Dt * 1000.f);
	if (Seen < 3.6f || Took.Num() < 12) return;
	Took.Sort();
	// T: the title screen at the high level, with a race behind it. Ultra takes 1.2 times as long, medium 0.8 times, low 0.55 times
	const float T = Took[Took.Num() / 2] / Share;
	Quality = T < 6.f ? 3 : T < 11.f ? 2 : T < 15.5f ? 1 : 0;
	RenderScale = T < 23.f ? 100.f : FMath::Clamp(5.f * FMath::RoundToFloat(20.f * FMath::Sqrt(23.f / T)), 50.f, 100.f);
	UE_LOG(LogTip, Display, TEXT("The title screen takes %.2f ms: quality %d, %.0f%%"), T, Quality, RenderScale);
	bFree = false;
	Apply(false);
	Store();
}
