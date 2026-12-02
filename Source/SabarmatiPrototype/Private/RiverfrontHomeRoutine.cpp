#include "RiverfrontPlayerController.h"
#include "RiverfrontCharacter.h"
#include "RiverfrontFirstMorningWorld.h"
#include "RiverfrontBungalowWorld.h"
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
    const bool bInBungalow = Walker && FRiverfrontBungalowWorld::Contains(Walker->GetActorLocation());
    if (!Walker || !World || bShowering || bWaking || IsShowingMenu() || !World->SetShowerRunning(true, bInBungalow)) return;

    bShowering = true;
    bBungalowShower = bInBungalow;
    Walker->GetCharacterMovement()->StopMovementImmediately();
    SetIgnoreMoveInput(true);
    SetIgnoreLookInput(true);
    const FVector Eye = bInBungalow ? FRiverfrontBungalowWorld::Point(475., 1220., 154.)
        : FRiverfrontFirstMorningWorld::HomePoint(241., 214., 154.);
    const FVector Spray = bInBungalow ? (FRiverfrontBungalowWorld::ShowerSprayOrigin() - FVector(0., 0., 80.))
        : FRiverfrontFirstMorningWorld::HomePoint(260., 76., 125.);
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
    const bool bWasBungalow = bBungalowShower;
    bBungalowShower = false;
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
        World->SetShowerRunning(false, bWasBungalow);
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
    const bool bInBungalow = FRiverfrontBungalowWorld::Contains(Walker->GetActorLocation());
    const auto At = FRiverfrontFirstMorningWorld::HomePoint;
    const auto Bat = FRiverfrontBungalowWorld::Point;
    FVector First, Second, Eye, Focus;
    double FirstYaw = 0., SecondYaw = 0.;
    switch (Scene)
    {
    case EHomeScene::Meal:
        if (bInBungalow)
        {
            First = FRiverfrontBungalowWorld::DiningSeat(0);
            Second = FRiverfrontBungalowWorld::DiningSeat(1);
            FirstYaw = 0.; SecondYaw = 180.;
            Eye = Bat(260., 985., 155.);
            Focus = Bat(260., 770., 95.);
        }
        else
        {
            First = At(-16,191,47.5);
            Second = At(162,191,47.5);
            SecondYaw = 180.;
            Eye = At(91,416,150);
            Focus = At(73,191,93);
        }
        break;
    case EHomeScene::Film:
        if (bInBungalow)
        {
            First = FRiverfrontBungalowWorld::LivingSofaSeat(0);
            Second = FRiverfrontBungalowWorld::LivingSofaSeat(1);
            FirstYaw = SecondYaw = 0.;
            Eye = Bat(-450., 985., 162.);
            Focus = Bat(-180., 800., 102.);
        }
        else
        {
            First = At(118,325,49.5);
            Second = At(118,409,49.5);
            Eye = At(152,511,159);
            Focus = At(217,348,97);
        }
        break;
    case EHomeScene::Balcony:
        First = At(-163,-54,47.);
        Second = At(-239,-54,47.);
        FirstYaw = SecondYaw = -90.;
        Eye = At(-52,-93,162);
        Focus = At(-202,-63,97);
        break;
    case EHomeScene::VerandaSwing:
        First = FRiverfrontBungalowWorld::VerandaSwingSeat(0);
        Second = FRiverfrontBungalowWorld::VerandaSwingSeat(1);
        FirstYaw = SecondYaw = -90.;
        Eye = Bat(-345., 250., 145.);
        Focus = Bat(-460., 455., 92.);
        break;
    case EHomeScene::BackyardBench:
        First = FRiverfrontBungalowWorld::PergolaBenchSeat(0);
        Second = FRiverfrontBungalowWorld::PergolaBenchSeat(1);
        FirstYaw = SecondYaw = -90.;
        Eye = Bat(95., 1465., 148.);
        Focus = Bat(240., 1675., 76.);
        break;
    case EHomeScene::BackyardFirepit:
        First = FRiverfrontBungalowWorld::FirepitSeat(0);
        Second = FRiverfrontBungalowWorld::FirepitSeat(1);
        FirstYaw = SecondYaw = 90.;
        Eye = Bat(-415., 1980., 148.);
        Focus = Bat(-560., 1805., 68.);
        break;
    case EHomeScene::PillowFight:
        if (bInBungalow)
        {
            First = Bat(-450., 1185., 58.); Second = Bat(-450., 1335., 58.);
            FirstYaw = 69.; SecondYaw = -69.;
            Eye = Bat(-265., 1260., 151.); Focus = Bat(-450., 1260., 111.);
        }
        else
        {
            First = At(-256,490,58); Second = At(-178,490,58);
            FirstYaw = -21.; SecondYaw = -159.;
            Eye = At(-217,298,151); Focus = At(-217,495,111);
        }
        break;
    case EHomeScene::CouplePhoto:
        if (bInBungalow)
        {
            First = Bat(-490., 1225., 58.); Second = Bat(-490., 1305., 58.);
            FirstYaw = 11.; SecondYaw = -11.;
            Eye = Bat(-355., 1135., 145.); Focus = Bat(-490., 1265., 117.);
        }
        else
        {
            First = At(-247,485,58); Second = At(-190,485,58);
            FirstYaw = -79.; SecondYaw = -101.;
            Eye = At(-216,365,143); Focus = At(-219,486,117);
        }
        break;
    default:
        return false;
    }
    bBungalowScene = bInBungalow;
    Person->StopWalk();
    bPartnerFollowing = false;
    bPartnerTeaPlanned = false;
    if (Scene==EHomeScene::Meal || Scene==EHomeScene::Film)
    {
        if (Walker->bIsCrouched || Person->bIsCrouched || !Walker->SupportsClothingChange() || !Person->SupportsClothingChange())
        {
            Notice(TEXT("Stand together beside the seats."));
            return false;
        }
        SceneWalker=Walker; ScenePartner=Person; HomeScene=Scene;
        FurnitureSeat[0]=First; FurnitureSeat[1]=Second;
        FurnitureYaw[0]=FirstYaw; FurnitureYaw[1]=SecondYaw;
        // On the couch take the nearer unoccupied cushion to avoid crossing the partner.
        if (Scene==EHomeScene::Film && Walker->GetActorLocation().Y>Person->GetActorLocation().Y)
            Swap(FurnitureSeat[0],FurnitureSeat[1]);
        for (int32 I=0; I<2; ++I)
        {
            auto& Route=FurnitureApproach[I]; Route.Reset(); FurnitureLeg[I]=0;
            if (bInBungalow)
            {
                if (Scene == EHomeScene::Meal)
                    Route.Add(Bat(I ? 385. : 135., 770., 95.));
                else
                    Route.Add(Bat(-565., FurnitureSeat[I].Y - 5450., 95.));
                continue;
            }
            const FVector Local=(I ? Person->GetActorLocation() : Walker->GetActorLocation())-At(0,0,95);
            if (Scene==EHomeScene::Meal)
            {
                if (Local.X>60. && Local.Y>274.)
                {
                    Route.Add(At(Local.X,510,95)); Route.Add(At(-88,510,95));
                }
                if (I) Route.Add(At(-88,114,95));
                else Route.Add(At(-76,265,95));
                Route.Add(I ? At(140,114,95) : At(-16,259,95));
            }
            else
            {
                if (Local.X<178. || Local.Y<282.)
                {
                    if (Local.X>50. && Local.Y<248.) Route.Add(At(-86,112,95));
                    if (Local.X<175.) Route.Add(At(-86,518,95));
                    Route.Add(At(200,515,95));
                }
                Route.Add(FVector(At(200,0,95).X,FurnitureSeat[I].Y,At(0,0,95).Z));
            }
        }
        FurniturePose[0]=FurniturePose[1]=0.f;
        bWardrobeAfterFilm=false; bPartnerLeftFilm=false;
        RestPhase=ERestPhase::Approach;
        FurnitureStart=GetWorld()->GetTimeSeconds();
        SetIgnoreMoveInput(true);
        Notice(TEXT("Take a seat · Esc to leave"));
        return true;
    }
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
    if (Scene == EHomeScene::Meal || Scene == EHomeScene::Balcony
        || Scene == EHomeScene::VerandaSwing || Scene == EHomeScene::BackyardBench || Scene == EHomeScene::BackyardFirepit)
    {
        const FString Name(Person->PartnerName());
        const TCHAR* Line = Scene == EHomeScene::Meal ? TEXT(" · Let’s eat while it’s warm.")
            : Scene == EHomeScene::VerandaSwing ? TEXT(" · The breeze on the veranda feels lovely.")
            : Scene == EHomeScene::BackyardBench ? TEXT(" · I love having our own quiet garden.")
            : Scene == EHomeScene::BackyardFirepit ? TEXT(" · Stay close by the fire for a little while.")
            : TEXT(" · Let’s stay out here for a while.");
        Notice(Name + Line);
        GetWorldTimerManager().SetTimer(HomeSceneTimer, this, &ARiverfrontPlayerController::FinishHomeVisit, 8.f, false);
    }
    return true;
}

bool ARiverfrontPlayerController::UsingFurniture() const
{
    return HomeScene==EHomeScene::Meal || HomeScene==EHomeScene::Film;
}

void ARiverfrontPlayerController::UpdateCozySit(float Dt)
{
    auto* Walker = SceneWalker.Get();
    auto* Person = ScenePartner.Get();
    if (!Walker || !Person || GetPawn() != Walker) { EndHomeScene(); return; }
    const double Time = GetWorld()->GetTimeSeconds();
    const float Sway = HomeScene == EHomeScene::VerandaSwing ? float(FMath::Sin(Time * 1.45) * 3.5) : 0.f;
    const bool bWalkerRightSide = FVector::DotProduct(
        Person->GetActorLocation() - Walker->GetActorLocation(), Walker->GetActorRightVector()) > 0.;
    const FName SleeveUpper = bWalkerRightSide ? TEXT("Shoulderl") : TEXT("Shoulderr");
    const FName SleeveElbow = bWalkerRightSide ? TEXT("Elbowl") : TEXT("Elbowr");
    const FVector Sleeve = (Walker->BedBone(SleeveElbow) - Walker->BedBone(SleeveUpper)).GetSafeNormal();
    for (int32 I = 0; I < 2; ++I)
    {
        auto* Resident = I ? static_cast<ARiverfrontCharacter*>(Person) : Walker;
        const bool bRightTouch = I == 0 ? bWalkerRightSide : !bWalkerRightSide;
        const double Toward = bRightTouch ? 1. : -1.;
        const double Breath = 0.7 * FMath::Sin(Time * 1.5 + I * 0.7);
        const FVector Left(23., -14., 18.);
        const FVector Right(23., 14., 18.);
        Resident->PoseBedActivity(Left, Right, FRotator(Breath + Sway, Toward * 12., Toward * 14.), Toward * 22.);
        const double BlinkPhase = FMath::Fmod(Time + (I ? 1.3 : 0.), I ? 4.4 : 3.9);
        const float Blink = FMath::SmoothStep(0., .085, BlinkPhase) * (1. - FMath::SmoothStep(.11, .245, BlinkPhase));
        Resident->PoseEveningDetails(bRightTouch, 1.f, 0.75f, Blink, 0.52f, Sleeve);
    }
    Walker->ReachForEmbrace(bWalkerRightSide, *Person, 0.75f);
    Person->ReachForEmbrace(!bWalkerRightSide, *Walker, 0.75f);
}

void ARiverfrontPlayerController::RiseFromFurniture()
{
    if (!UsingFurniture() || RestPhase==ERestPhase::Rise) return;
    GetWorldTimerManager().ClearTimer(HomeSceneTimer);
    RequestedFilm=INDEX_NONE;
    RestPhase=ERestPhase::Rise;
    for (ARiverfrontCharacter* Resident : {SceneWalker.Get(),static_cast<ARiverfrontCharacter*>(ScenePartner.Get())})
        if (Resident) Resident->GetCharacterMovement()->StopMovementImmediately();
    if (GetPawn() && HomeSceneCamera.IsValid()) SetViewTargetWithBlend(GetPawn(),.45f);
}

void ARiverfrontPlayerController::UpdateFurniture(float Dt)
{
    ARiverfrontCharacter* Residents[]={SceneWalker.Get(),ScenePartner.Get()};
    if (!Residents[0] || !Residents[1] || GetPawn()!=Residents[0])
    {
        if (HomeScene==EHomeScene::Film) CloseHomeFilmSource(true);
        EndHomeScene(); return;
    }
    if (RestPhase==ERestPhase::Approach)
    {
        bool Ready=true;
        for (int32 I=0; I<2; ++I)
        {
            auto* Person=Residents[I];
            auto& Route=FurnitureApproach[I];
            int32& Leg=FurnitureLeg[I];
            if (Route.IsValidIndex(Leg))
            {
                const FVector Gap=Route[Leg]-Person->GetActorLocation();
                const double Radius=Leg+1==Route.Num() ? 4. : 14.;
                if (Gap.SizeSquared2D()>FMath::Square(Radius))
                {
                    Person->AddMovementInput(Gap.GetSafeNormal2D(),FMath::Clamp(float(Gap.Size2D()/65.),.13f,.72f),true);
                    Ready=false; continue;
                }
                ++Leg;
                Ready=false;
            }
            Person->GetCharacterMovement()->StopMovementImmediately();
            const FRotator Yaw(0,FurnitureYaw[I],0);
            Person->SetActorRotation(FMath::RInterpConstantTo(Person->GetActorRotation(),Yaw,Dt,215.f));
            if (!Person->GetActorRotation().Equals(Yaw,3.f)) Ready=false;
        }
        if (!Ready)
        {
            if (GetWorld()->GetTimeSeconds()-FurnitureStart>18.)
            {
                UE_LOG(LogTemp,Display,TEXT("Furniture approach blocked: legs %d,%d positions %s / %s"),FurnitureLeg[0],FurnitureLeg[1],
                    *Residents[0]->GetActorLocation().ToCompactString(),*Residents[1]->GetActorLocation().ToCompactString());
                RiseFromFurniture(); Notice(TEXT("Make room beside both seats."));
            }
            return;
        }
        for (int32 I=0; I<2; ++I)
            if (!Residents[I]->BeginBedRest(FurnitureSeat[I],FurnitureYaw[I])) { RiseFromFurniture(); return; }
        RestPhase=ERestPhase::Sit;
    }
    for (int32 I=0; I<2; ++I)
    {
        const bool GettingUp=RestPhase==ERestPhase::Rise || (I && HomeScene==EHomeScene::Film && bPartnerLeftFilm);
        const float Next=FMath::FInterpConstantTo(FurniturePose[I],GettingUp ? 0.f : 1.f,Dt,I ? .72f : .84f);
        if (Next!=FurniturePose[I])
        {
            FurniturePose[I]=Next;
            Residents[I]->SampleBedRest(FMath::SmoothStep(0.f,1.f,Next),0.f);
            if (GettingUp && Next==0.f) Residents[I]->LeaveSeatedPose();
        }
    }
    if (RestPhase==ERestPhase::Rise && FurniturePose[0]==0.f && FurniturePose[1]==0.f)
    {
        EndHomeScene();
        if (bWardrobeAfterFilm)
        {
            bWardrobeAfterFilm=false;
            if (auto* Person=Partner.Get()) if (auto* Walker=HomeWalker())
            {
                Person->StartWalk(*Walker); bPartnerFollowing=true;
                Notice(FString(Person->PartnerName())+TEXT(" · Let’s get ready at the wardrobe."));
            }
        }
    }
    else if (RestPhase==ERestPhase::Sit && FurniturePose[0]==1.f && FurniturePose[1]==1.f)
    {
        RestPhase=ERestPhase::Seated;
        if (HomeScene==EHomeScene::Film)
        {
            const auto At=FRiverfrontFirstMorningWorld::HomePoint;
            const FVector Eye = bBungalowScene ? FRiverfrontBungalowWorld::Point(-450., 985., 162.) : At(152,511,159);
            const FVector Look = bBungalowScene ? FRiverfrontBungalowWorld::Point(-180., 800., 102.) : At(217,348,97);
            if (auto* Camera=GetWorld()->SpawnActor<ACameraActor>(Eye,(Look-Eye).Rotation()))
            {
                HomeSceneCamera=Camera; Camera->GetCameraComponent()->SetFieldOfView(74.f);
                SetViewTargetWithBlend(Camera,.5f);
            }
            OpenHomeFilmSource(RequestedFilm);
            RequestedFilm=INDEX_NONE;
        }
        else
        {
            Notice(FString(ScenePartner->PartnerName())+TEXT(" · Let’s eat while it’s warm."));
            GetWorldTimerManager().SetTimer(HomeSceneTimer,this,&ThisClass::FinishHomeVisit,7.f,false);
        }
    }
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
    const bool bLookWasLocked=!UsingFurniture() && HomeScene != EHomeScene::BedRest && HomeScene != EHomeScene::Romance && HomeScene != EHomeScene::PorchDance;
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
    const bool bWasBungalow = bBungalowScene;
    if (UsingFurniture()) RiseFromFurniture();
    else EndHomeScene();
    if (Scene == EHomeScene::Meal) RecordPartnerActivity(bWasBungalow ? TEXT("Shared a meal at Aangan Bungalow") : TEXT("Shared a meal at Flat 2B"));
    if (Scene == EHomeScene::Balcony) RecordPartnerActivity(TEXT("Spent time together on the balcony"));
    if (Scene == EHomeScene::VerandaSwing) RecordPartnerActivity(TEXT("Relaxed on the veranda swing at Aangan Bungalow"));
    if (Scene == EHomeScene::BackyardBench) RecordPartnerActivity(TEXT("Spent time under the backyard pergola"));
    if (Scene == EHomeScene::BackyardFirepit) RecordPartnerActivity(TEXT("Shared a warm evening by the backyard firepit"));
}
