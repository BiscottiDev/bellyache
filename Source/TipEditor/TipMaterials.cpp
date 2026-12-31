// Materials are written as HLSL files with a small header. This turns such a file into a material with one or two custom nodes.
//
//   //! model Cloth                       DefaultLit Unlit Subsurface Cloth ClearCoat Water TwoSidedFoliage
//   //! blend Masked                      Opaque Masked Translucent Additive Modulate Premultiplied
//   //! domain UI                         Surface UI PostProcess; "PostProcess after" works on the finished picture
//   //! flags twosided sky skeletal instanced worldnormal nodepth volumetriclighting
//   //! in WP World                       see Node() for the names
//   //! in A UV 1 | in C Inst 3 float4    second texture coordinates, instance data from slot 3
//   //! param Tint vector 0.1,0.2,0.3,1 [prim 0]
//   //! param Wet scalar 0.5 [prim 4]
//   //! param Noise texture /Game/Tip/Tex/T_noise [mask|colour|normal|volume]
//   //! global SunDir                     from Art/shaders/globals.txt
//   //! out Base float3 BaseColor         a variable the code fills in and the input of the material it goes to
//   //! vertex                            everything below runs per vertex and returns the world position offset
//
// #include "x.hlsl" pastes another file of the same folder.
#include "TipImport.h"

#include "Engine/Texture2D.h"
#include "Engine/VolumeTexture.h"
#include "HAL/FileManager.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionLocalPosition.h"
#include "Materials/MaterialExpressionObjectPositionWS.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionPerInstanceRandom.h"
#include "Materials/MaterialExpressionPixelDepth.h"
#include "Materials/MaterialExpressionPixelNormalWS.h"
#include "Materials/MaterialExpressionPreSkinnedPosition.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSceneColor.h"
#include "Materials/MaterialExpressionSceneDepth.h"
#include "Materials/MaterialExpressionSceneTexture.h"
#include "Materials/MaterialExpressionScreenPosition.h"
#include "Materials/MaterialExpressionSingleLayerWaterMaterialOutput.h"
#include "Materials/MaterialExpressionSkyAtmosphereViewLuminance.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionTwoSidedSign.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogTipMat, Display, All);

namespace
{
	UMaterialParameterCollection* Globals = nullptr;

	FLinearColor ReadColour(const FString& Text)
	{
		TArray<FString> P;
		Text.ParseIntoArray(P, TEXT(","));
		auto At = [&P](int32 i, float Else) { return P.IsValidIndex(i) ? FCString::Atof(*P[i]) : Else; };
		return FLinearColor(At(0, 0.f), At(1, 0.f), At(2, 0.f), At(3, 1.f));
	}

	bool ReadShader(const FString& File, FString& Out, int32 Depth = 0)
	{
		FString Text;
		if (Depth > 6 || !FFileHelper::LoadFileToString(Text, *File)) { UE_LOG(LogTipMat, Error, TEXT("Cannot read %s"), *File); return false; }
		TArray<FString> Lines;
		Text.ParseIntoArrayLines(Lines, false);
		for (const FString& L : Lines)
		{
			if (L.StartsWith(TEXT("#include \"")))
			{
				if (!ReadShader(FPaths::GetPath(File) / L.Mid(10).LeftChop(1).Replace(TEXT("\""), TEXT("")), Out, Depth + 1)) return false;
			}
			else Out += L + TEXT("\n");
		}
		return true;
	}

	struct FBuilder
	{
		UPackage* Pkg = nullptr;
		UMaterial* Mat = nullptr;
		int32 Row = 0;

		template <typename T> T* Make(int32 X = -900) { return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Mat, T::StaticClass(), X, 90 * Row++)); }

		void Link(UMaterialExpressionCustom* To, const FString& Name, UMaterialExpression* From, int32 Output = 0)
		{
			FCustomInput& I = To->Inputs.AddDefaulted_GetRef();
			I.InputName = FName(*Name);
			I.Input.Connect(Output, From);
		}

		/** The things a shader can ask for by name */
		bool Node(UMaterialExpressionCustom* To, const TArray<FString>& W)
		{
			const FString& Name = W[1];
			const FString& Kind = W[2];
			const int32 N = W.IsValidIndex(3) ? FCString::Atoi(*W[3]) : 0;
			if (Kind == TEXT("World")) Link(To, Name, Make<UMaterialExpressionWorldPosition>());
			else if (Kind == TEXT("WorldNoOffset")) { auto* E = Make<UMaterialExpressionWorldPosition>(); E->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets; Link(To, Name, E); }
			else if (Kind == TEXT("Camera")) Link(To, Name, Make<UMaterialExpressionCameraPositionWS>());
			else if (Kind == TEXT("View")) Link(To, Name, Make<UMaterialExpressionCameraVectorWS>());
			else if (Kind == TEXT("VertexNormal")) Link(To, Name, Make<UMaterialExpressionVertexNormalWS>());
			else if (Kind == TEXT("PixelNormal")) Link(To, Name, Make<UMaterialExpressionPixelNormalWS>());
			else if (Kind == TEXT("UV")) { auto* E = Make<UMaterialExpressionTextureCoordinate>(); E->CoordinateIndex = N; Link(To, Name, E); }
			else if (Kind == TEXT("Colour")) Link(To, Name, Make<UMaterialExpressionVertexColor>(), 0);
			else if (Kind == TEXT("ColourAlpha")) Link(To, Name, Make<UMaterialExpressionVertexColor>(), 4);
			else if (Kind == TEXT("Time")) Link(To, Name, Make<UMaterialExpressionTime>());
			else if (Kind == TEXT("SceneDepth")) Link(To, Name, Make<UMaterialExpressionSceneDepth>());
			else if (Kind == TEXT("PixelDepth")) Link(To, Name, Make<UMaterialExpressionPixelDepth>());
			else if (Kind == TEXT("SceneColour")) Link(To, Name, Make<UMaterialExpressionSceneColor>());
			else if (Kind == TEXT("Screen")) Link(To, Name, Make<UMaterialExpressionScreenPosition>(), 0);
			else if (Kind == TEXT("Side")) Link(To, Name, Make<UMaterialExpressionTwoSidedSign>());
			else if (Kind == TEXT("Object")) Link(To, Name, Make<UMaterialExpressionObjectPositionWS>());
			else if (Kind == TEXT("Local")) Link(To, Name, Make<UMaterialExpressionLocalPosition>());
			else if (Kind == TEXT("Rest")) Link(To, Name, Make<UMaterialExpressionPreSkinnedPosition>());
			else if (Kind == TEXT("InstRandom")) Link(To, Name, Make<UMaterialExpressionPerInstanceRandom>());
			else if (Kind == TEXT("Inst")) { auto* E = Make<UMaterialExpressionPerInstanceCustomData>(); E->DataIndex = N; Link(To, Name, E); }
			else if (Kind == TEXT("Inst3")) { auto* E = Make<UMaterialExpressionPerInstanceCustomData3Vector>(); E->DataIndex = N; Link(To, Name, E); }
			else if (Kind == TEXT("SkyLuminance")) Link(To, Name, Make<UMaterialExpressionSkyAtmosphereViewLuminance>());
			else if (Kind == TEXT("PostColour")) { auto* E = Make<UMaterialExpressionSceneTexture>(); E->SceneTextureId = PPI_PostProcessInput0; Link(To, Name, E, 0); }
			else if (Kind == TEXT("PostNormal")) { auto* E = Make<UMaterialExpressionSceneTexture>(); E->SceneTextureId = PPI_WorldNormal; Link(To, Name, E, 0); }
			else return false;
			return true;
		}

		bool Param(UMaterialExpressionCustom* To, const TArray<FString>& W)
		{
			const FName Name(*W[1]);
			const FString& Kind = W[2];
			const FString Value = W.IsValidIndex(3) ? W[3] : FString();
			int32 Prim = -1;
			for (int32 i = 4; i < W.Num(); ++i)
			{
				if (W[i] == TEXT("[prim") && W.IsValidIndex(i + 1) && W[i + 1].EndsWith(TEXT("]"))) { Prim = FCString::Atoi(*W[i + 1]); ++i; }
				else if (Kind != TEXT("texture")) return false;
			}
			if (Kind == TEXT("vector"))
			{
				auto* E = Make<UMaterialExpressionVectorParameter>();
				E->ParameterName = Name;
				E->DefaultValue = ReadColour(Value);
				if (Prim >= 0) { E->bUseCustomPrimitiveData = true; E->PrimitiveDataIndex = (uint8)Prim; }
				Link(To, W[1], E, 5);
				return true;
			}
			if (Kind == TEXT("scalar"))
			{
				auto* E = Make<UMaterialExpressionScalarParameter>();
				E->ParameterName = Name;
				E->DefaultValue = FCString::Atof(*Value);
				if (Prim >= 0) { E->bUseCustomPrimitiveData = true; E->PrimitiveDataIndex = (uint8)Prim; }
				Link(To, W[1], E);
				return true;
			}
			if (Kind == TEXT("texture"))
			{
				const FString How = W.IsValidIndex(4) ? W[4] : FString(TEXT("colour"));
				auto* E = Make<UMaterialExpressionTextureObjectParameter>();
				E->ParameterName = Name;
				UTexture* T = LoadObject<UTexture>(nullptr, *Value);
				if (!T) T = LoadObject<UTexture>(nullptr, How == TEXT("volume") ? TEXT("/Engine/EngineResources/DefaultVolumeTexture.DefaultVolumeTexture") : TEXT("/Engine/EngineResources/Black.Black"));
				E->Texture = T;
				E->SamplerType = How == TEXT("volume") || How == TEXT("mask") ? SAMPLERTYPE_LinearColor : How == TEXT("normal") ? SAMPLERTYPE_Normal : SAMPLERTYPE_Color;
				
				Link(To, W[1], E);
				return true;
			}
			return false;
		}

		bool Build(const FString& Name, const FString& Source)
		{
			TArray<FString> Lines, Head[2];
			Source.ParseIntoArrayLines(Lines, false);
			FString Body[2];
			int32 Part = 0;
			for (const FString& L : Lines)
			{
				if (!L.StartsWith(TEXT("//!"))) { Body[Part] += L + TEXT("\n"); continue; }
				const FString H = L.Mid(3).TrimStartAndEnd();
				if (H == TEXT("vertex")) { Part = 1; continue; }
				Head[Part].Add(H);
			}

			const FString PackageName = TEXT("/Game/Tip/Mat/") + Name;
			Pkg = CreatePackage(*PackageName);
			Pkg->FullyLoad();
			// keep the object, meshes point at it: only empty it
			Mat = FindObject<UMaterial>(Pkg, *Name);
			if (Mat) UMaterialEditingLibrary::DeleteAllMaterialExpressions(Mat);
			else Mat = NewObject<UMaterial>(Pkg, *Name, RF_Public | RF_Standalone);
			Mat->MaterialDomain = MD_Surface;
			Mat->BlendMode = BLEND_Opaque;
			Mat->SetShadingModel(MSM_DefaultLit);
			Mat->TwoSided = false;
			Mat->bIsSky = false;
			Mat->bTangentSpaceNormal = true;
			Mat->bDisableDepthTest = false;
			Mat->bUseTranslucencyVertexFog = true;
			UMaterialEditorOnlyData* D = Mat->GetEditorOnlyData();

			for (int32 p = 0; p < 2; ++p)
			{
				if (p == 1 && Body[1].TrimStartAndEnd().IsEmpty()) break;
				auto* Code = Make<UMaterialExpressionCustom>(-400);
				Code->Inputs.Reset();
				Code->AdditionalOutputs.Reset();
				Code->OutputType = CMOT_Float3;
				Code->Description = Name + (p ? TEXT(" vertex") : TEXT(""));
				struct FOut { FString Var, Goal; };
				TArray<FOut> Outs;
				for (const FString& H : Head[p])
				{
					TArray<FString> W;
					H.ParseIntoArrayWS(W);
					if (!W.Num()) continue;
					bool bOk = true;
					if (W[0] == TEXT("model"))
					{
						static const TMap<FString, EMaterialShadingModel> M = { { TEXT("DefaultLit"), MSM_DefaultLit }, { TEXT("Unlit"), MSM_Unlit }, { TEXT("Subsurface"), MSM_Subsurface }, { TEXT("Cloth"), MSM_Cloth },
							{ TEXT("ClearCoat"), MSM_ClearCoat }, { TEXT("Water"), MSM_SingleLayerWater }, { TEXT("TwoSidedFoliage"), MSM_TwoSidedFoliage } };
						if (const EMaterialShadingModel* X = M.Find(W[1])) Mat->SetShadingModel(*X); else bOk = false;
					}
					else if (W[0] == TEXT("blend"))
					{
						static const TMap<FString, EBlendMode> M = { { TEXT("Opaque"), BLEND_Opaque }, { TEXT("Masked"), BLEND_Masked }, { TEXT("Translucent"), BLEND_Translucent }, { TEXT("Additive"), BLEND_Additive }, { TEXT("Modulate"), BLEND_Modulate }, { TEXT("Premultiplied"), BLEND_AlphaComposite } };
						if (const EBlendMode* X = M.Find(W[1])) Mat->BlendMode = *X; else bOk = false;
						Mat->TranslucencyPass = MTP_BeforeDOF;                             // so that the veil of water lies over it too
					}
					else if (W[0] == TEXT("domain"))
					{
						Mat->MaterialDomain = W[1] == TEXT("UI") ? MD_UI : W[1] == TEXT("PostProcess") ? MD_PostProcess : MD_Surface;
						// in the light of the scene, and before the frames are blended, so that depth and colour belong together
						if (Mat->MaterialDomain == MD_PostProcess) Mat->BlendableLocation = W.IsValidIndex(2) && W[2] == TEXT("after") ? BL_SceneColorAfterTonemapping : BL_SceneColorBeforeDOF;
					}
					else if (W[0] == TEXT("flags"))
					{
						for (int32 i = 1; i < W.Num(); ++i)
						{
							if (W[i] == TEXT("twosided")) Mat->TwoSided = true;
							else if (W[i] == TEXT("sky")) Mat->bIsSky = true;
							else if (W[i] == TEXT("skeletal")) Mat->SetUsageByFlag(MATUSAGE_SkeletalMesh, true);
							else if (W[i] == TEXT("instanced")) Mat->SetUsageByFlag(MATUSAGE_InstancedStaticMeshes, true);
							else if (W[i] == TEXT("worldnormal")) Mat->bTangentSpaceNormal = false;
							else if (W[i] == TEXT("nodepth")) Mat->bDisableDepthTest = true;
							else if (W[i] == TEXT("surfacelight")) Mat->TranslucencyLightingMode = TLM_SurfacePerPixelLighting;
							else if (W[i] == TEXT("volumelight")) Mat->TranslucencyLightingMode = TLM_VolumetricNonDirectional;
							else if (W[i] == TEXT("nofog")) Mat->bUseTranslucencyVertexFog = false;
							else bOk = false;
						}
					}
					else if (W[0] == TEXT("in")) bOk = W.Num() > 2 && Node(Code, W);
					else if (W[0] == TEXT("param")) bOk = W.Num() > 2 && Param(Code, W);
					else if (W[0] == TEXT("global"))
					{
						for (int32 i = 1; i < W.Num(); ++i)
						{
							auto* E = Make<UMaterialExpressionCollectionParameter>();
							E->Collection = Globals;
							E->ParameterName = FName(*W[i]);
							E->ParameterId = Globals->GetParameterId(E->ParameterName);
							if (!E->ParameterId.IsValid()) { UE_LOG(LogTipMat, Error, TEXT("%s: no global %s"), *Name, *W[i]); return false; }
							Link(Code, W[i], E);
						}
					}
					else if (W[0] == TEXT("out") && W.Num() > 3)
					{
						FCustomOutput& O = Code->AdditionalOutputs.AddDefaulted_GetRef();
						O.OutputName = FName(*W[1]);
						O.OutputType = W[2] == TEXT("float") ? CMOT_Float1 : W[2] == TEXT("float2") ? CMOT_Float2 : W[2] == TEXT("float4") ? CMOT_Float4 : CMOT_Float3;
						Outs.Add({ W[1], W[3] });
					}
					else bOk = false;
					if (!bOk) { UE_LOG(LogTipMat, Error, TEXT("%s: cannot make sense of '%s'"), *Name, *H); return false; }
				}
				Code->Code = Body[p] + TEXT("\n");
				Code->RebuildOutputs();
				if (p == 1) { D->WorldPositionOffset.Connect(0, Code); continue; }
				D->EmissiveColor.Connect(0, Code);
				UMaterialExpressionSingleLayerWaterMaterialOutput* Water = nullptr;
				for (int32 i = 0; i < Outs.Num(); ++i)
				{
					const FString& G = Outs[i].Goal;
					const int32 K = i + 1;
					if (G == TEXT("BaseColor")) D->BaseColor.Connect(K, Code);
					else if (G == TEXT("Metallic")) D->Metallic.Connect(K, Code);
					else if (G == TEXT("Specular")) D->Specular.Connect(K, Code);
					else if (G == TEXT("Roughness")) D->Roughness.Connect(K, Code);
					else if (G == TEXT("Normal")) D->Normal.Connect(K, Code);
					else if (G == TEXT("Opacity")) D->Opacity.Connect(K, Code);
					else if (G == TEXT("Mask")) D->OpacityMask.Connect(K, Code);
					else if (G == TEXT("Subsurface")) D->SubsurfaceColor.Connect(K, Code);
					else if (G == TEXT("Occlusion")) D->AmbientOcclusion.Connect(K, Code);
					else if (G == TEXT("Custom0")) D->ClearCoat.Connect(K, Code);
					else if (G == TEXT("Custom1")) D->ClearCoatRoughness.Connect(K, Code);
					else if (G == TEXT("Refraction")) D->Refraction.Connect(K, Code);
					else if (G == TEXT("DepthOffset")) D->PixelDepthOffset.Connect(K, Code);
					else if (G == TEXT("Scatter") || G == TEXT("Absorb") || G == TEXT("Phase") || G == TEXT("Behind"))
					{
						if (!Water) Water = Make<UMaterialExpressionSingleLayerWaterMaterialOutput>(200);
						(G == TEXT("Scatter") ? Water->ScatteringCoefficients : G == TEXT("Absorb") ? Water->AbsorptionCoefficients : G == TEXT("Phase") ? Water->PhaseG : Water->ColorScaleBehindWater).Connect(K, Code);
					}
					else { UE_LOG(LogTipMat, Error, TEXT("%s: unknown goal %s"), *Name, *G); return false; }
				}
			}
			Mat->PreEditChange(nullptr);
			Mat->PostEditChange();
			return TipImport::Save(Pkg, Mat);
		}
	};

	bool MakeGlobals()
	{
		const TCHAR* Path = TEXT("/Game/Tip/Mat/MPC_Tip");
		UPackage* Pkg = CreatePackage(Path);
		Pkg->FullyLoad();
		Globals = FindObject<UMaterialParameterCollection>(Pkg, TEXT("MPC_Tip"));
		if (!Globals) Globals = NewObject<UMaterialParameterCollection>(Pkg, TEXT("MPC_Tip"), RF_Public | RF_Standalone);
		TArray<FString> Lines;
		if (!FFileHelper::LoadFileToStringArray(Lines, *(TipImport::ArtDir() / TEXT("shaders/globals.txt")))) { UE_LOG(LogTipMat, Error, TEXT("No globals.txt")); return false; }
		bool bNew = false;
		for (const FString& L : Lines)
		{
			TArray<FString> W;
			L.ParseIntoArrayWS(W);
			if (W.Num() < 2 || W[0].StartsWith(TEXT("#"))) continue;
			const FName Name(*W[0]);
			FCollectionVectorParameter* P = Globals->VectorParameters.FindByPredicate([&](const FCollectionVectorParameter& X) { return X.ParameterName == Name; });
			if (!P) { bNew = true; P = &Globals->VectorParameters.AddDefaulted_GetRef(); P->ParameterName = Name; }
			P->DefaultValue = ReadColour(W[1]);
		}
		if (bNew) Globals->PostEditChange();
		return TipImport::Save(Pkg, Globals);
	}
}

int32 TipImport::MakeMaterials(bool bForce, const FString& Only)
{
	if (!MakeGlobals()) return -1;
	const FString Dir = ArtDir() / TEXT("shaders");
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Dir / TEXT("M_*.hlsl")), true, false);
	int32 Made = 0, Bad = 0;
	for (const FString& File : Files)
	{
		const FString Name = FPaths::GetBaseFilename(File);
		if (!Only.IsEmpty() && !Name.Contains(Only)) continue;
		FString Source;
		if (!ReadShader(Dir / File, Source)) { ++Bad; continue; }
		// remembers what it was made from, so that only changed ones are made again
		const FString Mark = FPaths::ProjectSavedDir() / TEXT("Import") / Name + TEXT(".txt");
		FString Was;
		const FString Asset = FPackageName::LongPackageNameToFilename(TEXT("/Game/Tip/Mat/") + Name, FPackageName::GetAssetPackageExtension());
		if (!bForce && FFileHelper::LoadFileToString(Was, *Mark) && Was == Source && IFileManager::Get().FileExists(*Asset)) continue;
		FBuilder B;
		if (!B.Build(Name, Source)) { ++Bad; continue; }
		TArray<FString> Errors;
		for (const TPair<ERHIFeatureLevel::Type, EShaderPlatform>& X : { TPair<ERHIFeatureLevel::Type, EShaderPlatform>(GMaxRHIFeatureLevel, GMaxRHIShaderPlatform) })
			if (const FMaterialResource* R = B.Mat->GetMaterialResource(X.Value)) Errors.Append(R->GetCompileErrors());
		for (const FString& E : Errors) UE_LOG(LogTipMat, Error, TEXT("%s: %s"), *Name, *E);
		if (Errors.Num()) { ++Bad; continue; }
		FFileHelper::SaveStringToFile(Source, *Mark);
		UE_LOG(LogTipMat, Display, TEXT("material %s"), *Name);
		++Made;
	}
	return Bad ? -Bad : Made;
}
