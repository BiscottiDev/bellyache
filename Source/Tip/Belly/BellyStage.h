// Everything one player sees and hears: builds a circuit, runs the race, holds the camera, and lets the penguins comment.
//
//   BellyStage.cpp       who comes and goes, the flow of a game, keys, the race itself, friends far away
//   BellyStageBuild.cpp  makes the world of a level
//   BellyStageView.cpp   shows what the rules say: bodies, things that move, the camera, the sky, the noise
#pragma once

#include "Belly/BellyDriver.h"
#include "Belly/BellyGhost.h"
#include "Belly/BellySim.h"
#include "GameFramework/Actor.h"
#include "BellyStage.generated.h"

class ABellyController;
class ATipAir;
class ATipFx;
class ATipPenguin;
class ATipSea;
class ATipSky;
class ATipSound;
class SBellyRoot;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class UTipModel;
struct FBellyGeo;

enum class EBellyMode : uint8
{
	Show,       // behind the menus: a race without you, filmed like on television
	Ready,      // five red lamps
	Run,
	Done        // over the line, and on its way home
};

enum class EBellyPage : uint8 { Title, Levels, Hats, Settings, Net, Lobby, Play, Pause, Result, Help };

struct FBellyKeys
{
	float Steer = 0.f, Paddle = 0.f, Brake = 0.f;
	FVector2D Look = FVector2D::ZeroVector;
	bool bJump = false, bFart = false, bBehind = false;                 // held
	bool bBack = false, bRestart = false, bSquawk = false, bEsc = false;
};

/** Somebody else on the ice: a rival who drives, a friend far away, or you, earlier */
struct FBellyRacer
{
	TObjectPtr<ATipPenguin> Body;
	FString Name, Hat;
	int32 Colour = 0, Who = -1, PlayerId = -1;                          // Who: which rival
	bool bDrives = false, bGhost = false, bShown = false, bDone = false, bFresh = true;
	float Time = 0.f;                                                   // when it was home
	// ---- as it is drawn, metres
	FVector P = FVector::ZeroVector, V = FVector::ZeroVector, N = FVector::UpVector;
	double Yaw = 0.0, Way = 0.0;
	float Slip = 0.f, Steer = 0.f;
	uint8 Flags = 0;                                                    // 1 ground, 2 beans, 4 dead
	FQuat Frame = FQuat::Identity;
	float DustT = 0.f, SmellT = 0.f, Talk = 0.f;
	// ---- a rival
	FBellyState S, Was;
	FBellyDriver Driver;
	// ---- a friend
	uint8 Tick = 0;
	float Silence = 0.f;
};

/** One line of the board */
struct FBellyRank
{
	int32 Who = -1;                                                     // -1 is you, else a number in Others
	double Way = 0.0;
	float Time = 0.f, Speed = 0.f;
	bool bDone = false;
};

UCLASS()
class ABellyStage : public AActor
{
	GENERATED_BODY()
public:
	ABellyStage();
	virtual void EndPlay(const EEndPlayReason::Type Why) override;
	virtual void CalcCamera(float Dt, FMinimalViewInfo& Out) override;
	void Begin();
	void Frame(float Dt);

	UPROPERTY(Transient) TObjectPtr<ABellyController> Boss;

	// ---- what the interface asks for
	void Open(int32 Level, EBellyMode How);
	void Restart();
	void Respawn();
	void Turn(EBellyPage To);
	void Dress();
	void Say(const FString& Text, float Seconds = 4.f, bool bLoud = false);
	void Shout(const FString& Text, const FLinearColor& C, float Big = 1.f);
	void Tone(FName Name, float Volume = 1.f, float Pitch = 1.f);
	bool Project(const FVector& P, FVector2f& Share, float& Metres) const;
	/** All ten in a row, for points */
	void StartGrand();
	void NextGrand();

	EBellyPage Page = EBellyPage::Title, Before = EBellyPage::Title;
	EBellyMode Mode = EBellyMode::Show;
	const FBellyLevel* L = nullptr;
	FBellyState S;
	float ModeT = 0.f, PageT = 0.f, DeadT = 0.f, Cover = 1.f;
	bool bLoaded = false;

	// ---- for the display
	struct FLine { FString Text; float T = 0.f, Long = 4.f; bool bLoud = false; };
	TArray<FLine> Lines;                   // one after the other
	struct FShout { FString Text; float T = 9.f, Big = 1.f; FLinearColor C = FLinearColor::White; };
	FShout Pop, Beat;                      // big in the middle; the last landing
	float BeatOff = 0.f;                   // the last press: seconds after the belly touched the ice, below zero: before
	int32 SameSpot = 0;
	float SplitT = 9.f, SplitGap = 0.f, SplitAt = 0.f;                  // at the last arch: against the best run so far
	bool bSplitGap = false;
	float LapFrom = 0.f, LapBest = 0.f, LapLast = 0.f;                  // seconds
	TArray<float> LapTimes;
	float WrongT = 0.f, ChainT = 9.f, GasT = 9.f, HitT = 9.f, FalseT = 9.f;
	FString Corner;                        // where we are
	float CornerT = 9.f;
	float Fall = 9.f;                      // seconds until the ice, while flying
	float CountLeft() const { return Countdown; }
	int32 Lamps() const;                   // how many of the five are red
	/** Seconds: from one lamp to the next, all of them until they go out, and the look around before the first */
	static constexpr float LampEvery = 0.55f;
	static constexpr float LampsLong = 5.f * LampEvery + 0.3f;
	static constexpr float IntroLong = 3.6f;

	// ---- who is where
	TArray<FBellyRacer> Others;
	TArray<FBellyRank> Ranks;              // best first, ghosts not included
	int32 Place() const;                   // 1 is the best
	int32 Field() const { return Ranks.Num(); }
	const FBellyRacer* Of(const FBellyRank& R) const { return Others.IsValidIndex(R.Who) ? &Others[R.Who] : nullptr; }
	int32 Hard() const;                    // of the rivals; 3: there are none

	// ---- the result
	int32 WonMedal = 4, WonPlace = 0;
	float WonTime = 0.f, WonBefore = 0.f;
	bool bRecord = false, bLapRecord = false;
	FString WonLine, WonRival;
	TArray<const TCHAR*> NewHats;
	struct FHome { FString Name; int32 Colour = 0; float Time = 0.f; bool bMe = false; int32 Gain = 0, Points = 0; };
	TArray<FHome> Home;                    // the board at the end, offline
	// ---- the Grand Slide
	bool bGrand = false;
	int32 GrandAt = 0;                     // races done
	int32 GrandPoints[BellyRivals::Count + 1] = {};                     // 0 is you
	int32 GrandPlace() const;

	FVector Mine = FVector::ZeroVector;    // cm, where the own penguin is drawn
	double SpeedNow() const { return S.bDead ? 0.0 : S.Speed(); }
	const FBellyLine& TheLine() const { return Line; }
	const FBellyGhost* Earlier() const { return OwnRun.Samples.Num() ? &OwnRun : nullptr; }

	/** Tests: somebody who knows the way has the keys */
	bool bPilot = false;
	int32 PilotKind = 0;                   // for tests: BellyBot::Person
	FBellyDriver Pilot;
	FBellyFingers Fingers;
	FBellyKeys Keys;
	bool bPad = false;                     // the last keys were those of a gamepad
	TSharedPtr<SBellyRoot> Ui;
	FVector EyeAt = FVector::ZeroVector;
	FRotator EyeRot = FRotator::ZeroRotator;
	float EyeFov = 90.f, Aspect = 1.7778f;

private:
	struct FThing { TObjectPtr<UProceduralMeshComponent> Mesh; TObjectPtr<UTipModel> Model; FVector Shift = FVector::ZeroVector; FQuat Turn = FQuat::Identity; float Scale = 1.f, Wobble = 0.f; int32 Zone = -1; bool bUp = false, bPut = false; };
	struct FGate { TObjectPtr<UMaterialInstanceDynamic> Mat; int32 Check = 0; float Green = 0.f; };
	struct FTribune { TObjectPtr<UMaterialInstanceDynamic> Mat; FVector At; float Cheer = 0.f; };
	struct FFan { TObjectPtr<ATipPenguin> Body; int32 Of = -1; float Next = 0.f; };

	void Test(float Dt);
	// ---- building
	void Build();
	void Clear();
	UProceduralMeshComponent* NewMesh(const FBellyGeo& G, UMaterialInstanceDynamic* M, bool bShadow = true);
	UMaterialInstanceDynamic* NewMat();
	UInstancedStaticMeshComponent* NewCrowd(UStaticMesh* Mesh, const TArray<FTransform>& At, double Far, bool bShadow, bool bMany);
	UTipModel* NewModel(const FString& Name);
	/** Makes a model as large as this, and says where its middle has to be */
	float Fit(UTipModel* M, double Size, FVector& Shift) const;
	ATipPenguin* NewPenguin();
	void Paint(ATipPenguin* B, int32 Colour, const FString& Hat, bool bGhost);

	// ---- the game
	FString GhostFile() const;
	void Go(EBellyMode To);
	void Lineup();
	FBellyRacer& Enter(const FString& Name, int32 Colour, const FString& Hat, bool bGhost);
	void ReadKeys(float Dt);
	void Slide(float Dt);
	void Hear(const TArray<FBellyNote>& Notes);
	void HearOther(FBellyRacer& R, const TArray<FBellyNote>& Notes);
	void Rank();
	void Watch(float Dt);
	void Won();
	void Settle();
	void Online(float Dt);

	// ---- the picture
	void ShowBody(ATipPenguin* B, FQuat& Frame, const FVector& P, const FVector& V, const FVector& N, double Yaw, float Slip, float Steer, uint8 Flags, float Dt, bool bSnap);
	void ShowMe(float Dt);
	void ShowOthers(float Dt);
	void ShowParts(float Dt);
	void ShowFans(float Dt);
	void Smell(const FVector& P, const FVector& V, double Yaw, float& T, float Dt, float K);
	void Spray(const FVector& P, const FVector& V, const FVector& N, float Slip, bool bScrape, float& T, float Dt);
	void Camera(float Dt);
	void Television(float Dt);
	void Around(float Dt);

	UPROPERTY(Transient) TObjectPtr<ATipSky> Sky;
	UPROPERTY(Transient) TObjectPtr<ATipSea> Sea;
	UPROPERTY(Transient) TObjectPtr<ATipFx> Fx;
	UPROPERTY(Transient) TObjectPtr<ATipAir> Air;
	UPROPERTY(Transient) TObjectPtr<ATipSound> Sound;
	UPROPERTY(Transient) TObjectPtr<ATipPenguin> Me;
	UPROPERTY(Transient) TArray<TObjectPtr<UActorComponent>> Made;
	UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Mats;
	UPROPERTY(Transient) TArray<TObjectPtr<ATipPenguin>> Pool;
	UPROPERTY(Transient) TArray<TObjectPtr<ATipPenguin>> FanPool;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Aim;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Mark;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> AimMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> MarkMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Ice;       // everything of the track

	FBellyLine Line;
	TArray<FThing> Things;                 // one for every part of the level, then beans and fish
	TArray<FGate> Gates;                   // the first is the start
	TArray<FTribune> Tribunes;
	TArray<FFan> Fans;
	FBellyGhost OwnRun, NewRun;
	FBellyState Was;                       // one step earlier, to draw what lies between
	FQuat Frame_ = FQuat::Identity;
	int32 Loaded = 0, BuildIn = 0, Seed = 1;
	EBellyMode BuildMode = EBellyMode::Show;
	float Countdown = 0.f, Pressed = -1.f, NoseYaw = 0.f, FlatT = 0.f;
	bool bGoPress = false, bSentDone = false, bHeld = false, bSettled = false;
	double Left = 0.0, SeaClock = 0.0, LastBonk = -10.0;
	int32 LastSpot = -100, NetRound = -1, CountSaid = 9, LastPlace = 0, LastPlaceNo = 0, NextWord = 0, NextCorner = 0;
	uint8 NetTick = 0;
	float PlaceT = 0.f, SquawkT = 0.f, DustT = 0.f, SmellT = 0.f, NetT = 0.f, SlideHear = 0.f, ScrapeHear = 0.f, CrowdHear = 0.f, RushHear = 0.f;
	// ---- the camera
	float CamYaw = 0.f, CamPitch = -10.f, LookYaw = 0.f, LookPitch = 0.f, LookIdle = 9.f, CamBack = 400.f, CamRoll = 0.f, Shake = 0.f, Fov = 84.f, Kick = 0.f, Rush = 0.f, OrbitT = 0.f;
	FVector Focus = FVector::ZeroVector;
	bool bFreshCam = true, bFreshBody = true;
	int32 Shot = -1, Star = 0;
	float ShotT = 0.f, ShotLong = 0.f;
	FVector ShotAt = FVector::ZeroVector;
};