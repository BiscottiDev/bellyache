#include "Belly/BellyPad.h"

#include "Features/IModularFeatures.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformTime.h"
#include "HAL/Runnable.h"
#include "HAL/RunnableThread.h"
#include "IInputDevice.h"
#include "IInputDeviceModule.h"
#include "Misc/ScopeLock.h"
#include "Tip.h"
#include <atomic>

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <Xinput.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

using EPad = FBellyPadState;

void FBellyPadState::Add(const FBellyPadState& O)
{
	Keys |= O.Keys;
	if (O.Lx * O.Lx + O.Ly * O.Ly > Lx * Lx + Ly * Ly) { Lx = O.Lx; Ly = O.Ly; }
	if (O.Rx * O.Rx + O.Ry * O.Ry > Rx * Rx + Ry * Ry) { Rx = O.Rx; Ry = O.Ry; }
	L2 = FMath::Max(L2, O.L2);
	R2 = FMath::Max(R2, O.R2);
}

// ------------------------------------------------------------------------------------------------ the language of Sony

namespace
{
	constexpr uint16 Maker = 0x054C;
	bool IsSense(uint16 Product) { return Product == 0x0CE6 || Product == 0x0DF2; }
	bool IsShock(uint16 Product) { return Product == 0x05C4 || Product == 0x09CC || Product == 0x0BA0; }
	const TCHAR* NameOf(uint16 Product) { return Product == 0x0DF2 ? TEXT("DualSense Edge") : Product == 0x0CE6 ? TEXT("DualSense") : TEXT("DualShock 4"); }

	/** Bytes that are 128 in the middle. A stick at rest is never quite in the middle: a little around it is nothing */
	void Stick(uint8 X, uint8 Y, float& Ox, float& Oy)
	{
		const FVector2f V((X - 127.5f) / 127.5f, (127.5f - Y) / 127.5f);
		const float Far = V.Size(), K = FMath::Clamp((Far - 0.06f) / 0.90f, 0.f, 1.f);
		Ox = Far > 0.001f ? V.X / Far * K : 0.f;
		Oy = Far > 0.001f ? V.Y / Far * K : 0.f;
	}

	/** Eight directions, clockwise from the top; 8 is none */
	uint32 Cross(uint8 D)
	{
		static constexpr uint32 Way[8] = { EPad::Up, EPad::Up | EPad::Right, EPad::Right, EPad::Right | EPad::Down, EPad::Down, EPad::Down | EPad::Left, EPad::Left, EPad::Left | EPad::Up };
		return D < 8 ? Way[D] : 0u;
	}
	uint32 Shapes(uint8 B) { return (B & 0x10 ? EPad::X : 0u) | (B & 0x20 ? EPad::A : 0u) | (B & 0x40 ? EPad::B : 0u) | (B & 0x80 ? EPad::Y : 0u); }
	uint32 Rest(uint8 B) { return (B & 0x01 ? EPad::L1 : 0u) | (B & 0x02 ? EPad::R1 : 0u) | (B & 0x10 ? EPad::View : 0u) | (B & 0x20 ? EPad::Menu : 0u) | (B & 0x40 ? EPad::L3 : 0u) | (B & 0x80 ? EPad::R3 : 0u); }

	/** Without a cable every report ends with a sum of itself */
	void Seal(TArray<uint8>& B)
	{
		uint32 C = 0xFFFFFFFFu;
		const auto Eat = [&C](uint8 X) { C ^= X; for (int32 k = 0; k < 8; ++k) C = (C >> 1) ^ (C & 1u ? 0xEDB88320u : 0u); };
		Eat(0xA2);
		for (int32 i = 0; i < B.Num() - 4; ++i) Eat(B[i]);
		C = ~C;
		for (int32 i = 0; i < 4; ++i) B[B.Num() - 4 + i] = (uint8)(C >> (8 * i));
	}

	/** Eleven bytes that tell a trigger what to be */
	void Spring(uint8* To, EBellyTrigger Kind)
	{
		FMemory::Memzero(To, 11);
		uint32 Force = 0;
		uint16 Where = 0;
		const auto From = [&](int32 First, uint32 Much) { for (int32 i = First; i < 10; ++i) { Where |= (uint16)(1u << i); Force |= Much << (3 * i); } };
		switch (Kind)
		{
		case EBellyTrigger::Free: To[0] = 0x05; return;
		case EBellyTrigger::Soft: To[0] = 0x21; From(3, 0); break;
		case EBellyTrigger::Stiff: To[0] = 0x21; From(2, 3); break;
		case EBellyTrigger::Buzz: To[0] = 0x26; From(1, 4); To[9] = 26; break;
		}
		To[1] = (uint8)Where;
		To[2] = (uint8)(Where >> 8);
		for (int32 i = 0; i < 4; ++i) To[3 + i] = (uint8)(Force >> (8 * i));
	}
}

bool BellyPad::Read(const uint8* R, int32 Num, uint16 Product, bool bAir, FBellyPadState& Out)
{
	Out = FBellyPadState();
	const uint8* P = nullptr;
	if (IsSense(Product))
	{
		if (!bAir && Num >= 11 && R[0] == 0x01) P = R + 1;
		else if (bAir && Num >= 13 && R[0] == 0x31) P = R + 2;
		if (P)
		{
			Stick(P[0], P[1], Out.Lx, Out.Ly);
			Stick(P[2], P[3], Out.Rx, Out.Ry);
			Out.L2 = P[4] / 255.f;
			Out.R2 = P[5] / 255.f;
			Out.Keys = Cross(P[7] & 15) | Shapes(P[7]) | Rest(P[8]);
			// two paddles on its back
			if (Product == 0x0DF2) Out.Keys |= (P[9] & 0x40 ? EPad::BackL : 0u) | (P[9] & 0x80 ? EPad::BackR : 0u);
			return true;
		}
	}
	// the DualShock, and a DualSense in the air that has not been asked for more yet
	if (R[0] == 0x01 && Num >= 10) P = R + 1;
	else if (IsShock(Product) && R[0] == 0x11 && Num >= 12) P = R + 3;
	if (!P || !(IsShock(Product) || (IsSense(Product) && bAir))) return false;
	Stick(P[0], P[1], Out.Lx, Out.Ly);
	Stick(P[2], P[3], Out.Rx, Out.Ry);
	Out.Keys = Cross(P[4] & 15) | Shapes(P[4]) | Rest(P[5]);
	Out.L2 = P[7] / 255.f;
	Out.R2 = P[8] / 255.f;
	return true;
}

TArray<uint8> BellyPad::Write(uint16 Product, bool bAir, uint8 Count, float Strong, float Weak, const FColor& Light, EBellyTrigger Left, EBellyTrigger Right, bool bFirst)
{
	const auto Byte = [](float K) { return (uint8)FMath::RoundToInt32(FMath::Clamp(K, 0.f, 1.f) * 255.f); };
	TArray<uint8> B;
	if (IsSense(Product))
	{
		B.SetNumZeroed(bAir ? 78 : 48);
		uint8* P;
		if (bAir) { B[0] = 0x31; B[1] = (uint8)(Count << 4); B[2] = 0x10; P = &B[3]; }
		else { B[0] = 0x02; P = &B[1]; }
		P[0] = 0x02 | 0x04 | 0x08;               // shaking the old way, both triggers
		P[1] = 0x04 | 0x10;                      // light, the small lights for the player
		P[2] = Byte(Weak);
		P[3] = Byte(Strong);
		Spring(P + 10, Right);
		Spring(P + 21, Left);
		P[38] = 0x04 | (bFirst ? 0x02 : 0);      // newer ones only shake when told so here, older ones when told so there
		if (Product == 0x0CE6) P[0] |= 0x01;
		if (bFirst) { P[1] |= 0x08; P[41] = 0x02; }
		P[43] = 0x04;                            // the one in the middle
		P[44] = Light.R;
		P[45] = Light.G;
		P[46] = Light.B;
		if (bAir) Seal(B);
	}
	else if (IsShock(Product))
	{
		B.SetNumZeroed(bAir ? 78 : 32);
		uint8* P;
		if (bAir) { B[0] = 0x11; B[1] = 0xC0; P = &B[3]; }
		else { B[0] = 0x05; P = &B[1]; }
		P[0] = 0x07;
		P[3] = Byte(Weak);
		P[4] = Byte(Strong);
		P[5] = Light.R;
		P[6] = Light.G;
		P[7] = Light.B;
		if (bAir) Seal(B);
	}
	return B;
}

// ------------------------------------------------------------------------------------------------ hands that hold them

namespace
{
	struct FShaking { float Strong = 0.f, Weak = 0.f, Long = 0.f; double From = 0.0; };

	/** What everybody here shares */
	struct FShared
	{
		FCriticalSection Lock;
		FBellyPadState State;
		uint32 TapsGame = 0, TapsEngine = 0;       // pressed since somebody last asked, also if it is over already
		FString Name;
		int32 Count = 0;
		FString Ways;                              // for tests: what came in on which way
		bool bSony = false, bLocked = false, bPretend = false;
		FBellyPadState Fake;
		// wishes
		FShaking Shakes[6];
		int32 NextShake = 0;
		FColor Light = FColor(0, 60, 140);
		EBellyTrigger Left = EBellyTrigger::Free, Right = EBellyTrigger::Free;
		std::atomic<bool> bEverywhere = false, bFront = true;
	} G;

	/** One word for all of them: what is pressed on any */
	void Mix(const FBellyPadState& Real)
	{
		FScopeLock _(&G.Lock);
		G.State = Real;
		if (G.bPretend) G.State.Add(G.Fake);
		G.TapsGame |= G.State.Keys;
		G.TapsEngine |= G.State.Keys;
	}

#if PLATFORM_WINDOWS
	/** A pad from Sony that is open */
	struct FSony
	{
		FString Path;
		HANDLE File = INVALID_HANDLE_VALUE;
		OVERLAPPED In = {}, Out = {};
		bool bAsked = false, bTelling = false, bGone = false, bFirst = true, bAir = false, bMayWrite = false;
		uint16 Product = 0;
		int32 InLong = 64;
		uint8 Count = 0;
		uint8 Buffer[1024] = {};
		TArray<uint8> Told;
		FBellyPadState Now;
		double Heard = 0.0;

		~FSony()
		{
			if (File != INVALID_HANDLE_VALUE)
			{
				CancelIoEx(File, nullptr);
				DWORD Got = 0;
				if (bAsked) GetOverlappedResult(File, &In, &Got, 1);
				if (bTelling) GetOverlappedResult(File, &Out, &Got, 1);
				CloseHandle(File);
			}
			if (In.hEvent) CloseHandle(In.hEvent);
			if (Out.hEvent) CloseHandle(Out.hEvent);
		}

		void Ask()
		{
			if (bAsked || bGone) return;
			ResetEvent(In.hEvent);
			if (ReadFile(File, Buffer, (DWORD)InLong, nullptr, &In) || GetLastError() == ERROR_IO_PENDING) bAsked = true;
			else bGone = true;
		}

		/** Something came in */
		bool Take()
		{
			if (!bAsked || WaitForSingleObject(In.hEvent, 0) != WAIT_OBJECT_0) return false;
			DWORD Got = 0;
			bAsked = false;
			if (!GetOverlappedResult(File, &In, &Got, 0)) { bGone = true; return false; }
			FBellyPadState S;
			if (!BellyPad::Read(Buffer, (int32)Got, Product, bAir, S)) return false;
			Now = S;
			Heard = FPlatformTime::Seconds();
			return true;
		}

		void Tell(float Strong, float Weak, const FColor& Light, EBellyTrigger Left, EBellyTrigger Right)
		{
			if (!bMayWrite || bGone) return;
			DWORD Got = 0;
			if (bTelling) { if (WaitForSingleObject(Out.hEvent, 0) != WAIT_OBJECT_0) return; GetOverlappedResult(File, &Out, &Got, 0); bTelling = false; }
			// the same again is no news
			TArray<uint8> Plain = BellyPad::Write(Product, false, 0, Strong, Weak, Light, Left, Right, bFirst);
			if (Plain == Told || !Plain.Num()) return;
			static thread_local TArray<uint8> Sent;
			Sent = bAir ? BellyPad::Write(Product, true, Count++ & 15, Strong, Weak, Light, Left, Right, bFirst) : Plain;
			OutBytes = Sent;
			ResetEvent(Out.hEvent);
			if (WriteFile(File, OutBytes.GetData(), (DWORD)OutBytes.Num(), nullptr, &Out) || GetLastError() == ERROR_IO_PENDING) { bTelling = true; bFirst = false; Told = BellyPad::Write(Product, false, 0, Strong, Weak, Light, Left, Right, false); }
			else bMayWrite = false;
		}

	private:
		TArray<uint8> OutBytes;
	};

	/** What a pad says that speaks like one for the Xbox */
	FBellyPadState Words(const XINPUT_GAMEPAD& P)
	{
		FBellyPadState S;
		static constexpr struct { WORD Is; uint32 Key; } Names[] = { { XINPUT_GAMEPAD_A, EPad::A }, { XINPUT_GAMEPAD_B, EPad::B }, { XINPUT_GAMEPAD_X, EPad::X }, { XINPUT_GAMEPAD_Y, EPad::Y }, { XINPUT_GAMEPAD_LEFT_SHOULDER, EPad::L1 }, { XINPUT_GAMEPAD_RIGHT_SHOULDER, EPad::R1 }, { XINPUT_GAMEPAD_START, EPad::Menu }, { XINPUT_GAMEPAD_BACK, EPad::View },
			{ XINPUT_GAMEPAD_LEFT_THUMB, EPad::L3 }, { XINPUT_GAMEPAD_RIGHT_THUMB, EPad::R3 }, { XINPUT_GAMEPAD_DPAD_UP, EPad::Up }, { XINPUT_GAMEPAD_DPAD_DOWN, EPad::Down }, { XINPUT_GAMEPAD_DPAD_LEFT, EPad::Left }, { XINPUT_GAMEPAD_DPAD_RIGHT, EPad::Right } };
		for (const auto& N : Names) if (P.wButtons & N.Is) S.Keys |= N.Key;
		const auto Axis = [](SHORT X1, SHORT Y1, float& Ox, float& Oy) { const FVector2f V(X1 / 32767.f, Y1 / 32767.f); const float Far = V.Size(), K = FMath::Clamp((Far - 0.12f) / 0.84f, 0.f, 1.f); Ox = Far > 0.001f ? V.X / Far * K : 0.f; Oy = Far > 0.001f ? V.Y / Far * K : 0.f; };
		Axis(P.sThumbLX, P.sThumbLY, S.Lx, S.Ly);
		Axis(P.sThumbRX, P.sThumbRY, S.Rx, S.Ry);
		S.L2 = P.bLeftTrigger / 255.f;
		S.R2 = P.bRightTrigger / 255.f;
		return S;
	}

	/** A pad like one for the Xbox, asked where Windows itself asks: at its driver. While Steam runs it stands in front of XInput and only
	 *  hands on what the layout of the game allows. Ours is that of Valve's Spacewar (number 480), and that allows nothing at all */
	struct FXbox
	{
		FString Path;
		HANDLE File = INVALID_HANDLE_VALUE;
		int32 Places = 1;                          // the receiver of the old cordless ones has four
		bool bMayWrite = false, bThere = false, bGone = false;
		FBellyPadState Now;
		uint32 Shaken = 0;
		double Heard = 0.0;

		~FXbox() { if (File != INVALID_HANDLE_VALUE) CloseHandle(File); }

		void Listen(double Time)
		{
			FBellyPadState All;
			bool bAnswer = false, bAny = false;
			for (int32 i = 0; i < Places; ++i)
			{
				uint8 Ask[3] = { 0x01, 0x01, (uint8)i }, R[29] = {};
				DWORD Got = 0;
				if (!DeviceIoControl(File, 0x8000E00C, Ask, sizeof(Ask), R, sizeof(R), &Got, nullptr) || Got < 23) continue;
				bAnswer = true;
				if (R[2] == 0) continue;
				bAny = true;
				XINPUT_GAMEPAD P;
				static_assert(sizeof(P) == 12);
				FMemory::Memcpy(&P, R + 11, sizeof(P));
				All.Add(Words(P));
			}
			if (bAnswer) Heard = Time;
			else if (Time - Heard > 0.5) bGone = true;
			bThere = bAny;
			Now = All;
		}

		void Tell(float Strong, float Weak)
		{
			const uint8 S = (uint8)(Strong * 255.f), W = (uint8)(Weak * 255.f);
			const uint32 Is = (uint32)S << 8 | W;
			if (!bMayWrite || Is == Shaken) return;
			Shaken = Is;
			for (int32 i = 0; i < Places; ++i) { uint8 Say[5] = { (uint8)i, 0, S, W, 2 }; DWORD Got = 0; DeviceIoControl(File, 0x8000A010, Say, sizeof(Say), nullptr, 0, &Got, nullptr); }
		}
	};

	using FXGet = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
	using FXSet = DWORD(WINAPI*)(DWORD, XINPUT_VIBRATION*);

	/** Looks around for pads now and then. That takes a moment, so it does not happen where they are read */
	class FFinder final : public FRunnable
	{
	public:
		TArray<TUniquePtr<FSony>> Fresh;           // with G.Lock
		TArray<TUniquePtr<FXbox>> FreshX;          // the same
		TSet<FString> Known;                       // with G.Lock: those that are open
		std::atomic<bool> bSlot[4] = {};
		FXGet Get = nullptr;
		std::atomic<bool> bQuit = false;
		FEvent* Bell = nullptr;

		virtual uint32 Run() override
		{
			while (!bQuit)
			{
				if (Get) for (int32 i = 0; i < 4; ++i) if (!bSlot[i]) { XINPUT_STATE X = {}; if (Get((DWORD)i, &X) == ERROR_SUCCESS) { bSlot[i] = true; UE_LOG(LogTip, Display, TEXT("Pad: one like an Xbox pad in place %d"), i + 1); } }
				Look();
				LookX();
				Bell->Wait(1500);
			}
			return 0;
		}

	private:
		TMap<FString, DWORD> Refused;

		void Look()
		{
			GUID Hid;
			HidD_GetHidGuid(&Hid);
			const HDEVINFO All = SetupDiGetClassDevsW(&Hid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
			if (All == INVALID_HANDLE_VALUE) return;
			bool bLocked = false;
			TArray<uint8> Room;
			for (DWORD i = 0; !bQuit; ++i)
			{
				SP_DEVICE_INTERFACE_DATA D = {};
				D.cbSize = sizeof(D);
				if (!SetupDiEnumDeviceInterfaces(All, nullptr, &Hid, i, &D)) break;
				DWORD Need = 0;
				SetupDiGetDeviceInterfaceDetailW(All, &D, nullptr, 0, &Need, nullptr);
				if (Need < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)) continue;
				Room.SetNumZeroed((int32)Need);
				auto* Detail = (SP_DEVICE_INTERFACE_DETAIL_DATA_W*)Room.GetData();
				Detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
				if (!SetupDiGetDeviceInterfaceDetailW(All, &D, Detail, Need, nullptr, nullptr)) continue;
				const FString Path = FString(Detail->DevicePath).ToLower();
				if (!Path.Contains(TEXT("054c"))) continue;
				{ FScopeLock _(&G.Lock); if (Known.Contains(Path)) continue; }
				if (Try(Path)) continue;
				if (Refused.Contains(Path)) bLocked = true;
			}
			SetupDiDestroyDeviceInfoList(All);
			FScopeLock _(&G.Lock);
			G.bLocked = bLocked;
		}

		/** Everything that XInput would find as well */
		void LookX()
		{
			static constexpr GUID Kind = { 0xEC87F1E3, 0xC13B, 0x4100, { 0xB5, 0xF7, 0x8B, 0x84, 0xD5, 0x42, 0x60, 0xCB } };
			const HDEVINFO All = SetupDiGetClassDevsW(&Kind, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
			if (All == INVALID_HANDLE_VALUE) return;
			TArray<uint8> Room;
			for (DWORD i = 0; !bQuit; ++i)
			{
				SP_DEVICE_INTERFACE_DATA D = {};
				D.cbSize = sizeof(D);
				if (!SetupDiEnumDeviceInterfaces(All, nullptr, &Kind, i, &D)) break;
				DWORD Need = 0;
				SetupDiGetDeviceInterfaceDetailW(All, &D, nullptr, 0, &Need, nullptr);
				if (Need < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)) continue;
				Room.SetNumZeroed((int32)Need);
				auto* Detail = (SP_DEVICE_INTERFACE_DETAIL_DATA_W*)Room.GetData();
				Detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
				if (!SetupDiGetDeviceInterfaceDetailW(All, &D, Detail, Need, nullptr, nullptr)) continue;
				const FString Path = FString(Detail->DevicePath).ToLower();
				{ FScopeLock _(&G.Lock); if (Known.Contains(Path)) continue; }
				TUniquePtr<FXbox> S = MakeUnique<FXbox>();
				S->Path = Path;
				S->bMayWrite = true;
				S->File = CreateFileW(*Path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
				if (S->File == INVALID_HANDLE_VALUE) { S->bMayWrite = false; S->File = CreateFileW(*Path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr); }
				if (S->File == INVALID_HANDLE_VALUE) continue;
				uint8 About[12] = {};
				DWORD Got = 0;
				// the very first driver spoke differently. Whoever still has it is heard through XInput only
				if (!DeviceIoControl(S->File, 0x80006000, nullptr, 0, About, sizeof(About), &Got, nullptr) || Got < 3 || (About[0] | About[1] << 8) < 0x0101) continue;
				S->Places = FMath::Clamp<int32>(About[2], 1, 4);
				S->Heard = FPlatformTime::Seconds();
				UE_LOG(LogTip, Display, TEXT("Pad: one like an Xbox pad, asked at its driver"));
				FScopeLock _(&G.Lock);
				Known.Add(Path);
				FreshX.Add(MoveTemp(S));
			}
			SetupDiDestroyDeviceInfoList(All);
		}

		bool Try(const FString& Path)
		{
			// asking who it is needs no permission
			uint16 Product = 0;
			HIDP_CAPS Caps = {};
			{
				const HANDLE H = CreateFileW(*Path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
				if (H == INVALID_HANDLE_VALUE)
				{
					// not even that: hidden from everybody. Its name tells enough
					const bool bPad = Path.Contains(TEXT("0ce6")) || Path.Contains(TEXT("0df2")) || Path.Contains(TEXT("09cc")) || Path.Contains(TEXT("05c4"));
					if (bPad) No(Path, GetLastError());
					return false;
				}
				HIDD_ATTRIBUTES A = {};
				A.Size = sizeof(A);
				PHIDP_PREPARSED_DATA P = nullptr;
				if (HidD_GetAttributes(H, &A) && A.VendorID == Maker) Product = A.ProductID;
				if (HidD_GetPreparsedData(H, &P)) { HidP_GetCaps(P, &Caps); HidD_FreePreparsedData(P); }
				CloseHandle(H);
			}
			if (!(IsSense(Product) || IsShock(Product)) || Caps.UsagePage != 1 || (Caps.Usage != 5 && Caps.Usage != 4) || Caps.InputReportByteLength < 10) return false;

			bool bWrite = true;
			HANDLE H = CreateFileW(*Path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
			if (H == INVALID_HANDLE_VALUE) { bWrite = false; H = CreateFileW(*Path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr); }
			if (H == INVALID_HANDLE_VALUE) { No(Path, GetLastError()); return false; }
			TUniquePtr<FSony> S = MakeUnique<FSony>();
			S->Path = Path;
			S->File = H;
			S->Product = Product;
			S->InLong = FMath::Min<int32>(Caps.InputReportByteLength, sizeof(S->Buffer));
			S->bAir = Caps.InputReportByteLength != 64;
			S->bMayWrite = bWrite;
			S->In.hEvent = CreateEventW(nullptr, 1, 0, nullptr);
			S->Out.hEvent = CreateEventW(nullptr, 1, 0, nullptr);
			HidD_SetNumInputBuffers(H, 8);
			if (S->bAir)
			{
				// in the air it says little until it is asked how it was measured in the factory
				uint8 Ask[64] = {};
				Ask[0] = IsSense(Product) ? 0x05 : 0x02;
				HidD_GetFeature(H, Ask, IsSense(Product) ? 41 : 37);
			}
			UE_LOG(LogTip, Display, TEXT("Pad: %s, %s%s"), NameOf(Product), S->bAir ? TEXT("Bluetooth") : TEXT("USB"), bWrite ? TEXT("") : TEXT(", may only be read"));
			Refused.Remove(Path);
			FScopeLock _(&G.Lock);
			Known.Add(Path);
			Fresh.Add(MoveTemp(S));
			return true;
		}

		void No(const FString& Path, DWORD Why)
		{
			if (!Refused.Contains(Path)) UE_LOG(LogTip, Display, TEXT("Pad: there is one from Sony, but Windows says no (error %d): another program keeps it for itself"), (int32)Why);
			Refused.Add(Path, Why);
		}
	};

	class FReader final : public FRunnable
	{
	public:
		FFinder Finder;
		std::atomic<bool> bQuit = false;
		FRunnableThread* Mine = nullptr;
		FRunnableThread* Its = nullptr;

		FReader()
		{
			if (const HMODULE X = LoadLibraryW(L"xinput1_4.dll"))
			{
				Finder.Get = Get = (FXGet)(void*)GetProcAddress(X, "XInputGetState");
				Set = (FXSet)(void*)GetProcAddress(X, "XInputSetState");
			}
			Finder.Bell = FPlatformProcess::GetSynchEventFromPool();
			Its = FRunnableThread::Create(&Finder, TEXT("BellyPadFinder"), 128 * 1024, TPri_BelowNormal);
			Mine = FRunnableThread::Create(this, TEXT("BellyPads"), 128 * 1024, TPri_AboveNormal);
		}

		~FReader()
		{
			bQuit = Finder.bQuit = true;
			Finder.Bell->Trigger();
			if (Its) { Its->WaitForCompletion(); delete Its; }
			if (Mine) { Mine->WaitForCompletion(); delete Mine; }
			FPlatformProcess::ReturnSynchEventToPool(Finder.Bell);
		}

		virtual uint32 Run() override
		{
			while (!bQuit)
			{
				{ FScopeLock _(&G.Lock); for (TUniquePtr<FSony>& S : Finder.Fresh) Open.Add(MoveTemp(S)); Finder.Fresh.Reset(); for (TUniquePtr<FXbox>& S : Finder.FreshX) OpenX.Add(MoveTemp(S)); Finder.FreshX.Reset(); }
				HANDLE Wait[16];
				DWORD n = 0;
				for (const TUniquePtr<FSony>& S : Open) { S->Ask(); if (S->bAsked && n < 16) Wait[n++] = S->In.hEvent; }
				if (n) WaitForMultipleObjects(n, Wait, 0, 4);
				else FPlatformProcess::Sleep(0.004f);
				bool bNews = false;
				for (const TUniquePtr<FSony>& S : Open) bNews |= S->Take();
				for (int32 i = Open.Num() - 1; i >= 0; --i) if (Open[i]->bGone)
				{
					UE_LOG(LogTip, Display, TEXT("Pad: %s is gone"), NameOf(Open[i]->Product));
					{ FScopeLock _(&G.Lock); Finder.Known.Remove(Open[i]->Path); }
					Open.RemoveAt(i);
					bNews = true;
				}
				const double Now = FPlatformTime::Seconds();
				if (Now - Polled > 0.0035) { Polled = Now; bNews |= Poll(); }
				if (bNews || Now - Mixed > 0.03) { Mixed = Now; All(Now); }
				if (Now - Told > 0.016) { Told = Now; Tell(Now); }
			}
			// calm, dark and soft again
			for (const TUniquePtr<FSony>& S : Open) if (!Virtual()) S->Tell(0.f, 0.f, FColor(0, 0, 64), EBellyTrigger::Free, EBellyTrigger::Free);
			if (Set) for (int32 i = 0; i < 4; ++i) if (Finder.bSlot[i] && Shaken[i] != 0) { XINPUT_VIBRATION V = {}; Set((DWORD)i, &V); }
			for (const TUniquePtr<FXbox>& S : OpenX) S->Tell(0.f, 0.f);
			FPlatformProcess::Sleep(0.02f);
			Open.Reset();
			OpenX.Reset();
			return 0;
		}

	private:
		TArray<TUniquePtr<FSony>> Open;
		TArray<TUniquePtr<FXbox>> OpenX;
		FXGet Get = nullptr;
		FXSet Set = nullptr;
		FBellyPadState Slots[4];
		uint32 Shaken[4] = {};
		double Polled = 0.0, Mixed = 0.0, Told = 0.0, SonyUsed = -1.0, OtherUsed = -1.0, SlotUsed = -1.0, OwnFrom = -1.0;
		bool bOwn = true;                          // XInput says nothing: believe the driver

		bool Slot() const { for (const std::atomic<bool>& b : Finder.bSlot) if (b) return true; return false; }
		bool Virtual() const { if (Slot()) return true; for (const TUniquePtr<FXbox>& S : OpenX) if (S->bThere) return true; return false; }

		bool Poll()
		{
			bool bNews = false;
			if (Get) for (int32 i = 0; i < 4; ++i)
			{
				if (!Finder.bSlot[i]) continue;
				XINPUT_STATE X = {};
				FBellyPadState S;
				if (Get((DWORD)i, &X) != ERROR_SUCCESS) { Finder.bSlot[i] = false; UE_LOG(LogTip, Display, TEXT("Pad: the one in place %d is gone"), i + 1); }
				else S = Words(X.Gamepad);
				bNews |= FMemory::Memcmp(&S, &Slots[i], sizeof(S)) != 0;
				Slots[i] = S;
			}
			const double Time = FPlatformTime::Seconds();
			for (int32 i = OpenX.Num() - 1; i >= 0; --i)
			{
				FXbox& S = *OpenX[i];
				const FBellyPadState Before = S.Now;
				S.Listen(Time);
				bNews |= FMemory::Memcmp(&S.Now, &Before, sizeof(Before)) != 0;
				if (!S.bGone) continue;
				{ FScopeLock _(&G.Lock); Finder.Known.Remove(S.Path); }
				OpenX.RemoveAt(i);
				bNews = true;
			}
			return bNews;
		}

		void All(double Now)
		{
			FBellyPadState M;
			int32 Count = 0;
			for (const TUniquePtr<FSony>& S : Open) { M.Add(S->Now); ++Count; if (S->Now.Busy()) SonyUsed = Now; }
			for (int32 i = 0; i < 4; ++i) if (Finder.bSlot[i]) { M.Add(Slots[i]); ++Count; if (Slots[i].Busy() && Now - SonyUsed > 0.15) OtherUsed = Now; }
			// the same pads once more, asked at their driver. Normally XInput says the same. If it stays silent while somebody presses
			// something, it is the one that is wrong. If it speaks, it is right: a layout somebody made in Steam may say something else
			FBellyPadState Own, Slots1;
			int32 CountX = 0, CountS = 0;
			for (int32 i = 0; i < 4; ++i) if (Finder.bSlot[i]) { Slots1.Add(Slots[i]); ++CountS; }
			for (const TUniquePtr<FXbox>& S : OpenX) if (S->bThere) { Own.Add(S->Now); ++CountX; }
			if (Slots1.Busy()) { SlotUsed = Now; bOwn = false; }
			if (!CountS) bOwn = true;
			if (!Own.Busy()) OwnFrom = -1.0;
			else if (OwnFrom < 0.0) OwnFrom = Now;
			else if (Now - OwnFrom > 0.08 && Now - SlotUsed > 0.08) bOwn = true;
			if (bOwn) { M.Add(Own); if (Own.Busy() && Now - SonyUsed > 0.15) OtherUsed = Now; }
			Count += FMath::Max(0, CountX - CountS);
			Mix(M);
			FScopeLock _(&G.Lock);
			G.Count = Count;
			if (G.bEverywhere) G.Ways = FString::Printf(TEXT("XInput %d pads, keys %04x, stick %.2f; driver %d pads, keys %04x, stick %.2f; believes the %s"), CountS, Slots1.Keys, Slots1.Lx, CountX, Own.Keys, Own.Lx, bOwn ? TEXT("driver") : TEXT("XInput"));
			// one that is there but does not talk to us talks to somebody who pretends to be an Xbox pad. If ours is silent while the other
			// one is used, the other one is a pad of its own
			G.bSony = G.bLocked || (Open.Num() && (SonyUsed >= OtherUsed || !Virtual()));
			if (Open.Num()) G.Name = NameOf(Open[0]->Product);
			else if (Count) G.Name = TEXT("Gamepad");
			else G.Name.Reset();
		}

		void Tell(double Now)
		{
			float Strong = 0.f, Weak = 0.f;
			FColor Light;
			EBellyTrigger L, R;
			{
				FScopeLock _(&G.Lock);
				for (const FShaking& S : G.Shakes) if (const float K = S.Long > 0.f ? 1.f - (float)(Now - S.From) / S.Long : 0.f; K > 0.f) { const float E = FMath::Min(1.f, K * 1.6f); Strong += S.Strong * E; Weak += S.Weak * E; }
				Light = G.Light;
				L = G.Left;
				R = G.Right;
			}
			if (!G.bFront && !G.bEverywhere) { Strong = Weak = 0.f; L = R = EBellyTrigger::Free; }
			// steps, or it would be told something new all the time
			Strong = FMath::RoundToFloat(FMath::Min(Strong, 1.f) * 24.f) / 24.f;
			Weak = FMath::RoundToFloat(FMath::Min(Weak, 1.f) * 24.f) / 24.f;
			const bool bVirtual = Virtual();
			// if somebody stands between the pad and us, it is his to talk to
			if (!bVirtual) for (const TUniquePtr<FSony>& S : Open) S->Tell(Strong, Weak, Light, L, R);
			if (bVirtual && !Slot()) for (const TUniquePtr<FXbox>& S : OpenX) S->Tell(Strong, Weak);
			if (Set) for (int32 i = 0; i < 4; ++i) if (Finder.bSlot[i])
			{
				XINPUT_VIBRATION V;
				V.wLeftMotorSpeed = (WORD)(Strong * 65535.f);
				V.wRightMotorSpeed = (WORD)(Weak * 65535.f);
				const uint32 Is = (uint32)V.wLeftMotorSpeed << 16 | V.wRightMotorSpeed;
				if (Is != Shaken[i]) { Shaken[i] = Is; Set((DWORD)i, &V); }
			}
		}
	};

	TUniquePtr<FReader> Reader;
#endif

	// ------------------------------------------------------------------------------------------------ to the engine

	/** For the menus, which only know what the engine tells them */
	class FDevice final : public IInputDevice
	{
	public:
		explicit FDevice(const TSharedRef<FGenericApplicationMessageHandler>& InTo) : To(InTo) {}
		virtual void Tick(float) override {}
		virtual void SetMessageHandler(const TSharedRef<FGenericApplicationMessageHandler>& InTo) override { To = InTo; }
		virtual bool Exec(UWorld*, const TCHAR*, FOutputDevice&) override { return false; }
		virtual void SetChannelValue(int32, FForceFeedbackChannelType, float) override {}
		virtual void SetChannelValues(int32, const FForceFeedbackValues&) override {}
		virtual bool IsGamepadAttached() const override { return BellyPad::Count() > 0; }

		virtual void SendControllerEvents() override
		{
			G.bFront = FPlatformApplicationMisc::IsThisApplicationForeground();
			FBellyPadState S;
			{
				FScopeLock _(&G.Lock);
				S = G.State;
				S.Keys |= G.TapsEngine;
				G.TapsEngine = G.State.Keys;
			}
			if (!G.bFront && !G.bEverywhere) S = FBellyPadState();
			const FPlatformUserId User = IPlatformInputDeviceMapper::Get().GetPrimaryPlatformUser();
			const FInputDeviceId Id = IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
			const auto Axis = [&](const FGamepadKeyNames::Type& Name, float V, float& Old) { if (V != Old || V != 0.f) To->OnControllerAnalog(Name, User, Id, V); Old = V; };
			Axis(FGamepadKeyNames::LeftAnalogX, S.Lx, Was.Lx);
			Axis(FGamepadKeyNames::LeftAnalogY, S.Ly, Was.Ly);
			Axis(FGamepadKeyNames::RightAnalogX, S.Rx, Was.Rx);
			Axis(FGamepadKeyNames::RightAnalogY, S.Ry, Was.Ry);
			Axis(FGamepadKeyNames::LeftTriggerAnalog, S.L2, Was.L2);
			Axis(FGamepadKeyNames::RightTriggerAnalog, S.R2, Was.R2);
			// sticks and triggers are buttons as well, once they are pushed far enough. What is pressed lets go a little later than it began
			const auto Far = [&](int32 i, float V) { return V > (Again[i] > 0.0 ? 0.40f : 0.55f); };
			const bool Down[24] = { S.Is(EPad::A | EPad::BackR), S.Is(EPad::B), S.Is(EPad::X | EPad::BackL), S.Is(EPad::Y), S.Is(EPad::L1), S.Is(EPad::R1), S.Is(EPad::Menu), S.Is(EPad::View), S.Is(EPad::L3), S.Is(EPad::R3), S.Is(EPad::Up), S.Is(EPad::Down), S.Is(EPad::Left), S.Is(EPad::Right),
				Far(14, S.L2), Far(15, S.R2), Far(16, S.Ly), Far(17, -S.Ly), Far(18, -S.Lx), Far(19, S.Lx), Far(20, S.Ry), Far(21, -S.Ry), Far(22, -S.Rx), Far(23, S.Rx) };
			static const FGamepadKeyNames::Type Names[24] = { FGamepadKeyNames::FaceButtonBottom, FGamepadKeyNames::FaceButtonRight, FGamepadKeyNames::FaceButtonLeft, FGamepadKeyNames::FaceButtonTop, FGamepadKeyNames::LeftShoulder, FGamepadKeyNames::RightShoulder, FGamepadKeyNames::SpecialRight, FGamepadKeyNames::SpecialLeft, FGamepadKeyNames::LeftThumb, FGamepadKeyNames::RightThumb,
				FGamepadKeyNames::DPadUp, FGamepadKeyNames::DPadDown, FGamepadKeyNames::DPadLeft, FGamepadKeyNames::DPadRight, FGamepadKeyNames::LeftTriggerThreshold, FGamepadKeyNames::RightTriggerThreshold, FGamepadKeyNames::LeftStickUp, FGamepadKeyNames::LeftStickDown, FGamepadKeyNames::LeftStickLeft, FGamepadKeyNames::LeftStickRight, FGamepadKeyNames::RightStickUp, FGamepadKeyNames::RightStickDown, FGamepadKeyNames::RightStickLeft, FGamepadKeyNames::RightStickRight };
			const double Now = FPlatformTime::Seconds();
			for (int32 i = 0; i < 24; ++i)
			{
				if (Down[i] && Again[i] == 0.0) { Again[i] = Now + 0.38; To->OnControllerButtonPressed(Names[i], User, Id, false); }
				else if (Down[i] && Now > Again[i]) { Again[i] = Now + 0.11; To->OnControllerButtonPressed(Names[i], User, Id, true); }
				else if (!Down[i] && Again[i] != 0.0) { Again[i] = 0.0; To->OnControllerButtonReleased(Names[i], User, Id, false); }
			}
		}

	private:
		TSharedRef<FGenericApplicationMessageHandler> To;
		FBellyPadState Was;
		double Again[24] = {};
	};

	class FDevices final : public IInputDeviceModule
	{
	public:
		virtual TSharedPtr<IInputDevice> CreateInputDevice(const TSharedRef<FGenericApplicationMessageHandler>& To) override { return MakeShared<FDevice>(To); }
	};
	TUniquePtr<FDevices> Devices;
}

// ------------------------------------------------------------------------------------------------ to the game

void BellyPad::Start()
{
	if (Devices || IsRunningCommandlet() || IsRunningDedicatedServer()) return;
	Devices = MakeUnique<FDevices>();
	IModularFeatures::Get().RegisterModularFeature(IInputDeviceModule::GetModularFeatureName(), Devices.Get());
#if PLATFORM_WINDOWS
	Reader = MakeUnique<FReader>();
#endif
}

void BellyPad::Stop()
{
	if (!Devices) return;
	IModularFeatures::Get().UnregisterModularFeature(IInputDeviceModule::GetModularFeatureName(), Devices.Get());
#if PLATFORM_WINDOWS
	Reader.Reset();
#endif
	Devices.Reset();
}

FBellyPadState BellyPad::Now()
{
	FScopeLock _(&G.Lock);
	FBellyPadState S = G.State;
	S.Keys |= G.TapsGame;
	G.TapsGame = G.State.Keys;
	return G.bFront || G.bEverywhere ? S : FBellyPadState();
}

int32 BellyPad::Count() { FScopeLock _(&G.Lock); return G.Count + (G.bPretend ? 1 : 0); }
bool BellyPad::Sony() { FScopeLock _(&G.Lock); return G.bSony || G.bPretend; }
bool BellyPad::Locked() { FScopeLock _(&G.Lock); return G.bLocked && G.Count == 0; }
FString BellyPad::Name() { FScopeLock _(&G.Lock); return G.Name; }
FString BellyPad::Ways() { FScopeLock _(&G.Lock); return G.Ways; }
void BellyPad::Everywhere(bool bOn) { G.bEverywhere = bOn; }

void BellyPad::Shake(float Strong, float Weak, float Seconds)
{
	FScopeLock _(&G.Lock);
	G.Shakes[G.NextShake++ % UE_ARRAY_COUNT(G.Shakes)] = { Strong, Weak, Seconds, FPlatformTime::Seconds() };
}

void BellyPad::Light(const FLinearColor& C)
{
	// steps, for the same reason
	const auto Step = [](float K) { return (uint8)(FMath::RoundToInt32(FMath::Clamp(K, 0.f, 1.f) * 31.f) * 8); };
	FScopeLock _(&G.Lock);
	G.Light = FColor(Step(C.R), Step(C.G), Step(C.B));
}

void BellyPad::Triggers(EBellyTrigger Left, EBellyTrigger Right)
{
	FScopeLock _(&G.Lock);
	G.Left = Left;
	G.Right = Right;
}

void BellyPad::Pretend(TConstArrayView<uint8> Report, uint16 Product, bool bAir)
{
	FBellyPadState S;
	FScopeLock _(&G.Lock);
	G.bPretend = Report.Num() && Read(Report.GetData(), Report.Num(), Product, bAir, S);
	G.Fake = S;
	if (!G.bPretend) return;
	G.State.Add(S);
	G.TapsGame |= S.Keys;
	G.TapsEngine |= S.Keys;
}