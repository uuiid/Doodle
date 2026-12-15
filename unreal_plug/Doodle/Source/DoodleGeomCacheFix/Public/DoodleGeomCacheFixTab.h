#pragma once

#include "CoreMinimal.h"
#include "Framework/Docking/TabManager.h"
#include "Widgets/Docking/SDockTab.h"

class SDoodleGeomCacheFixPanel;

class DOODLEGEOMCACHEFIX_API FDoodleGeomCacheFixTab
{
  public:
	static void register_tab();
	static void unregister_tab();

  private:
	static TSharedRef<SDockTab> on_spawn(const FSpawnTabArgs& in_args);
};
