#pragma once

#include "CoreMinimal.h"

class SWidget;
class UWorld;

enum class ERiverfrontLifeMenu : uint8 { Wallet, Wardrobe, Shop, FittingRoom };
enum class ERiverfrontPartnerAction : uint8 { Talk, Walk, Wait, Chai, GetReady };
DECLARE_DELEGATE_OneParam(FRiverfrontPartnerChoice, ERiverfrontPartnerAction);

struct FRiverfrontLifeChoice
{
    FName Tag;
    FString Label;
    FSimpleDelegate OnChoose;
};

TSharedRef<SWidget> MakeRiverfrontLifeMenu(UWorld& World, ERiverfrontLifeMenu Page, const FString& ProfileSlot,
    FSimpleDelegate OnChanged, FSimpleDelegate OnClose, FSimpleDelegate OnPartnerCollection = {});

TSharedRef<SWidget> MakeRiverfrontPartnerMenu(const FString& Name, int32 Connection, int32 SharedActivities,
    bool bFollowing, bool bCanInvite, const FString& ReadyLabel, FRiverfrontPartnerChoice OnChoice, FSimpleDelegate OnClose);

TSharedRef<SWidget> MakeRiverfrontChoiceMenu(const FString& Title, const FString& Detail,
    const TArray<FRiverfrontLifeChoice>& Choices, FSimpleDelegate OnClose, const FString& PhotoPath = {});
