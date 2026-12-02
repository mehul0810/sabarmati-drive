#include "RiverfrontGameMode.h"
#include "DistrictLoadProgress.h"

#include "Engine/AssetManager.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "GameFramework/PlayerStart.h"
#include "RiverfrontCar.h"
#include "RiverfrontCharacter.h"
#include "RiverfrontFirstMorningWorld.h"
#include "RiverfrontHUD.h"
#include "RiverfrontPedestrian.h"
#include "RiverfrontPigeon.h"
#include "RiverfrontTraffic.h"
#include "RiverfrontPlayerController.h"
#include "RiverfrontWorld.h"

ARiverfrontGameMode::ARiverfrontGameMode()
{
    DefaultPawnClass = ARiverfrontCharacter::StaticClass();
    HUDClass = ARiverfrontHUD::StaticClass();
    PlayerControllerClass = ARiverfrontPlayerController::StaticClass();
    WalkSpawn = ARiverfrontWorld::SpawnPoint;
    SpawnYaw = ARiverfrontWorld::SpawnYaw;
}

void ARiverfrontGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);
    if (!FParse::Param(FCommandLine::Get(), TEXT("SabarmatiPublicAvatar")))
    {
        TSoftClassPtr<ARiverfrontCharacter> ChosenAvatar = PlayerAvatarClass;
        if (ChosenAvatar.IsNull())
        {
            ChosenAvatar = TSoftClassPtr<ARiverfrontCharacter>(
                FSoftObjectPath(TEXT("/Game/Sabarmati/MetaHumans/BP_SabarmatiPlayer.BP_SabarmatiPlayer_C")));
        }
        if (!ChosenAvatar.IsNull())
        {
            UClass* Avatar = ChosenAvatar.Get();
            if (!Avatar && FPackageName::DoesPackageExist(ChosenAvatar.ToSoftObjectPath().GetLongPackageName()))
            {
                // Defer the pawn and its motion-matching dependencies until the district build
                // is running, so the loading screen is not held open by an actor that spawns
                // only after the player finishes character creation.
                PendingAvatarClass = ChosenAvatar;
                AvatarLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(ChosenAvatar.ToSoftObjectPath());
            }
            if (Avatar && Avatar->IsChildOf(ARiverfrontCharacter::StaticClass()) &&
                !Avatar->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
            {
                DefaultPawnClass = Avatar;
                UE_LOG(LogTemp, Display, TEXT("Sabarmati player class: %s"), *Avatar->GetPathName());
            }
            else if (!PlayerAvatarClass.IsNull() && Avatar)
            {
                UE_LOG(LogTemp, Warning, TEXT("Sabarmati player class %s is unavailable or incompatible; using %s."),
                    *PlayerAvatarClass.ToString(), *GetNameSafe(DefaultPawnClass.Get()));
            }
        }
    }
    bGrandCityRequested = UGameplayStatics::HasOption(Options,TEXT("GrandCity"));
    bCityRequested = UGameplayStatics::HasOption(Options,TEXT("SabarmatiCity"));
#if !UE_BUILD_SHIPPING
    if (!UGameplayStatics::HasOption(Options,TEXT("SabarmatiRiverfront")))
    {
        bCityRequested |= FParse::Param(FCommandLine::Get(),TEXT("SabarmatiCity"));
        bGrandCityRequested |= !UGameplayStatics::HasOption(Options,TEXT("SabarmatiCity"))
            && FParse::Param(FCommandLine::Get(),TEXT("GrandCity"));
    }
#endif
    bCityRequested |= bGrandCityRequested;
}

void ARiverfrontGameMode::ApplyPendingAvatar()
{
    if (PendingAvatarClass.IsNull())
    {
        return;
    }
    UClass* Avatar = PendingAvatarClass.Get();
    if (Avatar && Avatar->IsChildOf(ARiverfrontCharacter::StaticClass()) &&
        !Avatar->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
    {
        DefaultPawnClass = Avatar;
        UE_LOG(LogTemp, Display, TEXT("Sabarmati player class: %s"), *Avatar->GetPathName());
    }
    PendingAvatarClass.Reset();
}

APawn* ARiverfrontGameMode::SpawnDefaultPawnFor_Implementation(AController* NewPlayer, AActor* StartSpot)
{
    if (AvatarLoadHandle.IsValid())
    {
        AvatarLoadHandle->WaitUntilComplete();
    }
    ApplyPendingAvatar();
    return Super::SpawnDefaultPawnFor_Implementation(NewPlayer, StartSpot);
}

void ARiverfrontGameMode::BeginPlay()
{
    const double StartupStart = FPlatformTime::Seconds();
    double StartupLast = StartupStart;
    auto MarkStartup = [&](const TCHAR* Phase)
    {
        const double Now = FPlatformTime::Seconds();
        UE_LOG(LogTemp, Display, TEXT("Sabarmati startup: %s %.1f ms (total %.1f ms)"),
            Phase, (Now - StartupLast) * 1000.0, (Now - StartupStart) * 1000.0);
        StartupLast = Now;
    };
    FVector CarSpawn = ARiverfrontWorld::CarPosition;
    double CarYaw = 0.0;
    ARiverfrontWorld* River = GetWorld()->SpawnActor<ARiverfrontWorld>();
    District = River;
    if (River)
    {
        if (bCityRequested)
        {
            FVector CityWalk = WalkSpawn;
            FVector CityCar = CarSpawn;
            double CityYaw = SpawnYaw;
            bCityBuilt = River->BuildCity(CityWalk,CityCar,CityYaw,bGrandCityRequested);
            if (bCityBuilt)
            {
                WalkSpawn = CityWalk;
                CarSpawn = CityCar;
                SpawnYaw = CarYaw = CityYaw;
                if (RiverStart)
                {
                    const FRotator Facing(0.0, SpawnYaw, 0.0);
                    RiverStart->SetActorLocationAndRotation(WalkSpawn, Facing);
                    // Standalone startup can already have chosen a spawn before world construction.
                    if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
                    {
                        Pawn->TeleportTo(WalkSpawn, Facing, false, true);
                    }
                }
            }
        }
        if (!bCityBuilt)
        {
            River->Build();
            ARiverfrontPedestrian::SpawnRiverfrontCrowd(*GetWorld());
            ARiverfrontPigeon::SpawnPromenadeFlock(*River);
        }
    }

    MarkStartup(TEXT("district"));
    DistrictLoadProgress::Reached(4);
    const FRotator CarFacing(0.0, CarYaw, 0.0);
    Car = GetWorld()->SpawnActor<ARiverfrontCar>(CarSpawn, CarFacing);
    if (IsValid(Car) && IsValid(River) && FPackageName::DoesPackageExist(
        TEXT("/Game/Sabarmati/Riverfront/Vehicles/SM_SabarmatiCrossover")))
    {
        // The Atal zebra crossing sits 11.7 m behind the hatch. Keep the second car's
        // rear clear of the stripes as well as leaving room to exit the first car.
        const double RiverfrontSpacings[] = {620., 705., 765.};
        const double CitySpacings[] = {900., 1160., 1460.};
        for (const double Distance : bCityBuilt ? CitySpacings : RiverfrontSpacings)
        {
            if (ARiverfrontCar* Parked = SpawnCrossover(*River, CarSpawn - CarFacing.Vector() * Distance, CarFacing))
            {
                Crossover = Parked;
                break;
            }
        }
    }
    MarkStartup(TEXT("vehicles"));
    DistrictLoadProgress::Reached(5);
    Traffic=GetWorld()->SpawnActor<ARiverfrontTraffic>();
    if (Traffic) Traffic->Start(bCityBuilt, bCityBuilt ? WalkSpawn : FRiverfrontFirstMorningWorld::StreetPoint());
    MarkStartup(TEXT("traffic"));
    if (AvatarLoadHandle.IsValid() && AvatarLoadHandle->HasLoadCompleted())
    {
        ApplyPendingAvatar();
    }
    Super::BeginPlay();
    MarkStartup(TEXT("begin-play"));
    DistrictLoadProgress::Reached(6);
}

ARiverfrontTraffic* ARiverfrontGameMode::GetTraffic() const { return Traffic.Get(); }

ARiverfrontCar* ARiverfrontGameMode::SpawnCrossover(ARiverfrontWorld& WorldActor,
    const FVector& Position, const FRotator& Facing)
{
    UWorld* World = GetWorld();
    const FVector Extents = ARiverfrontCar::GetCrossoverBounds();
    const FQuat Orientation = Facing.Quaternion();
    // Validate both axles and both sides. Decorative meshes and water aren't road surfaces.
    for (const double X : {-160.0, 160.0})
    {
        for (const double Y : {-81.0, 81.0})
        {
            const FVector Spot = Position + Orientation.RotateVector(FVector(X, Y, 0.0));
            FHitResult Hit;
            if (!World->LineTraceSingleByChannel(Hit, Spot + FVector(0, 0, 80), Spot - FVector(0, 0, 110),
                ECC_Visibility) || Hit.GetActor() != &WorldActor || FMath::Abs(Hit.ImpactPoint.Z) > 3.0)
            {
                return nullptr;
            }
        }
    }
    if (World->OverlapBlockingTestByProfile(Position, Orientation, TEXT("BlockAllDynamic"),
        FCollisionShape::MakeBox(Extents), FCollisionQueryParams::DefaultQueryParam))
    {
        return nullptr;
    }
    const FTransform Placement(Facing, Position);
    ARiverfrontCar* Result = World->SpawnActorDeferred<ARiverfrontCar>(ARiverfrontCar::StaticClass(), Placement,
        nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (Result)
    {
        Result->UseCrossoverBody();
        UGameplayStatics::FinishSpawningActor(Result, Placement);
        UE_LOG(LogTemp, Display, TEXT("Sabarmati Drive: parked crossover at %s; road probes=4/4."),
            *Position.ToCompactString());
    }
    return Result;
}

void ARiverfrontGameMode::ForEachEnterableCar(const ARiverfrontCharacter& Character, TFunctionRef<void(ARiverfrontCar&)> Visit) const
{
    for (ARiverfrontCar* Candidate : {Car.Get(), Crossover.Get()})
    {
        if (IsValid(Candidate) && Candidate->IsNearDoor(Character)) Visit(*Candidate);
    }
    if (Traffic) Traffic->ForEachParkedCar(Character,Visit);
}

AActor* ARiverfrontGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
    if (!IsValid(RiverStart))
    {
        RiverStart = GetWorld()->SpawnActor<APlayerStart>(
            WalkSpawn, FRotator(0, SpawnYaw, 0));
    }
    return RiverStart ? RiverStart.Get() : Super::ChoosePlayerStart_Implementation(Player);
}
