#include "DoodleGeomCacheFixStage.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"

ADoodleGeomCacheFixStage::ADoodleGeomCacheFixStage()
{
	PrimaryActorTick.bCanEverTick = false;

	mesh_component_ = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("MeshComponent"));
	RootComponent = mesh_component_;
	mesh_component_->SetMobility(EComponentMobility::Movable);
	mesh_component_->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	mesh_component_->SetCastShadow(false);
	mesh_component_->SetReceivesDecals(false);
	mesh_component_->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
}

void ADoodleGeomCacheFixStage::setup(USkeletalMesh* in_mesh, UAnimSequence* in_anim)
{
	if (mesh_component_ == nullptr || in_mesh == nullptr || in_anim == nullptr)
	{
		return;
	}

	mesh_component_->SetSkeletalMeshAsset(in_mesh);
	mesh_component_->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	mesh_component_->PlayAnimation(in_anim, false);
}

void ADoodleGeomCacheFixStage::seek(const float in_time_seconds)
{
	if (mesh_component_ == nullptr)
	{
		return;
	}

	mesh_component_->SetPosition(in_time_seconds, false);
	mesh_component_->TickPose(0.0F, false);
	mesh_component_->RefreshBoneTransforms(nullptr);
}

USkeletalMeshComponent* ADoodleGeomCacheFixStage::get_mesh_component() const
{
	return mesh_component_;
}
