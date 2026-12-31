#include "Belly/BellyLevels.h"

// ------------------------------------------------------------------------------------------------ the turtle

FBellyRibbon& FBellyTurtle::Ribbon()
{
	if (!bOpen)
	{
		bOpen = true;
		Half = WantHalf; Bowl = WantBowl; Rail = WantRail;
		if (Cliff >= 0) { L.Parts[Cliff].Half.Y = Half - 0.03; Cliff = -1; }
		FBellyRibbon& B = L.Ribbons.AddDefaulted_GetRef();
		B.Stuff = Stuff;
		Put(B);
	}
	return L.Ribbons.Last();
}

void FBellyTurtle::Put(FBellyRibbon& B)
{
	FBellyRibbon::FPoint& Q = B.Points.AddDefaulted_GetRef();
	const FQuat T = FRotator(Pitch, Yaw, 0).Quaternion();
	const FVector F = T.GetForwardVector(), R0 = T.GetRightVector(), U0 = T.GetUpVector();
	const double A = FMath::DegreesToRadians((double)Bank);
	Q.P = P;
	Q.F = F;
	Q.R = R0 * FMath::Cos(A) - U0 * FMath::Sin(A);
	Q.U = U0 * FMath::Cos(A) + R0 * FMath::Sin(A);
	Q.Half = Half;
	Q.Bowl = Bowl;
	Q.Rail = Rail;
	if (!L.Way.Num() || FVector::Dist(L.Way.Last(), P) > 0.3) L.Way.Add(P);
}

FBellyTurtle& FBellyTurtle::Go(float Metres, float PitchEnd, float Turn, float BankEnd)
{
	Ribbon();
	const int32 N = FMath::Max(2, FMath::CeilToInt32(Metres / 0.75f));
	const float P0 = Pitch, Y0 = Yaw, B0 = Bank, H0 = Half, C0 = Bowl, R0 = Rail;
	for (int32 i = 1; i <= N; ++i)
	{
		const float K = (float)i / N, Mid = (i - 0.5f) / N, S = K * K * (3.f - 2.f * K), Sm = Mid * Mid * (3.f - 2.f * Mid);
		// the middle of the piece decides where it ends, the end of it how it looks there
		const FVector D = FRotator(FMath::Lerp(P0, PitchEnd, Sm), Y0 + Turn * Sm, 0).Vector();
		P += D * (Metres / N);
		Pitch = FMath::Lerp(P0, PitchEnd, S);
		Yaw = Y0 + Turn * S;
		Bank = FMath::Lerp(B0, BankEnd, S);
		const float W = FMath::Min(1.f, K * Metres / FMath::Min(Metres, 6.f)), Ws = W * W * (3.f - 2.f * W);
		Half = FMath::Lerp(H0, WantHalf, Ws);
		Bowl = FMath::Lerp(C0, WantBowl, Ws);
		Rail = FMath::Lerp(R0, WantRail, Ws);
		Put(L.Ribbons.Last());
	}
	return *this;
}

FBellyTurtle& FBellyTurtle::Loop(float Radius, float Shift)
{
	Ribbon();
	const FVector From = P, F = Fwd(), R = Right();
	const int32 N = FMath::CeilToInt32(UE_TWO_PI * Radius / 0.6f);
	for (int32 i = 1; i <= N; ++i)
	{
		const double K = (double)i / N, A = K * UE_DOUBLE_TWO_PI;
		FBellyRibbon::FPoint& Q = L.Ribbons.Last().Points.AddDefaulted_GetRef();
		Q.P = From + F * (Radius * FMath::Sin(A)) + FVector(0, 0, Radius * (1.0 - FMath::Cos(A))) + R * (Shift * K * K * (3.0 - 2.0 * K));
		Q.F = F * FMath::Cos(A) + FVector(0, 0, FMath::Sin(A));
		Q.U = FVector(0, 0, FMath::Cos(A)) - F * FMath::Sin(A);
		Q.R = R;
		Q.Half = Half;
		Q.Bowl = Bowl;
		Q.Rail = FMath::Max(Rail, 0.6f);
		L.Way.Add(Q.P + Q.U * 0.3);
	}
	P = From + R * Shift;
	Pitch = Bank = 0.f;
	return *this;
}

FBellyTurtle& FBellyTurtle::Hop(float Metres, float Up, float Side, float Arc)
{
	Close();
	const FVector From = P;
	P = P + Fwd() * Metres + Right() * Side + FVector(0, 0, Up);
	const int32 N = FMath::Max(2, FMath::CeilToInt32(FVector::Dist(From, P) / 1.0));
	for (int32 i = 1; i <= N; ++i)
	{
		const double K = (double)i / N;
		L.Way.Add(FMath::Lerp(From, P, K) + FVector(0, 0, 4.0 * Arc * K * (1.0 - K)));
	}
	if (Up > 1.2f && Metres <= 0.5f)
	{
		// a wall is a wall all the way down: who jumps too late gets a bump on the head and another go, not the sea
		constexpr double Deep = 0.45, Lip = 0.06;
		const double High = (Up + 1.3 - Lip) * 0.5;
		Cliff = L.Parts.Num();
		FBellyPart& Q = L.Parts.AddDefaulted_GetRef();
		Q.Half = FVector(Deep, WantHalf - 0.03, High);
		Q.Rot = FRotator(0, Yaw, 0).Quaternion();
		Q.At = P + Fwd() * Deep - FVector(0, 0, Lip + High);
	}
	Pitch = Bank = 0.f;
	return *this;
}

FBellyPart& FBellyTurtle::Slab(float HalfX, float HalfY, EBellyStuff S, float HalfZ)
{
	Close();
	FBellyPart& Q = L.Parts.AddDefaulted_GetRef();
	Q.Stuff = S;
	Q.Half = FVector(HalfX, HalfY, HalfZ);
	Q.Rot = FRotator(0, Yaw, 0).Quaternion();
	Q.At = P + Fwd() * HalfX - FVector(0, 0, HalfZ);
	const int32 N = FMath::Max(1, FMath::RoundToInt32(HalfX * 2.f));
	const FVector From = P;
	for (int32 i = 1; i <= N; ++i) L.Way.Add(From + Fwd() * (HalfX * 2.0 * i / N));
	P = From + Fwd() * (HalfX * 2.0);
	return Q;
}

FBellyPart& FBellyTurtle::Seal(float Side, float Ahead, float Punch)
{
	FBellyPart& Q = L.Parts.AddDefaulted_GetRef();
	Q.Shape = EBellyShape::Ball;
	Q.Stuff = EBellyStuff::Prop;
	Q.Half = FVector(0.72);
	Q.At = Spot(Side, 0.45, Ahead);
	Q.Rot = FRotator(0, Yaw + 180.f + (Side > 0.f ? 25.f : -25.f), 0).Quaternion();
	Q.Punch = Punch;
	Q.Model = TEXT("seal");
	Q.ModelShift = FVector(0, 0, -0.45);
	return Q;
}

FBellyPart& FBellyTurtle::Sweeper(float Reach, float DegreesASecond, float Phase, float Ahead)
{
	FBellyPart& Q = L.Parts.AddDefaulted_GetRef();
	Q.Stuff = EBellyStuff::Prop;
	Q.Half = FVector(Reach, 0.24, 0.24);
	Q.At = Spot(0, 0.62, Ahead);
	Q.Rot = FRotator(0, Yaw, 0).Quaternion();
	Q.Move.Spin = DegreesASecond;
	Q.Move.Phase = Phase;
	Q.Punch = 9.5f;
	Q.Model = TEXT("*pole");
	return Q;
}

FBellyPart& FBellyTurtle::Pendulum(const TCHAR* Model, float Radius, float Rope, float Swing, float Every, float Phase, float Ahead, float Side)
{
	FBellyPart& Q = L.Parts.AddDefaulted_GetRef();
	Q.Shape = EBellyShape::Ball;
	Q.Stuff = EBellyStuff::Prop;
	Q.Half = FVector(Radius);
	Q.At = Spot(Side, Radius + 0.18, Ahead);
	Q.Rot = FRotator(0, Yaw + 90.f, 0).Quaternion();
	Q.Move.Every = Every;
	Q.Move.Phase = Phase;
	Q.Move.Swing = Swing;
	Q.Move.Axis = Fwd();
	Q.Move.Pivot = FVector(0, 0, Rope);
	Q.Punch = 13.f;
	Q.Model = Model;
	return Q;
}

FBellyPart& FBellyTurtle::Stomper(float Side, float Every, float Phase, float Ahead)
{
	FBellyPart& Q = L.Parts.AddDefaulted_GetRef();
	Q.Stuff = EBellyStuff::Prop;
	Q.Half = FVector(0.85, 0.85, 1.5);
	Q.At = Spot(Side, 1.55 + 1.9, Ahead);
	Q.Rot = FRotator(0, Yaw + 180.f, 0).Quaternion();
	Q.Move.Slide = FVector(0, 0, 1.9);
	Q.Move.Every = Every;
	Q.Move.Phase = Phase;
	Q.bDeadly = true;
	Q.Model = TEXT("find_moai");
	return Q;
}

FBellyPart& FBellyTurtle::Slider(const TCHAR* Model, const FVector& HalfSize, float Way, float Every, float Phase, float Ahead)
{
	FBellyPart& Q = L.Parts.AddDefaulted_GetRef();
	Q.Stuff = EBellyStuff::Prop;
	Q.Half = HalfSize;
	Q.At = Spot(0, HalfSize.Z + 0.03, Ahead);
	Q.Rot = FRotator(0, Yaw + 180.f, 0).Quaternion();
	Q.Move.Slide = Right() * Way;
	Q.Move.Every = Every;
	Q.Move.Phase = Phase;
	Q.Punch = 8.5f;
	Q.Model = Model;
	return Q;
}

FBellyPart& FBellyTurtle::Orca(float Side, float High, float Every, float Phase, float Ahead)
{
	FBellyPart& Q = L.Parts.AddDefaulted_GetRef();
	Q.Shape = EBellyShape::Ball;
	Q.Stuff = EBellyStuff::Prop;
	Q.Half = FVector(1.05);
	Q.At = Spot(0, -3.2, Ahead);
	Q.Move.bLeap = true;
	Q.Move.Slide = Right() * Side + FVector(0, 0, High + 3.2);
	Q.Move.Every = Every;
	Q.Move.Phase = Phase;
	Q.bDeadly = true;
	Q.Model = TEXT("orca");
	return Q;
}

FBellyPart& FBellyTurtle::Rock(const TCHAR* Model, float Radius, float Side, float Ahead, float Scale)
{
	FBellyPart& Q = L.Parts.AddDefaulted_GetRef();
	Q.Shape = EBellyShape::Drum;
	Q.Stuff = EBellyStuff::Prop;
	Q.Half = FVector(Radius, Radius, 1.1);
	Q.At = Spot(Side, 1.0, Ahead);
	Q.Rot = FRotator(0, Yaw + 180.f, 0).Quaternion();
	Q.Model = Model;
	Q.ModelScale = Scale;
	Q.ModelShift = FVector(0, 0, -1.0);
	return Q;
}

void FBellyTurtle::Checkpoint()
{
	FBellyZone& Z = L.Zones.AddDefaulted_GetRef();
	Z.Kind = EBellyZone::Checkpoint;
	Z.At = Spot(0, 0.7);
	Z.Rot = FRotator(0, Yaw, 0).Quaternion();
	Z.Half = FVector(1.2, FMath::Max(Half, 2.f) + 1.0, 5.0);
	Z.Yaw = Yaw;
}

void FBellyTurtle::Finish(bool bFake)
{
	FBellyZone& Z = L.Zones.AddDefaulted_GetRef();
	Z.Kind = bFake ? EBellyZone::FakeFinish : EBellyZone::Finish;
	Z.At = Spot(0, 0.7);
	Z.Rot = FRotator(0, Yaw, 0).Quaternion();
	Z.Half = FVector(1.0, FMath::Max(Half, 2.f) + 1.0, 6.0);
	Z.Yaw = Yaw;
}

void FBellyTurtle::Toaster(float Metres, float Up, float High, float Side)
{
	// the same numbers as in BellySim::Tick, so that it lands where it should
	constexpr double Gu = 23.0, Gd = BellySim::GravityDown * 0.8;
	const double Top = FMath::Max((double)High, Up + 0.5), Vz = FMath::Sqrt(2.0 * Gu * Top), T = Vz / Gu + FMath::Sqrt(2.0 * (Top - Up) / Gd);
	FBellyZone& Z = L.Zones.AddDefaulted_GetRef();
	Z.Kind = EBellyZone::Launch;
	Z.At = Spot(0, 0.45, 0.0);
	Z.Rot = FRotator(0, Yaw, 0).Quaternion();
	Z.Half = FVector(0.75, 0.75, 0.6);
	// comes down a little behind the edge, not on it
	Z.Push = (Fwd() * (Metres + 1.8) + Right() * Side) / T + FVector(0, 0, Vz);
	Z.Yaw = Yaw;
	Hop(Metres, Up, Side, High - FMath::Max(Up, 0.f) * 0.5f);
}

void FBellyTurtle::Boost(float Speed, float Metres)
{
	FBellyZone& Z = L.Zones.AddDefaulted_GetRef();
	Z.Kind = EBellyZone::Boost;
	Z.Rot = FRotator(Pitch, Yaw, 0).Quaternion();
	Z.At = P + Z.Rot.GetForwardVector() * (Metres * 0.5) + FVector(0, 0, 0.4);
	Z.Half = FVector(Metres * 0.5, 1.7, 0.9);
	Z.Push = Z.Rot.GetForwardVector() * Speed;
	Z.Yaw = Yaw;
}

void FBellyTurtle::Fish(float Side, float Up, float Ahead)
{
	FBellyZone& Z = L.Zones.AddDefaulted_GetRef();
	Z.Kind = EBellyZone::Fish;
	Z.At = Spot(Side, Up, Ahead);
	Z.Half = FVector(0.95);
}

void FBellyTurtle::Sign(const TCHAR* Text, float Ahead)
{
	FBellyZone& Z = L.Zones.AddDefaulted_GetRef();
	Z.Kind = EBellyZone::Sign;
	Z.At = Spot(0, 1.0, Ahead);
	Z.Rot = FRotator(0, Yaw, 0).Quaternion();
	Z.Half = FVector(1.5, 9.0, 6.0);
	Z.Text = Text;
}

void FBellyTurtle::Wind(float Side, float Metres, float Every, float Phase, float Up)
{
	FBellyZone& Z = L.Zones.AddDefaulted_GetRef();
	Z.Kind = EBellyZone::Wind;
	Z.Rot = FRotator(0, Yaw, 0).Quaternion();
	Z.At = Spot(0, 2.0, Metres * 0.5);
	Z.Half = FVector(Metres * 0.5, 9.0, 8.0);
	Z.Push = Right() * Side + FVector(0, 0, Up);
	Z.Every = Every;
	Z.Phase = Phase;
}

void FBellyTurtle::Fan(float Side, const TCHAR* Clip, float Up, float Ahead)
{
	const FVector At = Spot(Side, Up, Ahead);
	FBellyPart& Q = L.Parts.AddDefaulted_GetRef();
	Q.Shape = EBellyShape::Drum;
	Q.Stuff = EBellyStuff::Snow;
	Q.Half = FVector(0.95, 0.95, 0.5);
	Q.At = At - FVector(0, 0, 0.5);
	L.Fans.Add({ At, (float)FRotator::NormalizeAxis(Yaw + (Side > 0.f ? -115.f : 115.f)), Clip });
}

void FBellyTurtle::Decor(const TCHAR* Model, float Side, float Up, float Ahead, float Turn, float Scale)
{
	L.Decor.Add({ Model, Spot(Side, Up, Ahead), FRotator(0, Yaw + Turn, 0), Scale });
}

// ------------------------------------------------------------------------------------------------ the levels

namespace
{
	using enum EBellyStuff;

	/** The place behind the finish line: flat, with snow to stop in and somebody to be proud of you */
	void Party(FBellyTurtle& T)
	{
		T.Go(8, 0);
		T.Finish();
		T.Fan(T.Half + 1.6f, TEXT("cheer"));
		T.Fan(-T.Half - 1.6f, TEXT("dance"));
		T.Go(3, 0);
		T.Make(Snow).Shape(5.f).Go(16, 0);
		T.Decor(TEXT("find_moai"), 0, 0, 3.f, 180.f, 1.6f);
		T.Fan(3.2f, TEXT("clap"), 0.02f, -3.f);
	}

	void Level1(FBellyLevel& L)
	{
		L.Name = TEXT("Baby's First Belly");
		L.Motto = TEXT("It is a slide. How hard can it be?");
		L.Hour = 190.0;
		FBellyTurtle T(L);
		T.Shape(4.f, 0.5f, 0.9f).Go(7, 0);
		T.Sign(TEXT("Welcome. You are a penguin. You have legs. We will not be using them."), -4.f);
		T.Go(16, -11).Go(16, -11);
		T.Fan(6.2f, TEXT("wave"));
		T.Go(26, -9, 55, 10).Go(12, -9, 0, 0);
		T.Fish(0.f);
		T.Go(24, -8, -70, -10).Go(10, -4);
		T.Sign(TEXT("There is a hole ahead. Space makes it somebody else's problem."), -8.f);
		T.Checkpoint();
		T.Go(8, -10).Go(8, 0);
		T.Hop(4.5f, -1.2f, 0, 0.8f);
		T.Go(14, -6).Go(12, -10);
		T.Fan(-6.f, TEXT("clap"));
		T.Shape(3.4f, 0.3f, 0.f).Go(24, -7, 50, 9);
		T.Sign(TEXT("We took the railings away. You were getting comfortable."), -20.f);
		T.Fish(-2.2f);
		T.Go(14, -3, 0, 0);
		T.Checkpoint();
		T.Go(8, 0);
		T.Sign(TEXT("In the air, press Shift. Belly hits ice, belly bounces. Science."), -4.f);
		T.Hop(0.4f, 2.1f, 0, 1.6f);
		T.Shape(3.4f).Go(9, 0);
		T.Fish(0.f, 2.6f);
		T.Go(16, -13).Go(26, -9, -80, -13).Go(14, -8, 0, 0);
		T.Hop(6.f, -1.5f, 0, 1.f);
		T.Go(12, -4);
		Party(T);
	}

	void Level2(FBellyLevel& L)
	{
		L.Name = TEXT("Banana Bends");
		L.Motto = TEXT("Turns to the left. Turns to the right. Turns to regret.");
		L.Mood = 1;
		L.Hour = 240.0;
		L.IceTop = FLinearColor(1.f, 0.80f, 0.62f);
		L.IceDeep = FLinearColor(0.66f, 0.26f, 0.38f);
		FBellyTurtle T(L);
		T.Shape(3.6f).Go(6, 0);
		T.Sign(TEXT("Banked corners. The bank is not insured."), -3.f);
		T.Go(14, -14).Go(24, -10, 85, 20).Go(10, -8, 0, 4);
		T.Fish(2.4f);
		T.Go(26, -10, -100, -22).Go(8, -8, 0, 0);
		T.Checkpoint();
		T.Shape(2.8f).Go(18, -11, 40, 10).Go(18, -11, -60, -14).Go(18, -11, 60, 14).Go(14, -8, -30, 0);
		T.Fan(-5.f, TEXT("laugh"));
		T.Fish(0.f, 1.8f);
		T.Hop(6.f, -1.f, 0, 1.f);
		T.Shape(3.f).Go(10, -6);
		T.Checkpoint();
		T.Sign(TEXT("This one goes all the way around. So will your lunch."));
		T.Shape(3.4f, 0.9f, 0.8f).Go(46, -9, 190, 22);
		T.Go(42, -9, 170, 22).Shape(3.2f).Go(12, -6, 0, 0);
		T.Fish(-2.2f);
		T.Checkpoint();
		T.Shape(2.1f).Go(16, -9, -35, -8).Go(16, -9, 45, 10).Go(16, -9, -45, -10);
		T.Sign(TEXT("Narrower. You looked like you had it under control."), -40.f);
		T.Go(12, -4, 0, 0);
		T.Hop(7.f, -1.4f, 0, 1.2f);
		T.Shape(2.6f).Go(12, -3);
		Party(T);
	}

	void Level3(FBellyLevel& L)
	{
		L.Name = TEXT("Seal of Disapproval");
		L.Motto = TEXT("They are not in your way. You are in theirs.");
		L.Mood = 3;
		L.Hour = 160.0;
		L.IceTop = FLinearColor(1.f, 0.80f, 0.92f);
		L.IceDeep = FLinearColor(0.46f, 0.36f, 0.80f);
		FBellyTurtle T(L);
		T.Shape(4.4f).Go(7, 0);
		T.Sign(TEXT("Seals. Soft to look at. Not soft."), -3.f);
		T.Go(14, -9);
		T.Seal(-1.6f);
		T.Go(9, -8);
		T.Seal(1.8f);
		T.Go(9, -8);
		T.Seal(-2.4f); T.Seal(0.9f);
		T.Fish(-0.7f);
		T.Go(16, -8, 45, 8).Go(8, -4, 0, 0);
		T.Checkpoint();
		T.Go(12, -10);
		T.Seal(0.f);
		T.Go(8, -9);
		T.Seal(-2.8f); T.Seal(2.8f);
		T.Go(8, -9);
		T.Seal(0.f);
		T.Go(10, -5);
		T.Fan(6.6f, TEXT("facepalm"));
		T.Hop(4.8f, -0.6f, 0, 1.f);
		T.Shape(3.4f).Go(8, 0);
		T.Checkpoint();
		T.Sign(TEXT("Hold on to something. You have flippers, so: good luck."));
		T.Go(16, -18).Go(9, 0);
		T.Boost(27.f, 5.f);
		T.Go(7, 0);
		T.Loop(4.2f, 7.6f);
		T.Go(14, -2);
		T.Fish(0.f, 1.4f);
		T.Shape(3.6f, 0.3f, 0.6f).Go(26, -7, -90, -18).Go(8, -3, 0, 0);
		T.Checkpoint();
		T.Sign(TEXT("One of them is asleep. We did not say which."));
		T.Shape(3.f).Go(8, -8);
		T.Seal(-1.7f); T.Seal(0.2f);
		T.Go(10, -8);
		T.Seal(1.7f); T.Seal(-0.2f);
		T.Go(10, -8);
		T.Seal(-1.7f); T.Seal(0.2f);
		T.Fish(2.1f);
		T.Go(12, -3);
		T.Hop(6.5f, -0.8f, 0, 1.2f);
		T.Go(8, 0);
		Party(T);
	}

	void Level4(FBellyLevel& L)
	{
		L.Name = TEXT("The Belly Trampoline");
		L.Motto = TEXT("What goes down must come up. That is the bad news.");
		L.Hour = 120.0;
		L.IceTop = FLinearColor(0.70f, 1.f, 0.90f);
		L.IceDeep = FLinearColor(0.08f, 0.50f, 0.52f);
		FBellyTurtle T(L);
		T.Shape(3.6f).Go(10, 0);
		T.Sign(TEXT("Walls. Hop, Shift, bounce. Press Space as you hit the ice to bounce higher."), -6.f);
		T.Hop(0.3f, 2.2f, 0, 1.4f);
		T.Go(9, 0);
		T.Hop(0.3f, 2.4f, 0, 1.4f);
		T.Go(9, 0);
		T.Fish(0.f, 3.f);
		T.Checkpoint();
		T.Go(10, -10).Go(5, 0);
		T.Hop(1.f, -0.5f, 0, 0.3f);
		T.Slab(2.6f, 2.6f, Jelly);
		T.Sign(TEXT("Jelly. Origin unknown. Slam it with Shift and it slams back."), -4.f);
		T.Hop(3.f, 4.4f, 0, 1.5f);
		T.Shape(3.2f).Go(10, 0);
		T.Fan(5.2f, TEXT("cheer"));
		T.Checkpoint();
		T.Hop(2.f, -1.f, 0, 0.4f);
		T.Slab(2.f, 2.f, Jelly);
		T.Hop(3.f, 1.6f, 0, 2.6f);
		T.Slab(2.f, 2.f, Jelly);
		T.Hop(3.f, 1.6f, 0, 2.6f);
		T.Slab(2.f, 2.f, Jelly);
		T.Fish(0.f, 5.5f, -2.f);
		T.Hop(3.f, 3.2f, 0, 2.f);
		T.Shape(2.8f).Go(10, 0);
		T.Checkpoint();
		T.Sign(TEXT("Statistically, most penguins turn around here."));
		T.Yaw += 90.f;
		T.Go(5, 0);
		T.Hop(0.3f, 2.3f, 0, 1.4f);
		T.Go(4.5f, 0);
		T.Hop(0.3f, 2.3f, 0, 1.4f);
		T.Go(4.5f, 0);
		T.Hop(0.3f, 2.3f, 0, 1.4f);
		T.Shape(2.4f).Go(8, 0);
		T.Fish(1.8f);
		T.Checkpoint();
		T.Go(14, -16).Go(20, -12, 70, 14).Go(10, 0, 0, 0);
		T.Hop(4.f, -2.f, 0, 0.6f);
		T.Slab(2.4f, 2.4f, Jelly);
		T.Hop(5.f, 3.4f, 0, 2.4f);
		T.Shape(2.8f).Go(8, 0);
		Party(T);
	}

	void Level5(FBellyLevel& L)
	{
		L.Name = TEXT("Household Appliances");
		L.Motto = TEXT("The fridge is running. You had better, too.");
		L.Hour = 60.0;
		L.IceTop = FLinearColor(0.96f, 0.92f, 0.70f);
		L.IceDeep = FLinearColor(0.52f, 0.36f, 0.14f);
		FBellyTurtle T(L);
		T.Shape(3.6f).Go(8, 0);
		T.Sign(TEXT("Somebody hung up the kitchen."), -4.f);
		T.Go(14, -9);
		T.Pendulum(TEXT("find_fridge"), 1.0f, 8.f, 34.f, 3.2f);
		T.Go(12, -8);
		T.Pendulum(TEXT("find_anchor"), 0.9f, 8.f, 36.f, 2.8f, 0.4f);
		T.Go(12, -8);
		T.Pendulum(TEXT("find_toaster"), 0.8f, 7.f, 40.f, 2.4f, 0.7f);
		T.Fish(-2.4f);
		T.Go(8, -3);
		T.Checkpoint();
		T.Go(22, -8, 70, 14).Go(8, 0, 0, 0);
		T.Shape(4.6f).Go(9, 0);
		T.Sweeper(4.3f, 95.f);
		T.Sign(TEXT("The pole goes round. The pole has always gone round."), -8.f);
		T.Go(13, 0);
		T.Sweeper(4.3f, -120.f, 0.3f);
		T.Fish(3.2f);
		T.Go(9, 0);
		T.Fan(-6.8f, TEXT("nope"));
		T.Checkpoint();
		T.Go(10, -9).Go(4, -4);
		T.Hop(6.f, -1.f, 0, 1.f);
		T.Shape(3.f).Go(12, 0);
		T.Slider(TEXT("find_fridge"), FVector(0.6, 0.65, 1.0), 2.3f, 2.6f, 0.f);
		T.Go(8, 0);
		T.Slider(TEXT("find_fridge"), FVector(0.6, 0.65, 1.0), 2.3f, 2.2f, 0.5f);
		T.Go(8, 0);
		T.Slider(TEXT("find_boombox"), FVector(0.5, 0.8, 0.6), 2.4f, 1.8f, 0.2f);
		T.Go(8, 0);
		T.Checkpoint();
		T.Sign(TEXT("Now the heads. They mean well. They are heavy."));
		T.Go(9, 0);
		T.Stomper(-1.5f, 2.4f, 0.f); T.Stomper(1.5f, 2.4f, 0.5f);
		T.Go(8, 0);
		T.Stomper(-1.5f, 2.f, 0.3f); T.Stomper(1.5f, 2.f, 0.8f);
		T.Fish(0.f, 0.7f, 2.5f);
		T.Go(8, 0);
		T.Checkpoint();
		T.Shape(2.6f).Go(16, -14);
		T.Pendulum(TEXT("find_moai"), 1.0f, 9.f, 30.f, 2.6f, 0.1f);
		T.Go(12, -8);
		T.Pendulum(TEXT("find_moai"), 1.0f, 9.f, 30.f, 2.6f, 0.6f);
		T.Go(10, -2);
		T.Hop(7.f, -1.f, 0, 1.2f);
		T.Go(8, 0);
		Party(T);
	}

	void Level6(FBellyLevel& L)
	{
		L.Name = TEXT("Toast of the Town");
		L.Motto = TEXT("Please remain seated until you have been launched.");
		L.Mood = 1;
		L.Hour = 300.0;
		L.IceTop = FLinearColor(1.f, 0.72f, 0.50f);
		L.IceDeep = FLinearColor(0.52f, 0.14f, 0.22f);
		FBellyTurtle T(L);
		T.Shape(3.2f).Go(8, 0);
		T.Sign(TEXT("Toaster. Lie on it. Trust it."), -4.f);
		T.Toaster(14.f, 3.f, 6.f);
		T.Shape(3.f).Go(10, 0);
		T.Fish(0.f, 0.8f, -4.f);
		T.Go(4, 0);
		T.Toaster(16.f, 2.f, 7.f);
		T.Slab(2.6f, 2.6f, Snow);
		T.Checkpoint();
		T.Sign(TEXT("That ice has been here for ten thousand years. It will not survive you."));
		for (int32 i = 0; i < 5; ++i) { T.Hop(2.2f, i % 2 ? 0.4f : -0.2f, i % 2 ? 1.f : -1.f, 0.9f); T.Slab(1.5f, 1.5f, Crumble); }
		T.Hop(2.4f, 0.2f, 0, 0.9f);
		T.Shape(2.6f).Go(8, 0);
		T.Fan(4.8f, TEXT("shrug"));
		T.Checkpoint();
		T.Go(12, -12).Go(20, -9, -75, -16).Go(6, 0, 0, 0);
		T.Fish(-1.8f);
		T.Hop(3.f, 0.f, 0, 0.8f);
		for (int32 i = 0; i < 3; ++i)
		{
			FBellyPart& Q = T.Slab(2.f, 1.8f);
			Q.Move.Slide = T.Right() * 2.6;
			Q.Move.Every = 4.4f - i * 0.4f;
			Q.Move.Phase = i * 0.37f;
			T.Hop(2.8f, 0.3f, 0, 0.9f);
		}
		T.Shape(2.6f).Go(7, 0);
		T.Checkpoint();
		T.Sign(TEXT("Toast, but with consequences."));
		T.Go(3, 0);
		T.Toaster(15.f, 3.5f, 7.f);
		T.Slab(1.9f, 1.9f, Crumble);
		T.Hop(2.f, 0, 0, 0.8f);
		T.Slab(1.4f, 1.4f, Crumble);
		T.Hop(2.f, 0, 0, 0.8f);
		T.Shape(1.8f).Go(5, 0);
		T.Toaster(17.f, 1.f, 8.f);
		T.Shape(2.4f).Go(10, 0);
		T.Fish(1.6f);
		T.Checkpoint();
		T.Go(14, -15).Go(14, -10, 35, 8).Go(6, 2, 0, 0);
		T.Hop(8.f, -1.f, 0, 1.4f);
		T.Go(9, 0);
		Party(T);
	}

	void Level7(FBellyLevel& L)
	{
		L.Name = TEXT("Orca Traffic Control");
		L.Motto = TEXT("Look left. Look right. Look down.");
		L.Mood = 2;
		L.Hour = 600.0;
		L.Aurora = 1.f;
		L.IceTop = FLinearColor(0.50f, 0.92f, 1.f);
		L.IceDeep = FLinearColor(0.05f, 0.30f, 0.62f);
		FBellyTurtle T(L);
		T.Shape(3.4f).Go(8, 0);
		T.Sign(TEXT("They are called killer whales because the other name was taken."), -4.f);
		T.Go(12, -7).Go(8, 0);
		T.Orca(8.f, 2.4f, 4.6f, 0.f, 2.f);
		T.Hop(4.f, 0, 0, 0.8f);
		T.Go(12, 0);
		T.Orca(-8.f, 2.4f, 4.2f, 0.4f, 2.f);
		T.Hop(4.f, 0, 0, 0.8f);
		T.Go(8, 0);
		T.Fish(2.4f);
		T.Checkpoint();
		T.Go(18, -4, 60, 8).Go(6, 0, 0, 0);
		T.Sign(TEXT("Three lanes. No lights. No survivors so far today."));
		for (int32 i = 0; i < 4; ++i)
		{
			T.Hop(2.6f, 0.f, i % 2 ? 1.2f : -1.2f, 0.9f);
			T.Slab(1.9f, 1.9f);
			if (i < 3) T.Orca(i % 2 ? 7.f : -7.f, 2.6f, 3.8f, i * 0.33f, 1.3f);
		}
		T.Hop(2.6f, 0.f, 0, 0.9f);
		T.Shape(2.8f).Go(7, 0);
		T.Fan(-4.8f, TEXT("point"));
		T.Checkpoint();
		T.Go(6, 0);
		T.Hop(2.5f, 0.f, 0, 0.7f);
		for (int32 i = 0; i < 4; ++i)
		{
			FBellyPart& Q = T.Slab(1.7f, 1.7f, Blink);
			Q.Move.Every = 3.6f;
			Q.Move.Phase = 1.f - i * 0.24f;
			T.Hop(2.2f, 0.25f, 0, 0.8f);
		}
		T.Shape(2.6f).Go(8, 0);
		T.Sign(TEXT("The ice comes and goes. We have written to the manufacturer."), -36.f);
		T.Fish(0.f, 2.4f);
		T.Checkpoint();
		T.Go(10, -10).Go(8, 0);
		T.Boost(20.f, 4.f);
		T.Go(8, 4);
		T.Orca(9.f, 3.6f, 3.4f, 0.1f, 5.f);
		T.Hop(11.f, -0.4f, 0, 1.6f);
		T.Shape(3.f).Go(14, 0);
		T.Seal(-1.4f, -4.f); T.Seal(1.6f, 0.f);
		T.Fish(-2.f);
		T.Go(8, 0);
		T.Orca(-8.f, 2.6f, 3.4f, 0.5f, 2.5f);
		T.Hop(5.f, 0, 0, 1.f);
		T.Go(7, 0);
		Party(T);
	}

	void Level8(FBellyLevel& L)
	{
		L.Name = TEXT("Gone With the Wind");
		L.Motto = TEXT("Frankly, my dear, you should have worn a scarf.");
		L.Mood = 4;
		L.Hour = 220.0;
		L.Storm = 0.42f;
		L.IceTop = FLinearColor(0.82f, 0.92f, 0.94f);
		L.IceDeep = FLinearColor(0.20f, 0.42f, 0.46f);
		FBellyTurtle T(L);
		T.Shape(3.2f).Go(8, 0);
		T.Sign(TEXT("Light breeze from the left. And from the right. And from below."), -4.f);
		T.Go(8, -8);
		T.Wind(9.f, 30.f, 4.f, 0.f);
		T.Go(18, -8);
		T.Fish(-2.f);
		T.Go(12, -8);
		T.Wind(-10.f, 26.f, 3.4f, 0.3f);
		T.Go(26, -7).Go(6, 0);
		T.Checkpoint();
		T.Shape(1.5f).Go(10, 0);
		T.Sign(TEXT("Balance beam. Judges are watching. They have gone home."), -8.f);
		T.Wind(5.5f, 26.f, 4.4f, 0.5f);
		T.Go(13, -3, 20).Go(13, -3, -20);
		T.Fish(0.f, 1.7f);
		T.Shape(2.6f).Go(8, 0);
		T.Checkpoint();
		T.Fan(4.8f, TEXT("wave"));
		T.Go(5, 0);
		T.Wind(0.f, 20.f, 0.f, 0.f, 15.f);
		T.Sign(TEXT("Updraft. Open the flippers and think of nothing."));
		T.Hop(13.f, 2.f, 0, 3.f);
		T.Shape(2.8f).Go(10, 0);
		T.Checkpoint();
		T.Go(14, -16).Go(10, 0);
		T.Boost(27.f, 5.f);
		T.Go(7, 0);
		T.Loop(4.2f, -6.6f);
		T.Go(10, 0);
		T.Fish(1.8f);
		T.Shape(1.9f).Go(6, -4);
		T.Wind(-7.f, 34.f, 3.2f, 0.2f);
		T.Go(16, -8, 45, 8).Go(16, -8, -45, -8).Go(8, 0, 0, 0);
		T.Checkpoint();
		T.Sign(TEXT("The wind has a favourite direction. It is wherever you are not looking."));
		T.Wind(8.f, 24.f, 2.8f, 0.f);
		for (int32 i = 0; i < 4; ++i) { T.Hop(2.8f, 0.1f, 0, 0.9f); T.Slab(1.7f, 1.7f, i == 2 ? Crumble : Ice); }
		T.Hop(2.8f, 0.f, 0, 0.9f);
		T.Shape(2.4f).Go(8, 0);
		Party(T);
	}

	void Level9(FBellyLevel& L)
	{
		L.Name = TEXT("Trust Issues");
		L.Motto = TEXT("Everything here is exactly what it looks like.");
		L.Mood = 2;
		L.Hour = 640.0;
		L.Meteors = 0.8f;
		L.IceTop = FLinearColor(0.80f, 0.70f, 1.f);
		L.IceDeep = FLinearColor(0.26f, 0.10f, 0.52f);
		FBellyTurtle T(L);
		T.Shape(3.4f).Go(9, 0);
		T.Sign(TEXT("Perfectly safe."), -5.f);
		// two ways on: the obvious one is not there. Real ice has cracks in it
		T.Hop(2.6f, 0, -2.2f, 0.8f);
		{ const FVector P0 = T.P; T.Slab(2.f, 1.6f); FBellyPart& F = L.Parts.AddDefaulted_GetRef(); F.Stuff = Fake; F.Half = FVector(2.0, 1.6, 0.45); F.Rot = FRotator(0, T.Yaw, 0).Quaternion(); F.At = P0 + T.Right() * 4.4 + T.Fwd() * 2.0 - FVector(0, 0, 0.45); }
		T.Sign(TEXT("Real ice has cracks in it. Remember that. Or do not."), -2.f);
		T.Hop(2.6f, 0, 4.4f, 0.8f);
		{ const FVector P0 = T.P; T.Slab(2.f, 1.6f); FBellyPart& F = L.Parts.AddDefaulted_GetRef(); F.Stuff = Fake; F.Half = FVector(2.0, 1.6, 0.45); F.Rot = FRotator(0, T.Yaw, 0).Quaternion(); F.At = P0 - T.Right() * 4.4 + T.Fwd() * 2.0 - FVector(0, 0, 0.45); }
		T.Hop(2.6f, 0, -2.2f, 0.8f);
		T.Shape(3.f).Go(8, 0);
		T.Checkpoint();
		T.Go(16, -11).Go(20, -8, 60, 12).Go(8, 0, 0, 0);
		T.Finish(true);
		T.Fan(5.f, TEXT("cheer"));
		T.Fan(-5.f, TEXT("cheer"));
		T.Sign(TEXT("CONGRATULATIONS! You did it! ... No. You did not."), 1.5f);
		T.Go(6, 0);
		T.Hop(3.f, -0.5f, 0, 0.7f);
		T.Shape(2.4f).Go(7, 0);
		T.Fish(0.f);
		T.Checkpoint();
		T.Hop(2.4f, 0.f, 0, 0.8f);
		for (int32 i = 0; i < 5; ++i)
		{
			const EBellyStuff S = i % 2 ? Blink : Crumble;
			FBellyPart& Q = T.Slab(1.6f, 1.6f, S);
			if (S == Blink) { Q.Move.Every = 3.2f; Q.Move.Phase = 0.2f * i; }
			T.Hop(2.3f, 0.35f, i % 2 ? -1.3f : 1.3f, 0.9f);
		}
		T.Shape(2.6f).Go(8, 0);
		T.Checkpoint();
		T.Sign(TEXT("The arrow points the right way. It is about how fast."));
		T.Go(8, 0);
		T.Boost(19.f, 4.f);
		T.Go(8, 0);
		T.Hop(9.f, 0.2f, 0, 1.3f);
		T.Shape(3.f).Go(12, 0);
		T.Seal(0.f, -2.f, 14.f);
		T.Fish(2.2f);
		T.Go(8, 0);
		T.Sweeper(2.9f, 150.f);
		T.Go(8, 0);
		T.Checkpoint();
		T.Sign(TEXT("Nearly there. We have said that before."));
		T.Go(4, 0);
		T.Toaster(13.f, 2.f, 6.f);
		T.Slab(1.8f, 1.8f, Jelly);
		T.Hop(3.4f, 3.f, 0, 2.f);
		T.Shape(2.2f).Go(8, 0);
		T.Fish(0.f, 2.2f);
		T.Checkpoint();
		T.Go(14, -13).Go(18, -10, -70, -16).Go(8, 0, 0, 0);
		T.Finish(true);
		T.Sign(TEXT("Fool me once."), 1.5f);
		T.Go(5, 0);
		T.Hop(6.f, -0.6f, 0, 1.f);
		T.Go(7, 0);
		Party(T);
	}

	void Level10(FBellyLevel& L)
	{
		L.Name = TEXT("The Tip");
		L.Motto = TEXT("One checkpoint. It is at the start.");
		L.Hour = 440.0;
		L.Aurora = 0.f;
		L.Heat = 0.25f;
		L.IceTop = FLinearColor(1.f, 0.90f, 0.66f);
		L.IceDeep = FLinearColor(0.30f, 0.34f, 0.72f);
		FBellyTurtle T(L);
		T.Shape(3.2f).Go(8, 0);
		T.Sign(TEXT("No checkpoints. We ran out of flags. We did not look very hard."), -4.f);
		T.Hop(0.3f, 2.3f, 0, 1.4f);
		T.Go(8, 0);
		T.Go(14, -14).Go(22, -10, 80, 18).Go(8, -4, 0, 0);
		T.Seal(-1.3f); T.Seal(1.5f, 5.f);
		T.Go(12, -5);
		T.Hop(6.f, -0.5f, 0, 1.f);
		T.Shape(2.6f).Go(8, 0);
		T.Sweeper(2.5f, 110.f, 0.f, 2.f);
		T.Go(10, 0);
		T.Fish(0.f, 1.8f);
		T.Hop(2.4f, 0.f, 0, 0.8f);
		for (int32 i = 0; i < 4; ++i) { T.Slab(1.6f, 1.6f, Crumble); T.Hop(2.3f, 0.3f, i % 2 ? -1.f : 1.f, 0.9f); }
		T.Shape(2.6f).Go(6, 0);
		T.Fan(4.6f, TEXT("nap"));
		T.Go(3, 0);
		T.Toaster(16.f, 4.f, 8.f);
		T.Shape(2.8f).Go(10, 0);
		T.Sign(TEXT("Half way. Falling now would be funny. For some of us."));
		T.Go(16, -17).Go(9, 0);
		T.Boost(27.f, 5.f);
		T.Go(7, 0);
		T.Loop(4.2f, 6.6f);
		T.Go(12, -2);
		T.Fish(-1.8f);
		T.Shape(2.2f).Go(18, -9, -70, -14).Go(8, 0, 0, 0);
		T.Pendulum(TEXT("find_fridge"), 1.0f, 8.f, 34.f, 2.8f);
		T.Go(9, 0);
		T.Hop(1.5f, -0.6f, 0, 0.4f);
		T.Slab(2.f, 2.f, Jelly);
		T.Hop(3.f, 3.6f, 0, 2.f);
		T.Shape(2.2f).Go(7, 0);
		T.Wind(6.f, 26.f, 3.4f, 0.f);
		T.Shape(1.6f).Go(11, -3, 18).Go(11, -3, -18);
		T.Shape(2.4f).Go(7, 0);
		T.Hop(2.3f, 0, 0, 0.8f);
		for (int32 i = 0; i < 3; ++i)
		{
			FBellyPart& Q = T.Slab(1.7f, 1.7f, Blink);
			Q.Move.Every = 3.2f;
			Q.Move.Phase = 1.f - i * 0.26f;
			T.Hop(2.3f, 0.3f, 0, 0.9f);
		}
		T.Shape(2.4f).Go(8, 0);
		T.Orca(8.f, 2.6f, 3.4f, 0.3f, 2.5f);
		T.Hop(5.f, 0, 0, 1.f);
		T.Go(8, 0);
		T.Sign(TEXT("Last wall. It is only a wall. So were all the others."));
		T.Fish(1.8f);
		T.Hop(0.3f, 2.5f, 0, 1.4f);
		T.Go(8, 0);
		Party(T);
	}

	/** Puts the whole thing at the right height above the sea, and where it begins to the middle of the world */
	void Settle(FBellyLevel& L, double Clear)
	{
		double Low = 1e9;
		for (const FVector& P : L.Way) Low = FMath::Min(Low, P.Z);
		const FVector D(0, 0, Clear - Low);
		for (FBellyRibbon& B : L.Ribbons) for (FBellyRibbon::FPoint& Q : B.Points) Q.P += D;
		for (FBellyPart& Q : L.Parts) Q.At += D;
		for (FBellyZone& Z : L.Zones) Z.At += D;
		for (FVector& P : L.Way) P += D;
		for (FBellyLevel::FFan& F : L.Fans) F.At += D;
		for (FBellyLevel::FDecor& F : L.Decor) F.At += D;
		L.Start = L.Way[0] + FVector(1.6, 0, FBellyState::Radius + 0.02);
	}
}

const FBellyLevel& BellyLevels::Get(int32 Number)
{
	static TArray<TUniquePtr<FBellyLevel>> All;
	if (!All.Num())
	{
		void (*const Make[Count])(FBellyLevel&) = { Level1, Level2, Level3, Level4, Level5, Level6, Level7, Level8, Level9, Level10 };
		for (int32 i = 0; i < Count; ++i)
		{
			TUniquePtr<FBellyLevel> L = MakeUnique<FBellyLevel>();
			L->Number = i + 1;
			Make[i](*L);
			Settle(*L, i == 6 ? 2.6 : 6.0);
			L->Finish();
			All.Add(MoveTemp(L));
		}
	}
	return *All[FMath::Clamp(Number, 1, Count) - 1];
}

TArray<FString> BellyLevels::Check(const FBellyLevel& L)
{
	TArray<FString> Out;
	if (L.Slots > FBellyState::MaxSlots) Out.Add(TEXT("too many crumbling parts"));
	int32 Finishes = 0;
	for (const FBellyZone& Z : L.Zones) Finishes += Z.Kind == EBellyZone::Finish;
	if (Finishes != 1) Out.Add(FString::Printf(TEXT("%d finish lines"), Finishes));
	if (L.Fish != 3) Out.Add(FString::Printf(TEXT("%d fish instead of 3"), L.Fish));
	// does the way cross itself with too little room above?
	for (int32 i = 0; i < L.Way.Num(); i += 2)
		for (int32 k = i + 34; k < L.Way.Num(); k += 2)
		{
			const FVector D = L.Way[k] - L.Way[i];
			if (D.Size2D() < 5.5 && FMath::Abs(D.Z) < 4.5) { Out.Add(FString::Printf(TEXT("runs into itself: metre %.0f and %.0f, %.1f m apart, %.1f m up"), L.WayAt[i], L.WayAt[k], D.Size2D(), D.Z)); k += 30; i += 10; }
		}
	return Out;
}
