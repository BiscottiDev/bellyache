#include "TipImport.h"

#include "AssetCompilingManager.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Animation/Skeleton.h"
#include "BoneWeights.h"
#include "Engine/FontFace.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/VolumeTexture.h"
#include "Engine/World.h"
#include "Factories/SoundFactory.h"
#include "Factories/TextureFactory.h"
#include "Factories/WorldFactory.h"
#include "HAL/FileManager.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "ReferenceSkeleton.h"
#include "Rendering/SkeletalMeshModel.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "SkeletalMeshAttributes.h"
#include "Sound/SoundWave.h"
#include "StaticMeshAttributes.h"
#include "StaticToSkeletalMeshConverter.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogTipImport, Display, All);

namespace
{
	bool bForce = false;
	FString OnlyName;
	int32 NumDone = 0, NumSkipped = 0, NumFailed = 0;

	bool Wanted(const FString& Name) { return TipImport::Wanted(Name, OnlyName); }

	bool UpToDate(const FString& Source, const FString& PackageName)
	{
		if (bForce) return false;
		const FString Asset = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
		IFileManager& Files = IFileManager::Get();
		return Files.FileExists(*Asset) && Files.GetTimeStamp(*Asset) > Files.GetTimeStamp(*Source);
	}

	UPackage* OpenPackage(const FString& PackageName)
	{
		UPackage* Pkg = CreatePackage(*PackageName);
		Pkg->FullyLoad();
		return Pkg;
	}

	template <typename T> T* Fresh(UPackage* Pkg, const FString& Name)
	{
		// throw the old object away so nothing of it survives
		if (UObject* Old = StaticFindObject(UObject::StaticClass(), Pkg, *Name))
		{
			Old->ClearFlags(RF_Public | RF_Standalone);
			Old->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
		}
		return NewObject<T>(Pkg, *Name, RF_Public | RF_Standalone);
	}

	UMaterialInterface* MaterialFor(const FString& Section)
	{
		// section "plumage" uses M_Plumage
		const FString Name = Section == TEXT("main") ? FString(TEXT("M_Prop")) : TEXT("M_") + Section.Left(1).ToUpper() + Section.Mid(1);
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Tip/Mat/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet)) return M;
		UE_LOG(LogTipImport, Warning, TEXT("no material %s, using M_Prop"), *Name);
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Tip/Mat/M_Prop.M_Prop"), nullptr, LOAD_NoWarn | LOAD_Quiet)) return M;
		return UMaterial::GetDefaultMaterial(MD_Surface);
	}

#pragma pack(push, 1)
	struct FHead { char Magic[4]; uint32 Version, Verts, Tris, Bones, Sections; };
	struct FBone { char Name[32]; int32 Parent; float P[3]; };
	struct FSec { char Name[32]; uint32 First, Count; };
	struct FVert { float P[3], N[3]; uint8 C[4]; float UV[3][2]; uint8 Bi[4], Bw[4]; };
#pragma pack(pop)
	static_assert(sizeof(FVert) == 60, "vertex layout");

	FString Text(const char (&S)[32]) { char T[33] = {}; FMemory::Memcpy(T, S, 32); return FString(UTF8_TO_TCHAR(T)); }

	void ImportMesh(const FString& File)
	{
		const FString Name = FPaths::GetBaseFilename(File);
		const FString Path = TipImport::ArtDir() / TEXT("meshes") / File;
		const FString PackageName = TEXT("/Game/Tip/Meshes/") + Name;
		if (UpToDate(Path, PackageName)) { ++NumSkipped; return; }
		TArray<uint8> Data;
		if (!FFileHelper::LoadFileToArray(Data, *Path) || Data.Num() < (int32)sizeof(FHead)) { ++NumFailed; return; }
		const FHead& H = *reinterpret_cast<const FHead*>(Data.GetData());
		const int64 Need = sizeof(FHead) + (int64)H.Bones * sizeof(FBone) + (int64)H.Sections * sizeof(FSec) + (int64)H.Verts * sizeof(FVert) + (int64)H.Tris * 12;
		if (FMemory::Memcmp(H.Magic, "TIPM", 4) != 0 || Data.Num() != Need) { UE_LOG(LogTipImport, Error, TEXT("Bad mesh file %s"), *Path); ++NumFailed; return; }
		const FBone* Bones = reinterpret_cast<const FBone*>(Data.GetData() + sizeof(FHead));
		const FSec* Secs = reinterpret_cast<const FSec*>(Bones + H.Bones);
		const FVert* Verts = reinterpret_cast<const FVert*>(Secs + H.Sections);
		const uint32* Index = reinterpret_cast<const uint32*>(Verts + H.Verts);
		const bool bSkin = H.Bones > 0;

		FMeshDescription MD;
		FSkeletalMeshAttributes Attr(MD);
		if (bSkin) Attr.Register(); else static_cast<FStaticMeshAttributes&>(Attr).FStaticMeshAttributes::Register();
		auto Positions = Attr.GetVertexPositions();
		auto Normals = Attr.GetVertexInstanceNormals();
		auto Tangents = Attr.GetVertexInstanceTangents();
		auto Signs = Attr.GetVertexInstanceBinormalSigns();
		auto Colours = Attr.GetVertexInstanceColors();
		auto UVs = Attr.GetVertexInstanceUVs();
		UVs.SetNumChannels(3);
		MD.ReserveNewVertices(H.Verts);
		MD.ReserveNewVertexInstances(H.Verts);
		MD.ReserveNewTriangles(H.Tris);

		if (bSkin)
			for (uint32 b = 0; b < H.Bones; ++b)
			{
				const FBoneID Id = Attr.CreateBone();
				const FVector3f At(Bones[b].P[0], Bones[b].P[1], Bones[b].P[2]);
				const FVector3f Of = Bones[b].Parent >= 0 ? FVector3f(Bones[Bones[b].Parent].P[0], Bones[Bones[b].Parent].P[1], Bones[Bones[b].Parent].P[2]) : FVector3f::ZeroVector;
				Attr.GetBoneNames().Set(Id, FName(*Text(Bones[b].Name)));
				Attr.GetBoneParentIndices().Set(Id, Bones[b].Parent);
				Attr.GetBonePoses().Set(Id, FTransform(FVector(At - Of)));
			}

		for (uint32 i = 0; i < H.Verts; ++i)
		{
			const FVert& V = Verts[i];
			const FVertexID Vx = MD.CreateVertex();
			Positions[Vx] = FVector3f(V.P[0], V.P[1], V.P[2]);
			const FVertexInstanceID I = MD.CreateVertexInstance(Vx);
			const FVector3f N = FVector3f(V.N[0], V.N[1], V.N[2]).GetSafeNormal(UE_SMALL_NUMBER, FVector3f(0, 0, 1));
			Normals[I] = N;
			Tangents[I] = (FMath::Abs(N.Z) < 0.9f ? FVector3f(0, 0, 1) : FVector3f(1, 0, 0)).Cross(N).GetSafeNormal();
			Signs[I] = 1.f;
			// the static builder converts to sRGB, so hand it linear values and the original bytes come out again; the skinned one does not
			FLinearColor C = bSkin ? FLinearColor(V.C[0] / 255.f, V.C[1] / 255.f, V.C[2] / 255.f) : FLinearColor::FromSRGBColor(FColor(V.C[0], V.C[1], V.C[2]));
			C.A = V.C[3] / 255.f;
			Colours[I] = FVector4f(C);
			for (int32 k = 0; k < 3; ++k) UVs.Set(I, k, FVector2f(V.UV[k][0], V.UV[k][1]));
			if (bSkin)
			{
				TArray<UE::AnimationCore::FBoneWeight, TInlineAllocator<4>> W;
				for (int32 k = 0; k < 4; ++k) if (V.Bw[k]) W.Add(UE::AnimationCore::FBoneWeight(V.Bi[k], V.Bw[k] / 255.f));
				Attr.GetVertexSkinWeights().Set(Vx, UE::AnimationCore::FBoneWeights::Create(W));
			}
		}
		TArray<FName> Slots;
		for (uint32 s = 0; s < H.Sections; ++s)
		{
			const FPolygonGroupID G = MD.CreatePolygonGroup();
			Slots.Add(FName(*Text(Secs[s].Name)));
			Attr.GetPolygonGroupMaterialSlotNames()[G] = Slots.Last();
			for (uint32 t = Secs[s].First; t < Secs[s].First + Secs[s].Count; ++t)
			{
				const uint32* T = Index + t * 3;
				if (T[0] == T[1] || T[1] == T[2] || T[0] == T[2]) continue;
				MD.CreateTriangle(G, { FVertexInstanceID(T[0]), FVertexInstanceID(T[1]), FVertexInstanceID(T[2]) });
			}
		}

		UPackage* Pkg = OpenPackage(PackageName);
		if (!bSkin)
		{
			UStaticMesh* Mesh = Fresh<UStaticMesh>(Pkg, Name);
			Mesh->SetLightingGuid();
			for (const FName& S : Slots) Mesh->GetStaticMaterials().Add(FStaticMaterial(MaterialFor(S.ToString()), S, S));
			FStaticMeshSourceModel& Src = Mesh->AddSourceModel();
			Src.BuildSettings.bRecomputeNormals = false;
			Src.BuildSettings.bRecomputeTangents = false;
			Src.BuildSettings.bGenerateLightmapUVs = false;
			Src.BuildSettings.bRemoveDegenerates = true;
			Src.BuildSettings.bUseFullPrecisionUVs = true;
			Src.BuildSettings.DistanceFieldResolutionScale = 0.f;
			Mesh->CreateMeshDescription(0, MoveTemp(MD));
			Mesh->CommitMeshDescription(0);
			Mesh->bGenerateMeshDistanceField = false;
			Mesh->bHasNavigationData = false;
			Mesh->Build(true);
			Mesh->PostEditChange();
			if (TipImport::Save(Pkg, Mesh)) ++NumDone; else ++NumFailed;
			UE_LOG(LogTipImport, Display, TEXT("mesh %s: %u triangles, %d vertices, %.0f cm"), *Name, H.Tris, Mesh->GetNumVertices(0), Mesh->GetBounds().SphereRadius);
			return;
		}

		USkeletalMesh* Mesh = Fresh<USkeletalMesh>(Pkg, Name);
		FReferenceSkeleton Ref;
		{
			FReferenceSkeletonModifier Mod(Ref, nullptr);
			for (uint32 b = 0; b < H.Bones; ++b)
			{
				const FVector At(Bones[b].P[0], Bones[b].P[1], Bones[b].P[2]);
				const FVector Of = Bones[b].Parent >= 0 ? FVector(Bones[Bones[b].Parent].P[0], Bones[Bones[b].Parent].P[1], Bones[Bones[b].Parent].P[2]) : FVector::ZeroVector;
				const FString BoneName = Text(Bones[b].Name);
				Mod.Add(FMeshBoneInfo(FName(*BoneName), BoneName, Bones[b].Parent), FTransform(At - Of));
			}
		}
		TArray<FSkeletalMaterial> Mats;
		for (const FName& S : Slots) Mats.Add(FSkeletalMaterial(MaterialFor(S.ToString()), S, S));
		FStaticToSkeletalMeshConverter::FInitializationParams Params;
		Params.Materials = Mats;
		Params.bRecomputeNormals = false;
		Params.bRecomputeTangents = false;
		const FMeshDescription* List[] = { &MD };
		if (!FStaticToSkeletalMeshConverter::InitializeSkeletalMeshFromMeshDescriptions(Mesh, List, Ref, Params)) { UE_LOG(LogTipImport, Error, TEXT("Could not build %s"), *Name); ++NumFailed; return; }
		// the skeleton lives in its own file
		const FString SkelName = Name + TEXT("_Skeleton");
		UPackage* SkelPkg = OpenPackage(PackageName + TEXT("_Skeleton"));
		USkeleton* Skel = Fresh<USkeleton>(SkelPkg, SkelName);
		Skel->MergeAllBonesToBoneTree(Mesh);
		Skel->SetPreviewMesh(Mesh);
		Mesh->SetSkeleton(Skel);
		// poses reach far out of the rest shape: a generous box so that nothing gets culled
		Mesh->SetPositiveBoundsExtension(FVector(40.f));
		Mesh->SetNegativeBoundsExtension(FVector(40.f));
		Mesh->CalculateExtendedBounds();
		Mesh->PostEditChange();
		FAssetCompilingManager::Get().FinishAllCompilation();
		const bool bOk = TipImport::Save(SkelPkg, Skel) && TipImport::Save(Pkg, Mesh);
		if (bOk) ++NumDone; else ++NumFailed;
		UE_LOG(LogTipImport, Display, TEXT("skinned mesh %s: %u triangles, %u bones, %d sections"), *Name, H.Tris, H.Bones, Slots.Num());
	}

	void ImportMeshes()
	{
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(TipImport::ArtDir() / TEXT("meshes/*.tipm")), true, false);
		for (const FString& File : Files) if (Wanted(FPaths::GetBaseFilename(File))) ImportMesh(File);
	}

	/** Endings say what a picture is: _n normals, _m plain numbers, _g one exact number, _s smooth interface picture without mips, anything else colour */
	void ImportTextures(const TCHAR* Folder, const TCHAR* Target, bool bUI)
	{
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(TipImport::ArtDir() / Folder / TEXT("*.png")), true, false);
		for (const FString& File : Files)
		{
			const FString Name = FPaths::GetBaseFilename(File);
			if (!Wanted(Name)) continue;
			const FString Path = TipImport::ArtDir() / Folder / File;
			const FString PackageName = FString(Target) + Name;
			if (UpToDate(Path, PackageName)) { ++NumSkipped; continue; }
			TArray<uint8> Data;
			if (!FFileHelper::LoadFileToArray(Data, *Path)) { ++NumFailed; continue; }
			UPackage* Pkg = OpenPackage(PackageName);
			UTextureFactory* Factory = NewObject<UTextureFactory>();
			Factory->AddToRoot();
			UTextureFactory::SuppressImportOverwriteDialog();
			const uint8* Ptr = Data.GetData();
			UTexture2D* Tex = Cast<UTexture2D>(Factory->FactoryCreateBinary(UTexture2D::StaticClass(), Pkg, *Name, RF_Public | RF_Standalone, nullptr, TEXT("png"), Ptr, Ptr + Data.Num(), GWarn));
			Factory->RemoveFromRoot();
			if (!Tex) { UE_LOG(LogTipImport, Error, TEXT("Could not import %s"), *Path); ++NumFailed; continue; }
			const bool bNormal = Name.EndsWith(TEXT("_n")), bMask = Name.EndsWith(TEXT("_m")), bGrey = Name.EndsWith(TEXT("_g"));
			Tex->SRGB = !bNormal && !bMask && !bGrey;
			Tex->bFlipGreenChannel = false;
			Tex->NeverStream = true;
			Tex->CompressionSettings = bNormal ? TC_Normalmap : bGrey ? TC_Grayscale : TC_BC7;
			Tex->LODGroup = bUI ? TEXTUREGROUP_UI : bNormal ? TEXTUREGROUP_WorldNormalMap : TEXTUREGROUP_World;
			Tex->MipGenSettings = bGrey || Name.EndsWith(TEXT("_s")) ? TMGS_NoMipmaps : TMGS_SimpleAverage;
			Tex->AddressX = Tex->AddressY = bUI ? TA_Clamp : TA_Wrap;
			Tex->PostEditChange();
			if (TipImport::Save(Pkg, Tex)) ++NumDone; else ++NumFailed;
			UE_LOG(LogTipImport, Display, TEXT("texture %s"), *Name);
		}
	}

	/** Raw blocks of numbers, written by Art/python/noise.py */
	void ImportVolumes()
	{
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(TipImport::ArtDir() / TEXT("textures/*.vol")), true, false);
		for (const FString& File : Files)
		{
			const FString Name = FPaths::GetBaseFilename(File);
			if (!Wanted(Name)) continue;
			const FString Path = TipImport::ArtDir() / TEXT("textures") / File;
			const FString PackageName = TEXT("/Game/Tip/Tex/") + Name;
			if (UpToDate(Path, PackageName)) { ++NumSkipped; continue; }
			TArray<uint8> Data;
			if (!FFileHelper::LoadFileToArray(Data, *Path) || Data.Num() < 16 || FMemory::Memcmp(Data.GetData(), "TIPV", 4) != 0) { ++NumFailed; continue; }
			const uint32* Size = reinterpret_cast<const uint32*>(Data.GetData() + 4);
			if ((int64)Data.Num() != 16 + (int64)Size[0] * Size[1] * Size[2] * 4) { UE_LOG(LogTipImport, Error, TEXT("Bad volume %s"), *Path); ++NumFailed; continue; }
			for (int32 i = 16; i < Data.Num(); i += 4) Swap(Data[i], Data[i + 2]);      // Unreal wants blue first
			UPackage* Pkg = OpenPackage(PackageName);
			UVolumeTexture* Tex = Fresh<UVolumeTexture>(Pkg, Name);
			Tex->Source.Init(Size[0], Size[1], Size[2], 1, TSF_BGRA8, Data.GetData() + 16);
			Tex->SRGB = false;
			Tex->CompressionSettings = TC_VectorDisplacementmap;
			Tex->MipGenSettings = TMGS_SimpleAverage;
			Tex->LODGroup = TEXTUREGROUP_World;
			Tex->NeverStream = true;
			Tex->PostEditChange();
			if (TipImport::Save(Pkg, Tex)) ++NumDone; else ++NumFailed;
			UE_LOG(LogTipImport, Display, TEXT("volume %s"), *Name);
		}
	}

	void ImportSounds()
	{
		// what loops and what is long is written in sounds.json
		TSet<FString> Loops, Long;
		FString Json;
		TSharedPtr<FJsonObject> Root;
		if (FFileHelper::LoadFileToString(Json, *(TipImport::ArtDir() / TEXT("audio/sounds.json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) && Root)
			for (const auto& K : Root->Values)
			{
				const TSharedPtr<FJsonObject>* O = nullptr;
				const TArray<TSharedPtr<FJsonValue>>* F = nullptr;
				if (!K.Value->TryGetObject(O) || !(*O)->TryGetArrayField(TEXT("files"), F)) continue;
				bool bLoop = false;
				FString Bus;
				(*O)->TryGetBoolField(TEXT("loop"), bLoop);
				(*O)->TryGetStringField(TEXT("bus"), Bus);
				for (const TSharedPtr<FJsonValue>& V : *F)
				{
					const FString N = FPaths::GetBaseFilename(V->AsString());
					if (bLoop) Loops.Add(N);
					if (Bus == TEXT("ambient") || Bus == TEXT("swell")) Long.Add(N);
				}
			}
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(TipImport::ArtDir() / TEXT("audio/wav/*.wav")), true, false);
		for (const FString& File : Files)
		{
			const FString Name = FPaths::GetBaseFilename(File);
			if (!Wanted(Name)) continue;
			const FString Path = TipImport::ArtDir() / TEXT("audio/wav") / File;
			const FString PackageName = TEXT("/Game/Tip/Audio/") + Name;
			if (UpToDate(Path, PackageName)) { ++NumSkipped; continue; }
			TArray<uint8> Data;
			if (!FFileHelper::LoadFileToArray(Data, *Path)) { ++NumFailed; continue; }
			UPackage* Pkg = OpenPackage(PackageName);
			USoundFactory* Factory = NewObject<USoundFactory>();
			Factory->AddToRoot();
			Factory->SuppressImportDialogs();
			Factory->bAutoCreateCue = false;
			const uint8* Ptr = Data.GetData();
			USoundWave* Wave = Cast<USoundWave>(Factory->FactoryCreateBinary(USoundWave::StaticClass(), Pkg, *Name, RF_Public | RF_Standalone, nullptr, TEXT("wav"), Ptr, Ptr + Data.Num(), GWarn));
			Factory->RemoveFromRoot();
			if (!Wave) { UE_LOG(LogTipImport, Error, TEXT("Could not import %s"), *Path); ++NumFailed; continue; }
			Wave->bLooping = Loops.Contains(Name);
			Wave->SetSoundAssetCompressionType(Long.Contains(Name) ? ESoundAssetCompressionType::BinkAudio : ESoundAssetCompressionType::ADPCM);
			Wave->LoadingBehavior = Long.Contains(Name) ? ESoundWaveLoadingBehavior::LoadOnDemand : ESoundWaveLoadingBehavior::ForceInline;
			Wave->PostEditChange();
			if (TipImport::Save(Pkg, Wave)) ++NumDone; else ++NumFailed;
		}
	}

	/** The other way round: every sound of the game as a file in Saved/wav, to be measured */
	void ExportSounds()
	{
		const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("wav"));
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Tip/Audio")) / TEXT("*.uasset")), true, false);
		for (const FString& File : Files)
		{
			const FString Name = FPaths::GetBaseFilename(File);
			if (!Wanted(Name)) continue;
			const USoundWave* Wave = LoadObject<USoundWave>(nullptr, *(TEXT("/Game/Tip/Audio/") + Name + TEXT(".") + Name));
			TArray<uint8> Pcm;
			uint32 Hz = 0;
			uint16 Channels = 0;
			if (!Wave || !Wave->GetImportedSoundWaveData(Pcm, Hz, Channels)) { ++NumFailed; continue; }
			TArray<uint8> W;
			const uint32 Size = Pcm.Num();
			const auto Text4 = [&W](const char* T) { W.Append((const uint8*)T, 4); };
			const auto Num4 = [&W](uint32 V) { W.Append((const uint8*)&V, 4); };
			const auto Num2 = [&W](uint16 V) { W.Append((const uint8*)&V, 2); };
			Text4("RIFF"); Num4(36 + Size); Text4("WAVE"); Text4("fmt "); Num4(16); Num2(1); Num2(Channels); Num4(Hz); Num4(Hz * Channels * 2); Num2(Channels * 2); Num2(16); Text4("data"); Num4(Size);
			W.Append(Pcm);
			if (FFileHelper::SaveArrayToFile(W, *(Dir / Name + TEXT(".wav")))) ++NumDone; else ++NumFailed;
		}
	}

	/** Typefaces as distance fields: they stay sharp while they grow, turn and glow */
	void ImportFonts()
	{
		TArray<FString> Files;
		const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Fonts"));
		IFileManager::Get().FindFiles(Files, *(Dir / TEXT("*.ttf")), true, false);
		for (const FString& File : Files)
		{
			const FString Name = FPaths::GetBaseFilename(File).Replace(TEXT("-"), TEXT("_"));
			if (!Wanted(Name)) continue;
			const FString Path = Dir / File, PackageName = TEXT("/Game/Tip/Fonts/") + Name;
			if (UpToDate(Path, PackageName)) { ++NumSkipped; continue; }
			TArray<uint8> Data;
			if (!FFileHelper::LoadFileToArray(Data, *Path)) { ++NumFailed; continue; }
			UPackage* Pkg = OpenPackage(PackageName);
			UFontFace* Face = Fresh<UFontFace>(Pkg, Name);
			Face->LoadingPolicy = EFontLoadingPolicy::Inline;
			Face->Hinting = EFontHinting::None;
			Face->bEnableDistanceFieldRendering = true;
			Face->MinMultiDistanceFieldPpem = Face->MidMultiDistanceFieldPpem = Face->MaxMultiDistanceFieldPpem = 48;
			Face->SourceFilename = File;                        // only the name: the folder is nobody's business
			Face->FontFaceData->SetData(MoveTemp(Data));
			Face->CacheSubFaces();
			Face->PostEditChange();
			if (TipImport::Save(Pkg, Face)) ++NumDone; else ++NumFailed;
			UE_LOG(LogTipImport, Display, TEXT("font %s"), *Name);
		}
	}

	void MakeMap()
	{
		const FString PackageName = TEXT("/Game/Tip/Maps/Sea");
		const FString File = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetMapPackageExtension());
		if (!bForce && IFileManager::Get().FileExists(*File)) { ++NumSkipped; return; }
		UPackage* Pkg = CreatePackage(*PackageName);
		Pkg->ThisContainsMap();
		UWorldFactory* Factory = NewObject<UWorldFactory>();
		Factory->WorldType = EWorldType::Inactive;
		Factory->bInformEngineOfWorld = false;
		Factory->bCreateWorldPartition = false;
		UWorld* World = CastChecked<UWorld>(Factory->FactoryCreateNew(UWorld::StaticClass(), Pkg, TEXT("Sea"), RF_Public | RF_Standalone, nullptr, GWarn));
		FAssetRegistryModule::AssetCreated(World);
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		if (UPackage::SavePackage(Pkg, World, *File, Args)) ++NumDone; else ++NumFailed;
		World->DestroyWorld(false);
	}
}

/** Which: parts of names, with + between them; empty: everything */
bool TipImport::Wanted(const FString& Name, const FString& Which)
{
	TArray<FString> W;
	Which.ParseIntoArray(W, TEXT("+"));
	return !W.Num() || W.ContainsByPredicate([&](const FString& Q) { return Name.Contains(Q); });
}

FString TipImport::ArtDir() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Art")); }

bool TipImport::Save(UPackage* Pkg, UObject* Asset)
{
	FAssetRegistryModule::AssetCreated(Asset);
	Pkg->MarkPackageDirty();
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	const FString File = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
	const bool bOk = UPackage::SavePackage(Pkg, Asset, *File, Args);
	if (!bOk) UE_LOG(LogTipImport, Error, TEXT("Could not save %s"), *File);
	return bOk;
}

int32 UTipImportCommandlet::Main(const FString& Params)
{
	FString Only;
	FParse::Value(*Params, TEXT("only="), Only, false);
	FParse::Value(*Params, TEXT("name="), OnlyName, false);
	bForce = FParse::Param(*Params, TEXT("force"));
	auto Want = [&Only](const TCHAR* What) { return Only.IsEmpty() || Only.Contains(What); };

	if (Want(TEXT("tex"))) { ImportVolumes(); ImportTextures(TEXT("textures"), TEXT("/Game/Tip/Tex/"), false); ImportTextures(TEXT("icons"), TEXT("/Game/Tip/Icons/"), true); }
	if (Want(TEXT("mat"))) { const int32 N = TipImport::MakeMaterials(bForce, OnlyName); if (N < 0) NumFailed -= N; else NumDone += N; }
	if (Want(TEXT("font"))) ImportFonts();
	if (Want(TEXT("mesh"))) ImportMeshes();
	if (Want(TEXT("snd"))) ImportSounds();
	if (Want(TEXT("map"))) MakeMap();
	if (Only.Contains(TEXT("listen"))) ExportSounds();
	FAssetCompilingManager::Get().FinishAllCompilation();
	UE_LOG(LogTipImport, Display, TEXT("IMPORT done: %d new, %d unchanged, %d failed"), NumDone, NumSkipped, NumFailed);
	return NumFailed ? 1 : 0;
}
