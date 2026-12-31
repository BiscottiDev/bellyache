// What this player chose, kept on this computer. In GameUserSettings.ini and nowhere else: in a finished game Unreal does not write any
// other file, and does not say so either (DISABLE_GENERATED_INI_WHEN_COOKED).
#pragma once

#include "UObject/Object.h"
#include "TipSettings.generated.h"

UCLASS(Config = GameUserSettings, ConfigDoNotCheckDefaults)
class TIP_API UTipSettings : public UObject
{
	GENERATED_BODY()
public:
	static UTipSettings* Get();

	// ---- the penguin
	UPROPERTY(Config) FString Name;
	UPROPERTY(Config) int32 Colour = 0;
	UPROPERTY(Config) FString Hat = TEXT("beanie");
	/** A random id made once, so that a host recognises a friend who comes back */
	UPROPERTY(Config) FString Id;

	// ---- picture
	UPROPERTY(Config) int32 Quality = -1;                 // -1: not chosen yet, 0 low .. 3 ultra
	UPROPERTY(Config) float RenderScale = 100.f;
	UPROPERTY(Config) int32 WindowMode = 1;               // 0 full screen, 1 borderless, 2 window
	UPROPERTY(Config) bool bVSync = true;
	UPROPERTY(Config) int32 FrameLimit = 0;
	UPROPERTY(Config) float Fov = 100.f;
	UPROPERTY(Config) float Shake = 1.f;
	UPROPERTY(Config) float Bob = 1.f;
	UPROPERTY(Config) float UiScale = 1.f;
	UPROPERTY(Config) bool bThird = false;
	UPROPERTY(Config) bool bShowFps = false;
	UPROPERTY(Config) bool bCalm = false;                 // fewer flashes and shakes

	// ---- hands
	UPROPERTY(Config) float MouseSpeed = 1.f;
	UPROPERTY(Config) float PadSpeed = 1.f;
	UPROPERTY(Config) bool bInvert = false;
	UPROPERTY(Config) float Rumble = 0.8f;                // gamepads: how much they shake. 0: triggers stay soft as well
	UPROPERTY(Config) int32 Symbols = 0;                  // on buttons: 0 those of the pad that is used, 1 PlayStation, 2 Xbox
	/** Keys that were changed: name of the action, name of the key */
	UPROPERTY(Config) TMap<FString, FString> Keys;

	// ---- ears
	UPROPERTY(Config) float Volume = 0.7f;
	UPROPERTY(Config) float Ambience = 0.8f;
	UPROPERTY(Config) float Swells = 0.6f;
	UPROPERTY(Config) float UiVolume = 0.7f;

	// ---- what has been explained already
	UPROPERTY(Config) int32 TutorialStep = 0;
	UPROPERTY(Config) TArray<FString> Tips;
	UPROPERTY(Config) FString LastJoin;
	/** Be on Steam from the start, so that invitations arrive at any time */
	UPROPERTY(Config) bool bSteam = false;
	UPROPERTY(Config) int32 LastSlot = 0;
	/** Recipe that is pinned next to the tank, by its short name */
	UPROPERTY(Config) FString Pin;

	/** A name that can be shown: never empty */
	FString NiceName() const;
	const FString& Pid() const;
	/** 0 low .. 3 ultra, also as long as nobody has chosen */
	int32 Level() const { return FMath::Clamp(Quality < 0 ? 2 : Quality, 0, 3); }
	/** The first start on this computer: finds out what it can do from the time the picture takes. Every frame on the title
	    screen or in the game; below 0: not now. Share: how long this view takes compared to the title screen */
	void Measure(float Dt, float Share);
	void Store();
	/** Once, when the first world is there: everything as it was chosen last time */
	void Start();
	/** Picture settings take effect. bWindow: the window mode too */
	void Apply(bool bWindow);
};
