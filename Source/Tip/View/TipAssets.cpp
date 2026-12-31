#include "View/TipAssets.h"

#include "AssetRegistry/IAssetRegistry.h"
#include "Engine/AssetManager.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "LocalVertexFactory.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Paths.h"
#include "PipelineStateCache.h"
#include "PSOPrecache.h"
#include "Sound/SoundWave.h"
#include "Tip.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	TMap<FString, TStrongObjectPtr<UObject>>& Known() { static TMap<FString, TStrongObjectPtr<UObject>> K; return K; }

	template <typename T> T* Find(const TCHAR* Folder, const FString& Name, bool bMaybe = false)
	{
		const FString Path = FString::Printf(TEXT("/Game/Tip/%s/%s.%s"), Folder, *Name, *Name);
		if (const TStrongObjectPtr<UObject>* O = Known().Find(Path)) return Cast<T>(O->Get());
		const double T0 = FPlatformTime::Seconds();
		T* Got = LoadObject<T>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Got && !bMaybe) UE_LOG(LogTip, Warning, TEXT("Missing asset %s"), *Path);
		TipAssets::Spent += (FPlatformTime::Seconds() - T0) * 1000.0;
		TipAssets::Latest = Name;
		Known().Add(Path, TStrongObjectPtr<UObject>(Got));
		return Got;
	}

	TSharedPtr<FStreamableHandle> Coming;
	double Asked = 0.0;          // when, 0: not at all
	bool bHere = false, bThere = false;      // the files; the shaders as well
	uint32 Waiting = 0;          // the most shaders that were in the queue at once

	void Arrived(const TArray<FSoftObjectPath>& All)
	{
		bHere = true;
		for (const FSoftObjectPath& P : All) if (UObject* O = P.ResolveObject()) if (!Known().Contains(P.ToString())) Known().Add(P.ToString(), TStrongObjectPtr<UObject>(O));
		// what the engine cannot see by itself: these are drawn by my own classes and not by its mesh components
		for (const TCHAR* Name : { TEXT("M_Sprite") })
		{
			UMaterialInterface* M = TipAssets::Mat(Name);
			if (!M) continue;
			FPSOPrecacheParams Q;
			Q.bRenderInMainPass = true;
			Q.bCastShadow = false;
			Q.SetMobility(EComponentMobility::Movable);
			M->PrecachePSOs(&FLocalVertexFactory::StaticType, Q);
		}
	}
}

void TipAssets::Preload()
{
	if (Asked > 0.0) return;
	Asked = FPlatformTime::Seconds();
	FCoreDelegates::OnPreExit.AddStatic(&TipAssets::Forget);
	IAssetRegistry* R = IAssetRegistry::Get();
	if (!R) return;
#if WITH_EDITOR
	R->ScanPathsSynchronous({ TEXT("/Game/Tip") });
#endif
	TArray<FAssetData> Found;
	R->GetAssetsByPath(TEXT("/Game/Tip"), Found, true);
	TArray<FSoftObjectPath> All;
	All.Reserve(Found.Num());
	// the materials first: their shaders take the longest
	for (int32 Round = 0; Round < 2; ++Round) for (const FAssetData& A : Found)
		if (A.AssetClassPath != UWorld::StaticClass()->GetClassPathName() && (A.PackagePath == TEXT("/Game/Tip/Mat")) == (Round == 0)) All.Add(A.GetSoftObjectPath());
	if (All.Num()) Coming = UAssetManager::GetStreamableManager().RequestAsyncLoad(All, FStreamableDelegate::CreateLambda([All] { Arrived(All); }));
}

bool TipAssets::Ready()
{
	if (Asked <= 0.0 || bThere) return true;
	const double Gone = FPlatformTime::Seconds() - Asked;
	const uint32 Left = PipelineStateCache::NumActivePrecacheRequests();
	Waiting = FMath::Max(Waiting, Left);
	static double Files = 0.0;
	static FString Queue;
	static int32 Said = 0;
	if (bHere && Files <= 0.0) Files = Gone;
	if (Gone * 2.0 > Said) { ++Said; Queue += FString::Printf(TEXT(" %u"), Left); }
	bThere = Gone > 20.0 || ((!Coming || bHere) && Left == 0);
	if (bThere)
	{
		Story = FString::Printf(TEXT("everything is there after %.2f s (the files after %.2f s): %d things, at most %u shaders at once, every half second:%s"), Gone, Files, Known().Num(), Waiting, *Queue);
		UE_LOG(LogTip, Display, TEXT("%s"), *Story);
	}
	return bThere;
}

bool TipAssets::Slow() { return !Ready() && FPlatformTime::Seconds() - Asked > 2.5; }

float TipAssets::Share()
{
	if (Ready()) return 1.f;
	const float Files = Coming ? Coming->GetProgress() : 1.f;
	const float Shaders = Waiting ? 1.f - (float)PipelineStateCache::NumActivePrecacheRequests() / Waiting : 0.f;
	return FMath::Clamp(Files * 0.4f + Shaders * 0.6f, 0.02f, 0.98f);
}

double TipAssets::Spent = 0.0;
FString TipAssets::Latest;
FString TipAssets::Story;

UStaticMesh* TipAssets::Mesh(const FString& Name) { return Find<UStaticMesh>(TEXT("Meshes"), Name); }
USkeletalMesh* TipAssets::Skin(const FString& Name) { return Find<USkeletalMesh>(TEXT("Meshes"), Name); }
UMaterialInterface* TipAssets::Mat(const FString& Name) { return Find<UMaterialInterface>(TEXT("Mat"), Name); }
UTexture2D* TipAssets::Tex(const FString& Name) { return Find<UTexture2D>(TEXT("Tex"), Name); }
UTexture2D* TipAssets::Icon(const FString& Name, bool bMaybe) { return Find<UTexture2D>(TEXT("Icons"), Name, bMaybe); }
USoundWave* TipAssets::Sound(const FString& Name) { return Find<USoundWave>(TEXT("Audio"), Name); }
UMaterialParameterCollection* TipAssets::Globals() { return Find<UMaterialParameterCollection>(TEXT("Mat"), TEXT("MPC_Tip")); }
FString TipAssets::File(const FString& Relative) { return FPaths::ProjectContentDir() / Relative; }
void TipAssets::Forget()
{
	Coming.Reset();
	Known().Reset();
}
