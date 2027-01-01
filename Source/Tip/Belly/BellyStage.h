// Everything one player sees and hears: builds a circuit, runs the race, holds the camera, and lets the penguins comment.
//
//   BellyStage.cpp       who comes and goes, the flow of a game, keys, the race itself, friends far away
//   BellyStageBuild.cpp  makes the world of a level
//   BellyStageWorld.cpp  what only the five crazy places have
//   BellyStageView.cpp   shows what the rules say: bodies, things that move, the camera, the sky, the noise
#pragma once

#include "Belly/BellyDriver.h"
#include "Belly/BellyGhost.h"
#include "Belly/BellyMesh.h"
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
class USpotLightComponent;
class UTipModel;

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

/** The way somebody came: what is left of it in the ice, and in the air */
struct FBellyTrail
{
	struct FKnot { FVector P = FVector::ZeroVector, N = FVector::UpVector, D = FVector::ForwardVector; FLinearColor C = FLinearColor::White; float T = 0.f, Long = 0.f, Cut = 0.f, Side = 0.f, Light = 0.f; };
	TArray<FKnot> All;                                                  // the oldest first
	FVector Dir = FVector::ForwardVector;
	/** Every frame. Cut: how deep, Side: which edge of the belly, Chain: good landings in a row */
	void Step(const FVector& P, const FVector& N, const FVector& V, float Cut, float Side, int32 Chain, float Dt);
};
/** The colour of so many good landings in a row */
FLinearColor BellyHue(int32 Chain);
/** How much somebody lies on the edge of the belly, 0..1 */
float BellyEdge(const FVector& V, float Slip);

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
	uint8 Flags = 0;                                                    // 1 ground, 2 beans, 4 dead, 32 on the edge of the belly
	FQuat Frame = FQuat::Identity, Q = FQuat::Identity;                 // Q: from a flat world to where it is, turned only on roads that turn over
	float DustT = 0.f, SmellT = 0.f, SparkT = 0.f, EdgeT = 0.f, Talk = 0.f, LeadWas = 0.f;
	FBellyTrail Trail;
	// ---- a rival
	FBellyState S, Was;
	FBellyDriver Driver;
	// ---- a friend
	uint8 Tick = 0;
	float Silence = 0.f;
	double Along = -1.0;                                                // on a circuit that turns over: where on the lap it said it was, or below zero
	FVector2D Off = FVector2D::ZeroVector;                              // metres to the right of the middle there, and above the ice
	FVector Flow = FVector::ZeroVector;                                 // how fast: along the road, to the right, up
	double On = -1.0;                                                   // and where it is drawn, while it follows such a road
	FVector2D Beside = FVector2D::ZeroVector;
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
	/** The first ten in a row, for points, or the five for experts */
	void StartGrand(bool bFar = false);
	const TCHAR* GrandName() const { return GrandFrom > 1 ? TEXT("Bad Idea Tour") : TEXT("Grand Slide"); }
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
	/** What plays, for whoever wants to know what that is */
	const class UTipMusic* Music() const;
	/** The beat of the music: 1 when it falls, and gone before the next. Without music there is none */
	float Pulse() const;
	bool bAgain = false;                   // this start is not the first one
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
	int32 GrandAt = 0;                     // races done ...
	int32 GrandFrom = 1, GrandMost = 10;   // ... of so many, and which circuit was the first
	int32 GrandPoints[BellyRivals::Count + 1] = {};                     // 0 is you
	int32 GrandPlace() const;

	FVector Mine = FVector::ZeroVector;    // cm, where the own penguin is drawn
	double SpeedNow() const { return S.bDead ? 0.0 : S.Speed(); }
	const FBellyLine& TheLine() const { return Line; }
	/** A corner of the lap, as the co-driver would read it out */
	struct FBend
	{
		double From = 0.0;                 // metres along the lap where it begins
		float ToApex = 0.f, Long = 0.f, Turn = 0.f, Radius = 0.f, Speed = 0.f;     // metres, radians to the right, m/s for those who know it
		TArray<FVector2f> Shape;           // from above, one comes from below; -0.5..0.5
		FString Name() const;
	};
	/** The next one, and how far it is to its beginning (below zero: one is in it). Skip: the one after so many */
	const FBend* NextBend(float& Away, int32 Skip = 0) const;
	/** Above 1: faster than somebody who knows the way would be here */
	float TooFast() const;
	const FBellyGhost* Earlier() const { return OwnRun.Samples.Num() ? &OwnRun : nullptr; }

	/** Tests: somebody who knows the way has the keys */
	bool bPilot = false;
	int32 PilotKind = 0;                   // for tests: BellyBot::Person
	double TestHour = -1.0;                // for tests: it is that late, wherever one is
	FVector2D TestLook = FVector2D::ZeroVector;
	FBellyDriver Pilot;
	FBellyFingers Fingers;
	FBellyKeys Keys;
	bool bPad = false;                     // the last keys were those of a gamepad
	uint32 PadWas = 0;                     // what was pressed on it a moment ago
	float FeelT = 0.f;
	TSharedPtr<SBellyRoot> Ui;
	FVector EyeAt = FVector::ZeroVector;
	FRotator EyeRot = FRotator::ZeroRotator;
	float EyeFov = 90.f, Aspect = 1.7778f;

private:
	struct FThing { TObjectPtr<UProceduralMeshComponent> Mesh; TObjectPtr<UTipModel> Model; FVector Shift = FVector::ZeroVector; FQuat Turn = FQuat::Identity; float Scale = 1.f, Wobble = 0.f; int32 Zone = -1; bool bUp = false, bPut = false; };
	struct FGate { TObjectPtr<UMaterialInstanceDynamic> Mat; TObjectPtr<UProceduralMeshComponent> Mesh; int32 Check = 0; float Green = 0.f; FVector At = FVector::ZeroVector, F = FVector::ForwardVector; };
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
	void Feel(float Dt);
	void Rumble(float Strong, float Weak, float Seconds);
	void Slide(float Dt);
	void Hear(const TArray<FBellyNote>& Notes);
	/** Somebody has come down in something very hot */
	void Burn(const FVector& At, float K);
	void HearOther(FBellyRacer& R, const TArray<FBellyNote>& Notes);
	void Rank();
	void Watch(float Dt);
	void Won();
	void Settle();
	void Online(float Dt);

	// ---- the picture
	/** Q: the flat world in which Yaw is measured, see FBellyState::Q */
	void ShowBody(ATipPenguin* B, FQuat& Frame, const FQuat& Q, const FVector& P, const FVector& V, const FVector& N, double Yaw, float Slip, float Steer, uint8 Flags, float Dt, bool bSnap);
	void ShowMe(float Dt);
	void ShowOthers(float Dt);
	void ShowParts(float Dt);
	void ShowFans(float Dt);
	// ---- BellyStageNight.cpp
	void BuildNight();
	void ShowNight(float Dt);
	// ---- BellyStageWorld.cpp
	void BuildWorld();
	void BuildModel(const FBellyLevel::FMark& M);
	void ShowWorld(float Dt);
	void Rocket(const FVector& From, float High, float Long = 0.f);        // Long: seconds until it is up there, 0: as long as it takes
	/** The point of the lap at this metre */
	const FBellyRibbon::FPoint& PointAt(double Way) const;
	/** Two cannons full of paper, one at each side of the lap */
	void Cannons(double Way, int32 Many);
	void Party(float Dt);
	/** 0 broad day .. 1 as dark as it gets */
	float Dark() const;
	/** Beak: where it points, Up: away from the ice */
	void Smell(const FVector& P, const FVector& V, const FVector& Beak, const FVector& Up, float& T, float Dt, float K);
	// ---- BellyStageTrail.cpp
	void BuildTrails();
	void BuildBends();                     // BellyStagePace.cpp
	void ShowTrails(float Dt);
	void ShowRings(const FVector& P, bool bFly, bool bNow);
	/** How: 1 along the barrier, 2 through the bank of snow, 4 one's own: thinner, and to the side of where one looks */
	void Spray(const FVector& P, const FVector& V, const FVector& N, float Slip, uint8 How, float& T, float Dt);
	/** On the edge of the belly, for so many seconds: a fan of ice, and sparks that change their colour */
	void Drifting(const FVector& P, const FVector& V, const FVector& N, float Slip, float Long, float& T, float Dt, float K = 1.f);
	// ---- BellyStageTune.cpp
	enum ELoop : int32 { LoopSlide = 1, LoopSea, LoopWind, LoopRush, LoopStorm, LoopScrape, LoopCrowd, LoopFart, LoopSnow, LoopGlide, LoopCarve, LoopJet, LoopNight, LoopPlace, LoopDeep, LoopOther = 20 };
	struct FPost { double Way = 0.0; FVector At = FVector::ZeroVector; float Size = 5.f; };
	TArray<FPost> Posts;                   // what stands next to the lap, in this order
	TArray<FVector2D> Halls;               // from where to where one is inside of something
	double PostWay = -1.0;
	float PostT = 0.f, CarveHear = 0.f, DullHear = 0.f, ThinHear = 0.f, TuneOn = 0.f;
	double TuneOff = 0.0, TunePer = 2.0;   // the beat of the music now is: time of the world x TunePer + TuneOff
	bool bLastPart = false;                // the music has noticed that it is getting serious
	void BuildPosts();
	void Listen(float Dt, bool bUnder);
	void Ambient(float Dt, bool bShow, bool bQuiet);
	float OddT = 3.f;                      // seconds until the place makes itself heard again
	void Tune(float Dt);
	void Camera(float Dt);
	void Television(float Dt);
	/** Whether anything that was built stands between two places, metres */
	bool Hides(const FVector& A, const FVector& B);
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
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Rings;     // below somebody who flies
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Trails;    // of everybody
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RingMat;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> TrailMat;
	FBellyTrail MyTrail;
	TArray<FVector> TV, TN;
	TArray<FVector2D> TU0, TU1, TU2;
	TArray<FLinearColor> TC;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Ice;       // everything of the track

	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> NightMat;  // lamps that are off by day
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> HaloMat;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> OnlyNight;
	UPROPERTY(Transient) TArray<TObjectPtr<USpotLightComponent>> Floods; // they move along with you, from mast to mast
	UPROPERTY(Transient) TObjectPtr<USpotLightComponent> HeadLamp;
	struct FWheel { TObjectPtr<UProceduralMeshComponent> Mesh; TArray<TObjectPtr<UProceduralMeshComponent>> Cabins; FVector At = FVector::ZeroVector; double Yaw = 0.0, R = 20.0; };
	TArray<FWheel> Wheels;
	struct FBalloon { TObjectPtr<UProceduralMeshComponent> Mesh; FVector At = FVector::ZeroVector; double Yaw = 0.0; float Size = 8.f, Burn = 0.f, Next = 3.f; };
	TArray<FBalloon> Balloons;
	struct FFlyer { TObjectPtr<UProceduralMeshComponent> Mesh; FVector At = FVector::ZeroVector; double R = 200.0, Phase = 0.0, Speed = 26.0; };
	TArray<FFlyer> Flyers;                 // in circles over all this
	TArray<FVector> Chimneys;
	struct FShell { FVector P, V; float T = 0.f, G = 14.f; int32 Kind = 0; };
	TArray<FShell> Shells;                 // on their way up
	TArray<FBellyMast> Masts;
	struct FBeam { TObjectPtr<UProceduralMeshComponent> Mesh; TObjectPtr<UMaterialInstanceDynamic> Mat; FVector At = FVector::ZeroVector; double R = 1.0, Long = 1.0; };
	TArray<FBeam> Beams;                   // of light
	struct FVent { FVector At = FVector::ZeroVector; float Size = 3.f, Next = 3.f, Burst = 0.f; };
	TArray<FVent> Vents;                   // something comes out of them
	/** Somebody who lives there and goes round and round */
	struct FSwimmer { TObjectPtr<UTipModel> Model; TObjectPtr<UInstancedStaticMeshComponent> Many; FVector At = FVector::ZeroVector, Shift = FVector::ZeroVector; double R = 80.0, Speed = 7.0, Phase = 0.0, Bob = 4.0, Long = 10.0; float Scale = 1.f; int32 Kind = 0; };
	TArray<FSwimmer> Swimmers;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CurtainMat;
	float RocketT = 4.f, SmokeT = 0.f;
	float PartyT = -1.f, PartyK = 0.f;     // since when somebody is celebrated, and how much
	int32 PartyPaper = 0, PartyFire = 0;

	FBellyLine Line;
	TArray<FBend> Bends;
	double HourNow = -1.0;                 // of the day of 900 seconds, not yet wrapped
	TArray<FThing> Things;                 // one for every part of the level, then beans and fish
	TArray<FGate> Gates;                   // the first is the start
	TArray<FTribune> Tribunes;
	TArray<FFan> Fans;
	FBellyGhost OwnRun, NewRun;
	FBellyState Was;                       // one step earlier, to draw what lies between
	FQuat Frame_ = FQuat::Identity, CamQ = FQuat::Identity;             // CamQ: the flat world of the camera, a moment behind that of the penguin
	FVector Beak = FVector::ForwardVector;                              // where one points, as it is drawn
	int32 Loaded = 0, BuildIn = 0, Seed = 1;
	EBellyMode BuildMode = EBellyMode::Show;
	float Countdown = 0.f, Pressed = -1.f, NoseYaw = 0.f, FlatT = 0.f;
	bool bGoPress = false, bSentDone = false, bHeld = false, bSettled = false;
	double Left = 0.0, SeaClock = 0.0, LastBonk = -10.0;
	int32 LastSpot = -100, NetRound = -1, CountSaid = 9, LastPlace = 0, LastPlaceNo = 0, NextWord = 0, NextCorner = 0;
	uint8 NetTick = 0;
	float PlaceT = 0.f, SquawkT = 0.f, DustT = 0.f, SmellT = 0.f, NetT = 0.f, SlideHear = 0.f, ScrapeHear = 0.f, SnowHear = 0.f, SparkT = 0.f, CrowdHear = 0.f, RushHear = 0.f;
	// ---- the camera
	float CamYaw = 0.f, CamPitch = -10.f, LookYaw = 0.f, LookPitch = 0.f, LookIdle = 9.f, CamBack = 400.f, CamRoll = 0.f, Shake = 0.f, Fov = 84.f, Kick = 0.f, Rush = 0.f, OrbitT = 0.f;
	FVector Focus = FVector::ZeroVector;
	bool bFreshCam = true, bFreshBody = true;
	int32 Shot = -1, Star = 0;
	float ShotT = 0.f, ShotLong = 0.f, BlindT = 0.f;
	float LookT = 0.f;                                                  // until the camera behind the menus looks again whether it sees anything
	struct FStump { FVector C; double R, H; };
	TArray<FStump> Stumps;                                              // trees, rocks, columns, as that camera knows them: round and upright
	bool bStumps = false;
	FVector ShotAt = FVector::ZeroVector;
	float ShotWide = 0.f, CamAim = 0.f;
};