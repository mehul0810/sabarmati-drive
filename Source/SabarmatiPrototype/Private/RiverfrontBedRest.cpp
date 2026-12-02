#include "RiverfrontPlayerController.h"
#include "RiverfrontCharacter.h"
#include "RiverfrontFirstMorningWorld.h"
#include "RiverfrontBungalowWorld.h"
#include "RiverfrontGameMode.h"
#include "RiverfrontLifeMenu.h"
#include "RiverfrontLifeProfile.h"
#include "RiverfrontPartner.h"
#include "RiverfrontWorld.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "Widgets/SWidget.h"

void ARiverfrontPlayerController::StartBedRest(bool Left, bool Sleep)
{
    if (IsShowingMenu()) ResumeDrive();
    auto* Walker=HomeWalker();
    if (!Walker || !CanRestAtBed() || HomeScene!=EHomeScene::None) return;
    if (Walker->bIsCrouched || !Walker->SupportsClothingChange())
    {
        Notice(TEXT("Stand beside the bed to sit down."));
        return;
    }
    auto* Person=Partner.Get();
    bRestTogether=Person && !Person->bIsCrouched && Person->SupportsClothingChange()
        && FMath::Abs(Walker->GetActorLocation().Z-Person->GetActorLocation().Z)<60.
        && FVector::DistSquared(Person->GetActorLocation(),Walker->GetActorLocation())<FMath::Square(425.);
    if (bRestTogether)
    {
        Person->StopWalk(); bPartnerFollowing=false; bPartnerTeaPlanned=false; ScenePartner=Person;
    }
    bBedInvitation=false;
    bLeftBed=Left;
    bSleepAfterRest=Sleep;
    bBungalowBed = FRiverfrontBungalowWorld::Contains(Walker->GetActorLocation());
    bBungalowScene = bBungalowBed;
    RestPhase=ERestPhase::Approach;
    RestProgress=RestApproachTime=0.f;
    const auto* FarResident=Left ? Walker : Person;
    bReachedFarAisle=bBungalowBed || (FarResident && FVector::DistSquared2D(FarResident->GetActorLocation(),
        FRiverfrontFirstMorningWorld::HomePoint(-257,432,95))<FMath::Square(20.));
    SceneWalker=Walker;
    HomeScene=EHomeScene::BedRest;
    SetIgnoreMoveInput(true);
    Notice(TEXT("Sit at the foot of the bed · Esc to get up"));
}

void ARiverfrontPlayerController::UpdateBedRest(float Dt)
{
    auto* Walker=SceneWalker.Get();
    auto* Person=ScenePartner.Get();
    if (GetPawn()!=Walker || !Walker || (bRestTogether && !Person)) { EndHomeScene(); return; }
    ARiverfrontCharacter* People[]={Walker,Person};
    const int32 Count=bRestTogether ? 2 : 1;
    const auto At=FRiverfrontFirstMorningWorld::HomePoint;
    if (RestPhase==ERestPhase::Approach)
    {
        RestApproachTime+=Dt;
        bool Ready=true;
        for (int32 I=0; I<Count; ++I)
        {
            auto* Resident=People[I];
            const FVector Here=Resident->GetActorLocation();
            if (bBungalowBed)
            {
                const bool bSide = (bLeftBed != (I != 0));
                const FVector Mark = FRiverfrontBungalowWorld::Point(-445., bSide ? 1230. : 1310., 95.);
                const FVector Gap = Mark - Here;
                if (Gap.SizeSquared2D() > FMath::Square(4.))
                {
                    Ready = false;
                    Resident->AddMovementInput(Gap.GetSafeNormal2D(),
                        FMath::Clamp(float(Gap.Size2D() / 62.), .13f, .76f), true);
                    continue;
                }
                Resident->GetCharacterMovement()->StopMovementImmediately();
                const FRotator Facing(0., 0., 0.);
                Resident->SetActorRotation(FMath::RInterpConstantTo(Resident->GetActorRotation(), Facing, Dt, 230.f));
                if (!Resident->GetActorRotation().Equals(Facing, 2.f)) Ready = false;
                continue;
            }
            const double X=(bLeftBed!=(I!=0)) ? -257. : -179.;
            const bool Far=X < -218.;
            const FVector Mark=At(X,432,95);
            FVector Next=Mark;
            // Use the open floor in front of the bed as a passing lane. The near
            // resident waits until the far resident has crossed the side aisle.
            if (Far && !bReachedFarAisle)
            {
                if (Here.Y>At(0,461,0).Y && Here.X>At(-132,0,0).X) Next=At(-89,445,95);
                else if (Here.X>At(-133,0,0).X && Here.Y>At(0,369,0).Y)
                    Next=At(FMath::Max(-90.,Here.X-At(0,0,0).X),350,95);
                else Next=At(X,350,95);
                if (FVector::DistSquared2D(Here,At(X,350,95))<FMath::Square(10.)) bReachedFarAisle=true;
            }
            else if (!Far && bRestTogether && !bReachedFarAisle)
            {
                Ready=false;
                continue;
            }
            else if (!Far && Here.Y>At(0,447,0).Y && Here.X>At(-132,0,0).X)
                Next=At(-90,432,95);
            const FVector Gap=Next-Here;
            if (Gap.SizeSquared2D()>FMath::Square(3.5))
            {
                Ready=false;
                Resident->AddMovementInput(Gap.GetSafeNormal2D(),
                    FMath::Clamp(float(Gap.Size2D()/62.),.13f,.76f),true);
                continue;
            }
            Resident->GetCharacterMovement()->StopMovementImmediately();
            const FRotator Facing(0.,-90.,0.);
            Resident->SetActorRotation(FMath::RInterpConstantTo(Resident->GetActorRotation(),Facing,Dt,230.f));
            if (!Resident->GetActorRotation().Equals(Facing,2.f)) Ready=false;
        }
        if (!Ready)
        {
            if (RestApproachTime>13.f) { EndHomeScene(); Notice(TEXT("Leave a clear path to the foot of the bed.")); }
            return;
        }
        for (int32 I=0; I<Count; ++I)
        {
            if (bBungalowBed)
            {
                const bool bSide = (bLeftBed != (I != 0));
                const double YOffset = bBedInvitation ? (I ? -9. : 9.) : 0.;
                const FVector Seat = FRiverfrontBungalowWorld::BedFootSeat(bSide) + FVector(0., YOffset, 0.);
                if (!People[I]->BeginBedRest(Seat, 0.)) { EndHomeScene(); return; }
            }
            else
            {
                const double X=(bLeftBed!=(I!=0)) ? -257. : -179.;
                const double SeatX=bBedInvitation ? X+(I ? -9. : 9.) : X;
                if (!People[I]->BeginBedRest(At(SeatX,487,58.5))) { EndHomeScene(); return; }
            }
        }
        RestPhase=ERestPhase::Sit;
    }
    if (HomeScene==EHomeScene::Romance)
    {
        if (RestPhase==ERestPhase::Seated)
        {
            const float Previous=EveningBlend;
            EveningBlend=FMath::Min(1.f,EveningBlend+Dt*1.45f);
            UpdateRomance(GetWorld()->GetTimeSeconds()-BedBeatStart);
            if (Previous<1.f && EveningBlend>=1.f && RomanceBeat==ERomanceBeat::Close) OpenRomanceChoice();
            return;
        }
        if (EveningBlend>0.f)
        {
            EveningBlend=FMath::Max(0.f,EveningBlend-Dt*1.8f);
            UpdateRomance(ReleaseGestureAge);
            return;
        }
    }
    if (RestPhase==ERestPhase::Settled && bSleepAfterRest && GetWorld()->GetTimeSeconds()-BedBeatStart>=1.25)
        ChooseRest(false,true);
    if (RestPhase==ERestPhase::Seated || RestPhase==ERestPhase::Settled) return;
    // A single reversible timeline preserves velocity direction and both actors' contact anchors on cancellation.
    const float Top=RestPhase==ERestPhase::Sit ? 1.f : 2.f;
    const float Direction=RestPhase==ERestPhase::Rise ? -1.f : 1.f;
    const float Speed=(RestProgress>1.f || RestPhase==ERestPhase::Recline) ? .58f : .83f;
    RestProgress=FMath::Clamp(RestProgress+Direction*Dt*Speed,0.f,Top);
    for (int32 I=0; I<Count; ++I)
    {
        const float Delay=I ? .12f : 0.f;
        People[I]->SampleBedRest(FMath::SmoothStep(Delay,1.f,RestProgress),
            FMath::SmoothStep(1.f+Delay,2.f,RestProgress));
    }
    if (RestPhase==ERestPhase::Rise && RestProgress<=0.f)
    {
        EndHomeScene();
        SaveLifeCheckpoint();
    }
    else if (RestPhase==ERestPhase::Sit && RestProgress>=1.f)
    {
        RestPhase=bSleepAfterRest ? ERestPhase::Recline : ERestPhase::Seated;
        if (bBedInvitation) { HomeScene=EHomeScene::Romance; BeginRomance(); }
        else if (!bSleepAfterRest) Notice(TEXT("E · Bedside choices"));
    }
    else if (RestPhase==ERestPhase::Recline && RestProgress>=2.f)
    {
        RestPhase=ERestPhase::Settled;
        BedBeatStart=GetWorld()->GetTimeSeconds();
        if (!bSleepAfterRest) Notice(TEXT("Rest here · E for choices · Esc to get up"));
    }
}

void ARiverfrontPlayerController::ChooseRest(bool LieDown, bool Sleep)
{
    if (IsShowingMenu()) ResumeDrive();
    if (HomeScene!=EHomeScene::BedRest) return;
    if (Sleep && RestPhase==ERestPhase::Settled)
    {
        auto* Mode=GetWorld()->GetAuthGameMode<ARiverfrontGameMode>();
        if (auto* District=Mode ? Mode->GetDistrict() : nullptr)
        {
            auto Clock=District->GetClock();
            Clock.Minute=RiverfrontCalendar::NextMorning(Clock.Minute);
            if (CommitLifeClock(Clock)) Notice(TEXT("Morning light · time to get up"));
        }
        RiseFromBed();
    }
    else if (LieDown && RestPhase==ERestPhase::Seated)
    {
        RestPhase=ERestPhase::Recline;
        bSleepAfterRest=Sleep;
    }
}

void ARiverfrontPlayerController::RiseFromBed()
{
    if (IsShowingMenu()) ResumeDrive();
    if (HomeScene!=EHomeScene::BedRest && HomeScene!=EHomeScene::Romance) return;
    if (RestPhase==ERestPhase::Rise) return;
    ReleaseGestureAge=GetWorld()->GetTimeSeconds()-BedBeatStart;
    bSleepAfterRest=false;
    if (RestPhase==ERestPhase::Approach) EndHomeScene();
    else RestPhase=ERestPhase::Rise;
}

void ARiverfrontPlayerController::OpenRestChoices()
{
    if (RestPhase!=ERestPhase::Seated && RestPhase!=ERestPhase::Settled) return;
    TArray<FRiverfrontLifeChoice> Choices;
    if (RestPhase==ERestPhase::Seated)
        Choices.Add({TEXT("RestRecline"), TEXT("Lie down"), FSimpleDelegate::CreateUObject(this,&ThisClass::ChooseRest,true,false)});
    Choices.Add({TEXT("RestSleep"), TEXT("Sleep until morning"), FSimpleDelegate::CreateUObject(this,&ThisClass::ChooseRest,true,true)});
    Choices.Add({TEXT("RestLeave"), TEXT("Get up"), FSimpleDelegate::CreateUObject(this,&ThisClass::RiseFromBed)});
    ShowLifeOverlay(MakeRiverfrontChoiceMenu(bBungalowBed ? TEXT("Aangan Bungalow") : TEXT("Flat 2B"),TEXT("Bedside"),Choices,FSimpleDelegate::CreateUObject(this,&ThisClass::ResumeDrive)));
}
