#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "SabarmatiMetaHumanTools.generated.h"

UCLASS()
class SABARMATIPROTOTYPE_API USabarmatiMetaHumanTools : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
#if WITH_EDITOR
    UFUNCTION(BlueprintCallable, Category="Sabarmati|MetaHumanTools")
    static UObject* SaveTransientObjectAsAsset(UObject* SourceObject, const FString& LongPackageName);

    UFUNCTION(BlueprintCallable, Category="Sabarmati|MetaHumanTools")
    static bool CreateSabarmatiPawnBlueprints();

    UFUNCTION(BlueprintCallable, Category="Sabarmati|MetaHumanTools")
    static bool AssignSkeletalMeshSkeleton(class USkeletalMesh* Mesh, class USkeleton* Skeleton);
#endif
};
