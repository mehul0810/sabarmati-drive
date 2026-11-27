#include "RiverfrontPlayerController.h"
#include "RiverfrontCharacter.h"
#include "RiverfrontFirstMorningWorld.h"
#include "RiverfrontGameMode.h"
#include "RiverfrontWorld.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"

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
