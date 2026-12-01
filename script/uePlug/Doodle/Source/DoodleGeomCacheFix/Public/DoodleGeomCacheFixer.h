#pragma once

#include "CoreMinimal.h"
#include "DoodleGeomCacheFixTypes.h"

class ADoodleGeomCacheFixStage;
class UWorld;

class DOODLEGEOMCACHEFIX_API FDoodleGeomCacheFixer
{
  public:
	static FDoodleGeomCacheFixPreview preview(const FDoodleGeomCacheFixOptions& in_option);

	static FDoodleGeomCacheFixResult run(const FDoodleGeomCacheFixOptions& in_option);

	static FDoodleGeomCacheFixRemainderResult create_remainder_mesh(const FDoodleGeomCacheFixRemainderOptions& in_option);

	static TArray<USkeletalMesh*> find_meshes_for_anim(const UAnimSequence* in_anim);

	static bool has_import_point_index(const USkeletalMesh* in_mesh);

	static bool has_mesh_to_import_vertex_map(const USkeletalMesh* in_mesh);

	static TArray<FDoodleGeomCacheFixPartInfo> list_parts(const USkeletalMesh* in_mesh);

	static FString resolve_abc_path(const UAnimSequence* in_anim, const USkeletalMesh* in_mesh, const FString& in_part_name);

	static FString resolve_default_content_dir(const USkeletalMesh* in_mesh);
};
