#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "RiverfrontResidentAppearance.h"
#include "RiverfrontCalendar.h"
#include "RiverfrontLocalProfile.generated.h"

UENUM()
enum class ERiverfrontWearSlot : uint8 { Top, Bottom, Accessory, InnerTop, InnerBottom, Shoes, Socks };

/** Single-device profile. The game does not ask for credentials or communicate with a server. */
UCLASS()
class SABARMATIPROTOTYPE_API URiverfrontLocalProfile : public USaveGame
{
    GENERATED_BODY()

public:
    static constexpr int32 CurrentSchema = 5;
    static FString CleanDisplayName(const FString& Input);

    UPROPERTY(SaveGame)
    FString DisplayName;

    UPROPERTY(SaveGame) TArray<FName> VisitedSites;
    UPROPERTY(SaveGame) float BestRiverRunSeconds=0.f;

    UPROPERTY(SaveGame) int64 CashRupees = 0;
    UPROPERTY(SaveGame) int64 BankRupees = 0;
    UPROPERTY(SaveGame) TArray<FName> OwnedItems;
    UPROPERTY(SaveGame) FName EquippedOutfit;
    UPROPERTY(SaveGame) FName EquippedBottom;
    UPROPERTY(SaveGame) FName EquippedInnerTop;
    UPROPERTY(SaveGame) FName EquippedInnerBottom;
    UPROPERTY(SaveGame) FName EquippedShoes;
    UPROPERTY(SaveGame) FName EquippedSocks;
    UPROPERTY(SaveGame) FName EquippedAccessory;
    UPROPERTY(SaveGame) FName HeldWardrobeItem;
    // Tagged saves written before the avatar selector inherit the original resident.
    UPROPERTY(SaveGame) ERiverfrontGender AvatarGender = ERiverfrontGender::Male;
    UPROPERTY(SaveGame) FName AppearanceTone;
    UPROPERTY(SaveGame) bool bCroppedHair = false;
    UPROPERTY(SaveGame) FString LastReceipt;
    UPROPERTY(SaveGame) bool bFirstMorningSeen = false;
    UPROPERTY(SaveGame) bool bHasLifeCheckpoint = false;
    UPROPERTY(SaveGame) FName CheckpointDistrict;
    UPROPERTY(SaveGame) FVector CheckpointLocation = FVector::ZeroVector;
    UPROPERTY(SaveGame) float CheckpointYaw = 0.f;
    UPROPERTY(SaveGame) bool bPrintDeliveryActive = false;
    UPROPERTY(SaveGame) int32 CompletedPrintDeliveries = 0;
    UPROPERTY(SaveGame) int32 PartnerConnection = 100;
    UPROPERTY(SaveGame) int32 SharedPartnerActivities = 0;
    UPROPERTY(SaveGame) bool bSharedPorchSong = false;
    UPROPERTY(SaveGame) TArray<FName> PartnerOwnedItems;
    UPROPERTY(SaveGame) FName PartnerTop;
    UPROPERTY(SaveGame) bool bPartnerSleepwear = false;
    // Missing slots inherit the day or sleep outfit of older saves. An explicitly empty slot stays empty.
    UPROPERTY(SaveGame) TMap<ERiverfrontWearSlot, FName> PartnerLayers;
    UPROPERTY(SaveGame) FName PartnerHeldItem;
    UPROPERTY(SaveGame) FString PhoneWallpaper;
    UPROPERTY(SaveGame) TMap<FName, int32> FilmBookmarks;
    UPROPERTY(SaveGame) int64 GameMinute = RiverfrontCalendar::Morning;
    UPROPERTY(SaveGame) bool bClockRunning = true;
    UPROPERTY(SaveGame) int64 LastBathMinute = RiverfrontCalendar::Morning;

    // A legacy save can omit fields equal to its original class defaults.
    UPROPERTY(SaveGame)
    int32 Schema = 1;
};
