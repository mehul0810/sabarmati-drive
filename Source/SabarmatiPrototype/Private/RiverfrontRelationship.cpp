#include "RiverfrontPlayerController.h"
#include "RiverfrontFirstMorningWorld.h"
#include "RiverfrontLifeMenu.h"
#include "RiverfrontLifeProfile.h"
#include "RiverfrontPartner.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "Widgets/SWidget.h"

namespace
{
ACameraActor* FrameConversation(UWorld& World, const AActor& Player, const AActor& Partner)
{
    const FVector Centre = (Player.GetActorLocation() + Partner.GetActorLocation()) * .5 + FVector(0, 0, 28.);
    const FVector Across = (Partner.GetActorLocation() - Player.GetActorLocation()).GetSafeNormal2D();
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Across);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PartnerCamera), false, &Player);
    Query.AddIgnoredActor(&Partner);
    for (double Sign : {-1., 1.})
    {
        const FVector Eye = Centre + Side * (246. * Sign) - Across * 86. + FVector(0, 0, 39.);
        FHitResult Hit;
        if (World.SweepSingleByChannel(Hit, Centre, Eye, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(12.), Query))
            continue;
        const FVector ScreenRight = FVector::CrossProduct(FVector::UpVector, (Centre - Eye).GetSafeNormal2D());
        if (auto* Camera=World.SpawnActor<ACameraActor>(Eye, (Centre + ScreenRight * 28. - Eye).Rotation()))
        {
            Camera->GetCameraComponent()->SetFieldOfView(62.f);
            return Camera;
        }
    }
    return nullptr;
}
}

void ARiverfrontPlayerController::SetUpPartner(const URiverfrontLocalProfile& Profile)
{
    if (!bLifeActive) return;
    if (!Partner.IsValid())
    {
        FVector Home = FRiverfrontFirstMorningWorld::PartnerAtHome();
        if (const APawn* Player=GetPawn(); Player && FVector::DistSquared(Player->GetActorLocation(),Home)<FMath::Square(82.))
            Home += FVector(0, -102, 0);
        const double Yaw = (FRiverfrontFirstMorningWorld::Bedside() - Home).Rotation().Yaw;
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
        Partner = GetWorld()->SpawnActor<ARiverfrontPartner>(Home, FRotator(0, Yaw, 0), Spawn);
    }
    if (auto* Person=Partner.Get()) Person->MatchPlayer(Profile.AvatarGender, Profile.PartnerTop, Profile.bPartnerSleepwear);
}

void ARiverfrontPlayerController::OpenPartnerMenu()
{
    const auto* Person = Partner.Get();
    const auto* Profile = RiverfrontLife::Load(ProfileSlot);
    const APawn* Player = GetPawn();
    if (!Person || !Player || !Profile || IsShowingMenu() || !GetWorld()->GetGameViewport()) return;
    if (auto* Camera = FrameConversation(*GetWorld(), *Player, *Person))
    {
        PartnerCamera = Camera;
        SetViewTarget(Camera);
        if (PlayerCameraManager)
        {
            PlayerCameraManager->SetGameCameraCutThisFrame();
            PlayerCameraManager->UpdateCamera(0.f);
        }
    }
    const bool bHasChai = Sites.ContainsByPredicate([](const FRiverSite& Site) { return Site.Kind==ERiverSiteKind::Tea; });
    const FString ReadyLabel = CanAssistPartner(false)
        ? Profile->bPartnerSleepwear ? TEXT("Help get dressed") : TEXT("Help get ready for bed") : TEXT("");
    ShowLifeOverlay(MakeRiverfrontPartnerMenu(Person->PartnerName(), Profile->PartnerConnection,
        Profile->SharedPartnerActivities, Person->IsFollowing(), bHasChai, ReadyLabel,
        FRiverfrontPartnerChoice::CreateUObject(this, &ARiverfrontPlayerController::ChoosePartnerAction),
        FSimpleDelegate::CreateUObject(this, &ARiverfrontPlayerController::ClosePartnerMenu)));
}

void ARiverfrontPlayerController::ClosePartnerMenu()
{
    if (auto* Camera = PartnerCamera.Get())
    {
        SetViewTarget(GetPawn());
        Camera->Destroy();
        PartnerCamera.Reset();
    }
    ResumeDrive();
}

void ARiverfrontPlayerController::ChoosePartnerAction(ERiverfrontPartnerAction Action)
{
    auto* Person = Partner.Get();
    auto* Player = Cast<ARiverfrontCharacter>(GetPawn());
    ClosePartnerMenu();
    if (IsShowingMenu() || !Person || !Player || FVector::DistSquared(Player->GetActorLocation(),Person->GetActorLocation()) > FMath::Square(210.))
        return;

    const FString Name = Person->PartnerName();
    Person->LookAtPlayer(*Player);
    switch (Action)
    {
    case ERiverfrontPartnerAction::Talk:
    {
        static const TCHAR* Lines[] = {
            TEXT("I’m glad you’re here. What should we do today?"),
            TEXT("I like it when we make a little time for each other."),
            TEXT("We could take the long way by the river today.")
        };
        const auto* Profile = RiverfrontLife::Load(ProfileSlot);
        const int32 Line = Profile ? FMath::Max(0, Profile->SharedPartnerActivities) % UE_ARRAY_COUNT(Lines) : 0;
        RecordPartnerActivity(Name + TEXT(" · ") + Lines[Line]);
        break;
    }
    case ERiverfrontPartnerAction::Walk:
        Person->StartWalk(*Player);
        bPartnerFollowing = true;
        Notice(Name + TEXT(" · Lead the way. I’ll walk with you."));
        break;
    case ERiverfrontPartnerAction::Wait:
        Person->StopWalk();
        bPartnerFollowing = false;
        bPartnerTeaPlanned = false;
        Notice(Name + TEXT(" · I’ll wait here."));
        break;
    case ERiverfrontPartnerAction::Chai:
    {
        const int32 Tea = Sites.IndexOfByPredicate([](const FRiverSite& Site) { return Site.Kind==ERiverSiteKind::Tea; });
        if (!Sites.IsValidIndex(Tea)) return;
        SelectedSite = Tea;
        Person->StartWalk(*Player);
        bPartnerFollowing = true;
        bPartnerTeaPlanned = true;
        Notice(Name + TEXT(" · Let’s get chai together. I’ll come with you."));
        break;
    }
    case ERiverfrontPartnerAction::GetReady:
        HelpPartnerGetReady();
        break;
    }
}

bool ARiverfrontPlayerController::RecordPartnerActivity(const FString& Feedback)
{
    const FText Error = RiverfrontLife::RecordPartnerActivity(ProfileSlot);
    Notice(Error.IsEmpty() ? Feedback : Error.ToString());
    return Error.IsEmpty();
}

void ARiverfrontPlayerController::UpdatePartnerActivity()
{
    auto* Person = Partner.Get();
    if (!Person) return;
    if (Person->TakeCompletedWalk())
        RecordPartnerActivity(FString(Person->PartnerName()) + TEXT(" · I’m enjoying this walk with you."));
    if (bPartnerFollowing && !Person->IsFollowing())
    {
        bPartnerFollowing = false;
        bPartnerTeaPlanned = false;
        Notice(FString(Person->PartnerName()) + TEXT(" · I’ll wait here. Come back for me."));
    }
}

bool ARiverfrontPlayerController::FinishPartnerTea(const FRiverSite& Site)
{
    auto* Person = Partner.Get();
    auto* Player = Cast<ARiverfrontCharacter>(GetPawn());
    if (!bPartnerTeaPlanned || !Person || !Player) return false;
    const FVector Here = Person->GetActorLocation();
    FCollisionQueryParams Sight(SCENE_QUERY_STAT(SharedChai), false, Player);
    Sight.AddIgnoredActor(Person);
    if (FVector::DistSquared(Here, Site.Point) > FMath::Square(260.) ||
        GetWorld()->LineTraceTestByChannel(Player->GetActorLocation(), Here, ECC_Visibility, Sight))
    {
        Notice(FString(TEXT("Wait for ")) + Person->PartnerName() + TEXT(" to reach the counter."));
        return true;
    }
    if (RecordPartnerActivity(FString(Person->PartnerName()) + TEXT(" · Two cups, please. Let’s stay a little longer.")))
    {
        bPartnerTeaPlanned = false;
        Person->LookAtPlayer(*Player);
    }
    return true;
}
