#include "RiverfrontPlayerController.h"
#include "RiverfrontCharacter.h"
#include "RiverfrontFirstMorningWorld.h"
#include "RiverfrontLifeMenu.h"
#include "RiverfrontLifeProfile.h"
#include "RiverfrontPartner.h"

#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Widgets/SWidget.h"

void ARiverfrontPlayerController::OpenBedMenu()
{
    if (!CanRestAtBed() || HomeScene != EHomeScene::None) return;
    TArray<FRiverfrontLifeChoice> Choices;
    Choices.Add({TEXT("BedSitLeft"), TEXT("Sit on the left side"), FSimpleDelegate::CreateUObject(this,&ThisClass::StartBedRest,true,false)});
    Choices.Add({TEXT("BedSitRight"), TEXT("Sit on the right side"), FSimpleDelegate::CreateUObject(this,&ThisClass::StartBedRest,false,false)});
    Choices.Add({TEXT("BedSleep"), TEXT("Sleep until morning"), FSimpleDelegate::CreateUObject(this,&ThisClass::StartBedSleep)});
    const auto* Person = Partner.Get();
    const bool bTogether = Person && FVector::DistSquared(GetPawn()->GetActorLocation(),Person->GetActorLocation()) <= FMath::Square(425.)
        && FMath::Abs(GetPawn()->GetActorLocation().Z - Person->GetActorLocation().Z) <= 60.;
    if (bTogether)
    {
        const auto Add = [&](FName Tag, const TCHAR* Label, EHomeScene Scene)
        {
            Choices.Add({Tag, Label, FSimpleDelegate::CreateUObject(this,&ThisClass::ChooseBedScene,Scene)});
        };
        Add(TEXT("BedPillows"),TEXT("Start a pillow fight"),EHomeScene::PillowFight);
        Add(TEXT("BedPhoto"),TEXT("Take a photo together"),EHomeScene::CouplePhoto);
        Add(TEXT("BedRomance"),TEXT("Spend a romantic evening"),EHomeScene::Romance);
    }
    FString Wallpaper;
    if (const auto* Profile = RiverfrontLife::Load(ProfileSlot); Profile && !Profile->PhoneWallpaper.IsEmpty())
        Wallpaper = AlbumDirectory() / FPaths::GetCleanFilename(Profile->PhoneWallpaper);
    Choices.Add({TEXT("BedAlbum"), TEXT("Bedside phone · Photo album"), FSimpleDelegate::CreateUObject(this,&ThisClass::OpenPhoneAlbum,0)});
    AlbumIndex = 0;
    ShowLifeOverlay(MakeRiverfrontChoiceMenu(TEXT("Flat 2B"), bTogether ? FString(TEXT("Stay up with ")) + Person->PartnerName()
        : TEXT("Bring your partner to the bedroom for shared activities."), Choices,
        FSimpleDelegate::CreateUObject(this,&ThisClass::ResumeDrive), Wallpaper));
}

void ARiverfrontPlayerController::StartBedSleep()
{
    StartBedRest(false,true);
}

void ARiverfrontPlayerController::ChooseBedScene(EHomeScene Scene)
{
    ResumeDrive();
    if (!CanRestAtBed() || !StartHomeScene(Scene)) return;
    BedBeatStart = GetWorld()->GetTimeSeconds();
    if (Scene == EHomeScene::PillowFight) BeginPillowFight();
    if (Scene == EHomeScene::CouplePhoto) { SetUpPhone(); OpenPhotoPoses(); }
    if (Scene == EHomeScene::Romance) BeginRomance();
}

void ARiverfrontPlayerController::EndBedVisit()
{
    if (IsShowingMenu()) ResumeDrive();
    EndHomeScene();
}

FString ARiverfrontPlayerController::BedPrompt() const
{
    if (HomeScene == EHomeScene::BedRest)
        return RestPhase==ERestPhase::Seated || RestPhase==ERestPhase::Settled ? TEXT("Bedside choices") : TEXT("Getting comfortable · Esc to get up");
    if (HomeScene == EHomeScene::PillowFight)
        return PillowBeat == EPillowBeat::Ready ? TEXT("Swing pillow · Esc for truce") : TEXT("Dodge the reply · Esc for truce");
    if (HomeScene == EHomeScene::Romance) return TEXT("Evening choices");
    return TEXT("Photo poses");
}

void ARiverfrontPlayerController::BedInteract()
{
    if (IsShowingMenu()) return;
    if (HomeScene == EHomeScene::BedRest) { OpenRestChoices(); return; }
    if (HomeScene == EHomeScene::PillowFight)
    {
        if (PillowBeat == EPillowBeat::Ready)
        {
            bReplyLanded = false;
            PillowBeat = EPillowBeat::Swing;
            BedBeatStart = GetWorld()->GetTimeSeconds();
        }
        else PillowDodge();
    }
    else if (HomeScene == EHomeScene::Romance) OpenRomanceChoice();
    else if (HomeScene == EHomeScene::CouplePhoto && !bPhotoRequested) OpenPhotoPoses();
}

void ARiverfrontPlayerController::UpdateBedActivity()
{
    if (HomeScene == EHomeScene::BedRest) { UpdateBedRest(GetWorld()->GetDeltaSeconds()); return; }
    if (!SceneWalker.IsValid() || !ScenePartner.IsValid() || GetPawn() != SceneWalker.Get())
    {
        EndHomeScene();
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (HomeScene == EHomeScene::PillowFight) UpdatePillowFight(Now);
    else if (HomeScene == EHomeScene::Romance) UpdateRomance(Now-BedBeatStart);
    else if (HomeScene == EHomeScene::CouplePhoto) UpdatePhoto(Now-BedBeatStart);
}

void ARiverfrontPlayerController::BeginRomance()
{
    RomanceBeat = ERomanceBeat::Close;
    bRomanceRecorded = false;
    EmbraceAtKissStart = 0.f;
    Notice(FString(ScenePartner->PartnerName()) + TEXT(" · Come sit with me."));
    UpdateRomance(0.);
    if (auto* Camera = HomeSceneCamera.Get())
    {
        SetViewTarget(Camera);
        if (PlayerCameraManager) PlayerCameraManager->UpdateCamera(0.f);
    }
    OpenRomanceChoice();
}

void ARiverfrontPlayerController::OpenRomanceChoice()
{
    if (IsShowingMenu() || !ScenePartner.IsValid()) return;
    TArray<FRiverfrontLifeChoice> Choices;
    const bool bHolding = RomanceBeat == ERomanceBeat::Embrace;
    const bool bFirst = !bRomanceRecorded;
    Choices.Add({TEXT("BedKiss"), bFirst ? TEXT("Lean in for a kiss") : TEXT("Kiss again"),
        FSimpleDelegate::CreateUObject(this,&ThisClass::ChooseRomance,false)});
    if (!bFirst && !bHolding)
        Choices.Add({TEXT("BedEmbrace"), TEXT("Hold each other"),
            FSimpleDelegate::CreateUObject(this,&ThisClass::ChooseRomance,true)});
    if (!bFirst)
        Choices.Add({TEXT("BedLinger"), TEXT("Stay here together"), FSimpleDelegate::CreateUObject(this,&ThisClass::ResumeDrive)});
    Choices.Add({TEXT("BedLeave"),TEXT("Get up"),FSimpleDelegate::CreateUObject(this,&ThisClass::EndBedVisit)});
    const FString Line = bFirst ? TEXT("Come sit with me. Can I kiss you?") :
        bHolding ? TEXT("Stay a little longer?") : TEXT("I’d love a little more time with you.");
    ShowLifeOverlay(MakeRiverfrontChoiceMenu(ScenePartner->PartnerName(),Line,Choices,
        FSimpleDelegate::CreateUObject(this,&ThisClass::EndBedVisit)));
}

void ARiverfrontPlayerController::ChooseRomance(bool bEmbrace)
{
    ResumeDrive();
    if (HomeScene != EHomeScene::Romance) return;
    const double Now = GetWorld()->GetTimeSeconds();
    EmbraceAtKissStart = RomanceBeat == ERomanceBeat::Embrace ? FMath::SmoothStep(0.,2.2,Now-BedBeatStart) : 0.f;
    BedBeatStart = Now;
    RomanceBeat = bEmbrace ? ERomanceBeat::Embrace : ERomanceBeat::LeanIn;
    if (bEmbrace) Notice(FString(ScenePartner->PartnerName()) + TEXT(" · Come closer."));
}

void ARiverfrontPlayerController::UpdateRomance(double Age)
{
    const bool bKiss = RomanceBeat == ERomanceBeat::LeanIn;
    const bool bHolding = RomanceBeat == ERomanceBeat::Embrace;
    const float Hold = bHolding ? FMath::SmoothStep(0.,2.2,Age)
        : bKiss ? EmbraceAtKissStart * (1.-FMath::SmoothStep(0.,1.35,Age)) : 0.;
    const double Lean = bKiss ? FMath::SmoothStep(0.,1.35,Age)*(1.-FMath::SmoothStep(2.1,3.35,Age)) : .05;
    const double Closeness = FMath::Lerp(Lean,.70,double(Hold));
    for (int32 Index=0; Index<2; ++Index)
    {
        const bool bSecond = Index == 1;
        auto* Person = bSecond ? static_cast<ARiverfrontCharacter*>(ScenePartner.Get()) : SceneWalker.Get();
        const double Toward = bSecond ? -1. : 1.;
        const double Breathing = .55*FMath::Sin(Age*1.42 + Index*.6);
        const FVector Lap(25,-16,19), OtherLap(25,16,19);
        const FVector Reach = bSecond ? FVector(33,-16,29) : FVector(33,16,52);
        const double Hand = FMath::Clamp(Closeness*1.35 + .1,0.,1.);
        Person->PoseBedActivity(bSecond ? FMath::Lerp(Lap,Reach,Hand) : Lap,
            bSecond ? OtherLap : FMath::Lerp(OtherLap,Reach,Hand),
            FRotator(-Closeness*18.+Breathing,Toward*(Closeness*10.+Hold*9.),Toward*(Closeness*16.+Hold*(bSecond ? 9. : 1.))),
            Toward*(25.+Lean*12.-Hold*(bSecond ? 33. : 21.)));
    }
    if (Hold > 0.f)
    {
        SceneWalker->RestArmOnShoulder(true,*ScenePartner.Get(),Hold);
        const float Answer = bHolding ? FMath::SmoothStep(.55,2.65,Age) : Hold;
        ScenePartner->RestArmOnShoulder(false,*SceneWalker.Get(),Answer);
    }
    if (bKiss && Age>=3.5)
    {
        RomanceBeat = ERomanceBeat::Close;
        if (!bRomanceRecorded)
            bRomanceRecorded = RecordPartnerActivity(TEXT("Shared a quiet kiss at Flat 2B"));
        OpenRomanceChoice();
    }
}
