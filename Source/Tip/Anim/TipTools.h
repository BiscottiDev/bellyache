// The seven heat tools at work: fans spin up, coils glow and cool down, lids rattle, rings turn.
#pragma once

#include "CoreMinimal.h"

class UTipModel;

struct FTipToolWork
{
	float Spin = 0.f, Angle = 0.f, Heat = 0.f, Pump = 0.f, Jitter = 0.f, Clock = 0.f;
	/** Fire: 0..1 how much it is switched on. Heat follows it with a delay, like a real coil */
	void Step(UTipModel& Tool, float Fire, float Dt);
};
