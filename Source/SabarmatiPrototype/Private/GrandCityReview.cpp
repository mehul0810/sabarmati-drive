#include "RiverfrontPlayerController.h"

#if !UE_BUILD_SHIPPING
#include "GrandCityLayout.h"
#include "RiverfrontCanalDriveReview.h"
#include "RiverfrontFirstMorningWorld.h"
#include "RiverfrontLifeProfile.h"
#include "RiverfrontPartner.h"
#include "RiverfrontCar.h"
#include "RiverfrontCharacter.h"
#include "RiverfrontGameMode.h"
#include "RiverfrontWorld.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace
{
bool FailGrandCityReview(const TCHAR* Reason)
{
    UE_LOG(LogTemp,Error,TEXT("Grand City review failed: %s."),Reason);
    FPlatformMisc::RequestExitWithStatus(false,1);
    return false;
}

struct FGrandCityReviewRun
{
    FVector Spawn=FVector::ZeroVector;
    double Started=0., LastFrame=0.;
    double StageStarted=0.;
    int32 Probes=0;
    int32 Stage=0;
    bool bCapturedMarket=false;
    TArray<double> FrameMs;
};
}

void ARiverfrontPlayerController::RunGrandCityReview()
{
    using namespace GrandCityLayout;
    if (FParse::Param(FCommandLine::Get(),TEXT("GrandCityShuttleReview")))
    {
        const double Start=FPlatformTime::Seconds();
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this,[this,Start](float)
        {
            if (FPlatformTime::Seconds()-Start>30.) return FailGrandCityReview(TEXT("shuttle timeout"));
            auto* Person=Cast<ARiverfrontCharacter>(GetPawn());
            const auto* WorldMode=GetWorld()->GetAuthGameMode<ARiverfrontGameMode>();
            if (!WorldMode || !Person || bWaking || !Person->GetCharacterMovement()->IsMovingOnGround()) return true;
            const bool City=WorldMode->IsGrandCity();
            const bool Arrival=GetWorld()->URL.HasOption(TEXT("CityShuttle"));
            const FVector Stop=City ? GrandCityLayout::HomeShuttle() : FRiverfrontFirstMorningWorld::MarketShuttle();
            if (Arrival && FVector::Dist2D(Person->GetActorLocation(),Stop)>85.) return FailGrandCityReview(TEXT("arrival outside the stop"));
            const auto* Profile=RiverfrontLife::Load(ProfileSlot);
            if (!Profile || Profile->CashRupees!=100000 || Profile->BankRupees!=500000) return FailGrandCityReview(TEXT("transit wallet or profile"));
            if (!City && Arrival)
            {
                if (IsShowingMenu() || IsMoveInputIgnored() || !Partner.IsValid()) return FailGrandCityReview(TEXT("return to free movement and partner"));
                UE_LOG(LogTemp,Display,TEXT("Grand City shuttle review passed: Kesar to Market and back through E, arrival, wallet, partner and free movement."));
                FPlatformMisc::RequestExitWithStatus(false,0); return false;
            }
            // Place the test resident near the stop. The player-facing prompt and normal E action perform both transfers.
            if (!Person->TeleportTo(Stop-FVector(75,0,0),FRotator::ZeroRotator)) return FailGrandCityReview(TEXT("walkable stop"));
            SetControlRotation(FRotator(-6,0,0));
            if (!UpdateInteractionPrompt().Action.Contains(TEXT("shuttle"))) return FailGrandCityReview(TEXT("transit prompt"));
            Interact();
            if (!bTravelling) return FailGrandCityReview(TEXT("shuttle action"));
            return false;
        }));
        return;
    }
    const auto* Mode=GetWorld()->GetAuthGameMode<ARiverfrontGameMode>();
    auto* Walker=Cast<ARiverfrontCharacter>(GetPawn());
    auto* Car=Mode ? Mode->GetCar() : nullptr;
    if (!Mode || !Mode->IsGrandCity() || !Walker || !IsValid(Car) || GetPlaces().Num()<6 ||
        !Mode->GetDistrict() || Mode->GetDistrict()->GetTeaCounter().IsNearlyZero())
    {
        FailGrandCityReview(TEXT("map, spawn car and destinations"));
        return;
    }

    const auto Run=MakeShared<FGrandCityReviewRun>();
    for (int32 Y : {MarketStreet,FoundryStreet})
        for (double Offset : {-340.,-170.,170.,340.})
            for (int32 X=WestAbutment-600;X<=EastAbutment+600;X+=50)
            {
                const double Height=BridgeHeight(X);
                FHitResult Hit;
                if (!GetWorld()->LineTraceSingleByObjectType(Hit,FVector(X,Y+Offset,Height+90.),
                    FVector(X,Y+Offset,Height-70.),FCollisionObjectQueryParams(ECC_WorldStatic))
                    || !Hit.GetComponent() || !Hit.GetComponent()->ComponentHasTag(TEXT("CityRoad"))
                    || FMath::Abs(Hit.ImpactPoint.Z-Height)>4. || Hit.ImpactNormal.Z<.98)
                {
                    UE_LOG(LogTemp,Error,TEXT("Grand City crossing probe: x=%d y=%.1f expected=%.1f hit=%.1f"),
                        X,Y+Offset,Height,Hit.ImpactPoint.Z);
                    FailGrandCityReview(TEXT("crossing load surface"));
                    return;
                }
                ++Run->Probes;
            }
    int32 WalkProbes = 0;
    for (const int32 Street : {MarketStreet, FoundryStreet})
        for (const double Side : {-1., 1.})
            for (int32 X = WestAbutment-200; X <= EastAbutment+200; X += 100)
            {
                const double Y = Street + Side*.5*(BoulevardWidth+BridgeWalkWidth);
                const double Z = BridgeHeight(X)+10.;
                FHitResult Hit;
                if (!GetWorld()->LineTraceSingleByObjectType(Hit,FVector(X,Y,Z+40.),FVector(X,Y,Z-40.),
                    FCollisionObjectQueryParams(ECC_WorldStatic)) || !Hit.GetComponent()
                    || !Hit.GetComponent()->ComponentHasTag(TEXT("CityFootpath")) || FMath::Abs(Hit.ImpactPoint.Z-Z)>3.)
                {
                    UE_LOG(LogTemp,Error,TEXT("Canal pavement discontinuity at %.0f,%.0f (height %.1f, hit %s)"),double(X),Y,Z,*GetNameSafe(Hit.GetComponent()));
                    FailGrandCityReview(TEXT("bridge pavement and street landing"));
                    return;
                }
                ++WalkProbes;
            }
    UE_LOG(LogTemp,Display,TEXT("Grand City: %d pedestrian pavement contacts across both bridges and landings."),WalkProbes);
    if (FParse::Param(FCommandLine::Get(),TEXT("GrandCityWalkBridge")))
    {
        const double Y=MarketStreet+.5*(BoulevardWidth+BridgeWalkWidth);
        const FVector Start(WestAbutment-280.,Y,107.);
        if (!Walker->TeleportTo(Start,FRotator::ZeroRotator)) { FailGrandCityReview(TEXT("pavement approach")); return; }
        SetControlRotation(FRotator(-8.,0,0));
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this,[this,Start,Y,Begin=FPlatformTime::Seconds(),Steps=0](float) mutable
        {
            auto* Person=Cast<ARiverfrontCharacter>(GetPawn());
            if (!Person || FPlatformTime::Seconds()-Begin>120.) return FailGrandCityReview(TEXT("walking across Market Bridge"));
            const FVector Here=Person->GetActorLocation();
            if (Here.X>Start.X+100.)
            {
                FHitResult Floor;
                if (!GetWorld()->LineTraceSingleByObjectType(Floor,Here,Here-FVector(0,0,150),FCollisionObjectQueryParams(ECC_WorldStatic))
                    || !Floor.GetComponent() || !Floor.GetComponent()->ComponentHasTag(TEXT("CityFootpath"))
                    || FMath::Abs(Here.Y-Y)>60. || !Person->GetCharacterMovement()->IsMovingOnGround())
                    return FailGrandCityReview(TEXT("pedestrian left the bridge pavement"));
                ++Steps;
            }
            if (Here.X>=GrandCityLayout::EastAbutment+200.)
            {
                UE_LOG(LogTemp,Display,TEXT("Grand City bridge walk passed: %.1f m, %d grounded frames, %.1f seconds."),(Here.X-Start.X)/100.,Steps,FPlatformTime::Seconds()-Begin);
                FPlatformMisc::RequestExitWithStatus(false,0); return false;
            }
            Person->AddMovementInput(FVector::ForwardVector,1.f,true);
            return true;
        }));
        return;
    }
    Run->Spawn=Walker->GetActorLocation();
    Run->Started=FPlatformTime::Seconds();
    int32 Seconds=8;
    FParse::Value(FCommandLine::Get(),TEXT("GrandCitySoakSeconds="),Seconds);
    Seconds=FMath::Clamp(Seconds,8,1200);
    const FString Evidence=FPaths::ProjectSavedDir()/TEXT("GrandCityReview");
    IFileManager::Get().MakeDirectory(*Evidence,true);
    SetControlRotation(FRotator(-7,164,0));
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this,
        [this,Run,Evidence,Seconds,Expected=TWeakObjectPtr<ARiverfrontCar>(Car)](float)
        {
            const double Now=FPlatformTime::Seconds();
            const double Age=Now-Run->Started;
            const auto Tap=[this](FKey Key)
            {
                if (!PlayerInput) return;
                const auto* View=GetWorld()->GetGameViewport();
                if (!View || !View->Viewport) return;
                for (EInputEvent Event : {IE_Pressed,IE_Released})
                {
                    InputKey(FInputKeyEventArgs(View->Viewport,FInputDeviceId::CreateFromInternalId(0),
                        Key,Event,FPlatformTime::Cycles64()));
                    ProcessPlayerInput(0.f,false);
                }
            };
            auto* Person=Cast<ARiverfrontCharacter>(GetPawn());
            auto* Parked=Expected.Get();
            if (!Parked) return FailGrandCityReview(TEXT("parked car disappeared"));
            if (Run->Stage==0)
            {
                if (Age<2.) return true;
                if (!Person) return FailGrandCityReview(TEXT("walk pawn"));
                Run->Spawn=Person->GetActorLocation();
                FScreenshotRequest::RequestScreenshot(Evidence/TEXT("market-street.png"),false,false);
                Run->StageStarted=Now;
                ++Run->Stage;
                return true;
            }
            if (Run->Stage==1)
            {
                if (!Person) return FailGrandCityReview(TEXT("walk pawn"));
                if (Run->Spawn.X-Person->GetActorLocation().X<220. && Now-Run->StageStarted<6.)
                {
                    Person->AddMovementInput(FVector(-1,0,0),1.f,true);
                    return true;
                }
                if (Run->Spawn.X-Person->GetActorLocation().X<200.)
                {
                    UE_LOG(LogTemp,Error,TEXT("Grand City walk: start %s end %s, mode %d, velocity %s."),
                        *Run->Spawn.ToCompactString(),*Person->GetActorLocation().ToCompactString(),
                        int32(Person->GetCharacterMovement()->MovementMode),*Person->GetVelocity().ToCompactString());
                    return FailGrandCityReview(TEXT("walk down the market footpath"));
                }
                const FVector Reach(Parked->GetActorLocation().X+10.,GrandCityLayout::WalkY,Run->Spawn.Z);
                if (!Person->TeleportTo(Reach,FRotator(0,-90,0))) return FailGrandCityReview(TEXT("approach parked door"));
                SetControlRotation((Parked->DoorInteractionPoint(Person->GetActorLocation())-
                    Person->GetActorLocation()).GetSafeNormal2D().Rotation());
                const auto Prompt=UpdateInteractionPrompt();
                if (!Prompt.Action.StartsWith(TEXT("Enter")))
                {
                    UE_LOG(LogTemp,Error,TEXT("Grand City parking: player %s car %s, near=%d, prompt '%s'."),
                        *Person->GetActorLocation().ToCompactString(),*Parked->GetActorLocation().ToCompactString(),
                        Parked->IsNearDoor(*Person),*Prompt.Action);
                    return FailGrandCityReview(TEXT("parked car prompt"));
                }
                Tap(EKeys::E);
                if (GetPawn()!=Parked) return FailGrandCityReview(TEXT("enter selected car"));
                Run->StageStarted=Now;
                ++Run->Stage;
                return true;
            }
            if (Run->Stage==2 && Now-Run->StageStarted>=1.5)
            {
                if (GetPawn()!=Parked) return FailGrandCityReview(TEXT("car possession"));
                int32 DriveSeconds = 0;
                if (FParse::Value(FCommandLine::Get(),TEXT("GrandCityDriveSeconds="),DriveSeconds))
                {
                    StartCanalDriveReview(*this,*Parked,Evidence,FMath::Clamp(DriveSeconds,30,1200));
                    return false;
                }
                FScreenshotRequest::RequestScreenshot(Evidence/TEXT("canal-district-driving.png"),false,false);
                ++Run->Stage;
                return true;
            }
            if (Run->Stage==3 && !FScreenshotRequest::IsScreenshotRequested())
            {
                Tap(EKeys::E);
                if (!Cast<ARiverfrontCharacter>(GetPawn())) return FailGrandCityReview(TEXT("safe exit from parked car"));
                ++Run->Stage;
            }
            if (Age>=5. && !Run->bCapturedMarket)
            {
                if (Run->LastFrame>0.) Run->FrameMs.Add((Now-Run->LastFrame)*1000.);
                Run->LastFrame=Now;
            }
            if (Age>Seconds+35.) return FailGrandCityReview(TEXT("timed out at the market or car"));
            if (Age<Seconds || Run->Stage<4 || FScreenshotRequest::IsScreenshotRequested()) return true;
            if (!Run->bCapturedMarket)
            {
                Run->bCapturedMarket=true;
                if (Person && Person->TeleportTo(FVector(MarketX+600,MarketStreet+1050,106),FRotator(0,69,0)))
                {
                    SetControlRotation(FRotator(3,69,0));
                    FScreenshotRequest::RequestScreenshot(Evidence/TEXT("canal-market-sign.png"),false,false);
                    return true;
                }
            }
            if (Run->FrameMs.IsEmpty() || Run->Stage!=4) return FailGrandCityReview(TEXT("incomplete play sample"));
            Run->FrameMs.Sort();
            const auto Percentile=[&](double Fraction){return Run->FrameMs[int32((Run->FrameMs.Num()-1)*Fraction)];};
            UE_LOG(LogTemp,Display,TEXT("Grand City review passed: %d bridge probes, market walk, parked entry/exit, %.1fs, %d frames, median=%.2f ms p95=%.2f ms; %s."),
                Run->Probes,Age,Run->FrameMs.Num(),Percentile(.50),Percentile(.95),*Evidence);
            FPlatformMisc::RequestExitWithStatus(false,0);
            return false;
        }),0.f);
}
#endif
