// The rules of the slide: one penguin on its belly, and everything it can bonk into.
//
// Metres, Z up, X and Y as in Unreal (only the scale differs). No actors, no clocks, no randomness: the same input gives the same run,
// so a bot can try thousands of runs to prove that a level can be finished, and every ghost is a run that really happened.
#pragma once

#include "CoreMinimal.h"

/** What a surface is made of */
enum class EBellyStuff : uint8
{
	Ice,        // slippery, the normal thing
	Snow,       // sticky: the belly stops here
	Jelly,      // throws you back
	Crumble,    // breaks a moment after it was touched, and grows back
	Blink,      // there, not there, there
	Fake,       // looks almost like ice. Is not
	Boost,      // arrows. Always a bad idea, always taken
	Wood,       // neither slippery nor sticky
	Prop        // drawn by a model, not by a block of ice
};

/** How a part moves. All of it is a function of the clock, so everybody sees the same */
struct FBellyMove
{
	FVector Slide = FVector::ZeroVector;   // goes this far to both sides ...
	float Every = 0.f;                     // ... once in so many seconds
	float Phase = 0.f;                     // 0..1
	float Spin = 0.f;                      // degrees a second about Axis
	FVector Axis = FVector::UpVector;
	float Swing = 0.f;                     // degrees to both sides about Axis, hanging from Pivot
	FVector Pivot = FVector::ZeroVector;   // relative to where it rests
	bool bLeap = false;                    // like an orca: up through the air and gone again, Slide.Z high and Slide.XY far
	bool Still() const { return Every <= 0.f && Spin == 0.f; }
};

enum class EBellyShape : uint8 { Box, Ball, Drum /* standing cylinder: Half.X is its radius */ };

struct FBellyPart
{
	EBellyShape Shape = EBellyShape::Box;
	EBellyStuff Stuff = EBellyStuff::Ice;
	FVector At = FVector::ZeroVector;
	FQuat Rot = FQuat::Identity;
	FVector Half = FVector(1, 1, 0.5);     // Ball and Drum: X is the radius
	FBellyMove Move;
	float Punch = 0.f;                     // bumpers: how fast they throw you, m/s
	bool bDeadly = false;
	FString Model;                         // for Prop, a mesh of the game
	float ModelScale = 1.f;
	FVector ModelShift = FVector::ZeroVector;
	FRotator ModelTurn = FRotator::ZeroRotator;
	int32 Slot = -1;                       // where its memory is (Crumble)
	double Reach = 0.0;                    // radius of a ball that always holds it, moving or not
};

/** One piece of slide: a line through space with a cross-section */
struct FBellyRibbon
{
	struct FPoint { FVector P, F, R, U; float Half = 3.f; float Bowl = 0.f; float Rail = 0.f; };
	TArray<FPoint> Points;
	EBellyStuff Stuff = EBellyStuff::Ice;
	TArray<FBox> Chunks;                   // of 16 pieces each, to find the right place quickly
};

enum class EBellyZone : uint8 { Checkpoint, Finish, FakeFinish, Launch, Wind, Boost, Fish, Sign };

struct FBellyZone
{
	EBellyZone Kind = EBellyZone::Checkpoint;
	FVector At = FVector::ZeroVector;
	FQuat Rot = FQuat::Identity;
	FVector Half = FVector(3, 3, 3);
	FVector Push = FVector::ZeroVector;    // Launch: the new speed. Wind: m/s². Boost: speed that is added
	float Every = 0.f, Phase = 0.f;        // wind comes in gusts
	int32 Index = 0;
	float Yaw = 0.f;                       // checkpoints: which way to go from here
	FString Text;
};

struct FBellyLevel
{
	int32 Number = 0;
	FString Name, Motto;
	int32 Mood = 0;                        // sky: 0 classic, 1 dusk, 2 night, 3 pastel, 4 mist
	double Hour = 200.0;                   // seconds of the day of 900
	float Storm = 0.f, Aurora = 0.f, Meteors = 0.f, Heat = 0.f;
	FLinearColor IceTop = FLinearColor(0.62f, 0.86f, 1.f), IceDeep = FLinearColor(0.10f, 0.42f, 0.75f);
	TArray<FBellyRibbon> Ribbons;
	TArray<FBellyPart> Parts;
	TArray<FBellyZone> Zones;
	/** The way through, gaps included, a point every metre or so */
	TArray<FVector> Way;
	TArray<double> WayAt;                  // metres from the start
	struct FFan { FVector At; float Yaw; FString Clip; };
	TArray<FFan> Fans;                     // penguins with an opinion, next to the track
	struct FDecor { FString Model; FVector At; FRotator Rot; float Scale; };
	TArray<FDecor> Decor;
	FVector Start = FVector(0, 0, 1);
	float StartYaw = 0.f;
	int32 Slots = 0, Checkpoints = 0, Fish = 0;
	double Length() const { return WayAt.Num() ? WayAt.Last() : 0.0; }
	/** Seconds: platinum, gold, silver, bronze. From the bot's own run, see BellyBot */
	float Medal[4] = { 60.f, 75.f, 95.f, 140.f };
	void Finish();                         // works out everything that follows from the rest
};

struct FBellyInput
{
	/** Where the player wants to go, world X and Y, up to 1 long */
	FVector2D Want = FVector2D::ZeroVector;
	bool bJump = false;                    // held
	bool bFlop = false;                    // held: a push on the ground, a dive in the air
};

enum class EBellyEvent : uint8 { Hop, Land, Bonk, Kick, Dive, Boing, Perfect, Punch, Launch, Boost, Crack, Checkpoint, Fish, Finish, FakeFinish, Dead, Sign };
enum class EBellyDeath : uint8 { None, Sea, Fell, Squashed, Eaten };

struct FBellyNote { EBellyEvent What; float Power = 0.f; FVector At = FVector::ZeroVector; int32 Index = -1; };

struct FBellyState
{
	static constexpr double Radius = 0.42;
	static constexpr int32 MaxSlots = 48;

	double Clock = 0.0;                    // of the level: moving things
	double Run = 0.0;                      // of this run: what counts
	FVector P = FVector::ZeroVector;       // middle of the belly
	FVector V = FVector::ZeroVector;
	FVector N = FVector::UpVector;         // of the ground
	FVector Carry = FVector::ZeroVector;   // speed of what it lies on
	bool bGround = false, bDive = false, bDead = false, bDone = false;
	EBellyStuff On = EBellyStuff::Ice;
	EBellyDeath Death = EBellyDeath::None;
	float Air = 0.f, Coyote = 0.f, JumpAsk = 0.f, KickWait = 0.f, DiveSpeed = 0.f, Rise = 0.f, Numb = 0.f, PerfectT = 0.f, Loop = 0.f;
	bool bJumpWas = false, bFlopWas = false;
	int32 Check = -1;                      // last checkpoint
	int32 Deaths = 0;
	uint32 FishGot = 0;
	int32 SignLast = -1;
	double Way = 0.0;                      // how far along the way
	double Best = 0.0;                     // the farthest ever
	int32 WayI = 0;
	float Touched[MaxSlots];               // when a crumbling part was touched, below zero: not
	FBellyState() { for (float& T : Touched) T = -100.f; }
};

namespace BellySim
{
	constexpr double Step = 1.0 / 120.0;
	constexpr double Gravity = 19.0, GravityDown = 27.0, JumpSpeed = 8.2, SlideMax = 36.0;
	constexpr double DiveDown = 17.0, BoingMin = 9.0, BoingMax = 13.6, KickSpeed = 5.5, KickEvery = 1.5;
	constexpr float CrumbleAfter = 0.55f, CrumbleBack = 3.2f;

	void Begin(const FBellyLevel& L, FBellyState& S);
	/** Exactly one step of 1/120 s */
	void Tick(const FBellyLevel& L, FBellyState& S, const FBellyInput& In, TArray<FBellyNote>* Notes = nullptr);
	/** Back to the last checkpoint; the clock of the run goes on */
	void Respawn(const FBellyLevel& L, FBellyState& S);

	/** Where a part is at a time */
	void Pose(const FBellyPart& Q, double Clock, FVector& At, FQuat& Rot);
	/** Is this part solid right now? Also tells how much of it is there, 0..1, for the picture */
	bool Solid(const FBellyPart& Q, const FBellyState& S, float* There = nullptr);
	/** Strength of a wind zone, 0..1 */
	float Gust(const FBellyZone& Z, double Clock);
	/** The ground below a point. For shadows, feet and cameras */
	bool Below(const FBellyLevel& L, const FBellyState& S, const FVector& From, double Most, FVector& Hit, FVector& Normal);
	/** Distance along the way for a point, starting from an earlier guess */
	double Along(const FBellyLevel& L, const FVector& P, int32& Guess, double* Off = nullptr);
	FVector OnWay(const FBellyLevel& L, double Metres, FVector* Dir = nullptr);
}
