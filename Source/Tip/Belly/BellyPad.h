// Gamepads, read by the game itself. Unreal alone only knows those that speak like an Xbox pad, and looks for them once. Here pads from
// Sony are understood as they come out of the cable or the air (DualSense, DualSense Edge, DualShock 4), next to everything that is or
// pretends to be an Xbox pad (DSX, Steam, DS4Windows). An Xbox pad is also asked at its driver,
// because Steam keeps XInput silent for a game that runs under the number 480. Whatever is there may be used, together or in turn, and may come and go.
#pragma once

#include "CoreMinimal.h"

/** What is pressed, in the words of an Xbox pad. Right and up are above zero */
struct FBellyPadState
{
	enum EKey : uint32 { A = 1, B = 2, X = 4, Y = 8, L1 = 16, R1 = 32, Menu = 64, View = 128, L3 = 256, R3 = 512, Up = 1024, Down = 2048, Left = 4096, Right = 8192, BackL = 16384, BackR = 32768 };
	uint32 Keys = 0;
	float Lx = 0.f, Ly = 0.f, Rx = 0.f, Ry = 0.f, L2 = 0.f, R2 = 0.f;
	bool Is(uint32 K) const { return (Keys & K) != 0; }
	/** Somebody does something with it */
	bool Busy() const { return Keys != 0 || L2 > 0.3f || R2 > 0.3f || Lx * Lx + Ly * Ly > 0.16f || Rx * Rx + Ry * Ry > 0.16f; }
	/** Two pads in one: every button of both, and of each stick the one that is pushed further */
	void Add(const FBellyPadState& O);
};

/** What the triggers of a DualSense feel like */
enum class EBellyTrigger : uint8 { Free, Soft, Stiff, Buzz };

namespace BellyPad
{
	/** Before the engine asks who has input for it */
	void Start();
	void Stop();

	/** What is pressed. Taps so short that they are over already count once */
	FBellyPadState Now();
	int32 Count();
	/** Its buttons have shapes on them, not letters */
	bool Sony();
	/** There is one from Sony, but another program keeps it for itself, and there is nothing else to play with */
	bool Locked();
	FString Name();

	void Shake(float Strong, float Weak, float Seconds);
	/** The light of a DualShock or DualSense */
	void Light(const FLinearColor& Colour);
	void Triggers(EBellyTrigger Left, EBellyTrigger Right);

	/** What a report of a pad from Sony says. bAir: without a cable. False: that was not one */
	bool Read(const uint8* Report, int32 Num, uint16 Product, bool bAir, FBellyPadState& Out);
	/** The report that makes it shake and shine */
	TArray<uint8> Write(uint16 Product, bool bAir, uint8 Count, float Strong, float Weak, const FColor& Light, EBellyTrigger Left, EBellyTrigger Right, bool bFirst);

	/** For tests: as if this had just come out of a pad. Nothing at all: it is gone */
	void Pretend(TConstArrayView<uint8> Report, uint16 Product, bool bAir);
	/** For tests: also while another window is in front */
	void Everywhere(bool bOn);
	/** For tests, while they listen everywhere: what comes from XInput and what from the driver */
	FString Ways();
}