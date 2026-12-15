#include "DoodleGeomCacheFixTab.h"

#include "DoodleGeomCacheFixLog.h"
#include "Framework/Docking/TabManager.h"
#include "SDoodleGeomCacheFixPanel.h"
#include "Widgets/Docking/SDockTab.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

namespace {
const FName k_tab_id_{TEXT("DoodleGeomCacheFix")};
}

void FDoodleGeomCacheFixTab::register_tab()
{
	FGlobalTabmanager::Get()
		->RegisterNomadTabSpawner(k_tab_id_, FOnSpawnTab::CreateStatic(&FDoodleGeomCacheFixTab::on_spawn))
		.SetDisplayName(FText::FromString(TEXT("骨骼网格体转几何缓存")))
		.SetTooltipText(FText::FromString(TEXT("把骨骼网格体的动画转换为几何缓存，并修正法线")))
		.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory());
}

void FDoodleGeomCacheFixTab::unregister_tab()
{
	if (FGlobalTabmanager::Get()->HasTabSpawner(k_tab_id_))
	{
		FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(k_tab_id_);
	}
}

TSharedRef<SDockTab> FDoodleGeomCacheFixTab::on_spawn(const FSpawnTabArgs& in_args)
{
	return SNew(SDockTab)
		.TabRole(ETabRole::NomadTab)
		[ SNew(SDoodleGeomCacheFixPanel) ];
}
