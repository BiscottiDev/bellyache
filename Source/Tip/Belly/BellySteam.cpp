#include "Belly/BellySteam.h"

#include "Belly/BellyGame.h"
#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "Engine/PendingNetGame.h"
#include "Engine/World.h"
#include "OnlineSubsystem.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Test/TipScript.h"
#include "Tip.h"

#include <atomic>

THIRD_PARTY_INCLUDES_START
#include "steam/steam_api.h"
THIRD_PARTY_INCLUDES_END

namespace
{
	// what is written on our lobbies: many programs use the same number for trying things out
	const char* const KeyGame = "bellyache";
	const char* const KeyHost = "bellyhost";
	constexpr int32 Room = 8;

	/** Steam calls from a thread of its own, so this only leaves a note for the game */
	std::atomic<uint64> Asked{ 0 };
	struct FEars
	{
		STEAM_CALLBACK(FEars, OnJoinAsked, GameLobbyJoinRequested_t);
	};
	void FEars::OnJoinAsked(GameLobbyJoinRequested_t* Q) { Asked = Q->m_steamIDLobby.ConvertToUint64(); }

	struct FDesk
	{
		FEars* Ears = nullptr;        // never deleted: at the end of the program Steam is gone before this is
		bool bSteam = false;
		uint64 Lobby = 0;
		SteamAPICall_t Making = k_uAPICallInvalid, Entering = k_uAPICallInvalid;
		double Since = 0.0, NotBefore = 0.0, LookAt = 0.0;
		TArray<BellySteam::FFriend> Friends;
	};
	FDesk& Desk() { static FDesk D; return D; }

	FString Data(uint64 Lobby, const char* Key) { return UTF8_TO_TCHAR(SteamMatchmaking()->GetLobbyData(CSteamID(Lobby), Key)); }
	void Drop() { FDesk& D = Desk(); if (D.Lobby) { SteamMatchmaking()->LeaveLobby(CSteamID(D.Lobby)); D.Lobby = 0; } }

	/** 1: it is there, 0: not yet, -1: it failed */
	template <typename T> int32 Answer(SteamAPICall_t Call, T& Out)
	{
		bool bFailed = false;
		if (!SteamUtils()->IsAPICallCompleted(Call, &bFailed)) return FPlatformTime::Seconds() - Desk().Since > 20.0 ? -1 : 0;
		return SteamUtils()->GetAPICallResult(Call, &Out, sizeof(T), T::k_iCallback, &bFailed) && !bFailed ? 1 : -1;
	}
}

bool BellySteam::Ready()
{
	// the engine starts Steam when the game starts; it is never asked before that has worked
	static const bool bThere = IOnlineSubsystem::Get(FName(TEXT("STEAM"))) != nullptr;
	return bThere && SteamUser() && SteamFriends() && SteamMatchmaking() && SteamUtils() && SteamUser()->BLoggedOn();
}

FString BellySteam::Name() { return Ready() ? FString(UTF8_TO_TCHAR(SteamFriends()->GetPersonaName())) : FString(); }

void BellySteam::Wire(bool bSteam)
{
	Desk().bSteam = bSteam;
	if (!GEngine) return;
	const FName Line(bSteam ? TEXT("/Script/SteamSockets.SteamSocketsNetDriver") : TEXT("/Script/OnlineSubsystemUtils.IpNetDriver"));
	for (FNetDriverDefinition& Q : GEngine->NetDriverDefinitions) if (Q.DefName == NAME_GameNetDriver) Q.DriverClassName = Q.DriverClassNameFallback = Line;
}

bool BellySteam::Wired() { return Desk().bSteam; }
bool BellySteam::Shown() { return Desk().bSteam && Desk().Lobby != 0; }
bool BellySteam::Loop() { static const bool b = UTipScript::Active() && FParse::Param(FCommandLine::Get(), TEXT("bellyloop")); return b; }
void BellySteam::Out() { if (Ready()) Drop(); }
bool BellySteam::Knocking() { return Desk().Entering != k_uAPICallInvalid; }

void BellySteam::Join(uint64 Lobby)
{
	FDesk& D = Desk();
	if (!Ready() || !Lobby || Knocking()) return;
	Drop();
	BellyNet::Trouble.Reset();
	D.Entering = SteamMatchmaking()->JoinLobby(CSteamID(Lobby));
	D.Since = FPlatformTime::Seconds();
}

void BellySteam::Invite(uint64 Friend) { if (Ready() && Desk().Lobby) SteamMatchmaking()->InviteUserToLobby(CSteamID(Desk().Lobby), CSteamID(Friend)); }

bool BellySteam::Welcome(const FString& Address)
{
	if (Loop()) return true;
	if (!Ready() || !Address.IsNumeric()) return false;
	const CSteamID Who((uint64)FCString::Strtoui64(*Address, nullptr, 10));
	if (Who == SteamUser()->GetSteamID() || SteamFriends()->HasFriend(Who, k_EFriendFlagImmediate)) return true;
	const CSteamID Lobby(Desk().Lobby);
	for (int32 i = 0, n = Desk().Lobby ? SteamMatchmaking()->GetNumLobbyMembers(Lobby) : 0; i < n; ++i) if (SteamMatchmaking()->GetLobbyMemberByIndex(Lobby, i) == Who) return true;
	return false;
}

const TArray<BellySteam::FFriend>& BellySteam::Friends()
{
	FDesk& D = Desk();
	const double Now = FPlatformTime::Seconds();
	if (!Ready()) { D.Friends.Reset(); return D.Friends; }
	static const bool bPretend = UTipScript::Active() && FParse::Param(FCommandLine::Get(), TEXT("bellyfriends"));
	if (bPretend)
	{
		if (D.Friends.IsEmpty()) D.Friends = { { 1, 1, TEXT("Somebody with a remarkably long name"), TIP_VERSION }, { 2, 2, TEXT("Old Flipper"), TEXT("0.9.0") }, { 3, 0, TEXT("Waddles"), TIP_VERSION }, { 4, 0, TEXT("Pebble"), FString(), true } };
		return D.Friends;
	}
	if (Now < D.LookAt) return D.Friends;
	D.LookAt = Now + 1.0;
	D.Friends.Reset();
	const uint32 App = SteamUtils()->GetAppID();
	for (int32 i = 0, n = SteamFriends()->GetFriendCount(k_EFriendFlagImmediate); i < n; ++i)
	{
		const CSteamID Id = SteamFriends()->GetFriendByIndex(i, k_EFriendFlagImmediate);
		FriendGameInfo_t G;
		if (!SteamFriends()->GetFriendGamePlayed(Id, &G) || G.m_gameID.AppID() != App) continue;
		FFriend F;
		F.Id = Id.ConvertToUint64();
		F.Name = UTF8_TO_TCHAR(SteamFriends()->GetFriendPersonaName(Id));
		F.Version = UTF8_TO_TCHAR(SteamFriends()->GetFriendRichPresence(Id, KeyGame));
		if (G.m_steamIDLobby.IsValid())
		{
			const uint64 L = G.m_steamIDLobby.ConvertToUint64();
			const FString V = Data(L, KeyGame);
			if (V.IsEmpty()) SteamMatchmaking()->RequestLobbyData(G.m_steamIDLobby);        // the answer is there next time
			else { F.Lobby = L; F.Version = V; F.bHere = L == D.Lobby; }
		}
		if (F.Version.IsEmpty())
		{
			SteamFriends()->RequestFriendRichPresence(Id);
			if (G.m_steamIDLobby.IsValid()) continue;        // busy with something else that has the same number
		}
		D.Friends.Add(F);
	}
	D.Friends.Sort([](const FFriend& A, const FFriend& B) { return (A.Lobby != 0) != (B.Lobby != 0) ? A.Lobby != 0 : A.Name < B.Name; });
	return D.Friends;
}

void BellySteam::Tick(ABellyController* C)
{
	if (!Ready()) return;
	FDesk& D = Desk();
	const double Now = FPlatformTime::Seconds();
	if (!D.Ears) { D.Ears = new FEars; if (!UTipScript::Active()) SteamFriends()->SetRichPresence(KeyGame, TCHAR_TO_UTF8(TIP_VERSION)); }
	if (const uint64 L = Asked.exchange(0)) Join(L);

	// ---- the host puts up a sign
	if (D.bSteam && C->Hosting() && !D.Lobby && D.Making == k_uAPICallInvalid && Now > D.NotBefore)
	{
		// a test does not bother anybody
		D.Making = SteamMatchmaking()->CreateLobby(UTipScript::Active() ? k_ELobbyTypePrivate : k_ELobbyTypeFriendsOnly, Room);
		D.Since = Now;
	}
	if (D.Making != k_uAPICallInvalid)
	{
		LobbyCreated_t Q;
		if (const int32 A = Answer(D.Making, Q))
		{
			D.Making = k_uAPICallInvalid;
			const bool bGot = A > 0 && Q.m_eResult == k_EResultOK;
			if (bGot && !(D.bSteam && C->Hosting() && !D.Lobby)) SteamMatchmaking()->LeaveLobby(CSteamID(Q.m_ulSteamIDLobby));        // too late, the host has left
			else if (bGot)
			{
				D.Lobby = Q.m_ulSteamIDLobby;
				D.Since = Now;
				const uint64 Me = SteamUser()->GetSteamID().ConvertToUint64();
				SteamMatchmaking()->SetLobbyData(CSteamID(D.Lobby), KeyHost, TCHAR_TO_UTF8(*FString::Printf(TEXT("%llu"), Me)));
				SteamMatchmaking()->SetLobbyData(CSteamID(D.Lobby), KeyGame, TCHAR_TO_UTF8(TIP_VERSION));
				UE_LOG(LogTip, Display, TEXT("steam: friends can see the race"));
			}
			else { D.NotBefore = Now + 5.0; UE_LOG(LogTip, Warning, TEXT("steam: no lobby (%d)"), A > 0 ? (int32)Q.m_eResult : -1); }
		}
	}

	// ---- a guest reads there whom to call
	if (D.Entering != k_uAPICallInvalid)
	{
		LobbyEnter_t Q;
		if (const int32 A = Answer(D.Entering, Q))
		{
			D.Entering = k_uAPICallInvalid;
			if (A < 0 || Q.m_EChatRoomEnterResponse != k_EChatRoomEnterResponseSuccess) BellyNet::Trouble = A > 0 && Q.m_EChatRoomEnterResponse == k_EChatRoomEnterResponseFull ? TEXT("Eight bellies are the limit. This iceberg is full.") : TEXT("That race is over, or Steam did not find it.");
			else
			{
				D.Lobby = Q.m_ulSteamIDLobby;
				D.Since = Now;
				const FString V = Data(D.Lobby, KeyGame), Host = Data(D.Lobby, KeyHost);
				if (V != TIP_VERSION) { BellyNet::Trouble = V.IsEmpty() ? FString(TEXT("That is not a race.")) : FString::Printf(TEXT("The host has version %s, you have %s. Both need the same."), *V, TIP_VERSION); Drop(); }
				else if (!Host.IsNumeric()) { BellyNet::Trouble = TEXT("The host has slid away."); Drop(); }
				else { Wire(true); C->ClientTravel(FString::Printf(TEXT("steam.%s:%d?ver=%s"), *Host, BellyNet::Port, TIP_VERSION), TRAVEL_Absolute); }
			}
		}
	}

	// ---- nobody races any more: take the sign down
	if (D.Lobby && !C->Online() && Now - D.Since > 3.0 && !(GEngine && GEngine->PendingNetGameFromWorld(C->GetWorld()))) Drop();
}