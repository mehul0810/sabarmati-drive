#include "RiverfrontCanalDriveReview.h"
#if !UE_BUILD_SHIPPING
#include "GrandCityLayout.h"
#include "RiverfrontCar.h"
#include "RiverfrontGameMode.h"
#include "RiverfrontTraffic.h"
#include "EngineUtils.h"
#include "RiverfrontPlayerController.h"
#include "RiverfrontWorld.h"
#include "Algo/BinarySearch.h"
#include "InputKeyEventArgs.h"
#include "Containers/Ticker.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace
{
struct FCanalDrive
{
    double Started=0., LastFrame=0., LastProgress=0., Metres=0.;
    FVector Previous=FVector::ZeroVector, SegmentStart=FVector::ZeroVector, ProgressMark=FVector::ZeroVector;
    TArray<float> Frames;
    int32 Corner=0, CornersPassed=0;
    bool Throttle=false, Brake=false, Left=false, Right=false, Rain=false;
    double NextScan=0., TrafficLimit=1600.;
    FString Obstacle;
};
}

void StartCanalDriveReview(ARiverfrontPlayerController& Player, ARiverfrontCar& Car, const FString& Folder, int32 Seconds)
{
    using namespace GrandCityLayout;
    const TArray<FVector2D> Corners = {
        {EastStreets[1]+190., MarketStreet-222.}, {EastStreets[1]+190., FoundryStreet+222.},
        {WestStreets[2]-190., FoundryStreet+222.}, {WestStreets[2]-190., MarketStreet-222.}
    };
    auto Drive = MakeShared<FCanalDrive>();
    Drive->Started=Drive->LastFrame=Drive->LastProgress=FPlatformTime::Seconds();
    Drive->Previous=Drive->ProgressMark=Car.GetActorLocation();
    Drive->SegmentStart=FVector(Drive->Previous.X,MarketStreet-222.,0);
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(&Player,
        [&Player,Driver=TWeakObjectPtr<ARiverfrontCar>(&Car),Drive,Folder,Seconds,Corners](float)
    {
        auto* Vehicle=Driver.Get();
        auto* Mode=Player.GetWorld()->GetAuthGameMode<ARiverfrontGameMode>();
        auto* District=Mode ? Mode->GetDistrict() : nullptr;
        if (!Vehicle || Player.GetPawn()!=Vehicle || !District)
        {
            UE_LOG(LogTemp,Error,TEXT("Canal drive failed: lost car or district"));
            FPlatformMisc::RequestExitWithStatus(false,1); return false;
        }
        const double Now=FPlatformTime::Seconds(), Age=Now-Drive->Started;
        const FVector Here=Vehicle->GetActorLocation();
        Drive->Metres+=FVector::Dist2D(Here,Drive->Previous)*.01;
        Drive->Previous=Here;
        if (FVector::DistSquared2D(Here,Drive->ProgressMark)>FMath::Square(450.))
        {
            Drive->ProgressMark=Here; Drive->LastProgress=Now;
        }
        if (Age>5.) Drive->Frames.Add(float(1000.*(Now-Drive->LastFrame)));
        Drive->LastFrame=Now;
        const auto Key=[&](FKey Button,bool Down,bool& Held)
        {
            if (Down!=Held && Player.GetWorld()->GetGameViewport())
            {
                Player.InputKey(FInputKeyEventArgs(Player.GetWorld()->GetGameViewport()->Viewport,FInputDeviceId::CreateFromInternalId(0),Button,Down?IE_Pressed:IE_Released,FPlatformTime::Cycles64()));
                Held=Down;
            }
        };
        if (Age>=Seconds || Now-Drive->LastProgress>65.)
        {
            Key(EKeys::W,false,Drive->Throttle); Key(EKeys::A,false,Drive->Left); Key(EKeys::D,false,Drive->Right);
            Key(EKeys::SpaceBar,true,Drive->Brake);
            Drive->Frames.Sort();
            const int32 N=Drive->Frames.Num();
            if (N==0) { FPlatformMisc::RequestExitWithStatus(false,1); return false; }
            const FString Summary=FString::Printf(TEXT("seconds=%.1f frames=%d metres=%.1f corners=%d rain=%d p50=%.2f p95=%.2f p99=%.2f over100=%d x=%.0f y=%.0f yaw=%.1f"),
                Age,N,Drive->Metres,Drive->CornersPassed,Drive->Rain,Drive->Frames[N/2],Drive->Frames[FMath::CeilToInt(.95*N)-1],
                Drive->Frames[FMath::CeilToInt(.99*N)-1],N-Algo::UpperBound(Drive->Frames,100.f),Here.X,Here.Y,Vehicle->GetActorRotation().Yaw);
            const bool Passed=Age>=Seconds && Drive->Metres>=100. && (Seconds<180 || (Drive->CornersPassed>=4 && Drive->Rain));
            FFileHelper::SaveStringToFile(Summary,*(Folder/TEXT("canal-drive.txt")));
            UE_LOG(LogTemp,Display,TEXT("Grand City canal drive %s: %s; lead %s; vehicle %s"),Passed?TEXT("passed"):TEXT("failed"),*Summary,*Drive->Obstacle,*Vehicle->GetHint());
            FPlatformMisc::RequestExitWithStatus(false,Passed?0:1); return false;
        }
        if (!Drive->Rain && Seconds>=180 && Age>=Seconds*.5)
        {
            for (int32 Step=0; Step<3 && FCString::Strcmp(District->WeatherName(),TEXT("Monsoon"))!=0; ++Step) District->CycleWeather();
            Drive->Rain=true;
        }
        const FVector2D Position(Here);
        const FVector2D End=Corners[Drive->Corner], Start(Drive->SegmentStart);
        const FVector2D Heading=(End-Start).GetSafeNormal();
        const double Speed=Vehicle->GetSpeedKph()/.036;
        const double Remaining=FVector2D::DotProduct(End-Position,Heading);
        if (Remaining<350.)
        {
            Drive->SegmentStart=FVector(End,0.);
            Drive->Corner=(Drive->Corner+1)%Corners.Num(); ++Drive->CornersPassed;
            UE_LOG(LogTemp,Display,TEXT("Canal drive turn %d at %s, %.1f km/h"),Drive->CornersPassed,*Here.ToCompactString(),Vehicle->GetSpeedKph());
            return true;
        }
        const double Along=FVector2D::DotProduct(Position-Start,Heading);
        const FVector2D Aim=Start+Heading*(Along+FMath::Clamp(530.+Speed*.48,530.,1480.));
        const double Error=FMath::FindDeltaAngleDegrees(Vehicle->GetActorRotation().Yaw,FVector(Aim-Position,0.).Rotation().Yaw);
        if (Now>=Drive->NextScan)
        {
            Drive->NextScan=Now+.12;
            Drive->TrafficLimit=1600.; Drive->Obstacle.Reset();
            const FVector2D Forward(Vehicle->GetActorForwardVector());
            for (TActorIterator<ARiverfrontRoadAgent> It(Player.GetWorld()); It; ++It)
            {
                const FVector2D Offset=FVector2D(It->GetActorLocation())-Position;
                const double Gap=FVector2D::DotProduct(Offset,Forward)-Vehicle->GetCollisionExtents().X-It->HalfLength;
                const double Across=FMath::Abs(FVector2D::CrossProduct(Offset,Forward));
                if (FVector2D::DotProduct(Offset,Forward)<=0. || Gap>3300. || Across>It->HalfWidth+Vehicle->GetCollisionExtents().Y+18.) continue;
                const double Safe=FMath::Sqrt(700.*FMath::Max(0.,Gap-145.));
                if (Safe<Drive->TrafficLimit)
                {
                    Drive->TrafficLimit=Safe;
                    Drive->Obstacle=FString::Printf(TEXT("%s at %s gap %.0f lateral %.0f"),It->GetVehicleLabel(),*It->GetActorLocation().ToCompactString(),Gap,Across);
                }
            }
        }
        const double CornerLimit=FMath::Abs(Error)>19. ? 340. : FMath::Min(1600.,FMath::Sqrt(700.*FMath::Max(0.,Remaining-550.)+340.*340.));
        const double Limit=FMath::Min(Drive->TrafficLimit,CornerLimit);
        Key(EKeys::A,Error< -1.8,Drive->Left); Key(EKeys::D,Error>1.8,Drive->Right);
        Key(EKeys::SpaceBar,Limit<1. || Speed>Limit+45.,Drive->Brake); Key(EKeys::W,Speed<Limit,Drive->Throttle);
        return true;
    }));
}
#endif
