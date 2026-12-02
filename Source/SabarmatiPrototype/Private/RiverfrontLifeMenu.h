#pragma once

#include "CoreMinimal.h"

class SWidget;
class UWorld;
class ARiverfrontPartner;

enum class ERiverfrontLifeMenu : uint8 { Wallet, Wardrobe, Shop, FittingRoom };
enum class ERiverfrontPartnerAction : uint8 { Talk, Walk, HoldHands, Hug, Kiss, Wait, Chai, VisitBungalow, GetReady, Wardrobe };
DECLARE_DELEGATE_OneParam(FRiverfrontPartnerChoice, ERiverfrontPartnerAction);

struct FRiverfrontLifeChoice
{
    FName Tag;
    FString Label;
    FSimpleDelegate OnChoose;
};

TSharedRef<SWidget> MakeRiverfrontLifeMenu(UWorld& World, ERiverfrontLifeMenu Page, const FString& ProfileSlot,
    FSimpleDelegate OnChanged, FSimpleDelegate OnClose, FSimpleDelegate OnPartnerCollection = {}, ARiverfrontPartner* DressingPartner = nullptr);

TSharedRef<SWidget> MakeRiverfrontPartnerMenu(const FString& Name, int32 Connection, int32 SharedActivities,
    bool bFollowing, bool bHoldingHands, bool bAtBungalow, bool bCanInvite, const FString& ReadyLabel, bool bCanHelpChange, FRiverfrontPartnerChoice OnChoice, FSimpleDelegate OnClose);

TSharedRef<SWidget> MakeRiverfrontChoiceMenu(const FString& Title, const FString& Detail,
    const TArray<FRiverfrontLifeChoice>& Choices, FSimpleDelegate OnClose, const FString& PhotoPath = {});
