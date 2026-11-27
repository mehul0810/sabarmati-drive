#include "RiverfrontPlayerController.h"
#include "RiverfrontCar.h"
#include "RiverfrontCharacter.h"
#include "RiverfrontFirstMorningWorld.h"
#include "RiverfrontLifeMenu.h"
#include "RiverfrontLifeProfile.h"
#include "RiverfrontPartner.h"

#include "Components/AudioComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"
#include "Widgets/SWidget.h"

namespace
{
constexpr double BeatSeconds=.60;
constexpr double SongLength=16.*BeatSeconds;
}

bool ARiverfrontPlayerController::PlaySharedTune(USceneComponent* Speaker)
{
    if (SharedTune.IsValid()) SharedTune->Stop();
    auto* Song=LoadObject<USoundWave>(nullptr,TEXT("/Game/Sabarmati/Riverfront/Audio/S_PorchRefrain.S_PorchRefrain"));
    if (!Song) return false;
    SharedTune=Speaker ? UGameplayStatics::SpawnSoundAttached(Song,Speaker) : UGameplayStatics::SpawnSound2D(this,Song,.68f);
    return SharedTune.IsValid();
}

void ARiverfrontPlayerController::InvitePorchDance()
{
    if (IsShowingMenu() || HomeScene!=EHomeScene::None || !HomeWalker()) return;
    const auto* Person=Partner.Get();
    if (!Person || FVector::DistSquared(Person->GetActorLocation(),GetPawn()->GetActorLocation())>FMath::Square(280.))
    {
        Notice(TEXT("Ask your partner to walk with you to the porch."));
        return;
    }
    TArray<FRiverfrontLifeChoice> Choices;
    Choices.Add({TEXT("RadioDance"),TEXT("Dance together"),FSimpleDelegate::CreateUObject(this,&ThisClass::StartPorchDance)});
    ShowLifeOverlay(MakeRiverfrontChoiceMenu(Person->PartnerName(),TEXT("I love this tune. One dance?"),Choices,
        FSimpleDelegate::CreateUObject(this,&ThisClass::ResumeDrive)));
}

void ARiverfrontPlayerController::StartPorchDance()
{
    if (IsShowingMenu()) ResumeDrive();
    auto* Walker=HomeWalker();
    auto* Person=Partner.Get();
    if (!Walker || !Person || HomeScene!=EHomeScene::None || Walker->bIsCrouched || Person->bIsCrouched) return;
    Person->StopWalk();
    bPartnerFollowing=false;
    bPartnerTeaPlanned=false;
    bWalkerWest=Walker->GetActorLocation().X<Person->GetActorLocation().X;
    HomeScene=EHomeScene::PorchDance;
    SceneWalker=Walker;
    ScenePartner=Person;
    DanceStart=DanceStop=-1.;
    RadioInvited=GetWorld()->GetTimeSeconds();
    SetIgnoreMoveInput(true);
}

void ARiverfrontPlayerController::StopPorchDance()
{
    if (HomeScene!=EHomeScene::PorchDance) return;
    if (DanceStart<0.) { EndHomeScene(); return; }
    if (DanceStop>=0.) return;
    DanceStop=GetWorld()->GetTimeSeconds();
    if (SharedTune.IsValid()) SharedTune->FadeOut(.45f,0.f);
}

void ARiverfrontPlayerController::UpdatePorchDance(float Dt)
{
    auto* Walker=SceneWalker.Get();
    auto* Person=ScenePartner.Get();
    if (!Walker || !Person || GetPawn()!=Walker)
    {
        if (SharedTune.IsValid()) SharedTune->Stop();
        EndHomeScene(); return;
    }
    const double Now=GetWorld()->GetTimeSeconds();
    if (DanceStart<0.)
    {
        bool Ready=true;
        ARiverfrontCharacter* People[]={Walker,Person};
        const auto At=FRiverfrontFirstMorningWorld::HomePoint;
        for (int32 I=0; I<2; ++I)
        {
            const bool West=bWalkerWest!=(I!=0);
            auto* Resident=People[I];
            const FVector Here=Resident->GetActorLocation();
            const FVector Mark=At(West?70.:171.,-58,95);
            const FVector Next=Here.Y>At(0,-34,0).Y ? At(0,-62,95) : Mark;
            const FVector Gap=Next-Here;
            if (Gap.SizeSquared2D()>FMath::Square(4.))
            {
                Resident->AddMovementInput(Gap.GetSafeNormal2D(),FMath::Clamp(float(Gap.Size2D()/64.),.15f,.7f),true);
                Ready=false; continue;
            }
            Resident->GetCharacterMovement()->StopMovementImmediately();
            const FRotator Facing(0,West?-64.:-116.,0);
            Resident->SetActorRotation(FMath::RInterpConstantTo(Resident->GetActorRotation(),Facing,Dt,185.f));
            if (!Facing.Equals(Resident->GetActorRotation(),2.f)) Ready=false;
        }
        if (!Ready)
        {
            if (Now-RadioInvited>10.) { EndHomeScene(); Notice(TEXT("Make room for both of you on the porch.")); }
            return;
        }
        if (!Walker->BeginPorchDance() || !Person->BeginPorchDance()) { EndHomeScene(); return; }
        DanceStart=Now;
        PlaySharedTune(nullptr);
        Notice(TEXT("Porch radio · E to finish dancing"));
    }
    const double Age=Now-DanceStart;
    const double Release=DanceStop>=0. ? Now-DanceStop : FMath::Max(0.,Age-(SongLength-.6));
    const float Weight=FMath::SmoothStep(0.,.6,Age)*(1.-FMath::SmoothStep(0.,.6,Release));
    Walker->DanceStep(Age/BeatSeconds,Weight,false);
    Person->DanceStep(Age/BeatSeconds,Weight,true);
    if (Release>=.6)
    {
        const bool Finished=DanceStop<0.;
        EndHomeScene();
        if (Finished)
        {
            const FText Error=RiverfrontLife::RememberPorchSong(ProfileSlot);
            Notice(Error.IsEmpty()?TEXT("Our porch song · J on the car radio"):Error.ToString());
        }
    }
}

void ARiverfrontPlayerController::CarRadio()
{
    auto* Car=Cast<ARiverfrontCar>(GetPawn());
    if (!Car || IsShowingMenu() || !bLifeActive) return;
    if (SharedTune.IsValid() && SharedTune->IsPlaying()) { SharedTune->FadeOut(.3f,0.f); return; }
    const auto* Profile=RiverfrontLife::Load(ProfileSlot);
    if (!Profile || !Profile->bSharedPorchSong) { Notice(TEXT("Share a tune on the porch to save a radio preset.")); return; }
    Notice(PlaySharedTune(Car->GetRootComponent()) ? TEXT("Car radio · Our porch song") : TEXT("The radio could not play this preset."));
}
