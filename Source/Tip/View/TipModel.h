// A thing made of a body and parts that move: a tool with its fan, a pump with its beam, the ship with its radar.
// The models are files of their own; Data/sockets.json (written by Art/python/build.py) says where parts sit and where named points are.
#pragma once

#include "Components/StaticMeshComponent.h"
#include "CoreMinimal.h"
#include "TipModel.generated.h"

struct FTipSocket
{
	/** Centimetres, in the space of the model it belongs to */
	FVector At = FVector::ZeroVector;
	/** Direction it faces, or the axis its part turns about */
	FVector To = FVector::ForwardVector;
	/** Mesh of a part that belongs here */
	FString Part;
	TMap<FName, double> Numbers;
	FLinearColor Colour = FLinearColor::White;
	double Number(FName Name, double Or) const { const double* N = Numbers.Find(Name); return N ? *N : Or; }
};

namespace TipSockets
{
	/** All sockets of a model by name; empty if it has none */
	const TMap<FName, FTipSocket>& Of(const FString& Mesh);
	/** Reads the file again */
	void Forget();
}

UCLASS()
class TIP_API UTipModel : public UStaticMeshComponent
{
	GENERATED_BODY()
public:
	UTipModel();

	/** Turns into this model, with all its parts. An empty name hides it */
	void Show(const FString& Mesh);
	const FString& Shown() const { return Name; }

	/** Moves a part away from where it rests: turned about its pivot, then shifted (in the model's space) */
	void Pose(FName Part, const FQuat& Turn, const FVector& Shift = FVector::ZeroVector, const FVector& Scale = FVector::OneVector);
	UStaticMeshComponent* Part(FName Socket) const;
	bool Has(FName Socket) const { return TipSockets::Of(Name).Contains(Socket); }
	const FTipSocket& Socket(FName Socket) const;
	/** In the world */
	FVector Point(FName Socket) const;
	FVector Facing(FName Socket) const;

	/** What M_Prop, M_Glass and their friends read: frost 0..1, daylight 0..1, wetness 0..1, extra glow 0..1 */
	void State(float Frost, float Daylight, float Wet = 0.f, float Glow = 0.f);
	void Tint(const FLinearColor& Colour);
	/** Does something to the body and every part */
	void Each(TFunctionRef<void(UStaticMeshComponent&)> What);
	void Visible(bool bShow);

	struct FPart { FName Name; FTransform Rest; };
	TArray<FPart> Rests;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Parts;

protected:
	virtual void OnComponentDestroyed(bool bHierarchy) override;

private:
	FString Name;
	float States[4] = { 0.f, 1.f, 0.f, 0.f };
	FLinearColor Paint = FLinearColor(1, 1, 1, 0);
	bool bSeen = true;
	void Write();
};
