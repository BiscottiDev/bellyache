// The iceberg you see: chunk meshes made on worker threads, one component for all of them, and the volumes through which light
// travels in the ice (how much ice there is, how far it is to the sun, how much sky and daylight a spot gets, what is wet).
#pragma once

#include <atomic>
#include <memory>
#include <vector>

#include "Components/MeshComponent.h"
#include "CoreMinimal.h"
#include "Core/Content.h"
#include "Core/Mesher.h"
#include "Core/SkyVis.h"
#include "Engine/VolumeTexture.h"
#include "GameFramework/Actor.h"
#include "Tasks/Task.h"
#include "UObject/StrongObjectPtr.h"
#include "TipIce.generated.h"

class UMaterialInstanceDynamic;
class USceneCaptureComponent2D;
class UVolumeTexture;
struct FTipIceChunk;
using FTipIceChunkRef = TSharedPtr<FTipIceChunk, ESPMode::ThreadSafe>;

/** Any number of small ice meshes drawn with one transform. Single ones can be replaced without touching the others */
UCLASS()
class TIP_API UTipIce : public UMeshComponent
{
	GENERATED_BODY()
public:
	UTipIce();
	/** Any thread. Mesh in berg-local metres; Middle becomes the origin (cm) */
	static FTipIceChunkRef Make(const tip::IceMesh& M, const FVector& Middle);
	/** All of these at once, so that no gap opens between neighbours. A null entry removes that chunk */
	void Swap(const TArray<TPair<int32, FTipIceChunkRef>>& New);
	void Clear();
	/** Whole component, cm */
	void Span(const FBox& B) { Box = B; UpdateBounds(); }
	int32 Triangles() const;

	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& T) const override { return FBoxSphereBounds(Box).TransformBy(T); }
	virtual int32 GetNumMaterials() const override { return 1; }
	/** Read by the proxy */
	TMap<int32, FTipIceChunkRef> Chunks;

private:
	FBox Box = FBox(FVector(-100), FVector(100));
};

/** Everything about how light gets around in the ice, in cells of one metre. Works on its own thread, a few times a second */
class FTipIceVolumes
{
public:
	static constexpr int32 MX = tip::NX / 2, MY = tip::NY / 2, MZ = tip::NZ / 2, Cells = MX * MY * MZ;
	~FTipIceVolumes() { Wait(); }
	void Load(const tip::Field& F);
	void Touched(const tip::Field& F, const tip::VoxelBox& B);
	/** Something has just melted here (berg-local metres) */
	void Melted(const FVector3f& At, float R, float Heat = 1.f);
	/** Starts work and shows results. Sun: towards it, berg-local (x, y up, z) */
	void Step(float Dt, const FVector3f& Sun);
	void Wait();
	/** 0 in a deep cave, 1 under the open sky; berg-local metres */
	float SkyAt(const FVector3f& L) const;
	/** Is this place inside or behind ice, as seen from the sun? Metres of ice on the way */
	float SunDepthAt(const FVector3f& L) const;
	bool Ready() const { return Shown.Num() > 0; }

	/** r: ice, g: root of the metres to the sun, b: open sky, a: daylight that trickles through the ice */
	TStrongObjectPtr<UVolumeTexture> Light;
	/** r: wet, g: hot */
	TStrongObjectPtr<UVolumeTexture> Wet;

private:
	void Average(const tip::Field& F, int32 X, int32 Y, int32 Z);
	void Sweep(const FVector3f& To, TArray<float>& Out) const;
	void Work(FVector3f Sun, bool bIce);
	static constexpr int32 At(int32 X, int32 Y, int32 Z) { return Y + MY * (X + MX * Z); }

	TArray<float> Ice;                          // share of ice, 0..1
	tip::SkyVis Sky;
	TArray<float> ToSun;
	TArray<uint8> Ambient, Packed, Shown;
	FVector3f SunDone = FVector3f::ZeroVector;
	bool bIceNew = false, bBusy = false;
	float Since = 0.f;
	UE::Tasks::TTask<void> Job;
	struct FBoxNew { tip::VoxelBox B; };
	TArray<FBoxNew> Waiting;                    // changes that came in while the worker was busy
	const tip::Field* Field = nullptr;

	struct FStamp { FVector3f At; float R, Heat; };
	TArray<FStamp> Stamps;
	TArray<float> Wetness, Hotness;
	TArray<uint8> WetPacked;
	UE::Tasks::TTask<void> WetJob;
	bool bWetBusy = false, bWetAny = false;
	float WetSince = 0.f;
};

/** One iceberg with everything that belongs to its body */
UCLASS()
class TIP_API ATipBerg : public AActor
{
	GENERATED_BODY()
public:
	ATipBerg();
	virtual void EndPlay(const EEndPlayReason::Type Why) override;

	/** The field has to stay where it is until Load is called again or the berg goes away */
	void Load(const tip::Field& F, int32 Seed, tip::BiomeId Biome, std::shared_ptr<const tip::SkinVolume> Hide = nullptr);
	/** 0..1 while the first meshes are being made */
	float Progress() const;
	void Dirty(const std::vector<int>& Chunks);
	void Touched(const std::vector<tip::VoxelBox>& Boxes);
	void Melted(double Lx, double Ly, double Lz, double R, float Heat);
	/** W: metres of ice above the sea. Sun: towards it, in the world */
	void Step(float Dt, double W, const FVector& Sun);

	/** Loose ice: a component that moves on its own. The mesh is ready a moment later */
	UTipIce* NewPiece(std::shared_ptr<const tip::Piece> P, const FVector& MiddleLocal);

	/** Berg-local metres (y up) to the world and back */
	FVector ToWorld(double Lx, double Ly, double Lz) const { return GetActorLocation() + FVector(Lx, Lz, Ly) * 100.0; }
	FVector3f ToLocal(const FVector& P) const { const FVector D = (P - GetActorLocation()) * 0.01; return FVector3f((float)D.X, (float)D.Z, (float)D.Y); }
	float SkyAt(const FVector& P) const { return Volumes.SkyAt(ToLocal(P)); }

	/** These can be seen through the ice from now on */
	void Freeze(UPrimitiveComponent* C);
	void Thaw(UPrimitiveComponent* C);
	/** A light inside the ice, for this frame. Radius in metres */
	void Shine(const FVector& At, float Radius, const FLinearColor& C) { Shines.Add({ ToLocal(At), Radius, C }); }
	/** How many metres deep you can look into the ice */
	void Sight(float Metres);

	UPROPERTY(Transient) TObjectPtr<UTipIce> Ice;
	UPROPERTY(Transient) TObjectPtr<USceneCaptureComponent2D> Within;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Mat;
	FTipIceVolumes Volumes;

private:
	struct FShine { FVector3f At; float R; FLinearColor C; };
	TArray<FShine> Shines;
	int32 Shone = 0;
	UPROPERTY(Transient) TObjectPtr<class UTextureRenderTarget2D> Picture;
	struct FBatch
	{
		std::vector<tip::MeshJob> Jobs;
		TArray<TPair<int32, FTipIceChunkRef>> Out;
		std::atomic<int32> Done{ 0 };
		UE::Tasks::TTask<void> Task;
		int32 Load = 0;
	};
	void Start();
	const tip::Field* Field = nullptr;
	std::shared_ptr<const tip::SkinVolume> Skin;
	UE::Tasks::TTask<std::shared_ptr<const tip::SkinVolume>> SkinTask;
	TArray<TSharedPtr<FBatch, ESPMode::ThreadSafe>> Flying;
	TSet<int32> Waiting;
	int32 Loads = 0, FirstLeft = 0, FirstAll = 1;
	struct FPieceJob { TWeakObjectPtr<UTipIce> Comp; TSharedPtr<TArray<TPair<int32, FTipIceChunkRef>>, ESPMode::ThreadSafe> Out; UE::Tasks::TTask<void> Task; };
	TArray<FPieceJob> PieceJobs;
};
