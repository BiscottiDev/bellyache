#include "UI/TipPaint.h"

#include <string>

#include "Brushes/SlateImageBrush.h"
#include "Core/Upgrades.h"
#include "Engine/FontFace.h"
#include "Engine/Texture2D.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontCache.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/TipSettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rendering/SlateRenderer.h"
#include "View/TipAssets.h"

FLinearColor TipInk::Mix(const FLinearColor& A, const FLinearColor& B, float K)
{
	K = FMath::Clamp(K, 0.f, 1.f);
	auto M = [K](float X, float Y) { const float S = FMath::Lerp(FMath::Pow(FMath::Max(X, 0.f), 1.f / 2.2f), FMath::Pow(FMath::Max(Y, 0.f), 1.f / 2.2f), K); return FMath::Pow(S, 2.2f); };
	return FLinearColor(M(A.R, B.R), M(A.G, B.G), M(A.B, B.B), FMath::Lerp(A.A, B.A, K));
}

// ---------------------------------------------------------------- fonts and brushes

FTipArt& FTipArt::Get() { static FTipArt A; return A; }

void FTipArt::Forget()
{
	Icons.Reset(); Materials.Reset(); ShapeBrush.Reset();
	for (TSharedPtr<const FCompositeFont>& F : Fonts) F.Reset();
}

namespace
{
	/** The game's own letters only know Latin, and names of friends come in every script. Windows has letters for the others */
	void AddScripts(FStandaloneCompositeFont& F, bool bBold)
	{
		const FString Dir = FPlatformMisc::GetEnvironmentVariable(TEXT("WINDIR")) / TEXT("Fonts");
		const auto Fill = [&Dir](FTypeface& To, const TCHAR* File)
		{
			const FString Path = Dir / File;
			if (!FPaths::FileExists(Path)) return false;
			To.Fonts.Emplace_GetRef(FName(TEXT("Regular"))).Font = FFontData(Path, EFontHinting::None, EFontLoadingPolicy::LazyLoad);
			return true;
		};
		const auto Add = [&](const TCHAR* File, std::initializer_list<TPair<int32, int32>> Ranges)
		{
			FCompositeSubFont S;
			if (!Fill(S.Typeface, File)) return;
			for (const TPair<int32, int32>& R : Ranges) S.CharacterRanges.Add(FInt32Range(FInt32RangeBound::Inclusive(R.Key), FInt32RangeBound::Inclusive(R.Value)));
			F.SubTypefaces.Add(MoveTemp(S));
		};
		Add(bBold ? TEXT("seguisb.ttf") : TEXT("segoeui.ttf"), { { 0x0250, 0x02FF }, { 0x0370, 0x06FF }, { 0x10A0, 0x10FF }, { 0x1F00, 0x1FFF } });   // Greek, Cyrillic, Hebrew, Arabic ...
		Add(bBold ? TEXT("msyhbd.ttc") : TEXT("msyh.ttc"), { { 0x2E80, 0x312F }, { 0x3190, 0x9FFF }, { 0xF900, 0xFAFF }, { 0xFE30, 0xFE4F }, { 0xFF00, 0xFFEF } });   // Chinese and Japanese
		Add(bBold ? TEXT("malgunbd.ttf") : TEXT("malgun.ttf"), { { 0x1100, 0x11FF }, { 0x3130, 0x318F }, { 0xAC00, 0xD7AF } });   // Korean
		Add(bBold ? TEXT("leelauib.ttf") : TEXT("leelawui.ttf"), { { 0x0E00, 0x0E7F } });                                          // Thai
		Add(TEXT("Nirmala.ttc"), { { 0x0900, 0x0DFF } });                                                                          // India
		Fill(F.FallbackTypeface.Typeface, TEXT("seguisym.ttf"));                                                                   // stars, hearts, arrows, faces
	}
}

FSlateFontInfo FTipArt::Font(ETipFont F, float Pixels, float Track, float Outline, const FLinearColor& OutlineColour)
{
	static const TCHAR* const Files[(int32)ETipFont::Count] = { TEXT("Barlow_Medium"), TEXT("Barlow_SemiBold"), TEXT("Barlow_Bold"), TEXT("BarlowCondensed_SemiBold"), TEXT("BarlowCondensed_SemiBold"), TEXT("BarlowCondensed_Bold"),
		TEXT("Spectral_Regular"), TEXT("Spectral_Italic"), TEXT("Spectral_SemiBold"), TEXT("CourierPrime_Regular"), TEXT("CourierPrime_Bold") };
	TSharedPtr<const FCompositeFont>& C = Fonts[(int32)F];
	if (!C)
	{
		const FString Name = Files[(int32)F];
		TSharedRef<FStandaloneCompositeFont> New = MakeShared<FStandaloneCompositeFont>();
		if (UFontFace* Face = LoadObject<UFontFace>(nullptr, *FString::Printf(TEXT("/Game/Tip/Fonts/%s.%s"), *Name, *Name))) New->DefaultTypeface.Fonts.Emplace_GetRef(FName(TEXT("Regular"))).Font = FFontData(Face);
		else UE_LOG(LogTip, Error, TEXT("Missing font %s"), *Name);
		AddScripts(*New, Name.Contains(TEXT("Bold")));
		C = New;
	}
	FFontOutlineSettings O;
	if (Outline > 0.f) { O.OutlineSize = FMath::Max(1, FMath::RoundToInt32(Outline)); O.OutlineColor = OutlineColour; }
	FSlateFontInfo Info(C, Pixels * 0.75f, NAME_None, O);
	Info.LetterSpacing = FMath::RoundToInt32(Track);
	return Info;
}

void FTipArt::Warm()
{
	if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer()) return;
	const TSharedRef<FSlateFontMeasure> M = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	for (int32 i = 0; i < (int32)ETipFont::Count; ++i) M->Measure(FStringView(TEXT("Ag 0,$")), Font((ETipFont)i, 22.f, 0.f, 0.f, FLinearColor::Black));
}

const FSlateBrush* FTipArt::Shape()
{
	if (!ShapeBrush)
	{
		ShapeBrush = MakeShared<FSlateBrush>();
		ShapeBrush->SetResourceObject(TipAssets::Mat(TEXT("M_Ui")));
		ShapeBrush->DrawAs = ESlateBrushDrawType::Image;
	}
	return ShapeBrush.Get();
}

const FSlateBrush* FTipArt::Icon(const FString& Name)
{
	if (Name.IsEmpty()) return nullptr;
	if (const TSharedPtr<FSlateBrush>* B = Icons.Find(Name)) return B->Get();
	TSharedPtr<FSlateBrush> B;
	// many things have a symbol but no picture
	Glyph(FString());
	if (UTexture2D* T = TipAssets::Icon(Name, Glyphs.Contains(Name)))
	{
		B = MakeShared<FSlateBrush>();
		B->SetResourceObject(T);
		B->ImageSize = FVector2D(256, 256);
		B->DrawAs = ESlateBrushDrawType::Image;
	}
	Icons.Add(Name, B);
	return B.Get();
}

const FSlateBrush* FTipArt::Material(UMaterialInterface* M)
{
	TSharedPtr<FSlateBrush>& B = Materials.FindOrAdd(M);
	if (!B)
	{
		if (Materials.Num() > 200) for (auto It = Materials.CreateIterator(); It; ++It) if (!It.Key().IsValid()) It.RemoveCurrent();
		TSharedPtr<FSlateBrush> N = MakeShared<FSlateBrush>();
		N->SetResourceObject(M);
		N->DrawAs = ESlateBrushDrawType::Image;
		Materials.Add(M, N);
		return N.Get();
	}
	return B.Get();
}

int32 FTipArt::Glyph(const FString& Name)
{
	if (!Glyphs.Num())
	{
		TArray<FString> L;
		FFileHelper::LoadFileToStringArray(L, *TipAssets::File(TEXT("Data/glyphs.txt")));
		int32 n = 0;
		for (const FString& S : L) if (!S.IsEmpty() && S[0] != ';') Glyphs.Add(S, n++);
		Glyphs.Add(FString(), -1);
	}
	if (const int32* G = Glyphs.Find(Name)) return *G;
	UE_LOG(LogTip, Warning, TEXT("No symbol %s"), *Name);
	Glyphs.Add(Name, -1);
	return -1;
}

// ---------------------------------------------------------------- memory

uint32 FTipTouch::Neighbour(const FVector2f& Dir) const
{
	const FSpot* From = Find(Focus);
	float Best = MAX_flt;
	uint32 Id = 0;
	for (const FSpot& S : LastSpots)
	{
		if (!S.bFocus || S.Id == Focus) continue;
		if (!From) { const float D = S.R.X + S.R.Y * 3.f; if (D < Best) { Best = D; Id = S.Id; } continue; }
		// from edge to edge, so that a wide button above many small ones finds a neighbour
		const FVector2f A = From->R.C(), B = S.R.C();
		const bool bAcross = FMath::Abs(Dir.X) > FMath::Abs(Dir.Y);
		const float Go = bAcross ? (B.X - A.X) * Dir.X : (B.Y - A.Y) * Dir.Y;
		const float Gap = bAcross ? (Dir.X > 0 ? S.R.X - From->R.R() : From->R.X - S.R.R()) : (Dir.Y > 0 ? S.R.Y - From->R.B() : From->R.Y - S.R.B());
		if (Go <= 1.f || Gap < -FMath::Min(bAcross ? S.R.W : S.R.H, bAcross ? From->R.W : From->R.H) * 0.5f) continue;
		const float Side = bAcross ? FMath::Max3(0.f, S.R.Y - From->R.B(), From->R.Y - S.R.B()) : FMath::Max3(0.f, S.R.X - From->R.R(), From->R.X - S.R.R());
		const float Off = bAcross ? FMath::Abs(B.Y - A.Y) : FMath::Abs(B.X - A.X);
		const float D = FMath::Max(Gap, 0.f) + Side * 3.f + Off * 0.12f;
		if (D < Best) { Best = D; Id = S.Id; }
	}
	return Id ? Id : Focus;
}

void FTipTouch::Forget()
{
	if (Springs.Num() > 1500) for (auto It = Springs.CreateIterator(); It; ++It) if (Frame - It.Value().Seen > 600) It.RemoveCurrent();
}

// ---------------------------------------------------------------- canvas

FTipCanvas::FTipCanvas(FTipTouch& InTouch, const FGeometry& InGeo, FSlateWindowElementList& InOut, int32 InLayer, float InScale, float InTime, float InDt)
	: Touch(InTouch), Scale(InScale), Time(InTime), Dt(InDt), Geo(InGeo), Out(InOut), Floor(InLayer)
{
	Size = FVector2f(Geo.GetLocalSize()) / Scale;
	const FSlateRenderTransform& T = Geo.GetAccumulatedRenderTransform();
	Origin = FVector2f(TransformPoint(T, FVector2f::ZeroVector));
	Base = Scale * Geo.Scale;
	V.Reserve(4096);
	I.Reserve(6144);
}

int32 FTipCanvas::Grains(float Units, int32 Most) const
{
	const float Each[] = { 1.25f, 1.7f, 2.4f, 2.8f };
	return FMath::Clamp(FMath::CeilToInt32(Units * Base * Each[UTipSettings::Get()->Level()] / 64.f) * 64, 128, Most);
}

int32 FTipCanvas::Flush()
{
	if (V.Num())
	{
		const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FTipArt::Get().Shape());
		FSlateDrawElement::MakeCustomVerts(Out, Floor, Handle, V, I, nullptr, 0, 0);
		V.Reset();
		I.Reset();
	}
	return Floor + 2;
}

void FTipCanvas::NextSet()
{
	Flush();
	if (bUsed) Floor += 3;
	InPictures.Reset();
	InWords.Reset();
	bUsed = false;
}

// Shapes go below pictures, pictures below words. As long as nothing would end up on the wrong side everything of a kind is
// drawn together; when it would, a new set of three layers begins.
int32 FTipCanvas::Join(EGroup G, const FTipRect& R)
{
	auto Meets = [&R](const TArray<FTipRect, TInlineAllocator<64>>& L) { for (int32 i = L.Num() - 1; i >= 0; --i) if (L[i].Hits(R)) return true; return false; };
	if (G < Words && Meets(InWords)) NextSet();
	else if (G < Pictures && Meets(InPictures)) NextSet();
	bUsed = true;
	if (G == Pictures) InPictures.Add(R);
	if (G == Words) InWords.Add(R);
	return Floor + (int32)G;
}

FTipRect FTipCanvas::Bounds(const FTipRect& R) const
{
	const FVector2f P[4] = { Now.At(FVector2f(R.X, R.Y)), Now.At(FVector2f(R.R(), R.Y)), Now.At(FVector2f(R.X, R.B())), Now.At(FVector2f(R.R(), R.B())) };
	FVector2f A = P[0], B = P[0];
	for (const FVector2f& X : P) { A = FVector2f::Min(A, X); B = FVector2f::Max(B, X); }
	return FTipRect(A.X, A.Y, B.X - A.X, B.Y - A.Y);
}

void FTipCanvas::Push(const FVector2f& Pivot, float Grow, float Turn, const FVector2f& Move, float Alpha, float Wide, float Lean)
{
	FTipXf F;
	float S, C;
	FMath::SinCos(&S, &C, FMath::DegreesToRadians(Turn));
	F.X = FVector2f(C, S) * Grow * Wide;
	F.Y = FVector2f(-S + Lean * C, C + Lean * S) * Grow;
	F.T = Pivot + Move - F.X * Pivot.X - F.Y * Pivot.Y;
	F.A = Alpha;
	Push(F);
}

void FTipCanvas::Put(int32 Kind, const FVector2f (&At)[4], const FVector2f (&P)[4], const FVector2f& H, float Radius, float Edge, float Soft, const FLinearColor& C1, const FLinearColor& C2)
{
	FVector2f Lo = At[0], Hi = At[0];
	for (const FVector2f& X : At) { Lo = FVector2f::Min(Lo, X); Hi = FVector2f::Max(Hi, X); }
	Join(Shapes, FTipRect(Lo.X, Lo.Y, Hi.X - Lo.X, Hi.Y - Lo.Y));
	const FColor A = TipInk::Fade(C1, Now.A).ToFColorSRGB(), B = TipInk::Fade(C2, Now.A).ToFColorSRGB();
	const float P1 = Kind * 4096.f + FMath::Clamp(FMath::RoundToFloat(Radius * 8.f), 0.f, 4095.f);
	const float P2 = FMath::Clamp(FMath::RoundToFloat(Edge * 8.f), 0.f, 255.f) * 1024.f + FMath::Clamp(FMath::RoundToFloat(Soft * 4.f), 0.f, 1023.f);
	const SlateIndex N = (SlateIndex)V.Num();
	for (int32 i = 0; i < 4; ++i)
	{
		FSlateVertex& X = V.AddDefaulted_GetRef();
		X.TexCoords[0] = P[i].X; X.TexCoords[1] = P[i].Y;
		X.TexCoords[2] = H.X; X.TexCoords[3] = H.Y;
		X.MaterialTexCoords = FVector2f(P1, P2);
		X.Position = Px(At[i]);
		X.Color = A;
		X.SecondaryColor = B;
		X.PixelSize[0] = (uint16)((B.R << 8) | B.G);
		X.PixelSize[1] = (uint16)((B.B << 8) | B.A);
	}
	for (const int32 k : { 0, 1, 2, 2, 1, 3 }) I.Add(N + (SlateIndex)k);
}

void FTipCanvas::Quad(int32 Kind, const FVector2f& C, const FVector2f& Ext, const FVector2f& Ax, const FVector2f& H, float Radius, float Edge, float Soft, const FLinearColor& C1, const FLinearColor& C2)
{
	if (Now.A <= 0.002f) return;
	const FVector2f Ay(-Ax.Y, Ax.X);
	const FVector2f P[4] = { FVector2f(-Ext.X, -Ext.Y), FVector2f(Ext.X, -Ext.Y), FVector2f(-Ext.X, Ext.Y), FVector2f(Ext.X, Ext.Y) };
	const FVector2f At[4] = { Now.At(C + Ax * P[0].X + Ay * P[0].Y), Now.At(C + Ax * P[1].X + Ay * P[1].Y), Now.At(C + Ax * P[2].X + Ay * P[2].Y), Now.At(C + Ax * P[3].X + Ay * P[3].Y) };
	Put(Kind, At, P, H, Radius, Edge, Soft, C1, C2);
}

namespace { const FVector2f Right(1.f, 0.f); }

void FTipCanvas::Box(const FTipRect& R, const FLinearColor& C, float Radius, const FLinearColor& Edge, float EdgeWidth)
{
	if (R.W <= 0.f || R.H <= 0.f || (C.A <= 0.f && (EdgeWidth <= 0.f || Edge.A <= 0.f))) return;
	const FVector2f H(R.W * 0.5f, R.H * 0.5f);
	Quad(0, R.C(), H + FVector2f(1.f, 1.f), Right, H, Radius, EdgeWidth, 0.f, C, Edge);
}

void FTipCanvas::Grad(const FTipRect& R, const FLinearColor& From, const FLinearColor& To, float Radius, bool bAcross)
{
	if (R.W <= 0.f || R.H <= 0.f) return;
	const FVector2f H(R.W * 0.5f, R.H * 0.5f);
	Quad(bAcross ? 2 : 1, R.C(), H + FVector2f(1.f, 1.f), Right, H, Radius, 0.f, 0.f, From, To);
}

void FTipCanvas::Glow(const FTipRect& R, const FLinearColor& C, float Radius, float Spread)
{
	const FVector2f H(R.W * 0.5f, R.H * 0.5f);
	Quad(0, R.C(), H + FVector2f(Spread, Spread), Right, H, Radius, 0.f, Spread, C, TipInk::None);
}

void FTipCanvas::Cloud(const FVector2f& C, float Rx, float Ry, const FLinearColor& Colour) { Quad(12, C, FVector2f(Rx, Ry), Right, FVector2f(Rx, Ry), 0.f, 0.f, 0.f, Colour, TipInk::None); }

void FTipCanvas::Rays(const FVector2f& C, float Radius, const FLinearColor& Colour) { Quad(15, C, FVector2f(Radius, Radius), Right, FVector2f(Radius, Radius), Radius, 0.f, 0.f, Colour, TipInk::None); }

void FTipCanvas::Line(const FVector2f& A, const FVector2f& B, const FLinearColor& C, float Thick, float Blur)
{
	const FVector2f D = B - A;
	const float L = D.Size();
	const FVector2f H(L * 0.5f + Thick * 0.5f, Thick * 0.5f);
	Quad(0, (A + B) * 0.5f, H + FVector2f(1.f + Blur, 1.f + Blur), L > 0.001f ? D / L : Right, H, Thick * 0.5f, 0.f, Blur, C, TipInk::None);
}

void FTipCanvas::Path(TConstArrayView<FVector2f> P, const FLinearColor& C, float Thick) { for (int32 i = 1; i < P.Num(); ++i) Line(P[i - 1], P[i], C, Thick); }

void FTipCanvas::Dashes(const FVector2f& A, const FVector2f& B, const FLinearColor& C, float Thick, float Dash, float Gap, float Shift)
{
	const float L = FVector2f::Distance(A, B), Step = FMath::Max(Dash + Gap, 1.f);
	if (L < 0.01f) return;
	const FVector2f D = (B - A) / L;
	for (float s = FMath::Fmod(Shift, Step) - Step; s < L; s += Step)
	{
		const float S0 = FMath::Max(s, 0.f), S1 = FMath::Min(s + Dash, L);
		if (S1 > S0) Line(A + D * S0, A + D * S1, C, Thick);
	}
}

void FTipCanvas::Arc(const FVector2f& C, float Radius, float From, float To, const FLinearColor& Colour, float Thick, float Blur)
{
	const float E = Radius + Thick * 0.5f + 1.f + Blur;
	const float Span = FMath::Abs(To - From);
	if (Span < 0.01f || Colour.A <= 0.f) return;
	Quad(3, C, FVector2f(E, E), Right, FVector2f(FMath::UnwindRadians(FMath::DegreesToRadians((From + To) * 0.5f)), FMath::DegreesToRadians(FMath::Min(Span, 360.f)) * 0.5f), Radius, Thick, Blur, Colour, TipInk::None);
}

void FTipCanvas::ArcFade(const FVector2f& C, float Radius, float From, float To, const FLinearColor& First, const FLinearColor& Last, float Thick)
{
	const float E = Radius + Thick * 0.5f + 1.f;
	Quad(4, C, FVector2f(E, E), Right, FVector2f(FMath::UnwindRadians(FMath::DegreesToRadians((From + To) * 0.5f)), FMath::DegreesToRadians(FMath::Min(FMath::Abs(To - From), 360.f)) * 0.5f), Radius, Thick, 0.f, First, Last);
}

void FTipCanvas::Pie(const FVector2f& C, float Radius, float From, float To, const FLinearColor& Colour)
{
	if (FMath::Abs(To - From) < 0.1f) return;
	Quad(5, C, FVector2f(Radius + 1.f, Radius + 1.f), Right, FVector2f(FMath::UnwindRadians(FMath::DegreesToRadians((From + To) * 0.5f)), FMath::DegreesToRadians(FMath::Min(FMath::Abs(To - From), 360.f)) * 0.5f), Radius, 0.f, 0.f, Colour, TipInk::None);
}

void FTipCanvas::Ticks(const FVector2f& C, float Radius, int32 Count, float Fill, const FLinearColor& Colour, float Thick, float Turn)
{
	const float E = Radius + Thick * 0.5f + 1.f;
	Quad(13, C, FVector2f(E, E), Right, FVector2f(FMath::Frac(-Turn / 360.f * Count + 0.5f), Fill * 0.5f), Radius, Thick, Count / 4.f, Colour, TipInk::None);
}

void FTipCanvas::Stripes(const FTipRect& R, const FLinearColor& A, const FLinearColor& B, float Width_, float Radius, float Speed)
{
	const FVector2f H(R.W * 0.5f, R.H * 0.5f);
	Quad(11, R.C(), H + FVector2f(1.f, 1.f), Right, H, Radius, Speed / 8.f, Width_, A, B);
}

void FTipCanvas::Shine(const FTipRect& R, float K, const FLinearColor& C, float Radius, float Wide)
{
	if (K <= 0.f || K >= 1.f) return;
	const FVector2f H(R.W * 0.5f, R.H * 0.5f);
	Quad(9, R.C(), H, Right, H, Radius, K * 31.875f, Wide, C, TipInk::None);
}

void FTipCanvas::Water(const FTipRect& R, float Full, const FLinearColor& C, const FLinearColor& Light, float Radius)
{
	const FVector2f H(R.W * 0.5f, R.H * 0.5f);
	Quad(14, R.C(), H + FVector2f(1.f, 1.f), Right, H, Radius, FMath::Clamp(Full, 0.f, 1.f) * 31.875f, 0.f, C, Light);
}

void FTipCanvas::Sheet(const FTipRect& R, const FLinearColor& C, const FLinearColor& Shade, float Radius, float Torn)
{
	const FVector2f H(R.W * 0.5f, R.H * 0.5f);
	Quad(10, R.C(), H + FVector2f(1.f, 1.f), Right, H, Radius, Torn, 0.f, C, Shade);
}

void FTipCanvas::Bar(const FTipRect& R, float K, const FLinearColor& Fill, const FLinearColor& Back)
{
	Box(R, Back, R.H * 0.5f);
	K = FMath::Clamp(K, 0.f, 1.f);
	if (K > 0.001f) Box(FTipRect(R.X, R.Y, FMath::Max(R.W * K, FMath::Min(R.H, R.W)), R.H), Fill, R.H * 0.5f);
}

void FTipCanvas::Poly(TConstArrayView<FVector2f> P, const FLinearColor& C)
{
	if (P.Num() < 3 || Now.A <= 0.002f) return;
	// as a fan of triangles in the shape material: a box so large that its edges are never seen
	FVector2f Lo = P[0], Hi = P[0];
	for (const FVector2f& X : P) { const FVector2f A = Now.At(X); if (&X == &P[0]) { Lo = Hi = A; } Lo = FVector2f::Min(Lo, A); Hi = FVector2f::Max(Hi, A); }
	Join(Shapes, FTipRect(Lo.X, Lo.Y, Hi.X - Lo.X, Hi.Y - Lo.Y));
	const FColor A = TipInk::Fade(C, Now.A).ToFColorSRGB();
	const SlateIndex N = (SlateIndex)V.Num();
	for (const FVector2f& X : P)
	{
		FSlateVertex& W = V.AddDefaulted_GetRef();
		W.TexCoords[0] = X.X * 0.01f; W.TexCoords[1] = X.Y * 0.01f;
		W.TexCoords[2] = W.TexCoords[3] = 90000.f;
		W.MaterialTexCoords = FVector2f::ZeroVector;
		W.Position = Px(Now.At(X));
		W.Color = A;
		W.SecondaryColor = FColor(0, 0, 0, 0);
		W.PixelSize[0] = W.PixelSize[1] = 0;
	}
	for (int32 i = 2; i < P.Num(); ++i) { I.Add(N); I.Add(N + (SlateIndex)(i - 1)); I.Add(N + (SlateIndex)i); }
}

void FTipCanvas::Glass(const FTipRect& R, const FGlass& G)
{
	const float K = FMath::Clamp(G.In, 0.f, 1.f), Vis = K * Now.A;
	if (Vis <= 0.002f || R.W < 2.f || R.H < 2.f) return;
	if (G.Dark > 0.f) Shadow(R, G.Radius, 30.f, G.Dark * FMath::Min(1.f, K * 1.4f));
	if (bBlur && G.bSee)
	{
		// the picture so far, out of focus
		const float Strength = 11.f * FMath::Clamp(K * 1.6f, 0.f, 1.f) * Base;
		const FTipRect B = Bounds(R);
		const FVector2f A = Px(FVector2f(B.X, B.Y)), S = FVector2f(B.W, B.H) * Base;
		int32 Kernel = FMath::RoundToInt32(Strength * 3.f), Down = 0;
		if (Kernel > 9) { Down = Kernel >= 64 ? Kernel >= 96 ? 4 : 3 : 2; Kernel /= Down; }
		Kernel = FMath::Clamp(Kernel | 1, 3, 255);
		float Used = FMath::Max(0.5f, Strength);
		int32 Tw = FMath::RoundToInt32(S.X), Th = FMath::RoundToInt32(S.Y);
		if (Down) { Tw = FMath::DivideAndRoundUp(Tw, Down); Th = FMath::DivideAndRoundUp(Th, Down); Used /= Down; }
		if (Tw > 0 && Th > 0 && Strength > 0.4f)
		{
			NextSet();
			const FVector2f E = A + S;
			Out.PushClip(FSlateClippingZone(A, FVector2f(E.X, A.Y), FVector2f(A.X, E.Y), E));
			FSlateDrawElement::MakePostProcessBlur(Out, Floor, FPaintGeometry(A, S, 1.f), FVector4f((float)Kernel, Used, (float)Tw, (float)Th), Down, FVector4f(G.Radius * Base));
			Out.PopClip();
			Floor += 1;
		}
	}
	const FVector2f H(R.W * 0.5f, R.H * 0.5f);
	Quad(G.bMelt ? 8 : 7, R.C(), H + FVector2f(1.f, 1.f), Right, H, G.Radius, G.Frost * 31.875f, (G.bMelt ? 1.f - K : K) * 255.75f, TipInk::Fade(G.Colour, G.Tint), TipInk::Fade(G.Rim, G.RimAt));
}

// ---------------------------------------------------------------- symbols and pictures

void FTipCanvas::Glyph(const TCHAR* Name, float Cx, float Cy, float Pixels, const FLinearColor& C, float Degrees, float Bold, const FLinearColor& Around, float Outline, float Halo)
{
	const int32 G = FTipArt::Get().Glyph(Name);
	if (G < 0 || Now.A <= 0.002f || C.A + Around.A <= 0.f) return;
	// a cell holds 28 units, the symbol itself 24
	const float E = Pixels * 28.f / 24.f * 0.5f;
	const FVector2f U0((G % 16) / 16.f, (G / 16) / 16.f);
	constexpr float D = 1.f / 16.f, T = 0.5f / 2048.f;
	float S, K;
	FMath::SinCos(&S, &K, FMath::DegreesToRadians(Degrees));
	const FVector2f M(Cx, Cy), Ax = FVector2f(K, S) * E, Ay = FVector2f(-S, K) * E;
	const FVector2f At[4] = { Now.At(M - Ax - Ay), Now.At(M + Ax - Ay), Now.At(M - Ax + Ay), Now.At(M + Ax + Ay) };
	const FVector2f P[4] = { U0 + FVector2f(T, T), U0 + FVector2f(D - T, T), U0 + FVector2f(T, D - T), U0 + FVector2f(D - T, D - T) };
	Put(6, At, P, FVector2f(1.f, 1.f), Bold * 10.f, Outline, Halo, C, Around);
}

bool FTipCanvas::Icon(const FString& Name, float Cx, float Cy, float Pixels, const FLinearColor& Tint, float Degrees)
{
	const FSlateBrush* B = FTipArt::Get().Icon(Name);
	if (!B) return false;
	if (Degrees != 0.f) Push(FVector2f(Cx, Cy), 1.f, Degrees);
	Brush(B, FTipRect::Mid(Cx, Cy, Pixels, Pixels), Tint);
	if (Degrees != 0.f) Pop();
	return true;
}

void FTipCanvas::Brush(const FSlateBrush* B, const FTipRect& R, const FLinearColor& Tint)
{
	if (!B || Now.A * Tint.A <= 0.002f || R.W <= 0.f || R.H <= 0.f) return;
	const int32 L = Join(Pictures, Bounds(R));
	const FVector2f At = Px(Now.At(FVector2f(R.X, R.Y)));
	const FMatrix2x2f M(Now.X.X, Now.X.Y, Now.Y.X, Now.Y.Y);
	const FPaintGeometry G(FSlateLayoutTransform(1.f, At), FSlateRenderTransform(M, At), FVector2f(R.W, R.H) * Base, !Now.Plain());
	FSlateDrawElement::MakeBox(Out, L, G, B, ESlateDrawEffect::NoPixelSnapping, TipInk::Fade(Tint, Now.A));
}

void FTipCanvas::Paint(UMaterialInstanceDynamic* M, const FTipRect& R, const FLinearColor& Tint) { if (M) Brush(FTipArt::Get().Material(M), R, Tint); }

// ---------------------------------------------------------------- words

namespace
{
	// from the upper edge of a line down to the middle of its capitals, as a share of the size
	float MiddleOf(ETipFont F)
	{
		switch (F)
		{
		case ETipFont::Letter: case ETipFont::LetterItalic: case ETipFont::LetterBold: return 1.059f - 0.330f;
		case ETipFont::Type: case ETipFont::TypeBold: return 0.781f - 0.290f;
		default: return 1.f - 0.350f;
		}
	}

	// widths are asked for again and again: remembered per font, whole pixel sizes only
	/** Letters with air between them have to be laid out one by one. The engine only knows whole pixels of air, so it lays them out eight times larger */
	constexpr float Fine = 8.f;
	/** Small sentences need the same: with whole pixels some words would run into each other */
	bool Careful(float Pixels, float Track) { return Track != 0.f || Pixels < 30.f; }
	FShapedGlyphSequenceRef Spaced(const FString& S, ETipFont F, float Pixels, float Track, float Outline, const FLinearColor& OutlineColour)
	{
		static TMap<uint64, FShapedGlyphSequencePtr> Known;
		const uint64 Key = ((uint64)GetTypeHash(S) << 32) ^ ((uint64)F << 26) ^ ((uint64)FMath::RoundToInt32(Track) << 14) ^ (uint64)FMath::RoundToInt32(Pixels * 4.f) ^ ((uint64)S.Len() << 20) ^ ((uint64)FMath::RoundToInt32(Outline) << 30);
		if (const FShapedGlyphSequencePtr* K = Known.Find(Key)) if (!(*K)->IsDirty()) return K->ToSharedRef();
		if (Known.Num() > 3000) Known.Reset();
		const FShapedGlyphSequenceRef N = FSlateApplication::Get().GetRenderer()->GetFontCache()->ShapeUnidirectionalText(S, FTipArt::Get().Font(F, Pixels * Fine, Track, Outline * Fine, OutlineColour), 1.f, TextBiDi::ETextDirection::LeftToRight, ETextShapingMethod::KerningOnly);
		Known.Add(Key, N);
		return N;
	}

	float WidthOf(const FString& S, ETipFont F, float Pixels, float Track)
	{
		if (Careful(Pixels, Track)) return Spaced(S, F, Pixels, Track, 0.f, TipInk::Deep)->GetMeasuredWidth() / Fine;
		static TMap<uint64, float> Known;
		const uint64 Key = ((uint64)GetTypeHash(S) << 32) ^ ((uint64)F << 26) ^ ((uint64)FMath::RoundToInt32(Track) << 14) ^ (uint64)FMath::RoundToInt32(Pixels * 4.f) ^ ((uint64)S.Len() << 20);
		if (const float* W = Known.Find(Key)) return *W;
		if (Known.Num() > 6000) Known.Reset();
		const float W = FVector2f(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(FStringView(S), FTipArt::Get().Font(F, Pixels, Track), 1.f)).X;
		Known.Add(Key, W);
		return W;
	}
}

float FTipCanvas::Width(const FString& S, ETipFont F, float Pixels, float Track) const { return S.IsEmpty() ? 0.f : WidthOf(S, F, FMath::Max(1.f, FMath::RoundToFloat(Pixels * Base)), Track) / Base; }

float FTipCanvas::Text(const FString& S, float X, float Y, ETipFont F, float Pixels, const FLinearColor& C, int32 Align, float Track, float Outline, const FLinearColor& OutlineColour)
{
	if (S.IsEmpty()) return 0.f;
	const float P = FMath::Max(1.f, FMath::RoundToFloat(Pixels * Base)), W = WidthOf(S, F, P, Track) / Base;
	if (Now.A * C.A <= 0.002f) return W;
	const float X0 = Align == 1 ? X - W * 0.5f : Align == 2 ? X - W : X, H = P * 1.3f / Base, Y0 = Y - MiddleOf(F) * P / Base;
	const FTipRect R = Bounds(FTipRect(X0, Y0, W, H));
	// what is off the picture costs nothing
	if (R.R() < 0.f || R.B() < 0.f || R.X > Size.X || R.Y > Size.Y) return W;
	const int32 L = Join(Words, R);
	const float O = Outline > 0.f ? FMath::Max(1.f, FMath::RoundToFloat(Outline * Base)) : 0.f;
	FSlateFontInfo Font = FTipArt::Get().Font(F, P, Track, O, TipInk::Fade(OutlineColour, C.A * Now.A));
	const FVector2f At = Px(Now.At(FVector2f(X0, Y0))) - FVector2f(O, O);
	const bool bPlain = Now.Plain();
	const FMatrix2x2f M(Now.X.X, Now.X.Y, Now.Y.X, Now.Y.Y);
	const FPaintGeometry G(FSlateLayoutTransform(1.f, At), FSlateRenderTransform(M, At), FVector2f(W * Base + 8.f + 2 * O, P * 1.6f + 2 * O), !bPlain);
	const float N = 1.f / Fine;
	if (Careful(P, Track)) FSlateDrawElement::MakeShapedText(Out, L, FPaintGeometry(FSlateLayoutTransform(1.f, At), FSlateRenderTransform(FMatrix2x2f(Now.X.X * N, Now.X.Y * N, Now.Y.X * N, Now.Y.Y * N), At), FVector2f(W * Base + 8.f, P * 1.6f) * Fine, true), Spaced(S, F, P, Track, O, OutlineColour), ESlateDrawEffect::NoPixelSnapping, TipInk::Fade(C, Now.A), TipInk::Fade(OutlineColour, C.A * Now.A));
	else FSlateDrawElement::MakeText(Out, L, G, S, Font, ESlateDrawEffect::NoPixelSnapping, TipInk::Fade(C, Now.A));
	return W;
}

float FTipCanvas::Fit(const FString& S, float X, float Y, float MaxW, ETipFont F, float Pixels, const FLinearColor& C, int32 Align, float Track)
{
	float P = Pixels;
	for (int32 i = 0; i < 12 && P > Pixels * 0.5f; ++i)
	{
		const float W = Width(S, F, P, Track);
		if (W <= MaxW) break;
		P *= FMath::Min(0.97f, MaxW / W);
	}
	return Text(S, X, Y, F, P, C, Align, Track);
}

namespace
{
	/** A piece of a line: words in one look, a key or a symbol */
	struct FBit { FString S; uint8 Kind = 0; bool bBold = false, bQuiet = false, bSpace = false; };

	ETipFont Bolder(ETipFont F) { return F == ETipFont::Text ? ETipFont::TextBold : F == ETipFont::Num ? ETipFont::NumBold : F == ETipFont::Letter ? ETipFont::LetterBold : F == ETipFont::Type ? ETipFont::TypeBold : F; }

	void Split(const FString& S, TArray<FBit>& Out)
	{
		bool bBold = false, bQuiet = false, bSpace = false;
		FString Now;
		auto End = [&] { if (!Now.IsEmpty()) { FBit B; B.S = Now; B.bBold = bBold; B.bQuiet = bQuiet; B.bSpace = bSpace; Out.Add(B); Now.Reset(); bSpace = false; } };
		for (int32 i = 0; i < S.Len(); ++i)
		{
			const TCHAR c = S[i];
			if (c == '*') { End(); bBold = !bBold; }
			else if (c == '~') { End(); bQuiet = !bQuiet; }
			else if (c == ' ') { End(); bSpace = true; }
			else if (c == '\n') { End(); FBit B; B.Kind = 3; Out.Add(B); bSpace = false; }
			else if (c == '[' || c == '{')
			{
				const int32 E = S.Find(c == '[' ? TEXT("]") : TEXT("}"), ESearchCase::CaseSensitive, ESearchDir::FromStart, i);
				if (E == INDEX_NONE) { Now += c; continue; }
				End();
				FBit B; B.S = S.Mid(i + 1, E - i - 1); B.Kind = c == '[' ? 1 : 2; B.bSpace = bSpace; Out.Add(B);
				bSpace = false;
				i = E;
			}
			else Now += c;
		}
		End();
	}

	/** Neighbours that look the same become one piece, so that the letters and the air between words sit where the font wants them */
	TArray<FBit> Joined(const TArray<FBit>& B, int32 From, int32 To)
	{
		TArray<FBit> Out;
		for (int32 i = From; i < To; ++i)
		{
			if (Out.Num() && B[i].Kind == 0 && Out.Last().Kind == 0 && Out.Last().bBold == B[i].bBold && Out.Last().bQuiet == B[i].bQuiet) { if (B[i].bSpace) Out.Last().S += TEXT(' '); Out.Last().S += B[i].S; }
			else Out.Add(B[i]);
		}
		if (Out.Num()) Out[0].bSpace = false;
		return Out;
	}

	/** The air between two words. Measured on large letters: whole pixels would be far too coarse */
	float SpaceOf(ETipFont F, float Pixels) { return FMath::Max(0.18f, (WidthOf(TEXT("n n"), F, 128.f, 0.f) - 2.f * WidthOf(TEXT("n"), F, 128.f, 0.f)) / 128.f) * Pixels; }
}

float FTipCanvas::Rich(const FString& S, float X, float Y, ETipFont F, float Pixels, const FLinearColor& C, int32 Align, bool bDraw)
{
	TArray<FBit> Bits;
	Split(S, Bits);
	Bits = Joined(Bits, 0, Bits.Num());
	const float Space = SpaceOf(F, Pixels);
	auto Wide = [&](const FBit& B) { return B.Kind == 1 ? KeyWidth(B.S, Pixels * 0.80f) : B.Kind == 2 ? Pixels * 1.15f : Width(B.S, B.bBold ? Bolder(F) : F, Pixels); };
	float W = 0.f;
	for (const FBit& B : Bits) W += Wide(B) + (B.bSpace ? Space : 0.f);
	if (!bDraw) return W;
	float At = Align == 1 ? X - W * 0.5f : Align == 2 ? X - W : X;
	for (const FBit& B : Bits)
	{
		if (B.bSpace) At += Space;
		const float K = Wide(B);
		if (B.Kind == 1) Key(B.S, At + K * 0.5f, Y, Pixels * 0.80f);
		else if (B.Kind == 2) Glyph(*B.S, At + K * 0.5f, Y, Pixels * 1.1f, C);
		else Text(B.S, At, Y, B.bBold ? Bolder(F) : F, Pixels, B.bQuiet ? TipInk::Fade(C, 0.6f) : C);
		At += K;
	}
	return W;
}

float FTipCanvas::Wrap(const FString& S, const FTipRect& R, ETipFont F, float Pixels, const FLinearColor& C, int32 Align, float Gap, bool bDraw, int32 MaxLines)
{
	TArray<FBit> Bits;
	Split(S, Bits);
	const float Space = SpaceOf(F, Pixels), Step = Pixels * Gap;
	auto Wide = [&](const FBit& B) { return B.Kind == 1 ? KeyWidth(B.S, Pixels * 0.80f) : B.Kind == 2 ? Pixels * 1.15f : B.Kind == 3 ? 0.f : Width(B.S, B.bBold ? Bolder(F) : F, Pixels); };
	TArray<float, TInlineAllocator<64>> Long;
	for (const FBit& B : Bits) Long.Add(Wide(B));
	// where the line that begins with piece i ends: as many as fit; pieces without a space between them stay together
	auto End = [&](int32 i, float Most)
	{
		float W = 0.f;
		int32 E = i;
		while (E < Bits.Num() && Bits[E].Kind != 3)
		{
			int32 G = E + 1;
			float Add = Long[E] + (Bits[E].bSpace && E > i ? Space : 0.f);
			while (G < Bits.Num() && !Bits[G].bSpace && Bits[G].Kind != 3) Add += Long[G++];
			if (E > i && W + Add > Most) break;
			W += Add;
			E = G;
		}
		return E;
	};
	float Most = R.W;
	if (Align == 1 && !MaxLines)
	{
		// lines around a middle should be about the same length, not one long one and a single word below it
		auto Count = [&](float M) { int32 N = 0; for (int32 i = 0; i < Bits.Num(); ++N) { i = End(i, M); if (i < Bits.Num()) i += Bits[i].Kind == 3 ? 1 : 0; } return N; };
		const int32 N = Count(R.W);
		float Lo = R.W * 0.4f;
		if (N > 1) for (int32 k = 0; k < 7; ++k) { const float M = (Lo + Most) * 0.5f; if (Count(M) > N) Lo = M; else Most = M; }
	}
	int32 Lines = 0;
	for (int32 i = 0; i < Bits.Num();)
	{
		float W = 0.f;
		const int32 E = End(i, Most);
		const bool bCut = MaxLines && Lines == MaxLines - 1 && E < Bits.Num();
		if (bDraw)
		{
			const float Y = R.Y + Step * (Lines + 0.5f);
			const TArray<FBit> Line = Joined(Bits, i, E);
			W = 0.f;
			for (const FBit& B : Line) W += Wide(B) + (B.bSpace ? Space : 0.f);
			float At = Align == 1 ? R.Cx() - W * 0.5f : Align == 2 ? R.R() - W : R.X;
			for (const FBit& B : Line)
			{
				if (B.bSpace) At += Space;
				const float K = Wide(B);
				if (B.Kind == 1) Key(B.S, At + K * 0.5f, Y, Pixels * 0.80f);
				else if (B.Kind == 2) Glyph(*B.S, At + K * 0.5f, Y, Pixels * 1.1f, C);
				else Text(B.S, At, Y, B.bBold ? Bolder(F) : F, Pixels, B.bQuiet ? TipInk::Fade(C, 0.6f) : C);
				At += K;
			}
			if (bCut) Text(TEXT("..."), At, Y, F, Pixels, C);
		}
		++Lines;
		if (bCut) break;
		i = E;
		if (i < Bits.Num() && Bits[i].Kind == 3) ++i;
	}
	return Step * Lines;
}

float FTipCanvas::Roll(uint32 Id, const FString& S, float X, float Y, ETipFont F, float Pixels, const FLinearColor& C, int32 Align, float Outline)
{
	const float Digit = Width(TEXT("0"), F, Pixels);
	auto Wide = [&](TCHAR c) { return FChar::IsDigit(c) ? Digit : Width(FString(1, &c), F, Pixels); };
	float W = 0.f;
	for (const TCHAR c : S) W += Wide(c);
	// a longer number pushes its neighbours aside gently
	const float Shown = Spring(HashCombine(Id, 1u), W, 6.f, 1.f, W);
	float At = Align == 1 ? X - Shown * 0.5f : Align == 2 ? X - W : X;
	int32 Dot = S.Len();
	for (int32 i = 0; i < S.Len(); ++i) if (S[i] == '.' || (!FChar::IsDigit(S[i]) && S[i] != ',' && i > 0 && FChar::IsDigit(S[i - 1]))) { Dot = i; break; }
	const float High = Pixels * 0.86f;
	for (int32 i = 0; i < S.Len(); ++i)
	{
		const TCHAR c = S[i];
		const float K = Wide(c);
		if (!FChar::IsDigit(c)) { Text(FString(1, &c), At + K * 0.5f, Y, F, Pixels, C, 1, 0.f, Outline); At += K; continue; }
		// every place has its own wheel; it always turns forward, never faster than the eye likes
		const uint32 Slot = HashCombine(Id, (uint32)(1000 + Dot - i));
		double& Goal = Touch.Values.FindOrAdd(Slot, (double)(c - '0'));
		const int32 Want = c - '0', Is = ((int32)Goal % 10 + 10) % 10;
		if (Want != Is) Goal += (Want - Is + 10) % 10 > 7 && Goal > 10 ? (Want - Is + 10) % 10 - 10 : (Want - Is + 10) % 10;
		if (Goal > 100000.0) Goal -= 99990.0;
		FTipTouch::FHeldSpring& Sp = Touch.Springs.FindOrAdd(HashCombine(Slot, 7u));
		if (!Sp.Seen || Touch.Frame - Sp.Seen > 30 || FMath::Abs(Sp.S.X - Goal) > 14.0) Sp.S.Snap((float)Goal - (Sp.Seen && Touch.Frame - Sp.Seen <= 30 ? 3.f : 0.f));
		Sp.Seen = Touch.Frame;
		const float Pos = Sp.S.Step((float)Goal, 3.4f, 0.82f, Dt), Lo = FMath::FloorToFloat(Pos), Part = Pos - Lo;
		for (int32 k = 0; k < 2; ++k)
		{
			const float O = k - Part;
			const float A = FMath::Square(FMath::Max(0.f, 1.f - FMath::Abs(O) * 1.05f));
			if (A < 0.01f) continue;
			const TCHAR D = (TCHAR)('0' + (((int32)Lo + k) % 10 + 10) % 10);
			if (FMath::Abs(O) < 0.004f) { Text(FString(1, &D), At + K * 0.5f, Y, F, Pixels, C, 1, 0.f, Outline); continue; }
			Push(FVector2f(At + K * 0.5f, Y), FMath::Cos(O * 1.2f), 0.f, FVector2f(0.f, O * High * 0.8f), A, 1.f / FMath::Max(0.35f, FMath::Cos(O * 1.2f)));
			Text(FString(1, &D), At + K * 0.5f, Y, F, Pixels, C, 1, 0.f, Outline);
			Pop();
		}
		At += K;
	}
	return W;
}

float FTipCanvas::Key(const FString& Name, float Cx, float Cy, float Pixels, bool bMeasure)
{
	// mouse buttons and the buttons of a gamepad have their own look
	const float H = Pixels * 1.62f;
	const TCHAR* Mouse = Name == TEXT("LMB") ? TEXT("lmb") : Name == TEXT("RMB") ? TEXT("rmb") : Name == TEXT("MMB") ? TEXT("mmb") : nullptr;
	if (Mouse)
	{
		if (!bMeasure) Glyph(Mouse, Cx, Cy, Pixels * 1.75f, TipInk::Frost);
		return Pixels * 1.55f;
	}
	if (Name.StartsWith(TEXT("D-pad ")))
	{
		// the cross, with the arm that is meant
		const TCHAR c = Name[6];
		const FVector2f Way(c == 'l' ? -1.f : c == 'r' ? 1.f : 0.f, c == 'u' ? -1.f : c == 'd' ? 1.f : 0.f), P(Cx, Cy);
		const float Arm = H * 0.36f, Long = H * 1.14f;
		if (!bMeasure)
		{
			for (const float Grow : { Pixels * 0.16f, 0.f })
			{
				const FLinearColor Tone = Grow > 0.f ? TipInk::Hex(0x04121D, 0.85f) : TipInk::Hex(0xDCEAF3);
				Box(FTipRect::Mid(Cx, Cy, Long + Grow * 2.f, Arm + Grow * 2.f), Tone, Arm * 0.26f + Grow);
				Box(FTipRect::Mid(Cx, Cy, Arm + Grow * 2.f, Long + Grow * 2.f), Tone, Arm * 0.26f + Grow);
			}
			const FVector2f A = P + Way * (Long * 0.5f - Arm * 0.62f);
			Box(FTipRect::Mid(A.X, A.Y, Arm * (Way.X != 0.f ? 1.24f : 1.f), Arm * (Way.Y != 0.f ? 1.24f : 1.f)), TipInk::Orange, Arm * 0.26f);
		}
		return Long + Pixels * 0.2f;
	}
	if (Name.StartsWith(TEXT("pad")) && Name.Len() == 4)
	{
		const TCHAR c = Name[3];
		const FLinearColor L = c == 'A' ? TipInk::Good : c == 'B' ? TipInk::Bad : c == 'X' ? TipInk::Blue : TipInk::Gold;
		if (!bMeasure)
		{
			const FVector2f P(Cx, Cy);
			if (bShapes)
			{
				// cross, circle, square, triangle, in the colours they have always had
				const FLinearColor S = c == 'A' ? TipInk::Hex(0x86B6FF) : c == 'B' ? TipInk::Hex(0xFF7A73) : c == 'X' ? TipInk::Hex(0xF29BD2) : TipInk::Hex(0x63DDB2);
				Disc(P, H * 0.5f, TipInk::Hex(0x0A1420, 0.94f), TipInk::Hex(0xDCEAF3, 0.55f), 1.3f);
				const float K = H * 0.215f, W = FMath::Max(1.6f, H * 0.078f);
				if (c == 'A') { Line(P + FVector2f(-K, -K), P + FVector2f(K, K), S, W); Line(P + FVector2f(K, -K), P + FVector2f(-K, K), S, W); }
				else if (c == 'B') Ring(P, K * 1.18f, S, W);
				else if (c == 'X') Frame(FTipRect::Mid(Cx, Cy, K * 2.1f, K * 2.1f), S, W * 0.4f, W);
				else { const FVector2f T[4] = { P + FVector2f(0.f, -K * 1.35f), P + FVector2f(K * 1.22f, K * 0.78f), P + FVector2f(-K * 1.22f, K * 0.78f), P + FVector2f(0.f, -K * 1.35f) }; for (int32 i = 0; i < 3; ++i) Line(T[i], T[i + 1], S, W); }
				return H;
			}
			Disc(P, H * 0.5f, TipInk::Hex(0x0A1A28, 0.9f), TipInk::Fade(L, 0.85f), 1.4f);
			Text(FString(1, &c), Cx, Cy, ETipFont::TextBold, Pixels * 0.95f, L, 1);
		}
		return H;
	}
	if (Name.StartsWith(TEXT("pad")) && Name.Len() > 4)
	{
		// shoulders, triggers, sticks and the two small ones in the middle: dark, like the pad
		struct FWord { const TCHAR* Name; const TCHAR* Xbox; const TCHAR* Sony; };
		static const FWord Words[] = { { TEXT("padLT"), TEXT("LT"), TEXT("L2") }, { TEXT("padRT"), TEXT("RT"), TEXT("R2") }, { TEXT("padLB"), TEXT("LB"), TEXT("L1") }, { TEXT("padRB"), TEXT("RB"), TEXT("R1") }, { TEXT("padLS"), TEXT("LS"), TEXT("L") }, { TEXT("padRS"), TEXT("RS"), TEXT("R3") }, { TEXT("padMenu"), TEXT("MENU"), TEXT("OPTIONS") }, { TEXT("padView"), TEXT("VIEW"), TEXT("CREATE") } };
		const TCHAR* Say = *Name + 3;
		for (const FWord& W : Words) if (Name == W.Name) Say = bShapes ? W.Sony : W.Xbox;
		const bool bStick = Name == TEXT("padLS") || Name == TEXT("padRS");
		const float W = bStick ? H * 1.06f : FMath::Max(H * 1.2f, Width(Say, ETipFont::TextBold, Pixels * 0.82f) + Pixels * 0.95f);
		if (!bMeasure)
		{
			const FTipRect R = FTipRect::Mid(Cx, Cy, W, bStick ? H * 1.06f : H * 0.94f);
			Box(R, TipInk::Hex(0x0A1420, 0.94f), bStick ? H * 0.53f : Pixels * 0.42f, TipInk::Hex(0xDCEAF3, bStick ? 0.8f : 0.55f), bStick ? 2.f : 1.3f);
			Text(Say, Cx, Cy, ETipFont::TextBold, Pixels * 0.82f, TipInk::Frost, 1);
		}
		return W;
	}
	const float W = FMath::Max(H, Width(Name, ETipFont::TextBold, Pixels * 0.88f) + Pixels * 0.95f);
	if (!bMeasure)
	{
		const FTipRect R = FTipRect::Mid(Cx, Cy, W, H);
		Box(R.Move(0.f, Pixels * 0.13f), TipInk::Hex(0x000408, 0.55f), Pixels * 0.34f);
		Grad(R, TipInk::Hex(0xF4FBFF, 0.96f), TipInk::Hex(0xC6DCE9, 0.96f), Pixels * 0.34f);
		Text(Name, Cx, Cy, ETipFont::TextBold, Pixels * 0.88f, TipInk::Hex(0x0E2434), 1);
	}
	return W;
}

// ---------------------------------------------------------------- moving by itself

float FTipCanvas::Spring(uint32 Id, float Want, float Hz, float Damp, float Start)
{
	FTipTouch::FHeldSpring& S = Touch.Springs.FindOrAdd(Id);
	if (!S.Seen || Touch.Frame - S.Seen > 240) S.S.Snap(Start == MAX_flt ? Want : Start);
	if (S.Seen != Touch.Frame) S.S.Step(Want, Hz, Damp, Dt);
	S.Seen = Touch.Frame;
	return S.S.X;
}

void FTipCanvas::Kick(uint32 Id, float Speed) { Touch.Springs.FindOrAdd(Id).S.Kick(Speed); }

float FTipCanvas::Ease(uint32 Id, float Want, float Rate, float Start)
{
	FTipTouch::FHeldSpring& S = Touch.Springs.FindOrAdd(Id);
	if (!S.Seen || Touch.Frame - S.Seen > 240) S.S.Snap(Start == MAX_flt ? Want : Start);
	if (S.Seen != Touch.Frame) S.S.X += (Want - S.S.X) * Tip::Follow(Rate, Dt);
	S.Seen = Touch.Frame;
	return S.S.X;
}

double FTipCanvas::Last(uint32 Id, double Value)
{
	double& X = Touch.Values.FindOrAdd(Id, Value);
	const double Was = X;
	X = Value;
	return Was;
}

// ---------------------------------------------------------------- touching

bool FTipCanvas::Zone(uint32 Id, const FTipRect& R, bool bOn, bool bFocus)
{
	FTipRect B = Bounds(R);
	if (Clips.Num()) B = B.Clip(Clips.Last());
	if (Touch.bActive && bOn && B.W > 0.f && B.H > 0.f) Touch.Spots.Add({ Id, B, bFocus });
	return Touch.Clicked == Id && bOn;
}

bool FTipCanvas::Button(uint32 Id, const FTipRect& R0, const FString& S, ETipButton Style, bool bOn, const TCHAR* Symbol, float Pixels, float Fill)
{
	using namespace TipInk;
	const bool bClick = Zone(Id, R0, bOn);
	const float W = bOn ? Warm(Id) : 0.f, Press = Spring(HashCombine(Id, 3u), Down(Id) ? 1.f : 0.f, 7.f, 0.55f, 0.f);
	const float Rad = FMath::Min(R0.H * 0.5f, 12.f);
	Push(R0.C(), 1.f + 0.012f * W - 0.035f * Press, 0.f, FVector2f(0.f, 1.5f * Press));
	const FTipRect R = R0;
	FLinearColor Word = Frost;
	if (Style == ETipButton::Main || Style == ETipButton::Danger || Style == ETipButton::Buy)
	{
		const FLinearColor Hi = Style == ETipButton::Main ? Hex(0xFF8F4A) : Style == ETipButton::Danger ? Hex(0xE85A50) : Hex(0xFFDC8A), Lo = Style == ETipButton::Main ? Hex(0xF0621A) : Style == ETipButton::Danger ? Hex(0xB93530) : Hex(0xF2B23E);
		Word = Style == ETipButton::Buy ? Hex(0x2A1B04) : White;
		if (bOn)
		{
			Glow(R, Fade(Lo, 0.20f + 0.30f * W), Rad, 18.f + 8.f * W);
			Grad(R, Mix(Hi, White, 0.14f * W), Mix(Lo, White, 0.08f * W), Rad);
			Box(FTipRect(R.X + Rad * 0.6f, R.Y + 1.2f, R.W - Rad * 1.2f, 1.4f), Hex(0xFFFFFF, 0.45f), 0.7f);
		}
		else
		{
			Box(R, Hex(0x10283A, 0.80f), Rad, Hex(0x5F7F95, 0.45f), 1.2f);
			Word = Soft;
		}
	}
	else if (Style == ETipButton::Paper)
	{
		Box(R, Hex(0x23292F, 0.06f + 0.08f * W), Rad * 0.5f, Hex(0x23292F, 0.55f + 0.4f * W), 1.5f);
		Word = Fade(Ink, bOn ? 1.f : 0.4f);
	}
	else if (Style == ETipButton::Quiet)
	{
		Box(R, Mix(Hex(0x1B3D56, 0.62f), Hex(0x2C5C7E, 0.85f), W), Rad, Hex(0x8FE3FF, 0.22f + 0.45f * W), 1.2f);
		Box(FTipRect(R.X + Rad * 0.6f, R.Y + 1.2f, R.W - Rad * 1.2f, 1.f), Hex(0xFFFFFF, 0.12f + 0.12f * W), 0.5f);
		if (!bOn) Word = Fade(Soft, 0.6f);
	}
	else
	{
		if (W > 0.01f) Box(R, Hex(0x8FE3FF, 0.12f * W), Rad);
		Word = bOn ? Mix(Soft, White, W) : Fade(Dim, 0.7f);
	}
	// how close the money is to the price
	if (Fill >= 0.f && Fill < 1.f) { PushClip(FTipRect(R.X, R.Y, R.W * Fill, R.H)); Box(R, Hex(0xFFD06A, 0.20f), Rad); PopClip(); }
	if (W > 0.f && bOn && Style != ETipButton::Bare) Shine(R, FMath::Min(0.999f, W * 1.02f), Hex(0xFFFFFF, 0.28f * (1.f - W)), Rad, 34.f);
	const float Pic = Symbol ? Pixels * 1.18f : 0.f, Gap = Symbol && !S.IsEmpty() ? Pixels * 0.42f : 0.f, Tw = Rich(S, 0.f, 0.f, ETipFont::TextMid, Pixels, Word, 0, false);
	float X = R.Cx() - (Tw + Pic + Gap) * 0.5f;
	if (Symbol) { Glyph(Symbol, X + Pic * 0.5f, R.Cy(), Pic, Word); X += Pic + Gap; }
	Rich(S, X, R.Cy(), ETipFont::TextMid, Pixels, Word);
	Pop();
	if (bClick) Sound(TEXT("ui_click"));
	return bClick;
}

bool FTipCanvas::Round(uint32 Id, float Cx, float Cy, float Radius, const TCHAR* Symbol, bool bOn, const FLinearColor& C)
{
	using namespace TipInk;
	const bool bClick = Zone(Id, FTipRect::Mid(Cx, Cy, Radius * 2, Radius * 2), bOn);
	const float W = bOn ? Warm(Id) : 0.f, Press = Spring(HashCombine(Id, 3u), Down(Id) ? 1.f : 0.f, 7.f, 0.5f, 0.f);
	Push(FVector2f(Cx, Cy), 1.f + 0.05f * W - 0.10f * Press);
	Disc(FVector2f(Cx, Cy), Radius, Mix(Hex(0x1B3D56, 0.55f), Hex(0x2C5C7E, 0.9f), W), Hex(0x8FE3FF, 0.22f + 0.5f * W), 1.2f);
	Glyph(Symbol, Cx, Cy, Radius * 1.12f, bOn ? Mix(Fade(C, 0.85f), White, W * 0.4f) : Fade(Dim, 0.8f));
	Pop();
	if (bClick) Sound(TEXT("ui_click"));
	return bClick;
}

bool FTipCanvas::Toggle(uint32 Id, const FTipRect& R, bool bValue)
{
	using namespace TipInk;
	const bool bClick = Zone(Id, R);
	const float K = Spring(HashCombine(Id, 5u), bValue ? 1.f : 0.f, 6.f, 0.7f), W = Warm(Id);
	Box(R, Mix(Hex(0x0E2434, 0.9f), Hex(0x2AA7DE, 0.95f), K), R.H * 0.5f, Hex(0x8FE3FF, 0.30f + 0.4f * W), 1.4f);
	Disc(FVector2f(FMath::Lerp(R.X + R.H * 0.5f, R.R() - R.H * 0.5f, K), R.Cy()), R.H * 0.5f - 4.5f + W, Mix(Soft, White, K));
	if (bClick) Sound(bValue ? TEXT("ui_off") : TEXT("ui_toggle"));
	return bClick;
}

bool FTipCanvas::Slider(uint32 Id, const FTipRect& R, float& Value, float Min, float Max, float Step)
{
	using namespace TipInk;
	Zone(Id, R.In(-8.f, -10.f));
	const float Was = Value;
	if (Touch.bDown && Touch.Held == Id && !Touch.bPad)
	{
		const FTipRect B = Bounds(R);
		Value = FMath::Clamp(Min + (Touch.Mouse.X - B.X) / FMath::Max(B.W, 1.f) * (Max - Min), Min, Max);
	}
	if (Touch.bPad && Touch.Focus == Id)
	{
		Touch.Slider = Id;
		if (Touch.Nudge != 0.f) { Value = FMath::Clamp(Value + Touch.Nudge * (Step > 0.f ? Step : (Max - Min) * 0.05f), Min, Max); Touch.Nudge = 0.f; }
	}
	const float K = FMath::Clamp((Value - Min) / FMath::Max(Max - Min, 1e-6f), 0.f, 1.f), W = FMath::Max(Warm(Id), Touch.Held == Id && Touch.bDown ? 1.f : 0.f);
	const float Shown = Spring(HashCombine(Id, 6u), K, 9.f, 0.9f);
	const FTipRect T(R.X, R.Cy() - 3.f, R.W, 6.f);
	Box(T, Hex(0x04101A, 0.8f), 3.f, Hex(0x8FE3FF, 0.18f), 1.f);
	Grad(FTipRect(T.X, T.Y, FMath::Max(6.f, T.W * Shown), T.H), Hex(0x39A9E8), Hex(0x8FE3FF), 3.f, true);
	Glow(FTipRect::Mid(T.X + T.W * Shown, R.Cy(), 18.f, 18.f), Hex(0x8FE3FF, 0.35f * W), 9.f, 14.f);
	Disc(FVector2f(T.X + T.W * Shown, R.Cy()), 9.f + 2.f * W, Frost, Hex(0x39A9E8), 2.f);
	return !FMath::IsNearlyEqual(Was, Value, 1e-5f);
}

void FTipCanvas::PushClip(const FTipRect& R)
{
	FTipRect B = Bounds(R);
	if (Clips.Num()) B = B.Clip(Clips.Last());
	NextSet();
	Clips.Add(B);
	const FVector2f A = Px(FVector2f(B.X, B.Y)), E = Px(FVector2f(B.R(), B.B()));
	Out.PushClip(FSlateClippingZone(A, FVector2f(E.X, A.Y), FVector2f(A.X, E.Y), E));
}

void FTipCanvas::PopClip()
{
	if (!Clips.Num()) return;
	NextSet();
	Clips.Pop();
	Out.PopClip();
}

// ---------------------------------------------------------------- numbers

FString TipSay::From(const std::string& S) { return UTF8_TO_TCHAR(S.c_str()); }
FString TipSay::Money(double V) { return From(tip::money(V)); }
FString TipSay::Clock(double Seconds)
{
	const int32 S = FMath::Max(0, FMath::CeilToInt32(Seconds));
	return S >= 3600 ? FString::Printf(TEXT("%d:%02d:%02d"), S / 3600, S / 60 % 60, S % 60) : FString::Printf(TEXT("%d:%02d"), S / 60, S % 60);
}
