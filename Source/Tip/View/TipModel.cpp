#include "View/TipModel.h"

#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Tip.h"
#include "View/TipAssets.h"

namespace
{
	TMap<FString, TMap<FName, FTipSocket>> AllSockets;
	bool bSocketsRead = false;

	FVector ReadVector(const TArray<TSharedPtr<FJsonValue>>& A) { return A.Num() == 3 ? FVector(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber()) : FVector::ZeroVector; }

	void ReadSockets()
	{
		bSocketsRead = true;
		AllSockets.Reset();
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *TipAssets::File(TEXT("Data/sockets.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
		{
			UE_LOG(LogTip, Warning, TEXT("No Data/sockets.json"));
			return;
		}
		for (const auto& M : Root->Values)
		{
			TMap<FName, FTipSocket>& Out = AllSockets.Add(FString(M.Key));
			for (const auto& S : M.Value->AsObject()->Values)
			{
				FTipSocket& K = Out.Add(FName(*FString(S.Key)));
				for (const auto& F : S.Value->AsObject()->Values)
				{
					const FString Key(F.Key);
					if (Key == TEXT("at")) K.At = ReadVector(F.Value->AsArray()) * 100.0;
					else if (Key == TEXT("to")) K.To = ReadVector(F.Value->AsArray()).GetSafeNormal();
					else if (Key == TEXT("axis") && F.Value->Type == EJson::Array) K.To = ReadVector(F.Value->AsArray()).GetSafeNormal();
					else if (Key == TEXT("part")) K.Part = F.Value->AsString();
					else if (F.Value->Type == EJson::Number) K.Numbers.Add(FName(*Key), F.Value->AsNumber());
					else if (F.Value->Type == EJson::String && F.Value->AsString().StartsWith(TEXT("#"))) K.Colour = FLinearColor::FromSRGBColor(FColor::FromHex(F.Value->AsString()));
				}
			}
		}
	}
}

const TMap<FName, FTipSocket>& TipSockets::Of(const FString& Mesh)
{
	static const TMap<FName, FTipSocket> None;
	if (!bSocketsRead) ReadSockets();
	const TMap<FName, FTipSocket>* M = AllSockets.Find(Mesh);
	return M ? *M : None;
}

void TipSockets::Forget() { bSocketsRead = false; }

UTipModel::UTipModel()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	bUseAttachParentBound = false;
}

void UTipModel::Show(const FString& Mesh)
{
	if (Mesh == Name) return;
	Name = Mesh;
	for (UStaticMeshComponent* P : Parts) if (P) P->DestroyComponent();
	Parts.Reset();
	Rests.Reset();
	UStaticMesh* M = Name.IsEmpty() ? nullptr : TipAssets::Mesh(Name);
	SetStaticMesh(M);
	if (M)
	{
		for (const auto& S : TipSockets::Of(Name))
		{
			if (S.Value.Part.IsEmpty()) continue;
			UStaticMesh* PM = TipAssets::Mesh(S.Value.Part);
			if (!PM) continue;
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
			C->SetStaticMesh(PM);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetupAttachment(this);
			C->SetCastShadow(CastShadow);
			C->SetFirstPersonPrimitiveType(FirstPersonPrimitiveType);
			C->SetMobility(Mobility);
			C->SetRelativeLocation(S.Value.At);
			C->RegisterComponent();
			Parts.Add(C);
			Rests.Add({ S.Key, FTransform(S.Value.At) });
		}
	}
	Write();
	Visible(bSeen);
}

UStaticMeshComponent* UTipModel::Part(FName Socket) const
{
	for (int32 i = 0; i < Rests.Num(); ++i) if (Rests[i].Name == Socket) return Parts[i];
	return nullptr;
}

void UTipModel::Pose(FName Socket, const FQuat& Turn, const FVector& Shift, const FVector& Scale)
{
	for (int32 i = 0; i < Rests.Num(); ++i)
	{
		if (Rests[i].Name != Socket || !Parts[i]) continue;
		Parts[i]->SetRelativeTransform(FTransform(Turn, Rests[i].Rest.GetTranslation() + Shift, Scale));
		return;
	}
}

const FTipSocket& UTipModel::Socket(FName Socket) const
{
	static const FTipSocket None;
	const FTipSocket* S = TipSockets::Of(Name).Find(Socket);
	return S ? *S : None;
}

FVector UTipModel::Point(FName S) const { return GetComponentTransform().TransformPosition(Socket(S).At); }
FVector UTipModel::Facing(FName S) const { return GetComponentTransform().TransformVectorNoScale(Socket(S).To); }

void UTipModel::Each(TFunctionRef<void(UStaticMeshComponent&)> What)
{
	What(*this);
	for (UStaticMeshComponent* P : Parts) if (P) What(*P);
}

void UTipModel::Visible(bool bShow)
{
	bSeen = bShow;
	Each([&](UStaticMeshComponent& C) { C.SetVisibility(bShow && C.GetStaticMesh() != nullptr); });
}

void UTipModel::State(float Frost, float Daylight, float Wet, float Glow)
{
	const float N[4] = { Frost, Daylight, Wet, Glow };
	bool bNew = false;
	for (int32 i = 0; i < 4; ++i) if (FMath::Abs(N[i] - States[i]) > 0.004f) { States[i] = N[i]; bNew = true; }
	if (bNew) Write();
}

void UTipModel::Tint(const FLinearColor& Colour)
{
	if (Paint == Colour) return;
	Paint = Colour;
	Write();
}

void UTipModel::Write()
{
	Each([this](UStaticMeshComponent& C)
	{
		C.SetCustomPrimitiveDataVector4(0, FVector4(States[0], States[1], States[2], States[3]));
		C.SetCustomPrimitiveDataVector4(4, FVector4(Paint.R, Paint.G, Paint.B, Paint.A));
	});
}

void UTipModel::OnComponentDestroyed(bool bHierarchy)
{
	for (UStaticMeshComponent* P : Parts) if (P) P->DestroyComponent();
	Parts.Reset();
	Super::OnComponentDestroyed(bHierarchy);
}
