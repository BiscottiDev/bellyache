// Everything one player sees and hears: builds a level, runs the slide, holds the camera, and lets the penguins comment.
#pragma once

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
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class UTipModel;
class UTipRope;

enum class EBellyMode : uint8
{
	Show,       // behind the menus: a rival slides, the camera strolls around it
	Ready,      // three, two, one
	Run,
	Done
};

enum class EBellyPage : uint8 { Title, Levels, Hats, Settings, Net, Lobby, Play, Pause, Result, Help };

struct FBellyKeys
{
	FVector2D Move = FVector2D::ZeroVector, Look = FVector2D::ZeroVector;
	bool bJump = false, bFlop = false, bBack = false, bRestart = false, bSkip = false, bSquawk = false, bEsc = false, bAnyPad = false;
};

/** Somebody else on the track */
struct FBellyBody
{
	TObjectPtr<ATipPenguin> Body;
	FQuat Frame = FQuat::Identity;
	FVector At = FVector::ZeroVector, Vel = FVector::ZeroVector;    // cm
	FString Name;
	int32 Colour = 0;
	double Way = 0.0;
	bool bGhost = false, bShown = false, bDone = false, bFresh = true;
	uint8 Tick = 0;
	float Silence = 0.f;
	int32 PlayerId = -1;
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
	/** Gary holds your flipper: on to the next checkpoint, thirty seconds and all honour gone */
	void Skip();
	bool CanSkip() const;
	void Turn(EBellyPage To);
	void Dress();
	void Say(const FString& Text, float Seconds = 4.f, bool bLoud = false);
	void Tone(FName Name, float Volume = 1.f, float Pitch = 1.f);
	void StartMarathon();
	bool Project(const FVector& P, FVector2f& Share, float& Metres) const;

	EBellyPage Page = EBellyPage::Title, Before = EBellyPage::Title;
	EBellyMode Mode = EBellyMode::Show;
	const FBellyLevel* L = nullptr;
	FBellyState S;
	float ModeT = 0.f, PageT = 0.f, DeadT = 0.f, Cover = 1.f;
	bool bLoaded = false;
	// for the display
	struct FLine { FString Text; float T = 0.f, Long = 4.f; bool bLoud = false; };
	TArray<FLine> Lines;                   // one after the other
	FString Pop;                           // short and big
	float PopT = 9.f;
	FLinearColor PopC = FLinearColor::White;
	int32 SameSpot = 0;
	float Rage = 0.f;                      // 0..1
	bool bHelped = false;
	float CheckAt = -1.f, CheckGap = 0.f, CheckT = 9.f;     // time at the last checkpoint against the ghost
	bool bCheckGap = false;
	// the result
	int32 WonMedal = 4;
	float WonTime = 0.f, WonBefore = 0.f;
	bool bRecord = false;
	int32 BeatRivals = 0;
	FString WonLine, WonRival;
	TArray<const TCHAR*> NewHats;
	// all ten in a row
	bool bMarathon = false;
	float MarathonTime = 0.f;
	int32 MarathonDeaths = 0;

	TArray<FBellyBody> Others;             // ghosts and guests
	const FBellyGhost* Rival() const { return RivalRun; }
	double GhostTimeAt(double Way) const;
	FVector Mine = FVector::ZeroVector;    // cm, where the own penguin is drawn
	float CountLeft() const { return Countdown; }
	double SpeedNow() const { return (S.V + S.Carry).Size(); }

	/** Tests: these inputs instead of the player's */
	TArray<FBellyInput> Auto;
	int32 AutoAt = 0;
	FBellyKeys Keys;
	TSharedPtr<SBellyRoot> Ui;
	FVector EyeAt = FVector::ZeroVector;
	FRotator EyeRot = FRotator::ZeroRotator;
	float EyeFov = 90.f, Aspect = 1.7778f;

private:
	struct FThing { TObjectPtr<UProceduralMeshComponent> Mesh; TObjectPtr<UTipModel> Model; TObjectPtr<UTipRope> Rope; TObjectPtr<UMaterialInstanceDynamic> Mat; FVector Shift = FVector::ZeroVector; FQuat Turn = FQuat::Identity; float Shown = -1.f; bool bHide = false; };
	struct FMark { TObjectPtr<UProceduralMeshComponent> Mesh; TObjectPtr<UMaterialInstanceDynamic> Mat; TObjectPtr<UTipModel> Model; int32 Zone = -1; float Pulse = 0.f; };
	struct FFan { TObjectPtr<ATipPenguin> Body; FVector At; float Yaw; FString Clip; float Next = 0.f; };

	void Test(float Dt);
	void Build();
	void Clear();
	UProceduralMeshComponent* NewMesh(const struct FBellyGeo& G, UMaterialInstanceDynamic** OutMat = nullptr, bool bShadow = true);
	UMaterialInstanceDynamic* NewMat();
	void Paint(ATipPenguin* B, int32 Colour, const FString& Hat, bool bGhost);
	FString GhostFile() const;
	void Go(EBellyMode To);
	UTipModel* NewModel(const FString& Name);
	/** Makes a model as large as this, and says where its middle has to be */
	float Fit(UTipModel* M, double Size, bool bTall, FVector& Shift) const;
	ATipPenguin* NewPenguin();
	void ReadKeys(float Dt);
	void Slide(float Dt);
	void Hear(const TArray<FBellyNote>& Notes);
	void Won();
	void Online(float Dt);
	void ShowParts(float Dt);
	void ShowBody(ATipPenguin* B, FQuat& Frame, const FVector& P, const FVector& V, const FVector& N, uint8 Flags, float LookYaw, float Dt, bool bSnap);
	void ShowOthers(float Dt);
	void ShowFans(float Dt);
	void Camera(float Dt);
	void Around(float Dt);
	void LoadGhosts();

	UPROPERTY(Transient) TObjectPtr<ATipSky> Sky;
	UPROPERTY(Transient) TObjectPtr<ATipSea> Sea;
	UPROPERTY(Transient) TObjectPtr<ATipFx> Fx;
	UPROPERTY(Transient) TObjectPtr<ATipAir> Air;
	UPROPERTY(Transient) TObjectPtr<ATipSound> Sound;
	UPROPERTY(Transient) TObjectPtr<ATipPenguin> Me;
	UPROPERTY(Transient) TArray<TObjectPtr<UActorComponent>> Made;
	UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Mats;
	UPROPERTY(Transient) TArray<TObjectPtr<ATipPenguin>> Pool;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Shade;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ShadeMat;

	TArray<FThing> Things;                 // one for every part of the level
	TArray<FMark> Marks;
	TArray<FFan> Fans;
	const FBellyGhost* RivalRun = nullptr;
	FBellyGhost OwnRun, NewRun;
	TArray<double> GhostWay;               // where the rival was, for every sample
	FBellyState Was;                       // one step earlier, to draw what lies between
	FQuat Frame_ = FQuat::Identity;
	FVector CamUp = FVector::UpVector;
	TObjectPtr<UMaterialInstanceDynamic> IceMat;
	FVector LoopEye = FVector::ZeroVector;
	FQuat LoopRot = FQuat::Identity;
	float LoopK = 0.f;
	float Countdown = 0.f, FaceYaw = 0.f, FlatT = 0.f;
	int32 Loaded = 0;
	bool bSentDone = false, bRivalHome = false;
	double LastBonk = -10.0;
	double Left = 0.0, SeaClock = 0.0, ShowT = 0.0;
	float CamYaw = 0.f, CamPitch = -14.f, LookIdle = 9.f, CamBack = 480.f, Shake = 0.f, Fov = 84.f, SquawkT = 0.f, DustT = 0.f, NetT = 0.f, OrbitT = 0.f, SlideHear = 0.f, FaceT = 0.f;
	FVector Focus = FVector::ZeroVector;
	bool bFreshCam = true, bFreshBody = true, bCheerDone = false, bSteady = false;
	int32 LastSpot = -100, NetRound = -1, CountSaid = 9;
	uint8 NetTick = 0;
	double LastDeath = -100.0;
	FVector2D MouseWas = FVector2D::ZeroVector;
};
