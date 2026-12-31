#include "Belly/BellyUi.h"

#include "Belly/BellyGame.h"
#include "Belly/BellyLevels.h"
#include "Belly/BellySave.h"
#include "Belly/BellyStage.h"
#include "Belly/BellySteam.h"
#include "Belly/BellyWords.h"
#include "Core/Items.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/TipSettings.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Test/TipScript.h"
#include "View/TipAssets.h"

using namespace TipInk;

namespace
{
	const FLinearColor MedalInk[5] = { Hex(0xBFF3FF), Hex(0xFFD06A), Hex(0xC9D6E0), Hex(0xD98B4F), Hex(0x5F7F95) };

	FString DeathsOf(int32 N) { return FString::Printf(TEXT("%d %s"), N, N == 1 ? TEXT("death") : TEXT("deaths")); }
	FString Net1(float V) { return FString::Printf(TEXT("%.0f"), V); }
}

void SBellyRoot::Construct(const FArguments& A)
{
	Stage = A._Stage;
	Chosen = 1;
	UBellySave* S = UBellySave::Get();
	for (int32 i = 1; i <= BellyLevels::Count; ++i) if (S->Open(i) && !S->Of(i).bDone) { Chosen = i; break; }
	FTipArt::Get().Warm();
}

bool SBellyRoot::Menu() const { return Boss() && Boss()->Page != EBellyPage::Play; }

// ------------------------------------------------------------------------------------------------ hands

void SBellyRoot::Pad()
{
	APlayerController* C = Boss()->Boss;
	if (!C || !Touch.bActive || Typing()) return;
	const auto Hit = [&](const FKey& K) { return C->WasInputKeyJustPressed(K); };
	FVector2f Way = FVector2f::ZeroVector;
	if (Hit(EKeys::Gamepad_DPad_Left) || Hit(EKeys::Gamepad_LeftStick_Left) || Hit(EKeys::Left)) Way.X -= 1;
	if (Hit(EKeys::Gamepad_DPad_Right) || Hit(EKeys::Gamepad_LeftStick_Right) || Hit(EKeys::Right)) Way.X += 1;
	if (Hit(EKeys::Gamepad_DPad_Up) || Hit(EKeys::Gamepad_LeftStick_Up) || Hit(EKeys::Up)) Way.Y -= 1;
	if (Hit(EKeys::Gamepad_DPad_Down) || Hit(EKeys::Gamepad_LeftStick_Down) || Hit(EKeys::Down)) Way.Y += 1;
	const bool bOk = Hit(EKeys::Gamepad_FaceButton_Bottom) || Hit(EKeys::Enter);
	if ((!Way.IsZero() || bOk) && !Touch.bPad) { Touch.bPad = true; return; }
	if (!Touch.bPad) return;
	if (Touch.Slider && Touch.Slider == Touch.Focus && Way.X != 0.f) { Touch.Nudge = Way.X; Way.X = 0.f; }
	if (!Way.IsZero()) if (const uint32 N = Touch.Neighbour(Way)) if (N != Touch.Focus) { Touch.Focus = N; Boss()->Tone("hover", 0.7f); }
	if (bOk && Touch.Focus) Touch.Pending = Touch.Focus;
	if (Hit(EKeys::Gamepad_FaceButton_Right)) Todo.Add([this] { Back(); });
}

void SBellyRoot::Back()
{
	ABellyStage* S = Boss();
	const bool bNet = S->Boss->Online();
	S->Tone("back");
	switch (S->Page)
	{
	case EBellyPage::Pause: S->Turn(EBellyPage::Play); break;
	case EBellyPage::Settings: case EBellyPage::Hats: case EBellyPage::Help:
		UTipSettings::Get()->Store(); UBellySave::Get()->Store();
		S->Turn(S->Before == EBellyPage::Pause || S->Before == EBellyPage::Lobby ? S->Before : bNet ? EBellyPage::Lobby : EBellyPage::Title);
		break;
	case EBellyPage::Levels: case EBellyPage::Net: BellyNet::Trouble.Reset(); S->Turn(EBellyPage::Title); break;
	case EBellyPage::Result: if (!bNet) { S->Open(S->L->Number, EBellyMode::Show); S->Turn(EBellyPage::Levels); } break;
	default: break;
	}
}

void SBellyRoot::Step(float InDt)
{
	ABellyStage* S = Boss();
	if (!S || !S->Boss) return;
	Dt = InDt;
	Clock += Dt;
	CaretT += Dt;
	TArray<TFunction<void()>> Now = MoveTemp(Todo);
	Todo.Reset();
	for (TFunction<void()>& F : Now) F();
	const bool bMouse = Menu();
	SetVisibility(bMouse ? EVisibility::Visible : EVisibility::HitTestInvisible);
	if (Touch.bActive != bMouse)
	{
		Touch.bActive = bMouse;
		Touch.Held = Touch.Pending = 0;
		Touch.bDown = false;
		if (!bMouse) StopTyping();
	}
	if (!MouseWas.IsSet() || MouseWas.GetValue() != bMouse)
	{
		MouseWas = bMouse;
		APlayerController* C = S->Boss;
		if (bMouse)
		{
			FInputModeGameAndUI I;
			I.SetHideCursorDuringCapture(false);
			I.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			C->SetInputMode(I);
		}
		else
		{
			FInputModeGameOnly I;
			I.SetConsumeCaptureMouseDown(false);
			C->SetInputMode(I);
		}
	}
	S->Boss->bShowMouseCursor = bMouse && !Touch.bPad;
	Touch.HeldFor = Touch.bDown ? Touch.HeldFor + Dt : 0.f;
	Pad();
	if (S->Keys.bEsc && bMouse && S->PageT > 0.05f) Back();
}

FReply SBellyRoot::OnMouseMove(const FGeometry& Geo, const FPointerEvent& E)
{
	if (!Touch.bActive) return FReply::Unhandled();
	const FVector2f P = Local(Geo, E.GetScreenSpacePosition());
	if (FVector2f::DistSquared(P, Touch.Mouse) > 4.f) Touch.bPad = false;
	Touch.Mouse = P;
	return FReply::Handled();
}

FReply SBellyRoot::OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& E)
{
	if (!Touch.bActive || E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	Touch.Mouse = Local(Geo, E.GetScreenSpacePosition());
	Touch.bPad = false;
	Touch.bDown = true;
	Touch.Held = Touch.Hot = Touch.Under(Touch.Mouse);
	if (Typing() && Touch.Held != Field) StopTyping();
	return FReply::Handled().CaptureMouse(AsShared());
}

FReply SBellyRoot::OnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& E)
{
	if (E.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	if (Touch.bActive && Touch.bDown)
	{
		Touch.Mouse = Local(Geo, E.GetScreenSpacePosition());
		if (Touch.Held && Touch.Under(Touch.Mouse) == Touch.Held) Touch.Pending = Touch.Held;
	}
	Touch.bDown = false;
	Touch.Held = 0;
	return FReply::Handled().ReleaseMouseCapture();
}

FReply SBellyRoot::OnMouseWheel(const FGeometry&, const FPointerEvent& E)
{
	if (!Touch.bActive) return FReply::Unhandled();
	Touch.Wheel += E.GetWheelDelta();
	return FReply::Handled();
}

FReply SBellyRoot::OnKeyChar(const FGeometry&, const FCharacterEvent& E)
{
	if (!Field || !FieldText) return FReply::Unhandled();
	const TCHAR Ch = E.GetCharacter();
	if (Ch < 32 || Ch == 127 || E.IsControlDown()) return FReply::Handled();
	if (FieldText->Len() < FieldMax) { FieldText->AppendChar(Ch); Boss()->Tone("type", 0.6f); }
	CaretT = 0.f;
	return FReply::Handled();
}

FReply SBellyRoot::OnKeyDown(const FGeometry&, const FKeyEvent& E)
{
	if (!Field || !FieldText) return FReply::Unhandled();
	const FKey K = E.GetKey();
	if (K == EKeys::BackSpace) { if (E.IsControlDown()) FieldText->Reset(); else FieldText->LeftChopInline(1); CaretT = 0.f; }
	else if (K == EKeys::V && E.IsControlDown())
	{
		FString Clip;
		FPlatformApplicationMisc::ClipboardPaste(Clip);
		Clip.ReplaceInline(TEXT("\r"), TEXT("")); Clip.ReplaceInline(TEXT("\n"), TEXT(""));
		*FieldText = (*FieldText + Clip.TrimStartAndEnd()).Left(FieldMax);
	}
	else if (K == EKeys::Enter || K == EKeys::Escape || K == EKeys::Tab) StopTyping();
	return FReply::Handled();
}

void SBellyRoot::StopTyping()
{
	if (!Field) return;
	if (FieldText == &NameNow)
	{
		UTipSettings::Get()->Name = NameNow.TrimStartAndEnd().Left(16);
		UTipSettings::Get()->Store();
		if (Boss()) Boss()->Boss->TellLook();
	}
	Field = 0;
	FieldText = nullptr;
	if (FSlateApplication::IsInitialized()) FSlateApplication::Get().SetAllUserFocusToGameViewport();
}

// ------------------------------------------------------------------------------------------------ pieces

bool SBellyRoot::Entry(FTipCanvas& U, const TCHAR* Name, const FTipRect& R0, const FString& Text, const TCHAR* Glyph, bool bMain)
{
	const uint32 Id = TipId(Name);
	const bool bHit = U.Zone(Id, R0);
	const float K = U.Warm(Id);
	const FTipRect R = R0.Move(K * 14.f, 0.f);
	U.Shadow(R, 14.f, 22.f, 0.45f);
	U.Box(R, Mix(bMain ? Orange : Deep, bMain ? Hex(0xFF9A4F) : Shelf, K), 14.f, Fade(bMain ? Hex(0xFFD2A6) : Ice, 0.25f + 0.55f * K), 1.6f);
	U.Glyph(Glyph, R.X + 38.f, R.Cy(), 30.f, bMain ? White : Mix(Ice, White, K), K * -8.f);
	U.Text(Text, R.X + 74.f, R.Cy(), ETipFont::NumBold, bMain ? 32.f : 26.f, White);
	if (bHit) U.Sound(TEXT("click"));
	return bHit;
}

bool SBellyRoot::TextField(FTipCanvas& U, uint32 Id, const FTipRect& R, FString& Value, int32 Max, const FString& Hint)
{
	if (U.Zone(Id, R))
	{
		Field = Id;
		FieldText = &Value;
		FieldMax = Max;
		CaretT = 0.f;
		if (FSlateApplication::IsInitialized()) FSlateApplication::Get().SetKeyboardFocus(AsShared(), EFocusCause::SetDirectly);
		U.Sound(TEXT("click"));
	}
	const bool bOn = Field == Id;
	U.Box(R, Fade(Black, 0.42f), 12.f, bOn ? Orange : Fade(Ice, 0.25f + 0.4f * U.Warm(Id)), bOn ? 2.2f : 1.5f);
	const float W = Value.IsEmpty() && !bOn ? U.Text(Hint, R.X + 20.f, R.Cy(), ETipFont::Text, 22.f, Dim) : U.Text(Value, R.X + 20.f, R.Cy(), ETipFont::TextMid, 24.f, White);
	if (bOn && FMath::Fmod(CaretT, 1.f) < 0.55f) U.Box(FTipRect(R.X + 22.f + (Value.IsEmpty() ? 0.f : W), R.Cy() - 14.f, 2.5f, 28.f), Orange);
	return bOn;
}

void SBellyRoot::Sheet(FTipCanvas& U, const FTipRect& R)
{
	U.Shadow(R, 26.f, 60.f, 0.6f);
	U.Box(R, Hex(0x07131F, 0.90f), 26.f, Fade(Ice, 0.28f), 1.6f);
}

void SBellyRoot::MedalAt(FTipCanvas& U, float X, float Y, float Px, int32 Medal)
{
	const FLinearColor C = MedalInk[FMath::Clamp(Medal, 0, 4)];
	if (Medal > 3) { U.Ring(FVector2f(X, Y), Px * 0.36f, Fade(C, 0.6f), 2.f); return; }
	if (Medal == 0) U.Cloud(FVector2f(X, Y), Px * 0.9f, Px * 0.9f, Fade(C, 0.35f));
	U.Glyph(TEXT("medal"), X, Y, Px, C);
}

// ------------------------------------------------------------------------------------------------ the picture

int32 SBellyRoot::OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&, FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle&, bool) const
{
	SBellyRoot* Me = const_cast<SBellyRoot*>(this);
	const FVector2f S(Geo.GetLocalSize());
	if (S.X < 8.f || S.Y < 8.f || !Boss()) return LayerId;
	Me->LastScale = FMath::Min(S.Y / 1080.f, S.X / 1500.f) * FMath::Clamp(UTipSettings::Get()->UiScale, 0.7f, 1.2f);
	FTipTouch& T = Me->Touch;
	++T.Frame;
	T.Clicked = T.Pending;
	T.Pending = 0;
	T.Spots.Reset();
	int32 Top;
	{
		FTipCanvas U(T, Geo, Out, LayerId + 1, LastScale, Clock, Dt);
		U.bBlur = false;
		U.Speaker = [Me](const TCHAR* N, float V, float P)
		{
			static const TMap<FString, FName> Real = { { TEXT("ui_click"), "click" }, { TEXT("ui_toggle"), "toggle_on" }, { TEXT("ui_off"), "toggle_off" }, { TEXT("ui_hover"), "hover" }, { TEXT("ui_deny"), "denied" } };
			const FName* R = Real.Find(N);
			if (Me->Boss()) Me->Boss()->Tone(R ? *R : FName(N), V, P);
		};
		Me->Paint(U);
		Top = U.Flush();
	}
	T.LastHot = T.Hot;
	T.Hot = !T.bActive ? 0 : T.bPad ? T.Focus : T.Under(T.Mouse);
	if (T.Hot && T.Hot != T.LastHot && !T.bPad) Me->Boss()->Tone("hover", 0.5f);
	T.LastSpots = T.Spots;
	if (T.bPad && T.bActive && !T.Find(T.Focus)) for (const FTipTouch::FSpot& P : T.Spots) if (P.bFocus) { T.Focus = P.Id; break; }
	T.Wheel = 0.f;
	T.Nudge = 0.f;
	T.Forget();
	return Top;
}

void SBellyRoot::Paint(FTipCanvas& U)
{
	ABellyStage* S = Boss();
	const FTipRect All(0, 0, U.Size.X, U.Size.Y);
	if (S->Mode != EBellyMode::Show && S->Page != EBellyPage::Result) { Tags(U); Hud(U); }
	const bool bBoard = S->Page != EBellyPage::Play && S->Page != EBellyPage::Title;
	if (bBoard) U.Box(All, Hex(0x020A12, S->Page == EBellyPage::Result ? 0.30f : 0.38f * FMath::Clamp(S->PageT / 0.2f, 0.f, 1.f)));
	switch (S->Page)
	{
	case EBellyPage::Title: Title(U); break;
	case EBellyPage::Levels: Levels(U); break;
	case EBellyPage::Hats: Hats(U); break;
	case EBellyPage::Settings: Settings(U); break;
	case EBellyPage::Net: Net(U); break;
	case EBellyPage::Lobby: Lobby(U); break;
	case EBellyPage::Pause: Pause(U); break;
	case EBellyPage::Result: Result(U); break;
	case EBellyPage::Help: Help(U); break;
	case EBellyPage::Play: Speech(U); break;
	}
	if (Touch.bPad && Touch.bActive) if (const FTipTouch::FSpot* F = Touch.Find(Touch.Focus)) U.Frame(F->R.In(-5.f), Orange, 18.f, 3.f);
	if (S->Cover > 0.f)
	{
		U.Box(All, Hex(0x041019, S->Cover >= 1.f ? 1.f : FMath::Clamp(S->Cover * 1.3f, 0.f, 1.f)));
		if (S->Cover >= 1.f)
		{
			U.Glyph(TEXT("penguin"), All.Cx(), All.Cy() - 40.f, 110.f, Ice, FMath::Sin(Clock * 5.f) * 14.f);
			U.Text(TEXT("Polishing bellies"), All.Cx(), All.Cy() + 62.f, ETipFont::Num, 28.f, Soft, 1);
			U.Bar(FTipRect::Mid(All.Cx(), All.Cy() + 110.f, 360.f, 8.f), TipAssets::Share(), Orange, Fade(White, 0.12f));
		}
	}
}

// ------------------------------------------------------------------------------------------------ pages

void SBellyRoot::Title(FTipCanvas& U)
{
	ABellyStage* S = Boss();
	UBellySave* Save = UBellySave::Get();
	const float H = U.Size.Y, X = 110.f;
	U.Grad(FTipRect(0, 0, 900.f, H), Hex(0x041019, 0.80f), Hex(0x041019, 0.f), 0.f, true);
	const float Wob = FMath::Sin(Clock * 1.7f);
	U.Push(FVector2f(X + 260.f, 205.f), 1.f, -3.f + Wob * 0.8f);
	U.Text(TEXT("BELLYACHE"), X, 190.f, ETipFont::NumBold, 132.f, White, 0, 0.f, 5.f, Hex(0x0B2C44));
	U.Pop();
	U.Text(TEXT("A rage game about a penguin that never stands up"), X + 6.f, 292.f, ETipFont::Text, 25.f, Soft);
	float Y = 352.f;
	const float W = 430.f;
	const int32 Next = [&] { for (int32 i = 1; i <= BellyLevels::Count; ++i) if (Save->Open(i) && !Save->Of(i).bDone) return i; return 0; }();
	const auto Row = [&](float Hh) { const FTipRect R(X, Y, W, Hh); Y += Hh + 12.f; return R; };
	if (Entry(U, TEXT("t_play"), Row(80.f), Next == 1 ? TEXT("Start sliding") : Next ? FString::Printf(TEXT("Continue: level %d"), Next) : FString(TEXT("Play again")), TEXT("slide"), true))
		Todo.Add([this, S, Next] { if (Next) { Chosen = Next; S->bMarathon = false; S->Open(Next, EBellyMode::Ready); S->Turn(EBellyPage::Play); } else S->Turn(EBellyPage::Levels); });
	if (Entry(U, TEXT("t_levels"), Row(62.f), TEXT("Levels and rivals"), TEXT("mountain"))) Todo.Add([S] { S->Turn(EBellyPage::Levels); });
	if (Entry(U, TEXT("t_net"), Row(62.f), TEXT("Race against friends"), TEXT("users"))) Todo.Add([S] { S->Turn(EBellyPage::Net); });
	if (Entry(U, TEXT("t_hats"), Row(62.f), TEXT("Hats"), TEXT("crown"))) Todo.Add([S] { S->Turn(EBellyPage::Hats); });
	if (Entry(U, TEXT("t_help"), Row(62.f), TEXT("How to belly"), TEXT("help"))) Todo.Add([S] { S->Turn(EBellyPage::Help); });
	if (Entry(U, TEXT("t_set"), Row(62.f), TEXT("Settings"), TEXT("gear"))) Todo.Add([S] { S->Turn(EBellyPage::Settings); });
	if (Entry(U, TEXT("t_quit"), Row(62.f), TEXT("Rage quit"), TEXT("exit"))) Todo.Add([S] { UBellySave::Get()->Store(); UTipSettings::Get()->Store(); UKismetSystemLibrary::QuitGame(S, S->Boss, EQuitPreference::Quit, false); });
	const int32 Points = Save->Points();
	U.Text(FString::Printf(TEXT("%s, %s"), *UTipSettings::Get()->NiceName(), *BellyWords::Rank(Points, Save->Deaths)), X + 4.f, H - 82.f, ETipFont::TextBold, 24.f, Gold);
	U.Text(FString::Printf(TEXT("%d of 50 points   ·   %d deaths, all of them your fault"), Points, Save->Deaths), X + 4.f, H - 48.f, ETipFont::Text, 20.f, Soft);
}

void SBellyRoot::Levels(FTipCanvas& U)
{
	ABellyStage* S = Boss();
	UBellySave* Save = UBellySave::Get();
	FTipRect R = FTipRect::Mid(U.Size.X * 0.5f, U.Size.Y * 0.5f, FMath::Min(U.Size.X - 100.f, 1640.f), 940.f);
	Sheet(U, R);
	R = R.In(44.f, 34.f);
	FTipRect Head = R.Top(62.f, 18.f);
	U.Text(TEXT("Pick your pain"), Head.X, Head.Cy(), ETipFont::NumBold, 44.f, White);
	if (U.Button(TipId(TEXT("back")), Head.Right(150.f), TEXT("Back"), ETipButton::Quiet, true, TEXT("arrow_left"))) Todo.Add([this] { Back(); });
	if (U.Button(TipId(TEXT("marathon")), FTipRect(Head.R() - 330.f, Head.Y, 310.f, Head.H), Save->Marathon > 0.f ? FString::Printf(TEXT("All ten: %s"), *BellyWords::Time(Save->Marathon)) : FString(TEXT("All ten in a row")), ETipButton::Quiet, Save->Open(BellyLevels::Count), TEXT("infinity")))
		Todo.Add([S] { S->StartMarathon(); });
	FTipRect Right = R.Right(FMath::Min(560.f, R.W * 0.40f), 30.f);
	for (int32 i = 1; i <= BellyLevels::Count; ++i)
	{
		const FBellyLevel& L = BellyLevels::Get(i);
		const FBellyLevelSave& B = Save->Of(i);
		const bool bOpen = Save->Open(i), bMe = Chosen == i;
		const FTipRect C = R.Row((i - 1) / 2, 5, 14.f).Col((i - 1) % 2, 2, 14.f);
		const uint32 Id = TipId(TEXT("level"), i);
		if (U.Zone(Id, C)) { Chosen = i; U.Sound(bOpen ? TEXT("click") : TEXT("denied")); if (bOpen) Todo.Add([S, i] { S->Open(i, EBellyMode::Show); }); }
		const float K = U.Warm(Id), In = FTipCanvas::Stagger(S->PageT, i);
		U.Push(C.C(), 0.96f + 0.04f * In, 0.f, FVector2f::ZeroVector, In);
		U.Box(C, bMe ? Hex(0x1B4766) : Mix(Hex(0x0C2030), Shelf, K), 16.f, bMe ? Orange : Fade(Ice, 0.16f + 0.4f * K), bMe ? 2.6f : 1.4f);
		U.Text(FString::FromInt(i), C.X + 46.f, C.Cy(), ETipFont::NumBold, 58.f, bOpen ? Mix(L.IceTop, White, 0.2f) : Dim, 1);
		U.Fit(L.Name, C.X + 96.f, C.Cy() - 26.f, C.W - 180.f, ETipFont::TextBold, 25.f, bOpen ? White : Dim);
		if (bOpen)
		{
			U.Text(B.Best > 0.f ? BellyWords::Time(B.Best) : B.bDone ? FString(TEXT("done, with help")) : FString(TEXT("not yet")), C.X + 96.f, C.Cy() + 12.f, ETipFont::Num, 23.f, B.Best > 0.f ? Ice : Dim);
			for (int32 f = 0; f < 3; ++f) U.Glyph(TEXT("fish"), C.X + 106.f + f * 30.f, C.Cy() + 44.f, 22.f, (B.Fish >> f) & 1 ? Gold : Fade(Dim, 0.5f));
			U.Text(DeathsOf(B.Deaths), C.X + 204.f, C.Cy() + 44.f, ETipFont::Text, 18.f, Soft);
			MedalAt(U, C.R() - 46.f, C.Cy(), 56.f, B.bDone ? B.Medal : 4);
		}
		else
		{
			U.Glyph(TEXT("lock"), C.R() - 46.f, C.Cy(), 34.f, Dim);
			U.Text(FString::Printf(TEXT("finish level %d first, or die there 40 times"), i - 1), C.X + 96.f, C.Cy() + 14.f, ETipFont::Text, 17.f, Dim);
		}
		U.Pop();
	}
	// ---- what is known about the chosen one
	const FBellyLevel& L = BellyLevels::Get(Chosen);
	const FBellyLevelSave& B = Save->Of(Chosen);
	U.Box(Right, Hex(0x0C2030, 0.9f), 18.f, Fade(Ice, 0.18f), 1.4f);
	FTipRect D = Right.In(28.f, 24.f);
	U.Fit(L.Name, D.X, D.Y + 22.f, D.W, ETipFont::NumBold, 36.f, White);
	D.Top(48.f);
	D.Top(U.Wrap(L.Motto, D, ETipFont::Text, 21.f, Soft) + 16.f);
	const float* M = BellyRivals::Medals(Chosen);
	FTipRect Med = D.Top(76.f, 16.f);
	for (int32 i = 0; i < 4; ++i)
	{
		const FTipRect C = Med.Col(i, 4, 8.f);
		U.Glyph(TEXT("medal"), C.X + 20.f, C.Cy(), 32.f, MedalInk[i]);
		U.Text(BellyWords::Time(M[i]).LeftChop(1), C.X + 42.f, C.Cy(), ETipFont::Num, 20.f, White);
	}
	U.Label(TEXT("Race against"), D.X, D.Y + 8.f, 15.f, Dim);
	D.Top(26.f);
	for (int32 i = 0; i < 5; ++i)
	{
		const FTipRect C = D.Top(47.f, 7.f);
		const uint32 Id = TipId(TEXT("rival"), i);
		const bool bMe = Save->Rival == i;
		if (U.Zone(Id, C)) { Save->Rival = i; Save->bOwnGhost = i != 4; Save->Store(); U.Sound(TEXT("tab")); }
		U.Box(C, bMe ? Hex(0x1B4766) : Mix(Hex(0x0A1A28), Shelf, U.Warm(Id)), 12.f, bMe ? Orange : Fade(Ice, 0.12f), bMe ? 2.2f : 1.2f);
		const FBellyGhost* G = i < 3 ? BellyRivals::Run(Chosen, i) : nullptr;
		U.Glyph(i < 3 ? TEXT("penguin") : i == 3 ? TEXT("user") : TEXT("cross"), C.X + 28.f, C.Cy(), 26.f, i < 3 ? Hex(tip::CHAT_COLORS[(size_t)BellyRivals::Who(i).Colour]) : Soft);
		U.Text(i < 3 ? BellyRivals::Who(i).Name : i == 3 ? TEXT("Only yourself, earlier") : TEXT("Nobody. I came for the view"), C.X + 56.f, C.Cy(), ETipFont::TextMid, 21.f, White);
		if (G) U.Text(BellyWords::Time(G->Time), C.R() - 18.f, C.Cy(), ETipFont::Num, 21.f, B.Best > 0.f && B.Best < G->Time ? Good : Soft, 2);
	}
	D.Top(10.f);
	FTipRect Play = D.Bottom(78.f, 14.f);
	const bool bOpen = Save->Open(Chosen);
	if (U.Button(TipId(TEXT("go")), Play, bOpen ? TEXT("SLIDE") : TEXT("LOCKED"), ETipButton::Main, bOpen, bOpen ? TEXT("slide") : TEXT("lock"), 32.f))
		Todo.Add([this, S] { S->bMarathon = false; S->Open(Chosen, EBellyMode::Ready); S->Turn(EBellyPage::Play); });
	U.Label(TEXT("Your best"), D.X, D.Y + 8.f, 15.f, Dim);
	if (!B.Top.Num()) U.Text(TEXT("Nothing yet. The board is as clean as your record."), D.X, D.Y + 42.f, ETipFont::Text, 19.f, Dim);
	for (int32 i = 0; i < B.Top.Num(); ++i)
	{
		const float Yy = D.Y + 40.f + i * 27.f;
		if (Yy > D.B() - 4.f) break;
		U.Text(FString::Printf(TEXT("%d."), i + 1), D.X, Yy, ETipFont::Num, 20.f, Dim);
		U.Text(BellyWords::Time(B.Top[i]), D.X + 34.f, Yy, ETipFont::Num, 20.f, i ? Soft : Gold);
	}
}

void SBellyRoot::Hats(FTipCanvas& U)
{
	ABellyStage* S = Boss();
	UBellySave* Save = UBellySave::Get();
	UTipSettings* T = UTipSettings::Get();
	FTipRect R(70.f, U.Size.Y * 0.5f - 450.f, FMath::Min(900.f, U.Size.X * 0.56f), 900.f);
	Sheet(U, R);
	R = R.In(40.f, 32.f);
	FTipRect Head = R.Top(58.f, 14.f);
	U.Text(TEXT("Dress for the fall"), Head.X, Head.Cy(), ETipFont::NumBold, 42.f, White);
	if (U.Button(TipId(TEXT("back")), Head.Right(150.f), TEXT("Back"), ETipButton::Quiet, true, TEXT("arrow_left"))) Todo.Add([this] { Back(); });
	U.Text(FString::Printf(TEXT("%d points. Medals bring up to 4 each, all three fish of a level 1 more."), Save->Points()), R.X, R.Y + 8.f, ETipFont::Text, 20.f, Soft);
	R.Top(36.f);
	if (!bNameRead) { bNameRead = true; NameNow = T->Name; }
	FTipRect Strip = R.Top(56.f, 16.f);
	U.Label(TEXT("Name"), Strip.X, Strip.Cy(), 15.f, Dim);
	TextField(U, TipId(TEXT("name")), FTipRect(Strip.X + 90.f, Strip.Y, 340.f, Strip.H), NameNow, 16, TEXT("Penguin"));
	Strip = R.Top(56.f, 18.f);
	U.Label(TEXT("Colour"), Strip.X, Strip.Cy(), 15.f, Dim);
	for (int32 i = 0; i < 8; ++i)
	{
		const FVector2f C(Strip.X + 116.f + i * 62.f, Strip.Cy());
		const uint32 Id = TipId(TEXT("colour"), i);
		if (U.Zone(Id, FTipRect::Mid(C.X, C.Y, 54.f, 54.f))) { T->Colour = i; T->Store(); Todo.Add([S] { S->Dress(); }); U.Sound(TEXT("tab")); }
		U.Disc(C, 21.f + 3.f * U.Warm(Id), Hex(tip::COLORS[(size_t)i]), T->Colour == i ? White : Fade(White, 0.2f), T->Colour == i ? 3.5f : 1.5f);
	}
	const TConstArrayView<UBellySave::FHat> All = UBellySave::Hats();
	for (int32 i = 0; i < All.Num(); ++i)
	{
		const UBellySave::FHat& H = All[i];
		const FTipRect C = R.Row(i / 2, 5, 12.f).Col(i % 2, 2, 12.f);
		const bool bHas = Save->HasHat(H.Id), bMe = T->Hat == H.Id;
		const uint32 Id = TipId(TEXT("hat"), i);
		if (U.Zone(Id, C)) { if (bHas) { T->Hat = H.Id; T->Store(); Todo.Add([S] { S->Dress(); }); U.Sound(TEXT("hat")); } else U.Sound(TEXT("denied")); }
		U.Box(C, bMe ? Hex(0x1B4766) : Mix(Hex(0x0C2030), Shelf, U.Warm(Id)), 14.f, bMe ? Orange : Fade(Ice, 0.16f), bMe ? 2.4f : 1.3f);
		U.Text(H.Name, C.X + 24.f, C.Cy() - 20.f, ETipFont::TextBold, 25.f, bHas ? White : Dim);
		if (bHas) U.Wrap(H.Line, FTipRect(C.X + 24.f, C.Cy() + 2.f, C.W - 40.f, 50.f), ETipFont::Text, 17.f, Soft, 0, 1.25f, true, 2);
		else { U.Glyph(TEXT("lock"), C.R() - 32.f, C.Cy(), 26.f, Dim); U.Text(FString::Printf(TEXT("at %d points"), H.Points), C.X + 24.f, C.Cy() + 16.f, ETipFont::Text, 19.f, Dim); }
	}
}

void SBellyRoot::Settings(FTipCanvas& U)
{
	UTipSettings* T = UTipSettings::Get();
	FTipRect R = FTipRect::Mid(U.Size.X * 0.5f, U.Size.Y * 0.5f, 980.f, 930.f);
	Sheet(U, R);
	R = R.In(48.f, 34.f);
	FTipRect Head = R.Top(58.f, 20.f);
	U.Text(TEXT("Settings"), Head.X, Head.Cy(), ETipFont::NumBold, 42.f, White);
	if (U.Button(TipId(TEXT("back")), Head.Right(150.f), TEXT("Back"), ETipButton::Quiet, true, TEXT("arrow_left"))) Todo.Add([this] { Back(); });
	const auto Row = [&](const TCHAR* Name) { const FTipRect L = R.Top(46.f, 10.f); U.Text(Name, L.X, L.Cy(), ETipFont::TextMid, 23.f, Frost); return FTipRect(L.X + 420.f, L.Y, L.W - 420.f, L.H); };
	const auto Slide = [&](const TCHAR* Name, float& V, float A, float B, float By, const FString& Say)
	{
		const FTipRect L = Row(Name);
		const bool b = U.Slider(TipId(Name), FTipRect(L.X, L.Y + 6.f, L.W - 90.f, L.H - 12.f), V, A, B, By);
		U.Text(Say, L.R(), L.Cy(), ETipFont::Num, 21.f, Soft, 2);
		return b;
	};
	const auto Pick = [&](const TCHAR* Name, int32& V, TConstArrayView<const TCHAR*> Of)
	{
		const FTipRect L = Row(Name);
		bool b = false;
		for (int32 i = 0; i < Of.Num(); ++i) if (U.Button(TipId(Name, i), L.Col(i, Of.Num(), 8.f), Of[i], V == i ? ETipButton::Main : ETipButton::Quiet, true, nullptr, 18.f)) { V = i; b = true; }
		return b;
	};
	const auto Flip = [&](const TCHAR* Name, bool& V) { const FTipRect L = Row(Name); if (U.Toggle(TipId(Name), FTipRect(L.X, L.Cy() - 17.f, 66.f, 34.f), V)) { V = !V; return true; } return false; };
	const auto Percent = [](float V) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt32(V * 100.f)); };
	Slide(TEXT("Volume"), T->Volume, 0.f, 1.f, 0.f, Percent(T->Volume));
	Slide(TEXT("Sea and wind"), T->Ambience, 0.f, 1.f, 0.f, Percent(T->Ambience));
	Slide(TEXT("Music"), T->Swells, 0.f, 1.f, 0.f, Percent(T->Swells));
	Slide(TEXT("Mouse speed"), T->MouseSpeed, 0.2f, 3.f, 0.05f, FString::Printf(TEXT("%.2f"), T->MouseSpeed));
	Slide(TEXT("Stick speed"), T->PadSpeed, 0.2f, 3.f, 0.05f, FString::Printf(TEXT("%.2f"), T->PadSpeed));
	Slide(TEXT("Field of view"), T->Fov, 80.f, 120.f, 1.f, Net1(T->Fov));
	Slide(TEXT("Camera shake"), T->Shake, 0.f, 1.f, 0.f, Percent(T->Shake));
	Flip(TEXT("Invert up and down"), T->bInvert);
	Flip(TEXT("Fewer flashes and shakes"), T->bCalm);
	int32 Q = T->Level();
	if (Pick(TEXT("Picture quality"), Q, { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Ultra") })) { T->Quality = Q; Todo.Add([T] { T->Apply(false); }); }
	if (Slide(TEXT("Sharpness"), T->RenderScale, 50.f, 100.f, 5.f, FString::Printf(TEXT("%d%%"), (int32)T->RenderScale))) Todo.Add([T] { T->Apply(false); });
	if (Pick(TEXT("Window"), T->WindowMode, { TEXT("Full"), TEXT("Borderless"), TEXT("Window") })) Todo.Add([T] { T->Apply(true); });
	if (Flip(TEXT("Vertical sync"), T->bVSync)) Todo.Add([T] { T->Apply(false); });
}

void SBellyRoot::Net(FTipCanvas& U)
{
	ABellyStage* S = Boss();
	UTipSettings* T = UTipSettings::Get();
	if (Joining.IsEmpty() && S->PageT < 0.1f) Joining = T->LastJoin;
	const bool bSteam = BellySteam::Ready();
	const TArray<BellySteam::FFriend> Pals = bSteam ? BellySteam::Friends().FilterByPredicate([](const BellySteam::FFriend& F) { return F.Lobby != 0; }) : TArray<BellySteam::FFriend>();
	FTipRect R = FTipRect::Mid(U.Size.X * 0.5f, U.Size.Y * 0.5f, 900.f, 890.f);
	Sheet(U, R);
	R = R.In(48.f, 36.f);
	FTipRect Head = R.Top(58.f, 16.f);
	U.Text(TEXT("Race against friends"), Head.X, Head.Cy(), ETipFont::NumBold, 42.f, White);
	if (U.Button(TipId(TEXT("back")), Head.Right(150.f), TEXT("Back"), ETipButton::Quiet, true, TEXT("arrow_left"))) Todo.Add([this] { Back(); });
	R.Top(U.Wrap(TEXT("Up to eight penguins, one track, all at the same time. Points for every race. Friendships are not insured."), R, ETipFont::Text, 22.f, Soft) + 26.f);
	if (!BellyNet::Trouble.IsEmpty()) R.Top(U.Wrap(BellyNet::Trouble, R, ETipFont::TextMid, 21.f, Bad) + 14.f);
	// ---- with Steam: no address, no router
	const bool bKnock = BellySteam::Knocking();
	if (U.Button(TipId(TEXT("shost")), R.Top(78.f, 22.f), TEXT("Open a race for Steam friends"), ETipButton::Main, bSteam && !bKnock, TEXT("users"), 28.f)) Todo.Add([S] { S->Boss->Host(true); });
	U.Label(TEXT("Friends with an open race"), R.X, R.Y + 6.f, 15.f, Dim);
	R.Top(26.f);
	FTipRect Open = R.Top(192.f, 18.f);
	if (!bSteam) U.Wrap(TEXT("Steam is not running. Start it, log in, then start the game again."), Open, ETipFont::Text, 21.f, Soft);
	else if (bKnock) U.Text(TEXT("Knocking on the ice ..."), Open.X, Open.Y + 18.f, ETipFont::Text, 21.f, Soft);
	else if (Pals.IsEmpty()) U.Wrap(TEXT("Nobody yet. As soon as a friend opens a race, it shows up here. Steam calls this game \"Spacewar\", that is normal."), Open, ETipFont::Text, 21.f, Soft);
	else for (int32 i = 0; i < Pals.Num() && i < 3; ++i)
	{
		FTipRect C = Open.Top(58.f, 9.f);
		const bool bSame = Pals[i].Version == TIP_VERSION;
		U.Box(C, Hex(0x0C2030), 12.f, Fade(Ice, 0.14f), 1.2f);
		if (U.Button(TipId(TEXT("sjoin"), i), C.Right(170.f, 14.f), bSame ? TEXT("Join") : *FString::Printf(TEXT("has %s"), *Pals[i].Version), ETipButton::Main, bSame, TEXT("login"), 22.f)) Todo.Add([L = Pals[i].Lobby] { BellySteam::Join(L); });
		U.Fit(Pals[i].Name, C.X + 22.f, C.Cy(), C.W - 30.f, ETipFont::TextBold, 24.f, White);
	}
	// ---- without
	U.Label(TEXT("Without Steam: by address"), R.X, R.Y + 6.f, 15.f, Dim);
	R.Top(26.f);
	FTipRect Strip = R.Top(64.f, 18.f);
	const FTipRect Go = Strip.Right(190.f, 14.f);
	TextField(U, TipId(TEXT("address")), Strip, Joining, 64, TEXT("192.168.1.20"));
	if (U.Button(TipId(TEXT("join")), Go, TEXT("Join"), ETipButton::Quiet, !Joining.IsEmpty() && !bKnock, TEXT("login"), 24.f)) Todo.Add([this, S, T] { StopTyping(); T->LastJoin = Joining; T->Store(); S->Boss->Join(Joining); });
	if (U.Button(TipId(TEXT("host")), R.Top(56.f, 16.f), TEXT("Open a race by address"), ETipButton::Quiet, !bKnock, TEXT("broadcast"), 22.f)) Todo.Add([S] { S->Boss->Host(); });
	U.Wrap(FString::Printf(TEXT("In the same house the address is enough. Over the internet the host has to open UDP port %d in the router, or everybody uses a shared VPN."), BellyNet::Port), R, ETipFont::Text, 19.f, Dim);
}

void SBellyRoot::Board(FTipCanvas& U, const FTipRect& R0)
{
	const ABellyState* G = Boss()->GetWorld()->GetGameState<ABellyState>();
	if (!G) return;
	TArray<const ABellyPlayer*> All;
	for (const APlayerState* Q : G->PlayerArray) if (const ABellyPlayer* P = Cast<ABellyPlayer>(Q)) All.Add(P);
	const bool bLobby = G->Phase == EBellyPhase::Lobby;
	All.Sort([bLobby](const ABellyPlayer& A, const ABellyPlayer& B)
	{
		if (bLobby) return A.Points != B.Points ? A.Points > B.Points : A.GetPlayerId() < B.GetPlayerId();
		if ((A.Result >= 0.f) != (B.Result >= 0.f)) return A.Result >= 0.f;
		return A.Result >= 0.f ? A.Result < B.Result : A.Move.Way > B.Move.Way;
	});
	FTipRect R = R0;
	for (int32 i = 0; i < All.Num() && i < 8; ++i)
	{
		const ABellyPlayer& P = *All[i];
		const FTipRect C = R.Top(50.f, 8.f);
		const bool bMe = &P == Boss()->Boss->Mine();
		U.Box(C, bMe ? Hex(0x1B4766) : Hex(0x0C2030), 12.f, bMe ? Orange : Fade(Ice, 0.14f), bMe ? 2.f : 1.2f);
		U.Text(FString::FromInt(i + 1), C.X + 26.f, C.Cy(), ETipFont::NumBold, 24.f, i ? Dim : Gold, 1);
		U.Disc(FVector2f(C.X + 62.f, C.Cy()), 12.f, Hex(tip::COLORS[(size_t)(P.Colour & 7)]), Fade(White, 0.5f), 1.5f);
		U.Text(P.Nick, C.X + 88.f, C.Cy(), ETipFont::TextBold, 23.f, White);
		if (!bLobby)
		{
			U.Text(P.Result >= 0.f ? BellyWords::Time(P.Result) : G->Phase == EBellyPhase::Race ? FString(TEXT("still falling")) : FString(TEXT("never arrived")), C.X + C.W * 0.62f, C.Cy(), ETipFont::Num, 22.f, P.Result >= 0.f ? Ice : Dim, 1);
			if (P.Gain > 0) U.Text(FString::Printf(TEXT("+%d"), P.Gain), C.R() - 110.f, C.Cy(), ETipFont::NumBold, 23.f, Good, 2);
		}
		U.Text(FString::Printf(TEXT("%d pt"), P.Points), C.R() - 20.f, C.Cy(), ETipFont::Num, 22.f, Gold, 2);
	}
}

void SBellyRoot::Lobby(FTipCanvas& U)
{
	ABellyStage* S = Boss();
	const ABellyState* G = S->GetWorld()->GetGameState<ABellyState>();
	FTipRect R = FTipRect::Mid(U.Size.X * 0.5f, U.Size.Y * 0.5f, 1180.f, 860.f);
	Sheet(U, R);
	R = R.In(44.f, 34.f);
	FTipRect Head = R.Top(58.f, 14.f);
	U.Text(TEXT("The starting ice"), Head.X, Head.Cy(), ETipFont::NumBold, 42.f, White);
	if (U.Button(TipId(TEXT("leave")), Head.Right(160.f), TEXT("Leave"), ETipButton::Danger, true, TEXT("exit"))) Todo.Add([S] { S->Boss->Leave(); });
	if (U.Button(TipId(TEXT("lhats")), FTipRect(Head.R() - 160.f, Head.Y, 145.f, Head.H), TEXT("Hats"), ETipButton::Quiet, true, TEXT("crown"))) Todo.Add([S] { S->Turn(EBellyPage::Hats); });
	if (!G) { U.Text(TEXT("Knocking on the ice ..."), R.Cx(), R.Cy(), ETipFont::Text, 26.f, Soft, 1); return; }
	const bool bHost = S->Boss->Hosting();
	static FString Mine;
	if (Mine.IsEmpty()) Mine = BellyNet::Address();
	const bool bSteam = bHost && BellySteam::Wired();
	U.Text(bSteam ? FString(BellySteam::Shown() ? TEXT("Your Steam friends can see this race now and join.") : TEXT("Telling Steam about the race ...")) : bHost ? FString::Printf(TEXT("Friends join with the address  %s"), *Mine) : FString(TEXT("The host picks the level and starts. Be nice to the host.")), R.X, R.Y + 10.f, ETipFont::TextMid, 22.f, bHost ? Gold : Soft);
	R.Top(42.f);
	FTipRect Pick = R.Right(500.f, 28.f);
	if (bSteam)
	{
		FTipRect Ask = R.Bottom(196.f, 12.f);
		U.Label(TEXT("Friends who have the game open"), Ask.X, Ask.Y + 6.f, 15.f, Dim);
		Ask.Top(26.f);
		const TArray<BellySteam::FFriend> Pals = BellySteam::Friends().FilterByPredicate([](const BellySteam::FFriend& F) { return !F.bHere; });
		if (Pals.IsEmpty()) U.Wrap(TEXT("Nobody at the moment. They have to start Bellyache first; then they find your race under \"Race against friends\"."), Ask, ETipFont::Text, 20.f, Soft);
		static TMap<uint64, double> Told;
		for (int32 i = 0; i < Pals.Num() && i < 3; ++i)
		{
			FTipRect C = Ask.Top(50.f, 6.f);
			const double* When = Told.Find(Pals[i].Id);
			const bool bTold = When && FPlatformTime::Seconds() - *When < 10.0;
			U.Box(C, Hex(0x0C2030), 12.f, Fade(Ice, 0.14f), 1.2f);
			if (U.Button(TipId(TEXT("sask"), i), C.Right(150.f, 12.f), bTold ? TEXT("Invited") : TEXT("Invite"), ETipButton::Quiet, BellySteam::Shown() && !bTold, nullptr, 20.f)) { Told.Add(Pals[i].Id, FPlatformTime::Seconds()); Todo.Add([Id = Pals[i].Id] { BellySteam::Invite(Id); }); }
			U.Fit(Pals[i].Name, C.X + 20.f, C.Cy(), C.W - 28.f, ETipFont::TextBold, 22.f, White);
		}
	}
	Board(U, R);
	const FBellyLevel& L = BellyLevels::Get(G->Level);
	for (int32 i = 1; i <= BellyLevels::Count; ++i)
	{
		const FTipRect C(Pick.X + ((i - 1) % 5) * 100.f, Pick.Y + ((i - 1) / 5) * 92.f, 90.f, 82.f);
		const bool bMe = G->Level == i;
		if (U.Button(TipId(TEXT("nlevel"), i), C, FString::FromInt(i), bMe ? ETipButton::Main : ETipButton::Quiet, bHost, nullptr, 30.f)) Todo.Add([S, i] { if (ABellyGameMode* M = S->GetWorld()->GetAuthGameMode<ABellyGameMode>()) M->Pick(i); });
	}
	FTipRect D(Pick.X, Pick.Y + 204.f, Pick.W, 260.f);
	U.Fit(L.Name, D.X, D.Y + 16.f, D.W, ETipFont::NumBold, 34.f, White);
	U.Wrap(L.Motto, FTipRect(D.X, D.Y + 48.f, D.W, 120.f), ETipFont::Text, 21.f, Soft);
	if (bHost) { if (U.Button(TipId(TEXT("nstart")), Pick.Bottom(84.f), TEXT("START THE RACE"), ETipButton::Main, true, TEXT("flag"), 30.f)) Todo.Add([S] { if (ABellyGameMode* M = S->GetWorld()->GetAuthGameMode<ABellyGameMode>()) M->StartRace(); }); }
	else U.Text(TEXT("Waiting for the host"), Pick.Cx(), Pick.B() - 40.f, ETipFont::Num, 24.f, Fade(Soft, 0.6f + 0.4f * FMath::Sin(Clock * 3.f)), 1);
}

void SBellyRoot::Pause(FTipCanvas& U)
{
	ABellyStage* S = Boss();
	const bool bNet = S->Boss->Online();
	const float X = U.Size.X * 0.5f - 215.f;
	float Y = 330.f;
	U.Text(bNet ? TEXT("The others are still sliding") : TEXT("Breathe"), U.Size.X * 0.5f, 215.f, ETipFont::NumBold, 64.f, White, 1);
	U.Text(FString::Printf(TEXT("%s   ·   %s on this run"), *S->L->Name, *DeathsOf(S->S.Deaths)), U.Size.X * 0.5f, 276.f, ETipFont::TextMid, 23.f, Frost, 1, 0.f, 2.f);
	const auto Row = [&] { const FTipRect R(X, Y, 430.f, 66.f); Y += 80.f; return R; };
	if (Entry(U, TEXT("p_on"), Row(), TEXT("Back to the pain"), TEXT("play"), true)) Todo.Add([S] { S->Turn(EBellyPage::Play); });
	if (!bNet && Entry(U, TEXT("p_again"), Row(), TEXT("Start over"), TEXT("refresh"))) Todo.Add([S] { S->Restart(); });
	if (S->CanSkip() && Entry(U, TEXT("p_skip"), Row(), TEXT("Let Gary carry me"), TEXT("heart"))) Todo.Add([S] { S->Turn(EBellyPage::Play); S->Skip(); });
	if (Entry(U, TEXT("p_help"), Row(), TEXT("How to belly"), TEXT("help"))) Todo.Add([S] { S->Turn(EBellyPage::Help); });
	if (Entry(U, TEXT("p_set"), Row(), TEXT("Settings"), TEXT("gear"))) Todo.Add([S] { S->Turn(EBellyPage::Settings); });
	if (Entry(U, TEXT("p_out"), Row(), bNet ? TEXT("Leave the race") : TEXT("Give up"), TEXT("exit")))
		Todo.Add([S, bNet] { UBellySave::Get()->Store(); if (bNet) S->Boss->Leave(); else { S->bMarathon = false; S->Open(S->L->Number, EBellyMode::Show); S->Turn(EBellyPage::Levels); } });
	U.Text(TEXT("The clock has stopped. Your blood pressure has not."), U.Size.X * 0.5f, Y + 30.f, ETipFont::TextMid, 21.f, Frost, 1, 0.f, 2.f);
}

void SBellyRoot::Result(FTipCanvas& U)
{
	ABellyStage* S = Boss();
	const bool bNet = S->Boss->Online();
	FTipRect R = FTipRect::Mid(U.Size.X * 0.5f, U.Size.Y * 0.5f, 1120.f, 850.f);
	U.Push(R.C(), FTipCanvas::Back(FMath::Clamp(S->PageT / 0.35f, 0.f, 1.f), 0.8f) * 0.08f + 0.92f);
	Sheet(U, R);
	R = R.In(48.f, 36.f);
	if (bNet)
	{
		const ABellyState* G = S->GetWorld()->GetGameState<ABellyState>();
		U.Text(TEXT("Who fell least"), R.X, R.Y + 24.f, ETipFont::NumBold, 46.f, White);
		R.Top(76.f);
		FTipRect Foot = R.Bottom(76.f, 16.f);
		Board(U, R);
		if (S->Boss->Hosting() && G)
		{
			ABellyGameMode* M = S->GetWorld()->GetAuthGameMode<ABellyGameMode>();
			const int32 Next = G->Level % BellyLevels::Count + 1;
			if (U.Button(TipId(TEXT("rnext")), Foot.Col(0, 3, 14.f), FString::Printf(TEXT("Race level %d"), Next), ETipButton::Main, true, TEXT("flag"), 24.f)) Todo.Add([M, Next] { M->Pick(Next); M->StartRace(); });
			if (U.Button(TipId(TEXT("ragain")), Foot.Col(1, 3, 14.f), TEXT("Same again"), ETipButton::Quiet, true, TEXT("refresh"), 24.f)) Todo.Add([M] { M->StartRace(); });
			if (U.Button(TipId(TEXT("rlobby")), Foot.Col(2, 3, 14.f), TEXT("Starting ice"), ETipButton::Quiet, true, TEXT("users"), 24.f)) Todo.Add([M] { M->ToLobby(); });
		}
		else U.Text(TEXT("Waiting for the host"), Foot.Cx(), Foot.Cy(), ETipFont::Num, 24.f, Soft, 1);
		U.Pop();
		return;
	}
	const UBellySave* Save = UBellySave::Get();
	const bool bAll = S->bMarathon && S->L->Number == BellyLevels::Count;
	FTipRect Foot = R.Bottom(78.f, 18.f);
	FTipRect Left = R.Left(R.W * 0.48f, 40.f);
	// ---- the medal comes down like a penguin
	const float In = FMath::Clamp((S->PageT - 0.25f) / 0.45f, 0.f, 1.f);
	const FLinearColor MC = MedalInk[S->WonMedal];
	if (S->WonMedal < 4) U.Rays(FVector2f(Left.Cx(), Left.Y + 130.f), 210.f, Fade(MC, 0.22f * In));
	U.Push(FVector2f(Left.Cx(), Left.Y + 130.f), FTipCanvas::Back(In, 2.2f), (1.f - In) * 40.f, FVector2f::ZeroVector, In);
	U.Glyph(S->WonMedal < 4 ? TEXT("medal") : TEXT("smile"), Left.Cx(), Left.Y + 130.f, 190.f, MC);
	U.Pop();
	U.Text(S->bHelped ? TEXT("Carried by Gary") : BellyWords::Medal(S->WonMedal), Left.Cx(), Left.Y + 262.f, ETipFont::NumBold, 34.f, MC, 1);
	U.Text(BellyWords::Time(bAll ? S->MarathonTime : S->WonTime), Left.Cx(), Left.Y + 334.f, ETipFont::NumBold, 76.f, White, 1);
	const FString Gap = bAll ? FString::Printf(TEXT("all ten levels, %d deaths"), S->MarathonDeaths) : S->WonBefore <= 0.f ? FString(TEXT("your first time here")) : S->bRecord ? FString::Printf(TEXT("new record, %s"), *BellyWords::Time(S->WonTime - S->WonBefore, true)) : FString::Printf(TEXT("%s to your best"), *BellyWords::Time(S->WonTime - S->WonBefore, true));
	U.Text(Gap, Left.Cx(), Left.Y + 392.f, ETipFont::TextMid, 23.f, S->bRecord ? Good : Soft, 1);
	U.Wrap(S->WonLine, FTipRect(Left.X, Left.Y + 430.f, Left.W, 120.f), ETipFont::LetterItalic, 26.f, Frost, 1);
	if (S->WonMedal > 0 && !S->bHelped)
	{
		const int32 To = S->WonMedal - 1;
		U.Text(FString::Printf(TEXT("%s: %s"), BellyWords::Medal(To), *BellyWords::Time(BellyRivals::Medals(S->L->Number)[To])), Left.Cx(), Left.B() - 26.f, ETipFont::Num, 22.f, Fade(MedalInk[To], 0.9f), 1);
	}
	// ---- the table
	U.Label(S->L->Name, R.X, R.Y + 10.f, 17.f, Dim);
	R.Top(34.f);
	struct FRow { FString Name; float Time; int32 Colour; bool bMe; };
	TArray<FRow> Rows;
	for (int32 i = 0; i < BellyRivals::Count; ++i) if (const FBellyGhost* G = BellyRivals::Run(S->L->Number, i)) Rows.Add({ BellyRivals::Who(i).Name, G->Time, BellyRivals::Who(i).Colour, false });
	Rows.Add({ UTipSettings::Get()->NiceName(), S->WonTime, UTipSettings::Get()->Colour, true });
	Rows.Sort([](const FRow& A, const FRow& B) { return A.Time < B.Time; });
	for (int32 i = 0; i < Rows.Num(); ++i)
	{
		const FTipRect C = R.Top(54.f, 8.f);
		const float K = FTipCanvas::Stagger(S->PageT - 0.4f, Rows.Num() - i, 0.12f);
		U.Push(C.C(), 1.f, 0.f, FVector2f((1.f - K) * 60.f, 0.f), K);
		U.Box(C, Rows[i].bMe ? Hex(0x1B4766) : Hex(0x0C2030), 12.f, Rows[i].bMe ? Orange : Fade(Ice, 0.14f), Rows[i].bMe ? 2.2f : 1.2f);
		U.Text(FString::FromInt(i + 1), C.X + 26.f, C.Cy(), ETipFont::NumBold, 25.f, i ? Dim : Gold, 1);
		U.Disc(FVector2f(C.X + 62.f, C.Cy()), 11.f, Hex(tip::COLORS[(size_t)(Rows[i].Colour & 7)]), Fade(White, 0.5f), 1.5f);
		U.Text(Rows[i].Name, C.X + 86.f, C.Cy(), ETipFont::TextBold, 23.f, White);
		U.Text(BellyWords::Time(Rows[i].Time), C.R() - 20.f, C.Cy(), ETipFont::Num, 24.f, Rows[i].bMe ? White : Soft, 2);
		U.Pop();
	}
	R.Top(14.f);
	R.Top(U.Wrap(S->WonRival, R, ETipFont::Text, 21.f, Soft) + 18.f);
	const FTipRect Stat = R.Top(56.f, 12.f);
	U.Glyph(TEXT("ripple"), Stat.X + 18.f, Stat.Cy(), 32.f, Ice);
	U.Text(DeathsOf(S->S.Deaths), Stat.X + 46.f, Stat.Cy(), ETipFont::Num, 24.f, White);
	for (int32 f = 0; f < 3; ++f) U.Glyph(TEXT("fish"), Stat.X + 250.f + f * 48.f, Stat.Cy(), 38.f, (S->S.FishGot >> f) & 1 ? Gold : Fade(Dim, 0.45f));
	if (S->NewHats.Num()) { U.Glyph(TEXT("crown"), R.X + 18.f, R.Y + 24.f, 34.f, Gold); U.Fit(FString::Printf(TEXT("New in the wardrobe: %s"), S->NewHats[0]), R.X + 46.f, R.Y + 24.f, R.W - 50.f, ETipFont::TextBold, 23.f, Gold); }
	const int32 Next = S->L->Number + 1;
	const bool bNext = Next <= BellyLevels::Count && const_cast<UBellySave*>(Save)->Open(Next);
	if (S->PageT < 0.3f) { U.Pop(); return; }
	if (U.Button(TipId(TEXT("again")), Foot.Col(0, 3, 14.f), TEXT("Again"), bNext ? ETipButton::Quiet : ETipButton::Main, true, TEXT("refresh"), 25.f)) Todo.Add([S] { S->Restart(); });
	if (U.Button(TipId(TEXT("next")), Foot.Col(1, 3, 14.f), bNext ? TEXT("Next level") : TEXT("That was all"), ETipButton::Main, bNext, TEXT("arrow_right"), 25.f)) Todo.Add([this, S, Next] { Chosen = Next; S->bMarathon = false; S->Open(Next, EBellyMode::Ready); S->Turn(EBellyPage::Play); });
	if (U.Button(TipId(TEXT("tolevels")), Foot.Col(2, 3, 14.f), TEXT("Levels"), ETipButton::Quiet, true, TEXT("mountain"), 25.f)) Todo.Add([this, S] { Chosen = S->L->Number; S->bMarathon = false; S->Open(S->L->Number, EBellyMode::Show); S->Turn(EBellyPage::Levels); });
	U.Pop();
}

void SBellyRoot::Help(FTipCanvas& U)
{
	FTipRect R = FTipRect::Mid(U.Size.X * 0.5f, U.Size.Y * 0.5f, 1040.f, 860.f);
	Sheet(U, R);
	R = R.In(48.f, 36.f);
	FTipRect Head = R.Top(58.f, 24.f);
	U.Text(TEXT("How to belly"), Head.X, Head.Cy(), ETipFont::NumBold, 42.f, White);
	if (U.Button(TipId(TEXT("back")), Head.Right(150.f), TEXT("Back"), ETipButton::Quiet, true, TEXT("arrow_left"))) Todo.Add([this] { Back(); });
	const auto Row = [&](std::initializer_list<const TCHAR*> Keys, const TCHAR* What)
	{
		const FTipRect L = R.Top(62.f, 8.f);
		float X = L.X;
		for (const TCHAR* K : Keys) { const float W = U.KeyWidth(K, 22.f); U.Key(K, X + W * 0.5f, L.Cy(), 22.f); X += W + 10.f; }
		U.Wrap(What, FTipRect(L.X + 330.f, L.Y + 4.f, L.W - 330.f, L.H), ETipFont::Text, 21.f, Frost, 0, 1.25f);
	};
	Row({ TEXT("W"), TEXT("A"), TEXT("S"), TEXT("D") }, TEXT("Lean. Ice does the rest, mostly against you. S brakes, a little."));
	Row({ TEXT("Space") }, TEXT("Hop. Hold it to go higher."));
	Row({ TEXT("Shift") }, TEXT("On the ground: a kick forward. In the air: slam down, belly first, and bounce back up. The deeper the fall, the higher the bounce."));
	Row({ TEXT("Shift"), TEXT("Space") }, TEXT("Space just before the belly hits the ice: a perfect bounce, higher than all the others. Practise this one."));
	Row({ TEXT("Mouse") }, TEXT("Look around. The camera finds its way back by itself."));
	Row({ TEXT("R") }, TEXT("Back to the last checkpoint. Counts as a death. We count everything."));
	Row({ TEXT("Backspace") }, TEXT("The whole level again."));
	Row({ TEXT("Q") }, TEXT("Complain."));
	R.Top(10.f);
	R.Top(U.Wrap(TEXT("The orange ring shows where you will land. Three fish are hidden in every level. Medals and fish are worth points, points are worth hats, and hats are worth everything."), R, ETipFont::Text, 21.f, Soft) + 14.f);
	U.Wrap(TEXT("Gamepad: left stick, A to hop, X to kick and slam, Y for the checkpoint, B to complain."), R, ETipFont::Text, 20.f, Dim);
}

// ------------------------------------------------------------------------------------------------ while it slides

void SBellyRoot::Tags(FTipCanvas& U)
{
	const ABellyStage* S = Boss();
	for (const FBellyBody& B : S->Others)
	{
		if (!B.bShown) continue;
		FVector2f At;
		float Far;
		if (!S->Project(B.At + FVector(0, 0, 95), At, Far) || Far < 2.f || Far > 160.f) continue;
		const FVector2f P((At.X * 0.5f + 0.5f) * U.Size.X, (At.Y * 0.5f + 0.5f) * U.Size.Y);
		const FLinearColor C = Hex(tip::CHAT_COLORS[(size_t)(FMath::Max(0, B.Colour) & 7)], FMath::Clamp((Far - 2.f) / 3.f, 0.f, 0.9f));
		U.Text(B.Name, P.X, P.Y - 14.f, ETipFont::TextBold, 20.f, C, 1, 0.f, 2.f);
	}
}

void SBellyRoot::Hud(FTipCanvas& U)
{
	ABellyStage* S = Boss();
	const FBellyLevel& L = *S->L;
	const FBellyState& Q = S->S;
	const float Cx = U.Size.X * 0.5f, H = U.Size.Y, A = S->Page == EBellyPage::Play ? 1.f : 0.25f;
	U.Veil(A);
	// ---- the clock, and what it is still good for
	const float Run = S->Mode == EBellyMode::Ready ? 0.f : S->Mode == EBellyMode::Done ? S->WonTime : (float)Q.Run;
	U.Text(BellyWords::Time(Run), Cx, 52.f, ETipFont::NumBold, 58.f, White, 1, 0.f, 3.f);
	const float* M = BellyRivals::Medals(L.Number);
	int32 Can = 4;
	if (!S->bHelped) for (int32 i = 3; i >= 0; --i) if (Run <= M[i]) Can = i;
	U.Glyph(TEXT("medal"), Cx - 62.f, 104.f, 30.f, MedalInk[Can], 0.f, 0.f, Hex(0x04101A, 0.8f), 2.f);
	U.Text(Can < 4 ? FString::Printf(TEXT("until %s"), *BellyWords::Time(M[Can])) : FString(TEXT("for the biscuit")), Cx - 40.f, 104.f, ETipFont::Num, 22.f, MedalInk[Can], 0, 0.f, 2.f);
	if (S->bMarathon) U.Text(FString::Printf(TEXT("%d of 10   %s"), L.Number, *BellyWords::Time(S->MarathonTime + (S->Mode == EBellyMode::Done ? 0.f : Run))), Cx, 140.f, ETipFont::Num, 21.f, Gold, 1, 0.f, 2.f);
	// ---- how far, and who is ahead
	const float W = FMath::Min(760.f, U.Size.X * 0.42f), X0 = Cx - W * 0.5f, Y = H - 44.f, Len = (float)FMath::Max(1.0, L.Length());
	U.Box(FTipRect(X0, Y - 4.f, W, 8.f), Hex(0x04101A, 0.65f), 4.f);
	U.Box(FTipRect(X0, Y - 4.f, W * FMath::Clamp((float)Q.Best / Len, 0.f, 1.f), 8.f), Fade(Ice, 0.9f), 4.f);
	for (const FBellyZone& Z : L.Zones) if (Z.Kind == EBellyZone::Checkpoint)
	{
		int32 Near = 0;
		double Best = 1e18;
		for (int32 i = 0; i < L.Way.Num(); i += 2) if (const double D = FVector::DistSquared(L.Way[i], Z.At); D < Best) { Best = D; Near = i; }
		U.Disc(FVector2f(X0 + W * (float)L.WayAt[Near] / Len, Y), 6.f, Q.Check >= Z.Index ? Good : Shelf, Fade(White, 0.7f), 1.5f);
	}
	U.Glyph(TEXT("flag"), X0 + W + 20.f, Y - 4.f, 28.f, Gold, 0.f, 0.f, Hex(0x04101A, 0.8f), 2.f);
	for (const FBellyBody& B : S->Others) U.Glyph(TEXT("penguin"), X0 + W * FMath::Clamp((float)B.Way / Len, 0.f, 1.f), Y - 22.f, 24.f, Hex(tip::CHAT_COLORS[(size_t)(FMath::Max(0, B.Colour) & 7)], 0.85f));
	U.Glyph(TEXT("penguin"), X0 + W * FMath::Clamp((float)Q.Way / Len, 0.f, 1.f), Y - 24.f, 34.f, White, 0.f, 0.f, Orange, 3.f);
	// ---- left below: speed and the kick
	const float V = (float)S->SpeedNow() * 3.6f, Lx = 96.f, Ly = H - 96.f;
	U.Disc(FVector2f(Lx, Ly), 62.f, Hex(0x04101A, 0.55f));
	U.Arc(FVector2f(Lx, Ly), 56.f, -130.f, -130.f + 260.f * FMath::Clamp(V / 130.f, 0.f, 1.f), Mix(Ice, Orange, FMath::Clamp(V / 90.f, 0.f, 1.f)), 7.f);
	U.Text(Net1(V), Lx, Ly - 4.f, ETipFont::NumBold, 38.f, White, 1);
	U.Text(TEXT("km/h"), Lx, Ly + 28.f, ETipFont::Text, 15.f, Soft, 1);
	const float Kick = 1.f - FMath::Clamp(Q.KickWait / (float)BellySim::KickEvery, 0.f, 1.f);
	U.Text(TEXT("KICK"), Lx + 84.f, Ly + 30.f, ETipFont::NumBold, 20.f, Kick >= 1.f ? Orange : Soft, 0, 0.f, 2.f);
	U.Bar(FTipRect(Lx + 84.f, Ly + 48.f, 110.f, 7.f), Kick, Kick >= 1.f ? Orange : Dim, Hex(0x04101A, 0.6f));
	// ---- right above: what it has cost
	const float Rx = U.Size.X - 40.f;
	U.Text(FString::FromInt(Q.Deaths), Rx, 50.f, ETipFont::NumBold, 44.f, White, 2, 0.f, 3.f);
	U.Glyph(TEXT("ripple"), Rx - 34.f - U.Width(FString::FromInt(Q.Deaths), ETipFont::NumBold, 44.f), 50.f, 38.f, Ice, 0.f, 0.f, Hex(0x04101A, 0.8f), 2.f);
	for (int32 f = 0; f < 3; ++f) U.Glyph(TEXT("fish"), Rx - 18.f - f * 40.f, 102.f, 32.f, (Q.FishGot >> f) & 1 ? Gold : Hex(0x9DB7C9, 0.45f), 0.f, 0.f, Hex(0x04101A, 0.8f), 2.f);
	U.Text(TEXT("RAGE"), Rx, 142.f, ETipFont::NumBold, 20.f, Mix(White, Bad, S->Rage), 2, 0.f, 2.f);
	U.Bar(FTipRect(Rx - 190.f, 138.f, 130.f, 8.f), S->Rage, Mix(Gold, Bad, S->Rage), Hex(0x04101A, 0.6f));
	// ---- left above
	U.Text(FString::Printf(TEXT("%d  %s"), L.Number, *L.Name), 40.f, 48.f, ETipFont::TextBold, 26.f, White, 0, 0.f, 2.5f);
	if (S->Boss->Online())
	{
		const ABellyState* G = S->GetWorld()->GetGameState<ABellyState>();
		if (G && G->EndAt > 0.0 && G->Phase == EBellyPhase::Race) U.Text(FString::Printf(TEXT("race ends in %d"), FMath::Max(0, FMath::CeilToInt32(G->EndAt - G->GetServerWorldTimeSeconds()))), 40.f, 88.f, ETipFont::Num, 24.f, Orange, 0, 0.f, 2.f);
	}
	else if (S->Mode == EBellyMode::Run && Q.Run < 14.0) { U.Box(FTipRect(28.f, 72.f, 372.f, 34.f), Hex(0x04101A, 0.55f), 10.f); U.Rich(TEXT("[R] checkpoint   [Backspace] start over"), 40.f, 89.f, ETipFont::TextMid, 18.f, White); }
	// ---- the gap at a checkpoint
	if (S->CheckT < 2.6f)
	{
		const float K = FMath::Min(FMath::Clamp(S->CheckT / 0.16f, 0.f, 1.f), FMath::Clamp((2.6f - S->CheckT) / 0.4f, 0.f, 1.f));
		U.Veil(K);
		U.Text(BellyWords::Time(S->CheckAt), Cx, 202.f, ETipFont::NumBold, 36.f, White, 1, 0.f, 2.5f);
		if (S->bCheckGap) U.Text(BellyWords::Time(S->CheckGap, true), Cx, 244.f, ETipFont::NumBold, 30.f, S->CheckGap <= 0.f ? Good : Bad, 1, 0.f, 2.5f);
		U.Pop();
	}
	// ---- large and short
	if (S->PopT < 1.3f)
	{
		const float In = FTipCanvas::Back(FMath::Clamp(S->PopT / 0.18f, 0.f, 1.f), 2.f), Out = FMath::Clamp((1.3f - S->PopT) / 0.35f, 0.f, 1.f);
		U.Push(FVector2f(Cx, H * 0.30f), 0.4f + 0.6f * In, -4.f, FVector2f::ZeroVector, Out);
		U.Fit(S->Pop, Cx, H * 0.30f, U.Size.X * 0.8f, ETipFont::NumBold, 82.f, S->PopC, 1);
		U.Pop();
	}
	if (S->Mode == EBellyMode::Ready && S->Cover < 0.4f)
	{




		const float Left = S->CountLeft();
		const int32 n = FMath::Clamp(FMath::CeilToInt32(Left / 0.8f), 1, 9);
		const float In = 1.f - FMath::Frac(FMath::Max(0.f, Left) / 0.8f);
		U.Push(FVector2f(Cx, H * 0.36f), 1.5f - 0.5f * FMath::Min(1.f, In * 4.f), 0.f, FVector2f::ZeroVector, 1.f);
		U.Text(FString::FromInt(n), Cx, H * 0.36f, ETipFont::NumBold, 170.f, White, 1, 0.f, 5.f);
		U.Pop();
	}
	if (S->Mode == EBellyMode::Done && S->Boss->Online()) U.Text(TEXT("Home. Now watch the others suffer."), Cx, H * 0.42f, ETipFont::TextBold, 30.f, Frost, 1, 0.f, 2.5f);
	U.Pop();
}

void SBellyRoot::Speech(FTipCanvas& U)
{
	const ABellyStage* S = Boss();
	if (!S->Lines.Num()) return;
	const ABellyStage::FLine& L = S->Lines[0];
	const float K = FMath::Min(FMath::Clamp(L.T / 0.18f, 0.f, 1.f), FMath::Clamp((L.Long - L.T) / 0.3f, 0.f, 1.f)), W = FMath::Min(900.f, U.Size.X * 0.6f), Px = 27.f;
	const FTipRect Room(U.Size.X * 0.5f - W * 0.5f, 0.f, W, 200.f);
	const float Hh = U.Wrap(L.Text, Room, ETipFont::TextMid, Px, White, 1, 1.32f, false);
	const float Wide = FMath::Min(W, U.Width(L.Text, ETipFont::TextMid, Px) + 8.f);
	const FTipRect R(U.Size.X * 0.5f - Wide * 0.5f - 30.f, U.Size.Y - 118.f - Hh, Wide + 60.f, Hh + 26.f);
	U.Push(R.C(), 0.94f + 0.06f * K, 0.f, FVector2f(0.f, (1.f - K) * 16.f), K);
	U.Box(R, Hex(0x07131F, 0.80f), 18.f, Fade(L.bLoud ? Orange : Ice, 0.5f), 1.6f);
	U.Wrap(L.Text, FTipRect(Room.X, R.Y + 13.f, W, Hh), ETipFont::TextMid, Px, White, 1, 1.32f);
	U.Pop();
}
