#pragma once

#include "CoreMinimal.h"
#include "RiverfrontCrossings.h"
#include "GrandCityLayout.h"
#include "RiverfrontWorld.h"
#include "SabarmatiDistrict.h"

namespace RiverfrontNavigation
{
// Keep an active crossing until the far ramp ends, including the portion past the shoreline.
inline FVector CanalWaypoint(const FVector& Here, const FVector& Target, bool Driving)
{
    using namespace GrandCityLayout;
    const bool Eastbound = Target.X >= CanalEast;
    if (!Eastbound && Target.X > CanalWest) return Target;
    const double Direction = Eastbound ? 1. : -1.;
    const double NearEnd = Eastbound ? WestAbutment : EastAbutment;
    const double FarEnd = Eastbound ? EastAbutment : WestAbutment;
    const double WalkOffset = .5 * (BoulevardWidth + BridgeWalkWidth);
    int32 Bridge = MarketStreet;
    double Best = TNumericLimits<double>::Max();
    bool OnDeck = false;
    for (const int32 Street : {MarketStreet, FoundryStreet})
    {
        const double Gap = FMath::Abs(Here.Y-Street);
        if (Here.X >= WestAbutment && Here.X <= EastAbutment && Gap <= BoulevardWidth*.5 + BridgeWalkWidth)
        {
            Bridge = Street;
            OnDeck = true;
            break;
        }
        const double Cost = Gap + FMath::Abs(Target.Y-Street);
        if (Cost < Best) { Bridge = Street; Best = Cost; }
    }
    if (!OnDeck && (Eastbound ? Here.X >= CanalEast : Here.X <= CanalWest)) return Target;
    const double Offset = Driving ? -Direction*222. : (Here.Y < Bridge ? -WalkOffset : WalkOffset);
    const bool Aligned = FMath::Abs(Here.Y-(Bridge+Offset)) < (Driving ? 340. : 88.);
    const double NextX = (OnDeck || (Aligned && (Here.X-NearEnd)*Direction >= -350.)) ? FarEnd+Direction*200. : NearEnd;
    return FVector(NextX, Bridge+Offset, Driving ? 68. : 105.);
}

struct FCrossing
{
    double X, HalfWidth, WestEnd, EastEnd, WestApproach, EastApproach;
    bool bPedestrian;
};

// Atal is a footbridge; the other spans carry vehicles. The Sardar crossing is
// outside the current playable boundary and must not be offered as a route.
constexpr FCrossing Atal{ARiverfrontWorld::AtalX, 500., 3290., -25210., 3410., -25330., true};
constexpr FCrossing Roads[] = {
    {RiverfrontCrossings::CentralRoadX, 360., 3800., -25720., 4090., -26010., false},
    {57890., 320., 3800., -25720., 4090., -26010., false},
    {59310., 320., 3800., -25720., 4090., -26010., false}
};

inline bool OnCrossing(const FVector& Here, const FCrossing& C, double PawnHeight)
{
    if (Here.Y >= C.WestEnd || Here.Y <= C.EastEnd || FMath::Abs(Here.X-C.X) >= C.HalfWidth) return false;
    const double Deck = C.bPedestrian ? 23. : RiverfrontCrossings::DeckZ(Here.Y);
    return FMath::Abs(Here.Z-PawnHeight-Deck) < 80.;
}

inline FVector Waypoint(const FVector& Here, const FVector& Target, bool Driving, double PawnHeight)
{
    const int32 TargetBank = Target.Y > 2300. ? 1 : Target.Y < -24300. ? -1 : 0;
    if (!TargetBank) return Target;

    // Once on a span, keep the marker on that span until its destination end.
    const FCrossing* On = !Driving && OnCrossing(Here, Atal, PawnHeight) ? &Atal : nullptr;
    if (!On)
        for (const FCrossing& Road : Roads)
            if (OnCrossing(Here, Road, PawnHeight)) { On=&Road; break; }
    if (On)
        return FVector(Here.X, TargetBank > 0 ? On->WestApproach : On->EastApproach, 90.);

    const int32 HereBank = Here.Y > RiverfrontCrossings::CentreY ? 1 : -1;
    if (HereBank == TargetBank) return Target;

    const FCrossing* Best = Driving ? nullptr : &Atal;
    if (Driving)
    {
        double BestDistance = TNumericLimits<double>::Max();
        for (const FCrossing& Road : Roads)
        {
            if (!SabarmatiDistrict::Contains(FVector(Road.X, Road.WestApproach, 0.), false)) continue;
            const double Distance = FMath::Abs(Here.X-Road.X) + FMath::Abs(Target.X-Road.X);
            if (Distance < BestDistance) { BestDistance=Distance; Best=&Road; }
        }
    }
    if (!Best) return Target;

    // Match the traffic's left-hand lane instead of pointing cars at the centre line.
    const double LaneX = Best->X + (Driving ? TargetBank * Best->HalfWidth * .46 : 0.);
    const bool Aligned = FMath::Abs(Here.X-LaneX) < Best->HalfWidth * .65;
    const double Side = Aligned ? TargetBank : HereBank;
    return FVector(LaneX, Side > 0 ? Best->WestApproach : Best->EastApproach, 90.);
}
}
