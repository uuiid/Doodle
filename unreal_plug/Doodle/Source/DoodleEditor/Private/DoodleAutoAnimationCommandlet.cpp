// Fill out your copyright notice in the Description page of Project Settings.


#include "DoodleAutoAnimationCommandlet.h"
// #include "Engine.h"
#include "EngineUtils.h"
#include "Engine/Light.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Subsystems/EditorAssetSubsystem.h"
#include "AssetToolsModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Subsystems/EditorActorSubsystem.h"
#include "CineCameraActor.h"
#include "Tracks/MovieSceneSpawnTrack.h"
#include "Sections/MovieSceneSpawnSection.h"
#include "Tracks/MovieSceneCameraCutTrack.h"
#include "Sections/MovieSceneCameraCutSection.h"
#include "MovieSceneToolHelpers.h"
#include "LevelSequenceActor.h"
#include "FbxImporter.h"
#include "MovieSceneToolsUserSettings.h"
#include "AssetImportTask.h"
#include "Factories/FbxFactory.h"
#include "Factories/FbxImportUI.h"
#include "Factories/FbxSkeletalMeshImportData.h"
#include "Animation/SkeletalMeshActor.h"
#include "Tracks/MovieSceneSkeletalAnimationTrack.h"
#include "Tracks/MovieSceneLevelVisibilityTrack.h"
#include "Sections/MovieSceneLevelVisibilitySection.h"
#include "MoviePipelineQueueSubsystem.h"
#include "MovieRenderPipelineSettings.h"
#include "MoviePipelineOutputSetting.h"
#include "MoviePipelinePIEExecutor.h"
#include "MoviePipelineInProcessExecutor.h"
#include "MoviePipelineUtils.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "LevelSequencePlayer.h"
#include "Factories/WorldFactory.h"
#include "MoviePipelineImageSequenceOutput.h"
#include "MoviePipelineDeferredPasses.h"
#include "Engine/LevelStreamingDynamic.h"
#include "EditorLevelUtils.h"
#include "AlembicImportFactory.h"
#include "Materials/MaterialInstanceConstant.h"
///-------------
#include "AbcImportSettings.h"
#include "GeometryCache.h"       //
#include "GeometryCacheActor.h"
#include "GeometryCacheComponent.h"
#include "MovieSceneGeometryCacheTrack.h"
#include "AbcImportSettings.h"
#include "AlembicImportFactory.h"
#include "Tracks/MovieScene3DTransformTrack.h"
#include "Components/LightComponent.h"
#include "Doodle/DoodleAssetsPreview.h"
#include "Rendering/SkeletalMeshLODImporterData.h"
#include "Animation/AnimBoneCompressionSettings.h"
//---

#include "Components/DirectionalLightComponent.h"
#include "MoviePipelineAntiAliasingSetting.h"
#include "MoviePipelineGameOverrideSetting.h"
#include "MoviePipelineConsoleVariableSetting.h"
#include "Kismet/GameplayStatics.h"

#include "FileHelpers.h"
#include "MoviePipelineCameraSetting.h"
#include "MoviePipelineEXROutput.h"
#include "SequencerTools.h"
#include "Components/SpotLightComponent.h"
#include "Materials/MaterialParameterCollection.h"
#include "Engine/SpotLight.h"
#include "Tracks/MovieScene3DAttachTrack.h"
#include "Sections/MovieScene3DAttachSection.h"

// 渲染图片
#include "LODUtilities.h"
#include "MoviePipelineInProcessExecutor.h"
#include "MoviePipelinePIEExecutor.h"
#include "Animation/DebugSkelMeshComponent.h"
#include "Bindings/MovieSceneSpawnableActorBinding.h"
#include "Engine/SkeletalMeshLODSettings.h"
// 导入需要

#include "GroomAsset.h"
#include "InterchangeGenericAnimationPipeline.h"
#include "InterchangeManager.h"
#include "InterchangeSourceData.h"
#include "InterchangeGenericAssetsPipeline.h"
#include "InterchangeGenericMaterialPipeline.h"
#include "InterchangeGenericMeshPipeline.h"
#include "InterchangeGenericTexturePipeline.h"
#include "GeometryCollection/GeometryCollectionParticlesData.h"
#include "Nodes/InterchangeBaseNodeContainer.h"

#include "GroomAsset.h"
#include "GroomBindingAsset.h"
#include "GroomBlueprintLibrary.h"
#include "GroomCache.h"
#include "GroomCacheImportOptions.h"
#include "GroomComponent.h"
#include "MovieSceneGroomCacheSection.h"
#include "MovieSceneGroomCacheTrack.h"
#include "ObjectTools.h"
#include "DNACharacterImporter.h"

UDoodleAutoAnimationCommandlet::UDoodleAutoAnimationCommandlet()
	: Super()
{
	LogToConsole = true;
}

int32 UDoodleAutoAnimationCommandlet::Main(const FString& Params)
{
	TArray<FString> CmdLineTokens;
	TArray<FString> CmdLineSwitches;
	//------------------
	TMap<FString, FString> ParamsMap;
	ParseCommandLine(*Params, CmdLineTokens, CmdLineSwitches, ParamsMap);
	//--------------
	if (const FString& Key = TEXT("Params"); ParamsMap.Contains(Key))
	{
		return RunAutoLight(ParamsMap[Key]);
	}
	if (const FString& Key3 = TEXT("ImportRig"); ParamsMap.Contains(Key3))
	{
		return ImportRig(ParamsMap[Key3]);
	}


	UE_LOG(LogTemp, Error, TEXT("No params field in cmd arguments"));
	return -1;
}

namespace
{
	// 转换材质为对应的版本
	TObjectPtr<UMaterialInterface> ConvertVersion(const TObjectPtr<UObject> In_Outer, const TObjectPtr<UMaterialInterface>& In_Material,
	                                              const FString& In_VersionString, bool bSetMaterialUsage = false)
	{
		auto L_Mat_Path = In_Material->GetPathName();
		check(!In_VersionString.IsEmpty())
		auto L_VersionString_Sub = In_VersionString[0] == '_'
			? In_VersionString.RightChop(1)
			: In_VersionString;
		// 添加后缀后重新按照路径寻找
		auto L_New_Path = FPaths::Combine(FPaths::GetPath(L_Mat_Path), L_VersionString_Sub,
			FPaths::GetBaseFilename(L_Mat_Path) + In_VersionString + FPaths::GetExtension(L_Mat_Path, true) + In_VersionString);
		UE_LOG(LogTemp, Warning, TEXT("find Material version path: %s"), *L_New_Path);
		auto L_New_Material_Object = LoadObject<UMaterialInterface>(In_Outer, L_New_Path);
		if (!L_New_Material_Object) return {};
		UMaterial* L_Mat_Object = Cast<UMaterial>(L_New_Material_Object);
		if (!L_Mat_Object)
		{
			UMaterialInstanceConstant* L_Mat_Instance_Object = Cast<UMaterialInstanceConstant>(L_New_Material_Object);
			L_Mat_Object = L_Mat_Instance_Object->GetMaterial();
		}
		if (L_Mat_Object && bSetMaterialUsage)
		{
			bool L_bHasProperty{true};
			L_Mat_Object->SetMaterialUsage(L_bHasProperty, EMaterialUsage::MATUSAGE_GeometryCache);
			L_Mat_Object->SetMaterialUsage(L_bHasProperty, EMaterialUsage::MATUSAGE_SkeletalMesh);
			L_Mat_Object->SetMaterialUsage(L_bHasProperty, EMaterialUsage::MATUSAGE_MorphTargets);
			L_Mat_Object->PostEditChange();
		}
		return L_New_Material_Object;
	}
}

int UDoodleAutoAnimationCommandlet::ImportRig(const FString& InCondigPath)
{
	TSharedPtr<FJsonObject> JsonObject;
	if (FString JsonString; FFileHelper::LoadFileToString(JsonString, *InCondigPath))
	{
		const TSharedRef<TJsonReader<>> JsonReader = TJsonReaderFactory<>::Create(JsonString);
		FJsonSerializer::Deserialize(JsonReader, JsonObject);
	}
	FString ImportDirPath = JsonObject->GetStringField(TEXT("import_dir"));
	ImportPath = ImportDirPath;
	const FString FbxPath = JsonObject->GetStringField(TEXT("fbx_file"));
	const FString L_BanBen_Suffix = JsonObject->HasField(TEXT("ban_ben_suffix"))
		? JsonObject->GetStringField(TEXT("ban_ben_suffix"))
		: TEXT("");
	FString L_Skin_Path = JsonObject->HasField(TEXT("skin_path"))
		? JsonObject->GetStringField(TEXT("skin_path"))
		: TEXT("");
	FString L_Groom_Path = JsonObject->HasField(TEXT("groom_path"))
		? JsonObject->GetStringField(TEXT("groom_path"))
		: TEXT("");


	const TObjectPtr<USkeletalMesh> L_SkinMesh = LoadObject<USkeletalMesh>(nullptr, *L_Skin_Path);
	const TObjectPtr<USkeleton> L_Skeleton = L_SkinMesh
		? L_SkinMesh->GetSkeleton()
		: nullptr;
	auto [TmpSkeletalMesh, _] = CreateCharacterImportTask(FbxPath, L_Skeleton, false, false);

	if (!TmpSkeletalMesh) // 空, 代表导入的是只有动画, 直接抛出异常失败
	{
		UE_LOG(LogTemp, Error, TEXT("导入的FBX文件 %s 没有生成骨骼网格体"), *FbxPath);
		return -1;
	}

	FScopedSuspendAlternateSkinWeightPreview ScopedSuspendAlternateSkinnWeightPreview(TmpSkeletalMesh);
	FScopedSkeletalMeshPostEditChange ScopedPostEditChange(TmpSkeletalMesh);
	check(TmpSkeletalMesh);


	if (!L_BanBen_Suffix.IsEmpty())
		for (auto&& L_Mat : TmpSkeletalMesh->GetMaterials())
		{
			auto L_New_Material_Object = ConvertVersion(TmpSkeletalMesh, L_Mat.MaterialInterface, L_BanBen_Suffix, true);
			if (!L_New_Material_Object) continue;
			L_Mat.MaterialSlotName = FName{L_Mat.MaterialSlotName.ToString() + L_BanBen_Suffix};
			L_Mat.MaterialInterface = L_New_Material_Object;
		}
	UEditorAssetSubsystem* EditorAssetSubsystem = GEditor->GetEditorSubsystem<UEditorAssetSubsystem>();
	if (!L_Groom_Path.IsEmpty() && EditorAssetSubsystem->DoesDirectoryExist(L_Groom_Path))
	{
		// 生成 UGroomBindingAsset
		TArray<FAssetData> OutAssetData;
		FARFilter L_Filter{};
		L_Filter.PackagePaths.Add(*L_Groom_Path);
		L_Filter.ClassPaths.Add(UGroomAsset::StaticClass()->GetClassPathName());
		IAssetRegistry::Get()->GetAssets(L_Filter, OutAssetData);
		for (FAssetData& InAssetData : OutAssetData)
		{
			UGroomBlueprintLibrary::CreateNewGroomBindingAsset(Cast<UGroomAsset>(InAssetData.GetAsset()), TmpSkeletalMesh);
		}
	}
	UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
	FLODUtilities::RegenerateLOD(TmpSkeletalMesh, GetTargetPlatformManagerRef().GetRunningTargetPlatform(), 3, true, false);
	TmpSkeletalMesh->PostEditChange();
	static USkeletalMeshLODSettings* L_Skin_Mesh_Setting = LoadObject<USkeletalMeshLODSettings>(
		GetTransientPackage(), TEXT("/Doodle/Doodle_LOD_Setting.Doodle_LOD_Setting"));
	TmpSkeletalMesh->SetLODSettings(L_Skin_Mesh_Setting);
	UEditorLoadingAndSavingUtils::SaveDirtyPackages(true, true);
	return 0;
}


int UDoodleAutoAnimationCommandlet::RunAutoLight(const FString& InCondigPath)
{
	FixMaterialProperty();
	FixMaterialParameterCollection();

	//--------------------
	TSharedPtr<FJsonObject> JsonObject;
	if (FString JsonString; FFileHelper::LoadFileToString(JsonString, *InCondigPath))
	{
		const TSharedRef<TJsonReader<>> JsonReader = TJsonReaderFactory<>::Create(JsonString);
		FJsonSerializer::Deserialize(JsonReader, JsonObject);
	}
	//--------------------
	OriginalMapPath = JsonObject->GetStringField(TEXT("original_map"));
	RenderMapPath = JsonObject->GetStringField(TEXT("render_map"));
	CreateMapPath = JsonObject->GetStringField(TEXT("create_map"));
	ImportPath = JsonObject->GetStringField(TEXT("import_dir"));

	SequencePath = JsonObject->GetStringField(TEXT("level_sequence"));
	L_Start = FFrameNumber(JsonObject->GetIntegerField(TEXT("begin_time")));
	L_End = FFrameNumber(JsonObject->GetIntegerField(TEXT("end_time")));
	DestinationPath = JsonObject->GetStringField(TEXT("out_file_dir"));
	MoviePipelineConfigPath = JsonObject->GetStringField(TEXT("movie_pipeline_config"));
	if (const auto L_Size = JsonObject->GetObjectField(TEXT("size")); L_Size.IsValid())
	{
		ImageSize.Height = L_Size->GetIntegerField(TEXT("height"));
		ImageSize.Width = L_Size->GetIntegerField(TEXT("width"));
	}
	Layering = JsonObject->GetBoolField(TEXT("layering"));;
	if (JsonObject->HasField(TEXT("camera_file_path")))
		ImportFiles.Add(FImportFiles2{EImportFilesType2::Camera, JsonObject->GetStringField(TEXT("camera_file_path")), nullptr, {}});

	if (FString L_GroundPretreatmentSequence = JsonObject->HasField(TEXT("ground_pretreatment_sequence"))
		? JsonObject->GetStringField(TEXT("ground_pretreatment_sequence"))
		: TEXT(""); !L_GroundPretreatmentSequence.IsEmpty())
	{
		GroundPretreatmentSequence = LoadObject<ULevelSequence>(this, *L_GroundPretreatmentSequence);
	}

	for (TArray<TSharedPtr<FJsonValue>> JsonFiles = JsonObject->GetArrayField(TEXT("files")); const TSharedPtr<FJsonValue>& JsonFile : JsonFiles)
	{
		TSharedPtr<FJsonObject> Obj = JsonFile->AsObject();
		const FString Path = Obj->GetStringField(TEXT("path"));
		const FString Type = Obj->GetStringField(TEXT("type"));
		if (!FPaths::FileExists(Path)) continue;
		EImportFilesType2 Type2 = EImportFilesType2::Character;
		if (Type == TEXT("char")) Type2 = EImportFilesType2::Character;
		else if (Type == TEXT("geo")) Type2 = EImportFilesType2::Geometry;
		else if (Type == TEXT("groom")) Type2 = EImportFilesType2::Groom;
		else
			return 1;
		USkeleton* L_Skeleton{};
		USkeletalMesh* L_Mesh{};
		if (Obj->HasField(TEXT("skin_path")))
		{
			if (const FString Skin = Obj->GetStringField(TEXT("skin_path")); !Skin.IsEmpty())
			{
				UE_LOG(LogTemp, Log, TEXT("加载骨骼网格体 %s"), *Skin);
				if (const auto SkinMesh = LoadObject<USkeletalMesh>(nullptr, *Skin); SkinMesh)
				{
					L_Skeleton = SkinMesh->GetSkeleton();
					L_Mesh = SkinMesh;
					UE_LOG(LogTemp, Log, TEXT("获取骨骼 %s"), *L_Skeleton->GetFullName());
				}
			}
		}

		FString L_BanBenSuffix = Obj->HasField(TEXT("ban_ben_suffix"))
			? Obj->GetStringField(TEXT("ban_ben_suffix"))
			: TEXT("");
		FString L_GroomBindPath = Obj->HasField(TEXT("groom_bind_path"))
			? Obj->GetStringField(TEXT("groom_bind_path"))
			: TEXT("");
		FString L_GroomName = Obj->HasField(TEXT("groom_name"))
			? Obj->GetStringField(TEXT("groom_name"))
			: TEXT("");

		ImportFiles.Add(FImportFiles2{
			Type2, Path, L_Skeleton, L_Mesh, L_BanBenSuffix, LoadObject<UGroomBindingAsset>(this, *L_GroomBindPath), L_GroomName
		});
		if (Obj->HasField(TEXT("groom_and_bind_map")))
		{
			for (auto& L_Pair : Obj->GetArrayField(TEXT("groom_and_bind_map")))
			{
				auto L_AssetPath = L_Pair->AsObject()->GetStringField(TEXT("groom"));
				auto L_AssetBindingPath = L_Pair->AsObject()->GetStringField(TEXT("bind"));
				ImportFiles.Last().GroomMap.Add(LoadObject<UGroomAsset>(this, *L_AssetPath),
					FImportFiles2GroomMapValue{LoadObject<UGroomBindingAsset>(this, *L_AssetBindingPath), nullptr});
			}
		}
	}
	if (ImportFiles.IsEmpty()) return 1;
	// 排序 , 按照 ImportFiles::type 排序
	ImportFiles.Sort([](const FImportFiles2& A, const FImportFiles2& B)
		{
			return static_cast<int32>(A.Type) < static_cast<int32>(B.Type);
		}
	);

	//--------------------
	UEditorAssetSubsystem* EditorAssetSubsystem = GEditor->GetEditorSubsystem<UEditorAssetSubsystem>();
	if (!EditorAssetSubsystem->DoesAssetExist(OriginalMapPath))
	{
		UE_LOG(LogTemp, Error, TEXT("Original Map Asset File Not Found!"));
	}
	//--------------------
	DeleteAsseet(RenderMapPath);
	DeleteAsseet(CreateMapPath);
	DeleteAsseet(SequencePath);

	FrameTick = TickRate.Numerator / Rate.Numerator;
	// 创建主要的关卡和关卡序列
	OnCreateSequence();
	OnCreateSequenceWorld();
	OnCreateDirectionalLight();
	EditorAssetSubsystem->DuplicateAsset(OriginalMapPath, RenderMapPath);
	TheRenderWorld = LoadObject<UWorld>(nullptr, *RenderMapPath);
	EditorAssetSubsystem->SaveLoadedAssets({TheLevelSequence, TheRenderWorld});
	CommandletHelpers::TickEngine(TheRenderWorld);

	AddGroundPretreatmentSequence();
	AddSequenceWorldToRenderWorld();
	CommandletHelpers::TickEngine(TheRenderWorld);
	OnBuildSequence();
	CommandletHelpers::TickEngine(TheRenderWorld);
	//---------------------
	PostProcessVolumeConfig();
	EditorAssetSubsystem->SaveLoadedAssets({TheLevelSequence, TheRenderWorld});
	CommandletHelpers::TickEngine(TheRenderWorld);
	//-----------------
	OnSaveReanderConfig();
	return 0;
}

void UDoodleAutoAnimationCommandlet::AddGroundPretreatmentSequence() const
{
	if (!GroundPretreatmentSequence) return;

	UMovieSceneSubTrack* NewTrack = TheLevelSequence->GetMovieScene()->FindTrack<UMovieSceneSubTrack>();
	if (NewTrack)
	{
		TheLevelSequence->GetMovieScene()->RemoveTrack(*Cast<UMovieSceneTrack>(NewTrack));
	}
	NewTrack = TheLevelSequence->GetMovieScene()->AddTrack<UMovieSceneSubTrack>();
	UMovieSceneSubSection* NewSection = CastChecked<UMovieSceneSubSection>(NewTrack->CreateNewSection());
	NewSection->SetSequence(GroundPretreatmentSequence);
	NewSection->SetRange(TheLevelSequence->GetMovieScene()->GetPlaybackRange());
	NewTrack->AddSection(*NewSection);
}

void UDoodleAutoAnimationCommandlet::AddSequenceWorldToRenderWorld() const
{
	ULevelStreaming* TempStreamingLevel = NewObject<ULevelStreaming>(TheRenderWorld, ULevelStreamingDynamic::StaticClass(), NAME_None, RF_NoFlags);
	TempStreamingLevel->SetWorldAsset(TheSequenceWorld);
	TheRenderWorld->AddStreamingLevel(TempStreamingLevel);

	//---------------
	UMovieSceneLevelVisibilityTrack* NewTrack = TheLevelSequence->GetMovieScene()->FindTrack<UMovieSceneLevelVisibilityTrack>();
	if (NewTrack)
	{
		TheLevelSequence->GetMovieScene()->RemoveTrack(*Cast<UMovieSceneTrack>(NewTrack));
	}
	NewTrack = TheLevelSequence->GetMovieScene()->AddTrack<UMovieSceneLevelVisibilityTrack>();
	UMovieSceneLevelVisibilitySection* NewSection = CastChecked<UMovieSceneLevelVisibilitySection>(NewTrack->CreateNewSection());
	NewSection->SetRange(TheLevelSequence->GetMovieScene()->GetPlaybackRange());
	NewTrack->AddSection(*NewSection);
	//-----------------
	TArray<FName> LevelNames;
	for (ULevelStreaming* StreamingLevel : TheRenderWorld->GetStreamingLevels())
	{
		if (StreamingLevel && !LevelNames.Contains(StreamingLevel->GetWorldAssetPackageFName()))
		{
			LevelNames.Add(StreamingLevel->GetWorldAssetPackageFName());
		}
	}
	LevelNames.Add(FName{RenderMapPath});
	//-------------
	NewSection->SetLevelNames(LevelNames);

	// Clean up any previous world.  The world should have already been saved
	UWorld* ExistingWorld = GEditor->GetEditorWorldContext().World();

	GEngine->DestroyWorldContext(ExistingWorld);
	ExistingWorld->DestroyWorld(true, TheRenderWorld);

	GWorld = TheRenderWorld;

	TheRenderWorld->WorldType = EWorldType::Editor;

	FWorldContext& WorldContext = GEngine->CreateNewWorldContext(TheRenderWorld->WorldType);
	WorldContext.SetCurrentWorld(TheRenderWorld);

	// add the world to the root set so that the garbage collection to delete replaced actors doesn't garbage collect the whole world
	TheRenderWorld->AddToRoot();

	// initialize the levels in the world
	TheRenderWorld->InitWorld(UWorld::InitializationValues().AllowAudioPlayback(false));
	TheRenderWorld->GetWorldSettings()->PostEditChange();
	TheRenderWorld->UpdateWorldComponents(true, false);

	// UGameplayStatics::OpenLevel(TheRenderWorld, FName{RenderMapPath});
	UGameplayStatics::FlushLevelStreaming(TheRenderWorld);
	CommandletHelpers::TickEngine(TheRenderWorld);
	(void)TheRenderWorld->MarkPackageDirty();
}


void UDoodleAutoAnimationCommandlet::DeleteAsseet(const FString& InPath)
{
	UEditorAssetSubsystem* EditorAssetSubsystem = GEditor->GetEditorSubsystem<UEditorAssetSubsystem>();
	if (EditorAssetSubsystem->DoesAssetExist(InPath))
	{
		EditorAssetSubsystem->DeleteAsset(InPath);
	}
}


void UDoodleAutoAnimationCommandlet::OnCreateSequence()
{
	const FString AssetName = FPaths::GetBaseFilename(SequencePath);

	UPackage* Package = CreatePackage(*SequencePath);
	TheLevelSequence = NewObject<ULevelSequence>(Package, *AssetName, RF_Public | RF_Standalone | RF_Transactional);
	TheLevelSequence->Initialize();
	IAssetRegistry::GetChecked().AssetCreated(TheLevelSequence);
	Package->Modify();

	//--------------------------
	TheLevelSequence->GetMovieScene()->SetDisplayRate(Rate);
	TheLevelSequence->GetMovieScene()->SetTickResolutionDirectly(TickRate);
	//--------------------
	TheLevelSequence->GetMovieScene()->SetWorkingRange((L_Start - 30 - Offset) / Rate, (L_End + 30) / Rate);
	TheLevelSequence->GetMovieScene()->SetViewRange((L_Start - 30 - Offset) / Rate, (L_End + 30) / Rate);
	TheLevelSequence->GetMovieScene()->SetPlaybackRange(TRange<FFrameNumber>{
		(L_Start - Offset) * FrameTick,
		(L_End + 1) * FrameTick
	}, true);
	TheLevelSequence->GetMovieScene()->Modify();
}

void UDoodleAutoAnimationCommandlet::OnCreateSequenceWorld()
{
	UEditorAssetSubsystem* EditorAssetSubsystem = GEditor->GetEditorSubsystem<UEditorAssetSubsystem>();

	UWorldFactory* Factory = NewObject<UWorldFactory>();
	UPackage* Pkg = CreatePackage(*CreateMapPath);
	Pkg->FullyLoad();
	Pkg->MarkPackageDirty();
	const FString PackagePath = FPackageName::GetLongPackagePath(CreateMapPath);
	const FString BaseFileName = FPaths::GetBaseFilename(CreateMapPath);
	//---------------
	const FAssetToolsModule& AssetToolsModule = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools"));
	TheSequenceWorld = CastChecked<UWorld>(AssetToolsModule.Get().CreateAsset(BaseFileName, PackagePath, UWorld::StaticClass(), Factory));
	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	AssetRegistryModule.Get().AssetCreated(TheSequenceWorld);
	//------------------------
	TheSequenceWorld->Modify();
	EditorAssetSubsystem->SaveLoadedAsset(TheSequenceWorld);
	TheSequenceWorld = LoadObject<UWorld>(nullptr, *CreateMapPath);
}

void UDoodleAutoAnimationCommandlet::OnCreateDirectionalLight()
{
	//-----------------------
	MainDirectionalLight = TheSequenceWorld->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator::ZeroRotator);
	MainDirectionalLight->SetBrightness(1.5f);
	MainDirectionalLight->GetLightComponent()->SetLightingChannels(false, true, false);

	// 设置可移动性
	MainDirectionalLight->SetMobility(EComponentMobility::Movable);

	// 设置源角度
	MainDirectionalLight->GetComponent()->SetLightSourceAngle(15);

	// 设置间接光强度
	MainDirectionalLight->GetComponent()->SetIndirectLightingIntensity(0.0f);

	// 设置体积散射光强度
	MainDirectionalLight->GetComponent()->SetVolumetricScatteringIntensity(0.0f);

	// 设置大气太阳光
	MainDirectionalLight->GetComponent()->SetAtmosphereSunLight(false);

	// 设置影响半透明
	MainDirectionalLight->GetComponent()->SetAffectTranslucentLighting(false);

	// 取消投射阴影
	// DirectionalLight1->GetComponent()->SetCastShadows(false);
	// 高光度范围
	// DirectionalLight1->GetComponent()->SetSpecularScale(0.2f);
}

void UDoodleAutoAnimationCommandlet::OnCreateCheckLight()
{
	// 只添加标准灯光环境
	TheSequenceWorld->SpawnActor<ADoodleAssetsPreview>(FVector::ZeroVector, FRotator::ZeroRotator);
}

void UDoodleAutoAnimationCommandlet::ClearAllLight()
{
	UEditorActorSubsystem* EditorActorSubsystem = GEditor->GetEditorSubsystem<UEditorActorSubsystem>();
	TArray<AActor*> Actors;
	for (TActorIterator<ALight> LightItr(TheRenderWorld); LightItr; ++LightItr)
	{
		Actors.Add(*LightItr);
	}
	for (TActorIterator<APostProcessVolume> PoseItr(TheRenderWorld); PoseItr; ++PoseItr)
	{
		Actors.Add(*PoseItr);
	}
	EditorActorSubsystem->DestroyActors(Actors);
	for (auto i = 0; i < 5; ++i)
	{
		GEngine->ForceGarbageCollection(true);
		GEngine->PerformGarbageCollectionAndCleanupActors();
		GEngine->ConditionalCollectGarbage();
		CommandletHelpers::TickEngine(TheRenderWorld);
	}
}

void UDoodleAutoAnimationCommandlet::PostProcessVolumeConfig()
{
	auto G_SetPostProcessVolume = [](APostProcessVolume* In_PostProcessVolume)
		{
			In_PostProcessVolume->Settings.bOverride_BloomIntensity = true;
			In_PostProcessVolume->Settings.bOverride_AutoExposureMinBrightness = true;
			In_PostProcessVolume->Settings.bOverride_AutoExposureMaxBrightness = true;
			In_PostProcessVolume->Settings.bOverride_AutoExposureBias = true;
			In_PostProcessVolume->Settings.bOverride_LocalExposureDetailStrength = true;
			In_PostProcessVolume->Settings.bOverride_Sharpen = true;
			In_PostProcessVolume->Settings.bOverride_ReflectionMethod = true;
			In_PostProcessVolume->Settings.bOverride_LumenReflectionQuality = true;
			In_PostProcessVolume->Settings.bOverride_DynamicGlobalIlluminationMethod = true;
			In_PostProcessVolume->Settings.bOverride_LumenSceneLightingQuality = true;
			In_PostProcessVolume->Settings.bOverride_LumenSceneDetail = true;
			In_PostProcessVolume->Settings.bOverride_LumenFinalGatherQuality = true;
			In_PostProcessVolume->Settings.bOverride_LumenRayLightingMode = true;
			In_PostProcessVolume->Settings.bOverride_LumenMaxReflectionBounces = true;
			In_PostProcessVolume->Settings.BloomIntensity = 0.000000;
			In_PostProcessVolume->Settings.LumenSceneLightingQuality = 2.000000;
			In_PostProcessVolume->Settings.LumenSceneDetail = 2.000000;
			In_PostProcessVolume->Settings.LumenFinalGatherQuality = 4.000000;
			In_PostProcessVolume->Settings.LumenReflectionQuality = 2.000000;
			In_PostProcessVolume->Settings.LumenRayLightingMode = ELumenRayLightingModeOverride::HitLighting;
			In_PostProcessVolume->Settings.LumenMaxReflectionBounces = 3;
			In_PostProcessVolume->Settings.AutoExposureBias = 0.000000;
			In_PostProcessVolume->Settings.AutoExposureMinBrightness = 1.000000;
			In_PostProcessVolume->Settings.AutoExposureMaxBrightness = 1.000000;
			In_PostProcessVolume->Settings.LocalExposureDetailStrength = 1.100000;
			In_PostProcessVolume->Settings.Sharpen = 1.500000;
		};


	APostProcessVolume* L_PostProcessVolume{};
	for (TActorIterator<APostProcessVolume> PoseItr(TheRenderWorld); PoseItr; ++PoseItr)
	{
		L_PostProcessVolume = *PoseItr;
		G_SetPostProcessVolume(L_PostProcessVolume);
	}
	if (!L_PostProcessVolume)
	{
		L_PostProcessVolume = TheRenderWorld->SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator);
		L_PostProcessVolume->bEnabled = true;
		L_PostProcessVolume->bUnbound = true;
		G_SetPostProcessVolume(L_PostProcessVolume);
	}
}


void UDoodleAutoAnimationCommandlet::ImportCamera(const FString& InFbxPath) const
{
	UEditorActorSubsystem* EditorActorSubsystem = GEditor->GetEditorSubsystem<UEditorActorSubsystem>();
	TArray<FMovieSceneBinding> Bindings = TheLevelSequence->GetMovieScene()->GetBindings();
	for (const FMovieSceneBinding& Bind : Bindings)
	{
		if (Bind.GetName().Contains(TEXT("Camera")))
		{
			if (!TheLevelSequence->GetMovieScene()->RemovePossessable(Bind.GetObjectGuid()))
			{
				TheLevelSequence->GetMovieScene()->RemoveSpawnable(Bind.GetObjectGuid());
			}
		}
	}
	//--------------------
	FActorSpawnParameters L_ActorSpawnParameters{};
	L_ActorSpawnParameters.ObjectFlags &= ~RF_Transactional;
	AActor* TempActor = TheSequenceWorld->SpawnActor<ACineCameraActor>(L_ActorSpawnParameters);
	ACineCameraActor* CameraActor = CastChecked<ACineCameraActor>(TempActor);
	CameraActor->GetCineCameraComponent()->FocusSettings.FocusMethod = ECameraFocusMethod::Disable;
	CameraActor->GetCineCameraComponent()->PostProcessSettings.bOverride_MotionBlurAmount = true;
	CameraActor->GetCineCameraComponent()->PostProcessSettings.MotionBlurAmount = 0.1f;
	FGuid CameraGuid = TheLevelSequence->GetMovieScene()->AddPossessable(CameraActor->GetName(), CameraActor->GetClass());
	TheLevelSequence->BindPossessableObject(CameraGuid, *CameraActor, TheSequenceWorld);
	const FMovieSceneBindingReference* L_MovieSceneBindingReference = TheLevelSequence->GetBindingReferences()->GetReference(CameraGuid, 0);
	UMovieSceneCustomBinding* L_Bind = NewObject<UMovieSceneSpawnableActorBinding>()->CreateCustomBindingFromBinding(
		*L_MovieSceneBindingReference, CameraActor, *TheLevelSequence->GetMovieScene());
	L_Bind->SetupDefaults(nullptr, L_MovieSceneBindingReference->ID, *TheLevelSequence->GetMovieScene());
	//---------------
	UMovieSceneSpawnTrack* L_MovieSceneSpawnTrack = TheLevelSequence->GetMovieScene()->AddTrack<UMovieSceneSpawnTrack>(CameraGuid);
	UMovieSceneSpawnSection* L_MovieSceneSpawnSection = CastChecked<UMovieSceneSpawnSection>(L_MovieSceneSpawnTrack->CreateNewSection());
	L_MovieSceneSpawnSection->SetRange(TheLevelSequence->GetMovieScene()->GetPlaybackRange());
	L_MovieSceneSpawnTrack->AddSection(*L_MovieSceneSpawnSection);
	//------------------------
	MovieSceneToolHelpers::CreateCameraCutSectionForCamera(TheLevelSequence->GetMovieScene(), CameraGuid, L_Start);
	UMovieSceneTrack* CameraCutTrack = TheLevelSequence->GetMovieScene()->GetCameraCutTrack();
	UMovieSceneCameraCutSection* CutSection;
	if (CameraCutTrack->GetAllSections().Num() <= 0)
	{
		CutSection = Cast<UMovieSceneCameraCutSection>(CameraCutTrack->CreateNewSection());
		CameraCutTrack->AddSection(*CutSection);
	}
	else
	{
		CutSection = CastChecked<UMovieSceneCameraCutSection>(CameraCutTrack->GetAllSections().Top());
	}
	//--------------------
	CutSection->SetRange(TheLevelSequence->GetMovieScene()->GetPlaybackRange());
	CutSection->SetCameraGuid(CameraGuid);
	FMovieSceneObjectBindingID BindingID = CutSection->GetCameraBindingID();
	//------------------
	FString CameraLabel = CameraActor->GetActorNameOrLabel();
	TMap<FGuid, FString> L_Map{};
	L_Map.Add(BindingID.GetGuid(), CameraLabel);
	//---------------
	ALevelSequenceActor* L_LevelSequenceActor{};
	ULevelSequencePlayer* L_LevelSequencePlayer = ULevelSequencePlayer::CreateLevelSequencePlayer(
		GWorld->PersistentLevel, TheLevelSequence, FMovieSceneSequencePlaybackSettings{}, L_LevelSequenceActor);
	L_LevelSequenceActor->InitializePlayer();
	L_LevelSequencePlayer->Play();
	//-----------------------
	FFBXInOutParameters InOutParams;
	UMovieSceneUserImportFBXSettings* L_ImportFBXSettings = GetMutableDefault<UMovieSceneUserImportFBXSettings>();
	L_ImportFBXSettings->bMatchByNameOnly = false;
	L_ImportFBXSettings->bForceFrontXAxis = false;
	L_ImportFBXSettings->bConvertSceneUnit = false;
	L_ImportFBXSettings->bCreateCameras = false;
	L_ImportFBXSettings->bReplaceTransformTrack = true;
	L_ImportFBXSettings->bReduceKeys = false;
	MovieSceneToolHelpers::ReadyFBXForImport(InFbxPath, L_ImportFBXSettings, InOutParams);
	//---------------------
	UnFbx::FFbxImporter* FbxImporter = UnFbx::FFbxImporter::GetInstance();
	FbxImporter->ImportFromFile(*InFbxPath, FPaths::GetExtension(InFbxPath));
	MovieSceneToolHelpers::ImportFBXCameraToExisting(FbxImporter, TheLevelSequence, L_LevelSequencePlayer, BindingID.GetRelativeSequenceID(), L_Map,
		false, false);
	//---------------------
	bool bValid = MovieSceneToolHelpers::ImportFBXIfReady(GWorld, TheLevelSequence, L_LevelSequencePlayer, BindingID.GetRelativeSequenceID(), L_Map,
		L_ImportFBXSettings, L_ImportFBXSettings->bMatchByNameOnly, InOutParams);
	//----------------
	L_LevelSequencePlayer->Stop();
	// TempActor->Destroy();
	L_LevelSequenceActor->Destroy();
	FbxImporter->ReleaseScene();


	// USequencerToolsFunctionLibrary::ImportLevelSequenceFBX(GWorld, TheLevelSequence, {}, L_ImportFBXSettings, InFbxPath);

	// 获取摄像机角度变化
	Bindings = TheLevelSequence->GetMovieScene()->GetBindings();
	TArray<FRotator> MainLightRot{};
	MainLightRot.Reserve(FMath::Abs((L_End - L_Start).Value) + 1);
	for (const FMovieSceneBinding& Bind : Bindings)
	{
		if (Bind.GetObjectGuid() == BindingID.GetGuid())
		{
			UMovieScene3DTransformTrack* TransformTrack = TheLevelSequence->GetMovieScene()->FindTrack<UMovieScene3DTransformTrack>(
				Bind.GetObjectGuid());
			for (UMovieSceneSection* TheSections : TransformTrack->GetAllSections())
			{
				UMovieScene3DTransformSection* TransformSection = Cast<UMovieScene3DTransformSection>(TheSections);
				if (TransformSection)
				{
					FMovieSceneChannelProxy& SectionChannelProxy = TransformSection->GetChannelProxy();
					TMovieSceneChannelHandle<FMovieSceneDoubleChannel> DoubleChannels[] = {
						SectionChannelProxy.GetChannelByName<FMovieSceneDoubleChannel>("Rotation.X"),
						SectionChannelProxy.GetChannelByName<FMovieSceneDoubleChannel>("Rotation.Y"),
						SectionChannelProxy.GetChannelByName<FMovieSceneDoubleChannel>("Rotation.Z")
					};
					FMovieSceneDoubleChannel* ChannelX = DoubleChannels[0].Get();
					FMovieSceneDoubleChannel* ChannelY = DoubleChannels[1].Get();
					FMovieSceneDoubleChannel* ChannelZ = DoubleChannels[2].Get();

					for (auto Index_L = L_Start; Index_L <= L_End; ++Index_L)
					{
						FRotator CameraRot;
						ChannelX->Evaluate(Index_L, CameraRot.Roll);
						CameraRot.Pitch = -20;
						ChannelZ->Evaluate(Index_L, CameraRot.Yaw);
						CameraRot.Yaw -= 40;
						MainLightRot.Add(CameraRot);
					}
				}
			}
		}
	}
	// 设置主光和辅助光源
	if (!MainLightRot.IsEmpty())
	{
		/// 主光源
		FRotator Rot_Light = MainLightRot.HeapTop();
		Rot_Light.Yaw += 80;
		MainDirectionalLight->SetActorRotation(Rot_Light);
		/// 添加辅助灯光旋转bind
		ASpotLight* L_SpotLight1 = TheSequenceWorld->SpawnActor<ASpotLight>(FVector::ZeroVector, FRotator::ZeroRotator);
		ASpotLight* L_SpotLight = CastChecked<ASpotLight>(
			TheLevelSequence->MakeSpawnableTemplateFromInstance(*L_SpotLight1, L_SpotLight1->GetFName()));
		/// 调整辅助光源属性
		L_SpotLight->SpotLightComponent->bUseInverseSquaredFalloff = false;
		L_SpotLight->SpotLightComponent->bAllowMegaLights = false;
		L_SpotLight->SpotLightComponent->SetInnerConeAngle(80);
		L_SpotLight->SpotLightComponent->SetUseInverseSquaredFalloff(false);
		L_SpotLight->SpotLightComponent->SetAttenuationRadius(16384);
		L_SpotLight->SpotLightComponent->SetOuterConeAngle(80);
		L_SpotLight->GetLightComponent()->SetIndirectLightingIntensity(0.0f);
		L_SpotLight->GetLightComponent()->SetVolumetricScatteringIntensity(0.0f);
		L_SpotLight->GetLightComponent()->SetLightingChannels(false, true, false);
		L_SpotLight->SetMobility(EComponentMobility::Movable);
		L_SpotLight->SetBrightness(1.0f);
		L_SpotLight->Destroy(true);
		FGuid L_GUID = TheLevelSequence->GetMovieScene()->AddSpawnable(L_SpotLight->GetActorLabel(), *L_SpotLight);
		// FMovieSceneSpawnable* L_Spawnable = TheLevelSequence->GetMovieScene()->FindSpawnable(L_GUID);


		// const FGuid L_GUID = TheLevelSequence->GetMovieScene()->AddPossessable(DirectionalLight1->GetActorLabel(), DirectionalLight1->GetClass());
		// TheLevelSequence->BindPossessableObject(L_GUID, *DirectionalLight1, TheSequenceWorld);
		// 添加生成轨道
		UMovieSceneSection* L_Section;
		UMovieSceneSpawnTrack* L_MovieSceneSpawnTrack_Light = TheLevelSequence->GetMovieScene()->AddTrack<UMovieSceneSpawnTrack>(L_GUID);
		L_Section = L_MovieSceneSpawnTrack_Light->CreateNewSection();
		L_MovieSceneSpawnTrack_Light->AddSection(*L_Section);
		CastChecked<UMovieSceneSpawnSection>(L_Section)->SetRange(TheLevelSequence->GetMovieScene()->GetPlaybackRange());


		UMovieScene3DAttachTrack* L_MovieSceneAttachTrack = TheLevelSequence->GetMovieScene()->AddTrack<UMovieScene3DAttachTrack>(L_GUID);
		L_Section = L_MovieSceneAttachTrack->CreateNewSection();
		L_MovieSceneAttachTrack->AddSection(*L_Section);
		CastChecked<UMovieScene3DAttachSection>(L_Section)->SetRange(TheLevelSequence->GetMovieScene()->GetPlaybackRange());
		L_Section->TryModify(true);
		CastChecked<UMovieScene3DConstraintSection>(L_Section)->SetConstraintBindingID(BindingID);

		// 添加变换轨道 
		UMovieScene3DTransformTrack* L_MovieSceneTranformTrack = TheLevelSequence->GetMovieScene()->AddTrack<UMovieScene3DTransformTrack>(L_GUID);
		L_Section = L_MovieSceneTranformTrack->CreateNewSection();
		L_MovieSceneTranformTrack->AddSection(*L_Section);
		CastChecked<UMovieScene3DTransformSection>(L_Section)->SetRange(TheLevelSequence->GetMovieScene()->GetPlaybackRange());
		L_SpotLight1->Destroy(true);

		// if (UMovieScene3DTransformSection* L_MovieScene3DTransformSection = Cast<UMovieScene3DTransformSection>(L_MovieSceneTranformTrack->CreateNewSection()); L_MovieScene3DTransformSection)
		// {
		// 	L_MovieSceneTranformTrack->AddSection(*L_MovieScene3DTransformSection);
		// 	L_MovieScene3DTransformSection->SetRange(TheLevelSequence->GetMovieScene()->GetPlaybackRange());
		// 	FMovieSceneChannelProxy& SectionChannelProxy = L_MovieScene3DTransformSection->GetChannelProxy();
		// 	TMovieSceneChannelHandle<FMovieSceneDoubleChannel> DoubleChannels[] = {SectionChannelProxy.GetChannelByName<FMovieSceneDoubleChannel>("Rotation.X"), SectionChannelProxy.GetChannelByName<FMovieSceneDoubleChannel>("Rotation.Y"), SectionChannelProxy.GetChannelByName<FMovieSceneDoubleChannel>("Rotation.Z")};
		// 	FMovieSceneDoubleChannel* ChannelX = DoubleChannels[0].Get();
		// 	FMovieSceneDoubleChannel* ChannelY = DoubleChannels[1].Get();
		// 	FMovieSceneDoubleChannel* ChannelZ = DoubleChannels[2].Get();
		// 	TArray<FFrameNumber> Times{};
		// 	TArray<FMovieSceneDoubleValue> ValuesX{};
		// 	TArray<FMovieSceneDoubleValue> ValuesY{};
		// 	TArray<FMovieSceneDoubleValue> ValuesZ{};
		// 	for (auto LT = L_Start; LT <= L_End; ++LT)
		// 	{
		// 		Times.Add(LT);
		// 		ValuesX.Add(FMovieSceneDoubleValue{MainLightRot[(LT - L_Start).Value].Roll});
		// 		ValuesY.Add(FMovieSceneDoubleValue{MainLightRot[(LT - L_Start).Value].Pitch});
		// 		ValuesZ.Add(FMovieSceneDoubleValue{MainLightRot[(LT - L_Start).Value].Yaw});
		// 	}
		// 	ChannelX->AddKeys(Times, ValuesX);
		// 	ChannelY->AddKeys(Times, ValuesY);
		// 	ChannelZ->AddKeys(Times, ValuesZ);
		// }
	}
	// L_LevelSequencePlayer->
	// EditorActorSubsystem->DestroyActor(L_LevelSequenceActor);
	// UEditorAssetSubsystem* EditorAssetSubsystem = GEditor->GetEditorSubsystem<UEditorAssetSubsystem>();
	// EditorAssetSubsystem->SaveLoadedAssets({TheLevelSequence, TheRenderWorld});

	L_LevelSequencePlayer->ConditionalBeginDestroy();

	GEngine->ForceGarbageCollection(true);
	GEngine->PerformGarbageCollectionAndCleanupActors();
	GEngine->ConditionalCollectGarbage();
	CommandletHelpers::TickEngine(TheRenderWorld);
}

UGeometryCache* UDoodleAutoAnimationCommandlet::CreateGeometryImportTask(const FString& InFbxPath)
{
	UAssetImportTask* Task = NewObject<UAssetImportTask>(this);
	Task->bAutomated = true;
	//L_Data->GroupName = TEXT("doodle import");
	Task->Filename = InFbxPath;
	FString AbcImportPath = FPaths::Combine(ImportPath, TEXT("Abc"));
	Task->DestinationPath = AbcImportPath;
	Task->bReplaceExisting = true;
	Task->bSave = true;
	//------------------------
	UAlembicImportFactory* k_abc_f = NewObject<UAlembicImportFactory>(Task);
	Task->Factory = k_abc_f;
	UAbcImportSettings* k_abc_stting = NewObject<UAbcImportSettings>(Task);
	k_abc_f->ImportSettings = k_abc_stting;
	//--------------------
	k_abc_stting->ImportType = EAlembicImportType::GeometryCache;
	k_abc_stting->ConversionSettings.bFlipV = true;
	k_abc_stting->ConversionSettings.Scale.X = 1.0;
	k_abc_stting->ConversionSettings.Scale.Y = -1.0;
	k_abc_stting->ConversionSettings.Scale.Z = 1.0;
	k_abc_stting->ConversionSettings.Rotation.X = 90.0;
	k_abc_stting->ConversionSettings.Rotation.Y = 0.0;
	k_abc_stting->ConversionSettings.Rotation.Z = 0.0;
	k_abc_stting->MaterialSettings.bFindMaterials = true;
	//--------------------------
	k_abc_stting->GeometryCacheSettings.bFlattenTracks = true;
	k_abc_stting->GeometryCacheSettings.CompressedTextureCoordinatesNumberOfBits = 24;
	k_abc_stting->SamplingSettings.bSkipEmpty = false; //
	k_abc_stting->SamplingSettings.FrameStart = L_Start.Value; //
	k_abc_stting->SamplingSettings.FrameEnd = L_End.Value; // 
	k_abc_stting->SamplingSettings.FrameSteps = 1; //
	//------------
	k_abc_f->SetAssetImportTask(Task);
	IAssetTools& AssetTools = FModuleManager::GetModuleChecked<FAssetToolsModule>("AssetTools").Get();
	AssetTools.ImportAssetTasks({Task});
	return CastChecked<UGeometryCache>(Task->GetObjects()[0]);
}

TPair<USkeletalMesh*, UAnimSequence*> UDoodleAutoAnimationCommandlet::CreateCharacterImportTask(
	const FString& InFbxPath, const TObjectPtr<USkeleton>& InSkeleton,
	bool bImportAnimations, bool bImportOnlyAnimations)
{
	TPair<USkeletalMesh*, UAnimSequence*> L_Results{};

#define DOODLE_USE_DNA_CHARACTER_IMPORT 1

#if DOODLE_USE_DNA_CHARACTER_IMPORT
	if (!bImportOnlyAnimations)
	{
		FDNACharacterImportRequest L_Request;
		L_Request.FbxFilename = InFbxPath;
		L_Request.DestinationPath = ImportPath;
		L_Request.Mode = EDNACharacterImportMode::LowMemory;
		L_Request.bReplaceExisting = true;
		L_Request.bSaveAssets = true;
		if (InSkeleton)
			L_Request.SkeletonPath = InSkeleton->GetPathName();

		const auto L_ImportResult = FDNACharacterImporter::Run(L_Request);
		if (L_ImportResult.HasError())
		{
			UE_LOG(LogTemp, Error, TEXT("导入的FBX文件 %s 导入失败: %s"), *InFbxPath, *L_ImportResult.GetError().Detail);
			return L_Results;
		}

		const FDNACharacterImportResult& L_Result = L_ImportResult.GetValue();
		if (!L_Result.MeshObjectPath.IsEmpty())
			L_Results.Key = LoadObject<USkeletalMesh>(nullptr, *L_Result.MeshObjectPath);

		if (bImportAnimations)
			UE_LOG(LogTemp, Warning,
			       TEXT("DNA 导入不导入动画, FBX %s 的动画已跳过"), *InFbxPath);
	}
	else
#endif
	{
		UInterchangeManager& L_InterchangeManager = UInterchangeManager::GetInterchangeManager();

		// 2. 创建源数据对象
		UInterchangeSourceData* L_SourceData = NewObject<UInterchangeSourceData>(this);
		L_SourceData->SetFilename(InFbxPath);

		FImportAssetParameters ImportParams;
		ImportParams.bIsAutomated = true; // 关键：静默导入，不显示任何对话框[reference:17]
		ImportParams.bReplaceExisting = true; // 覆盖同名文件[reference:18]
		// ImportParams.bRunSynchronous = true; // 同步执行[reference:19]

		// 4. 配置流水线（导入选项在此设置）
		// 我们手动创建一个通用资产流水线实例来覆盖默认行为
		UInterchangeGenericAssetsPipeline* L_AssetPipeline = NewObject<UInterchangeGenericAssetsPipeline>(L_SourceData);
		L_AssetPipeline->CommonMeshesProperties->bRecomputeNormals = false;
		L_AssetPipeline->CommonMeshesProperties->bRecomputeTangents = false;
		L_AssetPipeline->CommonSkeletalMeshesAndAnimationsProperties->bImportOnlyAnimations = bImportOnlyAnimations;
		L_AssetPipeline->CommonSkeletalMeshesAndAnimationsProperties->Skeleton = InSkeleton;
		L_AssetPipeline->AnimationPipeline->bImportAnimations = bImportAnimations;
		L_AssetPipeline->MaterialPipeline->bImportMaterials = false;
		L_AssetPipeline->MaterialPipeline->SearchLocation = EInterchangeMaterialSearchLocation::UnderRoot;
		L_AssetPipeline->MaterialPipeline->TexturePipeline->bImportTextures = false;
		ImportParams.OverridePipelines.Add(L_AssetPipeline);

		auto L_Result = L_InterchangeManager.ImportAssetWithResult(ImportPath, L_SourceData, ImportParams);
		// L_Result->GetImportedObjects();
		for (UObject* L_Object : L_Result->GetImportedObjects())
		{
			if (L_Object->IsA<USkeletalMesh>())
				L_Results.Key = Cast<USkeletalMesh>(L_Object);
			else if (L_Object->IsA<UAnimSequence>())
				L_Results.Value = Cast<UAnimSequence>(L_Object);
		}
		// 必须有任意一个导入
		checkf(L_Results.Key || L_Results.Value, TEXT("导入失败，未找到骨骼网格或动画序列！"));

		if (L_Results.Key == nullptr && L_Results.Value)
		{
			// 如果没有导入骨骼网格，则尝试从动画序列中获取骨骼网格
			L_Results.Key = L_Results.Value->GetSkeleton()->FindCompatibleMesh();
		}
		if (L_Results.Value == nullptr && L_Results.Key)
		{
			UEditorAssetSubsystem* EditorAssetSubsystem = GEditor->GetEditorSubsystem<UEditorAssetSubsystem>();

			TArray<FAssetData> OutAssetData;
			IAssetRegistry::Get()->GetAssetsByPath(FName(*ImportPath), OutAssetData, false);
			for (const FAssetData& Asset : OutAssetData)
			{
				EditorAssetSubsystem->SaveLoadedAsset(Asset.GetAsset());
				if (UAnimSequence* Anim = Cast<UAnimSequence>(Asset.GetAsset()); Anim && Anim->GetSkeleton() == L_Results.Key->GetSkeleton())
				{
					L_Results.Value = Anim;
					break;
				}
			}
		}
	}
	// if (L_Results.Value) // 如果有动画, 设置动画的压缩设置
	// {
	// 	L_Results.Value->BoneCompressionSettings = LoadObject<UAnimBoneCompressionSettings>(
	// 		L_Results.Value, TEXT("/Engine/Animation/DefaultRecorderBoneCompression.DefaultRecorderBoneCompression"));
	// 	if (L_Results.Value->IsDataModelValid())
	// 	{
	// 		L_Results.Value->CompressCommandletVersion = 0;
	// 		L_Results.Value->ClearAllCachedCookedPlatformData();
	// 		L_Results.Value->CacheDerivedDataForCurrentPlatform();
	// 	}
	// 	(void)L_Results.Value->MarkPackageDirty();
	// }

	return L_Results;
}


UGroomCache* UDoodleAutoAnimationCommandlet::CreateGroomImportTask(const FString& InAbcPath, const FSoftObjectPath& InGroomAssetPath)
{
	FString L_ImportPath = ImportPath / "Groom";
	UAutomatedAssetImportData* L_Data = NewObject<UAutomatedAssetImportData>();
	L_Data->GroupName = TEXT("doodle import");
	L_Data->Filenames.Add(InAbcPath);
	L_Data->DestinationPath = L_ImportPath;
	L_Data->bReplaceExisting = true;
	L_Data->bSkipReadOnly = true;
	L_Data->bReplaceExisting = true;


	TArray<UClass*> L_ImportUiltClasses;
	GetDerivedClasses(UFactory::StaticClass(),
		L_ImportUiltClasses);
	for (auto&& i : L_ImportUiltClasses)
	{
		// i->GetName();
		UE_LOG(LogTemp, Log, TEXT("get class name %s"), *i->GetName());
		if (i->GetName() == "HairStrandsFactory")
			L_Data->Factory = DuplicateObject(i->GetDefaultObject<UFactory>(), L_Data);
	}
	if (!L_Data->Factory) return nullptr;
	TArray<FString> L_String{};
	bool bImportWasCancelled = false;
	auto L_Name = ObjectTools::SanitizeObjectName(FPaths::GetBaseFilename(InAbcPath));
	FString PackageName = ObjectTools::SanitizeInvalidChars(FPaths::Combine(L_ImportPath, L_Name), INVALID_LONGPACKAGE_CHARACTERS);
	UEditorAssetSubsystem* EditorAssetSubsystem = GEditor->GetEditorSubsystem<UEditorAssetSubsystem>();
	if (!EditorAssetSubsystem->DoesDirectoryExist(L_ImportPath))
	{
		EditorAssetSubsystem->MakeDirectory(L_ImportPath);
	}


	UPackage* Pkg = CreatePackage(*PackageName);
	Pkg->MarkAsFullyLoaded();
	Pkg->SetIsExternallyReferenceable(true);
	if (!ensure(Pkg))
	{
		// Failed to create the package to hold this asset for some reason
		return nullptr;
	}
	L_Data->Factory->GetSupportedFileExtensions(L_String);

	L_Data->Factory->AssetImportTask = NewObject<UAssetImportTask>(L_Data);
	UGroomCacheImportOptions* L_Opt = NewObject<UGroomCacheImportOptions>(L_Data->Factory->AssetImportTask);
	L_Data->Factory->AssetImportTask->Options = L_Opt;
	L_Data->Factory->AssetImportTask->bAutomated = true;
	L_Opt->ImportSettings.FrameStart = L_Start.Value;
	L_Opt->ImportSettings.FrameEnd = L_End.Value;
	L_Opt->ImportSettings.ConversionSettings.Rotation.X = -90.0;
	L_Opt->ImportSettings.ConversionSettings.Rotation.Z = 180.0;
	L_Opt->ImportSettings.ConversionSettings.Scale.X = -1.0;
	L_Opt->ImportSettings.bImportGroomCache = true;
	L_Opt->ImportSettings.ImportType = EGroomCacheImportType::Guides;
	L_Opt->ImportSettings.GroomAsset = InGroomAssetPath;
	L_Opt->ImportSettings.bOverrideConversionSettings = true;
	auto L_Obj = L_Data->Factory->ImportObject(L_Data->Factory->ResolveSupportedClass(), Pkg, FName{*L_Name},
		RF_Public | RF_Standalone | RF_Transactional,
		InAbcPath, nullptr, bImportWasCancelled);
	if (!L_Obj)
	{
		UE_LOG(LogTemp, Error, TEXT("导入文件失败, 请检查文件 %s"), *InAbcPath);
		return nullptr;
	}
	// const FAssetToolsModule& AssetToolsModule = FModuleManager::Get().LoadModuleChecked<FAssetToolsModule>("AssetTools");
	// TArray<UObject*> L_Obj = AssetToolsModule.Get().ImportAssetTasks(L_Data);
	UGroomCache* L_GroomCache = CastChecked<UGroomCache>(L_Obj);
	// L_Obj->AddToRoot();
	return L_GroomCache;
}

namespace
{
	struct FImportFiles2GroomMapValue3
	{
		TMap<TObjectPtr<UGroomAsset>, FImportFiles2GroomMapValue> GroomMap;
		TObjectPtr<AActor> Actor;
		TObjectPtr<USkeletalMesh> SkeletonMesh;
		FGuid ActorGuid;
	};
}


void UDoodleAutoAnimationCommandlet::OnBuildSequence()
{
	UEditorAssetSubsystem* EditorAssetSubsystem = GEditor->GetEditorSubsystem<UEditorAssetSubsystem>();
	TMap<TObjectPtr<USkeletalMesh>, FImportFiles2GroomMapValue3> L_SK_Map;
	for (const auto& [Type, Path, Skeleton, Mesh, BanBen,GroomBind,GroomName,GroomMapValue] : ImportFiles)
	{
		switch (Type)
		{
		case EImportFilesType2::Camera:
			ImportCamera(Path);
			break;
		case EImportFilesType2::Geometry:
			{
				auto TempGeometryCache = CreateGeometryImportTask(Path);
				if (!BanBen.IsEmpty())
				{
					for (auto&& L_Material : TempGeometryCache->Materials)
					{
						if (const auto L_Version_Material = ConvertVersion(TempGeometryCache, L_Material, BanBen))
							L_Material =
								L_Version_Material;
          }
          TempGeometryCache->Modify();
					TempGeometryCache->MarkPackageDirty();
				}

				//----------
				AGeometryCacheActor* L_Actor = TheSequenceWorld->SpawnActor<AGeometryCacheActor>(FVector::ZeroVector, FRotator::ZeroRotator);
				L_Actor->SetActorLabel(TempGeometryCache->GetName());
				L_Actor->GetGeometryCacheComponent()->SetGeometryCache(TempGeometryCache);
				L_Actor->GetGeometryCacheComponent()->SetLightingChannels(false, true, false);
				L_Actor->GetGeometryCacheComponent()->SetReceivesDecals(false);
				//---------------------------------
				const FGuid L_GUID = TheLevelSequence->GetMovieScene()->AddPossessable(L_Actor->GetActorLabel(), L_Actor->GetClass());
				TheLevelSequence->BindPossessableObject(L_GUID, *L_Actor, TheSequenceWorld);
				//-----------------------------------
				UMovieSceneSpawnTrack* L_MovieSceneSpawnTrack = TheLevelSequence->GetMovieScene()->AddTrack<UMovieSceneSpawnTrack>(L_GUID);
				UMovieSceneSpawnSection* L_MovieSceneSpawnSection = CastChecked<UMovieSceneSpawnSection>(
					L_MovieSceneSpawnTrack->CreateNewSection());
				L_MovieSceneSpawnTrack->AddSection(*L_MovieSceneSpawnSection);
				//------------------------------
				UMovieSceneGeometryCacheTrack* L_MovieSceneGeoTrack = TheLevelSequence->GetMovieScene()->AddTrack<
					UMovieSceneGeometryCacheTrack>(L_GUID);
				UMovieSceneSection* AnimSection = L_MovieSceneGeoTrack->
					AddNewAnimation(L_Start * FrameTick, L_Actor->GetGeometryCacheComponent());
				AnimSection->SetPreRollFrames(50 * FrameTick);
				L_Actor->Modify();
				//---------------------------Clone----------------------------
				AGeometryCacheActor* L_Actor2 = TheSequenceWorld->SpawnActor<AGeometryCacheActor>(FVector::ZeroVector, FRotator::ZeroRotator);
				L_Actor2->SetActorLabel(TempGeometryCache->GetName() + TEXT("_SH"));
				L_Actor2->GetGeometryCacheComponent()->SetGeometryCache(TempGeometryCache);
				L_Actor2->GetGeometryCacheComponent()->SetLightingChannels(true, false, false);
				L_Actor2->GetGeometryCacheComponent()->SetVisibility(false);
				L_Actor2->GetGeometryCacheComponent()->SetCastHiddenShadow(true);
				const FGuid L_GUID2 = TheLevelSequence->GetMovieScene()->AddPossessable(L_Actor2->GetActorLabel(), L_Actor2->GetClass());
				TheLevelSequence->BindPossessableObject(L_GUID2, *L_Actor2, TheSequenceWorld);
				UMovieSceneSpawnTrack* L_MovieSceneSpawnTrack2 = TheLevelSequence->GetMovieScene()->AddTrack<UMovieSceneSpawnTrack>(L_GUID2);
				UMovieSceneSpawnSection* L_MovieSceneSpawnSection2 = CastChecked<UMovieSceneSpawnSection>(
					L_MovieSceneSpawnTrack2->CreateNewSection());
				L_MovieSceneSpawnTrack2->AddSection(*L_MovieSceneSpawnSection2);
				UMovieSceneGeometryCacheTrack* L_MovieSceneGeoTrack2 = TheLevelSequence->GetMovieScene()->AddTrack<
					UMovieSceneGeometryCacheTrack>(L_GUID2);
				UMovieSceneSection* AnimSection2 = L_MovieSceneGeoTrack2->AddNewAnimation(
					L_Start * FrameTick, L_Actor2->GetGeometryCacheComponent());
				AnimSection2->SetPreRollFrames(50 * FrameTick);
				L_Actor2->Modify();
				//------------------------
				TheLevelSequence->GetMovieScene()->Modify();
				TheLevelSequence->Modify();
				TheSequenceWorld->Modify();
			}
			break;
		case EImportFilesType2::Character:
			{
				const auto AnimSeq = CreateCharacterImportTask(Path, Skeleton, true, true).Value;
				if (!Mesh) continue;
				if (!AnimSeq) continue;
				//------------------
				ASkeletalMeshActor* L_Actor = TheSequenceWorld->SpawnActor<ASkeletalMeshActor>(FVector::ZeroVector, FRotator::ZeroRotator);
				L_Actor->SetActorLabel(Mesh->GetName());
				L_Actor->GetSkeletalMeshComponent()->SetSkeletalMesh(Mesh);
				L_Actor->GetSkeletalMeshComponent()->SetLightingChannels(false, true, false);
				L_Actor->GetSkeletalMeshComponent()->SetReceivesDecals(false);
				L_SK_Map.Add(Mesh, FImportFiles2GroomMapValue3{GroomMapValue, L_Actor, Mesh});
				//---------------------
				const FGuid L_GUID = TheLevelSequence->GetMovieScene()->AddPossessable(L_Actor->GetActorLabel(), L_Actor->GetClass());
				TheLevelSequence->BindPossessableObject(L_GUID, *L_Actor, TheSequenceWorld);
				L_SK_Map[Mesh].ActorGuid = L_GUID;
				//-----------------------
				UMovieSceneSpawnTrack* L_MovieSceneSpawnTrack = TheLevelSequence->GetMovieScene()->AddTrack<UMovieSceneSpawnTrack>(L_GUID);
				UMovieSceneSpawnSection* L_MovieSceneSpawnSection = CastChecked<UMovieSceneSpawnSection>(L_MovieSceneSpawnTrack->CreateNewSection());
				L_MovieSceneSpawnTrack->AddSection(*L_MovieSceneSpawnSection);
				L_MovieSceneSpawnSection->SetRange(TheLevelSequence->GetMovieScene()->GetPlaybackRange());
				UMovieSceneSkeletalAnimationTrack* L_MovieSceneSkeletalAnim = TheLevelSequence->GetMovieScene()->AddTrack<
					UMovieSceneSkeletalAnimationTrack>(L_GUID);
				UMovieSceneSection* AnimSection = L_MovieSceneSkeletalAnim->AddNewAnimationOnRow(L_Start * FrameTick, AnimSeq, -1);
				AnimSection->SetPreRollFrames(50 * FrameTick);
				AnimSection->Modify();
				//--------------------------Clone------------------------
				ASkeletalMeshActor* L_Actor2 = TheSequenceWorld->SpawnActor<ASkeletalMeshActor>(FVector::ZeroVector, FRotator::ZeroRotator);
				L_Actor2->SetActorLabel(Mesh->GetName() + TEXT("_SH"));
				L_Actor2->GetSkeletalMeshComponent()->SetSkeletalMesh(Mesh);
				L_Actor2->GetSkeletalMeshComponent()->SetLightingChannels(true, false, false);
				L_Actor2->GetSkeletalMeshComponent()->SetVisibility(false);
				L_Actor2->GetSkeletalMeshComponent()->SetCastHiddenShadow(true);
				L_Actor2->GetSkeletalMeshComponent()->SetReceivesDecals(false);
				const FGuid L_GUID2 = TheLevelSequence->GetMovieScene()->AddPossessable(L_Actor2->GetActorLabel(), L_Actor2->GetClass());
				TheLevelSequence->BindPossessableObject(L_GUID2, *L_Actor2, TheSequenceWorld);
				UMovieSceneSpawnTrack* L_MovieSceneSpawnTrack2 = TheLevelSequence->GetMovieScene()->AddTrack<UMovieSceneSpawnTrack>(L_GUID2);
				UMovieSceneSpawnSection* L_MovieSceneSpawnSection2 = CastChecked<
					UMovieSceneSpawnSection>(L_MovieSceneSpawnTrack2->CreateNewSection());
				L_MovieSceneSpawnTrack2->AddSection(*L_MovieSceneSpawnSection2);
				L_MovieSceneSpawnSection2->SetRange(TheLevelSequence->GetMovieScene()->GetPlaybackRange());
				UMovieSceneSkeletalAnimationTrack* L_MovieSceneSkeletalAnim2 = TheLevelSequence->GetMovieScene()->AddTrack<
					UMovieSceneSkeletalAnimationTrack>(L_GUID2);
				UMovieSceneSection* AnimSection2 = L_MovieSceneSkeletalAnim2->AddNewAnimationOnRow(L_Start * FrameTick, AnimSeq, -1);
				AnimSection2->SetPreRollFrames(50 * FrameTick);
				AnimSection2->Modify();
				//----------------------
				TheLevelSequence->GetMovieScene()->Modify();
				TheLevelSequence->Modify();
				TheSequenceWorld->Modify();
			}
			break;
		case EImportFilesType2::Groom:
			{
				if (!L_SK_Map.Contains(Mesh))
					break;
				UGroomCache* L_GroomCache = CreateGroomImportTask(Path, GroomBind->GetGroom());
				if (!L_GroomCache) return;

				FImportFiles2GroomMapValue3& L_Value = L_SK_Map[Mesh];
				if (!L_Value.GroomMap.Contains(GroomBind->GetGroom()))
				{
					UE_LOG(LogTemp, Error, TEXT("GroomMap not contains %s"),
						*GroomBind->GetGroom()->GetName());
					break;
				}
				L_Value.GroomMap[GroomBind->GetGroom()].GroomCache = L_GroomCache;
			}
			break;
		}
	}
	// 开始创建 Groom 绑定
	for (auto&& [L_, L_Value] : L_SK_Map)
	{
		AActor* L_Actor = L_Value.Actor;
		for (auto&& [L_GroomAsset, L_GroomCacheOrBind] : L_Value.GroomMap)
		{
			UGroomComponent* L_Com = NewObject<UGroomComponent>(L_Actor, FName(*L_GroomAsset->GetName()), RF_Public | RF_Transactional);
			L_Com->OnComponentCreated();
			L_Actor->AddInstanceComponent(L_Com);
			L_Com->AttachToComponent(L_Actor->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
			L_Com->RegisterComponent();
			// 设置灯光通道为1通道
			L_Com->SetLightingChannels(false, true, false);
			if (L_GroomCacheOrBind.GroomBindingAsset)
				L_Com->SetGroomAsset(L_GroomAsset, L_GroomCacheOrBind.GroomBindingAsset);
			else
				UE_LOG(LogTemp, Error, TEXT("GroomMap not contains GroomCache or GroomBindingAsset for %s"),
				*L_GroomAsset->GetName());
			if (L_GroomCacheOrBind.GroomCache)
			{
				L_Com->SetGroomCache(L_GroomCacheOrBind.GroomCache);
				// 对于 Guides 类型的 GroomCache，需确保 GroomAsset 已启用 SimulationCache，
				// 否则 GetEffectiveGroomCacheType 会返回 None，导致 GroomCache 无效。
				// 此逻辑与 UGroomComponent::PostEditChangeProperty 中对 bGroomCacheChanged 的处理保持一致。
				if (L_GroomCacheOrBind.GroomCache->GetType() == EGroomCacheType::Guides
					&& !L_GroomAsset->GetEnableSimulationCache())
				{
					L_GroomAsset->ValidateSimulationCache();
				}
			}
			L_Com->Modify();
			L_Actor->Modify();
			if (!L_GroomCacheOrBind.GroomCache) continue;
			// 为 GroomComponent 创建独立的 Possessable, 并作为子绑定挂到 Actor 的绑定下
			UMovieScene* L_MovieScene = TheLevelSequence->GetMovieScene();
			const FGuid L_ComGuid = L_MovieScene->AddPossessable(L_Com->GetName(), L_Com->GetClass());
			if (FMovieScenePossessable* L_ComPossessable = L_MovieScene->FindPossessable(L_ComGuid))
			{
				L_ComPossessable->SetParent(L_Value.ActorGuid, L_MovieScene);
				// 子绑定需以父 Actor 为上下文解析, 否则重开文件后组件定位丢失
				TheLevelSequence->BindPossessableObject(L_ComGuid, *L_Com, L_Actor);
				L_ComPossessable->FixupPossessedObjectClass(TheLevelSequence, L_Actor);
			}
			UMovieSceneGroomCacheTrack* L_Track = L_MovieScene->AddTrack<UMovieSceneGroomCacheTrack>(L_ComGuid);
			UMovieSceneGroomCacheSection* L_GroomCacheSection = CastChecked<UMovieSceneGroomCacheSection>(
				L_Track->AddNewAnimation(L_Start * FrameTick, L_Com));
			L_GroomCacheSection->SetPreRollFrames(50 * FrameTick);
			L_GroomCacheSection->Modify();
			(void)TheLevelSequence->MarkPackageDirty();
		}
	}


	UEditorLoadingAndSavingUtils::SaveDirtyPackages(
		true, // bSaveMapPackages: 保存关卡
		true // bSaveContentPackages: 保存内容资产（如材质、蓝图等）
	);
}


void UDoodleAutoAnimationCommandlet::OnBuildCheckScene()
{
	UEditorAssetSubsystem* EditorAssetSubsystem = GEditor->GetEditorSubsystem<UEditorAssetSubsystem>();
	// 先添加相机剪裁
	UMovieSceneTrack* CameraCutTrack = TheLevelSequence->GetMovieScene()->GetCameraCutTrack();
	if (!CameraCutTrack) CameraCutTrack = TheLevelSequence->GetMovieScene()->AddCameraCutTrack(UMovieSceneCameraCutTrack::StaticClass());
	int LSize{};
	for (TActorIterator<ACameraActor> CameraItr{TheRenderWorld}; CameraItr; ++CameraItr)
	{
		LSize = ++LSize;
		UE_LOG(LogTemp, Log, TEXT("ca, name %s"), *CameraItr->GetActorLabel())
	}
	FFrameNumberRange LRange = TheLevelSequence->GetMovieScene()->GetPlaybackRange();
	FFrameNumber LBegin = LRange.GetLowerBoundValue();
	FFrameNumber LFrameSize = LRange.Size<FFrameNumber>();

	int LSize2{};
	for (TActorIterator<ACameraActor> CameraItr{TheRenderWorld}; CameraItr; ++CameraItr)
	{
		FGuid CameraGuid = TheLevelSequence->GetMovieScene()->AddPossessable(CameraItr->GetActorLabel(), CameraItr->GetClass());
		TheLevelSequence->BindPossessableObject(CameraGuid, **CameraItr, TheRenderWorld);
		//---------------
		UMovieSceneSpawnTrack* L_MovieSceneSpawnTrack = TheLevelSequence->GetMovieScene()->AddTrack<UMovieSceneSpawnTrack>(CameraGuid);
		UMovieSceneSpawnSection* L_MovieSceneSpawnSection = CastChecked<UMovieSceneSpawnSection>(L_MovieSceneSpawnTrack->CreateNewSection());
		L_MovieSceneSpawnSection->SetRange(FFrameNumberRange{LBegin + (LFrameSize / LSize) * LSize2, LBegin + (LFrameSize / LSize) * (LSize2 + 1)});
		L_MovieSceneSpawnTrack->AddSection(*L_MovieSceneSpawnSection);

		//创建相机剪裁切换
		UMovieSceneCameraCutSection* NewSection = Cast<UMovieSceneCameraCutSection>(CameraCutTrack->CreateNewSection());
		NewSection->SetRange(FFrameNumberRange{LBegin + (LFrameSize / LSize) * LSize2, LBegin + (LFrameSize / LSize) * (LSize2 + 1)});
		NewSection->SetCameraGuid(CameraGuid);
		CameraCutTrack->AddSection(*NewSection);

		++LSize2;
	}

	EditorAssetSubsystem->SaveLoadedAssets({TheLevelSequence, TheSequenceWorld});
}

void UDoodleAutoAnimationCommandlet::OnSaveReanderConfig()
{
	UEditorAssetSubsystem* EditorAssetSubsystem = GEditor->GetEditorSubsystem<UEditorAssetSubsystem>();

	const FString ConfigName = FPaths::GetBaseFilename(MoviePipelineConfigPath);
	//------------
	UMoviePipelinePrimaryConfig* Config = LoadObject<UMoviePipelinePrimaryConfig>(nullptr, *MoviePipelineConfigPath);
	if (!Config)
	{
		UPackage* Package = CreatePackage(*MoviePipelineConfigPath);
		Config = NewObject<UMoviePipelinePrimaryConfig>(Package, *ConfigName, RF_Public | RF_Standalone | RF_Transactional);
		IAssetRegistry::GetChecked().AssetCreated(Config);
		Package->Modify();
	}

	// 基本设置 ----------------------
	UMoviePipelineOutputSetting* OutputSetting = Cast<UMoviePipelineOutputSetting>(
		Config->FindOrAddSettingByClass(UMoviePipelineOutputSetting::StaticClass()));
	OutputSetting->OutputDirectory.Path = DestinationPath;
	OutputSetting->FileNameFormat = FPaths::GetBaseFilename(DestinationPath) + ".{frame_number}";
	OutputSetting->OutputResolution.X = ImageSize.Width;
	OutputSetting->OutputResolution.Y = ImageSize.Height;
	OutputSetting->bUseCustomFrameRate = true;
	OutputSetting->OutputFrameRate = Rate;

	if (UMoviePipelineImageSequenceOutput_JPG* FormatSetting = Config->FindSetting<UMoviePipelineImageSequenceOutput_JPG>())
	{
		Config->RemoveSetting(FormatSetting);
	}
	UMoviePipelineDeferredPassBase* L_DeferredPass = Cast<UMoviePipelineDeferredPassBase>(
		Config->FindOrAddSettingByClass(UMoviePipelineDeferredPassBase::StaticClass()));
	if (Layering)
	{
		// 景深设置
		Config->FindOrAddSettingByClass(UMoviePipelineImageSequenceOutput_EXR::StaticClass());
		UMaterialInstanceConstant* L_CraneBaseMaterial = LoadObject<UMaterialInstanceConstant>(
			nullptr, TEXT("/Doodle/tongdao/depth_of_field_Inst.depth_of_field_Inst"));
		L_DeferredPass->AdditionalPostProcessMaterials.Empty();
		L_DeferredPass->AdditionalPostProcessMaterials.Emplace(FMoviePipelinePostProcessPass{.bEnabled = true, .Material = L_CraneBaseMaterial});
		// 添加object ID layer(这个只能从反射中寻找, 无法直接引入头文件)
		for (TObjectIterator<UClass> It{}; It; ++It)
		{
			if (It->IsChildOf(UMoviePipelineSetting::StaticClass()))
			{
				UE_LOG(LogTemp, Log, TEXT("Find MoviePipelineObjectIdRenderPass %s"), *It->GetName());
				if (It->GetName() == "MoviePipelineObjectIdRenderPass")
				{
					Config->FindOrAddSettingByClass(*It);
				}
			}
		}
		// 去除png输出
		if (UMoviePipelineImageSequenceOutput_PNG* FormatSetting = Config->FindSetting<UMoviePipelineImageSequenceOutput_PNG>())
			Config->RemoveSetting(FormatSetting);
	}
	else
	{
		UMoviePipelineImageSequenceOutput_PNG* L_Png = Cast<UMoviePipelineImageSequenceOutput_PNG>(
			Config->FindOrAddSettingByClass(UMoviePipelineImageSequenceOutput_PNG::StaticClass()));
		L_Png->bWriteAlpha = false;
	}

	// 设置控制台变量
	if (UMoviePipelineConsoleVariableSetting* ConsoleVar = Cast<UMoviePipelineConsoleVariableSetting>(
		Config->FindOrAddSettingByClass(UMoviePipelineConsoleVariableSetting::StaticClass())))
	{
		ConsoleVar->AddOrUpdateConsoleVariable("r.MotionBlurQuality", 0.0);
		ConsoleVar->AddOrUpdateConsoleVariable("r.BloomQuality", 5.0);
		ConsoleVar->AddOrUpdateConsoleVariable("r.DepthOfFieldQuality", 5.0);
		ConsoleVar->AddOrUpdateConsoleVariable("r.ShadowQuality", 5.0);
		ConsoleVar->AddOrUpdateConsoleVariable("r.ScreenPercentage", 100.0);
	}

	// 设置抗拒齿方法
	if (UMoviePipelineAntiAliasingSetting* AntiAliasing = Cast<UMoviePipelineAntiAliasingSetting>(
		Config->FindOrAddSettingByClass(UMoviePipelineAntiAliasingSetting::StaticClass())); AntiAliasing)
	{
		AntiAliasing->SpatialSampleCount = 1;
		AntiAliasing->TemporalSampleCount = 1;
		AntiAliasing->bOverrideAntiAliasing = true;
		AntiAliasing->AntiAliasingMethod = EAntiAliasingMethod::AAM_TSR;
		AntiAliasing->bRenderWarmUpFrames = true;
		AntiAliasing->EngineWarmUpCount = 128;
		AntiAliasing->RenderWarmUpCount = 0;
	}
	if (UMoviePipelineGameOverrideSetting* GameOver = Cast<UMoviePipelineGameOverrideSetting>(
		Config->FindOrAddSettingByClass(UMoviePipelineGameOverrideSetting::StaticClass())); GameOver)
	{
		GameOver->bCinematicQualitySettings = true;
		GameOver->TextureStreaming = EMoviePipelineTextureStreamingMethod::None;
	}
	// 摄像机
	if (UMoviePipelineCameraSetting* Camera = Cast<UMoviePipelineCameraSetting>(
		Config->FindOrAddSettingByClass(UMoviePipelineCameraSetting::StaticClass())); Camera)
	{
		Camera->ShutterTiming = EMoviePipelineShutterTiming::FrameClose;
		Camera->OverscanPercentage = 0.0;
	}
	//-------------------------Save
	Config->SetFlags(RF_Public | RF_Transactional | RF_Standalone);
	Config->MarkPackageDirty();
	//--------------------------
	FAssetRegistryModule::AssetCreated(Config);
	EditorAssetSubsystem->SaveLoadedAsset(Config);
}

void UDoodleAutoAnimationCommandlet::FixMaterialProperty()
{
	FARFilter LFilter{};
	LFilter.bIncludeOnlyOnDiskAssets = false;
	LFilter.bRecursivePaths = true;
	LFilter.bRecursiveClasses = true;
	LFilter.PackagePaths = TArray<FName>{FName{TEXT("/Game/Character/")}, FName{TEXT("/Game/Prop/")}};
	LFilter.ClassPaths.Add(UMaterial::StaticClass()->GetClassPathName());

	TArray<UObject*> L_Save{};
	UE_LOG(LogTemp, Log, TEXT("开始修正材质参数"));
	IAssetRegistry::Get()->EnumerateAssets(LFilter, [&](const FAssetData& InAss) -> bool
		{
			if (FPaths::IsUnderDirectory(InAss.PackageName.ToString(), TEXT("/Game/Character/")) || FPaths::IsUnderDirectory(
				InAss.PackageName.ToString(), TEXT("/Game/Prop/")))
			{
				if (UMaterial* L_Mat = Cast<UMaterial>(InAss.GetAsset()))
				{
					bool L_bHasProperty{true};
					L_Mat->SetMaterialUsage(L_bHasProperty, EMaterialUsage::MATUSAGE_GeometryCache);
					L_Mat->SetMaterialUsage(L_bHasProperty, EMaterialUsage::MATUSAGE_SkeletalMesh);
					L_Mat->SetMaterialUsage(L_bHasProperty, EMaterialUsage::MATUSAGE_MorphTargets);
					UE_LOG(LogTemp, Log, TEXT("修正材质参数 %s"), *InAss.PackageName.ToString());

					L_Save.Add(L_Mat);
				};
			}
			return true;
		});
	UE_LOG(LogTemp, Log, TEXT("修正材质参数完成"));

	UEditorAssetSubsystem* EditorAssetSubsystem = GEditor->GetEditorSubsystem<UEditorAssetSubsystem>();
	EditorAssetSubsystem->SaveLoadedAssets(L_Save);
}

void UDoodleAutoAnimationCommandlet::FixMaterialParameterCollection()
{
	FARFilter LFilter{};
	LFilter.bIncludeOnlyOnDiskAssets = false;
	LFilter.bRecursivePaths = true;
	LFilter.bRecursiveClasses = true;
	LFilter.ClassPaths.Add(UMaterialParameterCollection::StaticClass()->GetClassPathName());
	IAssetRegistry::Get()->EnumerateAssets(LFilter, [&](const FAssetData& InAss) -> bool
		{
			UObject* LObj = InAss.GetAsset();
			return true;
		});
}


void UDoodleAutoRender::Main(float)
{
	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	if (!AssetRegistryModule.Get().IsLoadingAssets())
	{
		// 去除回调
		FSlateApplication::Get().OnPreTick().Remove(OnPreTickDelegateHandle);
		// 解析参数
		FString L_MoviePipelineConfig{};
		FString L_LevelSequence{};
		// FString L_WorldAssetPath{};
		FParse::Value(FCommandLine::Get(), TEXT("-DoodleMoviePipelineConfig="), L_MoviePipelineConfig);
		FParse::Value(FCommandLine::Get(), TEXT("-DoodleLevelSequence="), L_LevelSequence);
		const FSoftObjectPath L_MoviePipelineConfigPath{L_MoviePipelineConfig};
		const FSoftObjectPath L_LevelSequencePath{L_LevelSequence};

		// 创建执行器
		UMoviePipelinePIEExecutor* L_ProcessExecutor = NewObject<UMoviePipelinePIEExecutor>(GetTransientPackage());
		L_ProcessExecutor->OnExecutorFinished().AddUObject(this, &UDoodleAutoRender::OnEnd);

		// if (ULevelSequence* L_Sequence = Cast<ULevelSequence>(L_LevelSequencePath.TryLoad()); !L_Sequence)
		// {
		// 	UE_LOG(LogTemp, Warning, TEXT("Sequence not found: %s"), *L_LevelSequence);
		// 	return OnEnd(nullptr, false);
		// }

		UMoviePipelineQueueSubsystem* L_MoviePipelineQueueSubsystem = GEditor->GetEditorSubsystem<UMoviePipelineQueueSubsystem>();

		UMoviePipelinePrimaryConfig* L_Config = CastChecked<UMoviePipelinePrimaryConfig>(L_MoviePipelineConfigPath.TryLoad());
		UMoviePipelineQueue* L_OutQueue = L_MoviePipelineQueueSubsystem->GetQueue();
		UMoviePipelineExecutorJob* NewJob = L_OutQueue->AllocateNewJob(UMoviePipelineExecutorJob::StaticClass());
		// Only the default job type is supported right now.
		NewJob->Sequence = L_LevelSequencePath;
		NewJob->SetConfiguration(L_Config);
		if (GWorld)
			NewJob->Map = FSoftObjectPath(GWorld);

		L_ProcessExecutor->AddToRoot();
		// L_ProcessExecutor->SetMoviePipelineClass(UMoviePipeline::StaticClass());
		// L_OutQueue->Rename(nullptr, L_ProcessExecutor);
		// 开始执行
		L_MoviePipelineQueueSubsystem->RenderQueueWithExecutorInstance(L_ProcessExecutor);
	}
}

bool UDoodleAutoRender::HasRenderParam()
{
	FString L_MoviePipelineConfig{};
	FString L_LevelSequence{};
	// FString L_WorldAssetPath{};
	FParse::Value(FCommandLine::Get(), TEXT("-DoodleMoviePipelineConfig="), L_MoviePipelineConfig);
	FParse::Value(FCommandLine::Get(), TEXT("-DoodleLevelSequence="), L_LevelSequence);
	// FParse::Value(FCommandLine::Get(), TEXT("DoodleWorldAssetPath"), L_WorldAssetPath);
	return L_MoviePipelineConfig.Len() > 0 && L_LevelSequence.Len() > 0;
}

void UDoodleAutoRender::OnEnd(UMoviePipelineExecutorBase*, bool)
{
	FPlatformMisc::RequestExitWithStatus(false, 0);
}


//"D:\\Program Files\\Epic Games\\UE_5.2\\Engine\\Binaries\\Win64\\UnrealEditor-Cmd.exe" "D:/Users/Administrator/Documents/Unreal Projects/MyProject/MyProject.uproject" -skipcompile -run=DoodleAutoAnimation  -Params=D:/test_files/test_ue_auto_main/out.json
//"D:\\Program Files\\Epic Games\\UE_5.2\\Engine\\Binaries\\Win64\\UnrealEditor-Cmd.exe" "D:/Users/Administrator/Documents/Unreal Projects/MyProject/MyProject.uproject" -skipcompile -run=DoodleAutoAnimation  -Check=E:/Doodle/build/test_ue_check.json
//"D:\\Program Files\\Epic Games\\UE_5.2\\Engine\\Binaries\\Win64\\UnrealEditor-Cmd.exe" "D:/Users/Administrator/Documents/Unreal Projects/MyProject/MyProject.uproject" -skipcompile -run=DoodleAutoAnimation  -Check=E:/Doodle/build/test_ue_check_secen.json
//UnrealEditor-Cmd.exe D:\\Users\\Administrator\\Documents\\Unreal Projects\\MyProject\\MyProject.uproject -skipcompile -run=DoodleAutoAnimation  -Params=E:/AnimationImport/DBXY_EP360_SC001_AN/out.json
