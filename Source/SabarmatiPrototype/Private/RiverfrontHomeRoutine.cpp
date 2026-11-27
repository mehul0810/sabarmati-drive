#include "RiverfrontPlayerController.h"
#include "RiverfrontCharacter.h"
#include "RiverfrontFirstMorningWorld.h"
#include "RiverfrontGameMode.h"
#include "RiverfrontLifeMenu.h"
#include "RiverfrontLifeProfile.h"
#include "RiverfrontPartner.h"
#include "RiverfrontWorld.h"

#include "Camera/CameraActor.h"
#include "Components/AudioComponent.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"
#include "ProceduralMeshComponent.h"
#include "HAL/FileManager.h"
#include "UnrealClient.h"
#include "Widgets/SWidget.h"

void ARiverfrontPlayerController::StartShower()
{
    auto* Walker = Cast<ARiverfrontCharacter>(GetPawn());
    auto* Mode = GetWorld()->GetAuthGameMode<ARiverfrontGameMode>();
    auto* World = Mode ? Mode->GetDistrict() : nullptr;
    if (!Walker || !World || bShowering || bWaking || IsShowingMenu() || !World->SetShowerRunning(true)) return;

    bShowering = true;
    Walker->GetCharacterMovement()->StopMovementImmediately();
    SetIgnoreMoveInput(true);
    SetIgnoreLookInput(true);
    const FVector Eye = FRiverfrontFirstMorningWorld::HomePoint(241., 214., 154.);
    const FVector Spray = FRiverfrontFirstMorningWorld::HomePoint(260., 76., 125.);
    if (auto* Camera = GetWorld()->SpawnActor<ACameraActor>(Eye, (Spray - Eye).Rotation()))
    {
        Camera->GetCameraComponent()->SetFieldOfView(72.f);
        ShowerCamera = Camera;
        Walker->SetActorHiddenInGame(true);
        SetViewTargetWithBlend(Camera, .25f);
    }
    Notice(TEXT("Showering"));
    GetWorldTimerManager().SetTimer(ShowerTimer, this, &ARiverfrontPlayerController::FinishShower, 3.4f, false);
}

void ARiverfrontPlayerController::FinishShower()
{
    if (!bShowering) return;
    bShowering = false;
    SetIgnoreMoveInput(false);
    SetIgnoreLookInput(false);
    if (auto* Camera = ShowerCamera.Get())
    {
        if (APawn* Pawn = GetPawn())
        {
            Pawn->SetActorHiddenInGame(false);
            SetViewTargetWithBlend(Pawn, .3f);
        }
        Camera->SetLifeSpan(.4f);
        ShowerCamera.Reset();
    }
    auto* Mode = GetWorld()->GetAuthGameMode<ARiverfrontGameMode>();
    if (auto* World = Mode ? Mode->GetDistrict() : nullptr)
    {
        World->SetShowerRunning(false);
        if (CommitLifeClock(World->GetClock(), true))
        {
            SaveLifeCheckpoint();
            Notice(TEXT("Freshened up"));
        }
    }
}

ARiverfrontCharacter* ARiverfrontPlayerController::HomeWalker() const
{
    return bLifeActive && !bCitySites && !bWaking && !bShowering && !bPartnerChanging
        ? Cast<ARiverfrontCharacter>(GetPawn()) : nullptr;
}

bool ARiverfrontPlayerController::StartHomeScene(EHomeScene Scene)
{
    auto* Walker = HomeWalker();
    auto* Person = Partner.Get();
    if (!Walker || IsShowingMenu() || HomeScene != EHomeScene::None) return false;
    if (!Person || FVector::DistSquared(Walker->GetActorLocation(), Person->GetActorLocation()) > FMath::Square(425.)
        || FMath::Abs(Walker->GetActorLocation().Z - Person->GetActorLocation().Z) > 60.)
    {
        Notice(TEXT("Ask your partner to walk with you, then come back together."));
        return false;
    }
    const auto At = FRiverfrontFirstMorningWorld::HomePoint;
    FVector First, Second, Eye, Focus;
    double FirstYaw = 0., SecondYaw = 0.;
    switch (Scene)
    {
    case EHomeScene::Meal:
        First = At(-16,191,47.5);
        Second = At(162,191,47.5);
        SecondYaw = 180.;
        Eye = At(91,416,150);
        Focus = At(73,191,93);
        break;
    case EHomeScene::Film:
        First = At(118,325,49.5);
        Second = At(118,409,49.5);
        Eye = At(152,511,159);
        Focus = At(217,348,97);
        break;
    case EHomeScene::Balcony:
        First = At(-163,-54,47.);
        Second = At(-239,-54,47.);
        FirstYaw = SecondYaw = -90.;
        Eye = At(-52,-93,162);
        Focus = At(-202,-63,97);
        break;
    case EHomeScene::PillowFight:
        First = At(-256,490,58); Second = At(-178,490,58);
        FirstYaw = -21.; SecondYaw = -159.;
        Eye = At(-217,298,151); Focus = At(-217,495,111);
        break;
    case EHomeScene::CouplePhoto:
        First = At(-247,485,58); Second = At(-190,485,58);
        FirstYaw = -79.; SecondYaw = -101.;
        Eye = At(-216,365,143); Focus = At(-219,486,117);
        break;
    default:
        return false;
    }
    Person->StopWalk();
    bPartnerFollowing = false;
    bPartnerTeaPlanned = false;
    if (!Walker->SitInPlace(First, FirstYaw) || !Person->SitInPlace(Second, SecondYaw))
    {
        Walker->LeaveSeatedPose();
        Person->LeaveSeatedPose();
        Notice(TEXT("This avatar rig needs a seated pose for the activity."));
        return false;
    }
    HomeScene = Scene;
    SceneWalker = Walker;
    ScenePartner = Person;
    SetIgnoreMoveInput(true);
    SetIgnoreLookInput(true);
    if (auto* Camera = GetWorld()->SpawnActor<ACameraActor>(Eye,(Focus-Eye).Rotation()))
    {
        HomeSceneCamera = Camera;
        Camera->GetCameraComponent()->SetFieldOfView(Scene == EHomeScene::Film ? 74.f : 62.f);
        SetViewTargetWithBlend(Camera,.35f);
    }
    if (Scene == EHomeScene::Meal || Scene == EHomeScene::Balcony)
    {
        const FString Name(Person->PartnerName());
        Notice(Name + (Scene==EHomeScene::Meal ? TEXT(" · Let’s eat while it’s warm.") : TEXT(" · Let’s stay out here for a while.")));
        GetWorldTimerManager().SetTimer(HomeSceneTimer, this, &ARiverfrontPlayerController::FinishHomeVisit, 7.f, false);
    }
    return true;
}

void ARiverfrontPlayerController::EndHomeScene()
{
    if (HomeScene == EHomeScene::None) return;
    for (auto& Pillow : Pillows)
        if (Pillow.IsValid()) { Pillow->DestroyComponent(); Pillow.Reset(); }
    if (PhotoCaptureHandle.IsValid()) ReleasePhotoCapture();
    if (!DraftPhoto.IsEmpty())
    {
        if (FScreenshotRequest::IsScreenshotRequested() && FScreenshotRequest::GetFilename() == DraftPhoto)
            FScreenshotRequest::Reset();
        IFileManager::Get().Delete(*DraftPhoto, false, true, true);
        DraftPhoto.Reset();
    }
    bPhotoRequested = false;
    if (HomeScene==EHomeScene::PorchDance && SharedTune.IsValid())
    {
        SharedTune->Stop();
        SharedTune.Reset();
    }
    const bool bLookWasLocked=HomeScene != EHomeScene::BedRest && HomeScene != EHomeScene::Romance && HomeScene != EHomeScene::PorchDance;
    HomeScene = EHomeScene::None;
    GetWorldTimerManager().ClearTimer(HomeSceneTimer);
    if (auto* Walker = SceneWalker.Get()) Walker->LeaveSeatedPose();
    if (auto* Person = ScenePartner.Get()) Person->LeaveSeatedPose();
    SceneWalker.Reset();
    ScenePartner.Reset();
    SetIgnoreMoveInput(false);
    if (bLookWasLocked) SetIgnoreLookInput(false);
    if (auto* Camera = HomeSceneCamera.Get())
    {
        if (GetPawn() && !GetWorld()->bIsTearingDown) SetViewTargetWithBlend(GetPawn(),.3f);
        Camera->SetLifeSpan(.4f);
        HomeSceneCamera.Reset();
    }
}

void ARiverfrontPlayerController::FinishHomeVisit()
{
    const auto Scene = HomeScene;
    EndHomeScene();
    if (Scene == EHomeScene::Meal) RecordPartnerActivity(TEXT("Shared a meal at Flat 2B"));
    if (Scene == EHomeScene::Balcony) RecordPartnerActivity(TEXT("Spent time together on the balcony"));
}
