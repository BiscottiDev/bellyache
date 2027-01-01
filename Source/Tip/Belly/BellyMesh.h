// Turns the pure geometry of a circuit into something to look at: ice, barriers, snow banks, bridges, and the country around it.
#pragma once

#include "Belly/BellySim.h"

class UProceduralMeshComponent;
struct FBellyLine;

/** Numbers of M_Race.hlsl */
enum class EBellyLook : uint8 { Track = 0, Snow = 1, Cliff = 2, Board = 3, Stripes = 4, Checker = 5, Lamp = 6, Boost = 7, Steel = 8, Berg = 9, Metal = 10, Paint = 11, Arrow = 12, Fair = 13, Edge = 14 /* light that runs along where there is no barrier */,
	Lava = 15, Crystal = 16, Rock = 17, Plant = 18, Glass = 19 };

/** A place in the picture that holds all the writing (Art/signs), in cells of 512 x 64 pixels */
struct FBellySign { int32 X = 0, Y = 0, W = 1, H = 1; };

namespace BellySigns
{
	/** By its name in Data/signs.txt; nullptr: nobody has painted it */
	const FBellySign* Find(const FString& Key);
	int32 Ads();
	const FBellySign& Ad(int32 i, EBellyWorld Where = EBellyWorld::Snow);
	/** What somebody has painted on a sheet at home */
	const FBellySign* Banner(int32 i);
}

struct FBellyGeo
{
	TArray<FVector> V, N;
	TArray<int32> I;
	TArray<FVector2D> U0, U1, U2, U3;
	TArray<FLinearColor> C;

	/** What a kind needs to know, see M_Race.hlsl. The numbers arrive with 11 bits only: small ones, or whole ones */
	struct FMore { FVector2D A = FVector2D::ZeroVector, B = FVector2D::ZeroVector, D = FVector2D::ZeroVector, E = FVector2D::ZeroVector; float Top = 1.f, Edge = 0.f, Alpha = 0.f; };

	bool Empty() const { return I.Num() == 0; }
	/** Everything in metres, the mesh comes out in centimetres */
	int32 Add(const FVector& P, const FVector& Normal, EBellyLook Look, const FMore& More);
	int32 Add(const FVector& P, const FVector& Normal, EBellyLook Look) { return Add(P, Normal, Look, FMore()); }
	void Tri(int32 A, int32 B, int32 D);
	void Quad(int32 A, int32 B, int32 D, int32 E) { Tri(A, B, D); Tri(A, D, E); }
	/** A flat piece with its own corners; faces away from Inside */
	void Facet(const FVector& A, const FVector& B, const FVector& D, const FVector& Inside, EBellyLook Look, float Ta, float Tb, float Td);

	void Box(const FVector& At, const FQuat& Rot, const FVector& Half, EBellyLook Look, const FLinearColor& Colour = FLinearColor::White, float Number = 0.f);
	/** Something written: Right and Up as the reader sees them */
	void Sign(const FVector& Middle, const FVector& Right, const FVector& Up, double Wide, double High, const FBellySign& S, float Glow = 0.f);
	/** The same with a back, a frame and some thickness */
	void Panel(const FVector& Middle, const FVector& Right, const FVector& Up, double Wide, double High, const FBellySign& S, float Glow = 0.f, bool bBoth = false);
	/** Lies on the track and bends with it. X of a point: metres along, Y: metres to the right */
	void Sheet(const FBellyLevel& L, const FVector& At, const FQuat& Rot, double HalfX, double HalfY, EBellyLook Look, const FBellySign* S = nullptr, float Number = 0.f);
	/** A tin of beans, standing, around its own middle */
	void Tin(double Radius, double High);
	void Ring(double Radius, double Thick, EBellyLook Look, const FLinearColor& Colour, int32 Parts = 28);
	void Disc(double R0, double R1, EBellyLook Look);
	void Berg(double Radius, double High, int32 Seed);
	void Move(const FQuat& Rot, const FVector& At);
	void Append(const FBellyGeo& G);
	void Show(UProceduralMeshComponent* To, int32 Section = 0) const;
};

/** A lamp on a mast beside the track */
struct FBellyMast { FVector Foot = FVector::ZeroVector, Head = FVector::ZeroVector, Aim = FVector::ZeroVector; double Way = 0.0, Side = 1.0; };

namespace BellyMesh
{
	// ---- BellyShow.cpp: what makes a night a night, and what one sees from far away
	/** Where lamps can stand, all around the lap */
	void Masts(const FBellyLevel& L, TArray<FBellyMast>& Out);
	/** Steel; what shines; and two things made of light: a halo that always faces you, and a cone in the drifting snow */
	void Mast(const FBellyMast& M, int32 i, FBellyGeo& Steel, FBellyGeo& Lamp, FBellyGeo& Halo, FBellyGeo& Beam);
	/** Writes down for every corner how much light of the masts arrives there (alpha of the colours) */
	void Shine(const TArray<FBellyMast>& Masts, FBellyGeo& G);
	/** It turns about X. Lamps: fairground bulbs. Frame: what does not turn */
	void Wheel(double Radius, FBellyGeo& Steel, FBellyGeo& Frame);
	void Cabin(int32 i, FBellyGeo& G);
	void Castle(FBellyGeo& G, FBellyGeo& Lamp);
	void House(double Size, bool bChurch, int32 Seed, FBellyGeo& G, FBellyGeo& Lamp);
	void Balloon(double Size, int32 Seed, FBellyGeo& G);
	/** Everything else that stands around, by its name: palm, torii, plane, sock, light, snowman, yacht, flags, flats, casino, rib. false: never heard of it */
	bool Scenery(const FString& Kind, double Size, int32 Seed, EBellyWorld World, FBellyGeo& G, FBellyGeo& Lamp);
	/** BellySights.cpp: what stands only in the five crazy places, see there */
	bool Sights(const FString& Kind, double Size, int32 Seed, EBellyWorld World, FBellyGeo& G, FBellyGeo& Lamp);
	/** What stands still, in pieces that a camera can leave out */
	struct FPiece { FBellyGeo G; bool bShadow = false; };

	/** What the ground is made of where it is neither snow nor ice */
	FLinearColor Stone(EBellyWorld W);
	/** The colour of the lights that belong to the road itself, so many metres along it */
	FLinearColor Glow(const FBellyLevel& L, double Way);
	/** A piece of ice that hangs in the air: flat and white on top, pointed below. Its top is at Z = 0 */
	void Isle(double Radius, double Deep, int32 Seed, FBellyGeo& G);
	/** All the track there is: ice, barriers, banks, walls at the holes. On all the cores there are */
	void Track(const FBellyLevel& L, const FBellyLine& Line, TArray<FPiece>& Out);
	/** The country, and whatever is above it or runs down from it */
	void Land(const FBellyLevel& L, TArray<FPiece>& Out);
	/** A stand without anybody in it, and where they sit: place, and which way they look */
	void Stand(const FBellyLevel::FStand& S, int32 Seed, EBellyWorld W, FBellyGeo& G, TArray<FTransform>& Seats);
	/** Two posts and a beam over the lap. Lamps: how many lights hang there, in front of the writing */
	void Arch(const FBellyLevel& L, double Way, const FBellySign* Text, bool bStart, FBellyGeo& G);
	/** Boards beside the track: names of the corners, and what is needed for a short cut */
	void Boards(const FBellyLevel& L, FBellyGeo& G);
}
