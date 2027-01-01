#include "Belly/BellyWords.h"

#include "Belly/BellySave.h"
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
	FString Named(TConstArrayView<const TCHAR*> From, const FString& Who) { return Pick(From).Replace(TEXT("%s"), *Who); }
}

FString BellyWords::Died(EBellyDeath How, EBellyWorld Where, int32 Deaths, double Share, int32 SameSpot)
{
	if (Share > 0.93 && FMath::FRand() < 0.75f)
		return Pick({ TEXT("You could see the finish line. It saw you too. It looked away."), TEXT("So close. History will not remember this."), TEXT("The penguins at the finish have put the cake back in the fridge."), TEXT("That was nearly a story with a happy ending.") });
	if (SameSpot >= 4 && FMath::FRand() < 0.6f)
		return Pick({ TEXT("We are thinking of naming this corner after you."), TEXT("Have you tried not doing that?"), TEXT("You and this corner should see other people."), TEXT("Bold strategy: exactly the same thing again."), TEXT("The ice here has started to recognise your belly."), TEXT("At this point it is a tradition.") });
	// not everything on the ground is snow
	if (How == EBellyDeath::Snow && (Where != EBellyWorld::Cave || FMath::FRand() < 0.5f)) switch (Where)
	{
	case EBellyWorld::Cave: return Pick({ TEXT("An iceberg has been hit by a penguin. For once."), TEXT("Nobody has ever sunk an iceberg from inside. Keep trying."), TEXT("You are now an exhibit. Please do not touch the penguin."), TEXT("The mammoth has moved up a little for you.") });
	case EBellyWorld::Fire: return Pick({ TEXT("Head first into the ash. Well done. Extra well done."), TEXT("Medium rare."), TEXT("You will make a lovely fossil."), TEXT("The track was the part that was not on fire."), TEXT("Smells like chicken. Close enough."), TEXT("The volcano has seen better offerings.") });
	case EBellyWorld::Deep: return Pick({ TEXT("Head first into the sand. The feet are waving. The fish are waving back."), TEXT("You have found the bottom of the sea. It was not lost."), TEXT("A starfish has given you one star."), TEXT("Twenty thousand leagues under the road."), TEXT("The track was the part without seaweed."), TEXT("A crab has already moved in.") });
	case EBellyWorld::Moon: return Pick({ TEXT("One small step for a penguin. One giant splat."), TEXT("Houston has stopped answering."), TEXT("A new crater. They will name it after you."), TEXT("In space nobody can hear you flop."), TEXT("A sixth of the gravity. Six times the shame."), TEXT("The flag fell over. Out of pity.") });
	default: break;
	}
	switch (How)
	{
	case EBellyDeath::Lava: return Pick({ TEXT("That was not a hot tub."), TEXT("The floor was lava. It said so on the map."), TEXT("Crispy. With a hint of beans."), TEXT("Your belly has reached its operating temperature."), TEXT("You are now the warmest penguin in history."), TEXT("The ice was the cold part. Easy to confuse.") });
	case EBellyDeath::Fell: return Pick({ TEXT("It is going to rain penguin somewhere."), TEXT("There was exactly one thing up here to stay on."), TEXT("Penguins cannot fly. Thank you for checking again."), TEXT("The clouds look softer than they are. There is nothing in them."), TEXT("You have left the circuit through the bottom."), TEXT("Still falling. We will send a postcard."), TEXT("A very long short cut."), TEXT("The barrier was in your heart all along. It did not help.") });
	case EBellyDeath::Loop: return Pick({ TEXT("Gravity has filed a complaint."), TEXT("A loop needs speed. You brought hope."), TEXT("You were upside down. Then you were down."), TEXT("Halfway round is not round."), TEXT("The ceiling did everything it could."), TEXT("What goes around did not come around.") });
	case EBellyDeath::Squashed: return Pick({ TEXT("Flat is also a shape."), TEXT("You are now a rug."), TEXT("Ancient civilisations warned us about this.") });
	case EBellyDeath::Eaten: return Pick({ TEXT("Rated five stars by a local orca."), TEXT("You were delicious."), TEXT("Nature is beautiful. Mostly from farther away."), TEXT("He says you taste of regret and beans.") });
	case EBellyDeath::Snow: return Pick({ TEXT("Head first into the snow. The feet are waving."), TEXT("The track was the shiny part."), TEXT("You had one track."), TEXT("Congratulations, you are a snowman."), TEXT("The forest has asked you to knock next time."), TEXT("A brave new route. It has no route."), TEXT("Penguins cannot fly. Thank you for checking."), TEXT("Gravity: still undefeated."), TEXT("The snow says it was here first."), TEXT("That jump was sponsored by poor judgement.") });
	case EBellyDeath::Wall: return Pick({ TEXT("That was the wall. It has been there all along."), TEXT("The landing was a little higher."), TEXT("Too short, by exactly one wall."), TEXT("The ice will keep an impression of you."), TEXT("A pancake with a scarf."), TEXT("You have found the front side of the track."), TEXT("More beans. Or fewer dreams."), TEXT("Splat is not a landing technique.") });
	case EBellyDeath::Lost: return Pick({ TEXT("Nobody knows where you were going. Least of all you."), TEXT("Search party called off. They found you boring.") });
	default: break;
	}
	if (Deaths == 1) return TEXT("Splash. That is one.");
	return Pick({ TEXT("Splash."), TEXT("The sea is cold. The comments will be colder."), TEXT("Gary would have made that. Asleep."), TEXT("Your belly was willing. The rest was not."), TEXT("You did not slip. You were let go."), TEXT("Skill issue. Belly issue. Bit of both."), TEXT("The fish have started to charge you rent."),
		TEXT("Try steering. It is included in the price."), TEXT("Water: 1. Penguin, a water bird: 0."), TEXT("Blame the keyboard. We will nod."), TEXT("An elegant dive. Wrong sport."), TEXT("Deep breath. Not that deep. You are under water.") });
}

FString BellyWords::Won(int32 Medal, int32 Deaths, int32 Place, int32 Of)
{
	if (Place > 1 && Place == Of) return Pick({ TEXT("Last. But with feeling."), TEXT("Last. Somebody has to hold the others up from behind."), TEXT("Last. The good news: nobody saw. They had all gone home.") });
	if (Place == 1 && FMath::FRand() < 0.6f) return Pick({ TEXT("First! Your belly will be on stamps."), TEXT("First. The others are looking for excuses, and for the brakes."), TEXT("You won. Please wave with the flipper that is not on fire.") });
	if (Place == 2 && FMath::FRand() < 0.5f) return Pick({ TEXT("Second. The first of the losers."), TEXT("Second. So close that you could smell the beans.") });
	if (Deaths == 0 && Medal <= 1) return Pick({ TEXT("No deaths. Who are you, and what have you done with the player?"), TEXT("Flawless. We are going to make the next one harder.") });
	if (Deaths >= 20) return Pick({ TEXT("You did it! Your family can come back into the room now."), TEXT("Finished. It took a while, but so did the ice age.") });
	switch (Medal)
	{
	case 0: return Pick({ TEXT("Platinum. Your belly should be in a museum."), TEXT("Platinum! Sir Slidealot is checking the rule book.") });
	case 1: return Pick({ TEXT("Gold. Now do it for real."), TEXT("Gold! The belly of a champion.") });
	case 2: return Pick({ TEXT("Silver. It is like gold, but it knows its place."), TEXT("Silver. Brenda has silver on her fridge. Under the fridge.") });
	case 3: return Pick({ TEXT("Bronze. It is like gold, but honest."), TEXT("Bronze! You were definitely also there.") });
	default: return Pick({ TEXT("You arrived. That is all we can say in public."), TEXT("No medal, but we have found a biscuit."), TEXT("Finished! Archaeologists have dated your start to last spring.") });
	}
}

FString BellyWords::Bonk() { return Pick({ TEXT("BONK"), TEXT("SORRY, SEAL"), TEXT("FOUND IT"), TEXT("SOLID WORK") }); }
FString BellyWords::Rail() { return Pick({ TEXT("THAT WAS A BARRIER"), TEXT("SPONSORED CONTACT"), TEXT("THE WALL WAS WINNING"), TEXT("PAINT EXCHANGE"), TEXT("OUCH, WITH ADS") }); }
FString BellyWords::Perfect() { return Pick({ TEXT("PERFECT BELLY"), TEXT("BOING!"), TEXT("TEXTBOOK FLOP"), TEXT("BUTTER"), TEXT("SO SMOOTH") }); }
FString BellyWords::Passed(const FString& Who) { return Named({ TEXT("Bye, %s."), TEXT("%s has become scenery."), TEXT("%s will hear about this from the kids."), TEXT("You passed %s. The barrier next to %s has lost more often, but only just."), TEXT("%s is behind you. Morally too.") }, Who); }
FString BellyWords::PassedBy(const FString& Who) { return Named({ TEXT("%s says hello. And goodbye."), TEXT("That draught was %s."), TEXT("%s has passed you, eating."), TEXT("%s waved. With a foot."), TEXT("%s sends a postcard from the lead.") }, Who); }
FString BellyWords::LastLap() { return Pick({ TEXT("Last lap. Whatever you were saving, use it now."), TEXT("Last lap. This is where legends begin, or barriers end."), TEXT("Last lap! Somebody has already started to sweep.") }); }
FString BellyWords::FalseStart() { return Pick({ TEXT("Too early. The lights are not decoration."), TEXT("False start. The belly was ready, the lamp was not.") }); }
FString BellyWords::Cut(const FString& Name, double Metres) { return FString::Printf(TEXT("%s: %.0f metres you will never see"), *Name, Metres); }
FString BellyWords::Quit() { return Pick({ TEXT("Leaving? The ice will wait. It is good at that."), TEXT("Rage quit detected. Welcome to the club."), TEXT("Go on, then. Gary will keep your place warm.") }); }

FString BellyWords::Chain(int32 N)
{
	switch (N)
	{
	case 4: return TEXT("SLIPPERY");
	case 7: return TEXT("WELL OILED");
	case 10: return TEXT("BUTTERED LIGHTNING");
	case 14: return TEXT("FRICTION HAS LEFT");
	case 18: return TEXT("THIS IS NOT LEGAL");
	case 22: return TEXT("PHYSICS IS CRYING");
	case 25: return TEXT("THE BELLY");
	default: return FString();
	}
}

FString BellyWords::Rank(int32 Points, int32 Deaths)
{
	static const TCHAR* const Names[] = { TEXT("Wet Pebble"), TEXT("Apprentice Slipper"), TEXT("Certified Wobbler"), TEXT("Junior Flopper"), TEXT("Belly Engineer"), TEXT("Senior Slider"), TEXT("Doctor of Bellies"), TEXT("Minister of Slide"), TEXT("Gravity's Favourite"), TEXT("Gravity's Lawyer"), TEXT("The Belly") };
	static const int32 At[] = { 0, 3, 8, 14, 22, 31, 41, 52, 64, 86, UBellySave::MostPoints };
	int32 i = 0;
	while (i + 1 < (int32)UE_ARRAY_COUNT(At) && Points >= At[i + 1]) ++i;
	return Names[i];
}

FString BellyWords::Milestone(int32 Deaths)
{
	switch (Deaths)
	{
	case 10: return TEXT("10 deaths: warmed up");
	case 25: return TEXT("25 deaths: the snow knows your name");
	case 50: return TEXT("50 deaths: honorary snow plough");
	case 100: return TEXT("100 deaths: Professional Faller");
	case 250: return TEXT("250 deaths: the forest has a chair for you");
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

FString BellyWords::Place(int32 i) { return FString::Printf(TEXT("%d%s"), i, i % 10 == 1 && i != 11 ? TEXT("st") : i % 10 == 2 && i != 12 ? TEXT("nd") : i % 10 == 3 && i != 13 ? TEXT("rd") : TEXT("th")); }

FString BellyWords::Time(float Seconds, bool bSign)
{
	const float A = FMath::Abs(Seconds);
	const int32 Hundredths = FMath::FloorToInt32(A * 100.f + 0.0001f), M = Hundredths / 6000, S = Hundredths / 100 % 60, H = Hundredths % 100;
	const FString Sg = Seconds < 0.f ? TEXT("-") : bSign ? TEXT("+") : TEXT("");
	return M ? FString::Printf(TEXT("%s%d:%02d.%02d"), *Sg, M, S, H) : FString::Printf(TEXT("%s%d.%02d"), *Sg, S, H);
}