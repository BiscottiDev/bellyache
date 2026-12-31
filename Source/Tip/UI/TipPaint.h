// The drawing kit of the interface: glass, light, words, symbols, buttons, painted straight onto the screen every frame.
// Everything is laid out on a canvas 1080 units high, so it looks the same at every resolution. All shapes are distance
// fields in one material (Art/shaders/M_Ui.hlsl), all letters are distance fields too: everything may grow, turn and fade.
#pragma once

#include "Anim/TipSpring.h"
#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Layout/Geometry.h"
#include "Rendering/DrawElements.h"
#include "Styling/SlateBrush.h"
#include "Tip.h"

#include <string>

class UMaterialInstanceDynamic;

/** Text: sentences. Label: small headings. Num: numbers and big words. Letter: written by people. Type: the radio */
enum class ETipFont : uint8 { Text, TextMid, TextBold, Label, Num, NumBold, Letter, LetterItalic, LetterBold, Type, TypeBold, Count };

/** Deep-sea glass, frost, and one warm accent */
namespace TipInk
{
	using Tip::Hex;
	inline FLinearColor Fade(FLinearColor C, float A) { C.A *= A; return C; }
	/** Mixes the way the eye expects, not the way light does */
	FLinearColor Mix(const FLinearColor& A, const FLinearColor& B, float K);
	const FLinearColor White(1.f, 1.f, 1.f, 1.f), None(0.f, 0.f, 0.f, 0.f), Black(0.f, 0.f, 0.f, 1.f);
	const FLinearColor Deep = Hex(0x07131F), Sea = Hex(0x0C2030), Shelf = Hex(0x15324A), Line = Hex(0x2B5270);
	const FLinearColor Frost = Hex(0xEAF6FF), Soft = Hex(0x9DB7C9), Dim = Hex(0x5F7F95), Ice = Hex(0x8FE3FF), Blue = Hex(0x39A9E8);
	const FLinearColor Orange = Hex(0xFF7A2F), OrangeDeep = Hex(0xC24A12), Gold = Hex(0xFFD06A), GoldDeep = Hex(0xB07A1E);
	const FLinearColor Good = Hex(0x6FE3A1), Bad = Hex(0xFF5D5D), Violet = Hex(0xB79BFA), Rose = Hex(0xFF9FB0);
	const FLinearColor Paper = Hex(0xF1EADB), PaperShade = Hex(0xB9A98A), Ink = Hex(0x23292F), InkSoft = Hex(0x6B6A63), Stamp = Hex(0xB9331F);
}

struct FTipRect
{
	float X = 0.f, Y = 0.f, W = 0.f, H = 0.f;
	FTipRect() = default;
	FTipRect(float InX, float InY, float InW, float InH) : X(InX), Y(InY), W(InW), H(InH) {}
	static FTipRect Mid(float Cx, float Cy, float W, float H) { return FTipRect(Cx - W * 0.5f, Cy - H * 0.5f, W, H); }
	float R() const { return X + W; }
	float B() const { return Y + H; }
	float Cx() const { return X + W * 0.5f; }
	float Cy() const { return Y + H * 0.5f; }
	FVector2f C() const { return FVector2f(Cx(), Cy()); }
	bool Has(const FVector2f& P) const { return P.X >= X && P.Y >= Y && P.X < X + W && P.Y < Y + H; }
	bool Hits(const FTipRect& O) const { return X < O.R() && O.X < R() && Y < O.B() && O.Y < B(); }
	FTipRect In(float Dx, float Dy) const { return FTipRect(X + Dx, Y + Dy, W - 2 * Dx, H - 2 * Dy); }
	FTipRect In(float D) const { return In(D, D); }
	FTipRect Move(float Dx, float Dy) const { return FTipRect(X + Dx, Y + Dy, W, H); }
	FTipRect Clip(const FTipRect& O) const { const float X0 = FMath::Max(X, O.X), Y0 = FMath::Max(Y, O.Y); return FTipRect(X0, Y0, FMath::Max(0.f, FMath::Min(R(), O.R()) - X0), FMath::Max(0.f, FMath::Min(B(), O.B()) - Y0)); }
	/** Cuts a piece off and returns it */
	FTipRect Top(float S, float Gap = 0.f) { const FTipRect T(X, Y, W, S); Y += S + Gap; H -= S + Gap; return T; }
	FTipRect Bottom(float S, float Gap = 0.f) { const FTipRect T(X, B() - S, W, S); H -= S + Gap; return T; }
	FTipRect Left(float S, float Gap = 0.f) { const FTipRect T(X, Y, S, H); X += S + Gap; W -= S + Gap; return T; }
	FTipRect Right(float S, float Gap = 0.f) { const FTipRect T(R() - S, Y, S, H); W -= S + Gap; return T; }
	/** Number i of n equal parts next to each other */
	FTipRect Col(int32 i, int32 n, float Gap) const { const float S = (W - Gap * (n - 1)) / n; return FTipRect(X + (S + Gap) * i, Y, S, H); }
	FTipRect Row(int32 i, int32 n, float Gap) const { const float S = (H - Gap * (n - 1)) / n; return FTipRect(X, Y + (S + Gap) * i, W, S); }
};

inline uint32 TipId(const TCHAR* Name, int32 A = 0, int32 B = 0) { const uint32 H = HashCombine(HashCombine(GetTypeHash(FStringView(Name)), GetTypeHash(A)), GetTypeHash(B)); return H ? H : 1; }

/** Mouse, stick and everything that has to be remembered from one frame to the next */
struct FTipTouch
{
	FVector2f Mouse = FVector2f(-1000.f, -1000.f);
	bool bActive = false;          // the interface has the mouse
	bool bPad = false;             // a gamepad is in use: Focus counts, not the mouse
	bool bDown = false;            // left button or A
	uint32 Focus = 0;              // what the gamepad has chosen
	uint32 Hot = 0;                // under the mouse, or chosen, found while painting the last frame
	uint32 Held = 0;               // where the press began
	uint32 Clicked = 0;            // valid for one frame
	uint32 Pending = 0;
	uint32 LastHot = 0;
	float HeldFor = 0.f;
	float Wheel = 0.f;
	FVector2f Stick = FVector2f::ZeroVector;      // right stick: scrolls and pans
	uint32 Slider = 0;             // the slider the gamepad is on: left and right move it
	float Nudge = 0.f;
	struct FSpot { uint32 Id; FTipRect R; bool bFocus; };
	TArray<FSpot> Spots, LastSpots;               // everything that can be pressed, in the order of painting
	struct FHeldSpring { FTipSpring S; uint32 Seen = 0; };
	TMap<uint32, FHeldSpring> Springs;
	TMap<uint32, double> Values;
	uint32 Frame = 0;
	const FSpot* Find(uint32 Id) const { return LastSpots.FindByPredicate([Id](const FSpot& S) { return S.Id == Id; }); }
	uint32 Under(const FVector2f& P) const { for (int32 i = Spots.Num() - 1; i >= 0; --i) if (Spots[i].R.Has(P)) return Spots[i].Id; return 0; }
	/** The neighbour in a direction, for the gamepad and the arrow keys */
	uint32 Neighbour(const FVector2f& Dir) const;
	void Forget();
};

enum class ETipButton : uint8 { Main, Quiet, Bare, Buy, Danger, Paper };

/** How things are moved, turned and faded at the moment */
struct FTipXf
{
	FVector2f X = FVector2f(1.f, 0.f), Y = FVector2f(0.f, 1.f), T = FVector2f::ZeroVector;
	float A = 1.f;
	FVector2f At(const FVector2f& P) const { return X * P.X + Y * P.Y + T; }
	FVector2f Dir(const FVector2f& P) const { return X * P.X + Y * P.Y; }
	bool Plain() const { return X.X == 1.f && X.Y == 0.f && Y.X == 0.f && Y.Y == 1.f; }
	float Size() const { return FMath::Sqrt(FMath::Abs(X.X * Y.Y - X.Y * Y.X)); }
	FTipXf Then(const FTipXf& In) const { FTipXf O; O.X = Dir(In.X); O.Y = Dir(In.Y); O.T = At(In.T); O.A = A * In.A; return O; }
};

class TIP_API FTipCanvas
{
public:
	FTipCanvas(FTipTouch& InTouch, const FGeometry& InGeo, FSlateWindowElementList& InOut, int32 InLayer, float InScale, float InTime, float InDt);
	~FTipCanvas() { Flush(); }
	/** Paints what is waiting; returns the topmost layer */
	int32 Flush();

	FTipTouch& Touch;
	float Scale, Time, Dt;
	FVector2f Size;
	/** Blurs what is behind glass. Off on slow computers */
	bool bBlur = true;
	TFunction<void(const TCHAR*, float, float)> Speaker;
	void Sound(const TCHAR* Name, float Volume = 1.f, float Pitch = 1.f) const { if (Speaker) Speaker(Name, Volume, Pitch); }

	// ---- moving, turning, fading everything that follows. Degrees, clockwise
	void Push(const FTipXf& In) { Stack.Add(Now); Now = Now.Then(In); }
	void Push(const FVector2f& Pivot, float Grow, float Turn = 0.f, const FVector2f& Move = FVector2f::ZeroVector, float Alpha = 1.f, float Wide = 1.f, float Lean = 0.f);
	void Veil(float Alpha) { FTipXf F; F.A = Alpha; Push(F); }
	void Pop() { if (Stack.Num()) Now = Stack.Pop(EAllowShrinking::No); }
	const FTipXf& Xf() const { return Now; }

	// ---- shapes
	void Box(const FTipRect& R, const FLinearColor& C, float Radius = 0.f, const FLinearColor& Edge = TipInk::None, float EdgeWidth = 0.f);
	void Frame(const FTipRect& R, const FLinearColor& Edge, float Radius, float Width = 1.5f) { Box(R, TipInk::Fade(Edge, 0.f), Radius, Edge, Width); }
	/** From top to bottom, or from left to right */
	void Grad(const FTipRect& R, const FLinearColor& From, const FLinearColor& To, float Radius = 0.f, bool bAcross = false);
	/** Dark or light that spreads around something */
	void Glow(const FTipRect& R, const FLinearColor& C, float Radius, float Spread);
	void Shadow(const FTipRect& R, float Radius, float Spread = 26.f, float Strength = 0.5f) { Glow(R.Move(0.f, Spread * 0.28f), TipInk::Hex(0x01060B, Strength), Radius, Spread); }
	void Cloud(const FVector2f& C, float Rx, float Ry, const FLinearColor& Colour);
	void Disc(const FVector2f& C, float Radius, const FLinearColor& Colour, const FLinearColor& Edge = TipInk::None, float EdgeWidth = 0.f) { Box(FTipRect::Mid(C.X, C.Y, Radius * 2, Radius * 2), Colour, Radius, Edge, EdgeWidth); }
	/** Light that comes out from behind something. Radius up to 500 */
	void Rays(const FVector2f& C, float Radius, const FLinearColor& Colour);
	void Line(const FVector2f& A, const FVector2f& B, const FLinearColor& C, float Thick = 2.f, float Blur = 0.f);
	void Path(TConstArrayView<FVector2f> P, const FLinearColor& C, float Thick = 2.f);
	void Dashes(const FVector2f& A, const FVector2f& B, const FLinearColor& C, float Thick, float Dash, float Gap, float Shift = 0.f);
	/** Degrees, 0 is up, clockwise */
	void Arc(const FVector2f& C, float Radius, float From, float To, const FLinearColor& Colour, float Thick, float Blur = 0.f);
	void ArcFade(const FVector2f& C, float Radius, float From, float To, const FLinearColor& First, const FLinearColor& Last, float Thick);
	void Ring(const FVector2f& C, float Radius, const FLinearColor& Colour, float Thick, float Blur = 0.f) { Arc(C, Radius, 0.f, 360.f, Colour, Thick, Blur); }
	void Pie(const FVector2f& C, float Radius, float From, float To, const FLinearColor& Colour);
	/** A ring of dashes that may turn. Fill: how much of each dash is there */
	void Ticks(const FVector2f& C, float Radius, int32 Count, float Fill, const FLinearColor& Colour, float Thick, float Turn = 0.f);
	void Stripes(const FTipRect& R, const FLinearColor& A, const FLinearColor& B, float Width, float Radius, float Speed = 0.f);
	/** A light running across: K from 0 to 1 */
	void Shine(const FTipRect& R, float K, const FLinearColor& C, float Radius, float Wide = 40.f);
	void Water(const FTipRect& R, float Full, const FLinearColor& C, const FLinearColor& Light, float Radius);
	void Sheet(const FTipRect& R, const FLinearColor& C, const FLinearColor& Shade, float Radius = 2.f, float Torn = 0.f);
	void Bar(const FTipRect& R, float K, const FLinearColor& Fill, const FLinearColor& Back);
	/** Any filled outline without sharp inward corners */
	void Poly(TConstArrayView<FVector2f> P, const FLinearColor& C);

	// ---- glass. In: 0 not there, 1 there. Freezing and melting happen by themselves
	struct FGlass { float In = 1.f; bool bMelt = false; float Radius = 16.f; float Frost = 0.5f; float Tint = 0.80f; FLinearColor Colour = TipInk::Deep; FLinearColor Rim = TipInk::Ice; float RimAt = 0.75f; bool bSee = true; float Dark = 0.55f; };
	void Glass(const FTipRect& R, const FGlass& G);

	// ---- symbols and pictures
	void Glyph(const TCHAR* Name, float Cx, float Cy, float Px, const FLinearColor& C, float Degrees = 0.f, float Bold = 0.f, const FLinearColor& Around = TipInk::None, float Outline = 0.f, float Halo = 0.f);
	void Glyph(const FString& Name, float Cx, float Cy, float Px, const FLinearColor& C, float Degrees = 0.f) { Glyph(*Name, Cx, Cy, Px, C, Degrees); }
	/** A picture from Art/icons */
	bool Icon(const FString& Name, float Cx, float Cy, float Px, const FLinearColor& Tint = TipInk::White, float Degrees = 0.f);
	void Brush(const FSlateBrush* B, const FTipRect& R, const FLinearColor& Tint = TipInk::White);
	/** Material that gets the usual 0..1 coordinates */
	void Paint(UMaterialInstanceDynamic* M, const FTipRect& R, const FLinearColor& Tint = TipInk::White);

	// ---- words. Y is the middle of the capitals. Align: 0 left, 1 middle, 2 right. All return the width.
	float Text(const FString& S, float X, float Y, ETipFont F, float Px, const FLinearColor& C, int32 Align = 0, float Track = 0.f, float Outline = 0.f, const FLinearColor& OutlineColour = TipInk::Hex(0x04101A, 0.75f));
	float Width(const FString& S, ETipFont F, float Px, float Track = 0.f) const;
	/** Shrinks the letters until the line fits */
	float Fit(const FString& S, float X, float Y, float MaxW, ETipFont F, float Px, const FLinearColor& C, int32 Align = 0, float Track = 0.f);
	/** Small capitals with air between them */
	float Label(const FString& S, float X, float Y, float Px, const FLinearColor& C, int32 Align = 0) { return Text(S.ToUpper(), X, Y, ETipFont::Label, Px, C, Align, 90.f); }
	/** Lines that fit. Returns the height. Y of R is the upper edge. *bold* ~quiet~ [key] {symbol} are understood */
	float Wrap(const FString& S, const FTipRect& R, ETipFont F, float Px, const FLinearColor& C, int32 Align = 0, float Gap = 1.38f, bool bDraw = true, int32 MaxLines = 0);
	/** The same on one line */
	float Rich(const FString& S, float X, float Y, ETipFont F, float Px, const FLinearColor& C, int32 Align = 0, bool bDraw = true);
	/** Digits that roll like a counter. S may hold anything, only the digits turn */
	float Roll(uint32 Id, const FString& S, float X, float Y, ETipFont F, float Px, const FLinearColor& C, int32 Align = 0, float Outline = 0.f);
	/** The gamepad has shapes on its buttons, not letters */
	static inline bool bShapes = false;
	/** A key or a button of the gamepad: padA padB padX padY padLT padRT padLB padRB padLS padRS padMenu padView. Returns the width */
	float Key(const FString& Name, float Cx, float Cy, float Px = 16.f, bool bMeasure = false);
	float KeyWidth(const FString& Name, float Px) { return Key(Name, 0.f, 0.f, Px, true); }

	// ---- things that move by themselves, remembered by number
	float Spring(uint32 Id, float Want, float Hz = 4.f, float Damp = 0.75f, float Start = MAX_flt);
	void Kick(uint32 Id, float Speed);
	float Ease(uint32 Id, float Want, float Rate = 12.f, float Start = MAX_flt);
	/** Remembers a number; returns the one of the last frame */
	double Last(uint32 Id, double Value);
	/** 0..1 for number i of a list that comes into view one after the other. In: seconds since it began */
	static float Stagger(float In, int32 i, float Step = 0.035f, float Long = 0.28f) { const float K = FMath::Clamp((In - i * Step) / Long, 0.f, 1.f); return 1.f - FMath::Cube(1.f - K); }
	/** Goes a little too far and comes back */
	static float Back(float K, float Over = 1.4f) { const float T = FMath::Clamp(K, 0.f, 1.f) - 1.f; return 1.f + T * T * ((Over + 1.f) * T + Over); }

	// ---- touching. Later zones win over earlier ones
	bool Zone(uint32 Id, const FTipRect& R, bool bOn = true, bool bFocus = true);
	bool Hot(uint32 Id) const { return Touch.Hot == Id; }
	bool Down(uint32 Id) const { return Touch.Held == Id && Touch.bDown && Touch.Hot == Id; }
	/** 0..1 while the mouse is over it */
	float Warm(uint32 Id) { return Ease(HashCombine(Id, 0x51u), Hot(Id) ? 1.f : 0.f, 16.f); }
	bool Button(uint32 Id, const FTipRect& R, const FString& Text, ETipButton Style = ETipButton::Quiet, bool bOn = true, const TCHAR* Symbol = nullptr, float Px = 21.f, float Fill = -1.f);
	bool Round(uint32 Id, float Cx, float Cy, float Radius, const TCHAR* Symbol, bool bOn = true, const FLinearColor& C = TipInk::Frost);
	bool Toggle(uint32 Id, const FTipRect& R, bool bValue);
	bool Slider(uint32 Id, const FTipRect& R, float& Value, float Min, float Max, float Step = 0.f);
	/** Everything painted before this no longer reacts */
	void Modal() { Touch.Spots.Reset(); }

	void PushClip(const FTipRect& R);
	void PopClip();
	/** Canvas to pixels of the window */
	FVector2f Px(const FVector2f& P) const { return Base * P + Origin; }
	/** How large the studio's film has to be for a picture of this many units: several grains for every pixel, or the edges have steps */
	int32 Grains(float Units, int32 Most = 1536) const;

private:
	void Quad(int32 Kind, const FVector2f& C, const FVector2f& Ext, const FVector2f& Ax, const FVector2f& H, float Radius, float Edge, float Soft, const FLinearColor& C1, const FLinearColor& C2);
	void Put(int32 Kind, const FVector2f (&At)[4], const FVector2f (&P)[4], const FVector2f& H, float Radius, float Edge, float Soft, const FLinearColor& C1, const FLinearColor& C2);
	enum EGroup { Shapes, Pictures, Words };
	int32 Join(EGroup G, const FTipRect& Bounds);
	void NextSet();
	FTipRect Bounds(const FTipRect& R) const;

	const FGeometry& Geo;
	FSlateWindowElementList& Out;
	int32 Floor;                                    // lowest layer of the present set
	float Base = 1.f;                               // pixels per unit
	FVector2f Origin = FVector2f::ZeroVector;
	FTipXf Now;
	TArray<FTipXf, TInlineAllocator<16>> Stack;
	TArray<FTipRect, TInlineAllocator<8>> Clips;
	TArray<FSlateVertex> V;
	TArray<SlateIndex> I;
	TArray<FTipRect, TInlineAllocator<64>> InPictures, InWords;
	bool bUsed = false;
};

/** Fonts, brushes and the symbol sheet, made once */
class FTipArt
{
public:
	static FTipArt& Get();
	/** Fonts are read now, not in the middle of the first animation that needs them */
	void Warm();
	FSlateFontInfo Font(ETipFont F, float Pixels, float Track = 0.f, float Outline = 0.f, const FLinearColor& OutlineColour = TipInk::Deep);
	const FSlateBrush* Shape();
	const FSlateBrush* Icon(const FString& Name);
	const FSlateBrush* Material(class UMaterialInterface* M);
	int32 Glyph(const FString& Name);
	void Forget();
private:
	TSharedPtr<const FCompositeFont> Fonts[(int32)ETipFont::Count];
	TMap<FString, TSharedPtr<FSlateBrush>> Icons;
	TMap<TWeakObjectPtr<UMaterialInterface>, TSharedPtr<FSlateBrush>> Materials;
	TMap<FString, int32> Glyphs;
	TSharedPtr<FSlateBrush> ShapeBrush;
};

/** Numbers as people read them */
namespace TipSay
{
	FString Money(double V);
	FString Clock(double Seconds);
	FString From(const std::string& S);
	inline FString From(const char* S) { return UTF8_TO_TCHAR(S); }
}
