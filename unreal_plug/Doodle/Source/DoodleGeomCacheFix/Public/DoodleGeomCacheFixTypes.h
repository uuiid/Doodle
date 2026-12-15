#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectPtr.h"
#include "UObject/SoftObjectPtr.h"

class UAnimSequence;
class USkeletalMesh;
class UGeometryCache;
class UMaterialInterface;

struct FDoodleGeomCacheFixOptions
{
	TObjectPtr<UAnimSequence> anim_sequence_{nullptr};
	TObjectPtr<USkeletalMesh> skeletal_mesh_{nullptr};
	int32 start_frame_{0};
	int32 end_frame_{-1};
	int32 frame_step_{1};
	float smooth_angle_{60.0F};
	FString content_dir_{};
	FString abc_dir_{};
	FString asset_name_{};
	TArray<int32> part_indices_{};
};

struct FDoodleGeomCacheFixPartInfo
{
	int32 part_index_{0};
	FString part_name_{};
	int32 vertex_count_{0};
	TArray<TSoftObjectPtr<UMaterialInterface>> materials_{};
};

struct FDoodleGeomCacheFixPreview
{
	int32 vertex_count_{0};
	int32 triangle_count_{0};
	int32 corner_count_{0};
	int32 zero_normal_count_{0};
	int32 source_normal_disagree_{0};
	double normal_dot_average_{0.0};
	int32 frame_count_{0};
	FString message_{};
	bool ok_{false};
};

struct FDoodleGeomCacheFixResult
{
	TObjectPtr<UGeometryCache> geometry_cache_{nullptr};
	FString abc_path_{};
	int32 frame_count_{0};
	FString message_{};
	bool ok_{false};
};

struct FDoodleGeomCacheFixRemainderOptions
{
	TObjectPtr<USkeletalMesh> skeletal_mesh_{nullptr};
	TArray<int32> part_indices_{};
	FString content_dir_{};
	FString asset_name_{};
};

struct FDoodleGeomCacheFixRemainderResult
{
	TObjectPtr<USkeletalMesh> remainder_mesh_{nullptr};
	int32 removed_triangle_count_{0};
	int32 remaining_triangle_count_{0};
	FString message_{};
	bool ok_{false};
};
