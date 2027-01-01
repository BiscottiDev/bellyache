#include "Belly/BellyUi.h"

#include "Audio/TipMusic.h"
#include "Belly/BellyGame.h"
#include "Belly/BellyLevels.h"
#include "Belly/BellyPad.h"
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
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Test/TipScript.h"
#include "View/TipAssets.h"

using namespace TipInk;

namespace
{
	const FLinearColor MedalInk[5] = { Hex(0xBFF3FF), Hex(0xFFD06A), Hex(0xC9D6E0), Hex(0xD98B4F), Hex(0x5F7F95) };

	const FLinearColor Shade = Hex(0x04101A, 0.62f), Rim = Hex(0x04101A, 0.85f);

	FString DeathsOf(int32 N) { return FString::Printf(TEXT("%d %s"), N, N == 1 ? TEXT("death") : TEXT("deaths")); }
	/** Capitals, with everything on top of them */
	FString Caps(FString S) { for (TCHAR& C : S) C = C >= 0xE0 && C <= 0xFE && C != 0xF7 ? (TCHAR)(C - 0x20) : FChar::ToUpper(C); return S; }
	FString Net1(float V) { return FString::Printf(TEXT("%.0f"), V); }
	FString Km(double Metres) { return FString::Printf(TEXT("%.1f km"), Metres * 0.001); }
	FString LapsOf(const FBellyLevel& L) { return L.Laps == 1 ? FString::Printf(TEXT("one lap of %s"), *Km(L.Lap)) : FString::Printf(TEXT("%d laps of %s"), L.Laps, *Km(L.Lap)); }
	/** Where on earth, or not on it */
	FString WhereOf(EBellyWorld W)
	{
		switch (W)
		{
		case EBellyWorld::Cave: return TEXT("Inside an iceberg");
		case EBellyWorld::Fire: return TEXT("Inside a volcano");
		case EBellyWorld::Deep: return TEXT("At the bottom of the sea");
		case EBellyWorld::Moon: return TEXT("On the Moon");
		case EBellyWorld::Sky: return TEXT("Above the clouds, without walls");
		default: return TEXT("Somewhere cold");
		}
	}
	const TCHAR* SignOf(EBellyWorld W)
	{
		switch (W)
		{
		case EBellyWorld::Cave: return TEXT("iceberg");
		case EBellyWorld::Fire: return TEXT("flame");
		case EBellyWorld::Deep: return TEXT("whale");
		case EBellyWorld::Moon: return TEXT("moon");
		case EBellyWorld::Sky: return TEXT("aurora");
		default: return TEXT("snowflake");
		}
	}
	FLinearColor GlowOf(EBellyWorld W)
	{
		switch (W)
		{
		case EBellyWorld::Cave: return Hex(0x28B4F0);
		case EBellyWorld::Fire: return Hex(0xFF5A14);
		case EBellyWorld::Deep: return Hex(0x12B8A8);
		case EBellyWorld::Moon: return Hex(0x9AA8C0);
		case EBellyWorld::Sky: return Hex(0x3CF08C);
		default: return Ice;
		}
	}
	/** What a row of good landings looks like */
	FLinearColor ChainInk(int32 N) { return N < 4 ? Ice : N < 10 ? Mix(Ice, Gold, (N - 3) / 7.f) : N < 18 ? Mix(Gold, Orange, (N - 10) / 8.f) : Violet; }
	const TCHAR* const RivalSay[4] = { TEXT("Sunday trip"), TEXT("Race day"), TEXT("Blood feud"), TEXT("Just me and the clock") };
	const TCHAR* const RivalMore[4] = { TEXT("Seven penguins who have brought sandwiches"), TEXT("Seven penguins who have brought beans"), TEXT("Seven penguins who have brought lawyers"), TEXT("Nobody but you, earlier") };
}

void FBellyMap::Make(const FBellyLevel& L)
{
	FBox Box(ForceInit);
	for (const FBellyRibbon::FPoint& P : L.Ribbons[0].Points) Box += P.P;
	Mid = FVector2D(Box.GetCenter().X, Box.GetCenter().Y);
	Far = FMath::Max(Box.GetExtent().X, Box.GetExtent().Y);
	Range = Box.GetSize().Z;
	Rise = 0.0;
	for (const FBellyRibbon& B : L.Ribbons)
	{
		TArray<FVector2f>& To = Lines.AddDefaulted_GetRef();
		const int32 N = B.Points.Num(), Step = B.bLoop ? FMath::Max(1, N / 420) : 4;
		for (int32 i = 0; i < N; i += Step)
		{
			To.Add(At(B.Points[i].P));
			if (!B.bLoop) continue;
			Up.Add((float)((B.Points[i].P.Z - Box.Min.Z) / FMath::Max(1.0, Range)));
			Rise += FMath::Max(0.0, B.Points[FMath::Min(i + Step, N - 1)].P.Z - B.Points[i].P.Z);
		}
		if (B.bLoop && To.Num()) { const FVector2f First = To[0]; const float High = Up[0]; To.Add(First); Up.Add(High); }
		else if (N) To.Add(At(B.Points.Last().P));
	}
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
	if (!C || !Touch.bActive) return;
	const auto Hit = [&](const FKey& K) { return C->WasInputKeyJustPressed(K); };
	if (Typing()) { if (Hit(EKeys::Gamepad_FaceButton_Right) || Hit(EKeys::Gamepad_FaceButton_Bottom)) StopTyping(); return; }
	// a pad that is there from the beginning, or comes in, may be used at once: what it would press is marked
	const int32 Pads = BellyPad::Count();
	if (Pads > PadsWere) Touch.bPad = true;
	PadsWere = Pads;
	const auto Any = [&](std::initializer_list<FKey> All) { for (const FKey& K : All) if (C->IsInputKeyDown(K) || Hit(K)) return 1.f; return 0.f; };
	FVector2f Way(Any({ EKeys::Gamepad_DPad_Right, EKeys::Gamepad_LeftStick_Right, EKeys::Right }) - Any({ EKeys::Gamepad_DPad_Left, EKeys::Gamepad_LeftStick_Left, EKeys::Left }), Any({ EKeys::Gamepad_DPad_Down, EKeys::Gamepad_LeftStick_Down, EKeys::Down }) - Any({ EKeys::Gamepad_DPad_Up, EKeys::Gamepad_LeftStick_Up, EKeys::Up }));
	// whoever keeps pushing goes on
	if (Way.IsZero() || Way != WayWas) { WayT = 0.36f; WayWas = Way; }
	else if ((WayT -= Dt) > 0.f) Way = FVector2f::ZeroVector;
	else WayT = 0.09f;
	bool bOk = Hit(EKeys::Gamepad_FaceButton_Bottom) || Hit(EKeys::Enter);
	// the same button is for hopping: whoever slides over the last line with it has not chosen anything yet
	if (bOk && (Clock - OkAt < 0.18f || (Boss()->Page == EBellyPage::Result && Boss()->PageT < 0.9f))) bOk = false;
	if (bOk) OkAt = Clock;
	if ((!Way.IsZero() || bOk) && !Touch.bPad) { Touch.bPad = true; return; }
	if (Hit(EKeys::Gamepad_FaceButton_Right)) { Todo.Add([this] { Back(); }); return; }
	if (Boss()->Page == EBellyPage::Levels && (Hit(EKeys::Gamepad_LeftShoulder) || Hit(EKeys::Gamepad_RightShoulder)))
	{
		Touch.bPad = true;
		Chosen = WasOf[Chosen > BellyLevels::Easy ? 0 : 1];
		Touch.Focus = TipId(TEXT("level"), Chosen);
		Boss()->Tone("tab");
		return;
	}
	if (!Touch.bPad) return;
	if (Touch.Slider && Touch.Slider == Touch.Focus && Way.X != 0.f) { Touch.Nudge = Way.X; Way.X = 0.f; }
	const auto Card = [](uint32 Id) { for (int32 i = 1; i <= BellyLevels::Count; ++i) if (Id == TipId(TEXT("level"), i)) return true; return false; };
	if (!Way.IsZero()) if (uint32 N = Touch.Neighbour(Way)) if (N != Touch.Focus)
	{
		// back among the circuits: to the one that was chosen, not to the nearest
		if (Card(N) && !Card(Touch.Focus)) N = TipId(TEXT("level"), Chosen);
		Touch.Focus = N;
		Boss()->Tone("hover", 0.7f);
		BellyPad::Shake(0.f, 0.18f * UTipSettings::Get()->Rumble, 0.05f);
	}
	if (bOk && Touch.Focus) { Touch.Pending = Touch.Focus; BellyPad::Shake(0.12f * UTipSettings::Get()->Rumble, 0.35f * UTipSettings::Get()->Rumble, 0.07f); }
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
	case EBellyPage::Result: if (!bNet && !S->bGrand) { Chosen = S->L->Number; S->Open(S->L->Number, EBellyMode::Show); S->Turn(EBellyPage::Levels); } break;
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
	if (S->Cover >= 1.f || !S->L)
	{
		// ---- a curtain. Behind it somebody builds a world
		U.Box(All, Hex(0x041019));
		U.Glyph(TEXT("penguin"), All.Cx(), All.Cy() - 60.f, 110.f, Ice, FMath::Sin(Clock * 5.f) * 14.f);
		if (S->bLoaded && S->L)
		{
			U.Text(S->L->Name, All.Cx(), All.Cy() + 54.f, ETipFont::NumBold, 58.f, White, 1);
			U.Text(LapsOf(*S->L), All.Cx(), All.Cy() + 108.f, ETipFont::Num, 26.f, Soft, 1);
		}
		else U.Text(TEXT("Polishing bellies"), All.Cx(), All.Cy() + 54.f, ETipFont::Num, 28.f, Soft, 1);
		U.Bar(FTipRect::Mid(All.Cx(), All.Cy() + 160.f, 360.f, 8.f), S->bLoaded ? 1.f : TipAssets::Share(), Orange, Fade(White, 0.12f));
		return;
	}
	if (const int32 P = (int32)S->Page; P != PageWas)
	{
		FocusOf.Add(PageWas, Touch.Focus);
		// a race is something new, and so is the pause in it
		if (S->Page == EBellyPage::Play) FocusOf.Remove((int32)EBellyPage::Pause);
		PageWas = P;
		bFreshPage = true;
		Touch.Focus = 0;
	}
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
	if (S->Cover > 0.f) U.Box(All, Hex(0x041019, FMath::Clamp(S->Cover * 1.3f, 0.f, 1.f)));
}


// ------------------------------------------------------------------------------------------------ pages

const FBellyMap& SBellyRoot::MapOf(int32 Level)
{
	if (const FBellyMap* M = Maps.Find(Level)) return *M;
	FBellyMap& M = Maps.Add(Level);
	M.Make(BellyLevels::Get(Level));
	return M;
}

/** The track from above: the higher, the warmer. Live: with everybody who is on it */
void SBellyRoot::Circuit(FTipCanvas& U, const FTipRect& R, int32 Level, float Thick, bool bLive)
{
	const FBellyLevel& L = BellyLevels::Get(Level);
	const FBellyMap& M = MapOf(Level);
	const float Half = FMath::Min(R.W, R.H) * 0.5f - Thick;
	const auto Put = [&](const FVector2f& P) { return FVector2f(R.Cx() + P.X * Half, R.Cy() + P.Y * Half); };
	const TArray<FVector2f>& Lap = M.Lines[0];
	TArray<FVector2f> Way;
	for (const FVector2f& P : Lap) Way.Add(Put(P));
	U.Path(Way, Hex(0x04101A, bLive ? 0.55f : 0.8f), Thick + 5.f);
	for (int32 i = 1; i < M.Lines.Num(); ++i) for (int32 k = 0; k + 1 < M.Lines[i].Num(); k += 2) U.Line(Put(M.Lines[i][k]), Put(M.Lines[i][k + 1]), Fade(Orange, 0.9f), Thick * 0.55f);
	for (int32 i = 0; i + 1 < Way.Num(); ++i) U.Line(Way[i], Way[i + 1], bLive ? Fade(White, 0.85f) : M.Up[i] < 0.5f ? Mix(Blue, Ice, M.Up[i] * 2.f) : Mix(Ice, Rose, M.Up[i] * 2.f - 1.f), Thick);
	{
		// where it begins, and which way round
		const FBellySpot A = BellySim::OnWay(L, 0.0);
		const FVector2f P = Put(M.At(A.C)), D = (Put(M.At(A.C + A.F * 50.0)) - P).GetSafeNormal(), N(-D.Y, D.X);
		U.Line(P - N * (Thick * 1.8f + 3.f), P + N * (Thick * 1.8f + 3.f), Orange, 3.f);
		if (!bLive && Thick > 4.f) { const FVector2f Q = P + D * 26.f + N * (Thick + 12.f); U.Path({ Q - D * 13.f, Q + D * 13.f }, Orange, 2.5f); U.Path({ Q + D * 4.f + N * 7.f, Q + D * 13.f, Q + D * 4.f - N * 7.f }, Orange, 2.5f); }
	}
	if (!bLive) return;
	const ABellyStage* S = Boss();
	for (int32 i = S->Ranks.Num() - 1; i >= 0; --i) if (const FBellyRacer* Q = S->Of(S->Ranks[i])) U.Disc(Put(M.At(Q->P)), 5.5f, Hex(tip::COLORS[(size_t)(Q->Colour & 7)]), Rim, 1.5f);
	U.Disc(Put(M.At(S->S.P)), 8.f, Orange, White, 2.5f);
}

void SBellyRoot::Title(FTipCanvas& U)
{
	ABellyStage* S = Boss();
	UBellySave* Save = UBellySave::Get();
	const float H = U.Size.Y, X = 110.f;
	U.Grad(FTipRect(0, 0, 900.f, H), Hex(0x041019, 0.82f), Hex(0x041019, 0.f), 0.f, true);
	const float Wob = FMath::Sin(Clock * 1.7f);
	U.Push(FVector2f(X + 260.f, 185.f), 1.f + 0.022f * S->Pulse(), -3.f + Wob * 0.8f);
	U.Text(TEXT("BELLYACHE"), X, 170.f, ETipFont::NumBold, 132.f, White, 0, 0.f, 5.f, Hex(0x0B2C44));
	U.Pop();
	U.Text(TEXT("Fifteen circuits. No legs. A lot of beans"), X + 6.f, 270.f, ETipFont::Text, 25.f, Soft);
	float Y = 324.f;
	const float W = 430.f;
	const int32 Next = [&] { for (int32 i = 1; i <= BellyLevels::Count; ++i) if (Save->Open(i) && !Save->Of(i).bDone) return i; return 0; }();
	const auto Row = [&](float Hh) { const FTipRect R(X, Y, W, Hh); Y += Hh + 11.f; return R; };
	const uint32 Last = FocusOf.FindRef((int32)EBellyPage::Title);
	First(Last ? Last : TipId(TEXT("t_play")));
	if (Entry(U, TEXT("t_play"), Row(80.f), Next == 1 ? FString(TEXT("Start sliding")) : Next ? FString::Printf(TEXT("Race on: %s"), *BellyLevels::Get(Next).Name) : FString(TEXT("Race again")), TEXT("flag"), true))
		Todo.Add([this, S, Next] { if (Next) { Chosen = Next; S->Open(Next, EBellyMode::Ready); S->Turn(EBellyPage::Play); } else S->Turn(EBellyPage::Levels); });
	if (Entry(U, TEXT("t_levels"), Row(60.f), TEXT("Circuits and rivals"), TEXT("mountain"))) Todo.Add([S] { S->Turn(EBellyPage::Levels); });
	if (Entry(U, TEXT("t_grand"), Row(60.f), Save->Open(BellyLevels::Easy) ? TEXT("The Grand Slide: ten in a row") : TEXT("The Grand Slide (locked)"), Save->Open(BellyLevels::Easy) ? TEXT("trophy") : TEXT("lock")))
	{
		if (Save->Open(BellyLevels::Easy)) Todo.Add([S] { S->StartGrand(); });
		else { U.Sound(TEXT("denied")); Todo.Add([S] { S->Turn(EBellyPage::Levels); }); }
	}
	if (Entry(U, TEXT("t_net"), Row(60.f), TEXT("Race against friends"), TEXT("users"))) Todo.Add([S] { S->Turn(EBellyPage::Net); });
	if (Entry(U, TEXT("t_hats"), Row(60.f), TEXT("Hats"), TEXT("crown"))) Todo.Add([S] { S->Turn(EBellyPage::Hats); });
	if (Entry(U, TEXT("t_help"), Row(60.f), TEXT("How to belly"), TEXT("help"))) Todo.Add([S] { S->Turn(EBellyPage::Help); });
	if (Entry(U, TEXT("t_set"), Row(60.f), TEXT("Settings"), TEXT("gear"))) Todo.Add([S] { S->Turn(EBellyPage::Settings); });
	if (Entry(U, TEXT("t_quit"), Row(60.f), TEXT("Rage quit"), TEXT("exit"))) Todo.Add([S] { UBellySave::Get()->Store(); UTipSettings::Get()->Store(); UKismetSystemLibrary::QuitGame(S, S->Boss, EQuitPreference::Quit, false); });
	const int32 Points = Save->Points();
	U.Text(FString::Printf(TEXT("%s, %s"), *UTipSettings::Get()->NiceName(), *BellyWords::Rank(Points, Save->Deaths)), X + 4.f, H - 82.f, ETipFont::TextBold, 24.f, Gold, 0, 0.f, 2.f);
	U.Text(FString::Printf(TEXT("%d of %d points   ·   %d deaths, all of them your fault"), Points, UBellySave::MostPoints, Save->Deaths), X + 4.f, H - 48.f, ETipFont::TextMid, 20.f, Frost, 0, 0.f, 2.f);
	// ---- what one can see there
	const FString Live = FString::Printf(TEXT("live from %s"), *S->L->Name);
	const float Lw = U.Width(Live, ETipFont::TextMid, 20.f);
	U.Box(FTipRect(U.Size.X - Lw - 96.f, H - 66.f, Lw + 62.f, 36.f), Shade, 18.f);
	U.Disc(FVector2f(U.Size.X - Lw - 74.f, H - 48.f), 5.f, Fade(Bad, 0.5f + 0.5f * FMath::Sin(Clock * 4.f)));
	U.Text(Live, U.Size.X - 52.f, H - 48.f, ETipFont::TextMid, 20.f, Frost, 2);
	// ---- and with what one can play
	if (const FString Pad1 = BellyPad::Name(); !Pad1.IsEmpty() || BellyPad::Locked())
	{
		const bool bNo = BellyPad::Locked();
		const FString Say = bNo ? FString(TEXT("A PlayStation pad is there, but another program keeps it. Start DSX, or allow Bellyache in HidHide")) : Pad1;
		const float Pw = U.Width(Say, ETipFont::TextMid, 20.f);
		U.Box(FTipRect(U.Size.X - Pw - 112.f, H - 112.f, Pw + 78.f, 36.f), Shade, 18.f);
		U.Glyph(TEXT("gamepad"), U.Size.X - Pw - 84.f, H - 94.f, 25.f, bNo ? Orange : Good);
		U.Text(Say, U.Size.X - 52.f, H - 94.f, ETipFont::TextMid, 20.f, Frost, 2);
	}
	if (Touch.bPad)
	{
		const TCHAR* Say = TEXT("[padA]  choose      [padB]  back");
		const float Rw = U.Rich(Say, 0.f, 0.f, ETipFont::TextMid, 20.f, Frost, 0, false);
		U.Box(FTipRect(U.Size.X - Rw - 86.f, 42.f, Rw + 52.f, 40.f), Shade, 20.f);
		U.Rich(Say, U.Size.X - 60.f, 62.f, ETipFont::TextMid, 20.f, Frost, 2);
	}
}

void SBellyRoot::Levels(FTipCanvas& U)
{
	ABellyStage* S = Boss();
	UBellySave* Save = UBellySave::Get();
	FTipRect R = FTipRect::Mid(U.Size.X * 0.5f, U.Size.Y * 0.5f, FMath::Min(U.Size.X - 80.f, 1700.f), 980.f);
	Sheet(U, R);
	R = R.In(40.f, 30.f);
	FTipRect Head = R.Top(60.f, 16.f);
	U.Text(TEXT("Pick your pain"), Head.X, Head.Cy(), ETipFont::NumBold, 44.f, White);
	if (U.Button(TipId(TEXT("back")), Head.Right(150.f), TEXT("Back"), ETipButton::Quiet, true, TEXT("arrow_left"))) Todo.Add([this] { Back(); });
	U.Text(FString::Printf(TEXT("%d of %d points"), Save->Points(), UBellySave::MostPoints), Head.R() - 24.f, Head.Cy(), ETipFont::Num, 24.f, Gold, 2);
	FTipRect Right = R.Right(FMath::Min(660.f, R.W * 0.43f), 28.f);
	First(TipId(TEXT("level"), Chosen));
	// ---- those one grows up with, and those nobody should have built
	{
		const FTipRect Tabs = R.Top(50.f, 12.f);
		for (int32 i = 0; i < 2; ++i)
		{
			const FTipRect C = Tabs.Col(i, 2, 12.f);
			const uint32 Id = TipId(TEXT("half"), i);
			const bool bMe = (Chosen > BellyLevels::Easy) == (i == 1), bOpen = Save->Open(i ? BellyLevels::Easy + 1 : 1);
			if (U.Zone(Id, C) && !bMe) { Chosen = WasOf[i]; U.Sound(TEXT("tab")); }
			U.Box(C, bMe ? Hex(0x1B4766) : Mix(Hex(0x0A1A28), Shelf, U.Warm(Id)), 14.f, bMe ? Orange : Fade(Ice, 0.16f), bMe ? 2.4f : 1.3f);
			const TCHAR* Say = i ? TEXT("Five bad ideas") : TEXT("Ten honest circuits");
			U.Text(Say, C.Cx(), C.Cy(), ETipFont::NumBold, 24.f, bMe ? White : Soft, 1);
			if (i) U.Glyph(bOpen ? TEXT("flame") : TEXT("lock"), C.Cx() - U.Width(Say, ETipFont::NumBold, 24.f) * 0.5f - 24.f, C.Cy(), 24.f, bOpen ? Orange : Dim);
			if (Touch.bPad) U.Glyph(i ? TEXT("right") : TEXT("left"), i ? C.R() - 26.f : C.X + 26.f, C.Cy(), 20.f, Soft);
		}
	}
	const bool bFar = Chosen > BellyLevels::Easy;
	WasOf[bFar ? 1 : 0] = Chosen;
	const auto Press = [&](int32 i, uint32 Id, const FTipRect& C, bool bOpen)
	{
		if (U.Zone(Id, C))
		{
			Chosen = i;
			U.Sound(bOpen ? TEXT("click") : TEXT("denied"));
			if (Touch.bPad && bOpen) Touch.Focus = TipId(TEXT("go"));
		}
		else if (Touch.bPad && !bFreshPage && Touch.Focus == Id) Chosen = i;
	};
	const auto Needs = [&](int32 i) { return FString::Printf(TEXT("Finish number %d first, or die there %d times"), i > BellyLevels::Easy ? BellyLevels::Easy : i - 1, UBellySave::Mercy); };
	if (bFar)
	{
		const FTipRect Foot = R.Bottom(58.f, 12.f);
		const bool bAll = Save->Open(BellyLevels::Easy + 1);
		if (U.Button(TipId(TEXT("tour")), Foot, bAll ? TEXT("The Bad Idea Tour: all five in a row, for points") : TEXT("The Bad Idea Tour (locked)"), ETipButton::Quiet, bAll, bAll ? TEXT("trophy") : TEXT("lock"), 23.f)) Todo.Add([S] { S->StartGrand(true); });
		for (int32 i = BellyLevels::Easy + 1; i <= BellyLevels::Count; ++i)
		{
			const FBellyLevel& L = BellyLevels::Get(i);
			const FBellyLevelSave& B = Save->Of(i);
			const bool bOpen = Save->Open(i), bMe = Chosen == i;
			const FTipRect C = R.Row(i - BellyLevels::Easy - 1, BellyLevels::Count - BellyLevels::Easy, 12.f);
			const uint32 Id = TipId(TEXT("level"), i);
			Press(i, Id, C, bOpen);
			const float K = U.Warm(Id), In = FTipCanvas::Stagger(S->PageT, i - BellyLevels::Easy);
			U.Push(C.C(), 0.96f + 0.04f * In, 0.f, FVector2f::ZeroVector, In);
			U.Box(C, bMe ? Hex(0x1B4766) : Mix(Hex(0x0C2030), Shelf, K), 16.f, bMe ? Orange : Fade(Ice, 0.16f + 0.4f * K), bMe ? 2.6f : 1.4f);
			// the light of the place falls in from the side
			const FLinearColor Glow1 = GlowOf(L.World);
			U.Grad(C.In(3.f), Fade(Glow1, bOpen ? 0.34f + 0.12f * K : 0.10f), Fade(Glow1, 0.f), 14.f, true);
			U.Text(FString::FromInt(i), C.X + 58.f, C.Cy(), ETipFont::NumBold, 62.f, bOpen ? White : Dim, 1);
			const float X = C.X + 116.f, Wide = C.W - 116.f - 330.f;
			U.Fit(L.Name, X, C.Cy() - 32.f, Wide, ETipFont::NumBold, 31.f, bOpen ? White : Dim);
			U.Glyph(SignOf(L.World), X + 11.f, C.Cy() + 2.f, 23.f, bOpen ? Mix(Glow1, White, 0.45f) : Dim);
			U.Text(WhereOf(L.World), X + 32.f, C.Cy() + 2.f, ETipFont::TextMid, 20.f, bOpen ? Mix(Glow1, White, 0.45f) : Dim);
			if (bOpen)
			{
				const float Tw = U.Text(B.Best > 0.f ? BellyWords::Time(B.Best) : FString(TEXT("not yet")), X, C.Cy() + 33.f, ETipFont::Num, 24.f, B.Best > 0.f ? Ice : Dim);
				U.Text(LapsOf(L), X + Tw + 22.f, C.Cy() + 34.f, ETipFont::Text, 18.f, Soft);
				Circuit(U, FTipRect(C.R() - 322.f, C.Y + 10.f, C.H - 20.f, C.H - 20.f), i, 2.6f, false);
				for (int32 f = 0; f < 3; ++f) U.Glyph(TEXT("fish"), C.R() - 176.f + f * 26.f, C.Cy() - 17.f, 21.f, (B.Fish >> f) & 1 ? Gold : Fade(Dim, 0.5f));
				for (int32 f = 0; f < 3; ++f) U.Glyph(TEXT("trophy"), C.R() - 176.f + f * 26.f, C.Cy() + 17.f, 21.f, B.Won > f ? Orange : Fade(Dim, 0.5f));
				MedalAt(U, C.R() - 54.f, C.Cy(), 62.f, B.bDone ? B.Medal : 4);
			}
			else
			{
				U.Glyph(TEXT("lock"), C.R() - 54.f, C.Cy(), 38.f, Dim);
				U.Text(Needs(i), X, C.Cy() + 34.f, ETipFont::Text, 18.f, Dim);
			}
			U.Pop();
		}
	}
	else for (int32 i = 1; i <= BellyLevels::Easy; ++i)
	{
		const FBellyLevel& L = BellyLevels::Get(i);
		const FBellyLevelSave& B = Save->Of(i);
		const bool bOpen = Save->Open(i), bMe = Chosen == i;
		const FTipRect C = R.Row((i - 1) / 2, 5, 12.f).Col((i - 1) % 2, 2, 12.f);
		const uint32 Id = TipId(TEXT("level"), i);
		Press(i, Id, C, bOpen);
		const float K = U.Warm(Id), In = FTipCanvas::Stagger(S->PageT, i);
		U.Push(C.C(), 0.96f + 0.04f * In, 0.f, FVector2f::ZeroVector, In);
		U.Box(C, bMe ? Hex(0x1B4766) : Mix(Hex(0x0C2030), Shelf, K), 16.f, bMe ? Orange : Fade(Ice, 0.16f + 0.4f * K), bMe ? 2.6f : 1.4f);
		U.Text(FString::FromInt(i), C.X + 40.f, C.Cy(), ETipFont::NumBold, 54.f, bOpen ? Mix(L.IceTop, White, 0.2f) : Dim, 1);
		U.Fit(L.Name, C.X + 82.f, C.Cy() - 40.f, C.W - 160.f, ETipFont::TextBold, 25.f, bOpen ? White : Dim);
		if (bOpen)
		{
			U.Text(LapsOf(L), C.X + 82.f, C.Cy() - 8.f, ETipFont::Text, 18.f, Soft);
			U.Text(B.Best > 0.f ? BellyWords::Time(B.Best) : FString(TEXT("not yet")), C.X + 82.f, C.Cy() + 23.f, ETipFont::Num, 23.f, B.Best > 0.f ? Ice : Dim);
			for (int32 f = 0; f < 3; ++f) U.Glyph(TEXT("fish"), C.X + 92.f + f * 26.f, C.Cy() + 54.f, 20.f, (B.Fish >> f) & 1 ? Gold : Fade(Dim, 0.5f));
			for (int32 f = 0; f < 3; ++f) U.Glyph(TEXT("trophy"), C.X + 186.f + f * 26.f, C.Cy() + 54.f, 20.f, B.Won > f ? Orange : Fade(Dim, 0.5f));
			MedalAt(U, C.R() - 44.f, C.Cy(), 54.f, B.bDone ? B.Medal : 4);
		}
		else
		{
			U.Glyph(TEXT("lock"), C.R() - 44.f, C.Cy(), 34.f, Dim);
			U.Wrap(Needs(i), FTipRect(C.X + 82.f, C.Cy() - 14.f, C.W - 170.f, 60.f), ETipFont::Text, 18.f, Dim, 0, 1.25f);
		}
		U.Pop();
	}
	// ---- what is known about the chosen one
	const FBellyLevel& L = BellyLevels::Get(Chosen);
	const FBellyLevelSave& B = Save->Of(Chosen);
	U.Box(Right, Hex(0x0C2030, 0.9f), 18.f, Fade(Ice, 0.18f), 1.4f);
	FTipRect D = Right.In(26.f, 22.f);
	U.Fit(L.Name, D.X, D.Y + 20.f, D.W, ETipFont::NumBold, 36.f, White);
	D.Top(46.f);
	D.Top(U.Wrap(L.Motto, D, ETipFont::Text, 20.f, Soft) + 8.f);
	{
		FTipRect Top = D.Top(290.f, 12.f);
		const FTipRect Side = Top.Right(210.f, 16.f);
		Circuit(U, Top, Chosen, 4.5f, false);
		const FBellyMap& M = MapOf(Chosen);
		float Y = Side.Y + 16.f;
		const auto Fact = [&](const TCHAR* Name, const FString& What) { U.Label(Name, Side.X, Y, 13.f, Dim); U.Text(What, Side.X, Y + 24.f, ETipFont::Num, 23.f, White); Y += 58.f; };
		Fact(TEXT("Length"), Km(L.Length()));
		Fact(TEXT("Up and down"), FString::Printf(TEXT("%.0f m, %.0f a lap"), M.Range, M.Rise));
		Fact(TEXT("Short cuts"), FString::FromInt(L.Ribbons.Num() - 1));
		Fact(TEXT("Best lap"), B.Lap > 0.f ? BellyWords::Time(B.Lap) : FString(TEXT("-")));
		Fact(TEXT("Deaths here"), FString::FromInt(B.Deaths));
	}
	FTipRect Med = D.Top(44.f, 12.f);
	for (int32 i = 0; i < 4; ++i)
	{
		const FTipRect C = Med.Col(i, 4, 8.f);
		U.Glyph(TEXT("medal"), C.X + 18.f, C.Cy(), 30.f, MedalInk[i]);
		U.Text(BellyWords::Time(L.Medal[i]).LeftChop(3), C.X + 40.f, C.Cy(), ETipFont::Num, 22.f, B.Best > 0.f && B.Best <= L.Medal[i] ? Good : White);
	}
	U.Label(TEXT("Race against"), D.X, D.Y + 6.f, 14.f, Dim);
	D.Top(22.f);
	for (int32 i = 0; i < 4; ++i)
	{
		const FTipRect C = D.Top(50.f, 7.f);
		const uint32 Id = TipId(TEXT("rival"), i);
		const bool bMe = Save->Rival == i;
		if (U.Zone(Id, C)) { Save->Rival = i; Save->Store(); U.Sound(TEXT("tab")); }
		U.Box(C, bMe ? Hex(0x1B4766) : Mix(Hex(0x0A1A28), Shelf, U.Warm(Id)), 12.f, bMe ? Orange : Fade(Ice, 0.12f), bMe ? 2.2f : 1.2f);
		U.Glyph(i < 3 ? TEXT("users") : TEXT("clock"), C.X + 28.f, C.Cy(), 25.f, i == 0 ? Good : i == 1 ? Gold : i == 2 ? Bad : Ice);
		U.Text(RivalSay[i], C.X + 54.f, C.Cy(), ETipFont::TextBold, 21.f, White);
		U.Text(RivalMore[i], C.R() - 44.f, C.Cy(), ETipFont::Text, 17.f, Soft, 2);
		if (i < 3) U.Glyph(TEXT("trophy"), C.R() - 24.f, C.Cy(), 22.f, B.Won > i ? Orange : Fade(Dim, 0.4f));
	}
	const bool bOpen = Save->Open(Chosen);
	if (U.Button(TipId(TEXT("go")), D.Bottom(74.f), bOpen ? TEXT("RACE") : TEXT("LOCKED"), ETipButton::Main, bOpen, bOpen ? TEXT("flag") : TEXT("lock"), 32.f))
		Todo.Add([this, S] { S->bGrand = false; S->Open(Chosen, EBellyMode::Ready); S->Turn(EBellyPage::Play); });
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
	U.Text(TEXT("Dress for the crash"), Head.X, Head.Cy(), ETipFont::NumBold, 42.f, White);
	if (U.Button(TipId(TEXT("back")), Head.Right(150.f), TEXT("Back"), ETipButton::Quiet, true, TEXT("arrow_left"))) Todo.Add([this] { Back(); });
	U.Wrap(FString::Printf(TEXT("%d points. A circuit has 8: 4 for the medal, 1 for the fish, 3 for winning."), Save->Points()), FTipRect(R.X, R.Y - 4.f, R.W, 60.f), ETipFont::Text, 19.f, Soft, 0, 1.2f);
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
		if (T->Hat == All[i].Id) First(TipId(TEXT("hat"), i));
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
	UBellySave* Save = UBellySave::Get();
	FTipRect R = FTipRect::Mid(U.Size.X * 0.5f, U.Size.Y * 0.5f, 980.f, 1000.f);
	Sheet(U, R);
	R = R.In(48.f, 34.f);
	FTipRect Head = R.Top(58.f, 12.f);
	U.Text(TEXT("Settings"), Head.X, Head.Cy(), ETipFont::NumBold, 42.f, White);
	if (U.Button(TipId(TEXT("back")), Head.Right(150.f), TEXT("Back"), ETipButton::Quiet, true, TEXT("arrow_left"))) Todo.Add([this] { Back(); });
	const auto Row = [&](const TCHAR* Name) { const FTipRect L = R.Top(43.f, 6.f); U.Text(Name, L.X, L.Cy(), ETipFont::TextMid, 23.f, Frost); return FTipRect(L.X + 420.f, L.Y, L.W - 420.f, L.H); };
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
	First(TipId(TEXT("Volume")));
	Slide(TEXT("Volume"), T->Volume, 0.f, 1.f, 0.f, Percent(T->Volume));
	Slide(TEXT("Sea and wind"), T->Ambience, 0.f, 1.f, 0.f, Percent(T->Ambience));
	Slide(TEXT("Music"), T->Swells, 0.f, 1.f, 0.f, Percent(T->Swells));
	Slide(TEXT("Mouse speed"), T->MouseSpeed, 0.2f, 3.f, 0.05f, FString::Printf(TEXT("%.2f"), T->MouseSpeed));
	Slide(TEXT("Stick speed"), T->PadSpeed, 0.2f, 3.f, 0.05f, FString::Printf(TEXT("%.2f"), T->PadSpeed));
	Slide(TEXT("Rumble"), T->Rumble, 0.f, 1.f, 0.f, Percent(T->Rumble));
	Pick(TEXT("Buttons of the gamepad"), T->Symbols, { TEXT("Automatic"), TEXT("PlayStation"), TEXT("Xbox") });
	Slide(TEXT("Field of view"), T->Fov, 80.f, 120.f, 1.f, Net1(T->Fov));
	Slide(TEXT("Camera shake"), T->Shake, 0.f, 1.f, 0.f, Percent(T->Shake));
	const auto Two = [&](const TCHAR* A, bool& Va, const TCHAR* B, bool& Vb)
	{
		const FTipRect L = R.Top(43.f, 6.f);
		U.Text(A, L.X, L.Cy(), ETipFont::TextMid, 23.f, Frost);
		U.Text(B, L.X + 540.f, L.Cy(), ETipFont::TextMid, 23.f, Frost);
		if (U.Toggle(TipId(A), FTipRect(L.X + 420.f, L.Cy() - 17.f, 66.f, 34.f), Va)) Va = !Va;
		if (U.Toggle(TipId(B), FTipRect(L.R() - 66.f, L.Cy() - 17.f, 66.f, 34.f), Vb)) Vb = !Vb;
	};
	Two(TEXT("Best line on the ice"), Save->bLine, TEXT("Corner warnings"), Save->bPace);
	Flip(TEXT("Ghost of my best run"), Save->bOwnGhost);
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
	First(bSteam ? TipId(TEXT("shost")) : TipId(TEXT("host")));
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
			U.Text(P.Result >= 0.f ? BellyWords::Time(P.Result) : G->Phase == EBellyPhase::Race ? FString(TEXT("still out there")) : FString(TEXT("never arrived")), C.X + C.W * 0.62f, C.Cy(), ETipFont::Num, 22.f, P.Result >= 0.f ? Ice : Dim, 1);
			if (P.Gain > 0) U.Text(FString::Printf(TEXT("+%d"), P.Gain), C.R() - 110.f, C.Cy(), ETipFont::NumBold, 23.f, Good, 2);
		}
		U.Text(FString::Printf(TEXT("%d pt"), P.Points), C.R() - 20.f, C.Cy(), ETipFont::Num, 22.f, Gold, 2);
	}
}

void SBellyRoot::Lobby(FTipCanvas& U)
{
	ABellyStage* S = Boss();
	const ABellyState* G = S->GetWorld()->GetGameState<ABellyState>();
	FTipRect R = FTipRect::Mid(U.Size.X * 0.5f, U.Size.Y * 0.5f, 1240.f, 940.f);
	Sheet(U, R);
	R = R.In(44.f, 32.f);
	FTipRect Head = R.Top(58.f, 14.f);
	U.Text(TEXT("The starting ice"), Head.X, Head.Cy(), ETipFont::NumBold, 42.f, White);
	if (U.Button(TipId(TEXT("leave")), Head.Right(160.f), TEXT("Leave"), ETipButton::Danger, true, TEXT("exit"))) Todo.Add([S] { S->Boss->Leave(); });
	if (U.Button(TipId(TEXT("lhats")), FTipRect(Head.R() - 160.f, Head.Y, 145.f, Head.H), TEXT("Hats"), ETipButton::Quiet, true, TEXT("crown"))) Todo.Add([S] { S->Turn(EBellyPage::Hats); });
	if (!G) { U.Text(TEXT("Knocking on the ice ..."), R.Cx(), R.Cy(), ETipFont::Text, 26.f, Soft, 1); return; }
	const bool bHost = S->Boss->Hosting();
	First(bHost ? TipId(TEXT("nstart")) : TipId(TEXT("lhats")));
	static FString Home;
	if (Home.IsEmpty()) Home = BellyNet::Address();
	const bool bSteam = bHost && BellySteam::Wired();
	U.Text(bSteam ? FString(BellySteam::Shown() ? TEXT("Your Steam friends can see this race now and join.") : TEXT("Telling Steam about the race ...")) : bHost ? FString::Printf(TEXT("Friends join with the address  %s"), *Home) : FString(TEXT("The host picks the circuit and starts. Be nice to the host.")), R.X, R.Y + 10.f, ETipFont::TextMid, 22.f, bHost ? Gold : Soft);
	R.Top(42.f);
	FTipRect Pick = R.Right(530.f, 28.f);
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
	FTipRect Grid = Pick.Top(176.f, 16.f);
	for (int32 i = 1; i <= BellyLevels::Count; ++i)
	{
		const FTipRect C = Grid.Row((i - 1) / 5, (BellyLevels::Count + 4) / 5, 9.f).Col((i - 1) % 5, 5, 9.f);
		if (U.Button(TipId(TEXT("nlevel"), i), C, FString::FromInt(i), G->Level == i ? ETipButton::Main : ETipButton::Quiet, bHost, nullptr, 27.f)) Todo.Add([S, i] { if (ABellyGameMode* M = S->GetWorld()->GetAuthGameMode<ABellyGameMode>()) M->Pick(i); });
	}
	const FTipRect Foot = Pick.Bottom(84.f, 16.f);
	U.Fit(L.Name, Pick.X, Pick.Y + 16.f, Pick.W, ETipFont::NumBold, 34.f, White);
	U.Text(LapsOf(L), Pick.X, Pick.Y + 50.f, ETipFont::Num, 21.f, Ice);
	Pick.Top(72.f);
	Pick.Top(U.Wrap(L.Motto, Pick, ETipFont::Text, 20.f, Soft) + 10.f);
	Circuit(U, Pick, G->Level, 4.5f, false);
	if (bHost) { if (U.Button(TipId(TEXT("nstart")), Foot, TEXT("START THE RACE"), ETipButton::Main, true, TEXT("flag"), 30.f)) Todo.Add([S] { if (ABellyGameMode* M = S->GetWorld()->GetAuthGameMode<ABellyGameMode>()) M->StartRace(); }); }
	else U.Text(TEXT("Waiting for the host"), Foot.Cx(), Foot.Cy(), ETipFont::Num, 24.f, Fade(Soft, 0.6f + 0.4f * FMath::Sin(Clock * 3.f)), 1);
}

void SBellyRoot::Pause(FTipCanvas& U)
{
	ABellyStage* S = Boss();
	const bool bNet = S->Boss->Online();
	const float X = U.Size.X * 0.5f - 215.f;
	float Y = 330.f;
	U.Text(bNet ? TEXT("The others are still racing") : TEXT("Pit stop"), U.Size.X * 0.5f, 215.f, ETipFont::NumBold, 64.f, White, 1);
	U.Text(FString::Printf(TEXT("%s   ·   %s in this race"), *S->L->Name, *DeathsOf(S->S.Deaths)), U.Size.X * 0.5f, 276.f, ETipFont::TextMid, 23.f, Frost, 1, 0.f, 2.f);
	const auto Row = [&] { const FTipRect R(X, Y, 430.f, 66.f); Y += 80.f; return R; };
	const uint32 Last = FocusOf.FindRef((int32)EBellyPage::Pause);
	First(Last ? Last : TipId(TEXT("p_on")));
	if (Entry(U, TEXT("p_on"), Row(), TEXT("Back to the ice"), TEXT("play"), true)) Todo.Add([S] { S->Turn(EBellyPage::Play); });
	if (!bNet && !S->bGrand && Entry(U, TEXT("p_again"), Row(), TEXT("Start over"), TEXT("refresh"))) Todo.Add([S] { S->Restart(); });
	if (Entry(U, TEXT("p_help"), Row(), TEXT("How to belly"), TEXT("help"))) Todo.Add([S] { S->Turn(EBellyPage::Help); });
	if (Entry(U, TEXT("p_set"), Row(), TEXT("Settings"), TEXT("gear"))) Todo.Add([S] { S->Turn(EBellyPage::Settings); });
	if (Entry(U, TEXT("p_out"), Row(), bNet ? TEXT("Leave the race") : S->bGrand ? *FString::Printf(TEXT("Give up the %s"), S->GrandName()) : TEXT("Give up"), TEXT("exit")))
		Todo.Add([this, S, bNet] { UBellySave::Get()->Store(); if (bNet) { S->Boss->Leave(); return; } Chosen = S->L->Number; S->bGrand = false; S->Open(S->L->Number, EBellyMode::Show); S->Turn(EBellyPage::Levels); });
	U.Text(bNet ? TEXT("They will not wait. Would you?") : TEXT("The clock has stopped. Your blood pressure has not."), U.Size.X * 0.5f, Y + 30.f, ETipFont::TextMid, 21.f, Frost, 1, 0.f, 2.f);
}

void SBellyRoot::Result(FTipCanvas& U)
{
	ABellyStage* S = Boss();
	const bool bNet = S->Boss->Online();
	FTipRect R = FTipRect::Mid(U.Size.X * 0.5f, U.Size.Y * 0.5f, 1240.f, 900.f);
	U.Push(R.C(), FTipCanvas::Back(FMath::Clamp(S->PageT / 0.35f, 0.f, 1.f), 0.8f) * 0.08f + 0.92f);
	Sheet(U, R);
	R = R.In(48.f, 34.f);
	if (bNet)
	{
		const ABellyState* G = S->GetWorld()->GetGameState<ABellyState>();
		U.Text(TEXT("Who slid best"), R.X, R.Y + 24.f, ETipFont::NumBold, 46.f, White);
		U.Text(S->L->Name, R.R(), R.Y + 24.f, ETipFont::Num, 26.f, Soft, 2);
		R.Top(76.f);
		const FTipRect Foot = R.Bottom(76.f, 16.f);
		Board(U, R);
		if (S->Boss->Hosting() && G)
		{
			ABellyGameMode* M = S->GetWorld()->GetAuthGameMode<ABellyGameMode>();
			const int32 Next = G->Level % BellyLevels::Count + 1;
			if (U.Button(TipId(TEXT("rnext")), Foot.Col(0, 3, 14.f), FString::Printf(TEXT("Next: %s"), *BellyLevels::Get(Next).Name), ETipButton::Main, true, TEXT("flag"), 22.f)) Todo.Add([M, Next] { M->Pick(Next); M->StartRace(); });
			if (U.Button(TipId(TEXT("ragain")), Foot.Col(1, 3, 14.f), TEXT("Same again"), ETipButton::Quiet, true, TEXT("refresh"), 24.f)) Todo.Add([M] { M->StartRace(); });
			if (U.Button(TipId(TEXT("rlobby")), Foot.Col(2, 3, 14.f), TEXT("Starting ice"), ETipButton::Quiet, true, TEXT("users"), 24.f)) Todo.Add([M] { M->ToLobby(); });
		}
		else U.Text(TEXT("Waiting for the host"), Foot.Cx(), Foot.Cy(), ETipFont::Num, 24.f, Soft, 1);
		U.Pop();
		return;
	}
	const FBellyLevel& L = *S->L;
	const bool bOver = S->bGrand && S->GrandAt >= S->GrandMost;
	const FTipRect Foot = R.Bottom(78.f, 18.f);
	const FTipRect Left = R.Left(R.W * 0.45f, 44.f);
	const float Cx = Left.Cx();
	// ---- the place or the medal comes down like a penguin
	const float Come = FMath::Clamp((S->PageT - 0.2f) / 0.45f, 0.f, 1.f);
	const FLinearColor Mc = MedalInk[S->WonMedal];
	const int32 Place = bOver ? S->GrandPlace() : S->WonPlace;
	if (Place == 1 || S->WonMedal < 2) U.Rays(FVector2f(Cx, Left.Y + 112.f), 220.f, Fade(Place == 1 ? Gold : Mc, 0.2f * Come));
	U.Push(FVector2f(Cx, Left.Y + 112.f), FTipCanvas::Back(Come, 2.2f), (1.f - Come) * 40.f, FVector2f::ZeroVector, Come);
	if (Place > 0) U.Text(BellyWords::Place(Place), Cx, Left.Y + 112.f, ETipFont::NumBold, 170.f, Place == 1 ? Gold : Place < 4 ? White : Soft, 1, 0.f, 4.f);
	else U.Glyph(S->WonMedal < 4 ? TEXT("medal") : TEXT("smile"), Cx, Left.Y + 112.f, 180.f, Mc);
	U.Pop();
	if (bOver) U.Text(FString::Printf(TEXT("The %s"), S->GrandName()), Cx, Left.Y + 226.f, ETipFont::NumBold, 34.f, Gold, 1);
	else
	{
		const float W = U.Width(BellyWords::Medal(S->WonMedal), ETipFont::NumBold, 30.f);
		if (Place > 0 && S->WonMedal < 4) U.Glyph(TEXT("medal"), Cx - W * 0.5f - 26.f, Left.Y + 226.f, 36.f, Mc);
		U.Text(BellyWords::Medal(S->WonMedal), Cx, Left.Y + 226.f, ETipFont::NumBold, 30.f, Mc, 1);
	}
	U.Text(BellyWords::Time(S->WonTime), Cx, Left.Y + 296.f, ETipFont::NumBold, 72.f, White, 1);
	const FString Gap = S->WonBefore <= 0.f ? FString(TEXT("your first time here")) : S->bRecord ? FString::Printf(TEXT("new record, %s"), *BellyWords::Time(S->WonTime - S->WonBefore, true)) : FString::Printf(TEXT("%s to your best"), *BellyWords::Time(S->WonTime - S->WonBefore, true));
	U.Text(Gap, Cx, Left.Y + 350.f, ETipFont::TextMid, 23.f, S->bRecord ? Good : Soft, 1);
	U.Text(FString::Printf(TEXT("best lap %s%s"), *BellyWords::Time(S->LapBest), S->bLapRecord ? TEXT(", a record") : TEXT("")), Cx, Left.Y + 382.f, ETipFont::TextMid, 20.f, S->bLapRecord ? Good : Dim, 1);
	U.Wrap(S->WonLine, FTipRect(Left.X, Left.Y + 412.f, Left.W, 100.f), ETipFont::LetterItalic, 25.f, Frost, 1);
	// ---- how it was
	{
		FTipRect Stat = FTipRect(Left.X, Left.B() - 172.f, Left.W, 112.f);
		const auto Fact = [&](int32 i, const TCHAR* Name, const FString& What, const FLinearColor& C)
		{
			const FTipRect Q = Stat.Row(i / 3, 2, 8.f).Col(i % 3, 3, 8.f);
			U.Box(Q, Hex(0x0C2030), 10.f, Fade(Ice, 0.12f), 1.2f);
			U.Label(Name, Q.Cx(), Q.Y + 15.f, 11.5f, Dim, 1);
			U.Text(What, Q.Cx(), Q.Y + 36.f, ETipFont::Num, 22.f, C, 1);
		};
		Fact(0, TEXT("Top speed"), FString::Printf(TEXT("%.0f km/h"), S->S.Top * 3.6f), White);
		Fact(1, TEXT("Longest chain"), FString::Printf(TEXT("x %d"), S->S.BestChain), ChainInk(S->S.BestChain));
		Fact(2, TEXT("Short cuts"), FString::FromInt(S->S.Cuts), White);
		Fact(3, TEXT("Deaths"), FString::FromInt(S->S.Deaths), S->S.Deaths ? White : Good);
		Fact(4, TEXT("Barriers hit"), FString::FromInt(S->S.Hits), S->S.Hits ? White : Good);
		Fact(5, TEXT("Fish"), FString::Printf(TEXT("%d / 3"), FMath::CountBits(S->S.FishGot)), FMath::CountBits(S->S.FishGot) == 3 ? Gold : White);
	}
	if (S->WonMedal > 0 && !bOver)
	{
		const int32 To = S->WonMedal - 1;
		U.Text(FString::Printf(TEXT("%s: %s"), BellyWords::Medal(To), *BellyWords::Time(L.Medal[To])), Cx, Left.B() - 26.f, ETipFont::Num, 22.f, Fade(MedalInk[To], 0.9f), 1);
	}
	// ---- the table
	U.Label(Caps(S->bGrand ? FString::Printf(TEXT("%s, race %d of %d: %s"), S->GrandName(), S->GrandAt, S->GrandMost, *L.Name) : L.Name), R.X, R.Y + 10.f, 16.f, Dim);
	R.Top(32.f);
	TArray<ABellyStage::FHome> Rows = S->Home;
	if (bOver) Rows.StableSort([](const ABellyStage::FHome& A, const ABellyStage::FHome& B) { return A.Points > B.Points; });
	if (Rows.Num() > 1) for (int32 i = 0; i < Rows.Num(); ++i)
	{
		const ABellyStage::FHome& Q = Rows[i];
		const FTipRect C = R.Top(50.f, 7.f);
		const float K = FTipCanvas::Stagger(S->PageT - 0.3f, Rows.Num() - i, 0.09f);
		U.Push(C.C(), 1.f, 0.f, FVector2f((1.f - K) * 60.f, 0.f), K);
		U.Box(C, Q.bMe ? Hex(0x1B4766) : Hex(0x0C2030), 12.f, Q.bMe ? Orange : Fade(Ice, 0.14f), Q.bMe ? 2.2f : 1.2f);
		U.Text(FString::FromInt(i + 1), C.X + 26.f, C.Cy(), ETipFont::NumBold, 24.f, i ? Dim : Gold, 1);
		U.Disc(FVector2f(C.X + 60.f, C.Cy()), 11.f, Hex(tip::COLORS[(size_t)(Q.Colour & 7)]), Fade(White, 0.5f), 1.5f);
		U.Text(Q.Name, C.X + 84.f, C.Cy(), ETipFont::TextBold, 22.f, White);
		const float Tx = S->bGrand ? C.R() - 158.f : C.R() - 20.f;
		if (!bOver) U.Text(i ? FString::Printf(TEXT("+%.2f"), Q.Time - Rows[0].Time) : BellyWords::Time(Q.Time), Tx, C.Cy(), ETipFont::Num, 22.f, Q.bMe ? White : Soft, 2);
		if (S->bGrand)
		{
			if (!bOver) U.Text(FString::Printf(TEXT("+%d"), Q.Gain), C.R() - 92.f, C.Cy(), ETipFont::Num, 21.f, Good, 2);
			U.Text(FString::FromInt(Q.Points), C.R() - 22.f, C.Cy(), ETipFont::NumBold, 25.f, Gold, 2);
		}
		U.Pop();
	}
	else
	{
		// ---- alone: the laps, and the list of old glories
		for (int32 i = 0; i < S->LapTimes.Num(); ++i)
		{
			const FTipRect C = R.Top(48.f, 7.f);
			U.Box(C, Hex(0x0C2030), 12.f, Fade(Ice, 0.14f), 1.2f);
			U.Text(FString::Printf(TEXT("Lap %d"), i + 1), C.X + 22.f, C.Cy(), ETipFont::TextBold, 22.f, White);
			U.Text(BellyWords::Time(S->LapTimes[i]), C.R() - 20.f, C.Cy(), ETipFont::Num, 23.f, S->LapTimes[i] <= S->LapBest ? Good : Soft, 2);
		}
		R.Top(14.f);
		U.Label(TEXT("Your best"), R.X, R.Y + 8.f, 14.f, Dim);
		R.Top(26.f);
		const TArray<float>& Top = UBellySave::Get()->Of(L.Number).Top;
		for (int32 i = 0; i < Top.Num(); ++i) { const FTipRect C = R.Top(36.f); U.Text(FString::Printf(TEXT("%d."), i + 1), C.X + 10.f, C.Cy(), ETipFont::Num, 22.f, Dim); U.Text(BellyWords::Time(Top[i]), C.X + 60.f, C.Cy(), ETipFont::Num, 22.f, FMath::IsNearlyEqual(Top[i], S->WonTime, 0.0005f) ? Orange : Soft); }
	}
	R.Top(8.f);
	if (!S->WonRival.IsEmpty() && !bOver) R.Top(U.Wrap(S->WonRival, R, ETipFont::LetterItalic, 21.f, Soft) + 14.f);
	if (S->NewHats.Num()) { U.Glyph(TEXT("crown"), R.X + 18.f, R.Y + 16.f, 32.f, Gold); U.Fit(FString::Printf(TEXT("New in the wardrobe: %s"), S->NewHats[0]), R.X + 46.f, R.Y + 16.f, R.W - 50.f, ETipFont::TextBold, 22.f, Gold); }
	U.Pop();
	if (S->PageT < 0.3f) return;
	const int32 Next = L.Number + 1;
	const bool bNext = Next <= BellyLevels::Count && UBellySave::Get()->Open(Next);
	First(S->bGrand ? TipId(TEXT("gnext")) : bNext ? TipId(TEXT("next")) : TipId(TEXT("again")));
	if (S->bGrand)
	{
		if (U.Button(TipId(TEXT("gnext")), Foot.Col(0, 2, 14.f), bOver ? FString(TEXT("Take a bow")) : FString::Printf(TEXT("Next: %s"), *BellyLevels::Get(S->GrandFrom + S->GrandAt).Name), ETipButton::Main, true, bOver ? TEXT("trophy") : TEXT("flag"), 25.f)) Todo.Add([S] { S->NextGrand(); });
		if (U.Button(TipId(TEXT("gquit")), Foot.Col(1, 2, 14.f), FString::Printf(TEXT("Leave the %s"), S->GrandName()), ETipButton::Quiet, !bOver, TEXT("exit"), 25.f)) Todo.Add([S] { S->bGrand = false; S->Open(S->L->Number, EBellyMode::Show); S->Turn(EBellyPage::Title); });
		return;
	}
	if (U.Button(TipId(TEXT("again")), Foot.Col(0, 3, 14.f), TEXT("Again"), bNext ? ETipButton::Quiet : ETipButton::Main, true, TEXT("refresh"), 25.f)) Todo.Add([S] { S->Restart(); });
	if (U.Button(TipId(TEXT("next")), Foot.Col(1, 3, 14.f), bNext ? FString::Printf(TEXT("Next: %s"), *BellyLevels::Get(Next).Name) : FString(TEXT("That was all")), ETipButton::Main, bNext, TEXT("arrow_right"), 22.f)) Todo.Add([this, S, Next] { Chosen = Next; S->Open(Next, EBellyMode::Ready); S->Turn(EBellyPage::Play); });
	if (U.Button(TipId(TEXT("tolevels")), Foot.Col(2, 3, 14.f), TEXT("Circuits"), ETipButton::Quiet, true, TEXT("mountain"), 25.f)) Todo.Add([this, S] { Chosen = S->L->Number; S->Open(S->L->Number, EBellyMode::Show); S->Turn(EBellyPage::Levels); });
}

void SBellyRoot::Help(FTipCanvas& U)
{
	FTipRect R = FTipRect::Mid(U.Size.X * 0.5f, U.Size.Y * 0.5f, 1120.f, 1026.f);
	Sheet(U, R);
	R = R.In(48.f, 32.f);
	FTipRect Head = R.Top(58.f, 14.f);
	U.Text(TEXT("How to belly"), Head.X, Head.Cy(), ETipFont::NumBold, 42.f, White);
	if (U.Button(TipId(TEXT("back")), Head.Right(150.f), TEXT("Back"), ETipButton::Quiet, true, TEXT("arrow_left"))) Todo.Add([this] { Back(); });
	// ---- the one thing that has to be understood
	{
		FTipRect Q = R.Top(206.f, 16.f);
		U.Box(Q, Hex(0x0C2030), 16.f, Fade(Gold, 0.5f), 1.8f);
		Q = Q.In(24.f, 16.f);
		U.Text(TEXT("The hop"), Q.X, Q.Y + 14.f, ETipFont::NumBold, 28.f, Gold);
		const float Y = Q.Y + 108.f, Px = Q.W / 1.74f, X0 = Q.X + 0.24f * Px;          // a second of ice
		for (int32 i = 0; i < 2; ++i)
		{
			const float X = X0 + (i ? 1.18f : 0.30f) * Px;
			U.Box(FTipRect(X - BellySim::WindowEarly * Px, Y - 9.f, (BellySim::WindowEarly + BellySim::WindowLate) * Px, 18.f), Fade(Ice, 0.45f), 9.f);
			U.Box(FTipRect(X - BellySim::PerfectEarly * Px, Y - 9.f, (BellySim::PerfectEarly + BellySim::PerfectLate) * Px, 18.f), Gold, 9.f);
		}
		U.Line(FVector2f(Q.X, Y + 14.f), FVector2f(Q.R(), Y + 14.f), Fade(Ice, 0.6f), 2.f);
		const float Air = FMath::Fmod(Clock * 0.62f, 1.3f), Xa = X0 + Air * Px;
		const float High = Air < 0.30f ? 1.f - FMath::Square(Air / 0.30f) : Air < 1.18f ? 1.f - FMath::Square((Air - 0.74f) / 0.44f) : 0.f;
		U.Disc(FVector2f(Xa, Y - 6.f - High * 62.f), 21.f, Hex(0x15324A), Orange, 2.5f);
		U.Glyph(TEXT("penguin"), Xa, Y - 6.f - High * 62.f, 28.f, White);
		U.Wrap(TEXT("Jump again *the moment you land*: a push. Every one in a row is stronger than the last. *Dead on time* is stronger still. Too early or too late, and the row shrinks or breaks."), FTipRect(Q.X, Q.B() - 46.f, Q.W, 50.f), ETipFont::Text, 19.f, Frost, 0, 1.25f);
	}
	const auto Row = [&](std::initializer_list<const TCHAR*> Names, const TCHAR* What)
	{
		const FTipRect Q = R.Top(52.f, 4.f);
		float X = Q.X;
		for (const TCHAR* K : Names) { const float W = U.KeyWidth(K, 21.f); U.Key(K, X + W * 0.5f, Q.Cy(), 21.f); X += W + 9.f; }
		U.Wrap(What, FTipRect(Q.X + 320.f, Q.Y + 3.f, Q.W - 320.f, Q.H), ETipFont::Text, 20.f, Frost, 0, 1.22f);
	};
	Row({ TEXT("Space") }, TEXT("Hop, and once more as you land. Once: hammering the key breaks the row. In the air your flippers steer, a little."));
	Row({ TEXT("A"), TEXT("D") }, TEXT("Steer. The arrows on the ice are blue where you are fine, yellow where it gets tight, and red where you are about to become scenery."));
	Row({ TEXT("W"), TEXT("S") }, TEXT("Paddle, good for getting going. Brake. *Brake and steer*: you lie on the edge of your belly and go round far tighter. Let go, and you *swish* out of it."));
	Row({ TEXT("Shift") }, TEXT("Beans. Hold it and be somewhere else. The tank fills very slowly, a tin is a third of it, good landings help."));
	Row({ TEXT("C"), TEXT("Mouse") }, TEXT("Who is behind you. Look around."));
	Row({ TEXT("R") }, TEXT("Back to the last checkpoint. Counts as a death. We count everything."));
	Row({ TEXT("Backspace") }, TEXT("The whole race again."));
	Row({ TEXT("Q") }, TEXT("Complain."));
	R.Top(8.f);
	R.Top(U.Wrap(TEXT("Downhill is free speed, uphill takes it back. Barriers cost you some, and the soft snow in front of them a little. Close behind somebody there is less wind. Orange signs show where a *short cut* leaves: it needs speed and nerves, and below it there is mostly air. A *loop* holds whoever is fast, and drops whoever is not."), R, ETipFont::Text, 20.f, Soft, 0, 1.3f) + 10.f);
	R.Top(U.Wrap(TEXT("Gamepad:  [padLS] steer   [padRT] paddle   [padLT] brake, and with [padLS] the edge of the belly   [padA] hop   [padX] or [padRB] beans   [padY] last checkpoint   [padB] complain   [padLB] look back   [padView] start again"), R, ETipFont::Text, 19.f, Soft, 0, 1.55f) + 10.f);
	U.Wrap(TEXT("Penguins, sea and sky: Tip of the Iceberg by lithekevin.   Music: MintoDog.   Shapes of the circuits: \u00A9 OpenStreetMap contributors.   Earth: NASA; its clouds: Solar System Scope, CC BY 4.0."), FTipRect(R.X, R.Y + 4.f, R.W, 44.f), ETipFont::Text, 15.5f, Dim, 0, 1.3f);
}

// ------------------------------------------------------------------------------------------------ while it slides

void SBellyRoot::Tags(FTipCanvas& U)
{
	const ABellyStage* S = Boss();
	struct FTag { const FBellyRacer* Of; FVector2f P; float Far; };
	TArray<FTag, TInlineAllocator<8>> All;
	for (const FBellyRacer& B : S->Others)
	{
		if (!B.bShown || B.bGhost) continue;
		FVector2f At;
		float Far;
		if (!S->Project(B.P * 100.0 + FVector(0, 0, 105), At, Far) || Far < 3.f || Far > 110.f) continue;
		All.Add({ &B, FVector2f((At.X * 0.5f + 0.5f) * U.Size.X, (At.Y * 0.5f + 0.5f) * U.Size.Y - 12.f), Far });
	}
	All.Sort([](const FTag& A, const FTag& B) { return A.Far < B.Far; });
	TArray<FTipRect, TInlineAllocator<8>> Taken;
	for (const FTag& T : All)
	{
		// far away in a bunch only the nearest keeps its name
		const float A = FMath::Clamp((T.Far - 3.f) / 4.f, 0.f, 0.9f) * FMath::Clamp((110.f - T.Far) / 30.f, 0.f, 1.f);
		const FTipRect R = FTipRect::Mid(T.P.X, T.P.Y, U.Width(T.Of->Name, ETipFont::TextBold, 18.f) * 0.8f, 15.f);
		const float Free = U.Ease(TipId(TEXT("tag"), T.Of->Who, T.Of->PlayerId), Taken.ContainsByPredicate([&R](const FTipRect& O) { return O.Hits(R); }) ? 0.f : 1.f, 10.f);
		if (Free > 0.5f) Taken.Add(R);
		U.Text(T.Of->Name, T.P.X, T.P.Y, ETipFont::TextBold, 18.f, Hex(tip::CHAT_COLORS[(size_t)(FMath::Max(0, T.Of->Colour) & 7)], A * Free), 1, 0.f, 2.f, Fade(Rim, A * Free));
	}
}
/** Everybody, and how many seconds they are away */
void SBellyRoot::Standings(FTipCanvas& U, float X, float Y)
{
	const ABellyStage* S = Boss();
	if (S->Ranks.Num() < 2) return;
	const double Mine = S->S.Best, Pace = FMath::Max(14.0, S->S.Run > 5.0 ? S->S.Best / S->S.Run : 25.0);
	for (int32 i = 0; i < S->Ranks.Num() && i < 8; ++i)
	{
		const FBellyRank& Q = S->Ranks[i];
		const FBellyRacer* B = S->Of(Q);
		const bool bMe = Q.Who < 0;
		// whoever wins a place glides there
		const float Yy = Y + U.Ease(TipId(TEXT("rank"), Q.Who), i * 31.f, 9.f);
		const FTipRect R(X, Yy, 262.f, 28.f);
		U.Box(R, bMe ? Hex(0xC24A12, 0.80f) : Shade, 7.f);
		U.Text(FString::FromInt(i + 1), R.X + 18.f, R.Cy(), ETipFont::NumBold, 18.f, i ? White : Gold, 1);
		U.Disc(FVector2f(R.X + 42.f, R.Cy()), 6.5f, Hex(tip::COLORS[(size_t)((bMe ? UTipSettings::Get()->Colour : B ? B->Colour : 0) & 7)]), Fade(White, 0.6f), 1.2f);
		U.Fit(bMe ? UTipSettings::Get()->NiceName() : B ? B->Name : FString(), R.X + 56.f, R.Cy(), 132.f, ETipFont::TextBold, 17.f, White);
		const double Away = (Mine - Q.Way) / Pace;
		const FString Say = Q.bDone ? FString(TEXT("home")) : bMe ? FString() : FString::Printf(TEXT("%+.1f"), Away);
		U.Text(Say, R.R() - 10.f, R.Cy(), ETipFont::Num, 17.f, Q.bDone ? Gold : Away < 0.0 ? Rose : Good, 2);
	}
}

/** How fast, and how many beans are left */
void SBellyRoot::Dial(FTipCanvas& U, float X, float Y)
{
	const ABellyStage* S = Boss();
	const FBellyState& Q = S->S;
	const FVector2f C(X, Y);
	const float V = (float)S->SpeedNow() * 3.6f, K = FMath::Clamp(V / 300.f, 0.f, 1.f), From = -130.f, Long = 260.f;
	const float Jolt = Q.bFart ? FMath::Sin(Clock * 90.f) * 1.6f : 0.f;
	U.Push(C, 1.f + 0.05f * FMath::Max(0.f, 1.f - S->ChainT * 3.f), Jolt);
	U.Cloud(C, 190.f, 190.f, Hex(0x04101A, 0.55f));
	U.Disc(C, 98.f, Hex(0x04101A, 0.55f));
	U.Arc(C, 88.f, From, From + Long, Fade(White, 0.14f), 11.f);
	const FLinearColor Hot = K < 0.45f ? Mix(Ice, Gold, K / 0.45f) : Mix(Gold, Bad, (K - 0.45f) / 0.55f);
	if (K > 0.01f) U.ArcFade(C, 88.f, From, From + Long * K, Ice, Hot, 11.f);
	for (int32 i = 0; i <= 6; ++i)
	{
		const float A = FMath::DegreesToRadians(From + Long * i / 6.f);
		const FVector2f D(FMath::Sin(A), -FMath::Cos(A));
		U.Line(C + D * 74.f, C + D * 81.f, Fade(White, 0.55f), 2.f);
	}
	U.Text(Net1(V), X, Y - 6.f, ETipFont::NumBold, 62.f, White, 1, 0.f, 2.5f);
	U.Text(TEXT("km/h"), X, Y + 34.f, ETipFont::Num, 17.f, Soft, 1);
	// ---- the tank round it
	const float Gas = U.Ease(TipId(TEXT("gas")), Q.Gas, 14.f), Bang = FMath::Max(0.f, 1.f - S->GasT * 2.f);
	const bool bLow = Q.Gas < BellySim::FartLeast;
	const FLinearColor Bean = Q.bFart ? Mix(Hex(0xC8FF5A), Gold, 0.5f + 0.5f * FMath::Sin(Clock * 40.f)) : bLow ? Hex(0x6E8A4A) : Hex(0xA6F03C);
	U.Arc(C, 111.f, From, From + Long, Hex(0x04101A, 0.6f), 15.f);
	if (Gas > 0.01f) U.Arc(C, 111.f, From, From + Long * Gas, Bean, 9.f + 5.f * Bang + (Q.bFart ? 2.f : 0.f));
	{
		const float A = FMath::DegreesToRadians(From + Long * BellySim::FartLeast);
		const FVector2f D(FMath::Sin(A), -FMath::Cos(A));
		U.Line(C + D * 103.f, C + D * 119.f, Fade(White, 0.7f), 2.f);
	}
	U.Pop();
	U.Text(TEXT("BEANS"), X, Y + 82.f, ETipFont::NumBold, 19.f, bLow ? Dim : Bean, 1, 0.f, 2.f);
	if (!bLow && !Q.bFart && Q.Gas > 0.45f && UBellySave::Get()->Deaths < 60) U.Key(S->bPad ? TEXT("padX") : TEXT("Shift"), X, Y + 114.f, 17.f);
}

/** The moment to press: a needle that runs over the landing, where the last press was, and how many were good in a row */
void SBellyRoot::Rhythm(FTipCanvas& U, float X, float Y)
{
	const ABellyStage* S = Boss();
	const FBellyState& Q = S->S;
	const float Px = 640.f, Half = 0.26f * Px;                                  // units for a second
	const bool bAir = !Q.bGround && !Q.bDead, bNear = (bAir && S->Fall < 0.6f) || (Q.bGround && Q.bFresh && Q.Ground < 0.3f) || S->ChainT < 0.8f;
	const float On = U.Ease(TipId(TEXT("beat")), bNear ? 1.f : Q.Chain > 0 ? 0.55f : 0.28f, 14.f);
	U.Veil(On);
	U.Box(FTipRect(X - Half - 8.f, Y - 11.f, Half * 2.f + 16.f, 22.f), Shade, 11.f);
	U.Box(FTipRect(X - BellySim::WindowEarly * Px, Y - 7.f, (BellySim::WindowEarly + BellySim::WindowLate) * Px, 14.f), Fade(Ice, 0.42f), 7.f);
	U.Box(FTipRect(X - BellySim::PerfectEarly * Px, Y - 7.f, (BellySim::PerfectEarly + BellySim::PerfectLate) * Px, 14.f), Fade(Gold, 0.92f), 7.f);
	const float T = bAir ? -S->Fall : Q.bGround && Q.bFresh ? Q.Ground : 9.f;
	if (FMath::Abs(T) < 0.26f) { U.Box(FTipRect::Mid(X + T * Px, Y, 6.f, 34.f), White, 3.f, Rim, 1.5f); }
	else if (bAir && S->Fall < 1.2f) U.Glyph(TEXT("arrow_right"), X - Half + 6.f, Y, 18.f, Fade(White, 0.8f - 0.5f * S->Fall));
	U.Pop();
	if (S->ChainT < 0.9f)
	{
		const float Px1 = X + FMath::Clamp(S->BeatOff, -0.26f, 0.26f) * Px;
		U.Veil(FMath::Clamp((0.9f - S->ChainT) / 0.3f, 0.f, 1.f));
		U.Poly({ FVector2f(Px1, Y + 13.f), FVector2f(Px1 + 8.f, Y + 27.f), FVector2f(Px1 - 8.f, Y + 27.f) }, S->Beat.C);
		U.Pop();
	}
	// ---- what it was
	if (S->Beat.T < 0.85f && !S->Beat.Text.IsEmpty())
	{
		const float Come = FTipCanvas::Back(FMath::Clamp(S->Beat.T / 0.12f, 0.f, 1.f), 2.4f), Gone = FMath::Clamp((0.85f - S->Beat.T) / 0.3f, 0.f, 1.f);
		U.Push(FVector2f(X, Y - 42.f), (0.5f + 0.5f * Come) * S->Beat.Big, 0.f, FVector2f(0.f, -10.f * S->Beat.T), Gone);
		U.Text(S->Beat.Text, X, Y - 42.f, ETipFont::NumBold, 32.f, S->Beat.C, 1, 0.f, 3.f);
		U.Pop();
	}
	// ---- the row
	if (Q.Chain > 0 && !Q.bDead)
	{
		const FLinearColor C = ChainInk(Q.Chain);
		const float Bump = FMath::Max(0.f, 1.f - S->ChainT * 5.f), Rest = Q.bGround ? 1.f - FMath::Clamp(Q.Ground / BellySim::CoolAfter, 0.f, 1.f) : 1.f;
		const float Xx = X + Half + 66.f;
		U.Push(FVector2f(Xx, Y - 8.f), 1.f + 0.35f * Bump + 0.012f * FMath::Min(Q.Chain, 20), -4.f);
		U.Text(FString::Printf(TEXT("x%d"), Q.Chain), Xx, Y - 8.f, ETipFont::NumBold, 50.f, C, 1, 0.f, 3.f);
		U.Pop();
		U.Bar(FTipRect(Xx - 34.f, Y + 24.f, 68.f, 5.f), Rest, C, Shade);
	}
}

/** The co-driver: the next corner from above, how fast one can be there, how far it is, and what to do if one is not that slow */
void SBellyRoot::Pace(FTipCanvas& U, float X, float Y)
{
	const ABellyStage* S = Boss();
	const FBellyState& Q = S->S;
	const float V = (float)S->SpeedNow(), Fast = S->TooFast();
	float Away = 0.f;
	const ABellyStage::FBend* B = S->Mode == EBellyMode::Run && UBellySave::Get()->bPace && !Q.bDead && !Q.bDone && Q.Run > 1.2 ? S->NextBend(Away) : nullptr;
	// a corner that nobody has to do anything about is not worth a word
	const bool bShow = B && Away < FMath::Max(75.f, V * 2.7f) && B->Speed < FMath::Max(52.f, V * 1.12f);
	const float On = U.Ease(TipId(TEXT("pace")), bShow ? 1.f : 0.f, 11.f);
	static const bool bTell = FParse::Param(FCommandLine::Get(), TEXT("bends"));
	if (bTell)
	{
		static FString Was;
		const FString Now = !bShow ? FString(TEXT("nothing")) : FString::Printf(TEXT("%s at %.0f km/h%s"), *B->Name(), B->Speed * 3.6f, Q.bDrift ? TEXT("") : Fast > 1.14f ? TEXT(", BRAKE") : Fast > 1.0f ? TEXT(", and steer") : TEXT(""));
		if (Now != Was) { Was = Now; UE_LOG(LogTip, Display, TEXT("PACE %6.1f s, %5.0f m, %3.0f km/h, corner in %4.0f m: %s"), Q.Run, Q.Way, V * 3.6f, Away, *Now); }
	}
	if (bShow) { Noted.Name = B->Name(); Noted.Shape = B->Shape; Noted.Speed = B->Speed; Noted.Away = Away; }
	if (On < 0.02f || !Noted.Shape.Num()) return;
	// 0 fine, 1 on the edge of the belly, 2 the brake
	const int32 Do = !bShow || Q.bDrift ? 0 : Fast > 1.14f ? 2 : Fast > 1.0f ? 1 : 0;
	const float Warn = U.Ease(TipId(TEXT("pace_do")), (float)Do, 12.f), Blink = Do == 2 ? 0.5f + 0.5f * FMath::Sin(Clock * 19.f) : 0.f;
	const FLinearColor C = Warn < 1.f ? Mix(Ice, Gold, Warn) : Mix(Gold, Bad, Warn - 1.f);
	const FTipRect R = FTipRect::Mid(X, Y, 292.f, 88.f);
	U.Push(R.C(), 0.90f + 0.10f * On + 0.03f * Blink, 0.f, FVector2f(0.f, (1.f - On) * -18.f), On);
	if (Warn > 0.5f) U.Glow(R, Fade(C, 0.30f * FMath::Min(1.f, Warn) + 0.25f * Blink), 18.f, 26.f);
	U.Box(R, Hex(0x07131F, 0.74f), 18.f, Fade(C, 0.75f), 2.f);
	// ---- what it looks like. The part that lies ahead is bright
	const FVector2f M(R.X + 48.f, R.Cy());
	TArray<FVector2f> Way;
	for (const FVector2f& P : Noted.Shape) Way.Add(M + P * 56.f);
	U.Path(Way, Hex(0x04101A, 0.8f), 13.f);
	U.Path(Way, Fade(C, 0.95f), 7.f);
	{
		const FVector2f End = Way.Last(), D = (End - Way[Way.Num() - 3]).GetSafeNormal(), N(-D.Y, D.X);
		U.Poly({ End + D * 11.f, End - D * 4.f + N * 10.5f, End - D * 4.f - N * 10.5f }, C);
	}
	// ---- how fast
	const float Tx = R.X + 98.f;
	const float Nw = U.Text(Net1(FMath::RoundToFloat(Noted.Speed * 3.6f / 5.f) * 5.f), Tx, R.Y + 31.f, ETipFont::NumBold, 44.f, White, 0, 0.f, 2.f);
	U.Text(TEXT("km/h"), Tx + Nw + 8.f, R.Y + 38.f, ETipFont::Num, 18.f, Soft);
	if (Noted.Away > 1.f) U.Text(FString::Printf(TEXT("%d m"), FMath::RoundToInt32(Noted.Away / 5.f) * 5), R.R() - 16.f, R.Y + 24.f, ETipFont::Num, 19.f, Frost, 2);
	if (Do)
	{
		const TCHAR* Key1 = S->bPad ? TEXT("padLT") : TEXT("S");
		const float Kw = U.KeyWidth(Key1, 17.f);
		U.Key(Key1, Tx + Kw * 0.5f, R.Y + 65.f, 17.f);
		U.Text(Do == 2 ? TEXT("BRAKE") : TEXT("AND STEER"), Tx + Kw + 9.f, R.Y + 65.f, ETipFont::NumBold, 23.f, C);
	}
	else U.Text(Noted.Name, Tx, R.Y + 65.f, ETipFont::NumBold, 21.f, Fade(White, 0.85f));
	// ---- how far
	U.Bar(FTipRect(R.X + 20.f, R.B() - 7.f, R.W - 40.f, 3.f), FMath::Clamp(Noted.Away / FMath::Max(75.f, V * 2.7f), 0.f, 1.f), C, Fade(White, 0.12f));
	U.Pop();
}
/** Five red lamps, and then none */
void SBellyRoot::Lights(FTipCanvas& U)
{
	const ABellyStage* S = Boss();
	const bool bReady = S->Mode == EBellyMode::Ready, bGo = S->Mode == EBellyMode::Run && S->ModeT < 1.1f;
	const float Cx = U.Size.X * 0.5f;
	if (!bReady && !bGo) return;
	const float Intro = S->CountLeft() - ABellyStage::LampsLong;
	const float Come = bGo ? FMath::Clamp((1.1f - S->ModeT) / 0.3f, 0.f, 1.f) : 1.f - FMath::Clamp(Intro / 0.4f, 0.f, 1.f);
	if (Come > 0.f)
	{
		const int32 On = S->Lamps();
		U.Push(FVector2f(Cx, 190.f), 1.f, 0.f, FVector2f(0.f, (1.f - Come) * -160.f), Come);
		U.Box(FTipRect::Mid(Cx, 190.f, 470.f, 104.f), Hex(0x05080C, 0.92f), 26.f, Fade(White, 0.16f), 2.f);
		for (int32 i = 0; i < 5; ++i)
		{
			const FVector2f C(Cx + (i - 2) * 86.f, 190.f);
			const bool bRed = i < On;
			const FLinearColor Lamp = bGo ? Good : bRed ? Hex(0xFF2A1F) : Hex(0x2A0E0C);
			if (bGo || bRed) U.Cloud(C, 74.f, 74.f, Fade(Lamp, 0.45f));
			U.Disc(C, 33.f, Lamp, Fade(White, bGo || bRed ? 0.5f : 0.1f), 2.f);
		}
		if (bReady) { U.Rich(S->bPad ? TEXT("[padA] the moment they go out: perfect start") : TEXT("[Space] the moment they go out: perfect start"), Cx, 268.f, ETipFont::TextBold, 22.f, White, 1); }
		U.Pop();
	}
	if (bReady && Intro > 0.35f)
	{
		// ---- on the way round: where we are
		const float K = FMath::Min(FMath::Clamp((ABellyStage::IntroLong - Intro) / 0.35f, 0.f, 1.f), FMath::Clamp((Intro - 0.35f) / 0.35f, 0.f, 1.f));
		const FBellyLevel& L = *S->L;
		const float H = U.Size.Y;
		const FString Name = Caps(L.Name), Below = LapsOf(L) + (S->Hard() < 3 ? FString::Printf(TEXT("   ·   %s"), RivalSay[S->Hard()]) : FString());
		const float Wide = FMath::Max(U.Width(Name, ETipFont::NumBold, 92.f), U.Width(Below, ETipFont::Num, 28.f));
		U.Push(FVector2f(0.f, H - 380.f), 1.f, 0.f, FVector2f((1.f - K) * -140.f, 0.f), K);
		U.Grad(FTipRect(0.f, H - 480.f, 90.f + Wide + 260.f, 212.f), Hex(0x04101A, 0.86f), Hex(0x04101A, 0.f), 0.f, true);
		U.Box(FTipRect(56.f, H - 456.f, 7.f, 164.f), Orange, 3.f);
		U.Text(S->bGrand ? FString::Printf(TEXT("%s   %d / %d"), *Caps(S->GrandName()), S->GrandAt + 1, S->GrandMost) : L.Number > BellyLevels::Easy ? FString::Printf(TEXT("CIRCUIT %d   %s"), L.Number, *Caps(WhereOf(L.World))) : FString::Printf(TEXT("CIRCUIT %d"), L.Number), 86.f, H - 440.f, ETipFont::NumBold, 28.f, Orange);
		U.Text(Name, 84.f, H - 376.f, ETipFont::NumBold, 92.f, White);
		U.Text(Below, 86.f, H - 308.f, ETipFont::Num, 28.f, Frost);		U.Pop();
	}
}

/** Whether the road turns over here, or does so within the next Ahead metres. There the penguin hangs at the lower edge of the picture, just where somebody would speak */
static bool Tumbles(const FBellyLevel& L, const FBellyState& Q, double Ahead)
{
	if (Q.bTurned) return true;
	if (!L.bTurns || Q.Via > 0 || Q.bDead) return false;
	const TArray<FBellyRibbon::FPoint>& P = L.Ribbons[0].Points;
	const int32 N = P.Num();
	for (double D = -12.0; D <= Ahead; D += 5.0) if (P[((int32)FMath::FloorToDouble((Q.Way + D) / L.Lap * N) % N + N) % N].bTurned) return true;
	return false;
}

void SBellyRoot::Hud(FTipCanvas& U)
{
	ABellyStage* S = Boss();
	const FBellyLevel& L = *S->L;
	const FBellyState& Q = S->S;
	const bool bNet = S->Boss->Online(), bRace = S->Ranks.Num() > 1;
	const float Cx = U.Size.X * 0.5f, H = U.Size.Y, W = U.Size.X;
	HintTop = H - 142.f;
	U.Veil(S->Page == EBellyPage::Play ? 1.f : 0.22f);
	const float Intro = S->Mode == EBellyMode::Ready ? FMath::Clamp((S->CountLeft() - ABellyStage::LampsLong) / 0.5f, 0.f, 1.f) : 0.f;
	U.Veil(1.f - Intro);
	const float Run = S->Mode == EBellyMode::Ready ? 0.f : S->Mode == EBellyMode::Done ? S->WonTime : (float)Q.Run;
	// ---- left above: which place
	float Y = 40.f;
	if (bRace)
	{
		const FString Place = BellyWords::Place(S->Place());
		const float Pw = U.Text(Place, 40.f, 78.f, ETipFont::NumBold, 88.f, S->Place() == 1 ? Gold : White, 0, 0.f, 4.f);
		U.Text(FString::Printf(TEXT("/ %d"), S->Field()), 40.f + Pw + 14.f, 96.f, ETipFont::NumBold, 34.f, Soft, 0, 0.f, 3.f);
		Standings(U, 40.f, 138.f);
		Y = 138.f + FMath::Min(8, S->Field()) * 31.f + 26.f;
	}
	U.Text(FString::Printf(TEXT("%d  %s"), L.Number, *L.Name), 40.f, Y, ETipFont::TextBold, 21.f, Frost, 0, 0.f, 2.f);
	if (S->bGrand) U.Text(FString::Printf(TEXT("%s %d / %d"), S->GrandName(), S->GrandAt + 1, S->GrandMost), 40.f, Y + 28.f, ETipFont::Num, 20.f, Orange, 0, 0.f, 2.f);
	if (bNet)
	{
		const ABellyState* G = S->GetWorld()->GetGameState<ABellyState>();
		if (G && G->EndAt > 0.0 && G->Phase == EBellyPhase::Race) U.Text(FString::Printf(TEXT("race ends in %d"), FMath::Max(0, FMath::CeilToInt32(G->EndAt - G->GetServerWorldTimeSeconds()))), 40.f, Y + 28.f, ETipFont::Num, 24.f, Orange, 0, 0.f, 2.f);
	}
	// ---- right above: laps and time
	const float Rx = W - 40.f;
	const int32 Lap = FMath::Clamp((int32)FMath::FloorToDouble(FMath::Max(0.0, Q.Way) / L.Lap) + 1, 1, L.Laps);
	U.Text(L.Laps > 1 ? FString::Printf(TEXT("LAP %d / %d"), Lap, L.Laps) : FString::Printf(TEXT("%d%%"), FMath::Clamp(FMath::FloorToInt32(100.0 * Q.Best / L.Length()), 0, 100)), Rx, 50.f, ETipFont::NumBold, 38.f, White, 2, 0.f, 3.f);
	U.Text(BellyWords::Time(Run), Rx, 96.f, ETipFont::NumBold, 44.f, White, 2, 0.f, 3.f);
	int32 Can = 4;
	for (int32 i = 3; i >= 0; --i) if (Run <= L.Medal[i]) Can = i;
	if (Can < 4) { const FString Until = BellyWords::Time(L.Medal[Can]); U.Text(Until, Rx, 136.f, ETipFont::Num, 21.f, MedalInk[Can], 2, 0.f, 2.f); U.Glyph(TEXT("medal"), Rx - U.Width(Until, ETipFont::Num, 21.f) - 18.f, 136.f, 26.f, MedalInk[Can], 0.f, 0.f, Rim, 2.f); }
	float Ry = 168.f;
	for (int32 i = 0; i < S->LapTimes.Num() && L.Laps > 1; ++i) { U.Text(FString::Printf(TEXT("lap %d   %s"), i + 1, *BellyWords::Time(S->LapTimes[i])), Rx, Ry, ETipFont::Num, 19.f, S->LapTimes[i] <= S->LapBest ? Good : Soft, 2, 0.f, 2.f); Ry += 25.f; }
	U.Text(DeathsOf(Q.Deaths), Rx, Ry + 4.f, ETipFont::Num, 19.f, Q.Deaths ? Rose : Dim, 2, 0.f, 2.f);
	for (int32 f = 0; f < 3; ++f) U.Glyph(TEXT("fish"), Rx - 14.f - f * 32.f, Ry + 36.f, 26.f, (Q.FishGot >> f) & 1 ? Gold : Hex(0x9DB7C9, 0.4f), 0.f, 0.f, Rim, 2.f);
	// ---- below: the map, the moment to press, how fast
	{
		const FTipRect Glass(28.f, H - 270.f, 242.f, 242.f);
		U.Box(Glass, Hex(0x07131F, 0.42f), 30.f, Fade(Ice, 0.16f), 1.4f);
		Circuit(U, Glass.In(12.f), L.Number, 3.2f, true);
	}
	Rhythm(U, Cx, H - 62.f);
	if (S->Page == EBellyPage::Play) Pace(U, Cx, 158.f);
	if (const UTipMusic* M = S->Music(); M && S->Mode == EBellyMode::Run && !S->bAgain && Q.Run < 9.0)
		if (const UTipMusic::FPiece* Piece = M->Find(M->Now()))
		{
			const float T = (float)Q.Run - 1.2f, K = FMath::Min(FMath::Clamp(T / 0.35f, 0.f, 1.f), FMath::Clamp((6.2f - T) / 0.5f, 0.f, 1.f)), My = H - 322.f;
			if (K > 0.f)
			{
				const float Tw = FMath::Max(U.Width(Piece->Title, ETipFont::NumBold, 25.f), U.Width(TEXT("MintoDog"), ETipFont::Num, 18.f));
				U.Push(FVector2f(0.f, My), 1.f, 0.f, FVector2f((1.f - FTipCanvas::Back(K, 1.2f)) * -(Tw + 140.f), 0.f), K);
				U.Box(FTipRect(34.f, My - 32.f, Tw + 92.f, 64.f), Shade, 14.f, Fade(Orange, 0.7f), 1.6f);
				U.Glyph(TEXT("music"), 66.f, My, 34.f, Orange, 0.f, 0.f);
				U.Text(Piece->Title, 96.f, My - 11.f, ETipFont::NumBold, 25.f, White);
				U.Text(TEXT("MintoDog"), 96.f, My + 15.f, ETipFont::Num, 18.f, Soft);
				U.Pop();
			}
		}
	Dial(U, W - 160.f, H - 156.f);
	U.Pop();
	// ---- the clock at an arch
	if (S->SplitT < 2.8f && S->Mode != EBellyMode::Ready)
	{
		const float K = FMath::Min(FMath::Clamp(S->SplitT / 0.16f, 0.f, 1.f), FMath::Clamp((2.8f - S->SplitT) / 0.4f, 0.f, 1.f));
		U.Push(FVector2f(Cx, 76.f), 1.f, 0.f, FVector2f(0.f, (1.f - K) * -40.f), K);
		U.Box(FTipRect::Mid(Cx, 76.f, S->bSplitGap ? 360.f : 210.f, 58.f), Shade, 14.f);
		U.Text(BellyWords::Time(S->SplitAt), S->bSplitGap ? Cx - 162.f : Cx, 76.f, ETipFont::NumBold, 34.f, White, S->bSplitGap ? 0 : 1);
		if (S->bSplitGap) U.Text(BellyWords::Time(S->SplitGap, true), Cx + 162.f, 76.f, ETipFont::NumBold, 34.f, S->SplitGap <= 0.f ? Good : Bad, 2);
		U.Pop();
	}
	else if (S->CornerT < 2.6f && !S->Corner.IsEmpty() && S->Mode == EBellyMode::Run)
	{
		const float K = FMath::Min(FMath::Clamp(S->CornerT / 0.2f, 0.f, 1.f), FMath::Clamp((2.6f - S->CornerT) / 0.4f, 0.f, 1.f));
		const float Wide = U.Width(S->Corner, ETipFont::NumBold, 30.f) + 56.f;
		U.Push(FVector2f(Cx, 70.f), 1.f, 0.f, FVector2f(0.f, (1.f - K) * -24.f), K);
		U.Box(FTipRect::Mid(Cx, 70.f, Wide, 48.f), Shade, 12.f, Fade(Orange, 0.8f), 1.8f);
		U.Text(S->Corner, Cx, 70.f, ETipFont::NumBold, 30.f, White, 1);
		U.Pop();
	}
	// ---- large and short
	if (S->Pop.T < 1.35f)
	{
		const float Come = FTipCanvas::Back(FMath::Clamp(S->Pop.T / 0.16f, 0.f, 1.f), 2.f), Gone = FMath::Clamp((1.35f - S->Pop.T) / 0.35f, 0.f, 1.f), Py = H * 0.265f;
		U.Push(FVector2f(Cx, Py), (0.4f + 0.6f * Come) * S->Pop.Big, -4.f, FVector2f::ZeroVector, Gone);
		U.Text(S->Pop.Text, Cx, Py, ETipFont::NumBold, FMath::Min(74.f, 74.f * 0.72f * W / FMath::Max(1.f, S->Pop.Big * U.Width(S->Pop.Text, ETipFont::NumBold, 74.f))), S->Pop.C, 1, 0.f, 5.f);
		U.Pop();
	}
	if (S->WrongT > 0.9f && FMath::Fmod(Clock, 0.7f) < 0.5f) { U.Glyph(TEXT("refresh"), Cx, H * 0.40f, 90.f, Bad, 0.f, 0.f, Rim, 4.f); U.Text(TEXT("WRONG WAY"), Cx, H * 0.40f + 84.f, ETipFont::NumBold, 54.f, Bad, 1, 0.f, 4.f); }
	Lights(U);
	// ---- the first few times somebody explains it
	const bool bNew = !UBellySave::Get()->Of(1).bDone && L.Number == 1;
	int32 Tries = 0;
	for (int32 i = 1; i <= BellyLevels::Count; ++i) Tries += UBellySave::Get()->Of(i).Tries;
	if (S->Page == EBellyPage::Play && (S->Mode == EBellyMode::Ready || Q.Run < 9.0) && (bNew || Tries <= 3) && !Tumbles(L, Q, 15.0))
	{
		const FString Keys = S->bPad ? TEXT("[padRT] paddle   [padLS] steer   [padLT] brake, or go round tighter   [padA] hop, and again on landing   [padX] beans") : TEXT("[W] paddle   [A] [D] steer   [S] brake, or go round tighter   [Space] hop, and again on landing   [Shift] beans");
		const float Kw = U.Rich(Keys, 0.f, 0.f, ETipFont::TextMid, 20.f, White, 0, false);
		U.Box(FTipRect::Mid(Cx, H - 164.f, Kw + 56.f, 48.f), Shade, 14.f);
		U.Rich(Keys, Cx, H - 164.f, ETipFont::TextMid, 20.f, White, 1);
		HintTop = H - 200.f;
	}
	else if (bNew && S->Mode == EBellyMode::Run && Q.BestChain < 4 && Q.Run > 10.0 && !Q.bDead)
	{
		const FString Hint = FString(S->bPad ? TEXT("[padA]") : TEXT("[Space]")) + (Q.bGround ? TEXT(" hop, then watch the needle") : TEXT(" again when the needle is on gold"));
		const float Kw = U.Rich(Hint, 0.f, 0.f, ETipFont::TextBold, 22.f, White, 0, false);
		U.Box(FTipRect::Mid(Cx, H - 164.f, Kw + 48.f, 46.f), Shade, 14.f, Fade(Gold, 0.7f), 1.6f);
		U.Rich(Hint, Cx, H - 164.f, ETipFont::TextBold, 22.f, White, 1);
		HintTop = H - 198.f;
	}
	if (S->Mode == EBellyMode::Done && bNet) U.Text(TEXT("Home. Now watch the others suffer."), Cx, H * 0.42f, ETipFont::TextBold, 30.f, Frost, 1, 0.f, 2.5f);
	U.Pop();
}

void SBellyRoot::Speech(FTipCanvas& U)
{
	const ABellyStage* S = Boss();
	if (!S->Lines.Num()) return;
	const ABellyStage::FLine& L = S->Lines[0];
	const bool bDrive = S->Page == EBellyPage::Play && S->Mode != EBellyMode::Show;
	// beside the map from the first word on, if the road turns over before the line is over
	if (L.T < SpokenT || L.Text != Spoken) { Spoken = L.Text; AsideT = 0.f; bAside = bDrive && Tumbles(*S->L, S->S, FMath::Max(25.0, S->S.Speed() * L.Long)); }
	else if (bDrive && !bAside && Tumbles(*S->L, S->S, 8.0)) { bAside = true; AsideT = L.T; }
	SpokenT = L.T;
	constexpr float Map = 290.f;
	const float Beside = U.Size.X * 0.5f - 130.f - Map;                // between the map and the penguin
	const bool bLeft = bDrive && bAside && Beside > 330.f, bHigh = bDrive && bAside && !bLeft;
	const float K = FMath::Min(FMath::Clamp((L.T - AsideT) / 0.18f, 0.f, 1.f), FMath::Clamp((L.Long - L.T) / 0.3f, 0.f, 1.f)), W = bLeft ? FMath::Min(560.f, Beside - 52.f) : FMath::Min(bDrive ? 760.f : 900.f, U.Size.X * 0.6f), Px = bDrive ? 24.f : 27.f;
	const float Hh = U.Wrap(L.Text, FTipRect(0.f, 0.f, W, 200.f), ETipFont::TextMid, Px, White, 1, 1.32f, false);
	const float Wide = FMath::Min(W, U.Width(L.Text, ETipFont::TextMid, Px) + 8.f);
	// while racing: above the needle, never in front of the next corner
	const float Top = bLeft ? U.Size.Y - 149.f - (Hh + 22.f) * 0.5f : bHigh ? 232.f : (bDrive ? HintTop : U.Size.Y - 88.f) - Hh - 22.f;
	const FTipRect R(bLeft ? Map : U.Size.X * 0.5f - Wide * 0.5f - 26.f, Top, Wide + 52.f, Hh + 22.f);
	U.Push(R.C(), 0.94f + 0.06f * K, 0.f, FVector2f(0.f, (1.f - K) * 16.f), K * (bDrive ? 0.92f : 1.f));
	U.Box(R, Hex(0x07131F, 0.80f), 16.f, Fade(L.bLoud ? Orange : Ice, 0.5f), 1.6f);
	U.Wrap(L.Text, FTipRect(R.C().X - W * 0.5f, R.Y + 11.f, W, Hh), ETipFont::TextMid, Px, White, 1, 1.32f);
	U.Pop();
}