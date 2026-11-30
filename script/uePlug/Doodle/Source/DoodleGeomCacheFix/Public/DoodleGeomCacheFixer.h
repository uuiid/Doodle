#pragma once

#include "CoreMinimal.h"
#include "DoodleGeomCacheFixTypes.h"

class ADoodleGeomCacheFixStage;

class DOODLEGEOMCACHEFIX_API FDoodleGeomCacheFixer
{
  public:
	static FDoodleGeomCacheFixPreview preview(const FDoodleGeomCacheFixOptions& in_option);

	static FDoodleGeomCacheFixResult run(const FDoodleGeomCacheFixOptions& in_option);

	static TArray<USkeletalMesh*> find_meshes_for_anim(const UAnimSequence* in_anim);

	static TArray<FDoodleGeomCacheFixSectionInfo> list_sections(const USkeletalMesh* in_mesh);

	static FString resolve_abc_path(const UAnimSequence* in_anim, const USkeletalMesh* in_mesh, const int32 in_section_index);

	static FString resolve_default_content_dir(const USkeletalMesh* in_mesh);
};
