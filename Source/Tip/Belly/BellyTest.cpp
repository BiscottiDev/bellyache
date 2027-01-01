// Automatic test runs with pictures:  Bellyache -bellytest=<kind> -bellylevel=3 -bellyout=<folder>
//
//   menus   every page once                      tour    looks at a level from twelve places
//   play    a whole race, driven by a pilot      speed   how long a picture takes, in real time
//   show    the race behind the menus, on a circuit of one's choice
//   death   dies in every way there is           grand   the Grand Slide, only the end of every race
//   clock   alone against the clock, twice       host, join, steam   with others
//   keys    presses every key and button there is, and looks what comes of it
//   mix     the start, the last lap and the finish in real time, and all that could be heard goes into a file (with -bellytape)
#include "Audio/TipMusic.h"
#include "Audio/TipSound.h"
#include "Belly/BellyGame.h"
#include "Belly/BellyLevels.h"
#include "Belly/BellyPad.h"
#include "Belly/BellySave.h"
#include "Belly/BellyStage.h"
#include "Belly/BellyUi.h"
#include "Belly/BellySteam.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Test/TipScript.h"
#include "Tip.h"
#include "UnrealClient.h"
#include "Game/TipSettings.h"
#include "RHI.h"
#include "UObject/ReferenceChainSearch.h"
#include "UObject/UObjectIterator.h"

namespace
{
	struct FStep { float At; TFunction<void()> Do; };
	struct FPlan
	{
		bool bMade = false, bEnd = false;
		TArray<FStep> Steps;
		int32 Next = 0, Level = 1, Shots = 0, At = 0, Frames = 0, Races = 0;
		float T = 0.f, Since = 0.f;
		FString Kind, Out;
		double LastShot = 0.0, Began = 0.0, Last = 0.0;
	int32 Party = 0, Gpus = 0;
	double Gpu = 0.0;
		TArray<float> Took;
		struct FView { double Way = 0.0, Hour = -1.0, Up = 0.0, Round = 0.0; int32 Cut = 0; };
		TArray<FView> Views;               // -bellyat=metre:hour:up:round,metre...
	};
	FPlan& Plan() { static FPlan P; return P; }

	void TakeShot(const FString& Name) { FScreenshotRequest::RequestScreenshot(Plan().Out / Name + TEXT(".png"), true, false); }
	/** Into the log, and into a file of its own: a finished game writes no log */
	void Note(const FString& Text)
	{
		UE_LOG(LogTip, Display, TEXT("%s"), *Text);
		FFileHelper::SaveStringToFile(Text + LINE_TERMINATOR, *(Plan().Out / FString::Printf(TEXT("test_%s_%d.txt"), *Plan().Kind, Plan().Level)), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	}
	void Leave() { Note(TEXT("TEST end")); FPlatformMisc::RequestExit(false); }

	/** Nobody has to watch: as fast as the machine can draw it */
	void Hurry(double Step)
	{
		for (const TCHAR* Name : { TEXT("r.VSync"), TEXT("t.MaxFPS") }) if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name)) V->Set(0, ECVF_SetByConsole);
		FApp::SetUseFixedTimeStep(true);
		FApp::SetFixedDeltaTime(Step);
		FApp::SetBenchmarking(true);
	}

	/** Puts somebody there as if it had slid all the way */
	void Skip(const FBellyLevel& L, FBellyState& S, double Way, double Side, double Speed, int32 Cut = 0)
	{
		if (!L.Ribbons.IsValidIndex(Cut)) Cut = 0;
		while (BellySim::OnWay(L, Way, 0.0, Cut).bGap) Way -= 9.0;
		BellySim::Place(L, S, Way, Side, Speed);
		if (Cut)
		{
			const FBellySpot O = BellySim::OnWay(L, Way, Side, Cut);
			S.P = O.C + O.N * (FBellyState::Radius + 0.02);
			S.N = O.N;
			S.V = O.F * Speed;
			S.Yaw = FMath::Atan2(O.F.Y, O.F.X);
			S.Via = Cut;
		}
		S.Best = FMath::Max(S.Best, Way);
		while (S.Check + 1 < L.CheckCount() && L.CheckWay(S.Check + 1) <= Way) ++S.Check;
	}
}

void ABellyStage::Test(float Dt)
{
	if (!UTipScript::Active()) return;
	FPlan& P = Plan();
	const auto Net = [&P] { return P.Kind == TEXT("host") || P.Kind == TEXT("join") || P.Kind == TEXT("steam"); };
	if (!P.bMade)
	{
		P.bMade = true;
		FParse::Value(FCommandLine::Get(), TEXT("bellytest="), P.Kind);
		FParse::Value(FCommandLine::Get(), TEXT("bellylevel="), P.Level);
		if (!FParse::Value(FCommandLine::Get(), TEXT("bellyout="), P.Out)) P.Out = FPaths::ProjectSavedDir() / TEXT("Shots");
		UBellySave* Book = UBellySave::Get();
		if (!UTipScript::Slot().IsEmpty())
		{
			FString Free, Hats;
			for (int32 i = 1; i <= BellyLevels::Count; ++i) if (Book->Open(i)) Free += FString::Printf(TEXT(" %d"), i);
			for (const UBellySave::FHat& H : UBellySave::Hats()) if (Book->HasHat(H.Id)) Hats += FString(TEXT(" ")) + H.Id;
			Note(FString::Printf(TEXT("TEST book: open%s, hats%s, rivals %d"), *Free, *Hats, Book->Rival));
			const FBellyLevelSave& B = Book->Of(P.Level);
			Note(FString::Printf(TEXT("TEST book: version %d, level %d best %.2f, medal %d, lap %.2f, won %d, %d times, %d points, %d deaths, cups %d %d %d"), Book->Version, P.Level, B.Best, B.Medal, B.Lap, B.Won, B.Top.Num(), Book->Points(), Book->Deaths, Book->Cups[0], Book->Cups[1], Book->Cups[2]));
		}
		if (P.Kind == TEXT("speed")) { for (const TCHAR* Name : { TEXT("r.VSync"), TEXT("t.MaxFPS") }) if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name)) V->Set(0, ECVF_SetByConsole); }
		else if (P.Kind == TEXT("mix") || P.Kind == TEXT("pad")) { if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS"))) V->Set(60, ECVF_SetByConsole); }
		else if (!Net()) Hurry(P.Kind == TEXT("play") || P.Kind == TEXT("clock") ? 1.0 / 40.0 : 1.0 / 60.0);
		bPilot = P.Kind != TEXT("menus") && P.Kind != TEXT("show") && P.Kind != TEXT("steam") && P.Kind != TEXT("keys") && P.Kind != TEXT("pad");
		int32 Rival = 1;
		FParse::Value(FCommandLine::Get(), TEXT("bellyrivals="), Rival);
		FParse::Value(FCommandLine::Get(), TEXT("bellypilot="), PilotKind);
		Book->Rival = P.Kind == TEXT("clock") || P.Kind == TEXT("pad") || P.Kind == TEXT("keys") ? 3 : Rival;
		if (P.Kind == TEXT("menus"))
		{
			// a book that has something in it
			const bool bFar = FParse::Param(FCommandLine::Get(), TEXT("bellyfar"));
			for (int32 i = 1; i <= (bFar ? 13 : 6); ++i) { FBellyLevelSave& B = Book->Of(i); B.bDone = true; B.Medal = (i * 3) % 4; B.Best = BellyLevels::Get(i).Medal[B.Medal] - i * 0.73f; B.Fish = i & 7; B.Deaths = i * i * 3; B.Won = i % 4; B.Lap = B.Best / BellyLevels::Get(i).Laps - 0.6f; B.Top = { B.Best, B.Best + 1.3f, B.Best + 4.f }; Book->Deaths += B.Deaths; }
			float T = 2.f;
			const auto See = [&](EBellyPage To, const TCHAR* Name) { P.Steps.Add({ T, [this, To] { Turn(To); } }); P.Steps.Add({ T + 1.6f, [Name] { TakeShot(Name); } }); T += 2.f; };
			P.Steps.Add({ 1.8f, [] { TakeShot(TEXT("title")); } });
			P.Steps.Add({ T, [this, bFar] { if (Ui) Ui->Choose(bFar ? 13 : 7); } });
			See(EBellyPage::Levels, bFar ? TEXT("levels_far") : TEXT("levels"));
			See(EBellyPage::Hats, TEXT("hats"));
			See(EBellyPage::Settings, TEXT("settings"));
			See(EBellyPage::Net, TEXT("net"));
			See(EBellyPage::Help, TEXT("help"));
			P.Steps.Add({ T + 0.5f, [] { Leave(); } });
		}
		else if (P.Kind == TEXT("show"))
		{
			// what the camera behind the menus sees of a race: most of a lap
			P.Steps.Add({ 0.3f, [this, &P] { Open(P.Level, EBellyMode::Show); } });
			for (int32 i = 0; i < 18; ++i) P.Steps.Add({ 4.f + i * 3.7f, [&P, i] { TakeShot(FString::Printf(TEXT("L%02d_show_%02d"), P.Level, i)); } });
			P.Steps.Add({ 4.f + 18 * 3.7f, [] { Leave(); } });
		}
		else if (P.Kind == TEXT("play") || P.Kind == TEXT("death") || P.Kind == TEXT("tour") || P.Kind == TEXT("speed") || P.Kind == TEXT("clock") || P.Kind == TEXT("keys") || P.Kind == TEXT("mix") || P.Kind == TEXT("pad"))
			P.Steps.Add({ P.Kind == TEXT("mix") ? 3.f : 0.3f, [this, &P] { Open(P.Level, EBellyMode::Ready); Turn(EBellyPage::Play); } });
		else if (P.Kind == TEXT("grand")) P.Steps.Add({ 0.3f, [this] { StartGrand(FParse::Param(FCommandLine::Get(), TEXT("bellyfar"))); } });
		else if (P.Kind == TEXT("host")) P.Steps.Add({ 1.f, [this] { if (!Boss->Online()) Boss->Host(BellySteam::Loop()); } });
		else if (P.Kind == TEXT("join")) P.Steps.Add({ 6.f, [this] { if (!Boss->Online()) Boss->Join(TEXT("127.0.0.1")); } });
	}
	if (Cover > 0.f && !Net()) return;
	// ---- a finished game stops dead when something holds on to the map before. Here it is counted, and the log says who it is
	if (static TWeakObjectPtr<UWorld> Last; Last.Get() != GetWorld())
	{
		const bool bFirst = Last.IsExplicitlyNull();
		Last = GetWorld();
		int32 Old = 0;
		if (!bFirst) for (TObjectIterator<UWorld> It; It; ++It) if (*It != GetWorld()) { ++Old; UE_LOG(LogTip, Display, TEXT("an old map: %s, kind %d"), *It->GetPathName(), (int32)It->WorldType); FReferenceChainSearch Who(*It, EReferenceChainSearchMode::Shortest | EReferenceChainSearchMode::PrintResults); }
		if (!bFirst) Note(FString::Printf(TEXT("TEST maps: %d old ones still there%s"), Old, Old ? TEXT("   LEAK") : TEXT("")));
	}
	// ---- opens a real race on Steam, looks at it and leaves again. The lobby of a test is private
	if (P.Kind == TEXT("steam"))
	{
		static int32 At = 0;
		static float Since = 0.f;
		Since += Dt;
		const bool bUp = BellySteam::Shown();
		if (At == 0 && Since > 2.f) { Note(FString::Printf(TEXT("TEST steam: ready %d"), BellySteam::Ready())); if (!BellySteam::Ready()) { Leave(); At = 9; return; } Boss->Host(true); At = 1; Since = 0.f; }
		else if (At == 1 && bUp && Since > 3.f) { const UNetDriver* N = GetWorld()->GetNetDriver(); Note(FString::Printf(TEXT("TEST steam: lobby is up, hosting %d, driver %s"), Boss->Hosting(), N ? *N->GetClass()->GetName() : TEXT("none"))); Turn(EBellyPage::Lobby); TakeShot(TEXT("steam_lobby")); At = 2; Since = 0.f; }
		else if (At == 2 && Since > 1.f) { Boss->Leave(); At = 3; Since = 0.f; }
		else if (At == 3 && Since > 2.f && !Boss->Online()) { Note(FString::Printf(TEXT("TEST steam: left, lobby still there %d"), bUp)); Boss->Host(); At = 4; Since = 0.f; }
		else if (At == 4 && Since > 2.f && Boss->Hosting()) { const UNetDriver* N = GetWorld()->GetNetDriver(); Note(FString::Printf(TEXT("TEST steam: then by address, driver %s, lobby %d"), N ? *N->GetClass()->GetName() : TEXT("none"), bUp)); At = 5; Leave(); }
		if (At < 5 && Since > 25.f) { Note(FString::Printf(TEXT("TEST steam: stuck at step %d, %s"), At, *BellyNet::Trouble)); At = 5; Leave(); }
		return;
	}
	P.T += Dt;
	P.Since += Dt;
	while (P.Steps.IsValidIndex(P.Next) && P.Steps[P.Next].At <= P.T) { const TFunction<void()> Do = P.Steps[P.Next++].Do; Do(); }
	if (BuildIn > 0 || P.bEnd) { if (P.bEnd && P.T > 0.4f) { P.bEnd = false; P.T = -99.f; Leave(); } return; }
	const FString Name = FString::Printf(TEXT("L%02d_"), P.Level);

	// ---- a whole race
	if (P.Kind == TEXT("play") && Page != EBellyPage::Title)
	{
		if (Mode == EBellyMode::Ready && P.Shots == 0 && Countdown < LampsLong + 2.2f) { TakeShot(Name + TEXT("00_intro")); P.Shots = 1; }
		if (Mode == EBellyMode::Ready && P.Shots == 1 && Countdown < 1.0f) { TakeShot(Name + TEXT("01_grid")); P.Shots = 2; P.Began = FPlatformTime::Seconds(); }
		static const float Every = [] { float V = 0.f; FParse::Value(FCommandLine::Get(), TEXT("bellyevery="), V); return V; }();
		if (Mode == EBellyMode::Run && S.Run > P.LastShot + (Every > 0.f ? Every : L->Medal[0] / 9.0)) 
		{
			P.LastShot = S.Run;
			UE_LOG(LogTip, Display, TEXT("picture %02d after %.2f s: %.0f m, way %d, body (%.1f, %.1f, %.1f), eye (%.1f, %.1f, %.1f), ground %d, dead %d, drift %.2f, steer %.2f"), P.Shots, S.Run, S.Way, S.Via, S.P.X, S.P.Y, S.P.Z, EyeAt.X * 0.01, EyeAt.Y * 0.01, EyeAt.Z * 0.01, (int32)S.bGround, (int32)S.bDead, S.bDrift ? S.DriftT : 0.f, S.Steer);
			TakeShot(Name + FString::Printf(TEXT("%02d"), P.Shots++));
		}
		// and the party behind the line
		if (Mode == EBellyMode::Done && Every > 0.f && Page == EBellyPage::Play && ModeT > 0.45f + 0.75f * P.Party) TakeShot(Name + FString::Printf(TEXT("home%d"), P.Party++));
		if (Page == EBellyPage::Result && PageT > 2.2f)
		{
			Note(FString::Printf(TEXT("TEST level %d: home in %.2f s as number %d of %d, medal %d, %d deaths, %d barriers, %d cuts, chain %d, top %.0f km/h, best lap %.2f; it took %.0f s to draw"), P.Level, WonTime, WonPlace, Ranks.Num(), WonMedal, S.Deaths, S.Hits, S.Cuts, S.BestChain, S.Top * 3.6, LapBest, FPlatformTime::Seconds() - P.Began));
			for (const FHome& H : Home) Note(FString::Printf(TEXT("TEST   %-18s %.2f"), *H.Name, H.Time));
			TakeShot(Name + TEXT("result"));
			P.bEnd = true;
			P.T = 0.f;
		}
		if (S.Run > 700.0) { Note(FString::Printf(TEXT("TEST level %d: never arrived, at %.0f of %.0f m"), P.Level, S.Best, L->Length())); P.bEnd = true; P.T = 0.f; }
	}

	// ---- twelve places, a few seconds at each of them
	if (P.Kind == TEXT("tour") && Page == EBellyPage::Play)
	{
		if (!P.Views.Num())
		{
			FString All;
			if (FParse::Value(FCommandLine::Get(), TEXT("bellyat="), All, false))
			{
				TArray<FString> W, N;
				All.ParseIntoArray(W, TEXT(","));
				for (const FString& Q : W) { Q.ParseIntoArray(N, TEXT(":"), false); FPlan::FView V; if (N[0].StartsWith(TEXT("c"))) { V.Cut = FCString::Atoi(*N[0].Mid(1)); N[0] = N[0].Mid(N[0].Find(TEXT("/")) + 1); } V.Way = FCString::Atod(*N[0]); if (N.Num() > 1) V.Hour = FCString::Atod(*N[1]); if (N.Num() > 2) V.Up = FCString::Atod(*N[2]); if (N.Num() > 3) V.Round = FCString::Atod(*N[3]); P.Views.Add(V); }
			}
			else for (int32 i = 0; i < 12; ++i) P.Views.Add({ L->Lap * (i + 0.35) / 12.0 });
		}
		const int32 Stops = P.Views.Num();
		if (Mode == EBellyMode::Ready) { if (P.At == 0 && Countdown < 0.9f) { TakeShot(Name + TEXT("t00")); P.At = 1; } P.Since = 9.f; }
		else if (P.Since > 2.6f)
		{
			if (P.At > Stops) { P.bEnd = true; P.T = 0.f; }
			else
			{
				const FPlan::FView& View = P.Views[P.At - 1];
				const double Way = View.Way;
				TestHour = View.Hour;
				TestLook = FVector2D(View.Round, View.Up);
				Skip(*L, S, Way, 0.0, 34.0, View.Cut);
				S.Gas = 1.f;
				Was = S;
				Pilot.Begin(*L, P.At, true);
				for (int32 i = 0; i < Others.Num(); ++i) if (Others[i].bDrives) { Skip(*L, Others[i].S, Way + 26.0 - i * 9.0, i % 2 ? 2.2 : -2.2, 33.0); Others[i].Was = Others[i].S; Others[i].Driver.Begin(*L, P.At * 9 + i, true); }
				bFreshBody = bFreshCam = true;
				P.Since = 0.f;
				P.LastShot = 1.0;
				++P.At;
			}
		}
		else if (P.LastShot > 0.0 && P.Since > 2.2f) { TakeShot(Name + FString::Printf(TEXT("t%02d"), P.At - 1)); P.LastShot = 0.0; }
	}

	// ---- what it sounds like. The file has the same clock as these lines
	if (P.Kind == TEXT("mix"))
	{
		static double Zero = 0.0;
		static FName Was1;
		static int32 At = 0;
		static float Hold = 0.f;
		static const FString Part = [] { FString V; FParse::Value(FCommandLine::Get(), TEXT("bellyonly="), V); return V.IsEmpty() ? V : TEXT("_") + V; }();
		const FString File = P.Out / FString::Printf(TEXT("mix_%02d%s.wav"), P.Level, *Part);
		const double Now = FPlatformTime::Seconds();
		if (Zero == 0.0) { Zero = Now; Sound->Tape(P.Out / FString::Printf(TEXT("mix_%02d%s_begin.wav"), P.Level, *Part)); }
		const auto Tell = [&](const TCHAR* What) { Note(FString::Printf(TEXT("TEST mix %6.2f s: %s"), Now - Zero, What)); };
		if (const FName Plays = Sound->Tunes() ? Sound->Tunes()->Now() : NAME_None; Plays != Was1) { Was1 = Plays; Tell(*FString::Printf(TEXT("music %s"), *Plays.ToString())); }
		// -bellyat=metre: only what it sounds like there
		static bool bHall = false;
		if (const bool b = Sound->Hall > 0.f; b != bHall) { bHall = b; Tell(b ? TEXT("into a hall") : TEXT("out of the hall")); }
		if (FString Place; At == 2 && S.Run > 3.0 && FParse::Value(FCommandLine::Get(), TEXT("bellyat="), Place))
		{
			At = 9;
			Hold = 0.f;
			Skip(*L, S, FCString::Atod(*Place), 0.0, 40.0);
			S.Gas = 1.f;
			Was = S;
			Pilot.Begin(*L, 3, true);
			Others.Reset();
			Tell(TEXT("there"));
		}
		if (At == 9 && (Hold += Dt) > 14.f) { At = 7; Tell(TEXT("over")); Sound->Tape(File); P.bEnd = true; P.T = 0.f; }
		if (At == 0 && Mode == EBellyMode::Ready && Cover <= 0.f) { At = 1; Tell(TEXT("on the grid")); }
		else if (At == 1 && Mode == EBellyMode::Run) { At = 2; Tell(TEXT("go")); }
		else if (At == 2 && S.Run > 16.0)
		{
			At = 3;
			const double To = (L->Laps > 1 ? L->Lap * (L->Laps - 1) : L->Climax) - 150.0;
			Skip(*L, S, To, 0.0, 34.0);
			for (int32 i = 0; i < Others.Num(); ++i) { Skip(*L, Others[i].S, To + 26.0 - i * 9.0, i % 2 ? 2.2 : -2.2, 33.0); Others[i].Driver.Begin(*L, i, true); }
			Was = S;
			Pilot.Begin(*L, 3, true);
			Tell(TEXT("in front of the last lap"));
		}
		else if (At == 3 && bLastPart) { At = 4; Hold = 0.f; Tell(TEXT("the last lap")); }
		else if (At == 4 && (Hold += Dt) > 17.f)
		{
			At = 5;
			Skip(*L, S, L->Length() - 200.0, 0.0, 34.0);
			Was = S;
			Pilot.Begin(*L, 4, true);
			Tell(TEXT("in front of the finish"));
		}
		else if (At == 5 && Mode == EBellyMode::Done) { At = 6; Tell(*FString::Printf(TEXT("home as number %d"), WonPlace)); }
		else if (At == 6 && Page == EBellyPage::Result && PageT > 9.f) { At = 7; Tell(TEXT("over")); Sound->Tape(File); P.bEnd = true; P.T = 0.f; }
		if (Now - Zero > 110.0 && At != 7) { Tell(*FString::Printf(TEXT("stuck at step %d"), At)); At = 7; Sound->Tape(File); P.bEnd = true; P.T = 0.f; }
	}

	// ---- how long does a picture take
	if (P.Kind == TEXT("speed") && Mode == EBellyMode::Run)
	{
		const double Now = FPlatformTime::Seconds();
		if (S.Run > 2.0 && P.Last > 0.0) P.Took.Add((float)(Now - P.Last) * 1000.f);
		if (S.Run > 2.0) { P.Gpu += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()); ++P.Gpus; }
		P.Last = Now;
		if (S.Run > 27.0)
		{
			P.Took.Sort();
			double Sum = 0.0;
			for (const float X : P.Took) Sum += X;
			const auto Share = [&](double K) { return P.Took[FMath::Clamp((int32)(P.Took.Num() * K), 0, P.Took.Num() - 1)]; };
			Note(FString::Printf(TEXT("TEST speed level %d: %d pictures, %.0f fps, middle %.2f ms, 99%% %.2f ms, worst %.1f ms, graphics card %.2f ms at quality %d"), P.Level, P.Took.Num(), P.Took.Num() / (Sum / 1000.0), Share(0.5), Share(0.99), P.Took.Last(), P.Gpu / FMath::Max(1, P.Gpus), UTipSettings::Get()->Level()));
			P.bEnd = true;
			P.T = 0.f;
			TakeShot(Name + TEXT("speed"));
		}
	}

	// ---- every way to die
	if (P.Kind == TEXT("death") && Page != EBellyPage::Title)
	{
		static const EBellyDeath Ways[] = { EBellyDeath::Snow, EBellyDeath::Sea, EBellyDeath::Wall, EBellyDeath::Eaten, EBellyDeath::Squashed, EBellyDeath::Lost, EBellyDeath::Fell, EBellyDeath::Loop, EBellyDeath::Lava };
		constexpr int32 Many = UE_ARRAY_COUNT(Ways);
		if (Mode != EBellyMode::Run) P.Since = 0.f;
		else if (P.At < Many && P.Since > 2.6f && !S.bDead)
		{
			// the rules decide what happens there; only the place is given
			const FBellySpot Road = BellySim::OnWay(*L, S.Way + 30.0);
			if (P.At == 0) { S.P = Road.C + Road.R * (Road.Half + 26.0) + FVector(0, 0, 16); S.V = Road.F * 14.0; }
			else if (P.At == 1) { S.P = FVector(L->Land.Low.X - 60.0, L->Land.Low.Y - 60.0, 14.0); S.V = FVector::ZeroVector; }
			else if (P.At == 2)
			{
				// in front of the far side of a hole, and too low
				for (int32 r = 1; r < L->Ribbons.Num(); ++r)
				{
					const TArray<FBellyRibbon::FPoint>& Q = L->Ribbons[r].Points;
					int32 i = 1;
					while (i < Q.Num() && !(Q[i - 1].bGap && !Q[i].bGap)) ++i;
					if (i >= Q.Num()) continue;
					S.P = Q[i].P - Q[i].F.GetSafeNormal2D() * 14.0 - FVector(0, 0, 1.0);
					S.V = Q[i].F.GetSafeNormal2D() * 26.0;
					S.Yaw = FMath::Atan2(Q[i].F.Y, Q[i].F.X);
					S.bGround = false;
					S.Air = 0.5f;
					bFreshCam = true;
					break;
				}
			}
			else { S.bDead = true; S.Death = Ways[P.At]; S.DeadT = 0.f; ++S.Deaths; Hear({ { EBellyEvent::Dead, 0.f, S.P, -1 } }); }
			Was = S;
			P.LastShot = 1.0;
			P.Since = 0.f;
			++P.At;
		}
		else if (P.LastShot > 0.0 && S.bDead && S.DeadT > 0.55f) { TakeShot(Name + FString::Printf(TEXT("death_%d"), P.At)); Note(FString::Printf(TEXT("TEST death %d: %d, %d in all, the book says %d"), P.At, (int32)S.Death, S.Deaths, UBellySave::Get()->Deaths)); P.LastShot = 0.0; }
		else if (P.At == Many && P.Since > 3.f && Page == EBellyPage::Play) { Turn(EBellyPage::Pause); P.Since = 0.f; ++P.At; }
		else if (P.At == Many + 1 && P.Since > 0.6f) { TakeShot(Name + TEXT("pause")); P.bEnd = true; P.T = 0.f; }
	}

	// ---- a real pad, or one that Windows takes for real (Tools\xpad.cpp), in somebody's hands: what of it reaches the game?
	if (P.Kind == TEXT("pad") && Page != EBellyPage::Title)
	{
		static const TCHAR* What[] = { TEXT("steer right"), TEXT("steer a little left"), TEXT("paddle"), TEXT("brake"), TEXT("both triggers"), TEXT("hop"), TEXT("beans"), TEXT("menus: cross down"), TEXT("menus: A") };
		static int32 Seen[UE_ARRAY_COUNT(What)] = {}, Quiet = 0;
		static double From = 0.0, Said = 0.0;
		const double Now = FPlatformTime::Seconds();
		if (From == 0.0) { From = Now; if (!FParse::Param(FCommandLine::Get(), TEXT("bellyfront"))) BellyPad::Everywhere(true); }
		if (Mode == EBellyMode::Ready) Countdown = FMath::Min(Countdown, 0.2f);
		const bool Is[] = { Keys.Steer > 0.5f, Keys.Steer < -0.05f && Keys.Steer > -0.6f, Keys.Paddle > 0.7f, Keys.Brake > 0.7f, Keys.Paddle > 0.7f && Keys.Brake > 0.7f, Keys.bJump, Keys.bFart, Boss->WasInputKeyJustPressed(EKeys::Gamepad_DPad_Down), Boss->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Bottom) };
		for (int32 i = 0; i < UE_ARRAY_COUNT(What); ++i) Seen[i] += Is[i];
		Quiet += Keys.Steer == 0.f && Keys.Paddle == 0.f && Keys.Brake == 0.f && !Keys.bJump && !Keys.bFart;
		if (Now - Said > 1.0) { Said = Now; BellyPad::Shake(0.8f, 0.4f, 0.3f); Note(FString::Printf(TEXT("TEST pad: %.0f s, %d pads (%s), steer %.2f paddle %.2f brake %.2f. %s"), Now - From, BellyPad::Count(), *BellyPad::Name(), Keys.Steer, Keys.Paddle, Keys.Brake, *BellyPad::Ways())); }
		if (Now - From > 16.0 && !P.bEnd)
		{
			int32 Fine = 0;
			for (int32 i = 0; i < UE_ARRAY_COUNT(What); ++i) { Fine += Seen[i] > 0; Note(FString::Printf(TEXT("TEST pad: %s: %s"), What[i], Seen[i] ? TEXT("works") : TEXT("DOES NOTHING"))); }
			Note(FString::Printf(TEXT("TEST pad: %d of %d work, lets go: %s, %.0f m"), Fine, (int32)UE_ARRAY_COUNT(What), Quiet ? TEXT("yes") : TEXT("NO"), S.Way));
			P.bEnd = true;
			P.T = 0.f;
		}
	}

	// ---- a hand on the real keys, which no pilot ever touches
	if (P.Kind == TEXT("keys") && Page != EBellyPage::Title)
	{
		struct FTry { FKey Key; float Much; TFunction<bool()> Does; TArray<uint8> Raw; uint16 Product = 0; bool bAir = false; };
		static int32 Fine = 0, Fell = 0;
		static TArray<FTry> All;
		if (!All.Num())
		{
			for (const FKey& K : { EKeys::D, EKeys::Right }) All.Add({ K, 1.f, [this] { return Keys.Steer > 0.9f; } });
			for (const FKey& K : { EKeys::A, EKeys::Left }) All.Add({ K, 1.f, [this] { return Keys.Steer < -0.9f; } });
			for (const FKey& K : { EKeys::W, EKeys::Up }) All.Add({ K, 1.f, [this] { return Keys.Paddle > 0.9f && S.Speed() > 0.05; } });
			for (const FKey& K : { EKeys::S, EKeys::Down }) All.Add({ K, 1.f, [this] { return Keys.Brake > 0.9f; } });
			for (const FKey& K : { EKeys::LeftShift, EKeys::RightShift, EKeys::LeftMouseButton }) All.Add({ K, 1.f, [this] { return Keys.bFart; } });
			for (const FKey& K : { EKeys::C, EKeys::MiddleMouseButton }) All.Add({ K, 1.f, [this] { return Keys.bBehind; } });
			for (const FKey& K : { EKeys::SpaceBar }) All.Add({ K, 1.f, [this] { return Keys.bJump && !S.bGround; } });
			for (const FKey& K : { EKeys::Q, EKeys::RightMouseButton }) All.Add({ K, 1.f, [this] { const bool b = SquawkT > 0.f; SquawkT = 0.f; return b; } });
			for (const FKey& K : { EKeys::R }) All.Add({ K, 1.f, [this] { const bool b = S.Deaths > Fell; Fell = S.Deaths; return b; } });
			for (const FKey& K : { EKeys::BackSpace }) All.Add({ K, 1.f, [this] { Fell = 0; return Mode == EBellyMode::Ready && S.Deaths == 0; } });
			for (const FKey& K : { EKeys::Escape }) All.Add({ K, 1.f, [this] { const bool b = Page == EBellyPage::Pause; Turn(EBellyPage::Play); return b; } });
		}
		if (static bool bOnce = false; !bOnce)
		{
			bOnce = true;
			// ---- every pad that is understood, byte by byte as it would come out of it
			BellyPad::Everywhere(true);
			using EPad = FBellyPadState;
			struct FKind { const TCHAR* Name; uint16 Product; bool bAir; int32 Long, Sticks, Cross, More, Extra, L2, R2; uint8 Id; };
			static const FKind Kinds[] = { { TEXT("DualSense Edge, cable"), 0x0DF2, false, 64, 1, 8, 9, 10, 5, 6, 0x01 }, { TEXT("DualSense Edge, air"), 0x0DF2, true, 78, 2, 9, 10, 11, 6, 7, 0x31 }, { TEXT("DualSense, cable"), 0x0CE6, false, 64, 1, 8, 9, 10, 5, 6, 0x01 }, { TEXT("DualSense, air, short"), 0x0CE6, true, 78, 1, 5, 6, 7, 8, 9, 0x01 }, { TEXT("DualShock 4, cable"), 0x09CC, false, 64, 1, 5, 6, 7, 8, 9, 0x01 }, { TEXT("DualShock 4, air"), 0x09CC, true, 547, 3, 7, 8, 9, 10, 11, 0x11 } };
			for (const FKind& Q : Kinds)
			{
				const auto Raw = [&Q](TFunctionRef<void(TArray<uint8>&)> Do) { TArray<uint8> R; R.SetNumZeroed(Q.Long); R[0] = Q.Id; for (int32 i = 0; i < 4; ++i) R[Q.Sticks + i] = 128; R[Q.Cross] = 8; Do(R); return R; };
				const auto Try = [&](const TCHAR* What, TFunctionRef<void(TArray<uint8>&)> Do, TFunction<bool()> Does) { FTry T1; T1.Key = FKey(*FString::Printf(TEXT("%s: %s"), Q.Name, What)); T1.Much = 1.f; T1.Does = MoveTemp(Does); T1.Raw = Raw(Do); T1.Product = Q.Product; T1.bAir = Q.bAir; All.Add(MoveTemp(T1)); };
				Try(TEXT("nothing"), [&](TArray<uint8>&) {}, [this] { return Keys.Steer == 0.f && Keys.Paddle == 0.f && Keys.Brake == 0.f && !Keys.bJump && !Keys.bFart && !Keys.bBehind; });
				Try(TEXT("stick right"), [&](TArray<uint8>& R) { R[Q.Sticks] = 255; }, [this] { return Keys.Steer > 0.95f; });
				Try(TEXT("stick a little left"), [&](TArray<uint8>& R) { R[Q.Sticks] = 70; }, [this] { return Keys.Steer < -0.2f && Keys.Steer > -0.6f; });
				Try(TEXT("cross left"), [&](TArray<uint8>& R) { R[Q.Cross] = 6; }, [this] { return Keys.Steer < -0.95f; });
				Try(TEXT("R2"), [&](TArray<uint8>& R) { R[Q.R2] = 255; }, [this] { return Keys.Paddle > 0.95f; });
				Try(TEXT("L2"), [&](TArray<uint8>& R) { R[Q.L2] = 255; }, [this] { return Keys.Brake > 0.95f; });
				Try(TEXT("square"), [&](TArray<uint8>& R) { R[Q.Cross] = 0x18; }, [this] { return Keys.bFart; });
				Try(TEXT("R1"), [&](TArray<uint8>& R) { R[Q.More] = 0x02; }, [this] { return Keys.bFart; });
				Try(TEXT("L1"), [&](TArray<uint8>& R) { R[Q.More] = 0x01; }, [this] { return Keys.bBehind; });
				Try(TEXT("R3"), [&](TArray<uint8>& R) { R[Q.More] = 0x80; }, [this] { return Keys.bBehind; });
				Try(TEXT("circle"), [&](TArray<uint8>& R) { R[Q.Cross] = 0x48; }, [this] { const bool b = SquawkT > 0.f; SquawkT = 0.f; return b; });
				Try(TEXT("cross button"), [&](TArray<uint8>& R) { R[Q.Cross] = 0x28; }, [this] { return Keys.bJump && !S.bGround; });
				if (Q.Product == 0x0DF2) { Try(TEXT("right paddle on the back"), [&](TArray<uint8>& R) { R[Q.Extra] = 0x80; }, [this] { return Keys.bJump; }); Try(TEXT("left paddle on the back"), [&](TArray<uint8>& R) { R[Q.Extra] = 0x40; }, [this] { return Keys.bFart; }); }
				Try(TEXT("triangle"), [&](TArray<uint8>& R) { R[Q.Cross] = 0x88; }, [this] { const bool b = S.Deaths > Fell; Fell = S.Deaths; return b; });
				Try(TEXT("options"), [&](TArray<uint8>& R) { R[Q.More] = 0x20; }, [this] { const bool b = Page == EBellyPage::Pause; Turn(EBellyPage::Play); return b; });
				Try(TEXT("create"), [&](TArray<uint8>& R) { R[Q.More] = 0x10; }, [this] { Fell = 0; return Mode == EBellyMode::Ready && S.Deaths == 0; });
			}
			// ---- and what is said to it: the sum at the end is the one everybody uses
			const TArray<uint8> Said = BellyPad::Write(0x0DF2, true, 3, 1.f, 0.5f, FColor(255, 128, 0), EBellyTrigger::Stiff, EBellyTrigger::Buzz, false);
			TArray<uint8> Sum{ 0xA2 };
			Sum.Append(Said.GetData(), Said.Num() - 4);
			const uint32 Crc = FCrc::MemCrc32(Sum.GetData(), Sum.Num());
			const int32 E = Said.Num() - 4;
			if (Said.Num() != 78 || Crc != ((uint32)Said[E] | (uint32)Said[E + 1] << 8 | (uint32)Said[E + 2] << 16 | (uint32)Said[E + 3] << 24) || Said[6] != 255 || Said[47] != 255 || Said[48] != 128) Note(TEXT("TEST keys: the report to the pad is wrong"));
			else Note(TEXT("TEST keys: the report to the pad is right"));
		}
		if (Mode == EBellyMode::Ready) Countdown = FMath::Min(Countdown, 0.2f);
		if (P.At < All.Num() && (P.Frames > 0 || (Mode == EBellyMode::Run && S.Run > 0.2 && !S.bDead && (S.bGround || P.At < 20))))
		{
			const FTry& Q = All[P.At];
			const auto Send = [&](bool bDown) { if (Q.Raw.Num()) { BellyPad::Pretend(bDown ? TConstArrayView<uint8>(Q.Raw) : TConstArrayView<uint8>(), Q.Product, Q.bAir); return; } Boss->InputKey(FInputKeyEventArgs::CreateSimulated(Q.Key, Q.Key.IsAxis1D() ? IE_Axis : bDown ? IE_Pressed : IE_Released, bDown ? Q.Much : 0.f, 1)); };
			if (P.Frames == 0) Send(true);
			else if (P.Frames == 4) { if (Q.Does()) ++Fine; else Note(FString::Printf(TEXT("TEST keys: %s does nothing"), *Q.Key.ToString())); Send(false); }
			else if (P.Frames == 8 && (Keys.Steer != 0.f || Keys.Paddle > 0.f || Keys.Brake > 0.f || Keys.bJump || Keys.bFart || Keys.bBehind)) Note(FString::Printf(TEXT("TEST keys: %s does not let go"), *Q.Key.ToString()));
			if (++P.Frames > 9) { P.Frames = 0; ++P.At; }
		}
		else if (P.At == All.Num()) { Note(FString::Printf(TEXT("TEST keys: %d of %d work"), Fine, All.Num())); ++P.At; P.bEnd = true; P.T = 0.f; }
		if (P.T > 140.f) { Note(FString::Printf(TEXT("TEST keys: stuck at %d"), P.At)); P.bEnd = true; P.T = 0.f; }
	}

	// ---- alone against the clock. The second time against the first
	if (P.Kind == TEXT("clock"))
	{
		if (Mode == EBellyMode::Ready) Countdown = FMath::Min(Countdown, 0.5f);
		if (Mode == EBellyMode::Run && P.Races == 1 && P.Shots == 0 && (S.Run > 11.0 || (S.bTurned && S.N.Z < -0.5))) { P.Shots = 1; if (S.bTurned) TakeShot(Name + TEXT("clock_over")); }
			if (Mode == EBellyMode::Run && P.Races == 1 && S.Run > 12.0 && P.Shots == 1) { P.Shots = 2; TakeShot(Name + TEXT("clock_ghost")); Note(FString::Printf(TEXT("TEST clock: %d others, ghost %d, split gap %d"), Others.Num(), Others.Num() ? (int32)Others[0].bGhost : -1, bSplitGap)); }
		if (Page == EBellyPage::Result && PageT > 1.6f)
		{
			Note(FString::Printf(TEXT("TEST clock: %.2f s, before %.2f, record %d, lap record %d, %d laps, last split %+.2f"), WonTime, WonBefore, bRecord, bLapRecord, LapTimes.Num(), SplitGap));
			if (++P.Races == 2) { TakeShot(Name + TEXT("clock_result")); P.bEnd = true; P.T = 0.f; }
			else Restart();
		}
	}

	// ---- ten races, of which only the last few hundred metres are of interest
	if (P.Kind == TEXT("grand"))
	{
		if (Mode == EBellyMode::Ready) { Countdown = FMath::Min(Countdown, 0.3f); P.Races = L->Number; P.Shots = 0; }
		if (Mode == EBellyMode::Run && P.Shots == 0 && S.Run > 0.6)
		{
			P.Shots = 1;
			Skip(*L, S, L->Length() - 330.0, 0.0, 34.0);
			Pilot.Begin(*L, L->Number, true);
			for (int32 i = 0; i < Others.Num(); ++i) { Skip(*L, Others[i].S, L->Length() - 330.0 + 30.0 - i * 11.0, i % 2 ? 2.2 : -2.2, 33.0); Others[i].Driver.Begin(*L, i, true); }
			Was = S;
		}
		if (Page == EBellyPage::Result && PageT > 1.2f)
		{
			if (P.Shots == 1) { P.Shots = 2; P.Since = 0.f; Note(FString::Printf(TEXT("TEST grand %d: %s, number %d of %d, %d points, number %d in all"), GrandAt, *L->Name, WonPlace, Ranks.Num(), GrandPoints[0], GrandPlace())); if (GrandAt == 1 || GrandAt == GrandMost) TakeShot(FString::Printf(TEXT("grand_%02d"), GrandAt)); }
			else if (P.Since > 0.4f)
			{
				if (GrandAt < GrandMost) NextGrand();
				else { const UBellySave* Book = UBellySave::Get(); Note(FString::Printf(TEXT("TEST grand: over, cups %d %d %d, of the far ones %d %d %d"), Book->Cups[0], Book->Cups[1], Book->Cups[2], Book->Cups[3], Book->Cups[4], Book->Cups[5])); P.bEnd = true; P.T = 0.f; }
			}
		}
		if (Mode == EBellyMode::Run && S.Run > 90.0) { Note(FString::Printf(TEXT("TEST grand: never arrived in level %d"), L->Number)); P.bEnd = true; P.T = 0.f; }
	}

	// ---- two programs that race each other. Both are driven; the guest is slower
	if (P.Kind == TEXT("host") || P.Kind == TEXT("join"))
	{
		const bool bHost = P.Kind == TEXT("host");
		const ABellyState* G = GetWorld()->GetGameState<ABellyState>();
		if (!Boss->Online() || !G) { if (P.T > 90.f) { Note(FString::Printf(TEXT("TEST no connection: %s"), *BellyNet::Trouble)); Leave(); } return; }
		static int32 At = 0;
		static float Since = 0.f;
		static bool bSkipped = false;
		Since += Dt;
		bPilot = true;                                                  // opening or joining a race makes a new stage, and that one knows of no pilot
		ABellyGameMode* M = GetWorld()->GetAuthGameMode<ABellyGameMode>();
		const TCHAR* Who = bHost ? TEXT("host") : TEXT("guest");
		if (At >= 3 && Mode == EBellyMode::Run && !bSkipped && S.Run > (L->Number > BellyLevels::Easy ? 17.0 : 6.0))
		{
			bSkipped = true;
			Skip(*L, S, L->Length() - (bHost ? 420.0 : 520.0), bHost ? 1.5 : -1.5, 34.0);
			Was = S;
			Pilot.Begin(*L, 5, true);
			bFreshBody = bFreshCam = true;
		}
		if (At == 0 && G->PlayerArray.Num() >= 2 && Since > 5.f && Cover <= 0.f) { TakeShot(FString::Printf(TEXT("net_%s_lobby"), Who)); At = 1; Since = 0.f; }
		else if (At == 1 && Since > 1.5f) { if (M && G->Phase == EBellyPhase::Lobby) { int32 Where = 1; FParse::Value(FCommandLine::Get(), TEXT("bellynet="), Where); M->Pick(Where); M->StartRace(); } if (G->Phase == EBellyPhase::Race) { At = 2; Since = 0.f; } }
		// on a road that turns over: does the friend lie on the ice there, and the right way round?
		if (Mode == EBellyMode::Run && Others.Num() && Others[0].bShown && !(Others[0].Flags & 4))
		{
			static FVector2D High(99.0, -99.0);
			static double Tilt = 0.0;
			static int32 Looks = 0, Pictures = 0;
			const FBellyRacer& R = Others[0];
			const double Where = BellySim::WayOf(*L, R.P, R.Way);
			if (const FBellySpot O = Where < 0.0 ? FBellySpot() : BellySim::OnWay(*L, Where); O && O.bTurned)
			{
				++Looks;
				if (R.Flags & 1) { const double Z = FVector::DotProduct(R.P - O.C, O.N); High = FVector2D(FMath::Min(High.X, Z), FMath::Max(High.Y, Z)); }
				Tilt = FMath::Max(Tilt, FMath::RadiansToDegrees(R.Q.AngularDistance(O.Q)));
				const double Ahead = FVector::DotProduct(R.P - S.P, S.Nose());
				if (Pictures < 3 && S.bTurned && O.N.Z < 0.3 && Ahead > 4.0 && Ahead < 20.0) TakeShot(FString::Printf(TEXT("net_%s_over%d"), Who, Pictures++));
			}
			else if (Looks) { Note(FString::Printf(TEXT("TEST %s: %d looks at the friend where the road turns over, %.2f to %.2f m above the ice, at most %.1f degrees askew"), Who, Looks, High.X, High.Y, Tilt)); Looks = 0; High = FVector2D(99.0, -99.0); Tilt = 0.0; }
		}
		if (At == 2 && Mode == EBellyMode::Run && S.Run > 5.0) { TakeShot(FString::Printf(TEXT("net_%s_race"), Who)); Note(FString::Printf(TEXT("TEST %s sees %d others, the first %s, place %d of %d, the friend is at %.0f m, I am at %.0f m"), Who, Others.Num(), Others.Num() && Others[0].bShown ? TEXT("is visible") : TEXT("is hidden"), Place(), Ranks.Num(), Others.Num() ? Others[0].Way : -1.0, S.Best)); At = 3; Since = 0.f; }
		else if (At == 3 && G->Phase == EBellyPhase::Results && Page == EBellyPage::Result && PageT > 1.5f)
		{
			TakeShot(FString::Printf(TEXT("net_%s_result"), Who));
			for (const APlayerState* Q : G->PlayerArray) if (const ABellyPlayer* B = Cast<ABellyPlayer>(Q)) Note(FString::Printf(TEXT("TEST %s sees: %s in %.2f s, %d points"), Who, *B->Nick, B->Result, B->Points));
			At = 4; Since = 0.f;
		}
		else if (At == 4 && Since > (bHost ? 3.f : 0.5f)) { At = 5; Leave(); }
		if (Since > 45.f && At < 5) { At = 5; Note(FString::Printf(TEXT("TEST %s: stuck at step %d"), Who, At)); Leave(); }
	}
}