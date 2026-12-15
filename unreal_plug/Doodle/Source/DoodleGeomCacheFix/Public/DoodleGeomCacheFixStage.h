#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "DoodleGeomCacheFixStage.generated.h"

class UAnimSequence;
class USkeletalMesh;
class USkeletalMeshComponent;

UCLASS()
class DOODLEGEOMCACHEFIX_API ADoodleGeomCacheFixStage : public AActor
{
	GENERATED_BODY()

  public:
	ADoodleGeomCacheFixStage();

	void setup(USkeletalMesh* in_mesh, UAnimSequence* in_anim);

	void seek(const float in_time_seconds);

	USkeletalMeshComponent* get_mesh_component() const;

  private:
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> mesh_component_{nullptr};
};
