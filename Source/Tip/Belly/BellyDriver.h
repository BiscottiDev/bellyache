// Penguins who know the way: the best line through every corner, how fast it can be taken, and the right moment to jump.
// They play by the same rules as everybody else: all they can do is press keys.
#pragma once

#include "Belly/BellySim.h"

/** The line through a level. Worked out once */
struct FBellyLine
{
	struct FAt
	{
		FVector P = FVector::ZeroVector;   // on the surface
		float Side = 0.f;                  // metres to the right of the middle
		float Curve = 0.f;                 // 1/m, to the right
		float Speed = 0.f;                 // the most it can be there, with corners to come in mind
	};
	/** A way over a cut begins on the lap, long before it, and ends on it, long after: that many points */
	static constexpr int32 Before = 150, After = 125;
	TArray<TArray<FAt>> On;                // for the lap every point of it, for a cut every point of the way over it
	/** Only where some of the lap turns over: the middle of it, rolled out flat, and how far one has come after a whole lap */
	TArray<FVector2D> Flat;
	FVector2D Whole = FVector2D::ZeroVector;
	/** A place of the lap in that flat world: metres along, metres to the right */
	FVector2D Rolled(const FBellyLevel& L, double Way, double Side) const;
	/** Grip: how much of what the ice can give it counts on. First: the ribbon to begin with, if those before it are known */
	void Make(const FBellyLevel& L, double Grip = 0.93, int32 First = 0);
};

struct FBellySkill
{
	FString Name = TEXT("Nobody");
	FString Hat;
	FLinearColor Colour = FLinearColor::White;
	float Pace = 1.f;                      // of the speed that is possible in corners
	float Shaky = 0.01f;                   // seconds it misses the right moment by, on average
	float Hops = 1.f;                      // how often it jumps at all, 0..1
	float Nerve = 1.f;                     // takes a short cut, 0..1
	float Beans = 1.f;                     // how well it uses them, 0..1
	float Edge = 1.f;                      // how readily it throws itself on the edge of its belly when a corner comes too fast, 0..1
	bool bWild = false;                    // for tests: hops all the time and never asks how fast the next corner can be taken
};

/** Fingers, for tests: a little late, and not as fine as a machine. On keys everything is all or nothing: whoever is new holds them
 *  down, whoever has played for a while taps. A thumb on a stick can do anything in between, but takes a moment to get there */
enum class EBellyHands : uint8 { Holds, Taps, Stick };
struct FBellyFingers
{
	static constexpr int32 Late = 8;       // 1/120 s
	EBellyHands Kind = EBellyHands::Holds;
	float Hands[Late] = {}, Thumb = 0.f;
	int32 At = 0;
	void Press(FBellyInput& In);
};

/** Somebody or something to keep away from */
struct FBellyOther { FVector P, V; };

class FBellyDriver
{
public:
	FBellySkill Skill;
	float Mood = 1.f;                      // below 1: takes it easy, and hops less; above: takes risks
	int32 OnlyCut = -1;                    // for tests: takes this one whenever it comes by, and no other
	bool bFish = false;                    // for tests: goes for the fish

	/** At the start, and after every accident */
	void Begin(const FBellyLevel& L, int32 Seed, bool bAgain = false);
	FBellyInput Drive(const FBellyLevel& L, const FBellyLine& Line, const FBellyState& S, TConstArrayView<FBellyOther> Others = {});

private:
	/** Metres along the lap; or along a cut, and there below zero: on the lap, before it, and beyond its end: on the lap again */
	struct FPlace { int32 Ribbon = 0; double At = 0.0; };

	FRandomStream Luck;
	FPlace Here;
	int32 Cut = 0, Asked = 0;              // the cut it means to take; the last one it thought about
	int32 Scared = 0;                      // fell off this one a moment ago
	bool bOver = false;                    // has been on it already
	double AskedWay = -1e9;
	float Miss = 0.f;                      // when it will press after the next landing, seconds; below zero: before
	bool bMissSet = false, bWants = true, bWasGround = true, bEdge = false;
	float EdgeT = 0.f;
	float Hold = 0.f, Shift = 0.f, Rest = 0.f;

	FPlace Go(const FBellyLevel& L, FPlace From, double Metres) const;
	const FBellyRibbon::FPoint& Point(const FBellyLevel& L, const FPlace& P) const;
	FBellyLine::FAt Look(const FBellyLevel& L, const FBellyLine& Line, const FPlace& P) const;
	/** From where somebody is to a place farther on: as the crow flies, and rolled out flat where the road turns over */
	FVector Toward(const FBellyLevel& L, const FBellyLine& Line, const FBellyState& S, const FPlace& P, const FBellyLine::FAt& To) const;
	/** Is there a loop or something like it so many metres ahead, or before that? */
	bool Turns(const FBellyLevel& L, const FPlace& From, double Metres) const;
	/** Would a jump from here end well? Extra: speed that comes on top */
	bool Fine(const FBellyLevel& L, const FBellyLine& Line, const FBellyState& S, double Extra, bool bHop, double* Took = nullptr) const;
};
