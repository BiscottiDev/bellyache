// What can be heard all the time: the belly on the ice, the wind, whatever one rushes past, and the music.
#include "Belly/BellyStage.h"

#include "Audio/TipMusic.h"
#include "Audio/TipSound.h"
#include "Belly/BellyGame.h"
#include "Game/TipSettings.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Tip.h"
#include "View/TipAssets.h"

using Tip::Follow;
using Tip::Smooth;

namespace
{
	constexpr double Cm = 100.0;
}

/** Everything that stands next to the ice makes a noise when it flies past an ear */
void ABellyStage::BuildPosts()
{
	Posts.Reset();
	Halls.Reset();
	PostWay = -1.0;
	const TArray<FBellyRibbon::FPoint>& P = L->Ribbons[0].Points;
	if (P.Num() < 8) return;
	const double Ds = L->Lap / P.Num();
	// where on the lap it stands; below zero: too far away
	const auto Find = [&](const FVector& At, double Near)
	{
		int32 Best = 0;
		double Least = 1e18;
		for (int32 i = 0; i < P.Num(); i += 2) { const double D = FVector::DistSquared2D(P[i].P, At); if (D < Least) { Least = D; Best = i; } }
		return FMath::Sqrt(Least) > P[Best].Half + Near ? -1.0 : Best * Ds;
	};
	const auto Put = [&](const FVector& At, float Size, double Near) { if (const double Way = Find(At, Near); Way >= 0.0) Posts.Add({ Way, At, Size }); };
	TArray<double> Ribs;
	for (const FBellyLevel::FMark& M : L->Marks)
	{
		if (M.Kind == TEXT("balloon") || M.Kind == TEXT("flyer") || M.Kind == TEXT("yacht") || M.Kind == TEXT("wheel") || M.Kind == TEXT("castle")) continue;
		if (M.Kind == TEXT("rib") || M.Kind == TEXT("bones") || M.Kind == TEXT("pearl") || M.Kind == TEXT("fangs")) { if (const double Way = Find(M.At, 12.0); Way >= 0.0) Ribs.Add(Way); }
		Put(M.At + FVector(0, 0, 2), M.Size, 11.0);
	}
	for (const FBellyLevel::FTree& T : L->Trees) Put(T.At + FVector(0, 0, 2), T.High, 6.5);
	for (int32 i = 0; i < L->Checks.Num(); i += FMath::Max(1, L->Gate)) Put(BellySim::OnWay(*L, L->Checks[i]).C + FVector(0, 0, 4), 12.f, 99.0);
	Posts.Sort([](const FPost& A, const FPost& B) { return A.Way < B.Way; });
	// one after the other: a wood is a rhythm and no wall
	for (int32 i = Posts.Num() - 1; i > 0; --i) if (Posts[i].Way - Posts[i - 1].Way < 6.0) Posts.RemoveAt(Posts[i].Size < Posts[i - 1].Size ? i : i - 1);
	// many ribs close together: one is inside of something
	Ribs.Sort();
	for (const double W : Ribs) { if (Halls.Num() && W - Halls.Last().Y < 18.0) Halls.Last().Y = W; else Halls.Add(FVector2D(W, W)); }
	Halls.RemoveAll([](const FVector2D& H) { return H.Y - H.X < 20.0; });
	UE_LOG(LogTip, Verbose, TEXT("level %d: %d things to rush past, %d halls"), L->Number, Posts.Num(), Halls.Num());
}

/** What the place itself has to say: all the time, and now and then */
void ABellyStage::Ambient(float Dt, bool bShow, bool bQuiet)
{
	const auto Away = [&](double Near, double Far, double Up) { const double A = FMath::FRand() * UE_DOUBLE_TWO_PI, D = FMath::FRandRange(Near, Far); return EyeAt + FVector(FMath::Cos(A) * D, FMath::Sin(A) * D, Up) * Cm; };
	const auto Of = [](double A, double B) { return (float)FMath::FRandRange(A, B); };
	const float K = bShow ? 1.f : 0.62f;
	OddT -= Dt;
	const bool bOdd = OddT <= 0.f && !bQuiet;
	const float Dice = FMath::FRand();
	switch (L->World)
	{
	case EBellyWorld::Cave:
		Sound->Loop(LoopPlace, "amb_cave", 1.9f * K, 0.9f);
		Sound->Loop(LoopSea, "amb_sea", 0.12f, 0.8f);
		if (!bOdd) break;
		OddT = Of(0.35, 1.5);
		if (Dice < 0.84f) Sound->Near(Dice < 0.28f ? "drip_low" : Dice < 0.58f ? "drip" : "drip_high", Of(0.25, 0.75), Of(0.85, 1.15));
		else if (Dice < 0.93f) Sound->Play("crack_far", Away(60.0, 170.0, 35.0), 1.f, Of(0.65, 0.95));
		else if (Dice < 0.98f) Sound->Play("groan", Away(70.0, 170.0, 30.0), 0.7f, Of(0.6, 0.85));
		else Sound->Play("whale_ice", Away(90.0, 200.0, -10.0), 1.f);
		break;
	case EBellyWorld::Fire:
		Sound->Loop(LoopPlace, "amb_heat", 2.3f * K, 0.85f);
		Sound->Loop(LoopDeep, "quake_loop", 0.10f + 0.05f * FMath::PerlinNoise1D((float)SeaClock * 0.4f), 0.55f);
		if (!bOdd) break;
		OddT = Of(2.5, 8.0);
		if (Dice < 0.38f) Sound->Play("boom", Away(120.0, 165.0, 25.0), 1.1f, Of(0.35, 0.55));
		else if (Dice < 0.68f) Sound->Play("vent", Away(25.0, 70.0, 0.0), 0.8f, Of(0.6, 0.9));
		else Sound->Play("ember", Away(20.0, 60.0, 5.0), 1.1f, Of(0.7, 1.1));
		break;
	case EBellyWorld::Deep:
		Sound->Loop(LoopPlace, "amb_under", 0.95f * K);
		if (!bOdd) break;
		OddT = Of(5.0, 13.0);
		if (Dice < 0.62f) Sound->Play("whale", Away(90.0, 320.0, 20.0), 1.f, Of(0.82, 1.08));
		else if (Dice < 0.84f) Sound->Near("jelly_shimmer", 2.2f, Of(0.6, 0.9));
		else Sound->Play("sonar", Away(50.0, 110.0, 10.0), 1.1f, 0.9f);
		break;
	case EBellyWorld::Moon:
		// nothing can be heard there, except for those who talk too much on the radio
		Sound->Loop(LoopPlace, "amb_wind", 0.28f * K, 0.45f);
		if (!bOdd) break;
		OddT = Of(8.0, 19.0);
		Sound->Near("blip", 0.9f, 1.3f);
		Sound->Near("radio", 2.1f, Of(0.95, 1.1), -1, 0.25f);
		Sound->Near("blip", 0.7f, 1.05f, -1, 1.9f);
		break;
	case EBellyWorld::Sky:
		Sound->Loop(LoopPlace, "amb_wind", 1.6f * K, 0.9f + 0.12f * FMath::PerlinNoise1D((float)SeaClock * 0.3f));
		if (!bOdd) break;
		OddT = Of(7.0, 17.0);
		if (Dice < 0.6f) Sound->Play("whale", Away(90.0, 300.0, 40.0), 0.9f, Of(1.05, 1.25));
		else Sound->Near("jelly_shimmer", 2.0f, Of(0.9, 1.35));
		break;
	default:
		Sound->Loop(LoopSea, "amb_sea", bShow ? 0.5f : 0.25f);
		break;
	}
}

void ABellyStage::Listen(float Dt, bool bUnder)
{
	const float Speed = (float)S.Speed();
	const bool bShow = Mode == EBellyMode::Show, bQuiet = Page == EBellyPage::Pause && !Boss->Online(), bIn = !bShow && !bQuiet && !S.bDead;
	const auto Slowly = [&](float& X, float To, float Rate) { X += (To - X) * Follow(Rate, Dt); };
	Slowly(SlideHear, bIn && S.bGround ? FMath::Clamp(Speed / 30.f, 0.f, 1.f) : 0.f, 16.f);
	// on the edge of the belly it carves, along the barrier it complains, in the bank of snow it only sighs
	Slowly(CarveHear, bIn && S.bGround && !S.bSnow && !S.bScrape ? FMath::Clamp(Speed / 26.f, 0.f, 1.f) * BellyEdge(S.V, (float)S.Slip) * (S.bDrift ? 1.f : 0.6f) : 0.f, 14.f);
	Slowly(ScrapeHear, bIn && S.bScrape ? FMath::Clamp(Speed / 26.f, 0.f, 1.f) : 0.f, 20.f);
	Slowly(SnowHear, bIn && S.bSnow ? FMath::Clamp(Speed / 24.f, 0.25f, 1.f) : 0.f, 18.f);
	Slowly(RushHear, bIn ? Smooth(Speed, 8.f, 78.f) : 0.f, 5.f);
	// slow, it is a belly in the snow; fast, it is a blade
	const float Fast = Smooth(Speed, 16.f, 52.f);
	if (SlideHear > 0.02f)
	{
		Sound->Loop(LoopSlide, "slide_loop", SlideHear * (0.9f - 0.45f * Fast), 0.72f + FMath::Min(Speed, 90.f) * 0.0075f);
		if (Fast > 0.02f) Sound->Loop(LoopGlide, "glide_loop", SlideHear * Fast, 0.70f + FMath::Min(Speed, 95.f) * 0.0068f);
	}
	if (CarveHear > 0.02f) Sound->Loop(LoopCarve, "carve_loop", CarveHear, 0.78f + Speed * 0.0048f + 0.14f * FMath::Min(S.DriftT / 1.5f, 1.f));
	if (ScrapeHear > 0.02f) Sound->Loop(LoopScrape, "scrape_loop", ScrapeHear, 0.80f + Speed * 0.0045f);
	if (SnowHear > 0.02f) Sound->Loop(LoopSnow, "snow_loop", SnowHear, 0.85f + Speed * 0.004f);
	// water is thicker than air, and on the moon there is no air. But nobody would believe how fast that is
	const float Thick = L->World == EBellyWorld::Deep ? 0.72f : 1.f;
	if (RushHear > 0.02f) Sound->Loop(LoopRush, "rush_loop", RushHear * RushHear * (S.bGround ? 1.f : 1.25f) * (L->World == EBellyWorld::Moon ? 0.55f : 1.f), (0.74f + Speed * 0.0062f) * Thick);
	if (bIn && S.bFart)
	{
		Sound->Loop(LoopFart, "fart_loop", 1.f, 0.9f + S.FartT * 0.10f + 0.05f * FMath::Sin(S.FartT * 13.f), nullptr, 0.05f, 0.08f);
		Sound->Loop(LoopJet, "jet_loop", 0.45f, 1.15f + S.FartT * 0.08f, nullptr, 0.10f, 0.35f);
	}
	Ambient(Dt, bShow, bQuiet);
	if (L->Storm > 0.2f) Sound->Loop(LoopStorm, "amb_storm", L->Storm * 0.6f);
	// a sky like that hums, if one stands below it for long enough
	if (L->Aurora > 0.f && !bQuiet) if (const float K = (L->World == EBellyWorld::Sky ? 0.55f + 0.45f * Dark() : Smooth(Dark(), 0.45f, 0.95f)) * L->Aurora; K > 0.02f) Sound->Loop(LoopNight, "amb_aurora", K * 1.6f, 1.f, nullptr, 2.f, 2.f);
	const FTribune* Loud = nullptr;
	for (const FTribune& T : Tribunes) if (!Loud || FVector::DistSquared(T.At * Cm, EyeAt) < FVector::DistSquared(Loud->At * Cm, EyeAt)) Loud = &T;
	if (Loud && !bQuiet && FVector::Dist(Loud->At * Cm, EyeAt) < 22000.0) { const FVector At = Loud->At * Cm; Sound->Loop(LoopCrowd, "crowd_loop", 0.35f + 0.65f * Loud->Cheer, 1.f, &At, 0.6f, 0.8f); }

	// ---- whatever one rushes past
	const double Here = FMath::Fmod(FMath::Max(0.0, S.Way), L->Lap);
	double Gone = PostWay < 0.0 ? 0.0 : Here - PostWay;
	if (Gone < -0.5 * L->Lap) Gone += L->Lap;
	PostT -= Dt;
	if (bIn && S.Via == 0 && Speed > 13.f && Gone > 0.0 && Gone < 30.0)
	{
		for (const FPost& P : Posts)
		{
			double D = P.Way - PostWay;
			if (D < 0.0) D += L->Lap;
			if (D <= 0.0 || D > Gone || PostT > 0.f) continue;
			Sound->Play("pass", P.At * Cm, Smooth(Speed, 13.f, 60.f) * FMath::Clamp(P.Size / 9.f, 0.45f, 1.f), (0.72f + Speed * 0.0058f) * (P.Size > 9.f ? 0.86f : 1.06f));
			PostT = 0.075f;
		}
	}
	PostWay = Here;
	// ---- and whoever
	if (bIn) for (FBellyRacer& R : Others)
	{
		if (R.bGhost || !R.bShown) continue;
		const float Lead = (float)(R.Way - S.Way), Rel = (float)FVector::Dist(R.V, S.V);
		if (R.LeadWas * Lead < 0.f && FMath::Abs(Lead) < 5.f && Rel > 3.5f) Sound->Play("pass", R.P * Cm, Smooth(Rel, 3.f, 16.f), 0.95f + Rel * 0.012f);
		R.LeadWas = Lead;
	}
	const bool bHall = !bShow && Halls.ContainsByPredicate([Here](const FVector2D& H) { return Here > H.X - 4.0 && Here < H.Y + 4.0; });
	Sound->Hall = L->World == EBellyWorld::Cave ? (bHall ? 0.36f : 0.20f) : bHall ? 0.30f : L->World == EBellyWorld::Sky ? 0.07f : 0.f;
	Sound->bFishEars = L->World == EBellyWorld::Deep;
	Sound->Veil = 1.f - Cover;
	Sound->Step(EyeAt, bUnder, Dt);
}

/** Which piece, and how much of it. Also while a circuit is being built */
void ABellyStage::Tune(float Dt)
{
	if (!Sound || !Sound->Tunes()) return;
	UTipMusic* M = Sound->Tunes();
	FName Piece = M->Now(), First;
	float Level = 1.f, Dull = 0.f, Thin = 0.f, Fade = 0.8f;
	if (!L || Mode == EBellyMode::Show)
	{
		// between the pages behind the title nothing changes
		if (Page == EBellyPage::Title) Piece = "title";
		else if (Page == EBellyPage::Levels || Page == EBellyPage::Net || Page == EBellyPage::Lobby || Piece != "title") Piece = "menu";
	}
	else if (BuildIn > 0 || (Mode == EBellyMode::Ready && Cover > 0.5f && !bAgain)) {}
	else
	{
		const FName Main(*L->Tune), Last(*(L->Tune + TEXT("_last")));
		if (Mode == EBellyMode::Ready)
		{
			bLastPart = false;
			// the first time the grid has a little tune of its own. Whoever tries again keeps what was playing
			if (bAgain) { Piece = Main; Dull = 0.62f; Level = 0.6f; Fade = 0.35f; }
			else { Piece = Countdown > LampsLong + 0.4f ? FName("grid") : NAME_None; Fade = Piece.IsNone() ? 1.2f : 0.4f; }
		}
		else if (Mode == EBellyMode::Run)
		{
			if (!bLastPart && S.Way >= (L->Laps > 1 ? L->Lap * (L->Laps - 1) : L->Climax > 0.0 ? L->Climax : L->Lap * 0.7)) bLastPart = true;
			Piece = bLastPart ? Last : Main;
			if (bLastPart) First = "final_lap";
			Fade = 0.12f;
			if (S.bDead) { Dull = 0.8f; Level = 0.65f; }
			else if (S.bFart) { Thin = 0.5f; Level = 0.85f; }
		}
		else
		{
			const bool bBest = WonPlace == 1 || (WonPlace == 0 && WonMedal <= 1), bGood = WonPlace == 0 ? WonMedal <= 3 : WonPlace <= 3;
			Piece = bBest ? "best" : bGood ? "good" : "bad";
			First = bBest ? "best_first" : bGood ? "good_first" : "bad_first";
			Fade = 0.08f;
		}
		if (Page == EBellyPage::Pause) { Dull = 0.75f; Level *= 0.55f; }
	}
	DullHear += (Dull - DullHear) * Follow(Dull > DullHear ? 16.f : 5.f, Dt);
	ThinHear += (Thin - ThinHear) * Follow(7.f, Dt);
	Sound->Music(Piece, First, Level, DullHear, ThinHear, Fade);

	// ---- whoever dances needs the beat. It is a line through the time of the world, so that it does not tremble with every buffer
	const double Now = GetWorld()->GetTimeSeconds(), Beats = M->Beats();
	const UTipSettings* T = UTipSettings::Get();
	if (Beats >= 0.0)
	{
		const double Off = Beats - Now * M->Tempo();
		if (FMath::Abs(M->Tempo() - TunePer) > 0.001 || TuneOn < 0.05f) { TunePer = M->Tempo(); TuneOff = Off; }
		else { const double D = Off - TuneOff; TuneOff += (D - 2.0 * FMath::RoundToDouble(D * 0.5)) * Follow(4.f, Dt); }
		TuneOff -= 2.0 * FMath::FloorToDouble(TuneOff * 0.5);
	}
	TuneOn += ((Beats >= 0.0 && T->Swells * T->Volume > 0.02f ? Level * (1.f - Dull) : 0.f) - TuneOn) * Follow(5.f, Dt);
	UKismetMaterialLibrary::SetVectorParameterValue(this, TipAssets::Globals(), "Beat", FLinearColor((float)TuneOff, (float)TunePer, TuneOn, T->bCalm ? 0.f : TuneOn));
}

float ABellyStage::Pulse() const { return TuneOn * FMath::Exp(-4.5f * (float)FMath::Frac(GetWorld()->GetTimeSeconds() * TunePer + TuneOff)); }
