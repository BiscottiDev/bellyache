// Finds the game's assets by their short names and remembers them.
#pragma once

#include "CoreMinimal.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMaterialParameterCollection;
class USkeletalMesh;
class USoundWave;
class UStaticMesh;
class UTexture2D;

namespace TipAssets
{
	UStaticMesh* Mesh(const FString& Name);
	USkeletalMesh* Skin(const FString& Name);
	UMaterialInterface* Mat(const FString& Name);
	UTexture2D* Tex(const FString& Name);
	/** bMaybe: it is fine if there is none */
	UTexture2D* Icon(const FString& Name, bool bMaybe = false);
	USoundWave* Sound(const FString& Name);
	UMaterialParameterCollection* Globals();
	/**
	 * Fetches everything there is in the background, and has the driver get its shaders ready meanwhile, so that nothing
	 * stops for a moment when it is shown for the first time. Once per start of the program.
	 */
	void Preload();
	/** All there, shaders included (or it has taken so long that waiting is worse). Also true if nobody asked for it */
	bool Ready();
	/** It takes so long that it needs an explanation: the first start on a slow computer */
	bool Slow();
	/** 0..1, for the loading picture */
	float Share();
	/** A file that ships as it is, such as Data/clips.txt; they are in Content */
	FString File(const FString& Relative);
	/** For the tests: how long loading has taken so far, in milliseconds, and what came last */
	extern TIP_API double Spent;
	extern TIP_API FString Latest;
	/** How the loading went, once it is over */
	extern TIP_API FString Story;
	/** Lets go of everything, before the program ends */
	void Forget();
}
