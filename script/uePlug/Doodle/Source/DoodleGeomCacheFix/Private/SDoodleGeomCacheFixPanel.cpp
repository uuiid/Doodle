#include "SDoodleGeomCacheFixPanel.h"

#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "DoodleGeomCacheFixLog.h"
#include "DoodleGeomCacheFixer.h"
#include "Engine/SkeletalMesh.h"
#include "GeometryCache.h"
#include "Misc/PackageName.h"
#include "PropertyCustomizationHelpers.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SNumericEntryBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

const FName SDoodleGeomCacheFixPanel::Name{TEXT("DoodleGeomCacheFixPanel")};

namespace {
constexpr float k_label_width_{110.0F};

TSharedRef<SWidget> make_label(const FString& in_text)
{
	return SNew(SBox)
		.WidthOverride(k_label_width_)
		[ SNew(STextBlock).Text(FText::FromString(in_text)) ];
}
}

void SDoodleGeomCacheFixPanel::Construct(const FArguments& InArgs)
{
	TSharedRef<SVerticalBox> l_root = SNew(SVerticalBox);
	l_root->AddSlot().AutoHeight().Padding(8.0F)
		[ SNew(STextBlock)
			  .Text(FText::FromString(TEXT("骨骼网格体转几何缓存")))
			  .Font(FCoreStyle::GetDefaultFontStyle("Bold", 14)) ];
	l_root->AddSlot().AutoHeight().Padding(8.0F, 4.0F)[ build_anim_picker() ];
	l_root->AddSlot().AutoHeight().Padding(8.0F, 4.0F)[ build_mesh_picker() ];
	l_root->AddSlot().AutoHeight().Padding(8.0F, 4.0F)[ build_part_list() ];
	l_root->AddSlot().AutoHeight().Padding(8.0F, 4.0F)[ build_frame_range() ];
	l_root->AddSlot().AutoHeight().Padding(8.0F, 4.0F)[ build_normal_settings() ];
	l_root->AddSlot().AutoHeight().Padding(8.0F, 4.0F)[ build_output_settings() ];
	l_root->AddSlot().AutoHeight().Padding(8.0F, 8.0F)[ build_actions() ];
	l_root->AddSlot().FillHeight(1.0F).Padding(8.0F)
		[ SNew(SBorder)
			  .Padding(6.0F)
			  [ SNew(STextBlock)
					.Text_Lambda([this]() { return FText::FromString(preview_text_); })
					.AutoWrapText(true) ] ];

	ChildSlot[ l_root ];
}

TSharedRef<SWidget> SDoodleGeomCacheFixPanel::build_anim_picker()
{
	TSharedRef<SVerticalBox> l_box = SNew(SVerticalBox);

	TSharedRef<SHorizontalBox> l_row = SNew(SHorizontalBox);
	l_row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.0F, 0.0F, 6.0F, 0.0F)
		[ make_label(TEXT("动画序列")) ];
	l_row->AddSlot().FillWidth(1.0F)
		[ SNew(SObjectPropertyEntryBox)
			  .AllowedClass(UAnimSequence::StaticClass())
			  .OnObjectChanged(this, &SDoodleGeomCacheFixPanel::on_anim_changed)
			  .ObjectPath(this, &SDoodleGeomCacheFixPanel::get_anim_path) ];

	l_box->AddSlot().AutoHeight()[ l_row ];
	l_box->AddSlot().AutoHeight().Padding(0.0F, 4.0F, 0.0F, 0.0F)
		[ SNew(STextBlock).Text_Lambda([this]() { return FText::FromString(anim_info_text_); }) ];

	return l_box;
}

TSharedRef<SWidget> SDoodleGeomCacheFixPanel::build_mesh_picker()
{
	TSharedRef<SVerticalBox> l_box = SNew(SVerticalBox);

	TSharedRef<SHorizontalBox> l_row = SNew(SHorizontalBox);
	l_row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.0F, 0.0F, 6.0F, 0.0F)
		[ make_label(TEXT("骨骼网格体")) ];
	l_row->AddSlot().FillWidth(1.0F)
		[ SNew(SObjectPropertyEntryBox)
			  .AllowedClass(USkeletalMesh::StaticClass())
			  .IsEnabled_Lambda([this]() { return anim_sequence_.IsValid(); })
			  .OnShouldFilterAsset_Lambda([this](const FAssetData& in_asset) {
				  UAnimSequence* const l_anim{anim_sequence_.Get()};
				  if (l_anim == nullptr || l_anim->GetSkeleton() == nullptr)
				  {
					  return true;
				  }

				  const FAssetDataTagMapSharedView::FFindTagResult l_tag{
					  in_asset.TagsAndValues.FindTag(TEXT("Skeleton"))
				  };
				  if (!l_tag.IsSet())
				  {
					  return true;
				  }

				  return !l_tag.GetValue().Contains(l_anim->GetSkeleton()->GetName());
			  })
			  .OnObjectChanged(this, &SDoodleGeomCacheFixPanel::on_mesh_changed)
			  .ObjectPath(this, &SDoodleGeomCacheFixPanel::get_mesh_path) ];

	l_box->AddSlot().AutoHeight()[ l_row ];

	return l_box;
}

TSharedRef<SWidget> SDoodleGeomCacheFixPanel::build_part_list()
{
	TSharedRef<SVerticalBox> l_box = SNew(SVerticalBox);

	TSharedRef<SHorizontalBox> l_row = SNew(SHorizontalBox);
	l_row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.0F, 0.0F, 6.0F, 0.0F)
		[ make_label(TEXT("FBX 网格节点")) ];
	l_row->AddSlot().AutoWidth()
		[ SNew(SButton)
			  .Text(FText::FromString(TEXT("刷新")))
			  .OnClicked_Lambda([this]() {
				  refresh_parts();
				  return FReply::Handled();
			  }) ];

	l_box->AddSlot().AutoHeight()[ l_row ];
	l_box->AddSlot().AutoHeight().Padding(0.0F, 4.0F, 0.0F, 0.0F)
		[ SNew(STextBlock)
			  .Text_Lambda([this]() { return FText::FromString(import_point_index_message_); })
			  .ColorAndOpacity_Lambda([this]() {
				  const bool l_ok{has_mesh_to_import_vertex_map_};
				  return l_ok ? FSlateColor(FLinearColor::White) : FSlateColor(FLinearColor(1.0F, 0.35F, 0.35F));
			  })
			  .AutoWrapText(true) ];
	l_box->AddSlot().AutoHeight().Padding(0.0F, 4.0F, 0.0F, 0.0F)
		[ SNew(SBox)
			  .HeightOverride(160.0F)
			  [ SNew(SBorder)
					.Padding(4.0F)
					[ SNew(SScrollBox)
					  + SScrollBox::Slot()[ SAssignNew(part_list_box_, SVerticalBox) ] ] ] ];

	return l_box;
}

TSharedRef<SWidget> SDoodleGeomCacheFixPanel::build_frame_range()
{
	TSharedRef<SHorizontalBox> l_box = SNew(SHorizontalBox);

	l_box->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.0F, 0.0F, 6.0F, 0.0F)
		[ make_label(TEXT("帧范围")) ];
	l_box->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[ SNew(STextBlock).Text(FText::FromString(TEXT("起始"))) ];
	l_box->AddSlot().AutoWidth().Padding(4.0F, 0.0F)
		[ SNew(SBox)
			  .WidthOverride(70.0F)
			  [ SNew(SNumericEntryBox<int32>)
					.Value_Lambda([this]() { return TOptional<int32>(start_frame_); })
					.OnValueCommitted_Lambda([this](int32 in_value, ETextCommit::Type) { start_frame_ = in_value; }) ] ];
	l_box->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[ SNew(STextBlock).Text(FText::FromString(TEXT("结束"))) ];
	l_box->AddSlot().AutoWidth().Padding(4.0F, 0.0F)
		[ SNew(SBox)
			  .WidthOverride(70.0F)
			  [ SNew(SNumericEntryBox<int32>)
					.Value_Lambda([this]() { return TOptional<int32>(end_frame_); })
					.OnValueCommitted_Lambda([this](int32 in_value, ETextCommit::Type) { end_frame_ = in_value; }) ] ];
	l_box->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[ SNew(STextBlock).Text(FText::FromString(TEXT("步长"))) ];
	l_box->AddSlot().AutoWidth().Padding(4.0F, 0.0F)
		[ SNew(SBox)
			  .WidthOverride(50.0F)
			  [ SNew(SNumericEntryBox<int32>)
					.Value_Lambda([this]() { return TOptional<int32>(frame_step_); })
					.OnValueCommitted_Lambda([this](int32 in_value, ETextCommit::Type) {
						frame_step_ = FMath::Max(1, in_value);
					}) ] ];

	return l_box;
}

TSharedRef<SWidget> SDoodleGeomCacheFixPanel::build_normal_settings()
{
	TSharedRef<SHorizontalBox> l_box = SNew(SHorizontalBox);

	l_box->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.0F, 0.0F, 6.0F, 0.0F)
		[ make_label(TEXT("法线平滑角")) ];
	l_box->AddSlot().FillWidth(1.0F).VAlign(VAlign_Center)
		[ SNew(SSlider)
			  .Value_Lambda([this]() { return smooth_angle_ / 180.0F; })
			  .OnValueChanged_Lambda([this](float in_value) { smooth_angle_ = in_value * 180.0F; }) ];
	l_box->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(6.0F, 0.0F, 0.0F, 0.0F)
		[ SNew(SBox)
			  .WidthOverride(50.0F)
			  [ SNew(STextBlock).Text_Lambda([this]() {
				  return FText::FromString(FString::Printf(TEXT("%.0f"), smooth_angle_));
			  }) ] ];

	return l_box;
}

TSharedRef<SWidget> SDoodleGeomCacheFixPanel::build_output_settings()
{
	TSharedRef<SHorizontalBox> l_box = SNew(SHorizontalBox);

	l_box->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.0F, 0.0F, 6.0F, 0.0F)
		[ make_label(TEXT("资产目录")) ];
	l_box->AddSlot().FillWidth(1.0F)
		[ SNew(SEditableTextBox)
			  .Text_Lambda([this]() { return FText::FromString(content_dir_); })
			  .OnTextCommitted_Lambda([this](const FText& in_text, ETextCommit::Type) {
				  content_dir_ = in_text.ToString();
			  }) ];

	return l_box;
}

TSharedRef<SWidget> SDoodleGeomCacheFixPanel::build_actions()
{
	TSharedRef<SHorizontalBox> l_box = SNew(SHorizontalBox);

	l_box->AddSlot().AutoWidth().Padding(0.0F, 0.0F, 6.0F, 0.0F)
		[ SNew(SButton)
			  .Text(FText::FromString(TEXT("预览")))
			  .IsEnabled_Lambda([this]() { return can_run(); })
			  .OnClicked_Lambda([this]() {
				  preview_clicked();
				  return FReply::Handled();
			  }) ];
	l_box->AddSlot().AutoWidth().Padding(0.0F, 0.0F, 6.0F, 0.0F)
		[ SNew(SButton)
			  .Text(FText::FromString(TEXT("开始转换")))
			  .IsEnabled_Lambda([this]() { return can_run(); })
			  .OnClicked_Lambda([this]() {
				  run_clicked();
				  return FReply::Handled();
			  }) ];

	l_box->AddSlot().AutoWidth().Padding(0.0F, 0.0F, 6.0F, 0.0F)
		[ SNew(SButton)
			  .Text(FText::FromString(TEXT("生成剩余网格体")))
			  .IsEnabled_Lambda([this]() { return can_run(); })
			  .OnClicked_Lambda([this]() {
				  remainder_clicked();
				  return FReply::Handled();
			  }) ];

	l_box->AddSlot().AutoWidth()
		[ SNew(SButton)
			  .Text(FText::FromString(TEXT("一键转换")))
			  .IsEnabled_Lambda([this]() { return can_run(); })
			  .ToolTipText(FText::FromString(TEXT("依次执行：导出几何缓存 → 生成剩余网格体")))
			  .OnClicked_Lambda([this]() {
				  run_all_clicked();
				  return FReply::Handled();
			  }) ];

	return l_box;
}

FString SDoodleGeomCacheFixPanel::get_anim_path() const
{
	return anim_sequence_.IsValid() ? anim_sequence_->GetPathName() : FString{};
}

FString SDoodleGeomCacheFixPanel::get_mesh_path() const
{
	return skeletal_mesh_.IsValid() ? skeletal_mesh_->GetPathName() : FString{};
}

void SDoodleGeomCacheFixPanel::on_anim_changed(const FAssetData& in_asset)
{
	UAnimSequence* const l_anim{Cast<UAnimSequence>(in_asset.GetAsset())};
	anim_sequence_ = l_anim;

	if (l_anim == nullptr)
	{
		anim_info_text_.Empty();
		return;
	}

	const FFrameRate l_rate{l_anim->GetSamplingFrameRate()};
	total_frame_count_ = static_cast<int32>(FMath::RoundToInt(l_anim->GetPlayLength() * l_rate.AsDecimal()));

	anim_info_text_ = FString::Printf(
		TEXT("时长 %.2f 秒 | %d 帧 | %d/%d fps"),
		l_anim->GetPlayLength(),
		total_frame_count_,
		l_rate.Numerator,
		l_rate.Denominator
	);

	start_frame_ = 0;
	end_frame_ = FMath::Max(0, total_frame_count_ - 1);

	const FString l_anim_dir{FPackageName::GetLongPackagePath(l_anim->GetOutermost()->GetName())};
	content_dir_ = l_anim_dir.IsEmpty() ? TEXT("/Game") : l_anim_dir;

}

void SDoodleGeomCacheFixPanel::on_mesh_changed(const FAssetData& in_asset)
{
	skeletal_mesh_ = Cast<USkeletalMesh>(in_asset.GetAsset());
	refresh_parts();
}

void SDoodleGeomCacheFixPanel::refresh_parts()
{
	parts_.Empty();
	part_selected_.Empty();

	USkeletalMesh* const l_mesh{skeletal_mesh_.Get()};
	has_import_point_index_ = FDoodleGeomCacheFixer::has_import_point_index(l_mesh);
	has_mesh_to_import_vertex_map_ = FDoodleGeomCacheFixer::has_mesh_to_import_vertex_map(l_mesh);

	UE_LOG(
		LogDoodleGeomCacheFix, Display,
		TEXT("Mesh '%s': LOD数=%d HasMeshDescription=%d ImportPointIndex=%d MeshToImportVertexMap=%d"),
		*l_mesh->GetName(), l_mesh->GetLODNum(),
		l_mesh->HasMeshDescription(0) ? 1 : 0, has_import_point_index_ ? 1 : 0, has_mesh_to_import_vertex_map_ ? 1 : 0
	);
	import_point_index_message_.Empty();

	if (l_mesh == nullptr)
	{
		if (part_list_box_.IsValid())
		{
			part_list_box_->ClearChildren();
		}
		return;
	}

	if (!has_mesh_to_import_vertex_map_)
	{
		import_point_index_message_ = TEXT("该骨骼网格体没有 MeshToImportVertexMap 属性，无法按 FBX 节点拆分，需要重新导入。");

		if (part_list_box_.IsValid())
		{
			part_list_box_->ClearChildren();
		}
		return;
	}

	parts_ = FDoodleGeomCacheFixer::list_parts(l_mesh);
	for (const FDoodleGeomCacheFixPartInfo& l_info : parts_)
	{
		part_selected_.Add(false);
	}

	import_point_index_message_ = FString::Printf(TEXT("找到 %d 个 FBX 网格节点"), parts_.Num());

	if (!part_list_box_.IsValid())
	{
		return;
	}

	part_list_box_->ClearChildren();

	for (int32 l_index{0}; l_index < parts_.Num(); ++l_index)
	{
		part_list_box_->AddSlot().AutoHeight().Padding(2.0F)
			[ SNew(SHorizontalBox)

			  + SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[ SNew(SCheckBox)
						  .IsChecked_Lambda([this, l_index]() {
							  return part_selected_.IsValidIndex(l_index) && part_selected_[l_index]
										 ? ECheckBoxState::Checked
										 : ECheckBoxState::Unchecked;
						  })
						  .OnCheckStateChanged_Lambda([this, l_index](ECheckBoxState in_state) {
							  if (part_selected_.IsValidIndex(l_index))
							  {
								  part_selected_[l_index] = in_state == ECheckBoxState::Checked;
							  }
						  }) ]

			  + SHorizontalBox::Slot()
					.FillWidth(1.0F)
					.VAlign(VAlign_Center)
					.Padding(4.0F, 0.0F)
					[ SNew(STextBlock).Text_Lambda([this, l_index]() {
						return parts_.IsValidIndex(l_index)
								   ? FText::FromString(FString::Printf(
										 TEXT("%s  (%d 顶点)"), *parts_[l_index].part_name_,
										 parts_[l_index].vertex_count_
									 ))
								   : FText::GetEmpty();
					}) ] ];
	}
}

bool SDoodleGeomCacheFixPanel::can_run() const
{
	if (anim_sequence_.Get() == nullptr || skeletal_mesh_.Get() == nullptr)
	{
		return false;
	}

	if (!has_mesh_to_import_vertex_map_)
	{
		return false;
	}

	for (const bool l_selected : part_selected_)
	{
		if (l_selected)
		{
			return true;
		}
	}

	return false;
}

void SDoodleGeomCacheFixPanel::preview_clicked()
{
	USkeletalMesh* const l_mesh{skeletal_mesh_.Get()};
	if (l_mesh == nullptr)
	{
		return;
	}

	for (int32 l_index{0}; l_index < parts_.Num(); ++l_index)
	{
		if (!part_selected_.IsValidIndex(l_index) || !part_selected_[l_index])
		{
			continue;
		}

		FDoodleGeomCacheFixOptions l_option{};
		l_option.anim_sequence_ = anim_sequence_.Get();
		l_option.skeletal_mesh_ = l_mesh;
		l_option.smooth_angle_ = smooth_angle_;
		l_option.part_indices_.Add(parts_[l_index].part_index_);

		const FDoodleGeomCacheFixPreview l_preview{FDoodleGeomCacheFixer::preview(l_option)};

		preview_text_ = FString::Printf(
			TEXT("%s\n结果: %s\n顶点=%d  三角=%d  corner=%d\n零法线=%d  与源法线反向=%d  平均dot=%.4f"),
			*parts_[l_index].part_name_,
			*l_preview.message_,
			l_preview.vertex_count_,
			l_preview.triangle_count_,
			l_preview.corner_count_,
			l_preview.zero_normal_count_,
			l_preview.source_normal_disagree_,
			l_preview.normal_dot_average_
		);

		return;
	}
}

void SDoodleGeomCacheFixPanel::run_all_clicked()
{
	USkeletalMesh* const l_mesh{skeletal_mesh_.Get()};
	UAnimSequence* const l_anim{anim_sequence_.Get()};
	if (l_mesh == nullptr || l_anim == nullptr)
	{
		return;
	}

	TArray<int32> l_selected_parts{};
	for (int32 l_index{0}; l_index < parts_.Num(); ++l_index)
	{
		if (part_selected_.IsValidIndex(l_index) && part_selected_[l_index])
		{
			l_selected_parts.Add(parts_[l_index].part_index_);
		}
	}

	if (l_selected_parts.Num() == 0)
	{
		return;
	}

	FString l_summary{};
	int32 l_geom_ok{0};
	int32 l_geom_fail{0};

	for (const int32 l_part_index : l_selected_parts)
	{
		FDoodleGeomCacheFixOptions l_option{};
		l_option.anim_sequence_ = l_anim;
		l_option.skeletal_mesh_ = l_mesh;
		l_option.start_frame_ = start_frame_;
		l_option.end_frame_ = end_frame_;
		l_option.frame_step_ = FMath::Max(1, frame_step_);
		l_option.smooth_angle_ = smooth_angle_;
		l_option.content_dir_ = content_dir_;
		l_option.part_indices_.Add(l_part_index);

		const FDoodleGeomCacheFixResult l_result{FDoodleGeomCacheFixer::run(l_option)};

		if (l_result.ok_)
		{
			++l_geom_ok;
			l_summary += FString::Printf(
				TEXT("\n几何缓存 %s (%d 帧)"), *l_result.geometry_cache_.Get()->GetName(), l_result.frame_count_
			);
		}
		else
		{
			++l_geom_fail;
			l_summary += FString::Printf(TEXT("\n几何缓存失败: %s"), *l_result.message_);
		}
	}

	FDoodleGeomCacheFixRemainderOptions l_remainder_option{};
	l_remainder_option.skeletal_mesh_ = l_mesh;
	l_remainder_option.part_indices_ = l_selected_parts;
	l_remainder_option.content_dir_ = content_dir_;

	const FDoodleGeomCacheFixRemainderResult l_remainder_result{
		FDoodleGeomCacheFixer::create_remainder_mesh(l_remainder_option)
	};

	if (l_remainder_result.ok_ && l_remainder_result.remainder_mesh_ != nullptr)
	{
		l_summary += FString::Printf(
			TEXT("\n剩余网格体 %s"), *l_remainder_result.remainder_mesh_.Get()->GetName()
		);
	}
	else
	{
		l_summary += FString::Printf(TEXT("\n剩余网格体失败: %s"), *l_remainder_result.message_);
	}

	preview_text_ = FString::Printf(
		TEXT("一键转换完成：几何缓存成功 %d，失败 %d%s"), l_geom_ok, l_geom_fail, *l_summary
	);
}

void SDoodleGeomCacheFixPanel::remainder_clicked()
{
	USkeletalMesh* const l_mesh{skeletal_mesh_.Get()};
	if (l_mesh == nullptr)
	{
		return;
	}

	TArray<int32> l_selected_parts{};
	for (int32 l_index{0}; l_index < parts_.Num(); ++l_index)
	{
		if (part_selected_.IsValidIndex(l_index) && part_selected_[l_index])
		{
			l_selected_parts.Add(parts_[l_index].part_index_);
		}
	}

	if (l_selected_parts.Num() == 0)
	{
		return;
	}

	FDoodleGeomCacheFixRemainderOptions l_option{};
	l_option.skeletal_mesh_ = l_mesh;
	l_option.part_indices_ = l_selected_parts;
	l_option.content_dir_ = content_dir_;

	const FDoodleGeomCacheFixRemainderResult l_result{
		FDoodleGeomCacheFixer::create_remainder_mesh(l_option)
	};

	if (l_result.ok_ && l_result.remainder_mesh_ != nullptr)
	{
		preview_text_ = FString::Printf(
			TEXT("已生成剩余网格体: %s\n%s"), *l_result.remainder_mesh_.Get()->GetPathName(), *l_result.message_
		);
	}
	else
	{
		preview_text_ = FString::Printf(TEXT("生成失败: %s"), *l_result.message_);
	}
}

void SDoodleGeomCacheFixPanel::run_clicked()
{
	USkeletalMesh* const l_mesh{skeletal_mesh_.Get()};
	if (l_mesh == nullptr)
	{
		return;
	}

	FString l_summary{};
	int32 l_ok_count{0};
	int32 l_fail_count{0};

	for (int32 l_index{0}; l_index < parts_.Num(); ++l_index)
	{
		if (!part_selected_.IsValidIndex(l_index) || !part_selected_[l_index])
		{
			continue;
		}

		FDoodleGeomCacheFixOptions l_option{};
		l_option.anim_sequence_ = anim_sequence_.Get();
		l_option.skeletal_mesh_ = l_mesh;
		l_option.start_frame_ = start_frame_;
		l_option.end_frame_ = end_frame_;
		l_option.frame_step_ = FMath::Max(1, frame_step_);
		l_option.smooth_angle_ = smooth_angle_;
		l_option.content_dir_ = content_dir_;
		l_option.part_indices_.Add(parts_[l_index].part_index_);

		const FDoodleGeomCacheFixResult l_result{FDoodleGeomCacheFixer::run(l_option)};

		if (l_result.ok_)
		{
			++l_ok_count;
			l_summary += FString::Printf(
				TEXT("\n成功 %s (%d 帧)"), *parts_[l_index].part_name_, l_result.frame_count_
			);
		}
		else
		{
			++l_fail_count;
			l_summary += FString::Printf(
				TEXT("\n失败 %s: %s"), *parts_[l_index].part_name_, *l_result.message_
			);
		}
	}

	preview_text_ = FString::Printf(TEXT("转换完成：成功 %d，失败 %d%s"), l_ok_count, l_fail_count, *l_summary);
}
