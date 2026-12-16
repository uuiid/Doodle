# 5.7 → 5.8 引擎升级：API 漂移取证实录

一次 `ue_build` 报 17 条 compile error（exit 6）的修复实录。所有引擎侧事实都来自对 `/e/UnrealEngine/Engine` 的只读 grep/sed 取证；修法一律只改插件侧代码。

## 1. 结构体字段改名
- 报错：`AiArrayGenerationMove.cpp(114,28): error C2039: 'CustomPreSpawnInitalization': is not a member of 'FActorSpawnParameters'`。
- 引擎侧取证：`grep -n "struct FActorSpawnParameters" -A130 /e/UnrealEngine/Engine/Source/Runtime/Engine/Classes/Engine/World.h | head -170`（结构体在 World.h 约 420 行起）。
- 事实：字段拼写已修正为 `CustomPreSpawnInitialization`（旧写法少一个 `i`）。
- 插件侧修法：改字段名，`AiArrayGenerationMove.cpp:114` 与 `AiArrayGenerationMoveSpline.cpp:124` 一并改。

## 2. 枚举迁到全局作用域
- 插件原写法：`UCaptureData::EInitializedCheck::ImageSequencesOnly`。
- 引擎侧取证：`grep -n "ImageSequencesOnly\|ECaptureDataInitializedCheck" /e/UnrealEngine/Engine/Plugins/VirtualProduction/CaptureData/Source/CaptureDataCore/Public/CaptureData.h`。
- 事实：枚举不再挂在 `UCaptureData` 下，全局名字为 `ECaptureDataInitializedCheck`。
- 插件侧修法：`ECaptureDataInitializedCheck::ImageSequencesOnly`（`MetaHumanFaceCaptureDataBuilder.cpp` 等）。

## 3. 虚函数签名变化
- 涉及插件头：`unreal_plug/Doodle/Source/DoodleEditor/Private/Doodle/CreateCharacter/CreateCharacterSliderController.h`（`ITimeSlider` 派生，`OnCursorQuery` override）。
- 引擎侧取证：
  - `ITimeSlider.h` 实际在 `/e/UnrealEngine/Engine/Source/Editor/SequencerWidgets/Public/ITimeSlider.h`（不是在 UnrealEd 下）。
  - `grep -rn "OnCursorQuery" /e/UnrealEngine/Engine/Source/Editor/SequencerWidgets/Public/*.h /e/UnrealEngine/Engine/Source/Editor/Sequencer/Public/*.h` → 命中 `SequencerTimeSliderController.h:54: virtual FCursorReply OnCursorQuery( const SWidget& OwnerWidget, const FGeometry& MyGeo...`。
- 插件侧修法：把 override 的第一个参数从 `TSharedRef<const SWidget>` 改成新签名 `const SWidget&`，其余参数保持与新声明一致。

## 4. 查询函数拆分为带参数的版本
- 插件原写法：`Performance->ContainsAnimationData()`（`MetaHumanFaceSolver.cpp`）。
- 引擎侧取证：`MetaHumanPerformance.h`（`/e/UnrealEngine/Engine/Plugins/MetaHuman/MetaHumanAnimator/Source/MetaHumanPerformance/Public/`）与其 Private 实现中查 `ContainsAnimationData` / `EFrameAnimationDataType`；`ContainsAnimationData()` 仍作为 `ContainsAnimationDataType(EFrameAnimationDataType::Face)` 的薄封装存在于实现里（约 3200 行）。
- 插件侧修法：改为显式调用新接口，例如 `if (!Performance->ContainsAnimationDataType(EFrameAnimationDataType::Face) || Performance->GetNumberOfProcessedFrames() == 0)`。

## 5. 头文件搬家：首猜路径为空，用全树定位
- 过程：先按首猜路径 `cat .../MetaHumanPerformance/Public/ControlRigAssetReference.h` → **无输出**（exit 0，容易被忽略为空成功）。
- 改法：
  ```bash
  find /e/UnrealEngine/Engine/Plugins /e/UnrealEngine/Engine/Source -name 'ControlRigAssetReference.h' 2>/dev/null
  grep -rn "ControlRigAssetReference.h" /e/UnrealEngine/Engine/Plugins/MetaHuman/MetaHumanAnimator/Source/MetaHumanPerformance/Public/MetaHumanPerformance.h -B2 -A2 | head
  ```
- 事实：真实路径是 `/e/UnrealEngine/Engine/Plugins/Animation/ControlRig/Source/ControlRig/Public/ControlRigAssetReference.h`，且 `MetaHumanPerformance.h` 自己 `#include "ControlRigAssetReference.h"`，说明该类型属于 ControlRig 插件、由 MetaHuman 模块转发。
- 结论：`cat`/`sed` 无输出先当“路径猜错”处理，立刻全树 `find`；用引用处的 `#include` 反证依赖归属。

## 6. 重载集合变化
- 引擎侧取证：`grep -rn "SetStringField" /e/UnrealEngine/Engine/Source/Runtime/Json/Public/Dom/JsonObject.h | head -15` → 约 153-155 行提供 `JSON_API void SetStringField(FStringView FieldName, const ANSICHAR* StringValue);`、`(FStringView, const TCHAR*)` 等重载。
- 插件侧修法：把实参对齐到实际存在的重载（如统一传 `TEXT("...")` / `TCHAR*` 或显式转 `FStringView`），涉及 `build/ue_main/Source/DoodleFaceProbe/Private/DoodleFaceProbeCommandlet.cpp` 一类调用点。

## 7. 格式串静态断言（error C2338）
- 报错落点：`E:\UnrealEngine\Engine\Source\Runtime\Core\Public\String\FormatStringSanErrors.inl(40,1): error C2338: static_assert failed: 'missing format specifier ...'`（`Log.txt` 约 2448 行；同批错误行在 Log.txt 2438-2465 附近）。
- 事实：断言在引擎头里，根因是插件侧 `UE_LOG` 的格式串与参数不匹配。
- 插件侧修法：只改插件的 `UE_LOG` 调用（如 `MovieRemoteExecutor.cpp` 多处，逐段 `sed -n` 确认每条日志的格式串与实参个数/类型），不动引擎头。

## 8. 其余同批改动
- `DoodleEffectLibraryEditWidget.cpp`：与 `TSoftObjectPtr<USkeleton>` 等相关类型在 5.8 下的用法调整，同批 patch 内修复；若遇到同类问题，按第 5 步去引擎源码核实该类型的新声明位置后再改。
- `DoodleEditor.Build.cs` 可能随 include 归属变化做最小调整，收尾时用 `git diff -- unreal_plug/Doodle/Source/DoodleEditor/DoodleEditor.Build.cs` 复核。

## 日志与退出码速查
- UBT 日志路径：`/e/UnrealEngine/Engine/Programs/UnrealBuildTool/Log.txt`（每次构建覆盖）。
- 失败：`exit 6` + `N compile error(s)`；成功：`exit 0` + `UBT Result: Succeeded` + no error diagnostics。
- 一轮 `ue_build` 耗时量级：失败约 50 s（17 条错误），成功两轮分别约 31 s / 37 s（UBT 计时 29.36 s / 35.21 s）；`timeoutMs=3600000` 足够。
