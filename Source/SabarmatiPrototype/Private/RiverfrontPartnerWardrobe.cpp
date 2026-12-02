#include "RiverfrontPlayerController.h"
#include "RiverfrontFirstMorningWorld.h"
#include "RiverfrontBungalowWorld.h"
#include "RiverfrontLifeMenu.h"
#include "RiverfrontLifeProfile.h"
#include "RiverfrontPartner.h"

#include "Engine/World.h"
#include "TimerManager.h"
#include "Widgets/SWidget.h"

bool ARiverfrontPlayerController::CanAssistPartner(bool bFittingRoom) const
{
    const auto* Person = Partner.Get();
    const auto* Walker = Cast<ARiverfrontCharacter>(GetPawn());
    if (!Person || !Walker || bCitySites || !bLifeActive) return false;
    const FVector Point = bFittingRoom ? FRiverfrontFirstMorningWorld::FittingRoomPoint()
        : FRiverfrontBungalowWorld::Contains(Walker->GetActorLocation()) ? FRiverfrontBungalowWorld::WardrobePoint()
        : FRiverfrontFirstMorningWorld::WardrobePoint();
    const double Reach = bFittingRoom ? 126. : 286.;
    if (FVector::DistSquared(Walker->GetActorLocation(), Point) > FMath::Square(Reach)
        || FVector::DistSquared(Walker->GetActorLocation(), Person->GetActorLocation()) > FMath::Square(195.)) return false;
    FCollisionQueryParams Sight(SCENE_QUERY_STAT(PartnerWardrobe), false, Walker);
    Sight.AddIgnoredActor(Person);
    const FVector Eye(0,0,45);
    return !GetWorld()->LineTraceTestByChannel(
        Walker->GetActorLocation()+Eye, Person->GetActorLocation()+Eye, ECC_Visibility, Sight);
}

void ARiverfrontPlayerController::OpenPartnerCollection(bool bFittingRoom)
{
    if (Screen != EScreen::Life) return;
    CloseLifeMenu();
    TArray<FRiverfrontLifeChoice> Choices;
    if (bFittingRoom && CanAssistPartner(true))
        Choices.Add({TEXT("ShopPartnerWardrobe"), TEXT("Help change one garment"),
            FSimpleDelegate::CreateUObject(this,&ThisClass::OpenAssistedWardrobe)});
    for (const auto& Item : RiverfrontLife::PartnerCatalog())
    {
        const FString Price = FText::AsNumber(Item.PriceRupees).ToString();
        Choices.Add({Item.Id, FString::Printf(TEXT("%s   ·   ₹%s"), *Item.Label, *Price),
            FSimpleDelegate::CreateUObject(this, &ARiverfrontPlayerController::ShowPartnerCheckout, Item.Id, bFittingRoom)});
    }
    ShowLifeOverlay(MakeRiverfrontChoiceMenu(TEXT("Partner collection"), TEXT("Sutra Cloth House"),
        Choices, FSimpleDelegate::CreateUObject(this, &ARiverfrontPlayerController::ResumeDrive)));
}

void ARiverfrontPlayerController::ShowPartnerCheckout(FName Item, bool bFittingRoom)
{
    const auto* Garment = RiverfrontLife::FindItem(Item);
    const auto* Profile = RiverfrontLife::Load(ProfileSlot);
    const auto* Person = Partner.Get();
    if (!Garment || !Profile) return;
    const FString Name = Person ? Person->PartnerName() : TEXT("your partner");
    const FString Price = FText::AsNumber(Garment->PriceRupees).ToString();
    const bool bOwned = Profile->PartnerOwnedItems.Contains(Item);
    TArray<FRiverfrontLifeChoice> Choices;
    if (bFittingRoom && CanAssistPartner(true) && !bPartnerPreview)
        Choices.Add({TEXT("TryPartnerGarment"), TEXT("Help try it on"),
            FSimpleDelegate::CreateUObject(this, &ARiverfrontPlayerController::BeginPartnerChanging, Item, true)});
    if (bOwned)
        Choices.Add({TEXT("BuyPartnerCash"), TEXT("Wear again"),
            FSimpleDelegate::CreateUObject(this, &ARiverfrontPlayerController::BuyPartnerGarment, Item, false)});
    else
    {
        Choices.Add({TEXT("BuyPartnerCash"), FString::Printf(TEXT("Buy for %s   ·   ₹%s cash"), *Name, *Price),
            FSimpleDelegate::CreateUObject(this, &ARiverfrontPlayerController::BuyPartnerGarment, Item, false)});
        Choices.Add({TEXT("BuyPartnerBank"), FString::Printf(TEXT("Buy for %s   ·   ₹%s bank"), *Name, *Price),
            FSimpleDelegate::CreateUObject(this, &ARiverfrontPlayerController::BuyPartnerGarment, Item, true)});
    }
    RemoveOverlay();
    ShowLifeOverlay(MakeRiverfrontChoiceMenu(Garment->Label, Name + TEXT("’s wardrobe"),
        Choices, FSimpleDelegate::CreateUObject(this, &ARiverfrontPlayerController::ClosePartnerCheckout)));
}

void ARiverfrontPlayerController::ClosePartnerCheckout()
{
    if (bPartnerPreview)
    {
        bPartnerPreview = false;
        if (const auto* Profile = RiverfrontLife::Load(ProfileSlot)) SetUpPartner(*Profile);
    }
    ResumeDrive();
}

void ARiverfrontPlayerController::BuyPartnerGarment(FName Item, bool bFromBank)
{
    const FText Error = RiverfrontLife::BuyForPartner(ProfileSlot, Item, bFromBank);
    ClosePartnerCheckout();
    if (!Error.IsEmpty()) { Notice(Error.ToString()); return; }
    const auto* Profile = RiverfrontLife::Load(ProfileSlot);
    if (Profile) SetUpPartner(*Profile);
    if (const auto* Garment = RiverfrontLife::FindItem(Item))
        Notice(Garment->Label + TEXT(" added to your partner’s wardrobe"));
}

void ARiverfrontPlayerController::HelpPartnerGetReady()
{
    const auto* Profile = RiverfrontLife::Load(ProfileSlot);
    const auto* Person = Partner.Get();
    if (!Profile || !Person) return;
    bChangingIntoSleepwear = !Profile->bPartnerSleepwear;
    FName Top = Profile->PartnerTop;
    if (Top.IsNone()) Top = Person->GetAvatarGender()==ERiverfrontGender::Male ? TEXT("shirt-indigo") : TEXT("tee-jade");
    BeginPartnerChanging(bChangingIntoSleepwear ? FName(TEXT("tee-ecru")) : Top, false);
}

void ARiverfrontPlayerController::BeginPartnerChanging(FName Item, bool bFittingRoom)
{
    if (Screen == EScreen::Life) ResumeDrive();
    auto* Walker = Cast<ARiverfrontCharacter>(GetPawn());
    auto* Person = Partner.Get();
    const auto* Profile = RiverfrontLife::Load(ProfileSlot);
    if (bPartnerChanging || !CanAssistPartner(bFittingRoom) || !Walker || !Person || !Profile) return;
    if (!Profile->HeldWardrobeItem.IsNone())
    {
        Notice(TEXT("Put away the garment in your hand first."));
        return;
    }
    if (!Walker->SupportsClothingChange() || !Person->SupportsClothingChange())
    {
        Notice(TEXT("This avatar rig needs its own garment handoff animation."));
        return;
    }
    Person->StopWalk();
    bPartnerFollowing = false;
    bPartnerTeaPlanned = false;
    bPartnerChanging = true;
    bChangeInShop = bFittingRoom;
    ChangingPartnerTop = Item;
    PriorPartnerTop = Person->GetWardrobeOutfit();
    PartnerChangeStage = 0;
    PartnerChangeStart = GetWorld()->GetTimeSeconds();
    const FVector Across = Person->GetActorLocation() - Walker->GetActorLocation();
    Walker->SetActorRotation(FRotator(0, Across.Rotation().Yaw, 0));
    Person->SetActorRotation(FRotator(0, (-Across).Rotation().Yaw, 0));
    Walker->SetFittingPose(true);
    Person->SetFittingPose(true);
    SetIgnoreMoveInput(true);
    SetIgnoreLookInput(true);
    Notice(FString(Person->PartnerName()) + TEXT(" · Could you pass me that top?"));
    GetWorldTimerManager().SetTimer(PartnerChangeTimer, this, &ARiverfrontPlayerController::TickPartnerChanging, .035f, true);
}

void ARiverfrontPlayerController::TickPartnerChanging()
{
    auto* Walker = Cast<ARiverfrontCharacter>(GetPawn());
    auto* Person = Partner.Get();
    const float Progress = FMath::Clamp(float((GetWorld()->GetTimeSeconds()-PartnerChangeStart)/3.75),0.f,1.f);
    if (Walker && Person && Progress < 1.f)
    {
        if (Progress >= .24f && PartnerChangeStage == 0)
        {
            Person->PreviewTop(RiverfrontLife::BaseLayer);
            Walker->ShowHeldWardrobeItem(PriorPartnerTop);
            Walker->PoseHeldWardrobeItem();
            PartnerChangeStage = 1;
        }
        if (Progress >= .43f && PartnerChangeStage == 1)
        {
            Walker->ShowHeldWardrobeItem(ChangingPartnerTop);
            Walker->PoseHeldWardrobeItem();
            PartnerChangeStage = 2;
        }
        if (Progress >= .58f && PartnerChangeStage == 2)
        {
            Walker->ShowHeldWardrobeItem(NAME_None);
            Walker->EndChangingPose();
            Person->ShowHeldWardrobeItem(ChangingPartnerTop);
            Person->PoseHeldWardrobeItem();
            PartnerChangeStage = 3;
        }
        if (Progress >= .76f && PartnerChangeStage == 3)
        {
            Person->ShowHeldWardrobeItem(NAME_None);
            Person->PreviewTop(ChangingPartnerTop);
            PartnerChangeStage = 4;
        }
        const float Sleeve = FMath::Sin(2.f*PI*Progress);
        const float Lift = .72f * FMath::Abs(Sleeve);
        if (PartnerChangeStage != 3)
            Person->PoseChangingSleeves(Lift, RiverfrontLife::IsPullover(PartnerChangeStage < 2 ? PriorPartnerTop : ChangingPartnerTop) ? 1.f : 0.f, Sleeve);
        return;
    }
    GetWorldTimerManager().ClearTimer(PartnerChangeTimer);
    bPartnerChanging = false;
    SetIgnoreMoveInput(false);
    SetIgnoreLookInput(false);
    if (Walker)
    {
        Walker->ShowHeldWardrobeItem(NAME_None);
        Walker->SetFittingPose(false);
    }
    if (!Person) return;
    Person->ShowHeldWardrobeItem(NAME_None);
    // A long frame may cross all transfer marks in a single tick.
    Person->PreviewTop(ChangingPartnerTop);
    Person->SetFittingPose(false);
    if (bChangeInShop)
    {
        bPartnerPreview = true;
        ShowPartnerCheckout(ChangingPartnerTop, true);
        return;
    }
    const FText Error = RiverfrontLife::SetPartnerSleepwear(ProfileSlot, bChangingIntoSleepwear);
    if (const auto* Profile = RiverfrontLife::Load(ProfileSlot)) SetUpPartner(*Profile);
    if (!Error.IsEmpty()) Notice(Error.ToString());
    else RecordPartnerActivity(FString(Person->PartnerName()) + TEXT(" · Thanks for the help."));
}
