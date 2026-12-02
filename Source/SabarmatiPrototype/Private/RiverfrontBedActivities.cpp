#include "RiverfrontPlayerController.h"
#include "RiverfrontCharacter.h"
#include "RiverfrontFirstMorningWorld.h"
#include "RiverfrontBungalowWorld.h"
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
    const bool bInBungalow = GetPawn() && FRiverfrontBungalowWorld::Contains(GetPawn()->GetActorLocation());
    ShowLifeOverlay(MakeRiverfrontChoiceMenu(bInBungalow ? TEXT("Aangan Bungalow") : TEXT("Flat 2B"), bTogether ? FString(TEXT("Stay up with ")) + Person->PartnerName()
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
    if (Scene==EHomeScene::Romance)
    {
        StartBedRest(true,false);
        if (HomeScene==EHomeScene::BedRest && bRestTogether) bBedInvitation=true;
        else if (HomeScene==EHomeScene::BedRest) RiseFromBed();
        return;
    }
    if (!CanRestAtBed() || !StartHomeScene(Scene)) return;
    BedBeatStart = GetWorld()->GetTimeSeconds();
    if (Scene == EHomeScene::PillowFight) BeginPillowFight();
    if (Scene == EHomeScene::CouplePhoto) { SetUpPhone(); OpenPhotoPoses(); }
}

void ARiverfrontPlayerController::EndBedVisit()
{
    if (IsShowingMenu()) ResumeDrive();
    if (HomeScene==EHomeScene::Romance) RiseFromBed();
    else EndHomeScene();
}

FString ARiverfrontPlayerController::BedPrompt() const
{
    if (HomeScene==EHomeScene::PorchDance) return TEXT("Finish dancing");
    if (HomeScene == EHomeScene::BedRest)
        return RestPhase==ERestPhase::Seated || RestPhase==ERestPhase::Settled ? TEXT("Bedside choices") : TEXT("Getting comfortable · Esc to get up");
    if (HomeScene == EHomeScene::PillowFight)
        return PillowBeat == EPillowBeat::Ready ? TEXT("Swing pillow · Esc for truce") : TEXT("Dodge the reply · Esc for truce");
    if (HomeScene == EHomeScene::Romance) return TEXT("Evening choices");
    return TEXT("Photo poses");
}

void ARiverfrontPlayerController::BedInteract()
{
    if (HomeScene==EHomeScene::PorchDance) { StopPorchDance(); return; }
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
    if (HomeScene==EHomeScene::PorchDance) { UpdatePorchDance(GetWorld()->GetDeltaSeconds()); return; }
    if (HomeScene == EHomeScene::BedRest || HomeScene==EHomeScene::Romance) { UpdateBedRest(GetWorld()->GetDeltaSeconds()); return; }
    if (!SceneWalker.IsValid() || !ScenePartner.IsValid() || GetPawn() != SceneWalker.Get())
    {
        EndHomeScene();
        return;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (HomeScene == EHomeScene::PillowFight) UpdatePillowFight(Now);
    else if (HomeScene == EHomeScene::CouplePhoto) UpdatePhoto(Now-BedBeatStart);
}

void ARiverfrontPlayerController::BeginRomance()
{
    RomanceBeat = ERomanceBeat::Close;
    bRomanceRecorded = false;
    EmbraceAtKissStart = 0.f;
    Notice(FString(ScenePartner->PartnerName()) + TEXT(" · Come sit with me."));
    BedBeatStart=GetWorld()->GetTimeSeconds();
    EveningBlend=0.f;
}

void ARiverfrontPlayerController::OpenRomanceChoice()
{
    if (IsShowingMenu() || !ScenePartner.IsValid() || RestPhase!=ERestPhase::Seated) return;
    TArray<FRiverfrontLifeChoice> Choices;
    const bool bHolding = RomanceBeat == ERomanceBeat::Embrace;
    const bool bFirst = !bRomanceRecorded;
    Choices.Add({TEXT("BedKiss"), bFirst ? TEXT("Lean in for a kiss") : TEXT("Kiss again"),
        FSimpleDelegate::CreateUObject(this,&ThisClass::ChooseRomance,false)});
    if (!bHolding)
        Choices.Add({TEXT("BedEmbrace"), TEXT("Hold each other"),
            FSimpleDelegate::CreateUObject(this,&ThisClass::ChooseRomance,true)});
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
    const float Hold = bHolding ? FMath::SmoothStep(0.,2.2,Age)*(1.-FMath::SmoothStep(10.,12.2,Age))
        : bKiss ? EmbraceAtKissStart * (1.-FMath::SmoothStep(0.,1.35,Age)) : 0.;

    const FVector Contact=(SceneWalker->RestingHeadPoint()+ScenePartner->RestingHeadPoint())*.5
        +(bBungalowBed ? FVector(-4., 0., -7.7) : FVector(0,-4.,-7.7));
    for (int32 Index=0; Index<2; ++Index)
    {
        const bool bSecond = Index == 1;
        auto* Person = bSecond ? static_cast<ARiverfrontCharacter*>(ScenePartner.Get()) : SceneWalker.Get();
        const double Toward = bSecond ? -1. : 1.;
        const double Lean=bKiss ? FMath::SmoothStep(bSecond?.37:.04,1.75,Age)*(1.-FMath::SmoothStep(2.35,3.65,Age)) : 0.;
        const double Closeness=FMath::Lerp(Lean,.64,double(Hold))*EveningBlend;
        const double Breathing = .55*FMath::Sin(Age*1.42 + Index*.6);
        const FVector Lap(25,-16,19), OtherLap(25,16,19);
        const FVector Reach = bSecond ? FVector(20,-18,22) : FVector(19,22,24);
        const double Hand = FMath::Clamp(Closeness*1.35 + .1,0.,1.);
        const FVector BaseL(24,-15,22), BaseR(24,15,22);
        const FVector Left=bSecond ? FMath::Lerp(Lap,Reach,Hand) : Lap;
        const FVector Right=bSecond ? OtherLap : FMath::Lerp(OtherLap,Reach,Hand);
        Person->PoseBedActivity(FMath::Lerp(BaseL,Left,double(EveningBlend)),FMath::Lerp(BaseR,Right,double(EveningBlend)),
            FRotator(-Closeness*3.+Breathing*EveningBlend,Toward*(Closeness*17.),Toward*(Closeness*(bSecond?36.:39.))),
            Toward*(EveningBlend*19.+Closeness*44.-Hold*34.), &Contact, bKiss ? Lean*EveningBlend : 0.);
    }
    const float Answer=bHolding ? FMath::Min<double>(Hold,FMath::SmoothStep(.55,2.65,Age)) : Hold;
    if (Hold>0.f)
    {
        SceneWalker->ReachForEmbrace(true,*ScenePartner.Get(),Hold*EveningBlend);
        ScenePartner->ReachForEmbrace(false,*SceneWalker.Get(),Answer*EveningBlend);
    }
    const FVector SleeveDirection=(SceneWalker->BedBone(TEXT("Elbowr"))-SceneWalker->BedBone(TEXT("Shoulderr"))).GetSafeNormal();
    for (int32 I=0; I<2; ++I)
    {
        auto* Person=I ? static_cast<ARiverfrontCharacter*>(ScenePartner.Get()) : SceneWalker.Get();
        const double Phase=FMath::Fmod(GetWorld()->GetTimeSeconds()+(I ? 1.13 : 0.),I ? 4.7 : 4.1);
        const float Blink=FMath::SmoothStep(0.,.085,Phase)*(1.-FMath::SmoothStep(.11,.245,Phase));
        const float Close=bKiss ? FMath::SmoothStep(I?1.18:.97,I?1.72:1.53,Age)
            *(1.-FMath::SmoothStep(2.43,I?3.27:3.07,Age)) : 0.f;
        const float Smile=bKiss ? .43f*(1.f-Close) : bHolding ? .44f+.18f*Hold : (I ? .60f : .48f);
        Person->PoseEveningDetails(I==0,EveningBlend,I ? Answer : Hold,FMath::Max(Blink,Close),Smile,SleeveDirection);
    }
    if (bHolding && RestPhase==ERestPhase::Seated)
    {
        if (!bRomanceRecorded && Age>=2.7) bRomanceRecorded=RecordPartnerActivity(TEXT("Shared an embrace at Flat 2B"));
        if (Age>=12.2)
        {
            RomanceBeat=ERomanceBeat::Close;
            Notice(FString(ScenePartner->PartnerName())+TEXT(" · Let's sit here a little longer."));
        }
    }
    if (bKiss && Age>=3.7 && RestPhase==ERestPhase::Seated)
    {
        RomanceBeat = ERomanceBeat::Close;
        if (!bRomanceRecorded)
            bRomanceRecorded = RecordPartnerActivity(TEXT("Shared a quiet kiss at Flat 2B"));
        OpenRomanceChoice();
    }
}
