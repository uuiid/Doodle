#include "DoodleGeomCacheFixer.h"

#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "AssetImportTask.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "AssetToolsModule.h"
#include "AbcImportSettings.h"
#include "AlembicImportFactory.h"
#include "BoneWeights.h"
#include "Components/SkeletalMeshComponent.h"
#include "DoodleGeomCacheFixLog.h"
#include "DoodleGeomCacheFixStage.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/Package.h"
#include "LODUtilities.h"
#include "Interfaces/ITargetPlatformManagerModule.h"
#include "Misc/ScopedSlowTask.h"
#include "MeshDescription.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"
#include "SkeletalMeshAttributes.h"
#include "Engine/World.h"
#include "GeometryCache.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "SkeletalMeshTypes.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include "Windows/AllowWindowsPlatformAtomics.h"
#undef min
#undef max
#endif

#include <Alembic/Abc/All.h>
#include <Alembic/Abc/OArchive.h>
#include <Alembic/AbcCoreOgawa/All.h>
#include <Alembic/AbcGeom/OPolyMesh.h>
#include <Alembic/Util/All.h>

#if PLATFORM_WINDOWS
#include "Windows/HideWindowsPlatformAtomics.h"
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace {
constexpr int32 k_lod_index_{0};
constexpr double k_alembic_ticks_per_second_{1000000000000.0};

struct frame_mesh_t {
	TArray<FVector3f> positions_{};
	TArray<FVector3f> normals_{};
	TArray<FVector2f> uvs_{};
	TArray<int32> indices_{};
	TArray<int32> face_counts_{};
	int32 zero_normal_count_{0};
	int32 disagree_count_{0};
	double dot_sum_{0.0};
	int32 dot_count_{0};
};

struct mesh_topology_t {
	TArray<int32> indices_{};
	TArray<int32> face_counts_{};
	TArray<FVector2f> corner_uvs_{};
	TArray<FVector3f> vertex_normals_{};
	int32 vertex_count_{0};
	bool valid_{false};
};

struct part_range_t {
	FString name_{};
	int32 offset_{0};
	int32 count_{0};
};

bool has_import_point_index_internal(const USkeletalMesh* in_mesh)
{
	if (in_mesh == nullptr)
	{
		return false;
	}

	FMeshDescription* const l_description{in_mesh->GetMeshDescription(k_lod_index_)};
	if (l_description == nullptr)
	{
		return false;
	}

	TAttributesSet<FVertexID> const& l_vertex_attributes{l_description->VertexAttributes()};
	return l_vertex_attributes.HasAttribute(MeshAttribute::Vertex::ImportPointIndex);
}

bool has_mesh_to_import_vertex_map_internal(const USkeletalMesh* in_mesh)
{
	if (in_mesh == nullptr)
	{
		return false;
	}

	FSkeletalMeshModel* const l_model{in_mesh->GetImportedModel()};
	if (l_model == nullptr || !l_model->LODModels.IsValidIndex(k_lod_index_))
	{
		return false;
	}

	return l_model->LODModels[k_lod_index_].MeshToImportVertexMap.Num() > 0;
}

TArray<int32> build_mesh_vertex_map(const USkeletalMesh* in_mesh)
{
	TArray<int32> l_result{};

	if (in_mesh == nullptr)
	{
		return l_result;
	}

	FSkeletalMeshModel* const l_model{in_mesh->GetImportedModel()};
	if (l_model == nullptr || !l_model->LODModels.IsValidIndex(k_lod_index_))
	{
		return l_result;
	}

	const FSkeletalMeshLODModel& l_lod_model{l_model->LODModels[k_lod_index_]};
	const TArray<int32>& l_import_map{l_lod_model.MeshToImportVertexMap};

	if (l_import_map.Num() == 0)
	{
		return l_result;
	}

	l_result = l_import_map;
	return l_result;
}

TArray<part_range_t> read_part_ranges(const USkeletalMesh* in_mesh)
{
	TArray<part_range_t> l_result{};
	if (in_mesh == nullptr)
	{
		return l_result;
	}

	FMeshDescription* const l_description{in_mesh->GetMeshDescription(k_lod_index_)};
	if (l_description == nullptr)
	{
		return l_result;
	}

	FSkeletalMeshAttributes l_attributes{*l_description};

	TArray<FSourceGeometryPartID> l_part_ids{};
	for (const FSourceGeometryPartID l_part_id : l_attributes.SourceGeometryParts().GetElementIDs())
	{
		l_part_ids.Add(l_part_id);
	}

	const auto l_names{l_attributes.GetSourceGeometryPartNames()};
	const auto l_offsets{l_attributes.GetSourceGeometryPartVertexOffsetAndCounts()};

	for (int32 l_index{0}; l_index < l_part_ids.Num(); ++l_index)
	{
		const FSourceGeometryPartID l_part_id{l_part_ids[l_index]};
		const auto l_offset{l_offsets[l_part_id]};

		part_range_t l_range{};
		l_range.name_ = l_names[l_part_id].ToString();
		l_range.offset_ = l_offset.Num() > 0 ? l_offset[0] : 0;
		l_range.count_ = l_offset.Num() > 1 ? l_offset[1] : 0;

		if (l_range.count_ <= 0 || l_range.offset_ < 0)
		{
			continue;
		}

		l_result.Add(MoveTemp(l_range));
	}

	return l_result;
}

TArray<int32> find_triangles_for_part(
	const mesh_topology_t& in_topology,
	const TArray<int32>& in_mesh_to_part,
	const int32 in_part_offset,
	const int32 in_part_count
)
{
	TArray<int32> l_triangles{};
	const int32 l_part_end{in_part_offset + in_part_count};
	const int32 l_triangle_count{in_topology.face_counts_.Num()};

	for (int32 l_tri{0}; l_tri < l_triangle_count; ++l_tri)
	{
		bool l_all_inside{true};
		for (int32 l_corner{0}; l_corner < 3 && l_all_inside; ++l_corner)
		{
			const int32 l_vi{in_topology.indices_[l_tri * 3 + l_corner]};
			if (!in_mesh_to_part.IsValidIndex(l_vi))
			{
				l_all_inside = false;
				break;
			}
			const int32 l_mesh_vertex{in_mesh_to_part[l_vi]};
			if (l_mesh_vertex < in_part_offset || l_mesh_vertex >= l_part_end)
			{
				l_all_inside = false;
			}
		}
		if (l_all_inside)
		{
			l_triangles.Add(l_tri);
		}
	}

	return l_triangles;
}

TArray<FVector3f> compute_skinned_positions(
	const USkeletalMeshComponent* in_component,
	const FSkeletalMeshLODRenderData& in_lod_data,
	const TArray<FMatrix44f>& in_ref_to_local
)
{
	TArray<FVector3f> l_positions{};
	const FPositionVertexBuffer& l_position_buffer{in_lod_data.StaticVertexBuffers.PositionVertexBuffer};
	l_positions.SetNum(l_position_buffer.GetNumVertices());
	for (FVector3f& l_pos : l_positions)
	{
		l_pos = FVector3f::ZeroVector;
	}

	const FSkinWeightVertexBuffer& l_weight_buffer{in_lod_data.SkinWeightVertexBuffer};
	const int32 l_max_influences{static_cast<int32>(l_weight_buffer.GetMaxBoneInfluences())};

	for (const FSkelMeshRenderSection& l_section : in_lod_data.RenderSections)
	{
		const int32 l_base{static_cast<int32>(l_section.GetVertexBufferIndex())};
		const int32 l_num{static_cast<int32>(l_section.NumVertices)};

		for (int32 l_local{0}; l_local < l_num; ++l_local)
		{
			const int32 l_buffer_index{l_base + l_local};
			if (!l_positions.IsValidIndex(l_buffer_index))
			{
				continue;
			}

			const FVector3f l_origin{l_position_buffer.VertexPosition(l_buffer_index)};
			FVector3f l_accumulated{FVector3f::ZeroVector};

			for (int32 l_influence{0}; l_influence < l_max_influences; ++l_influence)
			{
				const int32 l_bone_map_index{
					static_cast<int32>(l_weight_buffer.GetBoneIndex(l_buffer_index, l_influence))
				};
				if (!l_section.BoneMap.IsValidIndex(l_bone_map_index))
				{
					continue;
				}

				const int32 l_mesh_bone_index{static_cast<int32>(l_section.BoneMap[l_bone_map_index])};
				if (!in_ref_to_local.IsValidIndex(l_mesh_bone_index))
				{
					continue;
				}

				const float l_weight{
					static_cast<float>(l_weight_buffer.GetBoneWeight(l_buffer_index, l_influence))
					* UE::AnimationCore::InvMaxRawBoneWeightFloat
				};
				if (l_weight <= 0.0F)
				{
					continue;
				}

				l_accumulated += in_ref_to_local[l_mesh_bone_index].TransformPosition(l_origin) * l_weight;
			}

			l_positions[l_buffer_index] = l_accumulated;
		}
	}

	const FTransform l_component_transform{in_component->GetComponentTransform()};
	for (FVector3f& l_pos : l_positions)
	{
		const FVector l_world{l_component_transform.TransformPosition(FVector(l_pos))};
		l_pos = FVector3f(l_world.X, l_world.Y, l_world.Z);
	}

	return l_positions;
}

TArray<FVector3f> compute_skinned_positions_from_stage(
	USkeletalMeshComponent* in_component,
	const FSkeletalMeshLODRenderData& in_lod_data
)
{
	TArray<FMatrix44f> l_ref_to_local{};
	in_component->GetCurrentRefToLocalMatrices(l_ref_to_local, k_lod_index_);
	if (l_ref_to_local.Num() == 0)
	{
		return {};
	}

	return compute_skinned_positions(in_component, in_lod_data, l_ref_to_local);
}

mesh_topology_t read_topology(
	const USkeletalMeshComponent* in_component,
	const FSkeletalMeshLODRenderData& in_lod_data,
	const TArray<int32>& in_mesh_vertex_map,
	const TArray<part_range_t>& in_parts,
	const TArray<int32>& in_part_indices
)
{
	mesh_topology_t l_topology{};

	const FStaticMeshVertexBuffer& l_vertex_buffer{in_lod_data.StaticVertexBuffers.StaticMeshVertexBuffer};
	l_topology.vertex_count_ = static_cast<int32>(l_vertex_buffer.GetNumVertices());

	const FRawStaticIndexBuffer16or32Interface* const l_index_buffer{
		in_lod_data.MultiSizeIndexContainer.GetIndexBuffer()
	};
	if (l_index_buffer == nullptr)
	{
		return l_topology;
	}

	TArray<int32> l_global_indices{};
	for (int32 l_section_index{0}; l_section_index < in_lod_data.RenderSections.Num(); ++l_section_index)
	{
		const FSkelMeshRenderSection& l_section{in_lod_data.RenderSections[l_section_index]};
		const int32 l_first{static_cast<int32>(l_section.BaseIndex)};
		const int32 l_tri_count{static_cast<int32>(l_section.NumTriangles)};

		for (int32 l_tri{0}; l_tri < l_tri_count; ++l_tri)
		{
			const int32 l_base{l_first + l_tri * 3};
			if (l_base + 2 >= l_index_buffer->Num())
			{
				continue;
			}
			l_global_indices.Add(static_cast<int32>(l_index_buffer->Get(l_base + 0)));
			l_global_indices.Add(static_cast<int32>(l_index_buffer->Get(l_base + 1)));
			l_global_indices.Add(static_cast<int32>(l_index_buffer->Get(l_base + 2)));
		}
	}

	mesh_topology_t l_full_topology{};
	l_full_topology.indices_ = l_global_indices;
	l_full_topology.face_counts_.SetNum(l_global_indices.Num() / 3);
	for (int32& l_count : l_full_topology.face_counts_)
	{
		l_count = 3;
	}

	TSet<int32> l_allowed{};
	if (in_part_indices.Num() > 0 && in_parts.Num() > 0)
	{
		for (const int32 l_part_index : in_part_indices)
		{
			if (!in_parts.IsValidIndex(l_part_index))
			{
				continue;
			}
			const part_range_t& l_part{in_parts[l_part_index]};
			for (const int32 l_tri :
				 find_triangles_for_part(l_full_topology, in_mesh_vertex_map, l_part.offset_, l_part.count_))
			{
				l_allowed.Add(l_tri);
			}
		}
	}

	const int32 l_total_triangles{l_global_indices.Num() / 3};
	for (int32 l_tri{0}; l_tri < l_total_triangles; ++l_tri)
	{
		if (l_allowed.Num() > 0 && !l_allowed.Contains(l_tri))
		{
			continue;
		}
		l_topology.indices_.Add(l_global_indices[l_tri * 3 + 0]);
		l_topology.indices_.Add(l_global_indices[l_tri * 3 + 1]);
		l_topology.indices_.Add(l_global_indices[l_tri * 3 + 2]);
		l_topology.face_counts_.Add(3);
	}

	const FTransform l_component_transform{in_component->GetComponentTransform()};
	l_topology.vertex_normals_.SetNum(l_topology.vertex_count_);
	for (int32 l_index{0}; l_index < l_topology.vertex_count_; ++l_index)
	{
		const FVector l_local_normal{l_vertex_buffer.VertexTangentZ(l_index)};
		const FVector l_world_normal{l_component_transform.TransformVectorNoScale(l_local_normal).GetSafeNormal()};
		l_topology.vertex_normals_[l_index] = FVector3f(l_world_normal.X, l_world_normal.Y, l_world_normal.Z);
	}

	l_topology.corner_uvs_.SetNum(l_topology.indices_.Num());
	for (int32 l_corner_index{0}; l_corner_index < l_topology.indices_.Num(); ++l_corner_index)
	{
		const int32 l_vi{l_topology.indices_[l_corner_index]};
		l_topology.corner_uvs_[l_corner_index] =
			l_vi >= 0 && l_vi < l_topology.vertex_count_ ? FVector2f(l_vertex_buffer.GetVertexUV(l_vi, 0))
														 : FVector2f(0.0F, 0.0F);
	}

	l_topology.valid_ = l_topology.face_counts_.Num() > 0;
	return l_topology;
}

TArray<FVector3f> rebuild_normals(const mesh_topology_t& in_topology, const TArray<FVector3f>& in_positions, const float in_smooth_angle)
{
	const int32 l_triangle_count{in_topology.face_counts_.Num()};
	const float l_smooth_cos{FMath::Cos(FMath::DegreesToRadians(in_smooth_angle))};

	TArray<FVector3f> l_face_normals{};
	l_face_normals.SetNum(l_triangle_count);

	for (int32 l_tri{0}; l_tri < l_triangle_count; ++l_tri)
	{
		const int32 l_i0{in_topology.indices_[l_tri * 3 + 0]};
		const int32 l_i1{in_topology.indices_[l_tri * 3 + 1]};
		const int32 l_i2{in_topology.indices_[l_tri * 3 + 2]};
		if (!in_positions.IsValidIndex(l_i0) || !in_positions.IsValidIndex(l_i1) || !in_positions.IsValidIndex(l_i2))
		{
			continue;
		}

		const FVector3f l_cross{FVector3f::CrossProduct(
			in_positions[l_i2] - in_positions[l_i0],
			in_positions[l_i1] - in_positions[l_i0]
		)};
		l_face_normals[l_tri] = l_cross.GetSafeNormal();
	}

	for (int32 l_tri{0}; l_tri < l_triangle_count; ++l_tri)
	{
		if (!l_face_normals[l_tri].IsNearlyZero())
		{
			continue;
		}
		for (int32 l_corner{0}; l_corner < 3 && l_face_normals[l_tri].IsNearlyZero(); ++l_corner)
		{
			const int32 l_vi{in_topology.indices_[l_tri * 3 + l_corner]};
			if (in_topology.vertex_normals_.IsValidIndex(l_vi) && !in_topology.vertex_normals_[l_vi].IsNearlyZero())
			{
				l_face_normals[l_tri] = in_topology.vertex_normals_[l_vi];
			}
		}
	}

	TArray<TArray<int32>> l_vertex_faces{};
	l_vertex_faces.SetNum(in_positions.Num());
	for (int32 l_tri{0}; l_tri < l_triangle_count; ++l_tri)
	{
		for (int32 l_corner{0}; l_corner < 3; ++l_corner)
		{
			const int32 l_vi{in_topology.indices_[l_tri * 3 + l_corner]};
			if (l_vertex_faces.IsValidIndex(l_vi))
			{
				l_vertex_faces[l_vi].AddUnique(l_tri);
			}
		}
	}

	TArray<FVector3f> l_result{};
	l_result.SetNum(in_topology.indices_.Num());

	for (int32 l_tri{0}; l_tri < l_triangle_count; ++l_tri)
	{
		for (int32 l_corner{0}; l_corner < 3; ++l_corner)
		{
			const int32 l_corner_index{l_tri * 3 + l_corner};
			const int32 l_vi{in_topology.indices_[l_corner_index]};

			FVector3f l_normal{l_face_normals[l_tri]};
			if (l_vertex_faces.IsValidIndex(l_vi) && l_vertex_faces[l_vi].Num() > 1)
			{
				FVector3f l_sum{FVector3f::ZeroVector};
				for (const int32 l_neighbor : l_vertex_faces[l_vi])
				{
					if (l_face_normals[l_neighbor].IsNearlyZero())
					{
						continue;
					}
					if (FVector3f::DotProduct(l_face_normals[l_tri], l_face_normals[l_neighbor]) >= l_smooth_cos)
					{
						l_sum += l_face_normals[l_neighbor];
					}
				}
				if (!l_sum.IsNearlyZero())
				{
					l_normal = l_sum.GetSafeNormal();
				}
			}

			if (l_normal.IsNearlyZero())
			{
				if (in_topology.vertex_normals_.IsValidIndex(l_vi) && !in_topology.vertex_normals_[l_vi].IsNearlyZero())
				{
					l_normal = in_topology.vertex_normals_[l_vi];
				}
				else
				{
					l_normal = FVector3f(0.0F, 0.0F, 1.0F);
				}
			}

			l_result[l_corner_index] = l_normal;
		}
	}

	return l_result;
}

frame_mesh_t sample_frame(
	const USkeletalMeshComponent* in_component,
	const FSkeletalMeshLODRenderData& in_lod_data,
	const mesh_topology_t& in_topology,
	const float in_smooth_angle
)
{
	frame_mesh_t l_frame{};
	l_frame.indices_ = in_topology.indices_;
	l_frame.face_counts_ = in_topology.face_counts_;
	l_frame.uvs_ = in_topology.corner_uvs_;

	TArray<FMatrix44f> l_ref_to_local{};
	const_cast<USkeletalMeshComponent*>(in_component)->GetCurrentRefToLocalMatrices(l_ref_to_local, k_lod_index_);
	if (l_ref_to_local.Num() == 0)
	{
		return l_frame;
	}

	l_frame.positions_ = compute_skinned_positions(in_component, in_lod_data, l_ref_to_local);
	if (l_frame.positions_.Num() == 0)
	{
		return l_frame;
	}

	l_frame.normals_ = rebuild_normals(in_topology, l_frame.positions_, in_smooth_angle);

	for (int32 l_corner_index{0}; l_corner_index < l_frame.normals_.Num(); ++l_corner_index)
	{
		const FVector3f& l_normal{l_frame.normals_[l_corner_index]};
		if (l_normal.IsNearlyZero())
		{
			++l_frame.zero_normal_count_;
			continue;
		}

		const int32 l_vi{in_topology.indices_.IsValidIndex(l_corner_index) ? in_topology.indices_[l_corner_index] : -1};
		if (!in_topology.vertex_normals_.IsValidIndex(l_vi))
		{
			continue;
		}

		const float l_dot{FVector3f::DotProduct(l_normal, in_topology.vertex_normals_[l_vi])};
		l_frame.dot_sum_ += l_dot;
		++l_frame.dot_count_;
		if (l_dot <= 0.0F)
		{
			++l_frame.disagree_count_;
		}
	}

	return l_frame;
}

bool resolve_render_data(const USkeletalMesh* in_mesh, FSkeletalMeshRenderData*& out_render_data)
{
	out_render_data = in_mesh != nullptr ? in_mesh->GetResourceForRendering() : nullptr;
	return out_render_data != nullptr && out_render_data->LODRenderData.IsValidIndex(k_lod_index_);
}

FString make_safe_name(const FString& in_value)
{
	FString l_result{in_value};
	const FString l_invalid{TEXT("\\/:*?\"<>| .")};
	for (int32 l_index{0}; l_index < l_invalid.Len(); ++l_index)
	{
		l_result.ReplaceCharInline(l_invalid[l_index], TEXT('_'));
	}
	return l_result;
}

std::vector<Alembic::Abc::V3f> to_abc_vectors(const TArray<FVector3f>& in_values)
{
	std::vector<Alembic::Abc::V3f> l_result{};
	l_result.reserve(in_values.Num());
	for (const FVector3f& l_value : in_values)
	{
		l_result.emplace_back(l_value.X, l_value.Y, l_value.Z);
	}
	return l_result;
}

std::vector<Alembic::Abc::V2f> to_abc_uvs(const TArray<FVector2f>& in_values)
{
	std::vector<Alembic::Abc::V2f> l_result{};
	l_result.reserve(in_values.Num());
	for (const FVector2f& l_value : in_values)
	{
		l_result.emplace_back(l_value.X, l_value.Y);
	}
	return l_result;
}

std::vector<Alembic::Util::int32_t> to_abc_indices(const TArray<int32>& in_values)
{
	std::vector<Alembic::Util::int32_t> l_result{};
	l_result.reserve(in_values.Num());
	for (const int32 l_value : in_values)
	{
		l_result.push_back(static_cast<Alembic::Util::int32_t>(l_value));
	}
	return l_result;
}

bool write_abc_multi_frame(
	const FString& in_path,
	const mesh_topology_t& in_topology,
	const TArray<frame_mesh_t>& in_frames,
	const double in_frame_rate
)
{
	const FString l_dir{FPaths::GetPath(in_path)};
	if (!l_dir.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*l_dir, true);
	}
	if (IFileManager::Get().FileExists(*in_path))
	{
		IFileManager::Get().Delete(*in_path, false, true, true);
	}

	Alembic::Abc::OArchive l_archive{Alembic::AbcCoreOgawa::WriteArchive(), TCHAR_TO_UTF8(*in_path)};
	if (!l_archive.valid())
	{
		return false;
	}

	Alembic::AbcGeom::OPolyMesh l_mesh{l_archive.getTop(), "face_mesh"};

	const double l_time_per_frame{in_frame_rate > 0.0 ? 1.0 / in_frame_rate : 1.0 / 25.0};
	Alembic::Abc::TimeSampling l_time_sampling{l_time_per_frame, 0.0};
	const uint32_t l_time_sampling_index{l_archive.addTimeSampling(l_time_sampling)};
	l_mesh.getSchema().setTimeSampling(l_time_sampling_index);

	const std::vector<Alembic::Util::int32_t> l_indices{to_abc_indices(in_topology.indices_)};
	const std::vector<Alembic::Util::int32_t> l_counts{to_abc_indices(in_topology.face_counts_)};
	const std::vector<Alembic::Abc::V2f> l_uvs{to_abc_uvs(in_topology.corner_uvs_)};

	for (int32 l_frame_index{0}; l_frame_index < in_frames.Num(); ++l_frame_index)
	{
		const frame_mesh_t& l_frame{in_frames[l_frame_index]};
		if (l_frame.positions_.Num() == 0 || l_frame.normals_.Num() == 0)
		{
			continue;
		}

		const std::vector<Alembic::Abc::V3f> l_points{to_abc_vectors(l_frame.positions_)};
		const std::vector<Alembic::Abc::V3f> l_normals{to_abc_vectors(l_frame.normals_)};

		Alembic::AbcGeom::ON3fGeomParam::Sample l_normal_sample{};
		l_normal_sample.setScope(Alembic::AbcGeom::kFacevaryingScope);
		l_normal_sample.setVals(Alembic::Abc::N3fArraySample(l_normals));

		Alembic::AbcGeom::OV2fGeomParam::Sample l_uv_sample{};
		l_uv_sample.setScope(Alembic::AbcGeom::kFacevaryingScope);
		l_uv_sample.setVals(Alembic::Abc::V2fArraySample(l_uvs));

		Alembic::AbcGeom::OPolyMeshSchema::Sample l_sample{
			Alembic::Abc::P3fArraySample(l_points),
			Alembic::Abc::Int32ArraySample(l_indices),
			Alembic::Abc::Int32ArraySample(l_counts),
			l_uv_sample,
			l_normal_sample
		};

		l_mesh.getSchema().set(l_sample);
	}

	return true;
}

UGeometryCache* import_abc(const FString& in_abc, const FString& in_content_dir, const int32 in_frame_count)
{
	UAssetImportTask* const l_task{NewObject<UAssetImportTask>()};
	l_task->bAutomated = true;
	l_task->Filename = in_abc;
	l_task->DestinationPath = in_content_dir;
	l_task->bReplaceExisting = true;
	l_task->bSave = true;

	UAlembicImportFactory* const l_factory{NewObject<UAlembicImportFactory>(l_task)};
	l_task->Factory = l_factory;

	UAbcImportSettings* const l_settings{NewObject<UAbcImportSettings>(l_task)};
	l_factory->ImportSettings = l_settings;

	l_settings->ImportType = EAlembicImportType::GeometryCache;
	l_settings->ConversionSettings.bFlipV = false;
	l_settings->ConversionSettings.Scale = FVector(1.0, 1.0, 1.0);
	l_settings->ConversionSettings.Rotation = FVector(0.0, 0.0, 0.0);
	l_settings->MaterialSettings.bFindMaterials = true;
	l_settings->GeometryCacheSettings.bFlattenTracks = true;
	l_settings->GeometryCacheSettings.CompressedTextureCoordinatesNumberOfBits = 24;
	l_settings->SamplingSettings.bSkipEmpty = false;
	l_settings->SamplingSettings.FrameStart = 0;
	l_settings->SamplingSettings.FrameEnd = FMath::Max(0, in_frame_count - 1);
	l_settings->SamplingSettings.FrameSteps = 1;

	l_factory->SetAssetImportTask(l_task);

	IAssetTools& l_asset_tools{FModuleManager::GetModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get()};
	l_asset_tools.ImportAssetTasks({l_task});

	if (l_task->GetObjects().Num() == 0)
	{
		return nullptr;
	}
	return Cast<UGeometryCache>(l_task->GetObjects()[0]);
}

ADoodleGeomCacheFixStage* spawn_stage(UWorld* in_world, USkeletalMesh* in_mesh, UAnimSequence* in_anim)
{
	if (in_world == nullptr)
	{
		return nullptr;
	}

	FActorSpawnParameters l_params{};
	l_params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	l_params.ObjectFlags |= RF_Transient;

	ADoodleGeomCacheFixStage* const l_stage{
		in_world->SpawnActor<ADoodleGeomCacheFixStage>(ADoodleGeomCacheFixStage::StaticClass(), FTransform::Identity, l_params)
	};
	if (l_stage == nullptr)
	{
		return nullptr;
	}

	l_stage->setup(in_mesh, in_anim);
	return l_stage;
}

TStrongObjectPtr<UWorld> create_temp_world()
{
	if (GEditor == nullptr || GEngine == nullptr)
	{
		return nullptr;
	}

	UPackage* const l_package{CreatePackage(
		*FString::Printf(TEXT("/Temp/DoodleGeomCacheFixStage_%llu"), GFrameCounter)
	)};
	if (l_package == nullptr)
	{
		return nullptr;
	}
	l_package->SetFlags(RF_Transient);

	UWorld* const l_world{UWorld::CreateWorld(
		EWorldType::Editor,
		false,
		NAME_None,
		l_package,
		true,
		ERHIFeatureLevel::Num,
		nullptr
	)};
	if (l_world == nullptr)
	{
		return nullptr;
	}

	FWorldContext& l_context{GEngine->CreateNewWorldContext(EWorldType::Editor)};
	l_context.SetCurrentWorld(l_world);

	return TStrongObjectPtr<UWorld>{l_world};
}

void destroy_temp_world(TStrongObjectPtr<UWorld>& in_world)
{
	if (!in_world.IsValid())
	{
		return;
	}

	UWorld* const l_world{in_world.Get()};
	l_world->DestroyWorld(false);
	GEngine->DestroyWorldContext(l_world);
	in_world.Reset();
}
}

TArray<USkeletalMesh*> FDoodleGeomCacheFixer::find_meshes_for_anim(const UAnimSequence* in_anim)
{
	TArray<USkeletalMesh*> l_result{};
	if (in_anim == nullptr || in_anim->GetSkeleton() == nullptr)
	{
		return l_result;
	}

	const FAssetRegistryModule& l_registry_module{
		FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"))
	};
	const IAssetRegistry& l_registry{l_registry_module.Get()};

	FARFilter l_filter{};
	l_filter.ClassPaths.Add(USkeletalMesh::StaticClass()->GetClassPathName());
	l_filter.bRecursiveClasses = true;

	TArray<FAssetData> l_assets{};
	l_registry.GetAssets(l_filter, l_assets);

	const FName l_skeleton_name{in_anim->GetSkeleton()->GetFName()};
	for (const FAssetData& l_asset : l_assets)
	{
		FAssetDataTagMapSharedView::FFindTagResult l_skeleton_tag{l_asset.TagsAndValues.FindTag(TEXT("Skeleton"))};
		if (!l_skeleton_tag.IsSet() || !l_skeleton_tag.GetValue().Contains(l_skeleton_name.ToString()))
		{
			continue;
		}

		if (USkeletalMesh* const l_mesh{Cast<USkeletalMesh>(l_asset.GetAsset())})
		{
			l_result.Add(l_mesh);
		}
	}

	return l_result;
}

FString FDoodleGeomCacheFixer::resolve_abc_path(
	const UAnimSequence* in_anim,
	const USkeletalMesh* in_mesh,
	const FString& in_part_name
)
{
	const FString l_anim_name{make_safe_name(in_anim != nullptr ? in_anim->GetName() : TEXT("Anim"))};
	const FString l_mesh_name{make_safe_name(in_mesh != nullptr ? in_mesh->GetName() : TEXT("Mesh"))};

	FString l_file_name{};
	if (l_mesh_name.Contains(l_anim_name) || l_anim_name.Contains(l_mesh_name))
	{
		l_file_name = l_mesh_name.Len() >= l_anim_name.Len() ? l_mesh_name : l_anim_name;
	}
	else
	{
		l_file_name = FString::Printf(TEXT("%s_%s"), *l_anim_name, *l_mesh_name);
	}

	if (!in_part_name.IsEmpty())
	{
		l_file_name += TEXT("_") + make_safe_name(in_part_name);
	}

	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DoodleGeomCacheFix"), l_file_name + TEXT(".abc"));
}

bool FDoodleGeomCacheFixer::has_import_point_index(const USkeletalMesh* in_mesh)
{
	return has_import_point_index_internal(in_mesh);
}

bool FDoodleGeomCacheFixer::has_mesh_to_import_vertex_map(const USkeletalMesh* in_mesh)
{
	return has_mesh_to_import_vertex_map_internal(in_mesh);
}

TArray<FDoodleGeomCacheFixPartInfo> FDoodleGeomCacheFixer::list_parts(const USkeletalMesh* in_mesh)
{
	TArray<FDoodleGeomCacheFixPartInfo> l_result{};

	if (in_mesh == nullptr)
	{
		return l_result;
	}

	const TArray<part_range_t> l_parts{read_part_ranges(in_mesh)};
	if (l_parts.Num() == 0)
	{
		return l_result;
	}

	const FSkeletalMeshRenderData* const l_render_data{in_mesh->GetResourceForRendering()};
	if (l_render_data == nullptr || !l_render_data->LODRenderData.IsValidIndex(k_lod_index_))
	{
		return l_result;
	}

	const FSkeletalMeshLODRenderData& l_lod_data{l_render_data->LODRenderData[k_lod_index_]};
	const TArray<int32> l_mesh_vertex_map{build_mesh_vertex_map(in_mesh)};
	const TArray<FSkeletalMaterial>& l_mesh_materials{in_mesh->GetMaterials()};

	const FRawStaticIndexBuffer16or32Interface* const l_index_buffer{
		l_lod_data.MultiSizeIndexContainer.GetIndexBuffer()
	};
	if (l_index_buffer == nullptr || l_mesh_vertex_map.Num() == 0)
	{
		return l_result;
	}

	TArray<TSet<int32>> l_part_section_sets{};
	l_part_section_sets.SetNum(l_parts.Num());

	for (int32 l_section_index{0}; l_section_index < l_lod_data.RenderSections.Num(); ++l_section_index)
	{
		const FSkelMeshRenderSection& l_section{l_lod_data.RenderSections[l_section_index]};
		const int32 l_first{static_cast<int32>(l_section.BaseIndex)};
		const int32 l_tri_count{static_cast<int32>(l_section.NumTriangles)};

		for (int32 l_tri{0}; l_tri < l_tri_count; ++l_tri)
		{
			const int32 l_base{l_first + l_tri * 3};
			if (l_base + 2 >= l_index_buffer->Num())
			{
				continue;
			}

			int32 l_best_part{INDEX_NONE};
			for (int32 l_part_index{0}; l_part_index < l_parts.Num() && l_best_part == INDEX_NONE; ++l_part_index)
			{
				const part_range_t& l_part{l_parts[l_part_index]};
				const int32 l_part_end{l_part.offset_ + l_part.count_};

				bool l_all_inside{true};
				for (int32 l_corner{0}; l_corner < 3 && l_all_inside; ++l_corner)
				{
					const int32 l_vi{static_cast<int32>(l_index_buffer->Get(l_base + l_corner))};
					if (!l_mesh_vertex_map.IsValidIndex(l_vi))
					{
						l_all_inside = false;
						break;
					}
					const int32 l_mesh_vertex{l_mesh_vertex_map[l_vi]};
					if (l_mesh_vertex < l_part.offset_ || l_mesh_vertex >= l_part_end)
					{
						l_all_inside = false;
					}
				}

				if (l_all_inside)
				{
					l_best_part = l_part_index;
				}
			}

			if (l_best_part != INDEX_NONE)
			{
				l_part_section_sets[l_best_part].Add(l_section_index);
			}
		}
	}

	for (int32 l_index{0}; l_index < l_parts.Num(); ++l_index)
	{
		FDoodleGeomCacheFixPartInfo l_info{};
		l_info.part_index_ = l_index;
		l_info.part_name_ = l_parts[l_index].name_;
		l_info.vertex_count_ = l_parts[l_index].count_;

		for (const int32 l_section_index : l_part_section_sets[l_index])
		{
			if (!l_lod_data.RenderSections.IsValidIndex(l_section_index))
			{
				continue;
			}

			const int32 l_material_index{
				static_cast<int32>(l_lod_data.RenderSections[l_section_index].MaterialIndex)
			};
			if (!l_mesh_materials.IsValidIndex(l_material_index))
			{
				continue;
			}

			UMaterialInterface* const l_material{l_mesh_materials[l_material_index].MaterialInterface};
			if (l_material != nullptr
				&& !l_info.materials_.ContainsByPredicate([l_material](const TSoftObjectPtr<UMaterialInterface>& in_item) {
					return in_item.Get() == l_material;
				}))
			{
				l_info.materials_.Add(l_material);
			}
		}

		l_result.Add(MoveTemp(l_info));
	}

	return l_result;
}

FString FDoodleGeomCacheFixer::resolve_default_content_dir(const USkeletalMesh* in_mesh)
{
	if (in_mesh == nullptr)
	{
		return TEXT("/Game");
	}

	const FString l_package_name{in_mesh->GetOutermost()->GetName()};
	const FString l_dir{FPackageName::GetLongPackagePath(l_package_name)};
	return l_dir.IsEmpty() ? TEXT("/Game") : l_dir;
}

FDoodleGeomCacheFixPreview FDoodleGeomCacheFixer::preview(const FDoodleGeomCacheFixOptions& in_option)
{
	FDoodleGeomCacheFixPreview l_preview{};

	if (in_option.anim_sequence_ == nullptr || in_option.skeletal_mesh_ == nullptr)
	{
		l_preview.message_ = TEXT("请先选择动画与骨骼网格体");
		return l_preview;
	}

	FSkeletalMeshRenderData* l_render_data{nullptr};
	if (!resolve_render_data(in_option.skeletal_mesh_, l_render_data))
	{
		l_preview.message_ = TEXT("无法获取渲染数据");
		return l_preview;
	}

	TStrongObjectPtr<UWorld> l_temp_world{create_temp_world()};
	if (!l_temp_world.IsValid())
	{
		l_preview.message_ = TEXT("无法创建临时世界");
		return l_preview;
	}

	ADoodleGeomCacheFixStage* const l_stage{
		spawn_stage(l_temp_world.Get(), in_option.skeletal_mesh_, in_option.anim_sequence_)
	};
	if (l_stage == nullptr || l_stage->get_mesh_component() == nullptr)
	{
		destroy_temp_world(l_temp_world);
		l_preview.message_ = TEXT("无法创建临时组件");
		return l_preview;
	}

	l_stage->seek(0.0F);

	const FSkeletalMeshLODRenderData& l_lod_data{l_render_data->LODRenderData[k_lod_index_]};
	const TArray<part_range_t> l_parts{read_part_ranges(in_option.skeletal_mesh_)};
	const TArray<int32> l_mesh_vertex_map{build_mesh_vertex_map(in_option.skeletal_mesh_)};
	const mesh_topology_t l_topology{
		read_topology(l_stage->get_mesh_component(), l_lod_data, l_mesh_vertex_map, l_parts, in_option.part_indices_)
	};
	if (!l_topology.valid_)
	{
		destroy_temp_world(l_temp_world);
		l_preview.message_ = TEXT("无法读取网格拓扑");
		return l_preview;
	}

	const frame_mesh_t l_frame{sample_frame(l_stage->get_mesh_component(), l_lod_data, l_topology, in_option.smooth_angle_)};

	l_preview.vertex_count_ = l_frame.positions_.Num();
	l_preview.triangle_count_ = l_frame.face_counts_.Num();
	l_preview.corner_count_ = l_frame.indices_.Num();
	l_preview.zero_normal_count_ = l_frame.zero_normal_count_;
	l_preview.source_normal_disagree_ = l_frame.disagree_count_;
	l_preview.normal_dot_average_ = l_frame.dot_count_ > 0 ? l_frame.dot_sum_ / l_frame.dot_count_ : 0.0;
	l_preview.frame_count_ = FMath::Max(1, in_option.end_frame_ - in_option.start_frame_ + 1);
	l_preview.ok_ = l_frame.positions_.Num() > 0;
	l_preview.message_ = l_preview.ok_ ? TEXT("预览成功") : TEXT("预览失败：蒙皮顶点为空");

	destroy_temp_world(l_temp_world);
	return l_preview;
}

FDoodleGeomCacheFixResult FDoodleGeomCacheFixer::run(const FDoodleGeomCacheFixOptions& in_option)
{
	FDoodleGeomCacheFixResult l_result{};

	if (in_option.anim_sequence_ == nullptr || in_option.skeletal_mesh_ == nullptr)
	{
		l_result.message_ = TEXT("请先选择动画与骨骼网格体");
		return l_result;
	}

	FSkeletalMeshRenderData* l_render_data{nullptr};
	if (!resolve_render_data(in_option.skeletal_mesh_, l_render_data))
	{
		l_result.message_ = TEXT("无法获取渲染数据");
		return l_result;
	}

	const float l_play_length{static_cast<float>(in_option.anim_sequence_->GetPlayLength())};
	const FFrameRate l_rate{in_option.anim_sequence_->GetSamplingFrameRate()};
	const int32 l_total_frames{
		in_option.end_frame_ >= 0
			? in_option.end_frame_
			: static_cast<int32>(FMath::RoundToInt(l_play_length * l_rate.AsDecimal()))
	};
	const int32 l_step{FMath::Max(1, in_option.frame_step_)};

	TStrongObjectPtr<UWorld> l_temp_world{create_temp_world()};
	if (!l_temp_world.IsValid())
	{
		l_result.message_ = TEXT("无法创建临时世界");
		return l_result;
	}

	ADoodleGeomCacheFixStage* const l_stage{
		spawn_stage(l_temp_world.Get(), in_option.skeletal_mesh_, in_option.anim_sequence_)
	};
	if (l_stage == nullptr || l_stage->get_mesh_component() == nullptr)
	{
		destroy_temp_world(l_temp_world);
		l_result.message_ = TEXT("无法创建临时组件");
		return l_result;
	}

	const FSkeletalMeshLODRenderData& l_lod_data{l_render_data->LODRenderData[k_lod_index_]};
	const TArray<part_range_t> l_parts{read_part_ranges(in_option.skeletal_mesh_)};
	const TArray<int32> l_mesh_vertex_map{build_mesh_vertex_map(in_option.skeletal_mesh_)};
	const mesh_topology_t l_topology{
		read_topology(l_stage->get_mesh_component(), l_lod_data, l_mesh_vertex_map, l_parts, in_option.part_indices_)
	};
	if (!l_topology.valid_)
	{
		destroy_temp_world(l_temp_world);
		l_result.message_ = TEXT("无法读取网格拓扑");
		return l_result;
	}

	TArray<int32> l_frame_numbers{};
	for (int32 l_frame_index{in_option.start_frame_}; l_frame_index <= l_total_frames; l_frame_index += l_step)
	{
		l_frame_numbers.Add(l_frame_index);
	}

	const int32 l_total_steps{l_frame_numbers.Num() + 2};
	FScopedSlowTask l_slow_task{static_cast<float>(l_total_steps), FText::FromString(TEXT("正在转换几何缓存"))};
	l_slow_task.MakeDialog(false, true);

	TArray<frame_mesh_t> l_frames{};
	l_frames.Reserve(l_frame_numbers.Num());

	for (const int32 l_frame_index : l_frame_numbers)
	{
		if (l_slow_task.ShouldCancel())
		{
			destroy_temp_world(l_temp_world);
			l_result.message_ = TEXT("已取消");
			return l_result;
		}

		l_slow_task.EnterProgressFrame(
			1.0F, FText::FromString(FString::Printf(TEXT("采样第 %d / %d 帧"), l_frame_index, l_total_frames))
		);

		const float l_time{static_cast<float>(l_frame_index) * static_cast<float>(l_rate.Denominator)
						   / FMath::Max(1, l_rate.Numerator)};

		l_stage->seek(l_time);
		l_frames.Add(sample_frame(l_stage->get_mesh_component(), l_lod_data, l_topology, in_option.smooth_angle_));
	}

	destroy_temp_world(l_temp_world);

	if (l_frames.Num() == 0)
	{
		l_result.message_ = TEXT("未采样到任何帧");
		return l_result;
	}

	const TArray<FDoodleGeomCacheFixPartInfo> l_all_parts{list_parts(in_option.skeletal_mesh_)};
	const int32 l_part_index_for_material{
		in_option.part_indices_.Num() == 1 ? in_option.part_indices_[0] : INDEX_NONE
	};

	FString l_part_name{};
	if (l_all_parts.IsValidIndex(l_part_index_for_material))
	{
		l_part_name = l_all_parts[l_part_index_for_material].part_name_;
	}

	l_slow_task.EnterProgressFrame(1.0F, FText::FromString(TEXT("正在写出 ABC")));

	const FString l_abc_path{
		in_option.abc_dir_.IsEmpty()
			? resolve_abc_path(in_option.anim_sequence_, in_option.skeletal_mesh_, l_part_name)
			: FPaths::Combine(
				  in_option.abc_dir_,
				  FString::Printf(
					  TEXT("%s.abc"),
					  *make_safe_name(
						  in_option.asset_name_.IsEmpty() ? in_option.skeletal_mesh_->GetName() : in_option.asset_name_
					  )
				  )
			  )
	};

	if (!write_abc_multi_frame(l_abc_path, l_topology, l_frames, l_rate.AsDecimal()))
	{
		l_result.message_ = TEXT("写出 ABC 失败");
		return l_result;
	}

	const FString l_content_dir{
		in_option.content_dir_.IsEmpty() ? resolve_default_content_dir(in_option.skeletal_mesh_) : in_option.content_dir_
	};

	l_slow_task.EnterProgressFrame(1.0F, FText::FromString(TEXT("正在导入几何缓存")));

	UGeometryCache* const l_cache{import_abc(l_abc_path, l_content_dir, l_frames.Num())};
	if (l_cache == nullptr)
	{
		l_result.abc_path_ = l_abc_path;
		l_result.message_ = TEXT("ABC 导入失败");
		return l_result;
	}

	if (l_all_parts.IsValidIndex(l_part_index_for_material) && l_all_parts[l_part_index_for_material].materials_.Num() > 0)
	{
		l_cache->Materials.Reset();
		for (const TSoftObjectPtr<UMaterialInterface>& l_material : l_all_parts[l_part_index_for_material].materials_)
		{
			l_cache->Materials.Add(l_material.LoadSynchronous());
		}
		l_cache->MaterialSlotNames.Reset();
		for (int32 l_slot_index{0}; l_slot_index < l_cache->Materials.Num(); ++l_slot_index)
		{
			l_cache->MaterialSlotNames.Add(FName(*FString::Printf(TEXT("Material_%d"), l_slot_index)));
		}

		UPackage* const l_package{l_cache->GetOutermost()};
		if (l_package != nullptr)
		{
			l_package->MarkPackageDirty();
		}
	}

	l_result.geometry_cache_ = l_cache;
	l_result.abc_path_ = l_abc_path;
	l_result.frame_count_ = l_frames.Num();
	l_result.ok_ = true;
	l_result.message_ = FString::Printf(TEXT("完成：%d 帧"), l_frames.Num());
	return l_result;
}

FDoodleGeomCacheFixRemainderResult FDoodleGeomCacheFixer::create_remainder_mesh(
	const FDoodleGeomCacheFixRemainderOptions& in_option
)
{
	FDoodleGeomCacheFixRemainderResult l_result{};

	if (in_option.skeletal_mesh_ == nullptr)
	{
		l_result.message_ = TEXT("请先选择骨骼网格体");
		return l_result;
	}

	if (in_option.part_indices_.Num() == 0)
	{
		l_result.message_ = TEXT("请先选择要移除的 FBX 节点");
		return l_result;
	}

	if (!has_mesh_to_import_vertex_map_internal(in_option.skeletal_mesh_))
	{
		l_result.message_ = TEXT("该骨骼网格体没有 MeshToImportVertexMap 属性，需要重新导入");
		return l_result;
	}

	const TArray<part_range_t> l_parts{read_part_ranges(in_option.skeletal_mesh_)};
	const TArray<int32> l_mesh_vertex_map{build_mesh_vertex_map(in_option.skeletal_mesh_)};

	if (l_parts.Num() == 0 || l_mesh_vertex_map.Num() == 0)
	{
		l_result.message_ = TEXT("无法读取网格节点映射");
		return l_result;
	}

	FScopedSlowTask l_slow_task{6.0F, FText::FromString(TEXT("正在生成剩余网格体"))};
	l_slow_task.MakeDialog(false, true);

	l_slow_task.EnterProgressFrame(1.0F, FText::FromString(TEXT("读取 LODModel")));

	FSkeletalMeshModel* const l_model{in_option.skeletal_mesh_->GetImportedModel()};
	if (l_model == nullptr || !l_model->LODModels.IsValidIndex(k_lod_index_))
	{
		l_result.message_ = TEXT("无法获取 LODModel");
		return l_result;
	}

	const FSkeletalMeshLODModel& l_lod_model{l_model->LODModels[k_lod_index_]};
	const TArray<uint32>& l_lod_indices{l_lod_model.IndexBuffer};
	if (l_lod_indices.Num() == 0)
	{
		l_result.message_ = TEXT("LODModel 索引缓冲为空");
		return l_result;
	}

	TArray<int32> l_global_indices{};
	l_global_indices.Reserve(l_lod_indices.Num());
	for (const uint32 l_index : l_lod_indices)
	{
		l_global_indices.Add(static_cast<int32>(l_index));
	}

	mesh_topology_t l_full_topology{};
	l_full_topology.vertex_count_ = l_mesh_vertex_map.Num();
	l_full_topology.indices_ = l_global_indices;
	l_full_topology.face_counts_.SetNum(l_global_indices.Num() / 3);
	for (int32& l_count : l_full_topology.face_counts_)
	{
		l_count = 3;
	}

	l_slow_task.EnterProgressFrame(1.0F, FText::FromString(TEXT("统计要删除的三角形")));

	TSet<int32> l_remove_triangles{};
	for (const int32 l_part_index : in_option.part_indices_)
	{
		if (!l_parts.IsValidIndex(l_part_index))
		{
			continue;
		}
		const part_range_t& l_part{l_parts[l_part_index]};
		for (const int32 l_tri :
			 find_triangles_for_part(l_full_topology, l_mesh_vertex_map, l_part.offset_, l_part.count_))
		{
			l_remove_triangles.Add(l_tri);
		}
	}

	l_result.removed_triangle_count_ = l_remove_triangles.Num();
	l_result.remaining_triangle_count_ = l_full_topology.face_counts_.Num() - l_remove_triangles.Num();

	if (l_result.removed_triangle_count_ == 0)
	{
		l_result.message_ = TEXT("没有找到可移除的三角形");
		return l_result;
	}

	if (l_result.remaining_triangle_count_ == 0)
	{
		l_result.message_ = TEXT("移除后没有剩余几何");
		return l_result;
	}

	const FString l_content_dir{
		in_option.content_dir_.IsEmpty() ? resolve_default_content_dir(in_option.skeletal_mesh_) : in_option.content_dir_
	};
	const FString l_base_name{
		in_option.asset_name_.IsEmpty()
			? in_option.skeletal_mesh_->GetName() + TEXT("_Remainder")
			: in_option.asset_name_
	};

	const FString l_package_dir{
		l_content_dir.StartsWith(TEXT("/Game")) ? l_content_dir : FString(TEXT("/Game/DoodleGeomCacheFix"))
	};

	IAssetTools& l_asset_tools{FModuleManager::GetModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get()};

	FString l_new_name{};
	FString l_new_package_name{};
	l_asset_tools.CreateUniqueAssetName(
		FString::Printf(TEXT("%s/%s"), *l_package_dir, *l_base_name),
		TEXT(""),
		l_new_package_name,
		l_new_name
	);

	if (l_slow_task.ShouldCancel())
	{
		l_result.message_ = TEXT("已取消");
		return l_result;
	}

	l_slow_task.EnterProgressFrame(1.0F, FText::FromString(TEXT("复制骨骼网格体")));

	UObject* const l_duplicated{
		l_asset_tools.DuplicateAsset(l_new_name, l_package_dir, in_option.skeletal_mesh_)
	};

	USkeletalMesh* const l_remainder_mesh{Cast<USkeletalMesh>(l_duplicated)};
	if (l_remainder_mesh == nullptr)
	{
		l_result.message_ = TEXT("复制骨骼网格体失败");
		return l_result;
	}

	UE_LOG(
		LogDoodleGeomCacheFix, Display,
		TEXT("剩余网格体: 渲染顶点=%d 映射表=%d MeshDescription顶点=%d"), l_full_topology.vertex_count_,
		l_mesh_vertex_map.Num(), l_remainder_mesh->GetMeshDescription(k_lod_index_) != nullptr
									 ? l_remainder_mesh->GetMeshDescription(k_lod_index_)->Vertices().Num()
									 : -1
	);

	FMeshDescription* const l_new_description{l_remainder_mesh->GetMeshDescription(k_lod_index_)};
	if (l_new_description == nullptr)
	{
		l_result.message_ = TEXT("无法获取新网格体的 MeshDescription");
		return l_result;
	}

	TArray<FVertexID> l_vertices_to_remove{};
	TArray<int32> l_remaining_render_triangles{};

	for (int32 l_tri{0}; l_tri < l_full_topology.face_counts_.Num(); ++l_tri)
	{
		if (l_remove_triangles.Contains(l_tri))
		{
			continue;
		}
		l_remaining_render_triangles.Add(l_tri);
	}

	TArray<int32> l_kept_render_vertices{};
	TSet<int32> l_kept_vertex_set{};
	for (const int32 l_tri : l_remaining_render_triangles)
	{
		for (int32 l_corner{0}; l_corner < 3; ++l_corner)
		{
			const int32 l_vi{l_full_topology.indices_[l_tri * 3 + l_corner]};
			if (l_mesh_vertex_map.IsValidIndex(l_vi) && !l_kept_vertex_set.Contains(l_vi))
			{
				l_kept_vertex_set.Add(l_vi);
				l_kept_render_vertices.Add(l_vi);
			}
		}
	}

	const int32 l_mesh_vertex_count{l_new_description->Vertices().Num()};
	TSet<int32> l_keep_mesh_vertices{};
	for (const int32 l_vi : l_kept_render_vertices)
	{
		if (!l_mesh_vertex_map.IsValidIndex(l_vi))
		{
			continue;
		}
		const int32 l_mesh_vertex{l_mesh_vertex_map[l_vi]};
		if (l_mesh_vertex >= 0 && l_mesh_vertex < l_mesh_vertex_count)
		{
			l_keep_mesh_vertices.Add(l_mesh_vertex);
		}
	}

	TArray<FPolygonID> l_new_polygon_ids{};
	for (const FPolygonID l_polygon_id : l_new_description->Polygons().GetElementIDs())
	{
		l_new_polygon_ids.Add(l_polygon_id);
	}

	TArray<FPolygonID> l_polygons_to_delete{};
	for (const FPolygonID l_polygon_id : l_new_polygon_ids)
	{
		const TArrayView<const FVertexInstanceID> l_instances{
			l_new_description->GetPolygonVertexInstances(l_polygon_id)
		};

		bool l_keep{true};
		for (const FVertexInstanceID l_instance : l_instances)
		{
			if (!l_new_description->IsVertexInstanceValid(l_instance))
			{
				continue;
			}

			const FVertexID l_vertex{l_new_description->GetVertexInstanceVertex(l_instance)};
			if (!l_new_description->IsVertexValid(l_vertex) || !l_keep_mesh_vertices.Contains(l_vertex.GetValue()))
			{
				l_keep = false;
				break;
			}
		}

		if (!l_keep)
		{
			l_polygons_to_delete.Add(l_polygon_id);
		}
	}

	l_slow_task.EnterProgressFrame(1.0F, FText::FromString(TEXT("删除多边形")));

	const int32 l_polygon_count_before{l_new_description->Polygons().Num()};

	if (l_polygons_to_delete.Num() > 0)
	{
		l_new_description->DeletePolygons(l_polygons_to_delete);
	}

	TArray<FVertexID> l_orphan_vertices{};
	for (const FVertexID l_vertex_id : l_new_description->Vertices().GetElementIDs())
	{
		if (l_new_description->GetNumVertexConnectedTriangles(l_vertex_id) == 0
			&& l_new_description->GetNumVertexConnectedPolygons(l_vertex_id) == 0)
		{
			l_orphan_vertices.Add(l_vertex_id);
		}
	}
	for (const FVertexID l_vertex_id : l_orphan_vertices)
	{
		l_new_description->DeleteVertex(l_vertex_id);
	}

	FElementIDRemappings l_remappings{};
	if (l_new_description->NeedsCompact())
	{
		l_new_description->Compact(l_remappings);
	}

	const int32 l_polygon_count_after{l_new_description->Polygons().Num()};

	UE_LOG(
		LogDoodleGeomCacheFix, Display,
		TEXT("多边形: 删除前=%d 待删除=%d 删除后=%d 保留Mesh顶点=%d"), l_polygon_count_before,
		l_polygons_to_delete.Num(), l_polygon_count_after, l_keep_mesh_vertices.Num()
	);

	if (l_keep_mesh_vertices.Num() == 0 || l_new_description->Polygons().Num() == 0)
	{
		l_result.message_ = FString::Printf(
			TEXT("删除后没有剩余几何（保留顶点=%d，剩余多边形=%d）"), l_keep_mesh_vertices.Num(),
			l_new_description->Polygons().Num()
		);
		return l_result;
	}

	l_slow_task.EnterProgressFrame(1.0F, FText::FromString(TEXT("提交网格数据")));

	USkeletalMesh::FCommitMeshDescriptionParams l_commit_params{};
	l_commit_params.bMarkPackageDirty = true;
	l_commit_params.bForceUpdate = true;
	l_commit_params.bUpdateMorphTargets = false;
	l_commit_params.bUpdateSkinWeightProfiles = false;
	l_commit_params.bUpdateVertexAttributes = false;
	l_commit_params.bUpdateVertexColors = false;

	if (!l_remainder_mesh->CommitMeshDescription(k_lod_index_, l_commit_params))
	{
		l_result.message_ = TEXT("提交 MeshDescription 失败");
		return l_result;
	}

	l_remainder_mesh->InvalidateDeriveDataCacheGUID();

	if (l_slow_task.ShouldCancel())
	{
		l_result.message_ = TEXT("已取消");
		return l_result;
	}

	l_slow_task.EnterProgressFrame(1.0F, FText::FromString(TEXT("重建 LOD")));

	const int32 l_lod_count_before{l_remainder_mesh->GetLODNum()};
	if (l_lod_count_before > 1)
	{
		TArray<int32> l_lods_to_remove{};
		for (int32 l_lod_index{l_lod_count_before - 1}; l_lod_index >= 1; --l_lod_index)
		{
			l_lods_to_remove.Add(l_lod_index);
		}

		FSkeletalMeshUpdateContext l_update_context{};
		l_update_context.SkeletalMesh = l_remainder_mesh;
		FLODUtilities::RemoveLODs(l_update_context, l_lods_to_remove);
	}

	FLODUtilities::RegenerateLOD(
		l_remainder_mesh,
		GetTargetPlatformManagerRef().GetRunningTargetPlatform(),
		l_lod_count_before,
		true,
		false
	);

	l_remainder_mesh->InitResources();
	l_remainder_mesh->PostEditChange();
	l_remainder_mesh->GetOutermost()->MarkPackageDirty();

	l_result.remainder_mesh_ = l_remainder_mesh;
	l_result.message_ = FString::Printf(
		TEXT("删除 %d 个三角，保留 %d 个"), l_result.removed_triangle_count_, l_result.remaining_triangle_count_
	);
	l_result.ok_ = true;
	return l_result;
}
