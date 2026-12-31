// Is this an automatic test run? Then nothing makes noise and nothing is written into the player's own files.
#pragma once

#include "CoreMinimal.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

struct UTipScript
{
	static bool Active() { static const bool b = FCString::Strifind(FCommandLine::Get(), TEXT("-bellytest")) != nullptr; return b; }
	/** A test of saving has a book of its own (-bellyslot=x); empty: this test writes nothing */
	static const FString& Slot() { static const FString s = [] { FString v; FParse::Value(FCommandLine::Get(), TEXT("bellyslot="), v); return v.IsEmpty() ? v : TEXT("BellyTest_") + v; }(); return s; }
	/** May the game write (and read back) what the player did? */
	static bool Writes() { return !Active() || !Slot().IsEmpty(); }
};