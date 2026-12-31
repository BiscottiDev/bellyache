#include "Anim/TipSkin.h"

#include "Engine/SkinnedAsset.h"

UTipSkin::UTipSkin(const FObjectInitializer& Init) : Super(Init)
{
	PrimaryComponentTick.bCanEverTick = false;
	bCastDynamicShadow = true;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	bReceivesDecals = false;
	VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
}

void UTipSkin::RefreshBoneTransforms(FActorComponentTickFunction*)
{
	const USkinnedAsset* A = GetSkinnedAsset();
	if (!A) return;
	const int32 N = A->GetRefSkeleton().GetNum();
	if (BoneSpaceTransforms.Num() != N && !AllocateTransformData()) return;
	TArray<FTransform>& Out = GetEditableComponentSpaceTransforms();
	if (Out.Num() != N) return;
	if (Bones.Num() == N) Out = Bones;
	else
	{
		// nobody posed it yet: the resting shape
		const TArray<FTransform>& Ref = A->GetRefSkeleton().GetRefBonePose();
		for (int32 i = 0; i < N; ++i) { const int32 Up = A->GetRefSkeleton().GetParentIndex(i); Out[i] = Up >= 0 ? Ref[i] * Out[Up] : Ref[i]; }
	}
	bNeedToFlipSpaceBaseBuffers = true;
	FinalizeBoneTransform();
	UpdateBounds();
	MarkRenderTransformDirty();
	MarkRenderDynamicDataDirty();
}

FBoxSphereBounds UTipSkin::CalcBounds(const FTransform& LocalToWorld) const
{
	return FBoxSphereBounds(FVector(0, 0, 45), FVector(Reach), Reach * 1.3f).TransformBy(LocalToWorld);
}

void UTipSkin::Show() { RefreshBoneTransforms(); }
