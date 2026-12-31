// Automatic test runs with pictures:  Bellyache -bellytest=<kind> -bellylevel=3 -bellyout=<folder>
//
//   menus   every page once                      tour    looks at a level from twelve places
//   play    a whole race, driven by a pilot      speed   how long a picture takes, in real time
//   death   dies in every way there is           grand   the Grand Slide, only the end of every race
//   clock   alone against the clock, twice       host, join, steam   with others
//   keys    presses every key and button there is, and looks what comes of it
#include "Belly/BellyGame.h"
#include "Belly/BellyLevels.h"
#include "Belly/BellySave.h"
#include "Belly/BellyStage.h"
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
		TArray<float> Took;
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
	void Skip(const FBellyLevel& L, FBellyState& S, double Way, double Side, double Speed)
	{
		while (BellySim::OnWay(L, Way).bGap) Way -= 9.0;
		BellySim::Place(L, S, Way, Side, Speed);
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
		else if (!Net()) Hurry(P.Kind == TEXT("play") || P.Kind == TEXT("clock") ? 1.0 / 40.0 : 1.0 / 60.0);
		bPilot = P.Kind != TEXT("menus") && P.Kind != TEXT("steam") && P.Kind != TEXT("keys");
		int32 Rival = 1;
		FParse::Value(FCommandLine::Get(), TEXT("bellyrivals="), Rival);
		FParse::Value(FCommandLine::Get(), TEXT("bellypilot="), PilotKind);
		Book->Rival = P.Kind == TEXT("clock") || P.Kind == TEXT("keys") ? 3 : Rival;
		if (P.Kind == TEXT("menus"))
		{
			// a book that has something in it
			for (int32 i = 1; i <= 6; ++i) { FBellyLevelSave& B = Book->Of(i); B.bDone = true; B.Medal = (i * 3) % 4; B.Best = BellyLevels::Get(i).Medal[B.Medal] - i * 0.73f; B.Fish = i & 7; B.Deaths = i * i * 3; B.Won = i % 4; B.Lap = B.Best / BellyLevels::Get(i).Laps - 0.6f; B.Top = { B.Best, B.Best + 1.3f, B.Best + 4.f }; Book->Deaths += B.Deaths; }
			float T = 2.f;
			const auto See = [&](EBellyPage To, const TCHAR* Name) { P.Steps.Add({ T, [this, To] { Turn(To); } }); P.Steps.Add({ T + 1.6f, [Name] { TakeShot(Name); } }); T += 2.f; };
			P.Steps.Add({ 1.8f, [] { TakeShot(TEXT("title")); } });
			See(EBellyPage::Levels, TEXT("levels"));
			See(EBellyPage::Hats, TEXT("hats"));
			See(EBellyPage::Settings, TEXT("settings"));
			See(EBellyPage::Net, TEXT("net"));
			See(EBellyPage::Help, TEXT("help"));
			P.Steps.Add({ T + 0.5f, [] { Leave(); } });
		}
		else if (P.Kind == TEXT("play") || P.Kind == TEXT("death") || P.Kind == TEXT("tour") || P.Kind == TEXT("speed") || P.Kind == TEXT("clock") || P.Kind == TEXT("keys"))
			P.Steps.Add({ 0.3f, [this, &P] { Open(P.Level, EBellyMode::Ready); Turn(EBellyPage::Play); } });
		else if (P.Kind == TEXT("grand")) P.Steps.Add({ 0.3f, [this] { StartGrand(); } });
		else if (P.Kind == TEXT("host")) P.Steps.Add({ 1.f, [this] { if (!Boss->Online()) Boss->Host(BellySteam::Loop()); } });
		else if (P.Kind == TEXT("join")) P.Steps.Add({ 6.f, [this] { if (!Boss->Online()) Boss->Join(TEXT("127.0.0.1")); } });
	}
	if (Cover > 0.f && !Net()) return;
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
		if (Mode == EBellyMode::Run && S.Run > P.LastShot + L->Medal[0] / 9.0) { P.LastShot = S.Run; TakeShot(Name + FString::Printf(TEXT("%02d"), P.Shots++)); }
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
		constexpr int32 Stops = 12;
		if (Mode == EBellyMode::Ready) { if (P.At == 0 && Countdown < 0.9f) { TakeShot(Name + TEXT("t00")); P.At = 1; } P.Since = 9.f; }
		else if (P.Since > 2.6f)
		{
			if (P.At > Stops) { P.bEnd = true; P.T = 0.f; }
			else
			{
				const double Way = L->Lap * ((P.At - 1) + 0.35) / Stops;
				Skip(*L, S, Way, 0.0, 34.0);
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

	// ---- how long does a picture take
	if (P.Kind == TEXT("speed") && Mode == EBellyMode::Run)
	{
		const double Now = FPlatformTime::Seconds();
		if (S.Run > 2.0 && P.Last > 0.0) P.Took.Add((float)(Now - P.Last) * 1000.f);
		P.Last = Now;
		if (S.Run > 27.0)
		{
			P.Took.Sort();
			double Sum = 0.0;
			for (const float X : P.Took) Sum += X;
			const auto Share = [&](double K) { return P.Took[FMath::Clamp((int32)(P.Took.Num() * K), 0, P.Took.Num() - 1)]; };
			Note(FString::Printf(TEXT("TEST speed level %d: %d pictures, %.0f fps, middle %.2f ms, 99%% %.2f ms, worst %.1f ms"), P.Level, P.Took.Num(), P.Took.Num() / (Sum / 1000.0), Share(0.5), Share(0.99), P.Took.Last()));
			P.bEnd = true;
			P.T = 0.f;
			TakeShot(Name + TEXT("speed"));
		}
	}

	// ---- every way to die
	if (P.Kind == TEXT("death") && Page != EBellyPage::Title)
	{
		static const EBellyDeath Ways[] = { EBellyDeath::Snow, EBellyDeath::Sea, EBellyDeath::Eaten, EBellyDeath::Squashed, EBellyDeath::Lost };
		if (Mode != EBellyMode::Run) P.Since = 0.f;
		else if (P.At < 5 && P.Since > 2.6f && !S.bDead)
		{
			// the rules decide what happens there; only the place is given
			const FBellySpot Road = BellySim::OnWay(*L, S.Way + 30.0);
			if (P.At == 0) { S.P = Road.C + Road.R * (Road.Half + 26.0) + FVector(0, 0, 16); S.V = Road.F * 14.0; }
			else if (P.At == 1) { S.P = FVector(L->Land.Low.X - 60.0, L->Land.Low.Y - 60.0, 14.0); S.V = FVector::ZeroVector; }
			else { S.bDead = true; S.Death = Ways[P.At]; S.DeadT = 0.f; ++S.Deaths; Hear({ { EBellyEvent::Dead, 0.f, S.P, -1 } }); }
			Was = S;
			P.LastShot = 1.0;
			P.Since = 0.f;
			++P.At;
		}
		else if (P.LastShot > 0.0 && S.bDead && S.DeadT > 0.55f) { TakeShot(Name + FString::Printf(TEXT("death_%d"), P.At)); Note(FString::Printf(TEXT("TEST death %d: %d, %d in all, the book says %d"), P.At, (int32)S.Death, S.Deaths, UBellySave::Get()->Deaths)); P.LastShot = 0.0; }
		else if (P.At == 5 && P.Since > 3.f && Page == EBellyPage::Play) { Turn(EBellyPage::Pause); P.Since = 0.f; ++P.At; }
		else if (P.At == 6 && P.Since > 0.6f) { TakeShot(Name + TEXT("pause")); P.bEnd = true; P.T = 0.f; }
	}

	// ---- a hand on the real keys, which no pilot ever touches
	if (P.Kind == TEXT("keys") && Page != EBellyPage::Title)
	{
		struct FTry { FKey Key; float Much; TFunction<bool()> Does; };
		static int32 Fine = 0, Fell = 0;
		static TArray<FTry> All;
		if (!All.Num())
		{
			for (const FKey& K : { EKeys::D, EKeys::Right, EKeys::Gamepad_DPad_Right }) All.Add({ K, 1.f, [this] { return Keys.Steer > 0.9f; } });
			for (const FKey& K : { EKeys::A, EKeys::Left, EKeys::Gamepad_DPad_Left }) All.Add({ K, 1.f, [this] { return Keys.Steer < -0.9f; } });
			All.Add({ EKeys::Gamepad_LeftX, 0.6f, [this] { return Keys.Steer > 0.3f && Keys.Steer < 0.6f; } });
			All.Add({ EKeys::Gamepad_LeftX, -1.f, [this] { return Keys.Steer < -0.9f; } });
			for (const FKey& K : { EKeys::W, EKeys::Up, EKeys::Gamepad_RightTriggerAxis }) All.Add({ K, 1.f, [this] { return Keys.Paddle > 0.9f && S.Speed() > 0.05; } });
			for (const FKey& K : { EKeys::S, EKeys::Down, EKeys::Gamepad_LeftTriggerAxis }) All.Add({ K, 1.f, [this] { return Keys.Brake > 0.9f; } });
			for (const FKey& K : { EKeys::LeftShift, EKeys::RightShift, EKeys::LeftMouseButton, EKeys::Gamepad_FaceButton_Left, EKeys::Gamepad_RightShoulder }) All.Add({ K, 1.f, [this] { return Keys.bFart; } });
			for (const FKey& K : { EKeys::C, EKeys::MiddleMouseButton, EKeys::Gamepad_RightThumbstick }) All.Add({ K, 1.f, [this] { return Keys.bBehind; } });
			for (const FKey& K : { EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom }) All.Add({ K, 1.f, [this] { return Keys.bJump && !S.bGround; } });
			for (const FKey& K : { EKeys::Q, EKeys::RightMouseButton, EKeys::Gamepad_FaceButton_Right }) All.Add({ K, 1.f, [this] { const bool b = SquawkT > 0.f; SquawkT = 0.f; return b; } });
			for (const FKey& K : { EKeys::R, EKeys::Gamepad_FaceButton_Top }) All.Add({ K, 1.f, [this] { const bool b = S.Deaths > Fell; Fell = S.Deaths; return b; } });
			for (const FKey& K : { EKeys::BackSpace, EKeys::Gamepad_Special_Left }) All.Add({ K, 1.f, [this] { Fell = 0; return Mode == EBellyMode::Ready && S.Deaths == 0; } });
			for (const FKey& K : { EKeys::Escape, EKeys::Gamepad_Special_Right }) All.Add({ K, 1.f, [this] { const bool b = Page == EBellyPage::Pause; Turn(EBellyPage::Play); return b; } });
		}
		if (Mode == EBellyMode::Ready) Countdown = FMath::Min(Countdown, 0.2f);
		if (P.At < All.Num() && (P.Frames > 0 || (Mode == EBellyMode::Run && S.Run > 0.2 && !S.bDead && (S.bGround || P.At < 20))))
		{
			const FTry& Q = All[P.At];
			const auto Send = [&](bool bDown) { Boss->InputKey(FInputKeyEventArgs::CreateSimulated(Q.Key, Q.Key.IsAxis1D() ? IE_Axis : bDown ? IE_Pressed : IE_Released, bDown ? Q.Much : 0.f, 1)); };
			if (P.Frames == 0) Send(true);
			else if (P.Frames == 4) { if (Q.Does()) ++Fine; else Note(FString::Printf(TEXT("TEST keys: %s does nothing"), *Q.Key.ToString())); Send(false); }
			else if (P.Frames == 8 && (Keys.Steer != 0.f || Keys.Paddle > 0.f || Keys.Brake > 0.f || Keys.bJump || Keys.bFart || Keys.bBehind)) Note(FString::Printf(TEXT("TEST keys: %s does not let go"), *Q.Key.ToString()));
			if (++P.Frames > 9) { P.Frames = 0; ++P.At; }
		}
		else if (P.At == All.Num()) { Note(FString::Printf(TEXT("TEST keys: %d of %d work"), Fine, All.Num())); ++P.At; P.bEnd = true; P.T = 0.f; }
		if (P.T > 90.f) { Note(FString::Printf(TEXT("TEST keys: stuck at %d"), P.At)); P.bEnd = true; P.T = 0.f; }
	}

	// ---- alone against the clock. The second time against the first
	if (P.Kind == TEXT("clock"))
	{
		if (Mode == EBellyMode::Ready) Countdown = FMath::Min(Countdown, 0.5f);
		if (Mode == EBellyMode::Run && P.Races == 1 && S.Run > 12.0 && P.Shots == 0) { P.Shots = 1; TakeShot(Name + TEXT("clock_ghost")); Note(FString::Printf(TEXT("TEST clock: %d others, ghost %d, split gap %d"), Others.Num(), Others.Num() ? (int32)Others[0].bGhost : -1, bSplitGap)); }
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
			if (P.Shots == 1) { P.Shots = 2; P.Since = 0.f; Note(FString::Printf(TEXT("TEST grand %d: %s, number %d of %d, %d points, number %d in all"), GrandAt, *L->Name, WonPlace, Ranks.Num(), GrandPoints[0], GrandPlace())); if (GrandAt == 1 || GrandAt == BellyLevels::Count) TakeShot(FString::Printf(TEXT("grand_%02d"), GrandAt)); }
			else if (P.Since > 0.4f)
			{
				if (GrandAt < BellyLevels::Count) NextGrand();
				else { const UBellySave* Book = UBellySave::Get(); Note(FString::Printf(TEXT("TEST grand: over, cups %d %d %d"), Book->Cups[0], Book->Cups[1], Book->Cups[2])); P.bEnd = true; P.T = 0.f; }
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
		if (At >= 3 && Mode == EBellyMode::Run && !bSkipped && S.Run > 6.0)
		{
			bSkipped = true;
			Skip(*L, S, L->Length() - (bHost ? 420.0 : 520.0), bHost ? 1.5 : -1.5, 34.0);
			Was = S;
			Pilot.Begin(*L, 5, true);
			bFreshBody = bFreshCam = true;
		}
		if (At == 0 && G->PlayerArray.Num() >= 2 && Since > 5.f && Cover <= 0.f) { TakeShot(FString::Printf(TEXT("net_%s_lobby"), Who)); At = 1; Since = 0.f; }
		else if (At == 1 && Since > 1.5f) { if (M && G->Phase == EBellyPhase::Lobby) { M->Pick(1); M->StartRace(); } if (G->Phase == EBellyPhase::Race) { At = 2; Since = 0.f; } }
		else if (At == 2 && Mode == EBellyMode::Run && S.Run > 5.0) { TakeShot(FString::Printf(TEXT("net_%s_race"), Who)); Note(FString::Printf(TEXT("TEST %s sees %d others, the first %s, place %d of %d, the friend is at %.0f m, I am at %.0f m"), Who, Others.Num(), Others.Num() && Others[0].bShown ? TEXT("is visible") : TEXT("is hidden"), Place(), Ranks.Num(), Others.Num() ? Others[0].Way : -1.0, S.Best)); At = 3; Since = 0.f; }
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