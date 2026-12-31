#include "View/TipSky.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/TipSettings.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Tip.h"
#include "View/TipAssets.h"

namespace
{
	constexpr double DayLength = 900.0;

	struct FMood { float Sun; FLinearColor SunTint; FLinearColor Rayleigh; float Mie; float Fog; FLinearColor FogTint; };
	// how the air of each kind of iceberg differs: strength and tint of the sun, colour of the sky, dust, fog
	const FMood Moods[5] = {
		{ 1.00f, FLinearColor(1.00f, 0.97f, 0.93f), FLinearColor(0.175f, 0.410f, 1.00f), 1.0f, 1.0f, FLinearColor(0.70f, 0.82f, 1.00f) },
		{ 0.86f, FLinearColor(1.00f, 0.80f, 0.60f), FLinearColor(0.260f, 0.340f, 0.86f), 3.2f, 1.6f, FLinearColor(1.00f, 0.66f, 0.50f) },
		{ 1.00f, FLinearColor(1.00f, 0.97f, 0.93f), FLinearColor(0.175f, 0.410f, 1.00f), 0.8f, 0.8f, FLinearColor(0.55f, 0.72f, 1.00f) },
		{ 0.94f, FLinearColor(1.00f, 0.90f, 0.86f), FLinearColor(0.340f, 0.420f, 0.90f), 2.0f, 1.5f, FLinearColor(1.00f, 0.80f, 0.86f) },
		{ 0.62f, FLinearColor(0.94f, 1.00f, 0.88f), FLinearColor(0.210f, 0.470f, 0.72f), 4.0f, 3.6f, FLinearColor(0.70f, 0.95f, 0.86f) } };

	FVector FromAngles(double Height, double Around)
	{
		const double H = FMath::DegreesToRadians(Height), A = FMath::DegreesToRadians(Around);
		return FVector(FMath::Cos(H) * FMath::Cos(A), FMath::Cos(H) * FMath::Sin(A), FMath::Sin(H));
	}
}

ATipSky::ATipSky()
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>("Root");
	RootComponent = Root;
	Air = CreateDefaultSubobject<USkyAtmosphereComponent>("Air");
	Air->SetupAttachment(Root);
	Air->TransformMode = ESkyAtmosphereTransformMode::PlanetTopAtAbsoluteWorldOrigin;
	Air->SetMultiScatteringFactor(1.f);

	auto Light = [&](const TCHAR* Name, int32 Index)
	{
		UDirectionalLightComponent* L = CreateDefaultSubobject<UDirectionalLightComponent>(Name);
		L->SetupAttachment(Root);
		L->Mobility = EComponentMobility::Movable;
		L->bAtmosphereSunLight = true;
		L->AtmosphereSunLightIndex = Index;
		L->DynamicShadowDistanceMovableLight = 15000.f;
		L->DynamicShadowCascades = 4;
		L->CascadeDistributionExponent = 3.2f;
		L->CascadeTransitionFraction = 0.12f;
		L->ShadowBias = 0.35f;
		L->ShadowSlopeBias = 0.45f;
		L->LightSourceAngle = 0.9f;
		return L;
	};
	Sun = Light(TEXT("Sun"), 0);
	Moon = Light(TEXT("Moon"), 1);
	Moon->bAtmosphereSunLight = false;

	Fill = CreateDefaultSubobject<USkyLightComponent>("Fill");
	Fill->SetupAttachment(Root);
	Fill->Mobility = EComponentMobility::Movable;
	Fill->bRealTimeCapture = true;
	Fill->bLowerHemisphereIsBlack = false;
	Fill->LowerHemisphereColor = FLinearColor(0.02f, 0.05f, 0.08f);

	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>("Fog");
	Fog->SetupAttachment(Root);

	Dome = CreateDefaultSubobject<UStaticMeshComponent>("Dome");
	Dome->SetupAttachment(Root);
	Dome->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Dome->SetCastShadow(false);
	Dome->bVisibleInRayTracing = false;
}

void ATipSky::Step(const FTipSkyIn& In, float Dt)
{
	Clock += Dt;
	if (bFirst)
	{
		if (UStaticMesh* M = TipAssets::Mesh(TEXT("sky_dome")))
		{
			Dome->SetStaticMesh(M);
			DomeMat = UMaterialInstanceDynamic::Create(TipAssets::Mat(TEXT("M_Sky")), this);
			Dome->SetMaterial(0, DomeMat);
		}
	}
	Now = In;
	const FMood& Mo = Moods[FMath::Clamp(In.Mood, 0, 4)];

	// ---- where sun and moon are. High enough at noon for blue light in the ice, long golden mornings and evenings
	const double A = FMath::Fmod(In.Time, DayLength) / DayLength * UE_DOUBLE_TWO_PI, Up = FMath::Sin(A);
	double Height = Up > 0.0 ? 46.0 * FMath::Pow(Up, 0.85) : 30.0 * Up;
	if (In.Mood == 1) Height = 4.6 + 2.6 * Up;
	if (In.Mood == 2) Height = -14.0;
	Height = FMath::Lerp(Height, FMath::Min(Height, -8.0), (double)Tip::Smooth(In.Meteors, 0.f, 1.f));
	SunHeight = (float)Height;
	const double Around = 128.0 + FMath::RadiansToDegrees(A) * 0.62;
	const FVector SunDir = FromAngles(Height, Around);
	const FVector MoonDir = FromAngles(34.0 + 6.0 * FMath::Sin(A * 0.5 + 1.0), Around + 205.0);
	Day = Tip::Smooth(SunHeight, -7.f, 7.f);
	Glow = Tip::Smooth(SunHeight, -6.f, 3.f) * (1.f - Tip::Smooth(SunHeight, 9.f, 24.f));
	const float Over = FMath::Max(In.Storm, In.Mood == 4 ? 0.35f : 0.f);
	// northern lights are always there. One only has to wait until it is dark, and even then they come and go
	North = In.Aurora * Tip::Smooth(SunHeight, -3.f, -11.f) * (1.f - 0.8f * Over) * (0.86f + 0.14f * (float)FMath::Sin(Clock * 0.23) + 0.08f * (float)FMath::Sin(Clock * 0.61 + 1.0));

	// ---- the sun: the air colours it by itself, we only dim it behind clouds
	const float SunLux = 7.2f * Mo.Sun * (1.f + 1.5f * Glow) * Tip::Smooth(SunHeight, -3.f, 1.5f) * (1.f - 0.93f * Over) * (1.f + 0.25f * In.Heat);
	Sun->SetWorldRotation((-SunDir).Rotation());
	Sun->SetIntensity(SunLux);
	Sun->SetLightColor(Mo.SunTint);
	Sun->SetVisibility(SunHeight > -9.f);
	const bool bShafts = UTipSettings::Get()->Level() > 0 && SunLux > 0.3f && Over < 0.5f;
	if (Sun->bEnableLightShaftBloom != (bShafts ? 1u : 0u)) Sun->SetEnableLightShaftBloom(bShafts);
	// rays, but not over everything: somebody has to see the next corner
	Sun->SetBloomScale(0.045f + 0.035f * Glow);
	Sun->SetBloomThreshold(0.35f + 0.45f * Glow);
	Sun->SetBloomTint(FMath::Lerp(FLinearColor(1.f, 0.95f, 0.85f), FLinearColor(1.f, 0.66f, 0.36f), Glow).ToFColor(true));
	const float MoonLux = 0.62f * (1.f - Tip::Smooth(SunHeight, -8.f, -2.f)) * (1.f - 0.85f * Over);
	Moon->SetWorldRotation((-MoonDir).Rotation());
	Moon->SetIntensity(MoonLux);
	Moon->SetLightColor(FLinearColor(0.55f, 0.72f, 1.f));
	Moon->SetVisibility(MoonLux > 0.01f);
	// water and glass know only one of the two
	const int32 First = SunLux >= MoonLux ? 1 : 0;
	if (Sun->ForwardShadingPriority != First || Moon->ForwardShadingPriority == First) { Sun->SetForwardShadingPriority(First); Moon->SetForwardShadingPriority(1 - First); }
	Sun->SetCastShadows(SunLux > 0.05f);
	Moon->SetCastShadows(MoonLux > 0.05f && SunLux < 0.05f);

	// ---- the air
	if (bFirst || FMath::Fmod(Clock, 0.5) < Dt)
	{
		Air->SetRayleighScattering(Mo.Rayleigh);
		Air->SetRayleighScatteringScale(0.0331f);
		Air->SetOtherAbsorptionScale(0.001881f * (1.f + 1.1f * Glow));          // takes the green out of the evening
		// bluer above than nature has it: what is white below needs something to stand against
		Air->SetSkyLuminanceFactor(FMath::Lerp(FLinearColor(1.f, 1.f, 1.f), FLinearColor(1.20f, 1.42f, 1.85f), Day * (1.f - 0.75f * Glow) * (1.f - Over)));
		Air->SetMieScatteringScale(0.004f * Mo.Mie * (1.f + 2.f * In.Heat));
		Air->SetMieAnisotropy(0.78f);
	}
	Fog->SetFogDensity(0.0045f * Mo.Fog * (1.f + 11.f * In.Storm + 0.8f * In.Heat));
	Fog->SetFogHeightFalloff(FMath::Lerp(0.035f, 0.012f, In.Storm));
	Fog->SetFogMaxOpacity(FMath::Lerp(0.94f, 1.f, In.Storm));
	Fog->SetStartDistance(FMath::Lerp(1500.f, 0.f, In.Storm));
	Fog->SetFogCutoffDistance(In.Storm > 0.02f ? 0.f : 850000.f);          // the dome already shows the air

	Fill->SetIntensity(FMath::Lerp(1.15f, 1.0f, Day));

	// ---- numbers for things that are not lit by the engine
	const float Warm = Tip::Smooth(SunHeight, 0.f, 26.f);
	const FLinearColor SunSeen = FMath::Lerp(FLinearColor(1.f, 0.42f, 0.14f), FLinearColor(1.f, 0.93f, 0.82f), Warm) * Mo.SunTint * (SunLux / 7.2f);
	const FLinearColor MoonSeen = FLinearColor(0.35f, 0.52f, 0.85f) * (MoonLux / 7.2f) * 2.f;
	LightDir = SunLux > 0.05f ? SunDir : MoonDir;
	LightColour = SunSeen + MoonSeen;
	const FLinearColor DayUp(0.24f, 0.42f, 0.72f), DuskUp(0.20f, 0.20f, 0.34f), NightUp(0.014f, 0.026f, 0.055f), Grey(0.44f, 0.50f, 0.58f);
	AmbientUp = FMath::Lerp(NightUp, FMath::Lerp(DayUp, DuskUp, Glow), Day);
	AmbientUp = FMath::Lerp(AmbientUp, Grey * (0.08f + 0.92f * Day), Over * 0.9f) + FLinearColor(0.006f, 0.040f, 0.028f) * North;
	AmbientDown = AmbientUp * FLinearColor(0.42f, 0.50f, 0.55f);

	// under water the picture gets its own veil (M_Under)
	Fog->SetVisibility(In.Depth <= 0.f);
	Fog->SetFogInscatteringColor((AmbientUp * 0.85f + LightColour * 0.10f) * Mo.FogTint);
	Fog->SetDirectionalInscatteringColor(LightColour * 0.45f);
	Fog->SetDirectionalInscatteringExponent(9.f);
	Fog->SetDirectionalInscatteringStartDistance(6000.f);

	UMaterialParameterCollection* G = TipAssets::Globals();
	auto Put = [&](FName Name, const FLinearColor& V) { UKismetMaterialLibrary::SetVectorParameterValue(this, G, Name, V); };
	if (G)
	{
		Put("SunDir", FLinearColor((float)LightDir.X, (float)LightDir.Y, (float)LightDir.Z, FMath::Clamp(SunLux + MoonLux, 0.f, 1.f)));
		Put("SunCol", LightColour);
		Put("AmbSky", FLinearColor(AmbientUp.R, AmbientUp.G, AmbientUp.B, Day));
		Put("AmbGround", FLinearColor(AmbientDown.R, AmbientDown.G, AmbientDown.B, Over));
		Put("Weather", FLinearColor(In.Snow, UTipSettings::Get()->Level() == 0 ? 1.f : UTipSettings::Get()->Level() == 1 ? 0.5f : 0.f, (float)In.Wind.Size() / 100.f, In.Heat));
	}
	if (DomeMat)
	{
		static const float Steps[] = { 18.f, 22.f, 32.f, 44.f };
		DomeMat->SetScalarParameterValue("Steps", Steps[UTipSettings::Get()->Level()]);
		DomeMat->SetVectorParameterValue("Moon", FLinearColor((float)MoonDir.X, (float)MoonDir.Y, (float)MoonDir.Z, 1.f - Day));
		DomeMat->SetVectorParameterValue("Sun", FLinearColor((float)SunDir.X, (float)SunDir.Y, (float)SunDir.Z, Day));
		DomeMat->SetVectorParameterValue("Show", FLinearColor(North, Over, FMath::Max(In.Meteors, 0.10f * North), Glow));
		DomeMat->SetScalarParameterValue("Turn", (float)A);
		DomeMat->SetScalarParameterValue("Cover", FMath::Lerp(0.40f, 0.40f - 0.17f * FMath::Min(1.f, In.Aurora), 1.f - Day));
	}
	bFirst = false;
}

void ATipSky::Lens(FMinimalViewInfo& Out) const
{
	FPostProcessSettings& S = Out.PostProcessSettings;
	Out.PostProcessBlendWeight = 1.f;
	// the camera is set by hand: eyes adapt a little to night and to caves, never by surprise
	S.bOverride_AutoExposureMethod = true;
	S.AutoExposureMethod = AEM_Manual;
	S.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	S.AutoExposureApplyPhysicalCameraExposure = false;
	S.bOverride_AutoExposureBias = true;
	const float Dark = 1.f - Day;
	S.AutoExposureBias = -0.52f + 2.11f * Dark + 0.55f * Glow * Day + 0.75f * Now.Storm * Day + 0.6f * Now.Cave * (1.f - 0.5f * Dark) + 0.75f * Tip::Smooth(Now.Depth, 0.f, 500.f);
	S.bOverride_BloomIntensity = true;
	S.BloomIntensity = 0.45f;
	S.bOverride_BloomThreshold = true;
	S.BloomThreshold = -1.f;
	S.bOverride_VignetteIntensity = true;
	S.VignetteIntensity = 0.20f;
	S.bOverride_AmbientOcclusionIntensity = true;
	S.AmbientOcclusionIntensity = 0.75f;
	// without this the engine darkens what shines by itself as well: ice in a cave would turn black
	S.bOverride_AmbientOcclusionStaticFraction = true;
	S.AmbientOcclusionStaticFraction = 0.f;
	S.bOverride_AmbientOcclusionRadius = true;
	S.AmbientOcclusionRadius = 90.f;
	S.bOverride_FilmSlope = true;
	S.FilmSlope = 0.86f;
	S.bOverride_FilmToe = true;
	S.FilmToe = 0.52f;
	S.bOverride_ColorSaturation = true;
	S.ColorSaturation = FVector4(1.12, 1.12, 1.12, 1.0);
	S.bOverride_ColorGainShadows = true;
	S.ColorGainShadows = FMath::Lerp(FVector4(0.90, 1.00, 1.16, 1.0), FVector4(0.94, 1.02, 1.12, 1.0), (double)Dark);
	S.bOverride_ColorGainHighlights = true;
	S.ColorGainHighlights = FVector4(1.0 + 0.05 * Glow, 1.0, 1.0 - 0.06 * Glow, 1.0);
	S.bOverride_ColorContrast = true;
	S.ColorContrast = FVector4(1.05, 1.05, 1.05, 1.0);
}
