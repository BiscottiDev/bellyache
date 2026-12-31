#include "Belly/BellyWords.h"

#include "Belly/BellySim.h"

namespace
{
	/** Never the same line twice in a row */
	FString Pick(TConstArrayView<const TCHAR*> From)
	{
		static const TCHAR* Last = nullptr;
		int32 i = FMath::RandHelper(From.Num());
		if (From[i] == Last) i = (i + 1) % From.Num();
		Last = From[i];
		return From[i];
	}
}

FString BellyWords::Died(EBellyDeath How, int32 Deaths, double Share, int32 SameSpot)
{
	if (Share > 0.9 && FMath::FRand() < 0.75f)
		return Pick({ TEXT("You could see the finish line. It saw you too. It looked away."), TEXT("So close. History will not remember this."), TEXT("The penguins at the finish have put the cake back in the fridge."), TEXT("That was nearly a story with a happy ending.") });
	if (SameSpot >= 4 && FMath::FRand() < 0.6f)
		return Pick({ TEXT("We are thinking of naming this spot after you."), TEXT("Have you tried not doing that?"), TEXT("You and this spot should see other people."), TEXT("Bold strategy: exactly the same thing again."), TEXT("The ice here has started to recognise your belly."), TEXT("At this point it is a tradition.") });
	if (How == EBellyDeath::Squashed) return Pick({ TEXT("Flat is also a shape."), TEXT("The head sends its regards."), TEXT("You are now a rug."), TEXT("Ancient civilisations warned us about this.") });
	if (How == EBellyDeath::Eaten) return Pick({ TEXT("Rated five stars by a local orca."), TEXT("You were delicious."), TEXT("Nature is beautiful. Mostly from farther away."), TEXT("He says you taste of regret and herring.") });
	if (How == EBellyDeath::Fell && FMath::FRand() < 0.5f) return Pick({ TEXT("Penguins cannot fly. Thank you for checking."), TEXT("Gravity: still undefeated."), TEXT("You had one track."), TEXT("A brave new route. It has no floor.") });
	if (Deaths == 1) return TEXT("Splash. That is one.");
	return Pick({ TEXT("Splash."), TEXT("The sea is cold. The comments will be colder."), TEXT("Gary would have made that. Asleep."), TEXT("Your belly was willing. The rest was not."), TEXT("That was the sea. It is on every side of the track."), TEXT("You did not slip. You were let go."),
		TEXT("Somewhere a seal is laughing."), TEXT("Skill issue. Belly issue. Bit of both."), TEXT("The fish have started to charge you rent."), TEXT("Nobody saw that. Except the replay."), TEXT("Try steering. It is included in the price."),
		TEXT("Water: 1. Penguin, a water bird: 0."), TEXT("Blame the keyboard. We will nod."), TEXT("An elegant dive. Wrong sport."), TEXT("Your mother says hello. She has seen it."), TEXT("Deep breath. Not that deep. You are under water.") });
}

FString BellyWords::Won(int32 Medal, int32 Deaths)
{
	if (Deaths == 0 && Medal <= 1) return Pick({ TEXT("No deaths. Who are you, and what have you done with the player?"), TEXT("Flawless. We are going to make the next one harder.") });
	if (Deaths >= 50) return Pick({ TEXT("You did it! Your family can come back into the room now."), TEXT("Victory. It took a while, but so did the ice age.") });
	switch (Medal)
	{
	case 0: return Pick({ TEXT("Platinum. Your belly should be in a museum."), TEXT("Platinum! Sir Slidealot is checking the rule book.") });
	case 1: return Pick({ TEXT("Gold. Now do it for real."), TEXT("Gold! The belly of a champion.") });
	case 2: return Pick({ TEXT("Silver. The first of the losers, but shiny."), TEXT("Silver. Brenda has silver on her fridge. Under the fridge.") });
	case 3: return Pick({ TEXT("Bronze. It is like gold, but honest."), TEXT("Bronze! You were definitely also there.") });
	default: return Pick({ TEXT("You arrived. That is all we can say in public."), TEXT("No medal, but we have found a biscuit."), TEXT("Finished! Archaeologists have dated your start to last spring.") });
	}
}

FString BellyWords::Bonk() { return Pick({ TEXT("Bonk."), TEXT("That was a wall."), TEXT("Solid work. Mostly the wall."), TEXT("Found it.") }); }
FString BellyWords::Perfect() { return Pick({ TEXT("PERFECT BELLY"), TEXT("BOING!"), TEXT("MAXIMUM WOBBLE"), TEXT("TEXTBOOK FLOP") }); }
FString BellyWords::Quit() { return Pick({ TEXT("Leaving? The ice will wait. It is good at that."), TEXT("Rage quit detected. Welcome to the club."), TEXT("Go on, then. Gary will keep your place warm.") }); }

FString BellyWords::Rank(int32 Points, int32 Deaths)
{
	static const TCHAR* const Names[] = { TEXT("Wet Pebble"), TEXT("Apprentice Slipper"), TEXT("Certified Wobbler"), TEXT("Junior Flopper"), TEXT("Belly Engineer"), TEXT("Senior Slider"), TEXT("Doctor of Bellies"), TEXT("Minister of Slide"), TEXT("Gravity's Favourite"), TEXT("The Belly") };
	static const int32 At[] = { 0, 2, 5, 9, 14, 20, 26, 33, 41, 50 };
	int32 i = 0;
	while (i + 1 < (int32)UE_ARRAY_COUNT(At) && Points >= At[i + 1]) ++i;
	return Names[i];
}

FString BellyWords::Milestone(int32 Deaths)
{
	switch (Deaths)
	{
	case 10: return TEXT("10 deaths: warmed up");
	case 25: return TEXT("25 deaths: the fish know your name");
	case 50: return TEXT("50 deaths: honorary submarine");
	case 100: return TEXT("100 deaths: Professional Faller");
	case 250: return TEXT("250 deaths: the sea has a chair for you");
	case 500: return TEXT("500 deaths: we are worried now");
	case 1000: return TEXT("1000 deaths: legend. Go outside");
	default: return FString();
	}
}

const TCHAR* BellyWords::Medal(int32 i)
{
	static const TCHAR* const Names[] = { TEXT("Platinum"), TEXT("Gold"), TEXT("Silver"), TEXT("Bronze"), TEXT("Participation") };
	return Names[FMath::Clamp(i, 0, 4)];
}

FString BellyWords::Time(float Seconds, bool bSign)
{
	const float A = FMath::Abs(Seconds);
	const int32 Hundredths = FMath::FloorToInt32(A * 100.f + 0.0001f), M = Hundredths / 6000, S = Hundredths / 100 % 60, H = Hundredths % 100;
	const FString Sg = Seconds < 0.f ? TEXT("-") : bSign ? TEXT("+") : TEXT("");
	return M ? FString::Printf(TEXT("%s%d:%02d.%02d"), *Sg, M, S, H) : FString::Printf(TEXT("%s%d.%02d"), *Sg, S, H);
}
