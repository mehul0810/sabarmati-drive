#include "RiverfrontBungalowWorld.h"
#include "RiverfrontWorld.h"

#include "Components/AudioComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWave.h"
#include "TimerManager.h"

namespace
{
// Located along the west-bank riverfront pavement just east of Kesar Apartments.
constexpr double OriginX = -100.;
constexpr double OriginY = 5450.;
constexpr double PlinthZ = 32.;
constexpr double CeilingZ = PlinthZ + 328.;
constexpr int32 BungalowSprayCount = 36;

FVector At(double X, double Y, double Z)
{
    return FVector(OriginX + X, OriginY + Y, Z);
}

void BungalowLettering(ARiverfrontWorld& World, const TCHAR* Words, FVector Position, double Yaw,
    float Size, FColor Ink)
{
    auto* Sign = NewObject<UTextRenderComponent>(&World);
    World.AddInstanceComponent(Sign);
    Sign->SetupAttachment(World.GetRootComponent());
    Sign->SetMobility(EComponentMobility::Static);
    Sign->SetHorizontalAlignment(EHTA_Center);
    Sign->SetVerticalAlignment(EVRTA_TextCenter);
    Sign->SetText(FText::FromString(Words));
    Sign->SetTextRenderColor(Ink);
    Sign->SetWorldSize(Size);
    Sign->SetRelativeLocationAndRotation(Position, FRotator(0., Yaw, 0.));
    Sign->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Sign->RegisterComponent();
}

void WarmLight(ARiverfrontWorld& World, FVector Position, float Lumens, float Radius, float Kelvin)
{
    auto* Light = NewObject<UPointLightComponent>(&World);
    World.AddInstanceComponent(Light);
    Light->SetupAttachment(World.GetRootComponent());
    Light->SetMobility(EComponentMobility::Movable);
    Light->SetIntensityUnits(ELightUnits::Lumens);
    Light->SetIntensity(Lumens);
    Light->SetAttenuationRadius(Radius);
    Light->SetUseTemperature(true);
    Light->SetTemperature(Kelvin);
    Light->SetSourceRadius(18.f);
    Light->SetCastShadows(false);
    Light->MaxDrawDistance = 2800.f;
    Light->MaxDistanceFadeRange = 500.f;
    Light->SetRelativeLocation(Position);
    Light->RegisterComponent();
}

struct FBungalowCloth
{
    TArray<FVector> Vertices, Normals;
    TArray<FVector2D> UV;
    TArray<int32> Triangles;

    void Add(int32 Across, int32 Rows, TFunctionRef<FVector(double, double)> Position)
    {
        const int32 Base = Vertices.Num();
        for (int32 J = 0; J <= Rows; ++J)
        {
            for (int32 I = 0; I <= Across; ++I)
            {
                const double U = double(I) / Across, V = double(J) / Rows;
                const FVector Tangent = Position(U + .001, V) - Position(U - .001, V);
                const FVector Bitangent = Position(U, V + .001) - Position(U, V - .001);
                Vertices.Add(Position(U, V));
                Normals.Add(FVector::CrossProduct(Tangent, Bitangent).GetSafeNormal());
                UV.Emplace(U, V);
                if (J && I)
                {
                    const int32 D = Base + J * (Across + 1) + I, C = D - 1, B = D - Across - 1, A = B - 1;
                    Triangles.Append({A, C, B, B, C, D});
                }
            }
        }
    }
};

void BuildBungalowTextiles(ARiverfrontWorld& World)
{
    enum { Indigo, Ivory, Terracotta, Sage, Marigold, Count };
    FBungalowCloth Panels[Count];

    // Living room woven dhurrie rug.
    auto LivingRug = [](double U, double V)
    {
        return At(-415. + (U - .5) * 320., 800. + (V - .5) * 230., PlinthZ + 1.4 + .12 * FMath::Sin(U * 14. + V * 9.));
    };
    Panels[Sage].Add(12, 12, LivingRug);
    for (double V0 : {.06, .10, .89, .93})
        Panels[Indigo].Add(10, 1, [&](double U, double V) { return LivingRug(U, V0 + V * .018) + FVector(0, 0, .12); });
    for (int32 I = 0; I < 6; ++I)
        for (int32 J = 0; J < 3; ++J)
            Panels[Ivory].Add(2, 2, [&](double U, double V)
            {
                const double CX = .12 + I * .15, CY = .28 + J * .22;
                return LivingRug(CX + (U - .5) * .08 * (1. - FMath::Abs(V * 2. - 1.)), CY + (V - .5) * .11) + FVector(0, 0, .16);
            });

    // Master bedroom bedside rug.
    auto BedRug = [](double U, double V)
    {
        return At(-460. + (U - .5) * 230., 1270. + (V - .5) * 240., PlinthZ + 1.4 + .1 * FMath::Sin(U * 11.));
    };
    Panels[Ivory].Add(10, 10, BedRug);
    for (double U0 : {.07, .12, .88, .93})
        Panels[Terracotta].Add(1, 10, [&](double U, double V) { return BedRug(U0 + U * .018, V) + FVector(0, 0, .12); });

    // King bed quilted blanket (headboard at west wall X=-720, foot toward +X=-495).
    auto Quilt = [](double U, double V)
    {
        const double Across = 2. * V - 1.;
        const double Roll = FMath::Clamp((FMath::Abs(Across) - .84) / .16, 0., 1.);
        const double Foot = FMath::Clamp((.10 - U) / .10, 0., 1.);
        const double Z = PlinthZ + 58. - 24. * Roll * Roll - 16. * Foot * Foot
            + 1.1 * FMath::Sin(14. * U + 4. * V) + .6 * FMath::Cos(20. * V);
        return At(-660. + 170. * U, 1270. + 98. * Across, Z);
    };
    Panels[Indigo].Add(24, 24, Quilt);
    for (double U0 : {.13, .17, .91, .95})
        Panels[Ivory].Add(1, 24, [&](double U, double V) { return Quilt(U0 + U * .01, V) + FVector(0, 0, .2); });
    for (int32 J = 0; J < 5; ++J)
        for (int32 I = 0; I < 6; ++I)
            Panels[Marigold].Add(2, 2, [&](double U, double V)
            {
                const double CX = .24 + I * .12, CY = .16 + J * .165;
                const double Diamond = 1. - FMath::Abs(2. * V - 1.);
                return Quilt(CX + (U - .5) * .055 * Diamond, CY + (V - .5) * .065) + FVector(0, 0, .25);
            });

    // Living room front window curtains & bedroom backyard window curtains.
    for (const double Side : {-1., 1.})
    {
        Panels[Ivory].Add(18, 16, [Side](double U, double V)
        {
            const double Width = 42. + 10. * FMath::Square(2. * V - 1.);
            return At(-440. + Side * 170. + (.5 - U) * Width, 578. + 7. * FMath::Sin(U * PI * 6.),
                PlinthZ + 44. + 220. * V);
        });
        Panels[Terracotta].Add(18, 16, [Side](double U, double V)
        {
            const double Width = 44. + 10. * FMath::Square(2. * V - 1.);
            return At(-420. + Side * 185. + (.5 - U) * Width, 1442. - 7. * FMath::Sin(U * PI * 6.),
                PlinthZ + 44. + 220. * V);
        });
    }

    auto* Fabric = NewObject<UProceduralMeshComponent>(&World);
    World.AddInstanceComponent(Fabric);
    Fabric->SetupAttachment(World.GetRootComponent());
    Fabric->SetMobility(EComponentMobility::Static);
    Fabric->SetCanEverAffectNavigation(false);
    Fabric->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    auto* Cloth = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Sabarmati/Riverfront/People/Wardrobe/M_ResidentCotton.M_ResidentCotton"));
    const FColor Dyes[] = {
        FColor(34, 58, 78),
        FColor(186, 170, 138),
        FColor(129, 61, 46),
        FColor(74, 93, 79),
        FColor(162, 114, 49)
    };
    for (int32 I = 0; I < Count; ++I)
    {
        auto& S = Panels[I];
        Fabric->CreateMeshSection_LinearColor(I, S.Vertices, S.Triangles, S.Normals, S.UV, {}, {}, false);
        if (Cloth)
        {
            auto* M = UMaterialInstanceDynamic::Create(Cloth, Fabric);
            M->SetVectorParameterValue(TEXT("BaseColorFactor"), FLinearColor(Dyes[I]));
            M->SetScalarParameterValue(TEXT("RoughnessFactor"), .88f);
            Fabric->SetMaterial(I, M);
        }
    }
    Fabric->RegisterComponent();
}
} // namespace

FVector FRiverfrontBungalowWorld::Point(double X, double Y, double Height)
{
    return At(X, Y, PlinthZ + Height);
}

bool FRiverfrontBungalowWorld::Contains(const FVector& WorldLocation)
{
    const double X = WorldLocation.X - OriginX;
    const double Y = WorldLocation.Y - OriginY;
    return X >= -920. && X <= 920. && Y >= -40. && Y <= 2140.;
}

FVector FRiverfrontBungalowWorld::FrontGatePoint() { return At(-10., 60., 95.); }
FVector FRiverfrontBungalowWorld::VerandaPoint() { return At(-460., 392., PlinthZ + 95.); }
FVector FRiverfrontBungalowWorld::VerandaSwingSeat(int32 Index)
{
    return At(Index == 0 ? -495. : -425., 455., PlinthZ + 52.);
}
FVector FRiverfrontBungalowWorld::LivingSofaPoint() { return At(-540., 800., PlinthZ + 95.); }
FVector FRiverfrontBungalowWorld::LivingSofaSeat(int32 Index)
{
    return At(-630., Index == 0 ? 752. : 848., PlinthZ + 49.);
}
FVector FRiverfrontBungalowWorld::DiningPoint() { return At(120., 770., PlinthZ + 95.); }
FVector FRiverfrontBungalowWorld::DiningSeat(int32 Index)
{
    return At(Index == 0 ? 175. : 345., 770., PlinthZ + 47.5);
}
FVector FRiverfrontBungalowWorld::WardrobePoint() { return At(35., 1340., PlinthZ + 95.); }
FVector FRiverfrontBungalowWorld::MirrorCentre() { return At(-16., 1340., PlinthZ + 115.); }
FVector FRiverfrontBungalowWorld::Bedside() { return At(-445., 1165., PlinthZ + 95.); }
FVector FRiverfrontBungalowWorld::BedFootSeat(bool bLeft)
{
    return At(-495., bLeft ? 1230. : 1310., PlinthZ + 58.);
}
FVector FRiverfrontBungalowWorld::BedPillow() { return At(-695., 1270., PlinthZ + 72.); }
FVector FRiverfrontBungalowWorld::ShowerPoint() { return At(470., 1350., PlinthZ + 95.); }
FVector FRiverfrontBungalowWorld::ShowerSprayOrigin() { return At(645., 1375., PlinthZ + 206.); }
FVector FRiverfrontBungalowWorld::BackyardPatioPoint() { return At(180., 1620., 99.); }
FVector FRiverfrontBungalowWorld::PergolaBenchSeat(int32 Index)
{
    return At(Index == 0 ? 205. : 275., 1675., 50.);
}
FVector FRiverfrontBungalowWorld::FirepitPoint() { return At(-560., 1720., 99.); }
FVector FRiverfrontBungalowWorld::FirepitSeat(int32 Index)
{
    return At(Index == 0 ? -598. : -522., 1755., 49.);
}
FVector FRiverfrontBungalowWorld::PartnerHomePoint() { return At(-275., 1165., PlinthZ + 95.); }

TArray<FVector> FRiverfrontBungalowWorld::PartnerWanderPoints()
{
    return {
        At(-240., 800., PlinthZ + 95.),   // Living room lounge
        At(110., 770., PlinthZ + 95.),    // Kitchen / dining archway
        At(-445., 1150., PlinthZ + 95.),  // Master bedroom
        At(95., 1280., PlinthZ + 95.),    // Dressing & study hallway
        At(110., 1620., 99.),             // Backyard pergola patio
        At(-450., 1740., 99.),            // Backyard firepit lawn
        At(-350., 430., PlinthZ + 95.)    // Front veranda
    };
}

void FRiverfrontBungalowWorld::Build(ARiverfrontWorld& World)
{
    using ETint = ARiverfrontWorld::ETint;
    using EShape = ARiverfrontWorld::EShape;

    const auto Part = [&](ETint Tint, double X, double Y, double Z, double W, double D, double H,
        bool bSolid = false, FRotator Rot = FRotator::ZeroRotator)
    {
        World.Box(Tint, At(X, Y, Z), FVector(W, D, H), bSolid, Rot);
    };
    const auto Shape = [&](EShape Mesh, ETint Tint, double X, double Y, double Z, double W, double D, double H,
        bool bSolid = false, FRotator Rot = FRotator::ZeroRotator)
    {
        World.Shape(Mesh, Tint, At(X, Y, Z), FVector(W, D, H), bSolid, Rot);
    };
    const auto Member = [&](ETint Tint, FVector A, FVector B, double Width)
    {
        World.Beam(Tint, At(A.X, A.Y, A.Z), At(B.X, B.Y, B.Z), Width);
    };
    const auto Mirror = [&](double X, double Y, double Z, double W, double H, double Yaw)
    {
        const FRotator Rot(0., Yaw, 0.);
        Part(ETint::Timber, X, Y, Z, 5., W + 8., H + 8., false, Rot);
        auto* Glass = NewObject<UStaticMeshComponent>(&World);
        World.AddInstanceComponent(Glass);
        Glass->SetupAttachment(World.GetRootComponent());
        Glass->SetMobility(EComponentMobility::Static);
        Glass->SetStaticMesh(World.BoxMesh);
        if (auto* M = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Sabarmati/Riverfront/Vehicles/SM_SabarmatiHatch/Materials/mirror_glass.mirror_glass")))
            Glass->SetMaterial(0, M);
        Glass->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Glass->SetCanEverAffectNavigation(false);
        const FVector Out = Rot.Vector();
        Glass->SetRelativeLocationAndRotation(At(X + Out.X * 3.2, Y + Out.Y * 3.2, Z), Rot);
        Glass->SetRelativeScale3D(FVector(1.3, W, H) / 100.);
        Glass->RegisterComponent();
    };
    const auto FrameWallWindow = [&](double X, double Y, double Width, double SillH, double GlassH, double Yaw)
    {
        const FRotator Rot(0., Yaw, 0.);
        const FVector Along = FRotator(0., Yaw + 90., 0.).Vector();
        const double TopZ = PlinthZ + SillH + GlassH;
        Part(ETint::ClearGlass, X, Y, PlinthZ + SillH + GlassH * .5, 4., Width - 8., GlassH, true, Rot);
        Part(ETint::Timber, X, Y, PlinthZ + SillH, 16., Width + 4., 7., true, Rot);
        Part(ETint::Timber, X, Y, TopZ, 16., Width + 4., 7., true, Rot);
        for (const double F : {-.49, 0., .49})
        {
            const FVector P = FVector(X, Y, PlinthZ + SillH + GlassH * .5) + Along * (F * Width);
            Part(ETint::Timber, P.X, P.Y, P.Z, 15., 7., GlassH + 8., true, Rot);
        }
    };

    // -------------------------------------------------------------------------
    // 1. Compound ground, front garden, perimeter walls, and side backyard path
    // -------------------------------------------------------------------------
    Part(ETint::Earth, 0., 165., -4., 1760., 340., 12., true);
    Part(ETint::FoliageDark, -490., 165., 1.8, 720., 280., 2., false);
    Part(ETint::FoliageDark, 480., 165., 1.8, 720., 280., 2., false);
    Part(ETint::Paving, -10., 145., 2., 240., 290., 6., true);
    // Front veranda steps (15 cm + 15 cm rises, easily climbed by CharacterMovement).
    Part(ETint::PaleStone, -10., 285., 9., 260., 34., 18., true);
    Part(ETint::PaleStone, -10., 315., 16., 250., 34., 32., true);

    // Front compound wall with open double gate facing the riverfront pavement.
    for (const FVector2D Span : {FVector2D(-880., -130.), FVector2D(110., 880.)})
    {
        const double CX = (Span.X + Span.Y) * .5, W = Span.Y - Span.X;
        Part(ETint::Plaster, CX, 10., 64., W, 22., 128., true);
        Part(ETint::Terracotta, CX, 10., 130., W + 6., 28., 8., false);
        Part(ETint::Retaining, CX, 10., 10., W + 4., 26., 20., true);
    }
    // Gate piers and illuminated nameplate.
    for (const double PierX : {-875., -135., 115., 875.})
    {
        Part(ETint::FacadeStone, PierX, 10., 84., 38., 38., 168., true);
        Part(ETint::PaleStone, PierX, 10., 172., 46., 46., 10., false);
        Part(ETint::Brass, PierX, 10., 188., 16., 16., 20., false);
        Part(ETint::Paint, PierX, 10., 189., 11., 11., 14., false);
    }
    WarmLight(World, At(-135., 10., 196.), 28.f, 340.f, 3000.f);
    WarmLight(World, At(115., 10., 196.), 28.f, 340.f, 3000.f);
    // Open wrought-iron gate leaves folded back onto the front wall.
    for (const double Side : {-1., 1.})
    {
        const double HingeX = Side < 0 ? -135. : 115.;
        const double LeafX = HingeX + Side * 54.;
        Part(ETint::Rail, LeafX, 26., 70., 6., 105., 112., true, FRotator(0., Side * 12., 0.));
    }
    // Nameplate on west gate pier.
    Part(ETint::Timber, -245., -4., 116., 148., 4., 32., false);
    Part(ETint::Brass, -245., -6., 116., 136., 2., 24., false);
    BungalowLettering(World, TEXT("AANGAN BUNGALOW"), At(-245., -8., 116.), -90., 9.5f, FColor(35, 25, 18));

    // Side garden path along the west edge (X=-875..-775) leading straight to the backyard.
    Part(ETint::FoliageDark, -820., 900., 1.5, 130., 1140., 2., false);
    for (int32 Step = 0; Step < 14; ++Step)
    {
        Part(ETint::PaleStone, -820. + ((Step % 2) ? 6. : -6.), 360. + Step * 78., 3.2, 54., 42., 4., true);
    }
    // Open side garden gate near front veranda edge.
    Part(ETint::Timber, -860., 340., 68., 10., 76., 116., true, FRotator(0., -75., 0.));

    // Compound side and rear walls enclosing the private backyard (205 cm high).
    for (const double WallX : {-880., 880.})
    {
        Part(ETint::Plaster, WallX, 1055., 102., 24., 2110., 205., true);
        Part(ETint::Terracotta, WallX, 1055., 208., 32., 2116., 10., false);
    }
    Part(ETint::Plaster, 0., 2100., 102., 1784., 24., 205., true);
    Part(ETint::Terracotta, 0., 2100., 208., 1790., 32., 10., false);

    // -------------------------------------------------------------------------
    // 2. Plinth, veranda, floor slab, ceiling, and pitched terracotta roof
    // -------------------------------------------------------------------------
    Part(ETint::Retaining, 0., 895., PlinthZ * .5 - 1., 1540., 1130., PlinthZ, true);
    Part(ETint::Stone, 0., 1010., PlinthZ + .5, 1520., 900., 1.5, false);
    // Veranda stone paving.
    Part(ETint::PaleStone, 0., 445., PlinthZ + .6, 1520., 230., 1.6, false);
    // Subtle stone floor grid lines inside the bungalow.
    for (double X = -660.; X <= 660.; X += 120.)
        Part(ETint::WoodDark, X, 1010., PlinthZ + 1.1, .5, 880., .15, false);
    for (double Y = 620.; Y <= 1420.; Y += 120.)
        Part(ETint::WoodDark, 0., Y, PlinthZ + 1.1, 1500., .5, .15, false);

    // Ceiling & pitched roof structure.
    Part(ETint::Plaster, 0., 895., CeilingZ + 12., 1620., 1200., 24., true);
    Part(ETint::Terracotta, 0., 895., CeilingZ + 44., 1670., 1240., 40., false);
    Part(ETint::Terracotta, 0., 895., CeilingZ + 96., 1280., 880., 68., false);
    Part(ETint::FacadeStone, 0., 895., CeilingZ + 136., 860., 520., 22., false);
    // Front veranda fascia & overhanging rafters.
    for (const double ColX : {-720., -240., 240., 720.})
    {
        Part(ETint::Timber, ColX, 348., PlinthZ + 164., 22., 22., 328., true);
        Part(ETint::FacadeStone, ColX, 348., PlinthZ + 14., 32., 32., 28., true);
    }
    for (double X = -720.; X <= 720.; X += 90.)
        Part(ETint::WoodDark, X, 445., CeilingZ - 4., 8., 230., 10., false);
    WarmLight(World, At(0., 440., CeilingZ - 14.), 48.f, 520.f, 3200.f);

    // Front veranda jhoola (porch swing) on west side.
    Part(ETint::Timber, -460., 455., PlinthZ + 50., 158., 54., 6., true);
    Part(ETint::Canvas, -460., 455., PlinthZ + 54., 148., 46., 4., false);
    Part(ETint::Timber, -460., 480., PlinthZ + 76., 158., 6., 48., true);
    for (const double Side : {-1., 1.})
    {
        Part(ETint::Timber, -460. + Side * 76., 455., PlinthZ + 66., 6., 54., 24., true);
        Member(ETint::Brass, {-460. + Side * 73., 433., PlinthZ + 53.}, {-460. + Side * 73., 433., CeilingZ - 4.}, 1.4);
        Member(ETint::Brass, {-460. + Side * 73., 478., PlinthZ + 78.}, {-460. + Side * 73., 478., CeilingZ - 4.}, 1.4);
    }
    // East veranda tea table + pair of chairs.
    Shape(EShape::Cylinder, ETint::Timber, 460., 450., PlinthZ + 44., 54., 54., 4., true);
    Shape(EShape::Cylinder, ETint::Rail, 460., 450., PlinthZ + 22., 12., 12., 44., false);
    Shape(EShape::Cylinder, ETint::Ceramic, 460., 450., PlinthZ + 50., 14., 14., 10., false);
    for (const double Side : {-1., 1.})
    {
        const double CX = 460. + Side * 68.;
        Part(ETint::Timber, CX, 455., PlinthZ + 43., 46., 46., 5., true);
        Part(ETint::Timber, CX + Side * 20., 455., PlinthZ + 66., 6., 46., 46., true);
        for (const double LegY : {-18., 18.})
        {
            Part(ETint::Timber, CX - Side * 18., 455. + LegY, PlinthZ + 21., 4., 4., 42., false);
            Part(ETint::Timber, CX + Side * 18., 455. + LegY, PlinthZ + 21., 4., 4., 42., false);
        }
    }

    // -------------------------------------------------------------------------
    // 3. Bungalow exterior & interior walls with wide walkable doorways
    // -------------------------------------------------------------------------
    const double WallH = CeilingZ - PlinthZ;
    const double WallMidZ = PlinthZ + WallH * .5;
    const auto Wall = [&](double X, double Y, double W, double D, bool bTintTerracotta = false)
    {
        Part(bTintTerracotta ? ETint::Terracotta : ETint::Plaster, X, Y, WallMidZ, W, D, WallH, true);
    };

    // South wall (Y=560): front door X=[-100, +80], living window [-640,-240], dining window [+220,+620].
    Wall(-705., 560., 130., 20.);
    Part(ETint::Plaster, -440., 560., PlinthZ + 34., 400., 20., 68., true);
    Part(ETint::Plaster, -440., 560., PlinthZ + 289., 400., 20., 78., true);
    FrameWallWindow(-440., 560., 400., 68., 182., 90.);
    Wall(-170., 560., 140., 20.);
    // Door header & open double teak doors.
    Part(ETint::Plaster, -10., 560., PlinthZ + 284., 184., 20., 88., true);
    Part(ETint::Timber, -10., 560., PlinthZ + 242., 190., 24., 8., true);
    for (const double Side : {-1., 1.})
    {
        Part(ETint::Timber, -10. + Side * 92., 560., PlinthZ + 119., 8., 24., 238., true);
        // Open door leaves folded inside foyer.
        Part(ETint::Timber, -10. + Side * 89., 606., PlinthZ + 119., 6., 84., 234., true);
        Part(ETint::Brass, -10. + Side * 84., 638., PlinthZ + 104., 4., 12., 4., false);
    }
    Wall(150., 560., 140., 20.);
    Part(ETint::Plaster, 420., 560., PlinthZ + 34., 400., 20., 68., true);
    Part(ETint::Plaster, 420., 560., PlinthZ + 289., 400., 20., 78., true);
    FrameWallWindow(420., 560., 400., 68., 182., 90.);
    Wall(695., 560., 130., 20.);

    // West wall (X=-760): living side window Y=[680,920], bedroom side window Y=[1160,1360].
    Wall(-760., 615., 20., 130.);
    Part(ETint::Plaster, -760., 800., PlinthZ + 34., 20., 240., 68., true);
    Part(ETint::Plaster, -760., 800., PlinthZ + 289., 20., 240., 78., true);
    FrameWallWindow(-760., 800., 240., 68., 182., 0.);
    Wall(-760., 1040., 20., 240.);
    Part(ETint::Plaster, -760., 1260., PlinthZ + 34., 20., 200., 68., true);
    Part(ETint::Plaster, -760., 1260., PlinthZ + 289., 20., 200., 78., true);
    FrameWallWindow(-760., 1260., 200., 68., 182., 0.);
    Wall(-760., 1415., 20., 110.);

    // East wall (X=+760): kitchen window Y=[700,940], bathroom high window Y=[1200,1380].
    Wall(760., 625., 20., 150.);
    Part(ETint::Plaster, 760., 820., PlinthZ + 44., 20., 240., 88., true);
    Part(ETint::Plaster, 760., 820., PlinthZ + 292., 20., 240., 72., true);
    FrameWallWindow(760., 820., 240., 88., 168., 0.);
    Wall(760., 1070., 20., 260.);
    Part(ETint::Plaster, 760., 1290., PlinthZ + 68., 20., 180., 136., true);
    Part(ETint::Plaster, 760., 1290., PlinthZ + 292., 20., 180., 72., true);
    FrameWallWindow(760., 1290., 180., 136., 120., 0.);
    Wall(760., 1425., 20., 90.);

    // North rear wall (Y=1460): bedroom picture window X=[-640,-200], backyard French doors X=[+10,+190].
    Wall(-705., 1460., 130., 20.);
    Part(ETint::Plaster, -420., 1460., PlinthZ + 28., 440., 20., 56., true);
    Part(ETint::Plaster, -420., 1460., PlinthZ + 292., 440., 20., 72., true);
    FrameWallWindow(-420., 1460., 440., 56., 200., 90.);
    Wall(-95., 1460., 210., 20.);
    // Backyard French doorway X=[+10,+190].
    Part(ETint::Plaster, 100., 1460., PlinthZ + 284., 184., 20., 88., true);
    Part(ETint::Timber, 100., 1460., PlinthZ + 242., 190., 24., 8., true);
    for (const double Side : {-1., 1.})
    {
        Part(ETint::Timber, 100. + Side * 92., 1460., PlinthZ + 119., 8., 24., 238., true);
        // Glass-panel French door leaves opened onto the patio.
        Part(ETint::ClearGlass, 100. + Side * 88., 1504., PlinthZ + 119., 4., 76., 224., true);
        Part(ETint::Timber, 100. + Side * 88., 1504., PlinthZ + 14., 6., 82., 28., true);
        Part(ETint::Timber, 100. + Side * 88., 1504., PlinthZ + 232., 6., 82., 12., true);
    }
    Wall(475., 1460., 570., 20.);

    // Interior partitions:
    // A) Open-plan arch nibs between Living & Dining (X=-60).
    Wall(-60., 605., 14., 70.);
    Wall(-60., 1000., 14., 80.);
    Part(ETint::Plaster, -60., 800., PlinthZ + 286., 14., 320., 84., true);
    // B) Cross-wall at Y=1040: Bedroom doorway X=[-260,-120], Hallway opening X=[+20,+180].
    Wall(-505., 1040., 490., 14.);
    Part(ETint::Plaster, -190., 1040., PlinthZ + 284., 144., 14., 88., true);
    Part(ETint::Timber, -190., 1040., PlinthZ + 242., 150., 18., 7., true);
    for (const double X : {-262., -118.}) Part(ETint::Timber, X, 1040., PlinthZ + 119., 7., 18., 238., true);
    Wall(-50., 1040., 140., 14.);
    Part(ETint::Plaster, 100., 1040., PlinthZ + 284., 164., 14., 88., true);
    Part(ETint::Timber, 100., 1040., PlinthZ + 242., 170., 18., 7., true);
    Wall(465., 1040., 570., 14.);
    // C) Bedroom / Dressing Hallway partition at X=-60, doorway Y=[1140,1260].
    Wall(-60., 1090., 14., 100.);
    Part(ETint::Plaster, -60., 1200., PlinthZ + 284., 14., 124., 88., true);
    Part(ETint::Timber, -60., 1200., PlinthZ + 242., 18., 130., 7., true);
    for (const double Y : {1138., 1262.}) Part(ETint::Timber, -60., Y, PlinthZ + 119., 18., 7., 238., true);
    Wall(-60., 1355., 14., 190.);
    // D) Dressing Hallway / En-suite Bathroom partition at X=+250, doorway Y=[1110,1225].
    Wall(250., 1075., 14., 70.);
    Part(ETint::Plaster, 250., 1168., PlinthZ + 284., 14., 119., 88., true);
    Part(ETint::Timber, 250., 1168., PlinthZ + 242., 18., 124., 7., true);
    for (const double Y : {1108., 1228.}) Part(ETint::Timber, 250., Y, PlinthZ + 119., 18., 7., 238., true);
    Wall(250., 1340., 14., 220.);

    // -------------------------------------------------------------------------
    // 4. Living Room furnishings (X in [-750,-70], Y in [570,1030])
    // -------------------------------------------------------------------------
    // Main 3-seat upholstered sofa facing +X toward the TV console.
    Part(ETint::Timber, -645., 800., PlinthZ + 16., 76., 210., 22., true);
    Part(ETint::Canvas, -674., 800., PlinthZ + 54., 26., 212., 70., true);
    for (const double Y : {735., 800., 865.})
        Part(ETint::Clay, -636., Y, PlinthZ + 38., 66., 62., 20., true);
    for (const double Y : {700., 900.})
        Part(ETint::Timber, -640., Y, PlinthZ + 52., 78., 14., 46., true);
    // Coffee table + ceramic tray & cups.
    Part(ETint::Timber, -475., 800., PlinthZ + 40., 66., 124., 6., true);
    for (const double LX : {-502., -448.})
        for (const double LY : {746., 854.})
            Part(ETint::Rail, LX, LY, PlinthZ + 20., 5., 5., 40., false);
    Part(ETint::WoodDark, -475., 800., PlinthZ + 44., 36., 44., 2., false);
    Shape(EShape::Cylinder, ETint::Ceramic, -475., 790., PlinthZ + 50., 9., 9., 10., false);
    Shape(EShape::Cylinder, ETint::Ceramic, -470., 812., PlinthZ + 49., 7., 7., 8., false);
    // TV credenza & screen against X=-120 partition nibs / media stand.
    Part(ETint::Timber, -145., 800., PlinthZ + 26., 44., 164., 52., true);
    Part(ETint::Rail, -148., 800., PlinthZ + 96., 8., 142., 82., true);
    auto* Screen = NewObject<UStaticMeshComponent>(&World);
    World.AddInstanceComponent(Screen);
    Screen->SetupAttachment(World.GetRootComponent());
    Screen->SetStaticMesh(World.BoxMesh);
    if (auto* Base = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/EngineMaterials/Widget3DPassThrough_Opaque.Widget3DPassThrough_Opaque")))
    {
        auto* OffMat = UMaterialInstanceDynamic::Create(Base, Screen);
        OffMat->SetVectorParameterValue(TEXT("TintColorAndOpacity"), FLinearColor(.014f, .017f, .022f, 1.f));
        Screen->SetMaterial(0, OffMat);
    }
    Screen->SetRelativeLocation(At(-153., 800., PlinthZ + 96.));
    Screen->SetRelativeScale3D(FVector(.012, 1.36, .76));
    Screen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Screen->SetCanEverAffectNavigation(false);
    Screen->SetCastShadow(false);
    Screen->RegisterComponent();
    World.BungalowTelevision = Screen;

    // Bookshelf & framed artwork on north living wall.
    Part(ETint::Timber, -440., 1006., PlinthZ + 96., 166., 44., 192., true);
    for (int32 Shelf = 0; Shelf < 4; ++Shelf)
    {
        const double SZ = PlinthZ + 32. + Shelf * 44.;
        Part(ETint::WoodDark, -440., 1004., SZ, 156., 40., 4., false);
        for (int32 B = 0; B < 8; ++B)
        {
            const ETint Cover[] = {ETint::Terracotta, ETint::Ad, ETint::Canvas, ETint::Sail};
            Part(Cover[(B + Shelf) % 4], -504. + B * 16., 1002., SZ + 14., 8., 22., 24., false);
        }
    }
    // Framed art on west wall above sofa.
    Part(ETint::Timber, -746., 800., PlinthZ + 178., 5., 146., 96., false);
    Part(ETint::Sandstone, -743., 800., PlinthZ + 178., 2., 130., 80., false);
    Part(ETint::Ad, -742., 800., PlinthZ + 165., 1., 130., 28., false);
    // Floor lamp & ceiling fan.
    Shape(EShape::Cylinder, ETint::Brass, -695., 625., PlinthZ + 76., 4., 4., 152., false);
    Shape(EShape::Cylinder, ETint::Canvas, -695., 625., PlinthZ + 158., 30., 30., 24., false);
    Shape(EShape::Cylinder, ETint::Brass, -420., 800., CeilingZ - 18., 4., 4., 36., false);
    Shape(EShape::Sphere, ETint::Timber, -420., 800., CeilingZ - 38., 24., 24., 14., false);
    for (const double Angle : {15., 135., 255.})
    {
        const FRotator Rot(0., Angle, 0.);
        const FVector Blade = FVector(-420., 800., CeilingZ - 36.) + Rot.Vector() * 44.;
        Part(ETint::Timber, Blade.X, Blade.Y, Blade.Z, 72., 14., 2., false, Rot);
    }
    WarmLight(World, At(-420., 800., CeilingZ - 70.), 65.f, 520.f, 3400.f);

    // -------------------------------------------------------------------------
    // 5. Open Kitchen & Dining (X in [-50,+750], Y in [570,1030])
    // -------------------------------------------------------------------------
    // 4-seat teak dining table at X=260, Y=770.
    Part(ETint::Timber, 260., 770., PlinthZ + 75., 126., 156., 6., true);
    for (const double LX : {208., 312.})
        for (const double LY : {704., 836.})
            Part(ETint::Timber, LX, LY, PlinthZ + 36., 6., 6., 72., false);
    for (const double Side : {-1., 1.})
    {
        const double CX = 260. + Side * 86.;
        Part(ETint::Timber, CX, 770., PlinthZ + 45., 44., 46., 5., true);
        Part(ETint::Timber, CX + Side * 19., 770., PlinthZ + 76., 5., 44., 18., true);
        for (const double LY : {-18., 18.})
        {
            Part(ETint::Timber, CX + Side * 19., 770. + LY, PlinthZ + 42., 3., 3., 84., false);
            Part(ETint::Timber, CX - Side * 19., 770. + LY, PlinthZ + 21., 3., 3., 42., false);
        }
        Shape(EShape::Cylinder, ETint::Ceramic, 260. + Side * 34., 770., PlinthZ + 79., 26., 26., 2., false);
        Shape(EShape::Cylinder, ETint::Clay, 260. + Side * 34., 794., PlinthZ + 86., 8., 8., 10., false);
    }
    Shape(EShape::Cylinder, ETint::Brass, 260., 770., CeilingZ - 55., 2., 2., 110., false);
    Shape(EShape::Cylinder, ETint::Brass, 260., 770., CeilingZ - 110., 36., 36., 14., false);
    WarmLight(World, At(260., 770., CeilingZ - 122.), 55.f, 460.f, 3200.f);

    // L-shaped kitchen counter along east wall (X=710, Y=620..1015) and north wall (X=470..740, Y=995).
    Part(ETint::Timber, 708., 815., PlinthZ + 44., 72., 390., 88., true);
    Part(ETint::FacadeStone, 706., 815., PlinthZ + 90., 78., 396., 7., true);
    Part(ETint::Timber, 585., 995., PlinthZ + 44., 250., 72., 88., true);
    Part(ETint::FacadeStone, 585., 993., PlinthZ + 90., 256., 78., 7., true);
    // Sink + brass faucet on east run.
    Part(ETint::Rail, 706., 740., PlinthZ + 94., 52., 56., 2., false);
    Part(ETint::Brass, 734., 740., PlinthZ + 107., 3., 3., 26., false);
    Part(ETint::Brass, 728., 740., PlinthZ + 120., 15., 3., 3., false);
    // Stove + copper vessels on north run.
    Part(ETint::Rail, 580., 992., PlinthZ + 94., 82., 54., 2., false);
    Shape(EShape::Cylinder, ETint::Brass, 560., 990., PlinthZ + 104., 22., 22., 18., false);
    Shape(EShape::Sphere, ETint::Brass, 560., 990., PlinthZ + 115., 19., 19., 6., false);
    Shape(EShape::Cylinder, ETint::Clay, 602., 992., PlinthZ + 101., 24., 24., 10., false);
    // Upper kitchen cabinets + tall refrigerator.
    Part(ETint::Timber, 585., 1006., PlinthZ + 210., 244., 42., 82., false);
    Part(ETint::PaleStone, 412., 992., PlinthZ + 100., 78., 74., 200., true);
    Part(ETint::Rail, 412., 954., PlinthZ + 128., 74., 2., 3., false);

    // -------------------------------------------------------------------------
    // 6. Master Bedroom (X in [-750,-70], Y in [1050,1450])
    // -------------------------------------------------------------------------
    // King bed (headboard along west wall X=-718, foot at X=-495).
    Part(ETint::Timber, -605., 1270., PlinthZ + 29., 220., 184., 18., true);
    for (const double X : {-706., -506.})
        for (const double Y : {1190., 1350.})
            Part(ETint::Timber, X, Y, PlinthZ + 13., 9., 9., 26., false);
    Part(ETint::Paint, -605., 1270., PlinthZ + 46., 212., 178., 18., true);
    Part(ETint::Timber, -722., 1270., PlinthZ + 58., 12., 192., 108., true);
    Part(ETint::Canvas, -714., 1270., PlinthZ + 80., 3., 174., 44., false);
    for (const double PY : {1226., 1314.})
        Shape(EShape::Sphere, ETint::Paint, -682., PY, PlinthZ + 60., 46., 68., 17., false);
    // Nightstands & warm bedside lamps.
    for (const double NY : {1146., 1394.})
    {
        Part(ETint::Timber, -716., NY, PlinthZ + 48., 44., 48., 5., true);
        Part(ETint::Timber, -716., NY, PlinthZ + 23., 38., 42., 46., true);
        Shape(EShape::Cylinder, ETint::Brass, -716., NY, PlinthZ + 53., 18., 18., 3., false);
        Shape(EShape::Cylinder, ETint::Brass, -716., NY, PlinthZ + 66., 3., 3., 24., false);
        Shape(EShape::Cylinder, ETint::Canvas, -716., NY, PlinthZ + 82., 24., 24., 18., false);
    }
    // Lounge armchair in bedroom corner overlooking backyard window.
    Part(ETint::Timber, -210., 1365., PlinthZ + 22., 70., 70., 40., true);
    Part(ETint::Clay, -210., 1365., PlinthZ + 44., 62., 62., 14., true);
    Part(ETint::Canvas, -210., 1396., PlinthZ + 64., 68., 18., 54., true);
    WarmLight(World, At(-460., 1270., CeilingZ - 75.), 48.f, 440.f, 3000.f);

    // -------------------------------------------------------------------------
    // 7. Dressing & Study Hallway (X in [-50,+240], Y in [1050,1450])
    // -------------------------------------------------------------------------
    // Double wardrobe + full-length mirror on west wall (X=-32, Y=1340), facing +X.
    Part(ETint::Timber, -22., 1340., PlinthZ + 109., 60., 180., 218., true);
    for (const double Y : {1282., 1340., 1398.})
    {
        Part(ETint::WoodDark, 9., Y, PlinthZ + 110., 3., 3., 204., false);
        Part(ETint::Brass, 14., Y + 8., PlinthZ + 110., 6., 3., 22., false);
    }
    Mirror(11., 1340., PlinthZ + 115., 88., 180., 0.);
    WarmLight(World, At(40., 1340., PlinthZ + 210.), 26.f, 280.f, 4200.f);
    // Compact writing desk + stool along east wall (X=+214, Y=1350).
    Part(ETint::Timber, 214., 1350., PlinthZ + 74., 46., 116., 5., true);
    for (const double LY : {1298., 1402.})
        Part(ETint::Rail, 214., LY, PlinthZ + 37., 38., 4., 74., false);
    Part(ETint::Timber, 168., 1350., PlinthZ + 44., 38., 38., 5., true);
    Part(ETint::Rail, 168., 1350., PlinthZ + 22., 28., 28., 44., false);
    Shape(EShape::Cylinder, ETint::Brass, 224., 1312., PlinthZ + 92., 4., 4., 32., false);
    Shape(EShape::Sphere, ETint::Canvas, 216., 1312., PlinthZ + 108., 16., 16., 12., false);

    // -------------------------------------------------------------------------
    // 8. En-suite Bathroom (X in [+260,+750], Y in [1050,1450])
    // -------------------------------------------------------------------------
    Part(ETint::PaleStone, 505., 1250., PlinthZ + 1.2, 480., 390., 1.1, false);
    for (int32 I = 0; I < 4; ++I)
    {
        const double H = PlinthZ + 18. + I * 32.;
        Part(ETint::Ceramic, 505., 1447., H, 476., 4., 30., false);
        Part(ETint::Ceramic, 747., 1250., H, 4., 386., 30., false);
    }
    // Framed glass wet-area shower enclosure (X=[+535,+740], Y=[1280,1445]).
    Part(ETint::ClearGlass, 638., 1282., PlinthZ + 102., 200., 3., 196., true);
    for (const double PostX : {538., 738.})
        Part(ETint::Rail, PostX, 1282., PlinthZ + 102., 4., 5., 198., false);
    Part(ETint::Rail, 638., 1282., PlinthZ + 201., 202., 5., 4., false);
    Part(ETint::Rail, 645., 1375., PlinthZ + 2.5, 22., 22., 1., false);
    Part(ETint::Brass, 645., 1443., PlinthZ + 104., 26., 5., 16., false);
    Part(ETint::Rail, 645., 1410., PlinthZ + 214., 3., 68., 3., false);
    Shape(EShape::Cylinder, ETint::Brass, 645., 1375., PlinthZ + 208., 28., 28., 3.5, false);

    // Stone vanity + twin basins + brass taps + mirror.
    Part(ETint::Timber, 695., 1145., PlinthZ + 52., 54., 136., 52., true);
    Part(ETint::Sandstone, 694., 1145., PlinthZ + 80., 60., 144., 5., true);
    for (const double BasinY : {1112., 1178.})
    {
        Shape(EShape::Cylinder, ETint::Ceramic, 690., BasinY, PlinthZ + 86., 36., 38., 9., false);
        Shape(EShape::Cylinder, ETint::PaleStone, 690., BasinY, PlinthZ + 90.6, 30., 32., 1., false);
        Part(ETint::Brass, 712., BasinY, PlinthZ + 98., 3., 3., 15., false);
        Part(ETint::Brass, 706., BasinY, PlinthZ + 106., 13., 3., 2., false);
    }
    Mirror(744., 1145., PlinthZ + 146., 124., 72., 180.);
    WarmLight(World, At(520., 1260., CeilingZ - 70.), 42.f, 360.f, 4000.f);

    // Animated shower spray & audio for the bungalow bathroom.
    World.BungalowShowerSpray = NewObject<UInstancedStaticMeshComponent>(&World);
    if (auto* Spray = World.BungalowShowerSpray.Get())
    {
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
        Drops.Init(FTransform(ShowerSprayOrigin()), BungalowSprayCount);
        Spray->AddInstances(Drops, false);
    }
    if (auto* Sound = LoadObject<USoundWave>(nullptr, TEXT("/Game/Sabarmati/Riverfront/Audio/S_Rain.S_Rain")))
    {
        World.BungalowShowerWater = NewObject<UAudioComponent>(&World);
        auto* Water = World.BungalowShowerWater.Get();
        World.AddInstanceComponent(Water);
        Water->SetupAttachment(World.GetRootComponent());
        Water->SetRelativeLocation(ShowerSprayOrigin() - FVector(0., 0., 60.));
        Water->SetSound(Sound);
        Water->bAutoActivate = false;
        FSoundAttenuationSettings Distance;
        Distance.AttenuationShapeExtents = FVector(65.);
        Distance.FalloffDistance = 230.;
        Water->AdjustAttenuation(Distance);
        Water->RegisterComponent();
    }

    // -------------------------------------------------------------------------
    // 9. Private Backyard: Pergola Patio, Lawn, Firepit Circle, Tree, Pool
    // -------------------------------------------------------------------------
    // Backyard lush grass lawn.
    Part(ETint::FoliageDark, 0., 1780., 1.2, 1740., 630., 2.5, true);

    // Step down from rear French doors (Z=32 -> 18 -> 4).
    Part(ETint::PaleStone, 100., 1488., 9., 220., 38., 18., true);
    // Stone pergola patio deck.
    Part(ETint::PaleStone, 80., 1625., 2., 660., 280., 6., true);
    for (const double PX : {-230., 390.})
        for (const double PY : {1500., 1750.})
            Part(ETint::Timber, PX, PY, 142., 18., 18., 278., true);
    for (const double PY : {1500., 1750.})
        Part(ETint::Timber, 80., PY, 276., 650., 16., 16., false);
    for (double X = -230.; X <= 390.; X += 62.)
        Part(ETint::WoodDark, X, 1625., 288., 8., 286., 10., false);
    WarmLight(World, At(80., 1625., 262.), 52.f, 520.f, 2900.f);

    // Pergola garden bench & stone tea table.
    Part(ETint::Timber, 240., 1678., 46., 154., 52., 6., true);
    Part(ETint::Canvas, 240., 1678., 50., 144., 46., 4., false);
    Part(ETint::Timber, 240., 1701., 72., 154., 6., 46., true);
    for (const double LX : {172., 308.})
        for (const double LY : {1658., 1698.})
            Part(ETint::Rail, LX, LY, 23., 5., 5., 46., false);
    Part(ETint::FacadeStone, 240., 1595., 38., 96., 48., 6., true);
    for (const double LX : {200., 280.})
        Part(ETint::Rail, LX, 1595., 19., 6., 40., 38., false);
    Shape(EShape::Cylinder, ETint::Clay, 232., 1595., 45., 13., 13., 10., false);

    // Stepping stones from patio to firepit & reflecting pool.
    for (int32 I = 1; I <= 6; ++I)
        Part(ETint::PaleStone, -230. - I * 52., 1690. + I * 16., 2.8, 44., 38., 3.5, true);
    for (int32 I = 1; I <= 4; ++I)
        Part(ETint::PaleStone, 410. + I * 48., 1680. + I * 26., 2.8, 42., 38., 3.5, true);

    // Sunken stone firepit circle at (-560, 1860) with glowing embers and two garden benches.
    Part(ETint::Paving, -560., 1850., 2.6, 330., 310., 4., true);
    for (int32 S = 0; S < 12; ++S)
    {
        const double A = (2. * PI * S) / 12.;
        Part(ETint::Retaining, -560. + FMath::Cos(A) * 54., 1860. + FMath::Sin(A) * 54., 14., 26., 18., 24., true,
            FRotator(0., FMath::RadiansToDegrees(A) + 90., 0.));
    }
    Part(ETint::Bark, -560., 1860., 10., 36., 10., 8., false, FRotator(8., 25., 0.));
    Part(ETint::Bark, -560., 1860., 10., 36., 10., 8., false, FRotator(-6., -38., 0.));
    Shape(EShape::Sphere, ETint::Ad, -560., 1860., 10., 38., 38., 12., false);
    if (auto* Lens = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Sabarmati/Riverfront/M_PracticalLens.M_PracticalLens")))
    {
        auto* Ember = NewObject<UStaticMeshComponent>(&World);
        World.AddInstanceComponent(Ember);
        Ember->SetupAttachment(World.GetRootComponent());
        Ember->SetMobility(EComponentMobility::Static);
        Ember->SetStaticMesh(World.SphereMesh);
        auto* Mat = UMaterialInstanceDynamic::Create(Lens, Ember);
        Mat->SetVectorParameterValue(TEXT("LensTint"), FLinearColor(1.0f, 0.36f, 0.08f));
        Mat->SetScalarParameterValue(TEXT("Glow"), 3.2f);
        Ember->SetMaterial(0, Mat);
        Ember->SetRelativeLocation(At(-560., 1860., 11.));
        Ember->SetRelativeScale3D(FVector(.28, .28, .12));
        Ember->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Ember->SetCanEverAffectNavigation(false);
        Ember->RegisterComponent();
    }
    WarmLight(World, At(-560., 1860., 34.), 58.f, 440.f, 2200.f);
    // Firepit bench facing south toward the firepit (X=-560, Y=1755).
    Part(ETint::Timber, -560., 1752., 46., 158., 48., 6., true);
    Part(ETint::Canvas, -560., 1752., 50., 148., 42., 4., false);
    Part(ETint::Timber, -560., 1730., 70., 158., 6., 44., true);
    for (const double BX : {-628., -492.})
        Part(ETint::Rail, BX, 1752., 23., 6., 40., 46., false);
    // Second side firepit bench.
    Part(ETint::Timber, -688., 1860., 46., 48., 146., 6., true);
    Part(ETint::Timber, -710., 1860., 70., 6., 146., 44., true);

    // Backyard flowering Jacaranda shade tree & perimeter garden planters.
    if (UStaticMesh* Tree = World.StreetTreeMesh())
    {
        FRandomStream GardenRand(44109);
        World.PlaceStreetTree(*Tree, At(-135., 1925., 4.), 520., GardenRand);
    }
    for (const FVector& Planter : {At(-770., 2030., 2.), At(0., 2035., 2.), At(380., 2035., 2.), At(-820., 1620., 2.)})
    {
        World.Box(ETint::Retaining, Planter + FVector(0., 0., 18.), FVector(165., 68., 36.), true);
        World.Box(ETint::Bark, Planter + FVector(0., 0., 37.), FVector(152., 54., 4.), false);
        for (int32 K = 0; K < 12; ++K)
        {
            const double OX = -62. + K * 11., OY = (K % 2 ? 12. : -12.);
            World.Shape(EShape::Plane, ETint::Leaf, Planter + FVector(OX, OY, 48.), FVector(22., 32., 100.),
                false, FRotator((K % 3) * 18. - 18., K * 37., 26.));
            if (K % 3 == 0)
                World.Shape(EShape::Sphere, ETint::Flower, Planter + FVector(OX, OY, 56.), FVector(6., 6., 5.), false);
        }
    }

    // Garden reflecting pool with stone coping & brass water spout (X=+620, Y=1850).
    Part(ETint::Retaining, 620., 1850., 18., 250., 220., 36., true);
    Part(ETint::PaleStone, 620., 1850., 37., 258., 228., 5., false);
    Part(ETint::Water, 620., 1850., 30., 212., 182., 8., false);
    Part(ETint::FacadeStone, 620., 1965., 54., 48., 28., 72., true);
    Part(ETint::Brass, 620., 1945., 70., 6., 18., 4., false);

    BuildBungalowTextiles(World);
    UE_LOG(LogTemp, Display, TEXT("Sabarmati bungalow: built Aangan Bungalow with veranda, 5 interior rooms, and enclosed backyard."));
}
