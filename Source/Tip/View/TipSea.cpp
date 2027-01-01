#include "View/TipSea.h"

#include "Camera/CameraTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Core/Config.h"
#include "Core/Field.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "RenderingThread.h"
#include "TextureResource.h"
#include "Tip.h"
#include "View/TipAssets.h"
#include "View/TipIce.h"

ATipSea::ATipSea()
{
	PrimaryActorTick.bCanEverTick = false;
	Water = CreateDefaultSubobject<UStaticMeshComponent>("Water");
	RootComponent = Water;
	Water->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Water->SetCastShadow(false);
	Water->SetBoundsScale(1.1f);
	Water->bUseAsOccluder = false;
}

void ATipSea::EndPlay(const EEndPlayReason::Type Why)
{
	if (Job.IsValid()) Job.Wait();
	Super::EndPlay(Why);
}

void ATipSea::Lens(FMinimalViewInfo& Out) const
{
	if (Veil && Near < 0.45 && (World == 0 || World == 1 || World == 3)) { Out.PostProcessSettings.AddBlendable(Veil.Get(), 1.f); Out.PostProcessBlendWeight = 1.f; }
}

void ATipSea::Drop(const FVector& At, float R, float Force)
{
	const FVector2D P(At.X * 0.01, At.Y * 0.01);
	if (Drops.Num() < 200 && FMath::Max(FMath::Abs(P.X), FMath::Abs(P.Y)) < Span * 0.49) Drops.Add({ (float)P.X, (float)P.Y, FMath::Max(R, 0.34f), Force });
	Quiet = 0.f;
}

double ATipSea::Ring(const FVector& At) const
{
	const double U = (At.X * 0.01 / Span + 0.5) * N - 0.5, V = (At.Y * 0.01 / Span + 0.5) * N - 0.5;
	if (Shown.Num() < N * N * 2 || U < 3.0 || V < 3.0 || U > N - 4.0 || V > N - 4.0) return 0.0;
	const int32 X = (int32)U, Y = (int32)V;
	const double A = U - X, B = V - Y;
	const auto H_ = [this](int32 x, int32 y) { return (double)Shown[(y * N + x) * 2] / 65535.0; };
	const double R = FMath::Lerp(FMath::Lerp(H_(X, Y), H_(X + 1, Y), A), FMath::Lerp(H_(X, Y + 1), H_(X + 1, Y + 1), A), B);
	return FMath::Clamp((R - 0.5) * 4.0, -0.5, 0.5) * 0.55;          // the same as in M_Sea
}

// One turn of the wave equation on the grid; ice and the hull hold the water still
void ATipSea::Work(int32 Turns)
{
	constexpr float Cell = (float)(Span / N);
	for (int32 t = 0; t < Turns; ++t)
	{
		if (t == 0)
			for (const FDrop& D : Taken)
			{
				const int32 X0 = FMath::Max(1, (int32)((D.X - D.R * 3.f) / Cell + N / 2)), X1 = FMath::Min(N - 2, (int32)((D.X + D.R * 3.f) / Cell + N / 2 + 1));
				const int32 Y0 = FMath::Max(1, (int32)((D.Y - D.R * 3.f) / Cell + N / 2)), Y1 = FMath::Min(N - 2, (int32)((D.Y + D.R * 3.f) / Cell + N / 2 + 1));
				for (int32 y = Y0; y <= Y1; ++y) for (int32 x = X0; x <= X1; ++x)
				{
					const float Qx = ((x + 0.5f - N / 2) * Cell - D.X) / D.R, Qy = ((y + 0.5f - N / 2) * Cell - D.Y) / D.R, R2 = Qx * Qx + Qy * Qy;
					if (R2 > 9.f) continue;
					const float K = FMath::Exp(-R2) * D.S;
					H[y * N + x] -= K * (1.f - R2 * 0.6f);
					Foam[y * N + x] = FMath::Min(1.3f, Foam[y * N + x] + FMath::Abs(K) * 1.6f);
				}
			}
		float Most = 0.f;
		for (int32 y = 1; y < N - 1; ++y)
		{
			const float* RESTRICT A = &H[y * N];
			float* RESTRICT W = &Was[y * N];
			float* RESTRICT F = &Foam[y * N];
			const float* RESTRICT S = &Solid[y * N];
			float M = 0.f;
			for (int32 x = 1; x < N - 1; ++x)
			{
				const float V = ((A[x - 1] + A[x + 1] + A[x - N] + A[x + N]) * 0.5f - W[x]) * 0.985f * S[x];
				W[x] = V;
				F[x] = FMath::Max(F[x] * 0.987f - 0.0008f, 0.f) + FMath::Clamp((FMath::Abs(V) - 0.10f) * 0.05f, 0.f, 0.02f);
				M = FMath::Max(M, FMath::Max(FMath::Abs(V), F[x]));
			}
			Most = FMath::Max(Most, M);
		}
		Swap(H, Was);
		bAny = Most > 0.0015f;
	}
	for (int32 i = 0; i < N * N; ++i)
	{
		Packed[i * 2] = (uint16)FMath::Clamp((H[i] * 0.25f + 0.5f) * 65535.f, 0.f, 65535.f);
		Packed[i * 2 + 1] = (uint16)(FMath::Clamp(Foam[i], 0.f, 1.f) * 65535.f);
	}
}

void ATipSea::Step(float Dt, double Clock, double Swell, const FVector& Eye, double ShipX, double Above, ATipBerg* Berg, const tip::Field* Field)
{
	if (!Mat)
	{
		Water->SetStaticMesh(TipAssets::Mesh(TEXT("sea_grid")));
		Mat = UMaterialInstanceDynamic::Create(TipAssets::Mat(TEXT("M_Sea")), this);
		Water->SetMaterial(0, Mat);
		Veil = UMaterialInstanceDynamic::Create(TipAssets::Mat(TEXT("M_Under")), this);
		Rings = UTexture2D::CreateTransient(N, N, PF_G16R16);
		Rings->SRGB = false;
		Rings->Filter = TF_Bilinear;
		Rings->AddressX = Rings->AddressY = TA_Clamp;
		Rings->NeverStream = true;
		uint16* D = static_cast<uint16*>(Rings->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE));
		for (int32 i = 0; i < N * N; ++i) { D[i * 2] = 32767; D[i * 2 + 1] = 0; }
		Rings->GetPlatformData()->Mips[0].BulkData.Unlock();
		Rings->UpdateResource();
		for (UMaterialInstanceDynamic* M : { Mat.Get(), Veil.Get() }) M->SetTextureParameterValue("Rip", Rings);
		for (TArray<float>* A : { &H, &Was, &Foam }) A->SetNumZeroed(N * N);
		Solid.Init(1.f, N * N);
		SolidNew = Solid;
		Packed.SetNumZeroed(N * N * 2);
	}
	if (World != WorldWas)
	{
		WorldWas = World;
		if (World == 2 && !Lava) Lava = UMaterialInstanceDynamic::Create(TipAssets::Mat(TEXT("M_Lava")), this);
		Water->SetMaterial(0, World == 2 ? Lava.Get() : Mat.Get());
		// on the moon and above the clouds there is nothing at that height
		Water->SetVisibility(World < 4);
		Veil->SetScalarParameterValue("Clear", World == 3 ? 1.f : 0.f);
	}
	if (Berg && Berg->Volumes.Light) Mat->SetTextureParameterValue("Light", Berg->Volumes.Light.Get());
	Water->SetWorldLocation(FVector(FMath::GridSnap(Eye.X, 100.0), FMath::GridSnap(Eye.Y, 100.0), 0.0));

	// the same waves as in the rules; browser x, z are X, Y here
	FLinearColor Ph(0, 0, 0, 0);
	for (int32 i = 0; i < 4; ++i)
	{
		const tip::Wave& W = tip::WAVES[(size_t)i];
		for (UMaterialInstanceDynamic* M : { Mat.Get(), Veil.Get() }) M->SetVectorParameterValue(*FString::Printf(TEXT("W%d"), i), FLinearColor((float)W.dirX, (float)W.dirZ, (float)(UE_DOUBLE_TWO_PI / W.length), (float)(W.amplitude * Swell)));
		Ph.Component(i) = (float)FMath::Fmod(Clock * W.speed, UE_DOUBLE_TWO_PI);
	}
	Mat->SetVectorParameterValue("Phase", Ph);
	Veil->SetVectorParameterValue("Phase", Ph);
	Near = Eye.Z * 0.01 - tip::waveHeight(Eye.X * 0.01, Eye.Y * 0.01, Clock, Swell) - Ring(Eye);
	if (UMaterialParameterCollection* G = TipAssets::Globals()) UKismetMaterialLibrary::SetVectorParameterValue(this, G, "Sea", FLinearColor((float)FMath::Fmod(Clock, 3600.0), (float)Swell, (float)World, Near < 0.0 ? 1.f : 0.f));
	Mat->SetVectorParameterValue("Ship", FLinearColor((float)ShipX, 0.f, (float)tip::SHIP::halfW, (float)tip::SHIP::halfL));

	// where ice and the hull stand in the water, a few lines at a time
	ShipAt = ShipX;
	constexpr double Cell = Span / N;
	const int32 Yi = FMath::FloorToInt32((tip::PEAK_Y - Above) / tip::VS);
	for (int32 k = 0; k < 24; ++k, Row = (Row + 1) % N)
	{
		const double Y = (Row + 0.5 - N / 2) * Cell;
		for (int32 x = 0; x < N; ++x)
		{
			const double X = (x + 0.5 - N / 2) * Cell;
			float S = 0.f;
			if (Field) S = Field->at(FMath::FloorToInt32((X + tip::AXIS) / tip::VS), Yi, FMath::FloorToInt32((Y + tip::AXIS) / tip::VS)) > 127 ? 1.f : 0.f;
			const double Sx = (X - ShipX) / 3.1, Sy = Y / 9.6;
			if (Sx * Sx + Sy * Sy < 0.8) S = FMath::Max(S, 0.55f);
			SolidNew[Row * N + x] = 1.f - S;
		}
	}

	Left = FMath::Min(Left + Dt, 0.08f);
	if (bBusy && Job.IsCompleted())
	{
		bBusy = false;
		Shown = Packed;
		if (FTextureResource* R = Rings->GetResource())
		{
			ENQUEUE_RENDER_COMMAND(TipRings)([R, D = Packed](FRHICommandListImmediate& Cmd)
			{
				if (R->TextureRHI) Cmd.UpdateTexture2D(R->TextureRHI, 0, FUpdateTextureRegion2D(0, 0, 0, 0, N, N), N * 4, reinterpret_cast<const uint8*>(D.GetData()));
			});
		}
	}
	constexpr float Beat = 1.f / 45.f;
	if (!bBusy && Left >= Beat && (Drops.Num() || bAny))
	{
		const int32 Turns = (int32)(Left / Beat);
		Left -= Turns * Beat;
		Taken = MoveTemp(Drops);
		Drops.Reset();
		Solid = SolidNew;
		bBusy = true;
		Job = UE::Tasks::Launch(TEXT("TipRings"), [this, Turns] { Work(Turns); }, UE::Tasks::ETaskPriority::BackgroundHigh);
	}
}
