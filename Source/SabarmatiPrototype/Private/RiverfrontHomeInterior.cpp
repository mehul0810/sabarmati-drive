#include "RiverfrontFirstMorningWorld.h"
#include "RiverfrontBungalowWorld.h"
#include "RiverfrontWorld.h"

#include "Components/AudioComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"
#include "TimerManager.h"

namespace
{
constexpr int32 SprayCount = 36;
}

FVector FRiverfrontFirstMorningWorld::ShowerPoint() { return HomePoint(250., 140., 95.); }
FVector FRiverfrontFirstMorningWorld::DinnerPoint() { return HomePoint(-86., 222., 95.); }
FVector FRiverfrontFirstMorningWorld::TelevisionPoint() { return HomePoint(192., 367., 95.); }
FVector FRiverfrontFirstMorningWorld::BalconyPoint() { return HomePoint(0., -66., 95.); }

void FRiverfrontFirstMorningWorld::BuildHomeInterior(ARiverfrontWorld& World)
{
    using ETint = ARiverfrontWorld::ETint;
    using EShape = ARiverfrontWorld::EShape;
    const auto Part = [&](ETint Tint, double X, double Y, double Z, FVector Size, bool bSolid = false)
    {
        World.Box(Tint, HomePoint(X,Y,Z), Size, bSolid);
    };
    const auto Shape = [&](EShape Mesh, ETint Tint, double X, double Y, double Z, FVector Size)
    {
        World.Shape(Mesh, Tint, HomePoint(X,Y,Z), Size);
    };
    // Bathroom partition, 105 cm doorway and shallow tiled wet area.
    Part(ETint::Plaster, 187, 134, 151, {10, 260, 302}, true);
    Part(ETint::Plaster, 201, 264, 152, {36, 10, 304}, true);
    Part(ETint::Plaster, 340, 264, 152, {34, 10, 304}, true);
    Part(ETint::Plaster, 268, 264, 275, {102, 10, 62}, true);
    for (double X : {218., 319.}) Part(ETint::Timber, X, 264, 119, {5, 17, 238});
    Part(ETint::Timber, 268, 264, 240, {106, 17, 6});
    Part(ETint::Timber, 330, 252, 118, {19, 7, 232});
    Part(ETint::PaleStone, 273, 134, 1.35, {158, 248, 1.1});
    Part(ETint::Stone, 273, 71, 2.2, {152, 116, .9});
    Part(ETint::Sandstone, 270, 262, 2.1, {99, 14, 1.5});
    for (int32 Index = 0; Index < 6; ++Index)
    {
        if (Index < 5) Part(ETint::WoodDark, 200. + Index * 29., 134, 2., {.42, 246, .15});
        if (Index > 0) Part(ETint::WoodDark, 273, 15. + Index * 29., 2.8, {155, .46, .12});
        const double Height = 16. + Index * 29.;
        Part(ETint::Ceramic, 195, 132, Height, {3.8, 243, 28.1});
        Part(ETint::Ceramic, 275, 16, Height, {157, 4.6, 28.1});
    }
    Part(ETint::Ceramic, 353, 133, 67, {5, 243, 130});
    Part(ETint::Paint, 275, 16, 208, {157, 6, 36});
    Part(ETint::Clay, 275, 20, 195, {156, 2, 4});

    // Framed splash glass, drain, mixer and rain head.
    Part(ETint::ClearGlass, 324, 119, 103, {64, 2.7, 198}, true);
    for (double X : {292., 355.}) Part(ETint::Rail, X, 119, 103, {2, 4, 200});
    Part(ETint::Rail, 324, 119, 202, {65, 4, 2.7});
    Part(ETint::Rail, 277, 55, 3, {19, 19, .6});
    for (int32 I = -2; I <= 2; ++I) Part(ETint::Shadow, 277 + 2.8 * I, 55, 3.4, {1.3, 14, .2});
    Part(ETint::Brass, 231, 19, 104, {26, 5, 17});
    for (double X : {224., 238.}) Part(ETint::Rail, X, 22, 105, {5, 6, 7});
    Part(ETint::Rail, 260, 54, 214, {2.8, 61, 2.8});
    Shape(EShape::Cylinder, ETint::Brass, 260, 76, 207, {26, 26, 3.5});
    Shape(EShape::Cylinder, ETint::Rail, 260, 76, 205, {24, 24, 1});
    Part(ETint::Ceramic, 331, 48, 109, {43, 30, 3});
    Part(ETint::Paving, 332, 45, 116, {6, 7, 12});

    // Vanity, basin, tap and towel rail.
    Part(ETint::Timber, 331, 191, 53, {47, 57, 52}, true);
    Part(ETint::Sandstone, 330, 191, 80, {53, 64, 5});
    Shape(EShape::Cylinder, ETint::Ceramic, 326, 191, 86, {36, 38, 9});
    Shape(EShape::Cylinder, ETint::PaleStone, 326, 191, 90.7, {30, 32, 1});
    Part(ETint::Brass, 347, 190, 98, {3, 3, 15});
    Part(ETint::Brass, 341, 190, 106, {13, 3, 2});
    Part(ETint::Glass, 355, 189, 146, {2, 51, 67});
    Part(ETint::Timber, 198, 218, 118, {4, 37, 4});
    Part(ETint::Canvas, 199, 219, 97, {10, 32, 45});
    Part(ETint::Paint, 267, 154, 2.6, {53, 29, 1.3});
    auto* Light = NewObject<UPointLightComponent>(&World);
    World.AddInstanceComponent(Light);
    Light->SetupAttachment(World.GetRootComponent());
    Light->SetRelativeLocation(HomePoint(269, 175, 247));
    Light->SetIntensityUnits(ELightUnits::Lumens);
    Light->SetIntensity(34.f);
    Light->SetAttenuationRadius(305.f);
    Light->SetCastShadows(false);
    Light->MaxDrawDistance = 1000.f;
    Light->RegisterComponent();

    World.ShowerSpray = NewObject<UInstancedStaticMeshComponent>(&World);
    auto* Spray = World.ShowerSpray.Get();
    World.AddInstanceComponent(Spray);
    Spray->SetupAttachment(World.GetRootComponent());
    Spray->SetMobility(EComponentMobility::Movable);
    Spray->SetStaticMesh(World.BoxMesh);
    Spray->SetMaterial(0, World.SurfaceMaterials.FindRef(int32(ETint::ClearGlass)));
    Spray->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Spray->SetCanEverAffectNavigation(false);
    Spray->SetCastShadow(false);
    Spray->SetVisibility(false);
    Spray->SetCullDistances(440, 590);
    Spray->RegisterComponent();
    TArray<FTransform> Drops;
    Drops.Init(FTransform(HomePoint(260, 76, 200)), SprayCount);
    Spray->AddInstances(Drops, false);
    if (auto* Sound = LoadObject<USoundWave>(nullptr, TEXT("/Game/Sabarmati/Riverfront/Audio/S_Rain.S_Rain")))
    {
        World.ShowerWater = NewObject<UAudioComponent>(&World);
        auto* Water = World.ShowerWater.Get();
        World.AddInstanceComponent(Water);
        Water->SetupAttachment(World.GetRootComponent());
        Water->SetRelativeLocation(HomePoint(260,76,145));
        Water->SetSound(Sound);
        Water->bAutoActivate = false;
        FSoundAttenuationSettings Distance;
        Distance.AttenuationShapeExtents = FVector(65.);
        Distance.FalloffDistance = 230.;
        Water->AdjustAttenuation(Distance);
        Water->RegisterComponent();
    }

    // Two-place couch and television console. Keep the bathroom approach clear.
    Part(ETint::Timber, 110, 367, 16, {69, 165, 20}, true);
    Part(ETint::Canvas, 84, 367, 53, {27, 171, 68}, true);
    for (double Y : {325., 409.}) Part(ETint::Clay, 118, Y, 39, {61, 80, 21}, true);
    for (double Y : {286., 448.}) Part(ETint::Timber, 119, Y, 54, {75, 12, 47}, true);
    Part(ETint::Roof, 195, 360, 1.8, {122, 144, .9});
    Part(ETint::Timber, 331, 359, 26, {44, 133, 50}, true);
    for (double Y : {314., 404.}) Part(ETint::Rail, 325, Y, 55, {21, 10, 4});
    Part(ETint::Rail, 327, 359, 95, {7, 127, 74}, true);
    World.Television = NewObject<UStaticMeshComponent>(&World);
    auto* Television = World.Television.Get();
    World.AddInstanceComponent(Television);
    Television->SetupAttachment(World.GetRootComponent());
    Television->SetStaticMesh(World.BoxMesh);
    Television->SetMaterial(0, World.SurfaceMaterials.FindRef(int32(ETint::Rail)));
    if (auto* Base = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/EngineMaterials/Widget3DPassThrough_Opaque.Widget3DPassThrough_Opaque")))
    {
        auto* OffMaterial = UMaterialInstanceDynamic::Create(Base, Television);
        OffMaterial->SetVectorParameterValue(TEXT("TintColorAndOpacity"), FLinearColor(.012f,.014f,.017f,1.f));
        Television->SetMaterial(0,OffMaterial);
    }
    Television->SetRelativeLocation(HomePoint(322., 359., 96.));
    Television->SetRelativeScale3D(FVector(.012, 1.22, .69));
    Television->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Television->SetCanEverAffectNavigation(false);
    Television->SetCastShadow(false);
    Television->RegisterComponent();
    Part(ETint::Timber, -205, -52, 43, {156, 40, 8}, true);
    for (double X : {-266., -146.}) Part(ETint::Rail, X, -52, 20, {5, 31, 40});
}

bool ARiverfrontWorld::SetShowerRunning(bool bRunning, bool bBungalow)
{
    auto* Spray = bBungalow ? BungalowShowerSpray.Get() : ShowerSpray.Get();
    auto* Water = bBungalow ? BungalowShowerWater.Get() : ShowerWater.Get();
    FTimerHandle& Timer = bBungalow ? BungalowShowerSprayTimer : ShowerSprayTimer;
    if (!Spray) return false;
    Spray->SetVisibility(bRunning);
    if (Water)
    {
        if (bRunning) Water->FadeIn(.25f, .35f);
        else Water->FadeOut(.25f, 0.f);
    }
    if (!bRunning)
    {
        GetWorldTimerManager().ClearTimer(Timer);
        return true;
    }
    const FVector Origin = bBungalow ? FRiverfrontBungalowWorld::ShowerSprayOrigin()
        : FRiverfrontFirstMorningWorld::HomePoint(260., 76., 202.);
    const auto Update = [this, Spray, Origin]
    {
        const double Time = GetWorld()->GetTimeSeconds();
        TArray<FTransform> Drops;
        Drops.Reserve(SprayCount);
        for (int32 I = 0; I < SprayCount; ++I)
        {
            const double Fall = FMath::Fmod(I * 18.5 + Time * (465. + I % 7 * 26.), 198.);
            const double Angle = I * 2.399963;
            const double Radius = (I % 6 + 2.) * (1.3 + Fall * .012);
            const FVector Point(Origin.X + FMath::Cos(Angle) * Radius, Origin.Y + FMath::Sin(Angle) * Radius, Origin.Z - Fall);
            Drops.Emplace(FRotator::ZeroRotator, Point, FVector(.005, .005, .064 + I % 5 * .013));
        }
        Spray->BatchUpdateInstancesTransforms(0, Drops, true, true, true);
    };
    Update();
    GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(this, Update), .045f, true);
    return true;
}
