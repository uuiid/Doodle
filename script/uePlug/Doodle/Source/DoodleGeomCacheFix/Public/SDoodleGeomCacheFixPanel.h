#pragma once

#include "CoreMinimal.h"
#include "DoodleGeomCacheFixTypes.h"
#include "Widgets/SCompoundWidget.h"

class UAnimSequence;
class USkeletalMesh;
class SVerticalBox;

class DOODLEGEOMCACHEFIX_API SDoodleGeomCacheFixPanel : public SCompoundWidget
{
  public:
	SLATE_BEGIN_ARGS(SDoodleGeomCacheFixPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	static const FName Name;

  private:
	TSharedRef<SWidget> build_anim_picker();
	TSharedRef<SWidget> build_mesh_picker();
	TSharedRef<SWidget> build_part_list();
	TSharedRef<SWidget> build_frame_range();
	TSharedRef<SWidget> build_normal_settings();
	TSharedRef<SWidget> build_output_settings();
	TSharedRef<SWidget> build_actions();

	void on_anim_changed(const FAssetData& in_asset);
	void on_mesh_changed(const FAssetData& in_asset);
	FString get_anim_path() const;
	FString get_mesh_path() const;
	void refresh_mesh_candidates();
	void refresh_parts();
	void preview_clicked();
	void run_clicked();
	bool can_run() const;

	TWeakObjectPtr<UAnimSequence> anim_sequence_{nullptr};
	TWeakObjectPtr<USkeletalMesh> skeletal_mesh_{nullptr};

	TArray<FDoodleGeomCacheFixPartInfo> parts_{};
	TArray<bool> part_selected_{};
	bool has_import_point_index_{false};
	bool has_mesh_to_import_vertex_map_{false};
	FString import_point_index_message_{};

	int32 start_frame_{0};
	int32 end_frame_{0};
	int32 frame_step_{1};
	float smooth_angle_{60.0F};
	int32 total_frame_count_{0};

	FString content_dir_{};
	FString anim_info_text_{};
	FString preview_text_{};

	TSharedPtr<SVerticalBox> part_list_box_{nullptr};
	TSharedPtr<SVerticalBox> mesh_candidate_box_{nullptr};
};
