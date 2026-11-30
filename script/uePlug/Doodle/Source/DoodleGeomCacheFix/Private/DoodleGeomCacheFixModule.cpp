#include "DoodleGeomCacheFixModule.h"

#include "DoodleGeomCacheFixLog.h"
#include "DoodleGeomCacheFixTab.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY(LogDoodleGeomCacheFix);

IMPLEMENT_MODULE(FDoodleGeomCacheFixModule, DoodleGeomCacheFix)

void FDoodleGeomCacheFixModule::StartupModule()
{
	FDoodleGeomCacheFixTab::register_tab();
	UE_LOG(LogDoodleGeomCacheFix, Log, TEXT("DoodleGeomCacheFix 模块已启动"));
}

void FDoodleGeomCacheFixModule::ShutdownModule()
{
	FDoodleGeomCacheFixTab::unregister_tab();
	UE_LOG(LogDoodleGeomCacheFix, Log, TEXT("DoodleGeomCacheFix 模块已关闭"));
}
