#pragma once

#include "CoreMinimal.h"

class SWidget;
class UWorld;

enum class ERiverfrontLifeMenu : uint8 { Wallet, Wardrobe, Shop, FittingRoom };
enum class ERiverfrontPartnerAction : uint8 { Talk, Walk, Wait, Chai };
DECLARE_DELEGATE_OneParam(FRiverfrontPartnerChoice, ERiverfrontPartnerAction);

TSharedRef<SWidget> MakeRiverfrontLifeMenu(UWorld& World, ERiverfrontLifeMenu Page, const FString& ProfileSlot,
    FSimpleDelegate OnChanged, FSimpleDelegate OnClose);

TSharedRef<SWidget> MakeRiverfrontPartnerMenu(const FString& Name, int32 Connection, int32 SharedActivities,
    bool bFollowing, bool bCanInvite, FRiverfrontPartnerChoice OnChoice, FSimpleDelegate OnClose);
