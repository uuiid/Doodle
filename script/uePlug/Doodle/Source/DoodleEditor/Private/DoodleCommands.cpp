/*
 * @Author: your name
 * @Date: 2020-12-03 11:41:51
 * @LastEditTime: 2020-12-03 20:17:54
 * @LastEditors: your name
 * @Description: In User Settings Edit
 * @FilePath:
 * \Usersd:\Source\UnrealEngine\Engine\Plugins\Doodle\Source\Doodle\Private\DoodleCommands.cpp
 */
// Copyright Epic Games, Inc. All Rights Reserved.

#include "DoodleCommands.h"

#define LOCTEXT_NAMESPACE "FdoodleModule"

void FDoodleCommands::RegisterCommands() {
  UI_COMMAND(OpenPluginWindow, "Doodle", "Bring up doodle window", EUserInterfaceActionType::Button, FInputGesture());
  UI_COMMAND(
      DoodleImportFbxWindow, "Doodle Import Fbx", "Open Import Fbx Windows", EUserInterfaceActionType::Button,
      FInputGesture()
  );
  UI_COMMAND(
      DoodleVariantWindow, "Doodle Variant", "Open Variant Windows", EUserInterfaceActionType::Button,
      FInputGesture()
  );
  UI_COMMAND(
      DoodleOrganizeWindow, "Doodle Organize", "Open Organize Windows", EUserInterfaceActionType::Button,
      FInputGesture()
  );
  //------
  UI_COMMAND(
      DoodleEffectLibraryWidget, "Doodle Effect", "Open Effect Library Windows", EUserInterfaceActionType::Button,
      FInputGesture()
  );
  UI_COMMAND(
      DoodleGeomCacheFixWindow, "Doodle 骨骼转几何缓存", "Skeletal Mesh to Geometry Cache with normal fix",
      EUserInterfaceActionType::Button, FInputGesture()
  );
}

#undef LOCTEXT_NAMESPACE
