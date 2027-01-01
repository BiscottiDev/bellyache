// Menus, numbers and insults.
#pragma once

#include "UI/TipPaint.h"
#include "Widgets/SLeafWidget.h"

class ABellyStage;
enum class EBellyPage : uint8;
struct FBellyLevel;

/** A circuit from above, as small as it has to be */
struct FBellyMap
{
	TArray<TArray<FVector2f>> Lines;       // the lap, then the short cuts: -1..1 to all sides
	TArray<float> Up;                      // how high the lap is there, 0..1
	FVector2D Mid = FVector2D::ZeroVector;
	double Far = 1.0, Rise = 0.0, Range = 0.0;     // metres: half of its size; all climbs together; highest above lowest
	void Make(const FBellyLevel& L);
	FVector2f At(const FVector& P) const { return FVector2f((float)((P.Y - Mid.Y) / Far), (float)((Mid.X - P.X) / Far)); }
};

class SBellyRoot : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SBellyRoot) {}
		SLATE_ARGUMENT(TWeakObjectPtr<ABellyStage>, Stage)
	SLATE_END_ARGS()
	void Construct(const FArguments& A);
	void Step(float Dt);
	bool Typing() const { return Field != 0; }
	void Choose(int32 Level) { Chosen = Level; }

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920, 1080); }
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry&, const FSlateRect&, FSlateWindowElementList&, int32, const FWidgetStyle&, bool) const override;
	virtual FReply OnMouseMove(const FGeometry&, const FPointerEvent&) override;
	virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override;
	virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override;
	virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent&) override;
	virtual FReply OnKeyChar(const FGeometry&, const FCharacterEvent&) override;
	virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent&) override;

private:
	ABellyStage* Boss() const { return Stage.Get(); }
	FVector2f Local(const FGeometry& Geo, const FVector2D& Screen) const { return FVector2f(Geo.AbsoluteToLocal(Screen)) / FMath::Max(LastScale, 0.01f); }
	bool Menu() const;
	void Pad();
	/** What the pad would press first on a page that has just opened */
	void First(uint32 Id) { if (bFreshPage) { Touch.Focus = Id; bFreshPage = false; } }
	void Back();
	void Paint(FTipCanvas& U);
	void Sheet(FTipCanvas& U, const FTipRect& R);
	bool Entry(FTipCanvas& U, const TCHAR* Id, const FTipRect& R, const FString& Text, const TCHAR* Glyph, bool bMain = false);
	bool TextField(FTipCanvas& U, uint32 Id, const FTipRect& R, FString& Value, int32 Max, const FString& Hint);
	void StopTyping();
	void MedalAt(FTipCanvas& U, float X, float Y, float Px, int32 Medal);

	void Title(FTipCanvas& U);
	void Levels(FTipCanvas& U);
	void Hats(FTipCanvas& U);
	void Settings(FTipCanvas& U);
	void Net(FTipCanvas& U);
	void Lobby(FTipCanvas& U);
	void Pause(FTipCanvas& U);
	void Result(FTipCanvas& U);
	void Help(FTipCanvas& U);
	void Hud(FTipCanvas& U);
	void Tags(FTipCanvas& U);
	void Speech(FTipCanvas& U);
	void Board(FTipCanvas& U, const FTipRect& R);
	void Standings(FTipCanvas& U, float X, float Y);
	void Dial(FTipCanvas& U, float X, float Y);
	void Rhythm(FTipCanvas& U, float X, float Y);
	void Lights(FTipCanvas& U);
	void Pace(FTipCanvas& U, float X, float Y);
	void Circuit(FTipCanvas& U, const FTipRect& R, int32 Level, float Thick, bool bLive);
	const FBellyMap& MapOf(int32 Level);

	TWeakObjectPtr<ABellyStage> Stage;
	FTipTouch Touch;
	float Clock = 0.f, Dt = 0.016f, LastScale = 1.f, CaretT = 0.f;
	TOptional<bool> MouseWas;
	FVector2f WayWas = FVector2f::ZeroVector;      // where the stick was pushed, and how long until it counts again
	float WayT = 0.f;
	int32 PadsWere = 0, PageWas = -1;
	bool bFreshPage = false;
	float OkAt = -9.f;                     // when somebody pressed last
	TMap<int32, uint32> FocusOf;           // where the pad was on a page that comes back
	uint32 Field = 0;
	FString* FieldText = nullptr;
	int32 FieldMax = 0;
	int32 Chosen = 1;
	int32 WasOf[2] = { 1, 11 };            // the last one chosen among the ten, and among the five for experts
	struct FNoted { FString Name; TArray<FVector2f> Shape; float Speed = 0.f, Away = 0.f; };
	FNoted Noted;                          // the corner the co-driver speaks about, also while the words fade
	float HintTop = 0.f;                   // the upper edge of the hint that is on the screen: whoever speaks stays above it
	FString Spoken;                        // the line that is on the screen, how long it has been, and whether it stands beside the map
	float SpokenT = 0.f, AsideT = 0.f;
	bool bAside = false;
	TMap<int32, FBellyMap> Maps;
	FString Joining, NameNow;
	bool bNameRead = false, bWindowNew = false;
	TArray<TFunction<void()>> Todo;
};
