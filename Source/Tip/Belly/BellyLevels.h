// The fifteen circuits. Their shapes are those of famous ones (Content/Data/rings, made by Art/rings), shrunk to the size of a penguin.
// Only the last one is made up: nobody has built anything like it, and there are reasons.
// The rest is told in BellyLevels.cpp like directions to a friend: a hill here, a hole there, mind the seal.
#pragma once

#include "Belly/BellySim.h"

namespace BellyLevels
{
	constexpr int32 Count = 15;
	/** Those after so many are for people who have finished all the others */
	constexpr int32 Easy = 10;
	/** At this speed nothing real can be driven: no corner of the middle line is tighter than a circle of Tightest metres, and in
	 *  corners the ice is wider by the share Roomy */
	inline double Tightest = 28.0, Roomy = 0.28;
	/** 1..Count */
	const FBellyLevel& Get(int32 Number);
	/** Makes all of them, on all the cores there are */
	void Warm();
	/** Faults in the layout: pieces that run into each other, things out of reach. Empty is good */
	TArray<FString> Check(const FBellyLevel& L);
}

/** A ramp, a hole, and where one comes down */
struct FBellyKick
{
	float At = 0.f;                        // where the ramp ends: metres along the lap, or along a cut from where it leaves
	float Gap = 12.f;
	float Up = 1.6f;                       // how high the ramp is ...
	float Land = 0.8f;                     // ... and how high the other side
	float Steep = 0.f, Down = 0.f;         // how steep its end is, and the way down on the other side; 0: as steep as such a ramp should be
};

/** Builds a circuit. First what changes its shape, then Lay, then the ways to cut it short, then Country, then what lies around */
class FBellyTrack
{
public:
	explicit FBellyTrack(FBellyLevel& InL) : L(InL) {}

	FBellyLevel& L;

	// ---- the shape. All places are metres along the lap, seen from above
	/** Half: of the width. Rise: how much steeper than the real one. Lean: how far corners lean, degrees at most */
	void Ring(const TCHAR* File, float Half, float Rise, float Lean);
	/** For places that are flat in truth: heights along the lap, joined smoothly */
	void Heights(std::initializer_list<FVector2D> At) { Wave.Append(At); }
	/** Up metres higher in the middle, Long from end to end */
	void Hill(float Way, float Up, float Long) { Hills.Add({ Way, Up, Long }); }
	void Kick(float Way, float Gap, float Up = 1.6f, float Land = 0.8f, float Steep = 0.f, float Down = 0.f) { Kicks.Add({ Way, Gap, Up, Land, Steep, Down }); }
	// ---- roads that leave the ground. Metres of the lap as it is in the end, all of them counted in
	/** Once over the top. Radius: of the tightest part, up there; it is 2.8 times as high and ten times as long. Side: 1 it comes down on the right of where it went up */
	void Loop(float Way, float Radius, float Side = 1.f) { Stunts.Add({ 0, Way, Radius, 0.f, Side }); }
	/** Round its own axis, High metres above the ice, so many metres long. Side: 1 it goes up on the right */
	void Roll(float Way, float Long, float High, float Side = 1.f) { Stunts.Add({ 1, Way, High, Long, Side }); }
	/** The road stands on its edge: degrees, above zero the right one is down */
	void Wall(float From, float To, float Degrees) { Walls.Add({ From, To, Degrees }); }
	/** Its edges curl up by so many metres, like a bob run */
	void Bowl(float From, float To, float High) { Bowls.Add({ From, To, High }); }
	/** No barriers. Side 0: on neither side */
	void Open(float From, float To, float Side = 0.f) { Opens.Add({ From, To, Side }); }
	/** Hangs in the air, whatever lies below */
	void Free(float From, float To) { Frees.Add({ From, To, 0.f }); }
	/** Another width, or another lean, from here to there */
	void Wide(float From, float To, float Half) { Wides.Add({ From, To, Half }); }
	void Lean(float From, float To, float Degrees) { Leans.Add({ From, To, Degrees }); }
	double Tightest = BellyLevels::Tightest, Roomy = BellyLevels::Roomy;
	/** Its cuts hang in the air and have no barriers */
	bool bBare = false;
	void Lay();

	/** A narrow way from one place of the lap to a later one. Kicks count from where it leaves the lap */
	int32 Cut(const TCHAR* Name, float From, float To, float Half, std::initializer_list<FBellyKick> Kicks, float Arch = 0.f);

	/** Something large and Tall, at least Far from the lap, where one sees most of it on the way round. Between: metres of the lap it may stand beside. Mound: how high it stands above the rest */
	bool Mark(const TCHAR* Kind, float From, float To, float Far, float Size, float Tall, float Mound = 0.f);
	/** Houses around a place beside the lap */
	void Village(float Way, float Side, float Far, float Wide, int32 Many);
	/** They came with the wind */
	void Balloons(int32 Many);
	/** Planes that go round and round above the circuit */
	void Flyers(int32 Many);
	/** One of the things of BellyMesh::Scenery: Out metres from the edge of the ice, on the ground there. Turn: degrees from looking at the track */
	void Thing(const TCHAR* Kind, float Way, float Side, float Out, float Size, float Turn = 0.f);
	/** Many of them in a row, close to the barrier. Side 0: left and right in turns */
	void Row(const TCHAR* Kind, float From, float To, float Every, float Side, float Out, float Size);
	/** Houses, one beside the other, on ground as high as the track */
	void Street(float From, float To, float Side, float Out);
	/** Over the lap: torii, flags, ribs of ice */
	void Over(const TCHAR* Kind, float From, float To, float Every, int32 Cut = 0);
	/** An island of its own with something on it. Far: metres from the edge of the ice to the edge of the land */
	void Perch(const TCHAR* Kind, float Way, float Side, float Far, float Radius, float Size, float Up = 0.f, float Turn = 0.f);
	/** A ring in the air, where everybody flies through who leaves the ramp at Kick without a hop. Share: 0 at the lip, 1 above the far edge of the hole */
	void Hoop(float Kick, float Share, float Radius);
	/** A fish on the same way, or on that of somebody who hops at the lip (1) */
	void FishOver(float Kick, float Share, float Hop, int32 Cut = 0);
	/** Ships on the water, near a place of the lap */
	void Yachts(float Way, float Far, int32 Many);
	/** Steps in the snow outside of the corners, full of penguins */
	void Terraces(int32 Many);
	/** Sea: how high the lowest place of the track is above the water. Rim: how high the land is where it ends, and Shore: metres to get there */
	struct FCountry { float Hills = 26.f, Rough = 1.f, Forest = 0.5f, Margin = 330.f; int32 Seed = 1; float Sea = 9.f, Rim = -24.f, Shore = 190.f; };
	/** Water next to the lap: Side metres from its middle, so wide */
	void Lake(float Way, float Side, float Wide) { Lakes.Add({ Way, Side, Wide }); }
	/** The land around it, or none at all in the sky. What it looks like depends on the kind of place (FBellyLevel::World) */
	void Country(const FCountry& C);
	/** A piece of land that hangs in the air: Far metres beside the lap (0: right below it), its top Up metres above the road there */
	void Isle(float Way, float Side, float Far, float Radius, float Up = 0.f, float Deep = 0.f);
	/** So many of them all around, where nobody can fall on them */
	void Isles(int32 Many);

	// ---- things on it. Cut 0 is the lap; on a cut the way counts from where it leaves
	FBellySpot Spot(float Way, float Side = 0.f, int32 Cut = 0) const;
	float Lip(int32 Cut) const { return (float)Lips[Cut - 1]; }
	void Pad(float Way, float Side = 0.f, float Push = 11.f, int32 Cut = 0);
	void Beans(float Way, float Side = 0.f, int32 Cut = 0);
	void Fish(float Way, float Side = 0.f, float Up = 0.7f, int32 Cut = 0);
	void Wind(float Way, float Long, float Side, float Every, float Phase = 0.f);
	void Seal(float Way, float Side);
	/** Leaps over the track from one side to the other */
	void Orca(float Way, float High, float Every, float Phase = 0.f);
	/** Goes from one side to the other and back */
	void Slider(const TCHAR* Model, float Way, float Radius, float Far, float Every, float Phase = 0.f, float Scale = 1.f);
	void Place(float Way, const TCHAR* Name) { L.Places.Add({ Way, Name }); }
	void Say(float Way, const TCHAR* Text) { L.Says.Add({ Way, Text }); }
	void Stand(float Way, float Side, float Long, int32 Rows = 6);
	void Fan(float Way, float Side, const TCHAR* Clip);
	/** How fast one has to leave the ice at a lip to come down at Far, without a hop, with the wind in the face and a little to spare */
	double Throw(const FBellySpot& From, const FBellySpot& Far) const;
	/** Where somebody is who left a ramp, and where to they look */
	FVector Flight(float Kick, float Share, float Hop, int32 Cut, FVector& To) const;
	/** In front of every hole of the lap, and of every loop: whoever comes too slowly is given a push, over the whole width */
	void Strips();
	/** So many arches in a lap, and between them places to start again, never where a flight ends */
	void Checks(int32 Gates);

	/** What a stunt has become: where it begins and ends */
	struct FStunt { int32 Kind = 0; float Way = 0.f, Size = 12.f, Long = 0.f, Side = 1.f; double From = 0.0, To = 0.0; };
	const TArray<FStunt>& AllStunts() const { return Stunts; }

private:
	struct FHill { float Way, Up, Long; };
	struct FRange { float From, To, Value; };
	TArray<FStunt> Stunts;
	TArray<FRange> Walls, Bowls, Opens, Frees;
	/** Puts loops and corkscrews into a flat lap. P: a point every Step metres; comes back longer, and Ups with it: which way is up there (zero: up) */
	void Fold(TArray<FVector>& P, double& Sum, TArray<FVector>& Ups);
	/** Works out frames and speeds of every piece that is turned */
	void Carry(FBellyRibbon& B, const TArray<FVector>& Ups) const;
	TArray<FVector> Raw;
	TArray<FVector2D> Wave;
	TArray<FHill> Hills;
	TArray<FBellyKick> Kicks;
	TArray<FRange> Wides, Leans, Lakes;
	float Half0 = 6.f, Rise = 1.f, LeanMost = 14.f;
	TArray<double> Left;                   // for each cut: metres from its beginning to where it leaves the lap
	TArray<double> Lips;                   // the first ramp of each, from where it leaves the lap
	struct FCutKick { int32 Ribbon, Lip, Hole; double Run; };
	TArray<FCutKick> CutKicks;             // and all of them

	void Aim(FBellyRibbon& B) const;
	/** Raises the country to Z around a place, and trees with it. Never over the track */
	void Raise(const FVector& At, double Z, double Flat1);
	/** Lava runs down from there until it finds the lake, or something in its way */
	void Pour(FVector From, float Half, int32 Most);
};
