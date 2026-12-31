// Races with Steam friends: a lobby that friends can see, and a line through Steam's own network. Nobody opens a port, nobody
// sees an address. Without Steam none of this does anything, and the game still races by address.
#pragma once

#include "CoreMinimal.h"

class ABellyController;

namespace BellySteam
{
	/** Somebody from the friends list who has this game open right now */
	struct FFriend { uint64 Id = 0, Lobby = 0; FString Name, Version; bool bHere = false; };

	/** Is Steam there, and is somebody logged in? */
	bool Ready();
	/** What friends call the player; empty without Steam */
	FString Name();

	/** Which line the next race uses, Steam's or the plain one */
	void Wire(bool bSteam);
	bool Wired();
	/** A test: both ends on this machine, through Steam's driver but not through its network */
	bool Loop();
	/** Leaves the lobby at once */
	void Out();

	/** Once a frame: keeps the lobby in step with what the game does */
	void Tick(ABellyController* C);
	/** Can friends see the race by now? */
	bool Shown();
	bool Knocking();
	const TArray<FFriend>& Friends();
	void Join(uint64 Lobby);
	void Invite(uint64 Friend);
	/** May this one come in? Only friends, and whoever is in the lobby */
	bool Welcome(const FString& Address);
}