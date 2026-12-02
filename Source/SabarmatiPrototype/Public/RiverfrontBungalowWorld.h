#pragma once

#include "CoreMinimal.h"

class ARiverfrontWorld;

/** Grounded locations inside Aangan Bungalow, its front veranda, and its enclosed backyard. */
struct FRiverfrontBungalowWorld
{
    static void Build(ARiverfrontWorld& World);

    /** Converts bungalow-local coordinates (cm, +X east, +Y north into lot, Z above street) to world space. */
    static FVector Point(double X, double Y, double Height);

    /** Bounds check (XY) for whether a world position is within the bungalow compound. */
    static bool Contains(const FVector& WorldLocation);

    static FVector FrontGatePoint();
    static FVector VerandaPoint();
    static FVector VerandaSwingSeat(int32 Index);
    static FVector LivingSofaPoint();
    static FVector LivingSofaSeat(int32 Index);
    static FVector DiningPoint();
    static FVector DiningSeat(int32 Index);
    static FVector WardrobePoint();
    static FVector MirrorCentre();
    static FVector Bedside();
    static FVector BedFootSeat(bool bLeft);
    static FVector BedPillow();
    static FVector ShowerPoint();
    static FVector ShowerSprayOrigin();
    static FVector BackyardPatioPoint();
    static FVector PergolaBenchSeat(int32 Index);
    static FVector FirepitPoint();
    static FVector FirepitSeat(int32 Index);
    static FVector PartnerHomePoint();
    static TArray<FVector> PartnerWanderPoints();
};
