// Automatic test runs with pictures:  Bellyache -bellytest=menus|play|death|race -bellylevel=3 -bellyout=<folder>
#include "Belly/BellyBot.h"
#include "Belly/BellyGame.h"
#include "Belly/BellyLevels.h"
#include "Belly/BellySave.h"
#include "Belly/BellyStage.h"
#include "Belly/BellySteam.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "HAL/PlatformMisc.h"
#include "Misc/App.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Test/TipScript.h"
#include "Tip.h"
#include "UnrealClient.h"

namespace
{
	struct FStep { float At; TFunction<void()> Do; };
	struct FPlan { bool bMade = false, bRacing = false, bEnd = false; TArray<FStep> Steps; int32 Next = 0; float T = 0.f; FString Kind, Out; int32 Level = 1, Shots = 0; double Expect = -1.0, LastShot = 0.0; double Began = 0.0; int32 Frames = 0; };
	FPlan& Plan() { static FPlan P; return P; }

	void Shot(const FString& Name) { FScreenshotRequest::RequestScreenshot(Plan().Out / Name + TEXT(".png"), true, false); }
	/** Into the log, and into a file of its own: a finished game writes no log */
	void Note(const FString& Text)
	{
		UE_LOG(LogTip, Display, TEXT("%s"), *Text);
		FFileHelper::SaveStringToFile(Text + LINE_TERMINATOR, *(Plan().Out / FString::Printf(TEXT("test_%s_%d.txt"), *Plan().Kind, Plan().Level)), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	}
	void Leave() { Note(FString::Printf(TEXT("TEST end"))); FPlatformMisc::RequestExit(false); }
}

void ABellyStage::Test(float Dt)
{
	if (!UTipScript::Active()) return;
	FPlan& P = Plan();
	if (!P.bMade)
	{
		P.bMade = true;
		FParse::Value(FCommandLine::Get(), TEXT("bellytest="), P.Kind);
		FParse::Value(FCommandLine::Get(), TEXT("bellylevel="), P.Level);
		if (!FParse::Value(FCommandLine::Get(), TEXT("bellyout="), P.Out)) P.Out = FPaths::ProjectSavedDir() / TEXT("Shots");
		if (P.Kind != TEXT("host") && P.Kind != TEXT("join") && P.Kind != TEXT("steam")) { FApp::SetUseFixedTimeStep(true); FApp::SetFixedDeltaTime(P.Kind == TEXT("marathon") ? 1.0 / 20.0 : 1.0 / 60.0); }
		UBellySave* S0 = UBellySave::Get();
		if (!UTipScript::Slot().IsEmpty()) Note(FString::Printf(TEXT("TEST book: level %d best %.2f, medal %d, %d times, %d points, rage %d, marathon %.2f"), P.Level, S0->Of(P.Level).Best, S0->Of(P.Level).Medal, S0->Of(P.Level).Top.Num(), S0->Points(), S0->Deaths, S0->Marathon));
		if (P.Kind == TEXT("menus"))
		{
			// a book that has something in it
			for (int32 i = 1; i <= 6; ++i) { FBellyLevelSave& B = S0->Of(i); B.bDone = true; B.Medal = (i * 3) % 4; B.Best = 14.f + i * 3.7f; B.Fish = i & 7; B.Deaths = i * i * 3; B.Top = { B.Best, B.Best + 1.3f, B.Best + 4.f }; S0->Deaths += B.Deaths; }
			float T = 2.f;
			const auto See = [&](EBellyPage To, const TCHAR* Name) { P.Steps.Add({ T, [this, To] { Turn(To); } }); P.Steps.Add({ T + 1.6f, [Name] { Shot(Name); } }); T += 2.f; };
			P.Steps.Add({ 1.8f, [] { Shot(TEXT("title")); } });
			See(EBellyPage::Levels, TEXT("levels"));
			See(EBellyPage::Hats, TEXT("hats"));
			See(EBellyPage::Settings, TEXT("settings"));
			See(EBellyPage::Net, TEXT("net"));
			See(EBellyPage::Help, TEXT("help"));
			P.Steps.Add({ T + 0.5f, [] { Leave(); } });
		}
		else if (P.Kind == TEXT("play"))
		{
			P.Steps.Add({ 0.5f, [this, &P]
			{
				FBellyPlan Q;
				Q.Width = 300;
				FBellyResult R = BellyBot::Solve(BellyLevels::Get(P.Level), Q);
				for (const int32 Wide : { 800, 1600, 3000 }) if (!R.bDone) { Q.Width = Wide; R = BellyBot::Solve(BellyLevels::Get(P.Level), Q); }
				P.Expect = R.bDone ? R.Time : -1.0;
				Auto = R.Inputs;
				Open(P.Level, EBellyMode::Ready);
				Turn(EBellyPage::Play);
				P.bRacing = true;
			} });
		}
		else if (P.Kind == TEXT("marathon"))
		{
			// nothing to look at, so as fast as the machine can draw it
			for (const TCHAR* Name : { TEXT("r.VSync"), TEXT("t.MaxFPS") }) if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name)) V->Set(0, ECVF_SetByConsole);
			FApp::SetBenchmarking(true);                                // does not wait for the clock on the wall
			P.Steps.Add({ 0.5f, [this] { StartMarathon(); } });
		}
		else if (P.Kind == TEXT("death"))
		{
			// slides straight ahead and never steers
			P.Steps.Add({ 0.5f, [this, &P] { FBellyInput In; In.Want = FVector2D(1, 0); Auto.Init(In, 120 * 60); Open(P.Level, EBellyMode::Ready); Turn(EBellyPage::Play); } });
			for (int32 i = 0; i < 9; ++i) P.Steps.Add({ 4.5f + i * 1.1f, [i] { Shot(FString::Printf(TEXT("death_%d"), i)); } });
			P.Steps.Add({ 14.5f, [this] { Note(FString::Printf(TEXT("TEST deaths %d"), S.Deaths)); Turn(EBellyPage::Pause); } });
			P.Steps.Add({ 15.2f, [] { Shot(TEXT("pause")); } });
			P.Steps.Add({ 15.6f, [] { Leave(); } });
		}
		else if (P.Kind == TEXT("host"))
		{
			P.Steps.Add({ 1.f, [this] { if (!Boss->Online()) Boss->Host(BellySteam::Loop()); } });
		}
		else if (P.Kind == TEXT("join"))
		{
			P.Steps.Add({ 6.f, [this] { if (!Boss->Online()) Boss->Join(TEXT("127.0.0.1")); } });
		}
	}
	if (Cover > 0.f) return;
	// ---- opens a real race on Steam, looks at it and leaves again. The lobby of a test is private
	if (P.Kind == TEXT("steam"))
	{
		static int32 At = 0;
		static float Since = 0.f;
		Since += Dt;
		const bool bUp = BellySteam::Shown();
		if (At == 0 && Since > 2.f) { Note(FString::Printf(TEXT("TEST steam: ready %d"), BellySteam::Ready())); if (!BellySteam::Ready()) { Leave(); At = 9; return; } Boss->Host(true); At = 1; Since = 0.f; }
		else if (At == 1 && bUp && Since > 3.f) { const UNetDriver* N = GetWorld()->GetNetDriver(); Note(FString::Printf(TEXT("TEST steam: lobby is up, hosting %d, driver %s"), Boss->Hosting(), N ? *N->GetClass()->GetName() : TEXT("none"))); Turn(EBellyPage::Lobby); Shot(TEXT("steam_lobby")); At = 2; Since = 0.f; }
		else if (At == 2 && Since > 1.f) { Boss->Leave(); At = 3; Since = 0.f; }
		else if (At == 3 && Since > 2.f && !Boss->Online()) { Note(FString::Printf(TEXT("TEST steam: left, lobby still there %d"), bUp)); Boss->Host(); At = 4; Since = 0.f; }
		else if (At == 4 && Since > 2.f && Boss->Hosting()) { const UNetDriver* N = GetWorld()->GetNetDriver(); Note(FString::Printf(TEXT("TEST steam: then by address, driver %s, lobby %d"), N ? *N->GetClass()->GetName() : TEXT("none"), bUp)); At = 5; Leave(); }
		if (At < 5 && Since > 25.f) { Note(FString::Printf(TEXT("TEST steam: stuck at step %d, %s"), At, *BellyNet::Trouble)); At = 5; Leave(); }
		return;
	}
	P.T += Dt;
	++P.Frames;
	while (P.Steps.IsValidIndex(P.Next) && P.Steps[P.Next].At <= P.T) { const TFunction<void()> Do = P.Steps[P.Next++].Do; Do(); }

	if (P.bRacing)
	{
		if (Mode == EBellyMode::Ready && P.Shots == 0 && ModeT > 1.2f) { Shot(FString::Printf(TEXT("L%02d_00_ready"), P.Level)); P.Shots = 1; }
		const double Gap = FMath::Max(1.0, P.Expect / 8.0);
		if (Mode == EBellyMode::Run && S.Run > P.LastShot + Gap) { P.LastShot = S.Run; Shot(FString::Printf(TEXT("L%02d_%02d"), P.Level, P.Shots++)); }
		if (Mode == EBellyMode::Done && !P.bEnd && Page == EBellyPage::Result && PageT > 2.2f) { P.bEnd = true; Note(FString::Printf(TEXT("TEST level %d: finished in %.3f s, the bot said %.3f, %d deaths, medal %d"), P.Level, WonTime, P.Expect, S.Deaths, WonMedal)); if (UTipScript::Writes()) Note(FString::Printf(TEXT("TEST saved: before %.2f, record %d, ghosts on the ice %d"), WonBefore, bRecord, Others.Num())); Shot(FString::Printf(TEXT("L%02d_result"), P.Level)); P.T = 0.f; }
		if (P.bEnd && P.T > 0.3f) Leave();
		if (S.Run > 120.0) { Note(FString::Printf(TEXT("TEST level %d: never arrived, at %.1f of %.1f m"), P.Level, S.Best, L->Length())); Leave(); }
	}

	if (P.Kind == TEXT("marathon") && bMarathon)
	{
		static int32 Ready = 0;
		if (Mode == EBellyMode::Ready && Ready != L->Number)
		{
			Ready = L->Number;
			FBellyPlan Q;
			Q.Width = 300;
			FBellyResult R = BellyBot::Solve(*L, Q);
			if (!R.bDone) { Q.Width = 800; R = BellyBot::Solve(*L, Q); }
			Auto = R.Inputs;
			Note(FString::Printf(TEXT("TEST marathon: level %d begins, clock %.2f, the bot will need %.2f"), L->Number, MarathonTime, R.Time));
		}
		if (S.Run > 120.0 && !P.bEnd) { P.bEnd = true; Note(FString::Printf(TEXT("TEST marathon: never arrived in level %d"), L->Number)); Leave(); }
		if (Page == EBellyPage::Result && PageT > 2.f && !P.bEnd) { P.bEnd = true; Shot(TEXT("marathon_result")); P.T = 0.f; Note(FString::Printf(TEXT("TEST marathon: home after %.2f, %d deaths, in the book %.2f"), MarathonTime, MarathonDeaths, UBellySave::Get()->Marathon)); }
		if (P.bEnd && P.T > 0.4f) Leave();
	}

	// ---- two programs that race each other. Both let the bot play; the guest is slower
	if (P.Kind == TEXT("host") || P.Kind == TEXT("join"))
	{
		const bool bHost = P.Kind == TEXT("host");
		const ABellyState* G = GetWorld()->GetGameState<ABellyState>();
		if (!Boss->Online() || !G) { if (P.T > 90.f) { Note(FString::Printf(TEXT("TEST no connection: %s"), *BellyNet::Trouble)); Leave(); } return; }
		if (Auto.IsEmpty())
		{
			FBellyPlan Q;
			Q.Width = 200;
			Q.Pace = bHost ? 0.0 : 14.0;
			Auto = BellyBot::Solve(BellyLevels::Get(1), Q).Inputs;
			if (Auto.IsEmpty()) Auto.Init(FBellyInput(), 1);
		}
		static int32 At = 0;
		static float Since = 0.f;
		Since += Dt;
		ABellyGameMode* M = GetWorld()->GetAuthGameMode<ABellyGameMode>();
		const TCHAR* Who = bHost ? TEXT("host") : TEXT("guest");
		if (At == 0 && G->PlayerArray.Num() >= 2 && Since > 4.f) { Shot(FString::Printf(TEXT("net_%s_lobby"), Who)); At = 1; Since = 0.f; }
		else if (At == 1 && Since > 1.5f) { if (M && G->Phase == EBellyPhase::Lobby) { M->Pick(1); M->StartRace(); } if (G->Phase == EBellyPhase::Race) { At = 2; Since = 0.f; } }
		else if (At == 2 && Mode == EBellyMode::Run && S.Run > 3.0) { Shot(FString::Printf(TEXT("net_%s_race"), Who)); Note(FString::Printf(TEXT("TEST %s sees %d others, the first %s"), Who, Others.Num(), Others.Num() && Others[0].bShown ? TEXT("is visible") : TEXT("is hidden"))); At = 3; Since = 0.f; }
		else if (At == 3 && G->Phase == EBellyPhase::Results && Page == EBellyPage::Result && PageT > 1.5f)
		{
			Shot(FString::Printf(TEXT("net_%s_result"), Who));
			for (const APlayerState* Q : G->PlayerArray) if (const ABellyPlayer* B = Cast<ABellyPlayer>(Q)) Note(FString::Printf(TEXT("TEST %s sees: %s in %.2f s, %d points"), Who, *B->Nick, B->Result, B->Points));
			At = 4; Since = 0.f;
		}
		else if (At == 4 && Since > (bHost ? 3.f : 0.5f)) { At = 5; Leave(); }
		if (Since > 70.f) { Note(FString::Printf(TEXT("TEST %s: stuck at step %d"), Who, At)); Leave(); }
	}
}
