// A skinned mesh whose bones are placed directly in the space of the component, scale included. No animation blueprint involved.
#pragma once

#include "Components/PoseableMeshComponent.h"
#include "TipSkin.generated.h"

UCLASS()
class TIP_API UTipSkin : public UPoseableMeshComponent
{
	GENERATED_BODY()
public:
	UTipSkin(const FObjectInitializer& Init);
	virtual void RefreshBoneTransforms(FActorComponentTickFunction* TickFunction = nullptr) override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;

	/** One transform per bone, component space */
	TArray<FTransform> Bones;
	/** Half the size of a box around the middle of the component that always holds everything, cm */
	float Reach = 130.f;
	void Show();
};
