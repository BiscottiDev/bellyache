// The ten circuits. Their shapes are those of famous ones (Content/Data/rings, made by Art/rings), shrunk to the size of a penguin.
// The rest is told in BellyLevels.cpp like directions to a friend: a hill here, a hole there, mind the seal.
#pragma once

#include "Belly/BellySim.h"

namespace BellyLevels
{
	constexpr int32 Count = 10;
	/** At this speed nothing real can be driven: no corner of the middle line is tighter than a circle of Tightest metres, and in
	 *  corners the ice is wider by the share Roomy */
	inline double Tightest = 28.0, Roomy = 0.28;	/** 1..10 */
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
	void Kick(float Way, float Gap, float Up = 1.6f, float Land = 0.8f) { Kicks.Add({ Way, Gap, Up, Land }); }
	/** Another width, or another lean, from here to there */
	void Wide(float From, float To, float Half) { Wides.Add({ From, To, Half }); }
	void Lean(float From, float To, float Degrees) { Leans.Add({ From, To, Degrees }); }
	double Tightest = BellyLevels::Tightest, Roomy = BellyLevels::Roomy;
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
	void Over(const TCHAR* Kind, float From, float To, float Every);
	/** Ships on the water, near a place of the lap */
	void Yachts(float Way, float Far, int32 Many);
	/** Steps in the snow outside of the corners, full of penguins */
	void Terraces(int32 Many);
	struct FCountry { float Hills = 26.f, Rough = 1.f, Forest = 0.5f, Margin = 330.f; int32 Seed = 1; float Sea = 9.f; };
	/** Water next to the lap: Side metres from its middle, so wide */
	void Lake(float Way, float Side, float Wide) { Lakes.Add({ Way, Side, Wide }); }
	/** The land around it. Sea: how high the lowest place of the track is above the water */
	void Country(const FCountry& C);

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
	/** In front of every hole of the lap: whoever comes too slowly is given a push, over the whole width */
	void Strips();
	/** So many arches in a lap, and between them places to start again, never where a flight ends */
	void Checks(int32 Gates);

private:
	struct FHill { float Way, Up, Long; };
	struct FRange { float From, To, Value; };
	TArray<FVector> Raw;
	TArray<FVector2D> Wave;
	TArray<FHill> Hills;
	TArray<FBellyKick> Kicks;
	TArray<FRange> Wides, Leans, Lakes;
	float Half0 = 6.f, Rise = 1.f, LeanMost = 14.f;
	TArray<double> Left;                   // for each cut: metres from its beginning to where it leaves the lap
	TArray<double> Lips;                   // the first ramp of each, from where it leaves the lap

	void Aim(FBellyRibbon& B) const;
	/** Raises the country to Z around a place, and trees with it. Never over the track */
	void Raise(const FVector& At, double Z, double Flat1);
};
