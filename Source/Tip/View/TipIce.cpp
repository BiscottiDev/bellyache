#include "View/TipIce.h"

#include <cstdint>
#include <memory>
#include <vector>

#include "Async/ParallelFor.h"
#include "DynamicMeshBuilder.h"
#include "Engine/Engine.h"
#include "Engine/VolumeTexture.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "LocalVertexFactory.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialRenderProxy.h"
#include "PrimitiveSceneProxy.h"
#include "PrimitiveUniformShaderParametersBuilder.h"
#include "PrimitiveViewRelevance.h"
#include "SceneInterface.h"
#include "SceneManagement.h"
#include "SceneView.h"
#include "StaticMeshResources.h"
#include "TextureResource.h"
#include "Tip.h"
#include "View/TipAssets.h"

// ---------------------------------------------------------------- one chunk on the graphics card

struct FTipIceChunk
{
	FStaticMeshVertexBuffers Buffers;
	FDynamicMeshIndexBuffer32 Index;
	FLocalVertexFactory Factory;
	FVector Middle = FVector::ZeroVector, Half = FVector::ZeroVector;
	uint32 Vertices = 0;
	bool bReady = false;

	FTipIceChunk() : Factory(GMaxRHIFeatureLevel, "FTipIceChunk") {}

	void Init(FRHICommandListBase& R)
	{
		if (bReady) return;
		bReady = true;
		Buffers.PositionVertexBuffer.InitResource(R);
		Buffers.StaticMeshVertexBuffer.InitResource(R);
		Buffers.ColorVertexBuffer.InitResource(R);
		FLocalVertexFactory::FDataType D;
		Buffers.PositionVertexBuffer.BindPositionVertexBuffer(&Factory, D);
		Buffers.StaticMeshVertexBuffer.BindTangentVertexBuffer(&Factory, D);
		Buffers.StaticMeshVertexBuffer.BindPackedTexCoordVertexBuffer(&Factory, D);
		Buffers.StaticMeshVertexBuffer.BindLightMapVertexBuffer(&Factory, D, 0);
		Buffers.ColorVertexBuffer.BindColorVertexBuffer(&Factory, D);
		Factory.SetData(R, D);
		Factory.InitResource(R);
		Index.InitResource(R);
	}

	static void Kill(FTipIceChunk* C)
	{
		// never sent to the card: nothing to give back there
		if (!C->bReady && IsInRenderingThread()) { delete C; return; }
		ENQUEUE_RENDER_COMMAND(TipIceGone)([C](FRHICommandListImmediate&)
		{
			if (C->bReady)
			{
				C->Index.ReleaseResource();
				C->Factory.ReleaseResource();
				C->Buffers.ColorVertexBuffer.ReleaseResource();
				C->Buffers.StaticMeshVertexBuffer.ReleaseResource();
				C->Buffers.PositionVertexBuffer.ReleaseResource();
			}
			delete C;
		});
	}
};

FTipIceChunkRef UTipIce::Make(const tip::IceMesh& M, const FVector& Middle)
{
	if (M.empty()) return nullptr;
	const int32 N = (int32)(M.pos.size() / 3);
	FTipIceChunkRef C(new FTipIceChunk(), &FTipIceChunk::Kill);
	C->Vertices = (uint32)N;
	FPositionVertexBuffer& P = C->Buffers.PositionVertexBuffer;
	FStaticMeshVertexBuffer& S = C->Buffers.StaticMeshVertexBuffer;
	FColorVertexBuffer& K = C->Buffers.ColorVertexBuffer;
	P.Init((uint32)N);
	S.Init((uint32)N, 1);
	K.Init((uint32)N);
	FBox3f B(ForceInit);
	const FVector3f O(Middle);
	for (int32 i = 0; i < N; ++i)
	{
		const float* p = &M.pos[(size_t)i * 3];
		const std::int8_t* n = &M.normal[(size_t)i * 4];
		const std::uint8_t* a = &M.aux[(size_t)i * 4];
		const FVector3f At = FVector3f(p[0], p[2], p[1]) * 100.f - O, Nn = FVector3f(n[0], n[2], n[1]).GetSafeNormal(1e-6f, FVector3f::UpVector);
		FVector3f Tx, Ty;
		Nn.FindBestAxisVectors(Tx, Ty);
		P.VertexPosition((uint32)i) = At;
		S.SetVertexTangents((uint32)i, Tx, Ty, Nn);
		S.SetVertexUV((uint32)i, 0, FVector2f::ZeroVector);
		K.VertexColor((uint32)i) = FColor(a[0], a[1], a[2], a[3]);
		B += At;
	}
	C->Index.Indices.SetNumUninitialized((int32)M.index.size());
	FMemory::Memcpy(C->Index.Indices.GetData(), M.index.data(), M.index.size() * sizeof(uint32));
	C->Middle = FVector(B.GetCenter());
	C->Half = FVector(B.GetExtent());
	return C;
}

// ---------------------------------------------------------------- the component

namespace
{
	class FTipIceProxy final : public FPrimitiveSceneProxy
	{
	public:
		virtual SIZE_T GetTypeHash() const override { static size_t Unique; return reinterpret_cast<size_t>(&Unique); }

		explicit FTipIceProxy(UTipIce* C) : FPrimitiveSceneProxy(C), Material(C->GetMaterial(0)), Relevance(C->GetMaterialRelevance(GetScene().GetShaderPlatform()))
		{
			if (!Material) Material = UMaterial::GetDefaultMaterial(MD_Surface);
			Chunks = C->Chunks;
		}
		virtual void CreateRenderThreadResources(FRHICommandListBase& R) override { for (auto& C : Chunks) if (C.Value) C.Value->Init(R); }

		void Swap(FRHICommandListBase& R, TArray<TPair<int32, FTipIceChunkRef>>&& New)
		{
			for (TPair<int32, FTipIceChunkRef>& N : New)
			{
				if (!N.Value) { Chunks.Remove(N.Key); continue; }
				N.Value->Init(R);
				Chunks.Add(N.Key, MoveTemp(N.Value));
			}
		}

		virtual void GetDynamicMeshElements(const TArray<const FSceneView*>& Views, const FSceneViewFamily& Family, uint32 Mask, FMeshElementCollector& Collector) const override
		{
			const FMatrix& M = GetLocalToWorld();
			const FMaterialRenderProxy* Paint = Material->GetRenderProxy();
			for (int32 v = 0; v < Views.Num(); ++v)
			{
				if (!(Mask & (1u << v))) continue;
				const FSceneView* View = Views[v];
				const FConvexVolume* Shadow = View->GetDynamicMeshElementsShadowCullFrustum();
				const FVector Shift = View->GetPreShadowTranslation();
				for (const auto& C : Chunks)
				{
					const FTipIceChunk& X = *C.Value;
					const FBox B = FBox(X.Middle - X.Half, X.Middle + X.Half).TransformBy(M);
					const FVector O = B.GetCenter(), E = B.GetExtent();
					if (!(Shadow ? Shadow->IntersectBox(O, Shift, E) : View->GetCullingFrustum().IntersectBox(O, E))) continue;
					FMeshBatch& Mesh = Collector.AllocateMesh();
					FMeshBatchElement& El = Mesh.Elements[0];
					El.IndexBuffer = &X.Index;
					El.PrimitiveUniformBuffer = GetUniformBuffer();
					El.FirstIndex = 0;
					El.NumPrimitives = (uint32)X.Index.Indices.Num() / 3;
					El.MinVertexIndex = 0;
					El.MaxVertexIndex = X.Vertices - 1;
					Mesh.VertexFactory = &X.Factory;
					Mesh.MaterialRenderProxy = Paint;
					Mesh.ReverseCulling = IsLocalToWorldDeterminantNegative();
					Mesh.Type = PT_TriangleList;
					Mesh.DepthPriorityGroup = SDPG_World;
					Mesh.bCanApplyViewModeOverrides = true;
					Collector.AddMesh(v, Mesh);
				}
			}
		}

		virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
		{
			FPrimitiveViewRelevance R;
			R.bDrawRelevance = IsShown(View);
			R.bShadowRelevance = IsShadowCast(View);
			R.bDynamicRelevance = true;
			R.bRenderInMainPass = ShouldRenderInMainPass();
			R.bRenderCustomDepth = ShouldRenderCustomDepth();
			Relevance.SetPrimitiveViewRelevance(R);
			R.bVelocityRelevance = DrawsVelocity() && R.bOpaque && R.bRenderInMainPass;
			return R;
		}
		virtual bool CanBeOccluded() const override { return !Relevance.bDisableDepthTest; }
		virtual uint32 GetMemoryFootprint() const override { return sizeof(*this) + (uint32)GetAllocatedSize(); }

	private:
		UMaterialInterface* Material;
		FMaterialRelevance Relevance;
		TMap<int32, FTipIceChunkRef> Chunks;
	};
}

UTipIce::UTipIce()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	bUseAsOccluder = true;
	Mobility = EComponentMobility::Movable;
}

FPrimitiveSceneProxy* UTipIce::CreateSceneProxy() { return new FTipIceProxy(this); }

void UTipIce::Swap(const TArray<TPair<int32, FTipIceChunkRef>>& New)
{
	if (!New.Num()) return;
	for (const TPair<int32, FTipIceChunkRef>& N : New) if (N.Value) Chunks.Add(N.Key, N.Value); else Chunks.Remove(N.Key);
	if (!SceneProxy) { MarkRenderStateDirty(); return; }
	FTipIceProxy* P = static_cast<FTipIceProxy*>(SceneProxy);
	ENQUEUE_RENDER_COMMAND(TipIceSwap)([P, L = New](FRHICommandListImmediate& R) mutable { P->Swap(R, MoveTemp(L)); });
}

void UTipIce::Clear() { Chunks.Reset(); MarkRenderStateDirty(); }

int32 UTipIce::Triangles() const
{
	int32 n = 0;
	for (const auto& C : Chunks) n += C.Value->Index.Indices.Num() / 3;
	return n;
}

// ---------------------------------------------------------------- volumes

namespace
{
	UVolumeTexture* NewVolume(EPixelFormat Format, int32 Bytes)
	{
		using V = FTipIceVolumes;
		UVolumeTexture* T = UVolumeTexture::CreateTransient(V::MY, V::MX, V::MZ, Format);
		T->SRGB = false;
		T->Filter = TF_Trilinear;
		T->AddressMode = TA_Clamp;
		T->NeverStream = true;
		FTexture2DMipMap& M = T->GetPlatformData()->Mips[0];
		FMemory::Memzero(M.BulkData.Lock(LOCK_READ_WRITE), (SIZE_T)V::Cells * Bytes);
		M.BulkData.Unlock();
		T->UpdateResource();
		return T;
	}

	void Upload(UVolumeTexture* T, const TArray<uint8>& Data, int32 Bytes)
	{
		using V = FTipIceVolumes;
		if (!T || !T->GetResource()) return;
		ENQUEUE_RENDER_COMMAND(TipVolume)([R = T->GetResource(), D = Data, Bytes](FRHICommandListImmediate& Cmd)
		{
			if (!R->TextureRHI) return;
			const FUpdateTextureRegion3D Region(0, 0, 0, 0, 0, 0, V::MY, V::MX, V::MZ);
			Cmd.UpdateTexture3D(R->TextureRHI, 0, Region, V::MY * Bytes, V::MY * V::MX * Bytes, D.GetData());
		});
	}

	// how much of a voxel counts as ice; the surface is at 127.5
	const TArray<float>& Share()
	{
		static const TArray<float> S = [] { TArray<float> T; T.SetNum(256); for (int32 i = 0; i < 256; ++i) T[i] = FMath::Clamp((i / 255.f - 0.36f) * 3.6f, 0.f, 1.f) * 0.125f; return T; }();
		return S;
	}
	constexpr float SunRange = 36.f;
}

void FTipIceVolumes::Average(const tip::Field& F, int32 X, int32 Y, int32 Z)
{
	const TArray<float>& S = Share();
	float Sum = 0.f;
	for (int32 k = 0; k < 2; ++k) for (int32 i = 0; i < 2; ++i)
	{
		const std::uint8_t* P = F.d.data() + tip::voxelIndex(X * 2 + i, Y * 2, Z * 2 + k);
		Sum += S[P[0]] + S[P[1]];
	}
	Ice[At(X, Y, Z)] = Sum;
}

void FTipIceVolumes::Wait()
{
	if (Job.IsValid()) Job.Wait();
	if (WetJob.IsValid()) WetJob.Wait();
}

void FTipIceVolumes::Load(const tip::Field& F)
{
	Wait();
	bBusy = bWetBusy = bWetAny = false;
	Field = &F;
	if (!Light) Light = TStrongObjectPtr<UVolumeTexture>(NewVolume(PF_R8G8B8A8, 4));
	if (!Wet) Wet = TStrongObjectPtr<UVolumeTexture>(NewVolume(PF_R8G8, 2));
	Ice.SetNumZeroed(Cells);
	ToSun.SetNumZeroed(Cells);
	Ambient.SetNumZeroed(Cells);
	Packed.SetNumZeroed(Cells * 4);
	Wetness.Reset(); Wetness.SetNumZeroed(Cells);
	Hotness.Reset(); Hotness.SetNumZeroed(Cells);
	WetPacked.Reset(); WetPacked.SetNumZeroed(Cells * 2);
	Upload(Wet.Get(), WetPacked, 2);
	ParallelFor(MZ, [&](int32 z) { for (int32 x = 0; x < MX; ++x) for (int32 y = 0; y < MY; ++y) Average(F, x, y, z); });
	Sky.collectAll(F);
	Waiting.Reset();
	Stamps.Reset();
	Shown.Reset();
	bIceNew = true;
	Since = 100.f;
}

void FTipIceVolumes::Touched(const tip::Field& F, const tip::VoxelBox& B)
{
	Waiting.Add({ B });
	Field = &F;
}

void FTipIceVolumes::Melted(const FVector3f& P, float R, float Heat) { if (Stamps.Num() < 400) Stamps.Add({ P, R, Heat }); }

// How many metres of ice lie between the middle of every cell and a light far away. Goes through the berg plane by plane,
// starting where the light enters; every cell asks the four cells it is reached through.
void FTipIceVolumes::Sweep(const FVector3f& To, TArray<float>& Out) const
{
	const float A[3] = { FMath::Abs(To.X), FMath::Abs(To.Y), FMath::Abs(To.Z) };
	const int32 Main = A[1] >= A[0] && A[1] >= A[2] ? 1 : A[0] >= A[2] ? 0 : 2, U = (Main + 1) % 3, W = (Main + 2) % 3;
	const int32 Size[3] = { MX, MY, MZ }, Step[3] = { MY, 1, MY * MX };
	const float L = 1.f / FMath::Max(A[Main], 0.3f), Du = To[U] * L, Dw = To[W] * L;
	const int32 Sign = To[Main] > 0.f ? 1 : -1;
	const int32 Iu = FMath::FloorToInt32(Du), Iw = FMath::FloorToInt32(Dw);
	const float Fu = Du - Iu, Fw = Dw - Iw;
	const float K00 = (1 - Fu) * (1 - Fw), K10 = Fu * (1 - Fw), K01 = (1 - Fu) * Fw, K11 = Fu * Fw;
	const float Half = 0.5f * L;
	for (int32 n = 0; n < Size[Main]; ++n)
	{
		const int32 m = Sign > 0 ? Size[Main] - 1 - n : n;
		const int32 Here = m * Step[Main], There = (m + Sign) * Step[Main];
		ParallelFor(TEXT("TipSweep"), Size[W], 16, [&](int32 w)
		{
			for (int32 u = 0; u < Size[U]; ++u)
			{
				const int32 I = Here + u * Step[U] + w * Step[W];
				float D = 0.f;
				if (n > 0)
				{
					auto Get = [&](int32 a, int32 b) { if (a < 0 || b < 0 || a >= Size[U] || b >= Size[W]) return 0.f; const int32 J = There + a * Step[U] + b * Step[W]; return Out[J] + Ice[J] * Half; };
					D = Get(u + Iu, w + Iw) * K00 + Get(u + Iu + 1, w + Iw) * K10 + Get(u + Iu, w + Iw + 1) * K01 + Get(u + Iu + 1, w + Iw + 1) * K11;
				}
				Out[I] = FMath::Min(D + Ice[I] * Half, 60.f);
			}
		}, EParallelForFlags::ForceSingleThread);
	}
}

void FTipIceVolumes::Work(FVector3f Sun, bool bIce)
{
	if (bIce)
	{
		Sky.solve();
		// daylight inside the ice: from above and from four sides
		static const FVector4f From[5] = { FVector4f(0, 1, 0, 0.36f), FVector4f(0.66f, 0.75f, 0, 0.16f), FVector4f(-0.66f, 0.75f, 0, 0.16f), FVector4f(0, 0.75f, 0.66f, 0.16f), FVector4f(0, 0.75f, -0.66f, 0.16f) };
		TArray<float> D, Sum;
		D.SetNumZeroed(Cells);
		Sum.SetNumZeroed(Cells);
		for (const FVector4f& V : From)
		{
			Sweep(FVector3f(V.X, V.Y, V.Z), D);
			for (int32 i = 0; i < Cells; ++i) Sum[i] += V.W / (1.f + D[i] * 0.10f + D[i] * D[i] * 0.004f);
		}
		for (int32 i = 0; i < Cells; ++i) Ambient[i] = (uint8)FMath::Clamp(Sum[i] * 255.f, 0.f, 255.f);
	}
	Sweep(Sun, ToSun);
	const std::vector<std::uint8_t>& S = Sky.data();
	for (int32 i = 0; i < Cells; ++i)
	{
		uint8* P = &Packed[i * 4];
		P[0] = (uint8)(Ice[i] * 255.f);
		P[1] = (uint8)FMath::Min(255.f, FMath::Sqrt(ToSun[i] / SunRange) * 255.f);
		P[2] = S[(size_t)i];
		P[3] = Ambient[i];
	}
}

void FTipIceVolumes::Step(float Dt, const FVector3f& Sun)
{
	if (!Field || !Light) return;
	Since += Dt;
	if (bBusy && Job.IsCompleted())
	{
		bBusy = false;
		Shown = Packed;
		Upload(Light.Get(), Shown, 4);
	}
	if (!bBusy)
	{
		// changes wait here until the worker is done with the last ones
		for (const FBoxNew& W : Waiting)
		{
			const tip::VoxelBox& B = W.B;
			for (int32 z = FMath::Max(0, B.z0) / 2; z <= FMath::Min(tip::NZ - 1, B.z1) / 2; ++z)
				for (int32 x = FMath::Max(0, B.x0) / 2; x <= FMath::Min(tip::NX - 1, B.x1) / 2; ++x)
					for (int32 y = FMath::Max(0, B.y0) / 2; y <= FMath::Min(tip::NY - 1, B.y1) / 2; ++y) Average(*Field, x, y, z);
			Sky.collect(*Field, B);
			bIceNew = true;
		}
		Waiting.Reset();
		const bool bSun = FVector3f::DotProduct(Sun, SunDone) < 0.99994f;
		if ((bIceNew && Since > 0.18f) || (bSun && Since > 0.5f))
		{
			bBusy = true;
			Since = 0.f;
			SunDone = Sun;
			const bool bIce = bIceNew;
			bIceNew = false;
			Job = UE::Tasks::Launch(TEXT("TipIceLight"), [this, Sun, bIce] { Work(Sun, bIce); }, UE::Tasks::ETaskPriority::BackgroundNormal);
		}
	}

	WetSince += Dt;
	if (bWetBusy && WetJob.IsCompleted()) { bWetBusy = false; Upload(Wet.Get(), WetPacked, 2); }
	if (!bWetBusy && WetSince > 0.06f && (Stamps.Num() || bWetAny))
	{
		bWetBusy = true;
		WetJob = UE::Tasks::Launch(TEXT("TipIceWet"), [this, T = WetSince, L = MoveTemp(Stamps)]
		{
			const float Kw = FMath::Exp(-T / 15.f), Kh = FMath::Exp(-T / 1.1f);
			for (int32 i = 0; i < Cells; ++i) { Wetness[i] *= Kw; Hotness[i] *= Kh; }
			for (const FStamp& S : L)
			{
				const float R = S.R + 2.2f;
				for (int32 z = FMath::Max(0, FMath::FloorToInt32(S.At.Z - R)); z <= FMath::Min(MZ - 1, FMath::CeilToInt32(S.At.Z + R)); ++z)
					for (int32 x = FMath::Max(0, FMath::FloorToInt32(S.At.X - R)); x <= FMath::Min(MX - 1, FMath::CeilToInt32(S.At.X + R)); ++x)
						for (int32 y = FMath::Max(0, FMath::FloorToInt32(S.At.Y - R)); y <= FMath::Min(MY - 1, FMath::CeilToInt32(S.At.Y + R)); ++y)
						{
							// water runs down: the wet spot reaches further below than above
							FVector3f D(x + 0.5f - S.At.X, y + 0.5f - S.At.Y, z + 0.5f - S.At.Z);
							if (D.Y < 0.f) D.Y *= 0.6f;
							const float K = 1.f - Tip::Smooth(D.Size(), S.R * 0.9f, S.R + 2.0f);
							if (K <= 0.f) continue;
							const int32 I = At(x, y, z);
							Wetness[I] = FMath::Max(Wetness[I], K);
							Hotness[I] = FMath::Max(Hotness[I], K * K * S.Heat);
						}
			}
			float Most = 0.f;
			for (int32 i = 0; i < Cells; ++i)
			{
				Most = FMath::Max(Most, Wetness[i]);
				WetPacked[i * 2] = (uint8)(Wetness[i] * 255.f);
				WetPacked[i * 2 + 1] = (uint8)(FMath::Min(Hotness[i], 1.f) * 255.f);
			}
			bWetAny = Most > 0.003f;
		}, UE::Tasks::ETaskPriority::BackgroundNormal);
		Stamps.Reset();
		WetSince = 0.f;
	}
}

namespace
{
	template <typename F> float Smooth3(const FVector3f& L, F Get)
	{
		using V = FTipIceVolumes;
		const float X = FMath::Clamp(L.X - 0.5f, 0.f, V::MX - 1.001f), Y = FMath::Clamp(L.Y - 0.5f, 0.f, V::MY - 1.001f), Z = FMath::Clamp(L.Z - 0.5f, 0.f, V::MZ - 1.001f);
		const int32 x = (int32)X, y = (int32)Y, z = (int32)Z;
		const float u = X - x, v = Y - y, w = Z - z;
		auto A = [&](int32 i, int32 j, int32 k) { return Get(y + j + V::MY * (x + i + V::MX * (z + k))); };
		return FMath::Lerp(FMath::Lerp(FMath::Lerp(A(0, 0, 0), A(1, 0, 0), u), FMath::Lerp(A(0, 1, 0), A(1, 1, 0), u), v), FMath::Lerp(FMath::Lerp(A(0, 0, 1), A(1, 0, 1), u), FMath::Lerp(A(0, 1, 1), A(1, 1, 1), u), v), w);
	}
	bool Inside(const FVector3f& L) { return L.X > 0.f && L.Y > 0.f && L.Z > 0.f && L.X < FTipIceVolumes::MX && L.Y < FTipIceVolumes::MY && L.Z < FTipIceVolumes::MZ; }
}

float FTipIceVolumes::SkyAt(const FVector3f& L) const { return !Shown.Num() || !Inside(L) ? 1.f : Smooth3(L, [this](int32 i) { return Shown[i * 4 + 2] / 255.f; }); }
float FTipIceVolumes::SunDepthAt(const FVector3f& L) const { return !Shown.Num() || !Inside(L) ? 0.f : Smooth3(L, [this](int32 i) { return FMath::Square(Shown[i * 4 + 1] / 255.f) * SunRange; }); }

// ---------------------------------------------------------------- the berg

ATipBerg::ATipBerg()
{
	PrimaryActorTick.bCanEverTick = false;
	Ice = CreateDefaultSubobject<UTipIce>("Ice");
	RootComponent = Ice;
	Ice->Span(FBox(FVector::ZeroVector, FVector(tip::NX, tip::NZ, tip::NY) * tip::VS * 100.0));

	// a second picture of nothing but the frozen things, same camera, no lights: the ice looks into it
	Within = CreateDefaultSubobject<USceneCaptureComponent2D>("Within");
	Within->SetupAttachment(Ice);
	Within->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Within->CaptureSource = ESceneCaptureSource::SCS_SceneColorSceneDepth;
	Within->UnlitViewmode = ESceneCaptureUnlitViewmode::CaptureOrCustomRenderPass;
	Within->bRenderInMainRenderer = true;
	Within->bMainViewFamily = Within->bMainViewCamera = Within->bMainViewResolution = true;
	Within->bCaptureEveryFrame = false;
	Within->bCaptureOnMovement = false;
	Within->ShowFlags.SetFog(false);
	Within->ShowFlags.SetAtmosphere(false);
	Within->ShowFlags.SetTranslucency(false);
}

void ATipBerg::Freeze(UPrimitiveComponent* C)
{
	if (!C) return;
	Within->ShowOnlyComponent(C);
	Within->bCaptureEveryFrame = true;
}

void ATipBerg::Thaw(UPrimitiveComponent* C)
{
	Within->ShowOnlyComponents.RemoveAllSwap([C](const TWeakObjectPtr<UPrimitiveComponent>& P) { return !P.IsValid() || P.Get() == C; });
}

void ATipBerg::Sight(float Metres) { if (Mat) Mat->SetVectorParameterValue("Look", FLinearColor(Metres, 1.f, 0.f, 0.f)); }

void ATipBerg::EndPlay(const EEndPlayReason::Type Why)
{
	Volumes.Wait();
	for (auto& F : Flying) F->Task.Wait();
	for (FPieceJob& P : PieceJobs) P.Task.Wait();
	Flying.Reset();
	PieceJobs.Reset();
	Super::EndPlay(Why);
}

void ATipBerg::Load(const tip::Field& F, int32 Seed, tip::BiomeId Biome, std::shared_ptr<const tip::SkinVolume> Hide)
{
	++Loads;
	Field = &F;
	if (!Mat)
	{
		Mat = UMaterialInstanceDynamic::Create(TipAssets::Mat(TEXT("M_Ice")), this);
		Ice->SetMaterial(0, Mat);
	}
	if (!Picture)
	{
		Picture = NewObject<UTextureRenderTarget2D>(this, NAME_None, RF_Transient);
		Picture->RenderTargetFormat = RTF_RGBA16f;
		Picture->ClearColor = FLinearColor(0, 0, 0, 0);
		Picture->bAutoGenerateMips = false;
		Picture->InitAutoFormat(1280, 720);
		Within->TextureTarget = Picture;
	}
	Mat->SetTextureParameterValue("Frozen", Picture);
	Volumes.Load(F);
	Mat->SetTextureParameterValue("Light", Volumes.Light.Get());
	Mat->SetTextureParameterValue("Wet", Volumes.Wet.Get());
	for (int32 i = 0; i < tip::LAYER_COUNT; ++i)
	{
		const tip::BiomeLayer L = tip::layerInfo(Biome, i);
		FLinearColor A = Tip::Hex(L.lit), B = Tip::Hex(L.deep);
		// rose and jade of the first iceberg looked like salmon and neon with real light in them
		if (Biome == (tip::BiomeId)0 && i == 2) { A = Tip::Hex(0x74E2C2); B = Tip::Hex(0x007A68); }
		if (Biome == (tip::BiomeId)0 && i == 4) { A = Tip::Hex(0xFFB3CF); B = Tip::Hex(0xB01A62); }
		A.A = (float)L.glow;
		B.A = (float)L.top;
		Mat->SetVectorParameterValue(*FString::Printf(TEXT("Lit%d"), i), A);
		Mat->SetVectorParameterValue(*FString::Printf(TEXT("Deep%d"), i), B);
	}
	Ice->Clear();
	Skin.reset();
	SkinTask = UE::Tasks::Launch(TEXT("TipSkin"), [Seed, Hide] { return Hide ? Hide : std::shared_ptr<const tip::SkinVolume>(std::make_shared<tip::SkinVolume>(Seed)); });
	Waiting.Reset();
	for (int32 i = 0; i < tip::CHUNKS; ++i) Waiting.Add(i);
	FirstLeft = FirstAll = tip::CHUNKS;
}

float ATipBerg::Progress() const { return 1.f - (float)FirstLeft / FMath::Max(1, FirstAll); }

void ATipBerg::Dirty(const std::vector<int>& L) { for (const int c : L) Waiting.Add(c); }
void ATipBerg::Touched(const std::vector<tip::VoxelBox>& L) { if (Field) for (const tip::VoxelBox& B : L) Volumes.Touched(*Field, B); }
void ATipBerg::Melted(double Lx, double Ly, double Lz, double R, float Heat) { Volumes.Melted(FVector3f((float)Lx, (float)Ly, (float)Lz), (float)R, Heat); }

void ATipBerg::Start()
{
	// the first time everything in a few large helpings, afterwards what has changed, all at once
	const bool bFirst = FirstLeft > 0;
	if (Flying.Num() >= (bFirst ? 4 : 1) || !Waiting.Num()) return;
	TSharedPtr<FBatch, ESPMode::ThreadSafe> B = MakeShared<FBatch, ESPMode::ThreadSafe>();
	B->Load = Loads;
	const int32 Most = bFirst ? 224 : 96;
	for (auto It = Waiting.CreateIterator(); It && (int32)B->Jobs.size() < Most; ++It)
	{
		B->Jobs.push_back(tip::MeshJob::take(*Field, *It));
		It.RemoveCurrent();
	}
	B->Out.SetNum((int32)B->Jobs.size());
	B->Task = UE::Tasks::Launch(TEXT("TipIceMesh"), [P = B.Get(), S = Skin]
	{
		ParallelFor(TEXT("TipIceMesh"), P->Out.Num(), 1, [&](int32 i)
		{
			const tip::MeshJob& J = P->Jobs[(size_t)i];
			P->Out[i] = { J.chunk(), UTipIce::Make(J.run(S.get()), FVector::ZeroVector) };
		});
	}, bFirst ? UE::Tasks::ETaskPriority::Normal : UE::Tasks::ETaskPriority::High);
	Flying.Add(B);
}

void ATipBerg::Step(float Dt, double W, const FVector& Sun)
{
	const FVector Where(-tip::AXIS * 100.0, -tip::AXIS * 100.0, (W - tip::PEAK_Y) * 100.0);
	if (!GetActorLocation().Equals(Where, 0.01)) SetActorLocation(Where);
	UKismetMaterialLibrary::SetVectorParameterValue(this, TipAssets::Globals(), "Berg", FLinearColor((float)Where.X, (float)Where.Y, (float)Where.Z, Field ? 1.f : 0.f));
	if (!Field) { Shines.Reset(); return; }
	Shines.Sort([](const FShine& A, const FShine& B) { return A.C.GetLuminance() * A.R > B.C.GetLuminance() * B.R; });
	const int32 NShine = FMath::Min(8, Shines.Num());
	for (int32 i = 0; i < FMath::Max(NShine, Shone); ++i)
	{
		const FShine S = i < NShine ? Shines[i] : FShine{ FVector3f::ZeroVector, 0.f, FLinearColor::Black };
		Mat->SetVectorParameterValue(*FString::Printf(TEXT("Glow%d"), i), FLinearColor(S.At.X, S.At.Z, S.At.Y, S.R));
		Mat->SetVectorParameterValue(*FString::Printf(TEXT("Hue%d"), i), S.C);
	}
	Shone = NShine;
	Shines.Reset();
	Volumes.Step(Dt, FVector3f((float)Sun.X, (float)Sun.Z, (float)Sun.Y));
	if (!Skin && SkinTask.IsValid() && SkinTask.IsCompleted()) Skin = SkinTask.GetResult();
	for (int32 i = 0; i < Flying.Num();)
	{
		if (!Flying[i]->Task.IsCompleted()) { ++i; continue; }
		if (Flying[i]->Load == Loads)
		{
			Ice->Swap(Flying[i]->Out);
			FirstLeft = FMath::Max(0, FirstLeft - Flying[i]->Out.Num());
		}
		Flying.RemoveAt(i);
	}
	if (Skin) for (int32 i = 0; i < (FirstLeft > 0 ? 4 : 1); ++i) Start();
	for (int32 i = PieceJobs.Num() - 1; i >= 0; --i)
	{
		if (!PieceJobs[i].Task.IsCompleted()) continue;
		if (UTipIce* C = PieceJobs[i].Comp.Get())
		{
			FBox B(ForceInit);
			for (const auto& X : *PieceJobs[i].Out) if (X.Value) B += FBox(X.Value->Middle - X.Value->Half, X.Value->Middle + X.Value->Half);
			if (B.IsValid) C->Span(B);
			C->Swap(*PieceJobs[i].Out);
		}
		PieceJobs.RemoveAtSwap(i);
	}
}

UTipIce* ATipBerg::NewPiece(std::shared_ptr<const tip::Piece> P, const FVector& MiddleLocal)
{
	UTipIce* C = NewObject<UTipIce>(this, NAME_None, RF_Transient);
	C->SetMaterial(0, Mat);
	C->SetUsingAbsoluteLocation(true);
	C->SetUsingAbsoluteRotation(true);
	C->SetCustomPrimitiveDataVector4(0, FVector4(1, MiddleLocal.X * 0.01, MiddleLocal.Y * 0.01, MiddleLocal.Z * 0.01));
	C->RegisterComponent();
	FPieceJob& J = PieceJobs.AddDefaulted_GetRef();
	J.Comp = C;
	J.Out = MakeShared<TArray<TPair<int32, FTipIceChunkRef>>, ESPMode::ThreadSafe>();
	J.Task = UE::Tasks::Launch(TEXT("TipIcePiece"), [O = J.Out, P, S = Skin, MiddleLocal]
	{
		int32 n = 0;
		for (const tip::IceMesh& M : tip::meshPiece(*P, S.get())) O->Add({ n++, UTipIce::Make(M, MiddleLocal) });
	});
	return C;
}
