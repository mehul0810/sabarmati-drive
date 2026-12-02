#include "SabarmatiMetaHumanTools.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Animation/Skeleton.h"
#include "Engine/Blueprint.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "K2Node_CallFunction.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "PackageTools.h"
#include "RiverfrontCharacter.h"
#include "RiverfrontPartner.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace
{
bool CreateOrUpdatePawnBlueprint(
    const FString& PackagePath,
    UClass* ParentClass,
    UClass* InterfaceClass)
{
    const FString AssetName = FPackageName::GetLongPackageAssetName(PackagePath);
    UPackage* Package = CreatePackage(*PackagePath);
    if (!Package || !ParentClass || !InterfaceClass)
    {
        return false;
    }
    Package->FullyLoad();

    UBlueprint* Blueprint = FindObject<UBlueprint>(Package, *AssetName);
    if (Blueprint)
    {
        Blueprint->ParentClass = ParentClass;
    }
    else
    {
        Blueprint = FKismetEditorUtilities::CreateBlueprint(
            ParentClass,
            Package,
            *AssetName,
            BPTYPE_Normal,
            UBlueprint::StaticClass(),
            UBlueprintGeneratedClass::StaticClass());
        if (!Blueprint)
        {
            return false;
        }
        FAssetRegistryModule::AssetCreated(Blueprint);
    }

    const bool bImpl = FBlueprintEditorUtils::ImplementNewInterface(Blueprint, InterfaceClass->GetClassPathName());
    UE_LOG(LogTemp, Display, TEXT("SabarmatiMetaHumanTools: ImplementNewInterface(%s) -> %d, FunctionGraphs=%d, Interfaces=%d"),
        *InterfaceClass->GetClassPathName().ToString(), bImpl ? 1 : 0, Blueprint->FunctionGraphs.Num(), Blueprint->ImplementedInterfaces.Num());

    UEdGraph* TargetGraph = nullptr;
    for (UEdGraph* Graph : Blueprint->FunctionGraphs)
    {
        UE_LOG(LogTemp, Display, TEXT("  FunctionGraph: %s"), Graph ? *Graph->GetFName().ToString() : TEXT("<null>"));
        if (Graph && Graph->GetFName() == TEXT("Get_PropertiesForAnimation"))
        {
            TargetGraph = Graph;
            break;
        }
    }
    if (!TargetGraph)
    {
        for (const FBPInterfaceDescription& Desc : Blueprint->ImplementedInterfaces)
        {
            UE_LOG(LogTemp, Display, TEXT("  InterfaceDesc: %s Graphs=%d"), *GetNameSafe(Desc.Interface), Desc.Graphs.Num());
            for (UEdGraph* Graph : Desc.Graphs)
            {
                UE_LOG(LogTemp, Display, TEXT("    DescGraph: %s"), Graph ? *Graph->GetFName().ToString() : TEXT("<null>"));
                if (Graph && Graph->GetFName() == TEXT("Get_PropertiesForAnimation"))
                {
                    TargetGraph = Graph;
                    break;
                }
            }
        }
    }
    if (!TargetGraph)
    {
        for (TFieldIterator<UFunction> It(InterfaceClass, EFieldIteratorFlags::IncludeSuper); It; ++It)
        {
            UE_LOG(LogTemp, Display, TEXT("  InterfaceUFunction: %s (CanOverride=%d CanEvent=%d)"),
                *It->GetFName().ToString(),
                UEdGraphSchema_K2::CanKismetOverrideFunction(*It) ? 1 : 0,
                UEdGraphSchema_K2::FunctionCanBePlacedAsEvent(*It) ? 1 : 0);
        }
    }

    if (!TargetGraph)
    {
        UE_LOG(LogTemp, Error, TEXT("SabarmatiMetaHumanTools: Missing Get_PropertiesForAnimation graph on %s"), *PackagePath);
        return false;
    }

    UK2Node_FunctionEntry* EntryNode = nullptr;
    UK2Node_FunctionResult* ResultNode = nullptr;
    TArray<UEdGraphNode*> NodesToRemove;
    for (UEdGraphNode* Node : TargetGraph->Nodes)
    {
        if (UK2Node_FunctionEntry* Entry = Cast<UK2Node_FunctionEntry>(Node))
        {
            EntryNode = Entry;
        }
        else if (UK2Node_FunctionResult* Result = Cast<UK2Node_FunctionResult>(Node))
        {
            ResultNode = Result;
        }
        else if (Node)
        {
            NodesToRemove.Add(Node);
        }
    }
    for (UEdGraphNode* Node : NodesToRemove)
    {
        FBlueprintEditorUtils::RemoveNode(Blueprint, Node, true);
    }

    if (!EntryNode || !ResultNode)
    {
        return false;
    }

    UFunction* FillFunc = ARiverfrontCharacter::StaticClass()->FindFunctionByName(TEXT("FillMotionProperties"));
    if (!FillFunc)
    {
        UE_LOG(LogTemp, Error, TEXT("SabarmatiMetaHumanTools: ARiverfrontCharacter::FillMotionProperties UFunction missing"));
        return false;
    }

    UK2Node_CallFunction* CallNode = NewObject<UK2Node_CallFunction>(TargetGraph);
    CallNode->SetFromFunction(FillFunc);
    CallNode->NodePosX = 240;
    CallNode->NodePosY = 0;
    TargetGraph->AddNode(CallNode, false, false);
    CallNode->CreateNewGuid();
    CallNode->PostPlacedNewNode();
    CallNode->AllocateDefaultPins();

    // Wire exec pins when graph is non-pure
    UEdGraphPin* EntryThen = EntryNode->FindPin(UEdGraphSchema_K2::PN_Then);
    UEdGraphPin* ResultExec = ResultNode->FindPin(UEdGraphSchema_K2::PN_Execute);
    if (EntryThen && ResultExec)
    {
        if (UEdGraphPin* CallExec = CallNode->FindPin(UEdGraphSchema_K2::PN_Execute))
        {
            UEdGraphPin* CallThen = CallNode->FindPin(UEdGraphSchema_K2::PN_Then);
            EntryThen->MakeLinkTo(CallExec);
            if (CallThen)
            {
                CallThen->MakeLinkTo(ResultExec);
            }
        }
        else
        {
            EntryThen->MakeLinkTo(ResultExec);
        }
    }

    UEdGraphPin* OutStructPin = CallNode->FindPin(TEXT("OutProperties"));
    UEdGraphPin* ReturnStructPin = ResultNode->FindPin(UEdGraphSchema_K2::PN_ReturnValue);
    if (!ReturnStructPin)
    {
        for (UEdGraphPin* Pin : ResultNode->Pins)
        {
            if (Pin && Pin->Direction == EGPD_Input && Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Struct)
            {
                ReturnStructPin = Pin;
                break;
            }
        }
    }

    if (!OutStructPin || !ReturnStructPin)
    {
        UE_LOG(LogTemp, Error, TEXT("SabarmatiMetaHumanTools: Missing struct pin on FillMotionProperties or ResultNode"));
        return false;
    }

    OutStructPin->MakeLinkTo(ReturnStructPin);
    CallNode->NotifyPinConnectionListChanged(OutStructPin);

    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipSave);
    Package->MarkPackageDirty();

    FSavePackageArgs SaveArgs;
    SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
    const FString Filename = FPackageName::LongPackageNameToFilename(PackagePath, FPackageName::GetAssetPackageExtension());
    return UPackage::SavePackage(Package, Blueprint, *Filename, SaveArgs);
}
}
#endif

#if WITH_EDITOR
UObject* USabarmatiMetaHumanTools::SaveTransientObjectAsAsset(UObject* SourceObject, const FString& LongPackageName)
{
    if (!SourceObject || !FPackageName::IsValidLongPackageName(LongPackageName))
    {
        return nullptr;
    }

    const FString AssetName = FPackageName::GetLongPackageAssetName(LongPackageName);
    if (AssetName.IsEmpty())
    {
        return nullptr;
    }

    UPackage* Package = CreatePackage(*LongPackageName);
    if (!Package)
    {
        return nullptr;
    }
    Package->FullyLoad();

    if (UObject* Existing = FindObject<UObject>(Package, *AssetName))
    {
        Existing->ClearFlags(RF_Public | RF_Standalone);
        Existing->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
    }

    if (UTexture2D* SrcTex = Cast<UTexture2D>(SourceObject))
    {
        FTexturePlatformData* PlatformData = SrcTex->GetPlatformData();
        const EPixelFormat PixelFormat = SrcTex->GetPixelFormat();
        const int32 SizeX = SrcTex->GetSizeX();
        const int32 SizeY = SrcTex->GetSizeY();
        if (!SrcTex->Source.IsValid() && PlatformData && PlatformData->Mips.Num() > 0 && SizeX > 0 && SizeY > 0)
        {
            FTexture2DMipMap& Mip0 = PlatformData->Mips[0];
            const int64 BulkSize = Mip0.BulkData.GetBulkDataSize();
            const void* RawData = Mip0.BulkData.LockReadOnly();
            TArray<uint8> CopiedPixels;
            ETextureSourceFormat SourceFormat = TSF_Invalid;
            if (RawData && BulkSize > 0)
            {
                const int64 NumPixels = int64(SizeX) * int64(SizeY);
                if (PixelFormat == PF_B8G8R8A8 && BulkSize >= NumPixels * 4)
                {
                    SourceFormat = TSF_BGRA8;
                    CopiedPixels.Append(reinterpret_cast<const uint8*>(RawData), NumPixels * 4);
                }
                else if (PixelFormat == PF_R8G8B8A8 && BulkSize >= NumPixels * 4)
                {
                    SourceFormat = TSF_BGRA8;
                    CopiedPixels.SetNumUninitialized(NumPixels * 4);
                    const uint8* Src = reinterpret_cast<const uint8*>(RawData);
                    uint8* Dst = CopiedPixels.GetData();
                    for (int64 i = 0; i < NumPixels; ++i)
                    {
                        Dst[i * 4 + 0] = Src[i * 4 + 2];
                        Dst[i * 4 + 1] = Src[i * 4 + 1];
                        Dst[i * 4 + 2] = Src[i * 4 + 0];
                        Dst[i * 4 + 3] = Src[i * 4 + 3];
                    }
                }
                else if (PixelFormat == PF_G8 && BulkSize >= NumPixels)
                {
                    SourceFormat = TSF_G8;
                    CopiedPixels.Append(reinterpret_cast<const uint8*>(RawData), NumPixels);
                }
                else if (PixelFormat == PF_FloatRGBA && BulkSize >= NumPixels * 8)
                {
                    SourceFormat = TSF_RGBA16F;
                    CopiedPixels.Append(reinterpret_cast<const uint8*>(RawData), NumPixels * 8);
                }
            }
            Mip0.BulkData.Unlock();

            if (SourceFormat != TSF_Invalid && CopiedPixels.Num() > 0)
            {
                UTexture2D* NewTex = NewObject<UTexture2D>(Package, *AssetName, RF_Public | RF_Standalone);
                if (!NewTex)
                {
                    return nullptr;
                }
                NewTex->SRGB = SrcTex->SRGB;
                NewTex->CompressionSettings = SrcTex->CompressionSettings;
                NewTex->LODGroup = SrcTex->LODGroup;
                NewTex->MipGenSettings = TMGS_FromTextureGroup;
                NewTex->Filter = SrcTex->Filter;
                NewTex->AddressX = SrcTex->AddressX;
                NewTex->AddressY = SrcTex->AddressY;
                NewTex->Source.Init(SizeX, SizeY, 1, 1, SourceFormat, CopiedPixels.GetData());
                NewTex->UpdateResource();

                FAssetRegistryModule::AssetCreated(NewTex);
                Package->MarkPackageDirty();

                FSavePackageArgs SaveArgs;
                SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
                const FString Filename = FPackageName::LongPackageNameToFilename(LongPackageName, FPackageName::GetAssetPackageExtension());
                if (!UPackage::SavePackage(Package, NewTex, *Filename, SaveArgs))
                {
                    return nullptr;
                }
                return NewTex;
            }
            UE_LOG(LogTemp, Error, TEXT("SaveTransientObjectAsAsset: Unsupported transient texture PixelFormat=%d (%dx%d, bytes=%lld) for %s"),
                int32(PixelFormat), SizeX, SizeY, BulkSize, *LongPackageName);
        }
    }

    FObjectDuplicationParameters DupParams(SourceObject, Package);
    DupParams.DestName = FName(*AssetName);
    DupParams.FlagMask = RF_AllFlags & ~RF_Transient;
    DupParams.ApplyFlags = RF_Public | RF_Standalone;
    DupParams.bAssignExternalPackages = false;

    UObject* SavedObject = StaticDuplicateObjectEx(DupParams);
    if (!SavedObject)
    {
        return nullptr;
    }

    SavedObject->ClearFlags(RF_Transient);
    SavedObject->SetFlags(RF_Public | RF_Standalone);
    if (UTexture2D* Tex = Cast<UTexture2D>(SavedObject))
    {
        if (Tex->Source.IsValid())
        {
            Tex->UpdateResource();
        }
    }

    FAssetRegistryModule::AssetCreated(SavedObject);
    Package->MarkPackageDirty();

    FSavePackageArgs SaveArgs;
    SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
    const FString Filename = FPackageName::LongPackageNameToFilename(LongPackageName, FPackageName::GetAssetPackageExtension());
    if (!UPackage::SavePackage(Package, SavedObject, *Filename, SaveArgs))
    {
        return nullptr;
    }
    return SavedObject;
}

bool USabarmatiMetaHumanTools::CreateSabarmatiPawnBlueprints()
{
    UBlueprint* InterfaceBP = LoadObject<UBlueprint>(nullptr, TEXT("/Game/Blueprints/BPI_SandboxCharacter_Pawn.BPI_SandboxCharacter_Pawn"));
    UClass* InterfaceClass = InterfaceBP ? InterfaceBP->GeneratedClass.Get() : nullptr;
    if (!InterfaceClass)
    {
        InterfaceClass = LoadClass<UObject>(nullptr, TEXT("/Game/Blueprints/BPI_SandboxCharacter_Pawn.BPI_SandboxCharacter_Pawn_C"));
    }
    if (!InterfaceClass)
    {
        UE_LOG(LogTemp, Error, TEXT("CreateSabarmatiPawnBlueprints: Failed to load BPI_SandboxCharacter_Pawn"));
        return false;
    }

    const bool bPlayerOk = CreateOrUpdatePawnBlueprint(
        TEXT("/Game/Sabarmati/MetaHumans/BP_SabarmatiPlayer"),
        ARiverfrontCharacter::StaticClass(),
        InterfaceClass);
    const bool bPartnerOk = CreateOrUpdatePawnBlueprint(
        TEXT("/Game/Sabarmati/MetaHumans/BP_SabarmatiPartner"),
        ARiverfrontPartner::StaticClass(),
        InterfaceClass);
    return bPlayerOk && bPartnerOk;
}

bool USabarmatiMetaHumanTools::AssignSkeletalMeshSkeleton(USkeletalMesh* Mesh, USkeleton* Skeleton)
{
    if (!Mesh || !Skeleton)
    {
        return false;
    }
    Mesh->SetSkeleton(Skeleton);
    Mesh->MarkPackageDirty();
    return true;
}
#endif
