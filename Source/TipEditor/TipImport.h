// Turns the files in Art/ into Unreal assets.  UnrealEditor-Cmd <project> -run=TipImport [-only=mat,mesh,tex,snd,map] [-name=part] [-force]
#pragma once

#include "Commandlets/Commandlet.h"
#include "TipImport.generated.h"

UCLASS()
class UTipImportCommandlet : public UCommandlet
{
	GENERATED_BODY()
public:
	virtual int32 Main(const FString& Params) override;
};

namespace TipImport
{
	bool Save(UPackage* Pkg, UObject* Asset);
	FString ArtDir();
	bool Wanted(const FString& Name, const FString& Which);
	/** Compiles every Art/shaders/M_*.hlsl. Returns how many, negative if one failed. */
	int32 MakeMaterials(bool bForce, const FString& Only);
}
