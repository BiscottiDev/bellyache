// The rules of the race: a penguin on its belly, a lot of ice, and what happens when you jump at the right moment.
//
// Metres, Z up, X and Y as in Unreal (only the scale differs). No actors, no clocks, no randomness: the same input gives the same run.
//
//  * The nose and the way it moves are two things. Ice holds a belly only so much: sideways grip is what the ground can give, and
//    who asks for more slides on, sideways, and pays for it with speed. In the air the flippers do the same, a little weaker.
//  * Brake and steer: the tail comes round and the edge of the belly bites. The tightest way through a corner there is, and whoever
//    lets go of it at the right moment is pushed out of the corner.
//  * Slopes do real work. Downhill is where the speed is.
//  * A hop alone gives nothing. Jumping again at the moment of landing gives a push, and every one in a row a bigger one.
//  * Beans.
#pragma once

#include "CoreMinimal.h"


/** How a part moves. All of it is a function of the clock, so everybody sees the same */
struct FBellyMove
{
	FVector Slide = FVector::ZeroVector;   // goes this far to both sides ...
	float Every = 0.f;                     // ... once in so many seconds
	float Phase = 0.f;                     // 0..1
	float Spin = 0.f;                      // degrees a second about Axis
	FVector Axis = FVector::UpVector;
	bool bLeap = false;                    // like an orca: up through the air and gone again, Slide.Z high and Slide.XY far
	bool Still() const { return Every <= 0.f && Spin == 0.f; }
};

enum class EBellyShape : uint8 { Box, Ball, Drum /* standing cylinder: Half.X is its radius */ };

/** Something in the way */
struct FBellyPart
{
	EBellyShape Shape = EBellyShape::Ball;
	FVector At = FVector::ZeroVector;
	FQuat Rot = FQuat::Identity;
	FVector Half = FVector(1, 1, 1);       // Ball and Drum: X is the radius
	FBellyMove Move;
	float Punch = 0.f;                     // how fast it throws you, m/s
	bool bDeadly = false;
	FString Model;                         // what it looks like: a mesh of the game
	float ModelScale = 1.f;
	FVector ModelShift = FVector::ZeroVector;
	FRotator ModelTurn = FRotator::ZeroRotator;
	double Reach = 0.0;                    // radius of a ball that always holds it, moving or not
};

/** One piece of track: a line through space with a width. Number 0 of a level is the lap, the others are ways to cut it short */
struct FBellyRibbon
{
	struct FPoint
	{
		FVector P = FVector::ZeroVector, F = FVector::ForwardVector, R = FVector::RightVector, U = FVector::UpVector;   // the middle of the surface; forward, right, up, leaning into corners
		float Half = 6.f;                  // half its width
		float Bowl = 0.f;                  // how much its edges curl up
		float RailL = 0.f, RailR = 0.f;    // how high the barriers are, 0: there is none
		float Kerb = 0.f;                  // corners have painted edges: below zero on the left, above on the right
		bool bGap = false;                 // nothing between this point and the next
		bool bDeck = false;                // a bridge: something else passes below
		double Way = 0.0;                  // metres along the lap
	};
	TArray<FPoint> Points;
	bool bLoop = false;                    // the last point leads to the first
	double From = 0.0, To = 0.0;           // for a cut: where it leaves the lap and where it comes back
	float Needs = 0.f;                     // for a cut: how fast you have to be, m/s
	FString Name;
	int32 Pieces() const { return bLoop ? Points.Num() : FMath::Max(0, Points.Num() - 1); }
	const FPoint& Next(int32 i) const { return Points[i + 1 < Points.Num() ? i + 1 : 0]; }
};

enum class EBellyZone : uint8 { Boost, Beans, Fish, Wind };

struct FBellyZone
{
	EBellyZone Kind = EBellyZone::Boost;
	FVector At = FVector::ZeroVector;
	FQuat Rot = FQuat::Identity;
	FVector Half = FVector(3, 3, 3);
	FVector Push = FVector::ZeroVector;    // Boost: speed that is added. Wind: m/s2
	float Least = 0.f;                     // Boost: and nobody leaves it slower than this
	float Every = 0.f, Phase = 0.f;        // wind comes in gusts
	int32 Index = 0;                       // among its kind
	double Way = 0.0;
};

/** The country around the track: heights on a grid. Whoever lands in it stays there, head first */
struct FBellyLand
{
	FVector2D Low = FVector2D::ZeroVector;
	double Cell = 8.0;
	int32 W = 0, H = 0;
	TArray<float> Z;
	double At(double X, double Y) const;
	float& Of(int32 X, int32 Y) { return Z[Y * W + X]; }
	float Of(int32 X, int32 Y) const { return Z[Y * W + X]; }
};

struct FBellyLevel
{
	int32 Number = 0;
	FString Name, Motto;
	FString Tune = TEXT("raceway");        // its piece in Data/music.txt; for the last lap the one called _last
	double Climax = 0.0;                   // only one lap: from this metre on the other one plays
	int32 Mood = 0;                        // sky: 0 classic, 1 dusk, 2 night, 3 pastel, 4 mist
	double Hour = 200.0;                   // seconds of the day of 900 ...
	TArray<FVector2f> Day;                 // more than one: X share of the race, Y what time it is then. 0 sunrise, 225 noon, 450 sunset, 675 midnight
	double HourAt(double Share) const;
	float Storm = 0.f, Aurora = 0.f, Meteors = 0.f, Heat = 0.f;
	FLinearColor IceTop = FLinearColor(0.62f, 0.86f, 1.f), IceDeep = FLinearColor(0.10f, 0.42f, 0.75f);

	TArray<FBellyRibbon> Ribbons;
	double Lap = 1.0;                      // metres
	int32 Laps = 1;
	TArray<FBellyPart> Parts;
	TArray<FBellyZone> Zones;
	TArray<double> Checks;                 // where one starts again after an accident, metres along the lap; the first is the start line
	int32 Gate = 1;                        // every so many of them is an arch, with a clock
	FBellyLand Land;
	struct FWord { double Way; FString Text; };
	TArray<FWord> Places;                  // what the corners are called
	TArray<FWord> Says;                    // what somebody shouts there, once
	struct FFan { FVector At; float Yaw; FString Clip; };
	TArray<FFan> Fans;                     // penguins with an opinion, next to the track
	struct FStand { FVector At; float Yaw; float Long; int32 Rows; bool bSnow = false; };
	TArray<FStand> Stands;                 // full of them. Snow: steps that somebody has cut into a drift, nobody asked for a ticket
	struct FMark { FString Kind; FVector At; float Yaw; float Size; };
	TArray<FMark> Marks;                   // what one sees from far away: a wheel, a castle, houses, balloons
	struct FTree { FVector At; float High; int32 Kind; };
	TArray<FTree> Trees;
	FLinearColor Leaf = FLinearColor(0, 0, 0, 0);      // another colour for some of the trees; alpha: how many of them
	int32 Fish = 0, Beans = 0;
	/** Seconds: platinum, gold, silver, bronze. Measured with BellyBot */
	float Medal[4] = { 60.f, 75.f, 95.f, 140.f };

	double Length() const { return Lap * Laps; }
	/** Which place of the grid is where: 0 is the best. X: metres along the way (below zero), Y: to the right */
	static FVector2D Slot(int32 i) { return FVector2D(-5.0 - 3.4 * i, i % 2 ? 2.1 : -2.1); }
	int32 CheckCount() const { return Checks.Num() * Laps; }
	double CheckWay(int32 i) const { return i < 0 || !Checks.Num() ? 0.0 : (i / Checks.Num()) * Lap + Checks[i % Checks.Num()]; }

	/** Works out everything that follows from the rest */
	void Finish();

	// ---- to find the piece of track below a point quickly
	struct FSpan { int32 Ribbon, First; };
	static constexpr double Cell = 20.0;
	static constexpr int32 SpanLong = 8;
	FVector2D CellLow = FVector2D::ZeroVector;
	int32 CellW = 0, CellH = 0;
	TArray<TArray<FSpan>> Cells;
};

/** A place on a ribbon, seen from a point near it */
struct FBellySpot
{
	int32 Ribbon = -1, Piece = 0;
	double T = 0.0, U = 0.0, H = 0.0, Way = 0.0;     // share of the piece; metres to the right of the middle; metres above the surface
	FVector C = FVector::ZeroVector, N = FVector::UpVector, F = FVector::ForwardVector, R = FVector::RightVector;      // on the surface below; its directions there
	double Half = 0.0;
	float RailL = 0.f, RailR = 0.f;
	bool bGap = false;
	explicit operator bool() const { return Ribbon >= 0; }
};

struct FBellyInput
{
	float Steer = 0.f;                     // -1 left .. 1 right
	float Paddle = 0.f, Brake = 0.f;       // 0..1. Brake in a corner: the tail comes round. In the air: down
	bool bJump = false, bFart = false;     // held
	float Tow = 0.f;                       // somebody in front takes the wind away, 0..1
};

/** Checkpoint: Power 1 at an arch, 0 at a place where only the penguins are counted */
enum class EBellyEvent : uint8 { Hop, Good, Perfect, Early, Late, Land, Rail, Bonk, Bump, Fart, FartEnd, Dry, Beans, Boost, Fish, Checkpoint, Lap, Finish, Dead, Cut, Swish };
enum class EBellyDeath : uint8 { None, Sea, Snow, Squashed, Eaten, Lost, Wall };

struct FBellyNote { EBellyEvent What; float Power = 0.f; FVector At = FVector::ZeroVector; int32 Index = -1; };

struct FBellyState
{
	static constexpr double Radius = 0.42;

	double Clock = 0.0;                    // of the level: moving things
	double Run = 0.0;                      // of this run: what counts
	FVector P = FVector::ZeroVector;       // middle of the belly
	FVector V = FVector::ZeroVector;
	FVector N = FVector::UpVector;         // of the ground
	double Yaw = 0.0, YawV = 0.0;          // where the beak points, radians, and how fast it turns
	double Load = 20.0;                    // how hard the ground pushes, m/s2: 20 at rest, more in a dip, nothing on a crest
	double Slip = 0.0;                     // angle between the beak and the way it moves, radians, to the right
	float Steer = 0.f;                     // what has arrived of the keys so far
	bool bGround = false, bDead = false, bDone = false, bFart = false, bDrift = false, bScrape = false, bSnow = false;   // the last two: along the barrier; in the bank of snow in front of it
	EBellyDeath Death = EBellyDeath::None;

	float Air = 0.f, Ground = 0.f;         // seconds in the air, seconds on the ground
	float Ask = 99.f;                      // seconds since the last press
	int32 Asks = 0;                        // presses in this flight
	bool bFresh = false;                   // this landing has not been used yet
	int32 Chain = 0, BestChain = 0;
	float Cool = 0.f;
	float Gas = 0.5f, FartT = 0.f;
	float DriftT = 0.f;                    // seconds on the edge of the belly, in this corner
	float Bends = 0.f;                     // how much the track bends here, 1/m, to the right above zero. Zero high above it
	float Numb = 0.f, RailT = 0.f, PadT = 0.f, DeadT = 0.f, LostT = 0.f;
	bool bJumpWas = false, bFartWas = false;

	double Way = 0.0;                      // metres from the start line, laps included; below zero on the grid
	double Best = 0.0;                     // the farthest ever
	int32 Via = 0;                         // the ribbon it was on last: 0 the lap, else a cut
	int32 Check = -1;                      // last checkpoint, laps included
	int32 Deaths = 0, Hits = 0, Cuts = 0;
	uint32 FishGot = 0;
	uint64 BeansGot = 0;                   // in this lap
	float Top = 0.f;                       // the fastest ever, m/s

	double Speed() const { return V.Size(); }
	FVector Nose() const { return FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.0); }
};

namespace BellySim
{
	constexpr double Step = 1.0 / 120.0;
	constexpr double Gravity = 20.0;
	// ---- the ice
	constexpr double Rub = 0.017;          // what sliding costs
	constexpr double DragLow = 0.00118, DragHigh = 0.0058, DragFrom = 44.0;
	constexpr double BrakePull = 14.0;
	constexpr double Dive = 26.0;          // the brake in the air: down
	constexpr double PaddlePull = 9.0, PaddleTop = 26.0;
	constexpr double SpeedMost = 92.0;
	// ---- turning. The belly carves: it goes where the beak points, as fast as before, and up to a point that is free. Whoever wants
	// more gets it, but the edge digs in, and that takes speed. So nobody needs the barrier to get round a corner, only good people
	// get round it fast
	inline double Mu = 6.0;                // sideways grip of the ice: share of the load
	inline double GripMost = 170.0;        // m/s2
	inline double SlipFull = 0.20;         // radians between beak and way until all of it is there
	inline double Wing = 112.0;            // what the flippers can do in the air, m/s2
	inline double WingFull = 0.20;
	inline double Free = 40.0;             // m/s2 sideways that cost nothing
	inline double Scrub = 0.30;            // of all above that, so much goes against the way
	inline double TurnMost = 3.7;          // rad/s
	inline double TurnIn = 1.35;           // the beak may turn so much faster than the way can follow
	inline double Back = 1.9;              // and wants to come back
	inline double DriftHold = 1.35;        // brake and steer: so much better holds a belly on its edge ...
	inline double DriftScrub = 0.16;       // ... and so little it loses
	constexpr float SwishFrom = 0.40f, SwishFull = 1.5f;            // seconds of drift until letting go pushes, and until it pushes most
	inline double SwishLeast = 2.0, SwishMost = 8.0;                // m/s
	// the ice is hollow, like a bob run: it leads round a bend by itself a little, on the ice and close above it. Not against the will
	// of who lies on it
	inline double Lead = 26.0;             // m/s2 at most
	inline double LeadShare = 0.7;         // of what the bend asks for
	// in front of every barrier lies a bank of snow: whoever comes at it gently slides along it and never touches the wood
	inline double Bank = 2.8;              // metres wide
	inline double BankPush = 85.0;         // m/s2, at the wood
	inline double Racing = 66.0;           // m/s2 sideways: what somebody good asks for, seldom more
	// ---- the hop
	constexpr double HopUp = 5.35;
	constexpr float WindowEarly = 0.075f, WindowLate = 0.145f;      // seconds before and after touching the ice
	constexpr float PerfectEarly = 0.034f, PerfectLate = 0.058f;
	constexpr float NearlyEarly = 0.20f;   // one press that was only a little too early costs a part of the chain, not all of it
	constexpr double PushFirst = 3.6, PushMore = 1.05, PushPerfect = 1.22;
	constexpr int32 ChainFull = 10, ChainMost = 25;
	constexpr float CoolAfter = 0.75f, CoolEvery = 0.75f;           // seconds on the ground until the chain shrinks
	// ---- the beans
	constexpr double FartPull = 17.0;
	constexpr float FartLong = 3.2f, FartBack = 80.f, FartLeast = 0.22f, BeansFill = 0.36f;
	// ---- barriers hold everybody who is lower than this above the track
	constexpr double RailReach = 24.0;

	/** How big the push of the n-th landing in a row is, m/s */
	double Push(int32 Chain, bool bPerfect);
	/** What the air takes, m/s2 */
	double Drag(double Speed);
	/** What there is to turn with at this moment: Grip in m/s2; radians between beak and way until all of it is there; how fast the
	 *  beak can turn, rad/s; how much it wants to come back by itself; seconds until it does what it is told; what it costs */
	struct FHold { double Grip, Full, Most, Back, Slow, Cost; };
	/** Leaning a little turns a little, leaning over turns a lot. And the way back: how far to lean for so much */
	inline double Bend(double Lean) { return Lean * (0.38 + 0.62 * FMath::Abs(Lean)); }
	inline double Unbend(double Turn) { return FMath::Sign(Turn) * (FMath::Sqrt(0.1444 + 2.48 * FMath::Abs(Turn)) - 0.38) / 1.24; }
	FHold Hold(const FBellyState& S, double Speed, bool bDrift = false);
	/** How fast the ice turns whoever lies on it, rad/s */
	double Leads(const FBellyState& S, double Speed);
	/** Which key follows a path that points to Path now and bends with Rate, rad/s. For everybody who is not a person */
	double KeyFor(const FBellyState& S, double Path, double Rate);

	/** On the grid. The first moment counts like a landing: who jumps right when it begins has a better start */
	void Begin(const FBellyLevel& L, FBellyState& S, int32 Slot = 0);
	/** Exactly one step of 1/120 s */
	void Tick(const FBellyLevel& L, FBellyState& S, const FBellyInput& In, TArray<FBellyNote>* Notes = nullptr);
	/** Back to the last checkpoint, already moving; the clock of the run goes on */
	void Respawn(const FBellyLevel& L, FBellyState& S);
	/** Puts it on the lap: metres along the way, metres to the right */
	void Place(const FBellyLevel& L, FBellyState& S, double Way, double Side, double Speed);
	/** Two bellies cannot be in the same place. Returns how hard they met, 0: not at all */
	double Bump(FBellyState& A, FBellyState& B);
	double BumpInto(FBellyState& A, const FVector& P, const FVector& V);
	/** How much of the wind somebody at P takes away from A */
	double Tow(const FBellyState& A, const FVector& P, const FVector& V);

	/** Other pieces of track above or below a place, seen from the sky. Own: pieces of this ribbon near this one do not count. bHoles: neither does it matter whether there is ice: somebody may fly there */
	void Cover(const FBellyLevel& L, const FVector& P, double Margin, int32 Ribbon, int32 Own, TFunctionRef<void(double Z)> What, bool bHoles = false);
	/** Floor: what a penguin would lie on. Road: which part of the track it is at, holes and flights included. Roof: the ice it is under, bridges do not count */
	void Find(const FBellyLevel& L, const FVector& P, FBellySpot* Floor, FBellySpot* Road = nullptr, FBellySpot* Roof = nullptr);
	/** A place on a ribbon by its metres along the lap (any number of laps) */
	FBellySpot OnWay(const FBellyLevel& L, double Way, double Side = 0.0, int32 Ribbon = 0);
	/** The ground below a point: track, or the country beside it */
	bool Below(const FBellyLevel& L, const FVector& From, double Most, FVector& Hit, FVector& Normal);

	/** Where a part is at a time */
	void Pose(const FBellyPart& Q, double Clock, FVector& At, FQuat& Rot);
	/** Strength of a wind zone, 0..1 */
	float Gust(const FBellyZone& Z, double Clock);
}
