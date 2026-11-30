#include "DoodleGeomCacheFixModule.h"

#include "DoodleGeomCacheFixLog.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY(LogDoodleGeomCacheFix);

IMPLEMENT_MODULE(FDoodleGeomCacheFixModule, DoodleGeomCacheFix)

void FDoodleGeomCacheFixModule::StartupModule()
{
	UE_LOG(LogDoodleGeomCacheFix, Log, TEXT("DoodleGeomCacheFix 模块已启动"));
}

void FDoodleGeomCacheFixModule::ShutdownModule()
{
	UE_LOG(LogDoodleGeomCacheFix, Log, TEXT("DoodleGeomCacheFix 模块已关闭"));
}
