#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "RiverfrontNavigation.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSabarmatiBridgeGuidance,
    "Sabarmati.Navigation.BridgeGuidance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::CommandletContext | EAutomationTestFlags::ProductFilter)

bool FSabarmatiBridgeGuidance::RunTest(const FString& Parameters)
{
    using RiverfrontNavigation::Waypoint;
    const FVector West(-8500., 4800., 98.), East(43400., -27600., 98.);
    const FVector SameBank(-2000., 6100., 98.);
    TestEqual(TEXT("same-bank destination remains direct"), Waypoint(West,SameBank,false,98.), SameBank);

    const FVector FootEntry=Waypoint(West,East,false,98.);
    TestTrue(TEXT("walking guidance leads to Atal's west approach"),
        FMath::IsNearlyEqual(FootEntry.X,ARiverfrontWorld::AtalX) && FMath::IsNearlyEqual(FootEntry.Y,3410.));
    const FVector FootMid(ARiverfrontWorld::AtalX,RiverfrontCrossings::CentreY,121.);
    const FVector FootExit=Waypoint(FootMid,East,false,98.);
    TestTrue(TEXT("walking guidance stays on the bridge beyond its midpoint"),
        FMath::IsNearlyEqual(FootExit.X,FootMid.X) && FMath::IsNearlyEqual(FootExit.Y,-25330.));
    const FVector ReturnExit=Waypoint(FootMid,West,false,98.);
    TestTrue(TEXT("returning across the bridge points to the west landing"), FMath::IsNearlyEqual(ReturnExit.Y,3410.));

    const FVector CarWest(-37000.,4090.,68.), CarEast(-35000.,-26010.,68.);
    const FVector CarEntry=Waypoint(CarWest,CarEast,true,68.);
    TestTrue(TEXT("car route stays inside the district"),SabarmatiDistrict::Contains(CarEntry,false));
    TestTrue(TEXT("car uses the central road bridge and its southbound lane"),
        CarEntry.X>2800. && CarEntry.X<3150. && FMath::IsNearlyEqual(CarEntry.Y,4090.));
    const FVector CarMid(CarEntry.X,RiverfrontCrossings::CentreY,
        68.+RiverfrontCrossings::DeckZ(RiverfrontCrossings::CentreY));
    const FVector CarExit=Waypoint(CarMid,CarEast,true,68.);
    TestTrue(TEXT("car guidance stays on its lane through the crossing"),
        FMath::IsNearlyEqual(CarExit.X,CarMid.X) && FMath::IsNearlyEqual(CarExit.Y,-26010.));
    TestEqual(TEXT("guidance becomes direct after arriving on the destination bank"),
        Waypoint(FVector(CarMid.X,-26100.,68.),CarEast,true,68.),CarEast);
    using namespace GrandCityLayout;
    const FVector Market(MarketX,MarketStreet+690.,105.), Park(ParkX,MarketStreet+690.,105.);
    const FVector BridgeMiddle((WestAbutment+EastAbutment)*.5,MarketStreet+640.,570.);
    const FVector Quay(EastAbutment+250.,MarketStreet+650.,105.);
    const FVector Foundry(FoundryX,FoundryStreet+680.,105.);
    const FVector UpperEast(EastStreets[0],FoundryStreet+680.,105.);
    const FVector Walking = RiverfrontNavigation::CanalWaypoint(Market,Park,false);
    const FVector Driving = RiverfrontNavigation::CanalWaypoint(Market,Park,true);
    TestTrue(TEXT("pedestrian approach is on the paved side"), Walking.X==WestAbutment && Walking.Y>MarketStreet+BoulevardWidth*.5);
    TestTrue(TEXT("eastbound drivers follow their traffic lane"), Driving.X==WestAbutment && Driving.Y==MarketStreet-222.);
    TestTrue(TEXT("westbound drivers follow their own lane"), RiverfrontNavigation::CanalWaypoint(Quay,Market,true).Y==MarketStreet+222.);
    TestTrue(TEXT("finish the active bridge before heading to the park"), RiverfrontNavigation::CanalWaypoint(BridgeMiddle,Park,false).X>EastAbutment);
    TestEqual(TEXT("release route at far landing"),RiverfrontNavigation::CanalWaypoint(Quay,Park,false),Park);
    TestTrue(TEXT("northern district uses Foundry bridge"),RiverfrontNavigation::CanalWaypoint(UpperEast,Foundry,true).Y==FoundryStreet+222.);
    return true;
}
#endif
