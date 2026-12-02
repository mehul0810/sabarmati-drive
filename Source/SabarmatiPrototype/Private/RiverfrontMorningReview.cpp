#include "RiverfrontPlayerController.h"

#if !UE_BUILD_SHIPPING
#include "RiverfrontCar.h"
#include "RiverfrontCalendar.h"
#include "RiverfrontCharacter.h"
#include "RiverfrontGameMode.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/AudioComponent.h"
#include "Misc/App.h"
#include "Components/PoseableMeshComponent.h"
#include "RiverfrontFirstMorningWorld.h"
#include "RiverfrontLifeProfile.h"
#include "RiverfrontLocalProfile.h"
#include "RiverfrontPedestrian.h"
#include "RiverfrontPartner.h"
#include "RiverfrontResidentAppearance.h"
#include "RiverfrontWorld.h"
#include "RiverfrontTraffic.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "LevelSequenceActor.h"
#include "LevelSequencePlayer.h"
#include "Containers/Ticker.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/HUD.h"
#include "InputKeyEventArgs.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif
#include "Kismet/GameplayStatics.h"
#include "Layout/Children.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "MediaPlayer.h"
#include "MediaTexture.h"
#include "UnrealClient.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
enum class EMorningStep : uint8
{
    Title, Start, Home, Walk, Wardrobe, HairChoice, Cropped, Swept, Tone, Store, Preview, Purchase, CloseStore,
    Wallet, ObserveStreet, Checkpoint, Quit, Continue, PickUp, Paid, ReturnToStore, Watch, PayWatch, Kurta, PayKurta, FinishedFitting, Portrait, RestoreOutfit, BodyFront, BodyQuarter, BodyBackground, WardrobeMale, WardrobeFemale, HudControls, Removed, HeldItem, PutOnItem, EquipShopWatch, PressWear, CancelWhileDressing, ChangingBase, ChangingPreview, ConfirmOwned, MirrorIdlePerf, MirrorActivePerf, CancelBottom, RemoveBottom, CheckBottom, CheckCover, InnerLayers, WearBottom, WearPullover, FinishPullover, FitBodyKurta, BedsideInput, RestAgain, FittingWalk, FittingSelect, FittingTake, FittingPutOn, FittingWear, FittingPortrait, FittingCheckout, FittingChinos, FittingTakeChinos, FittingWearChinos, FittingCheckChinos, FittingWornOut, FittingFootwear, FocusWardrobe, FocusPause, FocusGreeting, FocusConflict, FocusShop, FocusDrive
};

struct FMorningEvidence
{
    EMorningStep Step = EMorningStep::Title;
    double Since = FPlatformTime::Seconds();
    double StartPressedAt = 0.;
    double StartToControlMs = -1.;
    double LastFrame = 0.;
    double WalkCm = 0.;
    int32 NextLeg = 1;
    TArray<FVector> Route;
    FVector LastWalk = FVector::ZeroVector;
    FLinearColor OriginalShirt;
    FLinearColor IndigoShirt;
    FString InitialMesh;
    TArray<double> WalkFrames;
    TArray<FString> Pictures;
    TWeakObjectPtr<ACameraActor> FamilyView;
    FRotator OutfitFront = FRotator::ZeroRotator;
    bool bKurtaPreview = false;
    FQuat InspectionHead=FQuat::Identity;
    double InspectionAngle=0.;
    bool bBodyCaptured = false;
    int32 StartingViewMode = INDEX_NONE;
    FVector WakeOrigin = FVector::ZeroVector;
    double WakeTravel = 0.;
    bool bSawWake = false;
    bool bWakePhoto = false;
    bool bTestedCancel = false;
    bool bTestedPutBack=false;
    uint32 IdleMirrorUpdates = 0;
    FVector PlantedFeet[2]{};
    double FootDrift = 0.;
    int32 PlantedSamples = 0;
    FString BodyReviewSlot;
    double PhaseFrameAt=0.;
    double LastMirrorRequest=0.;
    TArray<double> MirrorFrameTimes;
    FLinearColor DenimDye;
    double JeansFootLift[2]{};
    double JeansPeakTime[2]{};
    int32 JeansPoseSamples=0;
    int32 InnerAction=0;
    bool bInnerActionStarted=false;
    bool bInnerSelected=false;
    bool bFamilyPhoto = false;
    bool bOldHUD = true;
    bool bCrosswalkSample = false;
    int32 FamilyCameraAngle = INDEX_NONE;
    double FamilyCameraSince = 0.;
    FVector FirstCrosswalkPosition;
    int32 PrintmakerVisits = 0;
    bool bDeliveryWalk = false;
    TMap<TWeakObjectPtr<ARiverfrontPedestrian>, FVector> FirstPositions;
    double FamilyTravelCm = 0.;
    double VisitorTravelCm = 0.;
    TMap<TWeakObjectPtr<ARiverfrontPedestrian>,double> VisitorDistances;
    int32 FamilySize = 0, Visitors = 0, KerbWaits = 0, Crossed = 0, ShopVisits = 0;
    FString Results;
};

TSharedPtr<SWidget> FindMorningControl(const TSharedPtr<SWidget>& Root, const FName Name)
{
    if (!Root || !Root->GetVisibility().IsVisible()) return nullptr;
    if (Root->GetTag() == Name) return Root;
    FChildren* Children = Root->GetChildren();
    for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
    {
        auto Found = FindMorningControl(Children->GetChildAt(Index), Name);
        if (Found) return Found;
    }
    return nullptr;
}

// Exercise the live Slate focus chain and the button's ordinary keyboard binding.
bool PressMorningButton(const TSharedPtr<SWidget>& Root, FName Tag)
{
    auto Button = FindMorningControl(Root, Tag);
    if (!Button || !Button->IsEnabled() || !Button->SupportsKeyboardFocus()) return false;
    auto& Slate = FSlateApplication::Get();
    Slate.SetKeyboardFocus(Button, EFocusCause::Navigation);
    if (Slate.GetKeyboardFocusedWidget() != Button) return false;
    const FKeyEvent Enter(EKeys::Enter, FModifierKeysState(), uint32(0), false, 13, 13);
    const bool Pressed = Slate.ProcessKeyDownEvent(Enter);
    const bool Released = Slate.ProcessKeyUpEvent(Enter);
    return Pressed || Released;
}

bool MorningBalanceVisible(const TSharedPtr<SWidget>& Menu, const TCHAR* Cash, const TCHAR* Bank)
{
    const auto Matches = [&](FName Tag, const TCHAR* Amount)
    {
        const auto Text = FindMorningControl(Menu,Tag);
        return Text && Text->GetType() == FName(TEXT("STextBlock"))
            && StaticCastSharedPtr<STextBlock>(Text)->GetText().ToString() == Amount;
    };
    return Matches(TEXT("LifeCashBalance"),Cash) && Matches(TEXT("LifeBankBalance"),Bank);
}

// The traffic collision boxes cover the chassis. Visibility also needs the rendered body.
int32 ClearFamilyCamera(UWorld& World, const FVector& Centre, const TArray<FVector>& People, FVector& Eye)
{
    TArray<FBox> Cars;
    for (TActorIterator<ARiverfrontRoadAgent> It(&World); It; ++It)
        if (FVector::DistSquared2D(It->GetActorLocation(),Centre)<FMath::Square(1500.))
            Cars.Add(It->GetComponentsBoundingBox(true).ExpandBy(15.));

    const FVector Angles[] = { {90,355,155}, {-145,365,160}, {270,235,175}, {-245,240,195},
        {20,290,205}, {200,185,220}, {-190,180,220}, {-235,-265,200}, {215,-265,185} };
    const FCollisionQueryParams Trace(SCENE_QUERY_STAT(MorningFamilyVisibility),false);
    for (int32 Angle=0; Angle<UE_ARRAY_COUNT(Angles); ++Angle)
    {
        const FVector Lens=Centre+Angles[Angle];
        bool Clear=true;
        for (const FVector& Person : People)
        {
            for (const double Height : {32.,94.,155.})
            {
                const FVector Body=Person+FVector(0.,0.,Height);
                if (World.LineTraceTestByChannel(Lens,Body,ECC_Visibility,Trace) ||
                    Cars.ContainsByPredicate([&](const FBox& Box)
                    { return Box.IsInsideOrOn(Lens) || FMath::LineBoxIntersection(Box,Lens,Body,Body-Lens); }))
                { Clear=false; break; }
            }
            if (!Clear) break;
        }
        if (Clear) { Eye=Lens; return Angle; }
    }
    return INDEX_NONE;
}

// Verify the cooked mesh separately from the saved identifier. A broken asset reference
// can otherwise leave the previous mesh visible while the profile still reads correctly.
bool WearingResidentBody(ARiverfrontCharacter& Walker, ERiverfrontGender Gender, bool bKurta = false)
{
    if (Walker.IsMetaHumanActive())
    {
        const USkeletalMeshComponent* Avatar = Walker.GetAvatarMesh();
        const USkeletalMesh* Body = Avatar ? Avatar->GetSkeletalMeshAsset() : nullptr;
        const FName ExpectedMetaHuman = Gender == ERiverfrontGender::Female
            ? FName(TEXT("SKM_Mira_Body")) : FName(TEXT("SKM_Arjun_Body"));
        return Walker.GetAvatarGender() == Gender && Body && Body->GetFName() == ExpectedMetaHuman;
    }
    const USkeletalMesh* Model = Walker.GetMesh()->GetSkeletalMeshAsset();
    const bool bFemale = Gender == ERiverfrontGender::Female;
    const FName Expected = bFemale
        ? FName(bKurta ? TEXT("SK_FemaleKurta") : TEXT("SK_FemaleEveryday"))
        : FName(bKurta ? TEXT("SK_FittedKurta") : TEXT("SK_RiverEveryday"));
    return Walker.GetAvatarGender() == Gender && Model && Model->GetFName() == Expected;
}

FString CheckCrowdBodies(UWorld& World, FString& Results)
{
    int32 Counts[3][2] = {};
    for (TActorIterator<ARiverfrontPedestrian> It(&World); It; ++It)
    {
        const auto* Body = It->FindComponentByClass<USkeletalMeshComponent>();
        const auto* Model = Body ? Body->GetSkeletalMeshAsset() : nullptr;
        if (!Model || !Model->GetSkeleton()) return TEXT("walker lacks an animated body");
        const bool bFemale = It->GetAvatarGender() == ERiverfrontGender::Female;
        const FName Asset = Model->GetFName();
        const bool bFemaleMesh = Asset == TEXT("SK_FemaleEveryday") || Asset == TEXT("SK_FemaleKurta");
        const bool bMaleMesh = Asset == TEXT("SK_RiverResident") || Asset == TEXT("SK_RiverResidentKurta")
            || Asset == TEXT("SK_RiverEveryday") || Asset == TEXT("SK_FittedKurta");
        if (!(bFemale ? bFemaleMesh : bMaleMesh)) return TEXT("NPC body differs from assigned gender: ") + Model->GetPathName();
        const int32 Group = It->IsFamilyMember() ? 0 : It->IsInternationalVisitor() ? 1 : 2;
        ++Counts[Group][bFemale ? 1 : 0];
    }
    const TCHAR* Groups[] = {TEXT("family"),TEXT("visitors"),TEXT("solo_residents")};
    for (int32 Group = 0; Group < UE_ARRAY_COUNT(Groups); ++Group)
    {
        if (!Counts[Group][0] || !Counts[Group][1])
            return FString::Printf(TEXT("%s lacks one body preset (male=%d female=%d)"),Groups[Group],Counts[Group][0],Counts[Group][1]);
        Results += FString::Printf(TEXT("%s_male=%d\n%s_female=%d\n"),Groups[Group],Counts[Group][0],Groups[Group],Counts[Group][1]);
    }
    return {};
}

bool HasMorningPurchase(const URiverfrontLocalProfile* Profile)
{
    return Profile && Profile->DisplayName == TEXT("Morning Playtest")
        && Profile->CashRupees == 98750 && Profile->BankRupees == 500000
        && Profile->OwnedItems.Contains(FName(TEXT("shirt-indigo")))
        && Profile->EquippedOutfit == TEXT("shirt-indigo") && Profile->AppearanceTone == TEXT("warm");
}
}

void ARiverfrontPlayerController::RunMorningReview()
{
    const FString Id = ProfileSlot.RightChop(12);
    FGuid Guid;
    if (!ProfileSlot.StartsWith(TEXT("SabarmatiQA-")) || !FGuid::ParseExact(Id, EGuidFormats::Digits, Guid))
    {
        UE_LOG(LogTemp, Error, TEXT("Morning review requires an isolated QA slot."));
        FPlatformMisc::RequestExitWithStatus(false, 1);
        return;
    }

    FString RequestedId;
    const bool bColdRun = FParse::Value(FCommandLine::Get(), TEXT("SabarmatiMorningQAId="), RequestedId);
    const bool bContinue = FParse::Param(FCommandLine::Get(), TEXT("SabarmatiMorningContinue"))
        || GetWorld()->URL.HasOption(TEXT("SabarmatiMorningContinue"));
    const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::Combine(
        FPaths::ProjectSavedDir(), TEXT("MorningReviews"), Id));
    if ((bColdRun && !Id.Equals(RequestedId, ESearchCase::IgnoreCase))
        || !IFileManager::Get().MakeDirectory(*Folder, true)
        || bContinue != HasLocalProfile())
    {
        UE_LOG(LogTemp,Error,TEXT("Morning review failed initial save or folder check: %s, continue=%d, profile=%d"),*Folder,bContinue,HasLocalProfile());
        FPlatformMisc::RequestExitWithStatus(false,1);
        return;
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("GrandRadio")))
    {
        RunRadioReview(Folder,bContinue);
        return;
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("GrandPosture")))
    {
        RunPostureReview(Folder);
        return;
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("SabarmatiBedReview")))
    {
        RunBedActivitiesReview(Folder);
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("SabarmatiPartnerReview")))
    {
        RunPartnerReview(bContinue, Folder);
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("SabarmatiHomeReview")))
    {
        RunHomeRoutineReview(bContinue, Folder);
        return;
    }

    const bool bInteractionReview=FParse::Param(FCommandLine::Get(),TEXT("SabarmatiInteractionReview"));
    const bool bWesternReview=FParse::Param(FCommandLine::Get(),TEXT("SabarmatiWesternReview"));
    const bool bSutraReview=bWesternReview || FParse::Param(FCommandLine::Get(),TEXT("SabarmatiSutraReview"));
    const bool bClosetReview=FParse::Param(FCommandLine::Get(),TEXT("SabarmatiWardrobeReview"));
    const bool bWakeOnly=FParse::Param(FCommandLine::Get(),TEXT("GrandWake"));
    const bool bGenderReview = bClosetReview || FParse::Param(FCommandLine::Get(), TEXT("SabarmatiGenderReview"));
    const bool bBodyReview = bGenderReview || FParse::Param(FCommandLine::Get(), TEXT("SabarmatiBodyReview"));
    const ERiverfrontGender ExpectedGender = bGenderReview ? ERiverfrontGender::Female : ERiverfrontGender::Male;
    const bool bFemale=ExpectedGender==ERiverfrontGender::Female;
    const FName ReviewTop=bWesternReview ? (bFemale ? TEXT("blazer-charcoal") : TEXT("quilted-olive")) : TEXT("tee-jade");
    const FName ReviewBottom=bWesternReview ? (bFemale ? TEXT("shorts-indigo") : TEXT("trousers-charcoal")) : TEXT("chino-olive");
    const FName ReviewShoe=bFemale ? TEXT("runner-white") : TEXT("boots-walnut");
    auto State = MakeShared<FMorningEvidence>();
    State->Route = FRiverfrontFirstMorningWorld::ExitRoute();
    UE_LOG(LogTemp,Display,TEXT("Sabarmati morning review started: %s, continue=%d"), *Folder, bContinue);
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this,
        [this,State,Folder,Id,bColdRun,bContinue,bBodyReview,bGenderReview,bClosetReview,bWakeOnly,bSutraReview,bWesternReview,bInteractionReview,ExpectedGender,ReviewTop,ReviewBottom,ReviewShoe](float)
        {
            auto* Walker = Cast<ARiverfrontCharacter>(GetPawn());
            const double Now = FPlatformTime::Seconds(), Age = Now - State->Since;
            const auto Next = [&](EMorningStep Step)
            {
                State->Step = Step;
                State->Since = Now;
            };
            const auto Fail = [&](const FString& Why)
            {
                const FString Error = FString::Printf(TEXT("stage=%d leg=%d reason=%s location=%s prompt=%s\n"),
                    int32(State->Step), State->NextLeg, *Why, Walker ? *Walker->GetActorLocation().ToString() : TEXT("none"), *PlacePrompt());
                UE_LOG(LogTemp, Error, TEXT("Sabarmati morning review failed: %s"), *Error);
                FFileHelper::SaveStringToFile(Error, *FPaths::Combine(Folder,TEXT("failure.txt")));
                FPlatformMisc::RequestExitWithStatus(false,1);
                return false;
            };
            const auto Shot = [&](const TCHAR* Name, bool bWithSlate = false)
            {
                const FString File = FString(Name) + TEXT(".png");
                State->Pictures.Add(File);
                FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder,File), bWithSlate, false, false, FIntRect(), true);
            };
            if ((!Walker && State->Step!=EMorningStep::FocusDrive) || State->Route.Num() < 3 || !GetWorld()->GetGameViewport()) return Fail(TEXT("world, route or pawn unavailable"));
            if (Age > (State->Step == EMorningStep::ObserveStreet ? 180. : 65.)) return Fail(TEXT("timed out"));
            if (Age < 0.15 && State->Step != EMorningStep::Walk) return true;

            const auto GameKey = [&](FKey Key)
            {
                auto* View = GetWorld()->GetGameViewport()->Viewport;
                for (const auto Event : { IE_Pressed, IE_Released })
                    InputKey(FInputKeyEventArgs(View,FInputDeviceId::CreateFromInternalId(0),Key,Event,FPlatformTime::Cycles64()));
                if (bInteractionReview) ProcessPlayerInput(0.f,IsPaused());
            };
            const auto DressButtonLabel=[&]()
            {
                auto Label=FindMorningControl(Overlay,TEXT("LifeDressAction"));
                return Label ? StaticCastSharedPtr<STextBlock>(Label)->GetText().ToString() : FString();
            };
            // Use the same separate actions a player presses. Timers keep each button disabled during motion.
            const auto FinishWearing=[&](FName Id)
            {
                const auto* Saved=RiverfrontLife::Load(ProfileSlot);
                if (!Saved || !Saved->OwnedItems.Contains(Id)) return false;
                if (Saved->EquippedOutfit==Id || Saved->EquippedAccessory==Id) return true;
                PressMorningButton(Overlay,TEXT("LifeDress"));
                return false;
            };
            const auto VerifyFittingView = [&](const TCHAR* Site) -> FString
            {
                if (!PlayerCameraManager || !LifeCamera.IsValid() || GetViewTarget()!=LifeCamera.Get())
                    return FString::Printf(TEXT("%s fitting camera missing"),Site);
                const FVector Body=Walker->GetActorLocation();
                const FVector ToLens=PlayerCameraManager->GetCameraLocation()-Body;
                const double Facing=FVector::DotProduct(Walker->GetActorForwardVector(), ToLens.GetSafeNormal2D());
                const auto Size=GetWorld()->GetGameViewport()->Viewport->GetSizeXY();
                FVector2D Pixel=FVector2D::ZeroVector;
                const bool Mirrored=MirrorCapture.IsValid();
                const bool OnScreen=ProjectWorldLocationToScreen(Mirrored?FRiverfrontFirstMorningWorld::MirrorCentre():Body,Pixel,true);
                const double FramedX=Pixel.X/FMath::Max(1,Size.X);
                const FString Values=FString::Printf(TEXT("%s_front_dot=%.3f %s_screen_x=%.3f pixel_y=%.0f screen=%dx%d"),Site,Facing,Site,FramedX,Pixel.Y,Size.X,Size.Y);
                if (!OnScreen || (Mirrored ? Facing>-.4 : Facing<.55) || FramedX<=0 || FramedX>=.5 || Pixel.Y<0 || Pixel.Y>=Size.Y) return Values;
                State->Results+=Values+TEXT("\n");
                return FString();
            };
            const auto WalkAgain = [&]()
            {
                State->LastWalk = Walker->GetActorLocation();
                State->LastFrame = 0.;
                Next(EMorningStep::Walk);
            };

            switch (State->Step)
            {
            case EMorningStep::Title:
            {
                if (Age < .8) return true;
                if (!bContinue)
                {
                    auto NameBox = FindMorningControl(Overlay,TEXT("MorningName"));
                    if (!NameBox || NameBox->GetType() != FName(TEXT("SEditableTextBox"))) return Fail(TEXT("title name field"));
                    StaticCastSharedPtr<SEditableTextBox>(NameBox)->SetText(FText::FromString(TEXT("Morning Playtest")));
                    if (bGenderReview)
                    {
                        if (!State->Pictures.Contains(TEXT("00-profile-selection.png")))
                        {
                            if (!PressMorningButton(Overlay,TEXT("ProfileGenderFemale"))) return Fail(TEXT("choose female at profile creation"));
                            Shot(TEXT("00-profile-selection"),true);
                            return true;
                        }
                        if (FScreenshotRequest::IsScreenshotRequested()) return true;
                    }
                    if (!PressMorningButton(Overlay,TEXT("MorningCreateProfile")) || !HasLocalProfile())
                        return Fail(TEXT("title profile creation"));
                    const auto* P = RiverfrontLife::Load(ProfileSlot);
                    if (!P || P->CashRupees != 100000 || P->BankRupees != 500000 || P->bFirstMorningSeen || P->AvatarGender != ExpectedGender)
                        return Fail(TEXT("initial balances or wake state"));
                }
                else if (!HasMorningPurchase(RiverfrontLife::Load(ProfileSlot))) return Fail(TEXT("cold profile contents"));
                Next(EMorningStep::Start);
                break;
            }
            case EMorningStep::Start:
                State->StartPressedAt = FPlatformTime::Seconds();
                if (!PressMorningButton(Overlay,TEXT("MorningStart"))) return Fail(TEXT("title primary action"));
                Next(bContinue ? EMorningStep::Continue : EMorningStep::Home);
                break;
            case EMorningStep::Home:
            {
                if (State->StartToControlMs < 0. && !bWaking && !IsPaused() && !IsShowingMenu()
                    && !IsMoveInputIgnored() && !IsLookInputIgnored())
                {
                    State->StartToControlMs = (FPlatformTime::Seconds() - State->StartPressedAt) * 1000.;
                    UE_LOG(LogTemp, Display, TEXT("Sabarmati morning: Start to player control %.1f ms."),
                        State->StartToControlMs);
                }
                if (bWaking && WakeupSequence.IsValid() && LifeCamera.IsValid() && GetViewTarget() == LifeCamera.Get() && PlayerCameraManager)
                {
                    auto* SequencePlayer=WakeupSequence->GetSequencePlayer();
                    if (SequencePlayer && SequencePlayer->IsPlaying())
                    {
                        if ((bClosetReview || bWakeOnly) && (!Walker->IsLyingOnBed() ||
                            (Walker->GetBedTime()<.85f && FVector::Dist(Walker->GetAvatarMesh()->GetSocketLocation(TEXT("Head")),FRiverfrontFirstMorningWorld::Pillow())>5.)))
                            return Fail(TEXT("head outside pillow during wake"));
                        const FVector View=PlayerCameraManager->GetCameraLocation();
                        if (!State->bSawWake) { State->WakeOrigin=View; State->bSawWake=true; }
                        State->WakeTravel=FMath::Max(State->WakeTravel,FVector::Distance(View,State->WakeOrigin));
                        if (!State->bWakePhoto && SequencePlayer->GetCurrentTime().AsSeconds()>.64)
                        { Shot(TEXT("00-wake-up")); State->bWakePhoto=true; }
                        if ((bClosetReview || bWakeOnly) && Walker->GetBedTime()>2.74f && Walker->GetBedTime()<4.27f)
                        {
                            const auto* Pose=Walker->FindComponentByClass<UPoseableMeshComponent>();
                            if (!Pose) return Fail(TEXT("missing seated pose"));
                            const FVector Head=Pose->GetSocketLocation(TEXT("Head"));
                            if (const auto* Person=Partner.Get(); Person && !Person->IsLyingOnBed())
                            {
                                for (FName Bone : {FName(TEXT("Head")),FName(TEXT("Spine"))})
                                    if (FMath::PointDistToSegment(Person->GetMesh()->GetSocketLocation(Bone),View,Head)<24.)
                                        return Fail(TEXT("partner blocks the wake-up camera"));
                            }
                            for (int32 I=0;I<2;++I)
                            {
                                const FVector Foot=Pose->GetSocketLocation(I?TEXT("Footr"):TEXT("Footl"));
                                if (!State->PlantedSamples) State->PlantedFeet[I]=Foot;
                                State->FootDrift=FMath::Max(State->FootDrift,FVector::Dist(Foot,State->PlantedFeet[I]));
                            }
                            ++State->PlantedSamples;
                            if (Walker->GetBedTime()>3.08f && Walker->GetBedTime()<3.8f) return true;
                            const TCHAR* Phase=Walker->GetBedTime()<3.08f?TEXT("00-seated"):TEXT("00-standing-up");
                            if (!State->Pictures.Contains(FString(Phase)+TEXT(".png")) && !FScreenshotRequest::IsScreenshotRequested()) Shot(Phase);
                        }
                    }
                    return true;
                }
                if (Age < 3.8 || GetViewTarget()!=Walker) return true;
                if (!State->bSawWake || !State->bWakePhoto || State->WakeTravel<7.)
                    return Fail(FString::Printf(TEXT("Sequencer wake frame=%d photographed=%d camera displacement=%.2f cm"),State->bSawWake,State->bWakePhoto,State->WakeTravel));
                const auto* P = RiverfrontLife::Load(ProfileSlot);
                if (IsShowingMenu() || IsPaused() || !P || !P->bFirstMorningSeen
                    || FVector::Dist(Walker->GetActorLocation(), FRiverfrontFirstMorningWorld::HomeStart()) > 110.
                    || !Walker->GetCharacterMovement()->IsMovingOnGround()) return Fail(TEXT("grounded bedside wake and handoff"));
                if (bGenderReview && !WearingResidentBody(*Walker,ExpectedGender)) return Fail(TEXT("female starter body on wake-up"));
                if (!Walker->GetWardrobeShirtColor(State->OriginalShirt)) return Fail(TEXT("starter outfit material"));
                Shot(TEXT("01-apartment"));
                const auto Size = GetWorld()->GetGameViewport()->Viewport->GetSizeXY();
                State->Results = FString::Printf(TEXT("viewport=%dx%d\nwake_camera_displacement_cm=%.2f\nstart_to_control_ms=%.1f\nstarting_cash=100000\nstarting_bank=500000\n"),
                    Size.X, Size.Y, State->WakeTravel, State->StartToControlMs);
                if (bInteractionReview)
                {
                    Next(EMorningStep::FocusWardrobe);
                    break;
                }
                if (bSutraReview)
                {
                    const FVector Entrance=FRiverfrontFirstMorningWorld::FittingRoomPoint()+FVector(-15,-170,0);
                    if (!Walker->TeleportTo(Entrance,FRotator(0,90,0))) return Fail(TEXT("shop aisle access"));
                    Next(EMorningStep::FittingWalk);
                    break;
                }
                if (bClosetReview || bWakeOnly)
                {
                    UE_LOG(LogTemp,Display,TEXT("Sabarmati bed planted samples=%d max drift=%.2f cm"),State->PlantedSamples,State->FootDrift);
                    if (State->PlantedSamples<3 || State->FootDrift>6.) return Fail(TEXT("planted foot drift during rise"));
                    if (bWakeOnly)
                    {
                        UE_LOG(LogTemp,Display,TEXT("Grand City morning wake passed: unobstructed rise and grounded player control"));
                        FPlatformMisc::RequestExitWithStatus(false,0);
                        return false;
                    }
                }
                if (bGenderReview)
                {
                    if (const FString Error = CheckCrowdBodies(*GetWorld(),State->Results); !Error.IsEmpty()) return Fail(Error);
                    State->Results += TEXT("created_female=1\n");
                    if (!GetHUD() || !GetHUD()->bShowHUD || ControlsVisible() || !MapVisible())
                        return Fail(TEXT("initial on-foot HUD"));
                    State->StartingViewMode = GetWorld()->GetGameViewport()->ViewModeIndex;
                    Next(EMorningStep::HudControls);
                    break;
                }
                WalkAgain();
                break;
            }
            case EMorningStep::FocusWardrobe:
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                if (!State->bInnerSelected)
                {
                    if (!Walker->TeleportTo(FRiverfrontFirstMorningWorld::WardrobePoint(),FRotator(0,90,0)))
                        return Fail(TEXT("walk-up wardrobe position"));
                    State->bInnerSelected=true;
                    return true;
                }
                if (!IsShowingMenu())
                {
                    if (!UpdateInteractionPrompt().Action.Contains(TEXT("wardrobe"))) return Fail(TEXT("real wardrobe cue"));
                    GameKey(EKeys::E);
                    if (!FindMorningControl(Overlay,TEXT("LifePanel"))) return Fail(TEXT("interact opens the wardrobe shown"));
                    State->LastFrame=Now;
                    return true;
                }
                if (!State->Pictures.Contains(TEXT("02-wardrobe.png")))
                {
                    if (Now-State->LastFrame<.65) return true;
#if WITH_EDITOR
                    if (GShaderCompilingManager && GShaderCompilingManager->IsCompiling()) return true;
#endif
                    Shot(TEXT("02-wardrobe"),true);
                    return true;
                }
                if (!PressMorningButton(Overlay,TEXT("LifeClose"))) return Fail(TEXT("close wardrobe"));
                GameKey(EKeys::Escape);
                if (!IsShowingMenu()) return Fail(TEXT("open pause"));
                Shot(TEXT("03-pause"),true);
                Next(EMorningStep::FocusPause);
                break;
            case EMorningStep::FocusPause:
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                if (!PressMorningButton(Overlay,TEXT("MorningStart"))) return Fail(TEXT("resume from pause"));
                Next(EMorningStep::FocusGreeting);
                break;
            case EMorningStep::FocusGreeting:
            {
                auto* Visitor=Neighbours.FindByPredicate([](const auto& Person)
                {
                    return Person.IsValid() && Person->IsInternationalVisitor() && !Person->IsVisitingPrintmaker();
                });
                if (!Visitor) return Fail(TEXT("find a real resident to greet"));
                const FVector Person=(*Visitor)->GetActorLocation();
                bool bReady=false;
                for (const FVector& Offset : {FVector(122,0,0),FVector(-122,0,0),FVector(0,122,0),FVector(0,-122,0)})
                {
                    FVector Approach=Person+Offset;
                    FHitResult Floor;
                    if (!GetWorld()->LineTraceSingleByChannel(Floor,Approach+FVector(0,0,240),
                        Approach-FVector(0,0,45),ECC_Visibility) || FMath::Abs(Floor.ImpactPoint.Z-Person.Z)>40.) continue;
                    Approach.Z=Floor.ImpactPoint.Z+96.;
                    if (!Walker->TeleportTo(Approach,(-Offset).Rotation())) continue;
                    SetControlRotation((Person-Walker->GetActorLocation()).Rotation());
                    UpdateInteractionPrompt();
                    if (ShownInteraction.Actor.Get()==Visitor->Get()) { bReady=true; break; }
                }
                if (!bReady) return Fail(TEXT("face the resident from a nearby reachable spot"));
                GameKey(EKeys::E);
                if (!ActivityText().Contains(TEXT("visiting from Lisbon"))) return Fail(TEXT("interact greets the selected resident"));
                Shot(TEXT("04-greeting"));
                Next(EMorningStep::FocusConflict);
                break;
            }
            case EMorningStep::FocusConflict:
            {
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                auto* Mode=GetWorld()->GetAuthGameMode<ARiverfrontGameMode>();
                auto* Car=Mode ? Mode->GetCar() : nullptr;
                const auto* Shop=Sites.FindByPredicate([](const auto& Site){return Site.Kind==ERiverSiteKind::ClothesShop;});
                if (!Car || !Shop) return Fail(TEXT("parked hatchback and shop action"));
                FRiverSite Fixture=*Shop;
                Fixture.Id=TEXT("qa-shop-next-to-car");
                // Reproduce the conflicting reach volumes at the parked car in this isolated session.
                for (double Side : {-1.,1.})
                {
                    FVector From=Car->GetActorTransform().TransformPosition(FVector(10.,Side*211.,33.));
                    FHitResult Floor;
                    if (!GetWorld()->LineTraceSingleByChannel(Floor,From+FVector(0,0,125),From-FVector(0,0,177),ECC_Visibility)) continue;
                    From.Z=Floor.ImpactPoint.Z+96.;
                    if (!Walker->TeleportTo(From,Car->GetActorRotation()) || !Car->IsNearDoor(*Walker)) continue;
                    const FVector Origin=Walker->GetActorLocation();
                    const FVector Door=(Car->DoorInteractionPoint(Origin)-Origin).GetSafeNormal2D();
                    Fixture.Point=Origin-Door*96.;
                    Sites.Add(Fixture);
                    SetControlRotation((-Door).Rotation());
                    const auto ShopPrompt=UpdateInteractionPrompt();
                    if (ShownInteraction.Site==Sites.Num()-1 && ShopPrompt.Subject==Fixture.Name) break;
                    Sites.Pop(EAllowShrinking::No);
                }
                if (Sites.Last().Id!=Fixture.Id) return Fail(TEXT("overlapping shop and car can focus the facing shop"));
                const FVector Origin=Walker->GetActorLocation();
                const FRotator ToCar=(Car->DoorInteractionPoint(Origin)-Origin).GetSafeNormal2D().Rotation();
                const FRotator ToShop=(Fixture.Point-Origin).Rotation();
                SetControlRotation(ToCar);
                GameKey(EKeys::E);
                if (GetPawn()!=Walker || IsShowingMenu()) return Fail(TEXT("a changed target received the stale prompt action"));

                SetControlRotation(ToShop);
                auto* Obstacle=GetWorld()->SpawnActor<AActor>();
                if (!Obstacle) return Fail(TEXT("occlusion fixture actor"));
                auto* Block=NewObject<UBoxComponent>(Obstacle);
                Obstacle->SetRootComponent(Block);
                Block->InitBoxExtent(FVector(16,16,100));
                Block->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
                Block->SetCollisionResponseToAllChannels(ECR_Ignore);
                Block->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
                Block->RegisterComponent();
                Obstacle->SetActorLocation((Origin+Fixture.Point)*.5+FVector(0,0,48));
                if (!UpdateInteractionPrompt().Action.IsEmpty()) return Fail(TEXT("blocked counter or rear vehicle displayed a cue"));
                GameKey(EKeys::E);
                if (IsShowingMenu() || GetPawn()!=Walker) return Fail(TEXT("interacted through a wall"));
                Block->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Obstacle->Destroy();

                if (UpdateInteractionPrompt().Subject!=Fixture.Name) return Fail(TEXT("shop reacquired when clear"));
                GameKey(EKeys::E);
                if (!FindMorningControl(Overlay,TEXT("LifePanel"))) return Fail(TEXT("car nearby redirected the shop action"));
                Shot(TEXT("05-shop"),true);
                Next(EMorningStep::FocusShop);
                break;
            }
            case EMorningStep::FocusShop:
            {
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                if (!PressMorningButton(Overlay,TEXT("LifeClose"))) return Fail(TEXT("close shop"));
                auto* Car=GetWorld()->GetAuthGameMode<ARiverfrontGameMode>()->GetCar();
                SetControlRotation((Car->DoorInteractionPoint(Walker->GetActorLocation())-Walker->GetActorLocation()).GetSafeNormal2D().Rotation());
                if (!UpdateInteractionPrompt().Action.StartsWith(TEXT("Enter")) || ShownInteraction.Actor.Get()!=Car)
                    return Fail(TEXT("looking at the parked hatch selects its door"));
                Next(EMorningStep::FocusDrive);
                break;
            }
            case EMorningStep::FocusDrive:
            {
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                auto* Expected=GetWorld()->GetAuthGameMode<ARiverfrontGameMode>()->GetCar();
                if (Walker)
                {
                    if (!State->Pictures.Contains(TEXT("06-parked-car.png")))
                    {
                        Shot(TEXT("06-parked-car"));
                        return true;
                    }
                    SetControlRotation((Expected->DoorInteractionPoint(Walker->GetActorLocation())-Walker->GetActorLocation()).GetSafeNormal2D().Rotation());
                    if (UpdateInteractionPrompt().Action.IsEmpty()) return Fail(TEXT("active parked car before entry"));
                    GameKey(EKeys::E);
                    if (GetPawn()!=Expected || !Expected->IsOccupied()) return Fail(TEXT("interact entered a different car"));
                    State->LastFrame=Now;
                    return true;
                }
                if (Now-State->LastFrame<1.3) return true;
                if (GetPawn()!=Expected) return Fail(TEXT("driving possession changed unexpectedly"));
                if (!State->Pictures.Contains(TEXT("07-driving.png"))) { Shot(TEXT("07-driving")); return true; }
                GameKey(EKeys::E);
                if (!Cast<ARiverfrontCharacter>(GetPawn())) return Fail(TEXT("parked exit works with the same binding"));
                UE_LOG(LogTemp,Display,TEXT("Sabarmati interaction review passed: wardrobe, pause, resident greeting, overlapping shop and car, stale cue rejection, occlusion, exact car and exit. Evidence %s"),*Folder);
                FPlatformMisc::RequestExitWithStatus(false,0);
                return false;
            }
            case EMorningStep::FittingWalk:
            {
                const FVector ToBooth=FRiverfrontFirstMorningWorld::FittingRoomPoint()-Walker->GetActorLocation();
                if (ToBooth.Size2D()>18.)
                {
                    SetControlRotation(ToBooth.Rotation());
                    Walker->AddMovementInput(ToBooth.GetSafeNormal2D(),1.f,true);
                    return true;
                }
                Walker->GetCharacterMovement()->StopMovementImmediately();
                if (!PlacePrompt().Contains(TEXT("Try on clothes"))) return Fail(TEXT("fitting room interaction"));
                GameKey(EKeys::E);
                Next(EMorningStep::FittingSelect);
                break;
            }
            case EMorningStep::FittingSelect:
            {
                if (!MirrorCapture.IsValid() || !GetWorld()->IsPaused()) return Fail(TEXT("shop mirror"));
                if (!State->Pictures.Contains(TEXT("sutra-mirror.png"))) { Shot(TEXT("sutra-mirror"),true); return true; }
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                // Let Slate arrange the newly visible category before navigating into it.
                switch (State->InnerAction++)
                {
                case 0:
                    if (!PressMorningButton(Overlay,TEXT("LifeFilter.Bottoms"))) return Fail(TEXT("bottoms filter"));
                    return true;
                case 1:
                    if (FindMorningControl(Overlay,FName(*(TEXT("LifeItem.")+ReviewTop.ToString()))) || !FindMorningControl(Overlay,FName(*(TEXT("LifeItem.")+ReviewBottom.ToString()))))
                        return Fail(TEXT("filtered bottom catalogue"));
                    if (!PressMorningButton(Overlay,TEXT("LifeFilter.Tops"))) return Fail(TEXT("tops filter"));
                    return true;
                case 2:
                    if (!PressMorningButton(Overlay,FName(*(TEXT("LifeItem.")+ReviewTop.ToString())))) return Fail(TEXT("choose tee"));
                    return true;
                default:
                    if (!DressButtonLabel().StartsWith(TEXT("Take off")) || !PressMorningButton(Overlay,TEXT("LifeDress")))
                        return Fail(TEXT("remove current shirt for loaner: ")+DressButtonLabel());
                }
                Next(EMorningStep::FittingTake);
                break;
            }
            case EMorningStep::FittingTake:
                if (Age<2.25 || !DressButtonLabel().StartsWith(TEXT("Take from"))) return true;
                if (auto Button=FindMorningControl(Overlay,TEXT("LifeDress")); !Button || !Button->IsEnabled())
                    return Age<4. ? true : Fail(TEXT("take button remains disabled"));
                if (!PressMorningButton(Overlay,TEXT("LifeDress"))) return Fail(TEXT("take loaner button"));
                Next(EMorningStep::FittingPutOn);
                break;
            case EMorningStep::FittingPutOn:
                if (!Walker->HasHeldWardrobeProp(ReviewTop)) return Fail(TEXT("held loaner: ")+DressButtonLabel());
                if (!PressMorningButton(Overlay,TEXT("LifeDress"))) return Fail(TEXT("put on loaner button"));
                Next(EMorningStep::FittingWear);
                break;
            case EMorningStep::FittingWear:
            {
                if (!DressButtonLabel().StartsWith(TEXT("Take off"))) return true;
                const auto* Body=Walker->GetAvatarMesh();
                const auto* Saved=RiverfrontLife::Load(ProfileSlot);
                const bool bFemale=ExpectedGender==ERiverfrontGender::Female;
                const FName Fitted=bWesternReview ? (bFemale ? TEXT("SK_FemaleBlazer") : TEXT("SK_MaleQuilted"))
                    : (bFemale ? TEXT("SK_FemaleCrewTee") : TEXT("SK_MaleCrewTee"));
                const FName Section=bWesternReview ? TEXT("western_top") : TEXT("jersey_binding");
                if (!Saved || Saved->OwnedItems.Contains(ReviewTop) || Saved->CashRupees!=100000 ||
                    Saved->EquippedOutfit!=TEXT("cotton-sand") || Walker->GetWardrobeOutfit()!=ReviewTop ||
                    !Body || Body->GetSkeletalMeshAsset()->GetFName()!=Fitted || Body->GetMaterialIndex(Section)==INDEX_NONE)
                    return Fail(TEXT("native fitted shirt or isolated trial"));
                if (!PressMorningButton(Overlay,TEXT("LifeTailoring")) || FittingView!=EFittingView::Tailoring)
                    return Fail(TEXT("body inspection"));
                State->InspectionHead=Body->GetSocketTransform(TEXT("Head"),RTS_Component).GetRotation();
                Next(EMorningStep::FittingPortrait);
                break;
            }
            case EMorningStep::FittingPortrait:
                State->InspectionAngle=FMath::Max(State->InspectionAngle,FMath::RadiansToDegrees(State->InspectionHead.AngularDistance(
                    Walker->GetAvatarMesh()->GetSocketTransform(TEXT("Head"),RTS_Component).GetRotation())));
#if WITH_EDITOR
                if (GShaderCompilingManager && GShaderCompilingManager->IsCompiling()) return true;
#endif
                if (Age<1.35 || FScreenshotRequest::IsScreenshotRequested()) return true;
                if (!State->Pictures.Contains(TEXT("sutra-jersey.png")))
                {
                    if (State->InspectionAngle<.09) return Age<3.5 ? true : Fail(TEXT("resident idle frozen in close-up"));
                    UE_LOG(LogTemp,Display,TEXT("Sutra inspection idle head rotation %.3f degrees"),State->InspectionAngle);
                    Shot(TEXT("sutra-jersey"),true);
                    return true;
                }
                if (FittingView!=EFittingView::Face)
                {
                    if (!PressMorningButton(Overlay,TEXT("LifePortrait")) || FittingView!=EFittingView::Face)
                        return Fail(TEXT("face inspection"));
                    return true;
                }
                if (!State->Pictures.Contains(TEXT("sutra-face.png"))) { Shot(TEXT("sutra-face"),true); return true; }
                if (!PressMorningButton(Overlay,TEXT("LifeKeepOutfit")) || !IsShowingMenu())
                    return Fail(TEXT("unpaid fitting outfit must stay in the booth"));
                if (bWesternReview || ExpectedGender==ERiverfrontGender::Female)
                {
                    if (!PressMorningButton(Overlay,TEXT("LifeBuyCash"))) return Fail(TEXT("pay for the fitted shirt"));
                    if (!PressMorningButton(Overlay,TEXT("LifeFilter.Bottoms"))) return Fail(TEXT("browse matching trousers"));
                    Next(EMorningStep::FittingChinos);
                    break;
                }
                if (!PressMorningButton(Overlay,TEXT("LifeClose")) || Walker->GetWardrobeOutfit()!=TEXT("cotton-sand"))
                    return Fail(TEXT("discard loaner on leaving booth"));
                GameKey(EKeys::E);
                Next(EMorningStep::FittingCheckout);
                break;
            case EMorningStep::FittingChinos:
                if (!PressMorningButton(Overlay,FName(*(TEXT("LifeItem.")+ReviewBottom.ToString()))) || !PressMorningButton(Overlay,TEXT("LifeDress")))
                    return Fail(TEXT("remove current jeans"));
                Next(EMorningStep::FittingTakeChinos); break;
            case EMorningStep::FittingTakeChinos:
                if (Age<3.65 || !DressButtonLabel().StartsWith(TEXT("Take from"))) return true;
                if (!PressMorningButton(Overlay,TEXT("LifeDress"))) return Fail(TEXT("take unowned chinos"));
                Next(EMorningStep::FittingWearChinos); break;
            case EMorningStep::FittingWearChinos:
                if (!Walker->HasHeldWardrobeProp(ReviewBottom) || !PressMorningButton(Overlay,TEXT("LifeDress")))
                    return Fail(TEXT("put on olive chinos"));
                Next(EMorningStep::FittingCheckChinos); break;
            case EMorningStep::FittingCheckChinos:
            {
                if (Age<3.65 || !DressButtonLabel().StartsWith(TEXT("Take off"))) return true;
                const UMaterialInstanceDynamic* Fabric=nullptr;
                const FName Section=!bWesternReview ? TEXT("bottom_denim") :
                    ExpectedGender==ERiverfrontGender::Female ? TEXT("denim_shorts") : TEXT("tailored_trousers");
                TInlineComponentArray<USkeletalMeshComponent*> Parts(Walker);
                for (auto* Part : Parts)
                {
                    const int32 Index=Part->GetMaterialIndex(Section);
                    if (Part->IsVisible() && Index!=INDEX_NONE && Part->IsMaterialSectionShown(Index,0))
                        Fabric=Cast<UMaterialInstanceDynamic>(Part->GetMaterial(Index));
                }
                const FName Parent=!bWesternReview ? TEXT("M_ChinoTwill") :
                    ExpectedGender==ERiverfrontGender::Female ? TEXT("M_ShortDenim") : TEXT("M_Blazer");
                FLinearColor Colour;
                if (Walker->GetWardrobeBottom()!=ReviewBottom || !Fabric || !Fabric->Parent ||
                    Fabric->Parent->GetFName()!=Parent ||
                    !Fabric->GetVectorParameterValue(FMaterialParameterInfo(TEXT("BaseColorFactor")),Colour) ||
                    !Colour.Equals(RiverfrontLife::FindItem(ReviewBottom)->Tint,.005f))
                    return Fail(TEXT("native bottom garment and dye"));
                if (!PressMorningButton(Overlay,TEXT("LifeTailoring")) || FittingView!=EFittingView::Trousers)
                    return Fail(TEXT("inspect trousers"));
                Next(EMorningStep::FittingWornOut); break;
            }
            case EMorningStep::FittingWornOut:
            case EMorningStep::FittingCheckout:
            {
                const bool bKeep=State->Step==EMorningStep::FittingWornOut;
                if (bKeep)
                {
#if WITH_EDITOR
                    if (GShaderCompilingManager && GShaderCompilingManager->IsCompiling()) return true;
#endif
                    if (Age<.6 || FScreenshotRequest::IsScreenshotRequested()) return true;
                    if (!State->Pictures.Contains(TEXT("sutra-chinos.png"))) { Shot(TEXT("sutra-chinos"),true); return true; }
                    if (!PressMorningButton(Overlay,TEXT("LifeBuyBank"))) return Fail(TEXT("buy the second garment from bank"));
                    if (bWesternReview)
                    {
                        State->InnerAction=0;
                        State->LastFrame=0.;
                        Next(EMorningStep::FittingFootwear);
                        break;
                    }
                    if (!PressMorningButton(Overlay,TEXT("LifeKeepOutfit")) || IsShowingMenu() || Walker->GetWardrobeOutfit()!=ReviewTop)
                        return Fail(TEXT("wear out purchased outfit"));
                }
                else
                {
                    if (!State->bTestedPutBack)
                    {
                        if (!PressMorningButton(Overlay,FName(*(TEXT("LifeItem.")+ReviewTop.ToString())))) return Fail(TEXT("select tee to buy"));
                        State->bTestedPutBack=true;
                        return true;
                    }
                    if (!PressMorningButton(Overlay,TEXT("LifeBuyCash")) || !PressMorningButton(Overlay,TEXT("LifeClose")))
                        return Fail(TEXT("fitting room purchase"));
                }
                const auto* Saved=RiverfrontLife::Load(ProfileSlot);
                if (!Saved || Saved->CashRupees!=99250 || Saved->BankRupees!=(bKeep ? 498250 : 500000) || !Saved->OwnedItems.Contains(ReviewTop) ||
                    Saved->EquippedBottom!=(bKeep ? ReviewBottom : RiverfrontLife::StarterBottom) ||
                    Saved->EquippedOutfit!=(bKeep ? ReviewTop : FName(TEXT("cotton-sand"))) || !Saved->HeldWardrobeItem.IsNone())
                    return Fail(TEXT("purchase and chosen exit outfit"));
                UE_LOG(LogTemp,Display,TEXT("Sabarmati Sutra review passed: gender=%d walked through booth entrance, filters, mirror, staged shirt, tailoring, face, prepaid exit check, purchase, wear-out=%d."),int32(ExpectedGender),bKeep);
                FPlatformMisc::RequestExitWithStatus(false,0);
                return false;
            }
            case EMorningStep::FittingFootwear:
            {
                struct FAction { FName Button; FString LabelStart; };
                const FAction Actions[]={
                    {TEXT("LifeFilter.Gear"),{}},
                    {FName(*(TEXT("LifeItem.")+ReviewShoe.ToString())),{}},
                    {TEXT("LifeDress"),TEXT("Take off")},
                    {TEXT("LifeFilter.Layers"),TEXT("Take from")},
                    {TEXT("LifeItem.socks-navy-crew"),{}},
                    {TEXT("LifeDress"),TEXT("Take off")},
                    {TEXT("LifeDress"),TEXT("Take from")},
                    {TEXT("LifeDress"),TEXT("Put on")},
                    {TEXT("LifeBuyBank"),TEXT("Take off")},
                    {TEXT("LifeFilter.Gear"),{}},
                    {FName(*(TEXT("LifeItem.")+ReviewShoe.ToString())),{}},
                    {TEXT("LifeDress"),TEXT("Take from")},
                    {TEXT("LifeDress"),TEXT("Put on")},
                    {TEXT("LifeBuyBank"),TEXT("Take off")},
                    {TEXT("LifeTailoring"),{}},
                };
                if (State->InnerAction<UE_ARRAY_COUNT(Actions))
                {
                    const auto& Step=Actions[State->InnerAction];
                    if (Now-State->LastFrame<.25) return true;
                    if (!Step.LabelStart.IsEmpty() && !DressButtonLabel().StartsWith(Step.LabelStart)) return true;
                    if (auto Button=FindMorningControl(Overlay,Step.Button); Button && !Button->IsEnabled()) return true;
                    if (!PressMorningButton(Overlay,Step.Button))
                        return Fail(FString::Printf(TEXT("footwear action %d: %s"),State->InnerAction,*Step.Button.ToString()));
                    State->LastFrame=Now;
                    ++State->InnerAction;
                    return true;
                }
#if WITH_EDITOR
                if (GShaderCompilingManager && GShaderCompilingManager->IsCompiling()) return true;
#endif
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                if (!State->Pictures.Contains(TEXT("sutra-western-footwear.png")))
                {
                    if (FittingView!=EFittingView::Feet) return Fail(TEXT("inspect new footwear"));
                    const FName Shoe=ExpectedGender==ERiverfrontGender::Female ? TEXT("court_shoe_l") : TEXT("zip_boot_l");
                    TInlineComponentArray<USkeletalMeshComponent*> Parts(Walker);
                    bool bVisible=false;
                    for (auto* Part : Parts)
                    {
                        const int32 ShoeSlot=Part->GetMaterialIndex(Shoe), SockSlot=Part->GetMaterialIndex(TEXT("crew_sock_l"));
                        if (ShoeSlot!=INDEX_NONE && SockSlot!=INDEX_NONE && Part->IsVisible())
                            bVisible=Part->IsMaterialSectionShown(ShoeSlot,0) && Part->IsMaterialSectionShown(SockSlot,0);
                    }
                    if (!bVisible) return Fail(TEXT("new shoe and crew sock sections"));
                    Shot(TEXT("sutra-western-footwear"),true);
                    return true;
                }
                if (!State->Pictures.Contains(TEXT("sutra-western-outfit.png")))
                {
                    if (FittingView!=EFittingView::Full && !PressMorningButton(Overlay,TEXT("LifeTailoring")))
                        return Fail(TEXT("return to full outfit"));
                    Shot(TEXT("sutra-western-outfit"),true);
                    return true;
                }
                if (!PressMorningButton(Overlay,TEXT("LifeKeepOutfit")) || IsShowingMenu())
                    return Fail(TEXT("keep Western outfit"));
                const auto* Saved=RiverfrontLife::Load(ProfileSlot);
                const FName CrewSocks(TEXT("socks-navy-crew"));
                const int32 BankSpent=RiverfrontLife::FindItem(ReviewBottom)->PriceRupees+RiverfrontLife::FindItem(ReviewShoe)->PriceRupees+
                    RiverfrontLife::FindItem(CrewSocks)->PriceRupees;
                if (!Saved || Saved->EquippedOutfit!=ReviewTop || Saved->EquippedBottom!=ReviewBottom ||
                    Saved->EquippedShoes!=ReviewShoe || Saved->EquippedSocks!=CrewSocks || !Saved->HeldWardrobeItem.IsNone() ||
                    Saved->CashRupees!=100000-RiverfrontLife::FindItem(ReviewTop)->PriceRupees || Saved->BankRupees!=500000-BankSpent)
                    return Fail(TEXT("saved Western items, cash and bank balance"));
                UE_LOG(LogTemp,Display,TEXT("Sabarmati Western fitting passed: gender=%d top=%s bottom=%s shoes=%s socks=%s"),
                    int32(ExpectedGender),*ReviewTop.ToString(),*ReviewBottom.ToString(),*ReviewShoe.ToString(),*CrewSocks.ToString());
                FPlatformMisc::RequestExitWithStatus(false,0);
                return false;
            }
            case EMorningStep::HudControls:
                if (GetWorld()->GetGameViewport()->ViewModeIndex != State->StartingViewMode)
                    return Fail(TEXT("F1 controls shortcut changed the scene renderer"));
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                if (!ControlsVisible() && MapVisible() && !State->Pictures.Contains(TEXT("01-controls.png")))
                {
                    GameKey(EKeys::F1);
                    GameKey(EKeys::M);
                    return true;
                }
                if (!State->Pictures.Contains(TEXT("01-controls.png")))
                {
                    if (!ControlsVisible() || MapVisible()) return Fail(TEXT("HUD help and minimap key bindings"));
                    Shot(TEXT("01-controls")); return true;
                }
                if (ControlsVisible() && !MapVisible())
                {
                    GameKey(EKeys::F1);
                    GameKey(EKeys::M);
                    return true;
                }
                if (ControlsVisible() || !MapVisible()) return Fail(TEXT("restoring HUD controls"));
                State->Results += TEXT("map_and_controls_toggled=1\n");
                WalkAgain();
                break;
            case EMorningStep::Walk:
            {
                const FVector Here = Walker->GetActorLocation();
                const FVector Goal = State->Route[State->NextLeg];
                const FVector Delta = Goal - Here;
                const double StepDistance = FVector::Dist2D(Here,State->LastWalk);
                if (StepDistance > 250.) return Fail(TEXT("unexpected displacement during walk"));
                State->WalkCm += StepDistance;
                State->LastWalk = Here;
                if (State->LastFrame > 0) State->WalkFrames.Add((Now-State->LastFrame)*1000.);
                State->LastFrame=Now;
                if (Delta.Size2D() > 24.)
                {
                    SetControlRotation(FRotator(-8.,Delta.Rotation().Yaw,0.));
                    Walker->AddMovementInput(Delta.GetSafeNormal2D(),1.f,true);
                    return true;
                }
                if (FMath::Abs(Delta.Z) > 112.) return Fail(TEXT("route height differs from the walkable surface"));
                Walker->GetCharacterMovement()->StopMovementImmediately();
                const int32 Reached=State->NextLeg++;
                State->Results += FString::Printf(TEXT("route_%d=%s\n"),Reached,*Here.ToString());
                if (!State->bDeliveryWalk && Reached == 1)
                {
                    InteractWithPlace();
                    Next(EMorningStep::Wardrobe);
                }
                else if (State->NextLeg == State->Route.Num())
                {
                    InteractWithPlace();
                    Next(State->bDeliveryWalk ? EMorningStep::Paid : EMorningStep::Store);
                }
                else
                {
                    if (!State->bDeliveryWalk && FVector::Dist2D(Goal,FRiverfrontFirstMorningWorld::StreetPoint())<35.) Shot(TEXT("03-apartment-street"));
                    WalkAgain();
                }
                break;
            }
            case EMorningStep::Wardrobe:
                if (const FString ViewError=VerifyFittingView(TEXT("wardrobe")); !ViewError.IsEmpty()) return Fail(ViewError);
                if (!IsShowingMenu() || !MorningBalanceVisible(Overlay,TEXT("₹1,00,000"),TEXT("₹5,00,000"))) return Fail(TEXT("visible initial wallet balances"));
                if (bGenderReview)
                {
                    if (!PressMorningButton(Overlay,TEXT("LifeGenderMale"))) return Fail(TEXT("wardrobe male selector"));
                    Next(EMorningStep::WardrobeMale);
                    break;
                }
                if (!PressMorningButton(Overlay,TEXT("LifeTone.warm"))) return Fail(TEXT("wardrobe skin-tone control"));
                Next(EMorningStep::HairChoice);
                break;
            case EMorningStep::WardrobeMale:
            case EMorningStep::WardrobeFemale:
            {
                const bool bMale = State->Step == EMorningStep::WardrobeMale;
                const auto Gender = bMale ? ERiverfrontGender::Male : ERiverfrontGender::Female;
                const auto* Saved = RiverfrontLife::Load(ProfileSlot);
                if (!Saved || Saved->AvatarGender != Gender || !WearingResidentBody(*Walker,Gender)
                    || Saved->CashRupees != 100000 || Saved->BankRupees != 500000
                    || Saved->EquippedOutfit != TEXT("cotton-sand") || (Saved->OwnedItems.Num()!=6 || !Saved->OwnedItems.Contains(RiverfrontLife::StarterBottom)))
                    return Fail(TEXT("wardrobe body, wallet or ownership after avatar change"));
                if (Age < .6) return true;
                const TCHAR* Picture = bMale ? TEXT("02-gender-male") : TEXT("02-gender-female");
                if (!State->Pictures.Contains(FString(Picture) + TEXT(".png"))) { Shot(Picture,true); return true; }
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                if (bMale)
                {
                    if (bClosetReview)
                    {
                        if (!PressMorningButton(Overlay,TEXT("LifeItem.shirt-indigo"))) return Fail(TEXT("male preview"));
                        Next(EMorningStep::CancelWhileDressing); break;
                    }
                    if (!PressMorningButton(Overlay,TEXT("LifeGenderFemale"))) return Fail(TEXT("wardrobe female selector"));
                    Next(EMorningStep::WardrobeFemale);
                }
                else
                {
                    State->Results += TEXT("wardrobe_male_and_female=1\n");
                    if (bClosetReview)
                    {
                        if (!FindMorningControl(Overlay,TEXT("LifeItem.watch")) || !PressMorningButton(Overlay,TEXT("LifeItem.kurta")))
                            return Fail(TEXT("full home catalogue"));
                        Next(EMorningStep::ChangingBase); break;
                    }
                    if (!PressMorningButton(Overlay,TEXT("LifeTone.warm"))) return Fail(TEXT("wardrobe skin-tone control"));
                    Next(EMorningStep::HairChoice);
                }
                break;
            }
            case EMorningStep::CancelWhileDressing:
                if (Walker->GetWardrobeOutfit()!=TEXT("cotton-sand") || Walker->FindComponentByClass<UPoseableMeshComponent>()
                    || !PressMorningButton(Overlay,TEXT("LifeClose")) || Walker->GetWardrobeOutfit()!=TEXT("cotton-sand"))
                    return Fail(TEXT("browsing did not undress the resident"));
                InteractWithPlace();
                if (!PressMorningButton(Overlay,TEXT("LifeGenderFemale"))) return Fail(TEXT("female wardrobe selector"));
                Next(EMorningStep::WardrobeFemale); break;
            case EMorningStep::ChangingBase:
            {
                const auto* Saved=RiverfrontLife::Load(ProfileSlot);
                if (Walker->GetWardrobeOutfit()!=TEXT("cotton-sand") || !Saved || Saved->OwnedItems.Contains(TEXT("kurta")) ||
                    Saved->EquippedOutfit!=TEXT("cotton-sand") || !PressMorningButton(Overlay,TEXT("LifeClose")))
                    return Fail(TEXT("unowned kurta preview"));
                if (!Walker->TeleportTo(FRiverfrontFirstMorningWorld::ShopPoint(),FRotator::ZeroRotator)) return Fail(TEXT("shop placement"));
                InteractWithPlace();
                const FName Buttons[]={TEXT("LifeItem.shirt-indigo"),TEXT("LifeBuyCash"),TEXT("LifeItem.watch"),TEXT("LifeBuyCash")};
                for (FName Button:Buttons) if (!PressMorningButton(Overlay,Button)) return Fail(TEXT("Sutra purchase"));
                if (Walker->GetWardrobeOutfit()!=TEXT("cotton-sand") || Walker->HasWristwatchVisible()) return Fail(TEXT("purchase auto-equipped an item"));
                Next(EMorningStep::EquipShopWatch); break;
            }
            case EMorningStep::EquipShopWatch:
                if (!FinishWearing(TEXT("watch"))) return true;
                if (!PressMorningButton(Overlay,TEXT("LifeClose")) ||
                    !Walker->TeleportTo(FRiverfrontFirstMorningWorld::WardrobePoint(),FRotator::ZeroRotator)) return Fail(TEXT("wardrobe placement"));
                InteractWithPlace();
                if (!MirrorCapture.IsValid() || !Walker->HasWristwatchVisible()) return Fail(TEXT("mirror or worn watch"));
                {
                    const auto* Mesh=Walker->GetMesh();
                    auto* Denim=Mesh->GetMaterial(Mesh->GetMaterialIndex(TEXT("bottom_denim")));
                    if (!Denim || !Denim->GetVectorParameterValue(TEXT("BaseColorFactor"),State->DenimDye)) return Fail(TEXT("starting denim"));
                }
                State->IdleMirrorUpdates=MirrorUpdates;
                Next(EMorningStep::ChangingPreview); break;
            case EMorningStep::ChangingPreview:
                if (Age<.7) return true;
                if (MirrorUpdates!=State->IdleMirrorUpdates || !PressMorningButton(Overlay,TEXT("LifeItem.shirt-indigo"))
                    || Walker->GetWardrobeOutfit()!=TEXT("cotton-sand")) return Fail(TEXT("selection changed mirror or garment"));
                Next(EMorningStep::PressWear); break;
            case EMorningStep::PressWear:
                if (!DressButtonLabel().StartsWith(TEXT("Take off")) || !PressMorningButton(Overlay,TEXT("LifeDress")))
                    return Fail(TEXT("missing separate removal action"));
                Next(EMorningStep::Removed); break;
            case EMorningStep::Removed:
            {
                const auto* Saved=RiverfrontLife::Load(ProfileSlot);
                if (!Saved) return Fail(TEXT("missing removal save"));
                if (!State->bTestedCancel && Age>.25)
                {
                    const FKeyEvent Escape(EKeys::Escape,FModifierKeysState(),uint32(0),false,27,27);
                    if (!FSlateApplication::Get().ProcessKeyDownEvent(Escape) || IsShowingMenu()
                        || Walker->GetWardrobeOutfit()!=TEXT("cotton-sand")) return Fail(TEXT("cancel during removal"));
                    FSlateApplication::Get().ProcessKeyUpEvent(Escape);
                    State->bTestedCancel=true;
                    InteractWithPlace();
                    PressMorningButton(Overlay,TEXT("LifeItem.shirt-indigo"));
                    Next(EMorningStep::PressWear); break;
                }
                if (Saved->EquippedOutfit!=RiverfrontLife::BaseLayer) return true;
                if (!Saved->HeldWardrobeItem.IsNone() || Walker->GetWardrobeOutfit()!=RiverfrontLife::BaseLayer)
                    return Fail(TEXT("removed shirt was replaced"));
                const auto* Base=Walker->GetMesh()->GetSkeletalMeshAsset();
                if (!Base || Base->GetFName()!=TEXT("SK_FemaleFoundation") || Walker->GetMesh()->GetMaterialIndex(TEXT("top_teal_woven"))!=INDEX_NONE ||
                    Walker->GetMesh()->GetMaterialIndex(TEXT("foundation_knit"))==INDEX_NONE || !Walker->HasWristwatchVisible())
                    return Fail(TEXT("female uncovered torso, undergarment or retained watch"));
                if (!State->Pictures.Contains(TEXT("02-female-fit.png")))
                {
                    if (FittingView!=EFittingView::Tailoring)
                    {
                        if (!PressMorningButton(Overlay,TEXT("LifeTailoring")) || FittingView!=EFittingView::Tailoring)
                            return Fail(TEXT("inspect upper-body fit"));
                        return true;
                    }
                    Shot(TEXT("02-female-fit"),true); return true;
                }
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                if (FittingView!=EFittingView::Full)
                {
                    if (!PressMorningButton(Overlay,TEXT("LifeTailoring"))) return Fail(TEXT("restore full fitting view"));
                    return true;
                }
                if (!State->Pictures.Contains(TEXT("02-base-layer.png"))) { Shot(TEXT("02-base-layer"),true); return true; }
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                if (!PressMorningButton(Overlay,TEXT("LifeClose"))) return Fail(TEXT("close while in base layer"));
                InteractWithPlace();
                if (Walker->GetWardrobeOutfit()!=RiverfrontLife::BaseLayer || !PressMorningButton(Overlay,TEXT("LifeItem.shirt-indigo")))
                    return Fail(TEXT("base layer lost across reopen"));
                Next(EMorningStep::HeldItem); break;
            }
            case EMorningStep::HeldItem:
                if (DressButtonLabel()!=TEXT("Take from wardrobe") || !PressMorningButton(Overlay,TEXT("LifeDress")))
                    return Fail(TEXT("pick up from wardrobe"));
                Next(EMorningStep::PutOnItem); break;
            case EMorningStep::PutOnItem:
            {
                const auto* Saved=RiverfrontLife::Load(ProfileSlot);
                if (!Saved || Saved->HeldWardrobeItem!=TEXT("shirt-indigo") || Saved->EquippedOutfit!=RiverfrontLife::BaseLayer
                    || !Walker->HasHeldWardrobeProp(TEXT("shirt-indigo"))) return Fail(TEXT("item in hand before dressing"));
                if (!State->Pictures.Contains(TEXT("02-in-hand.png"))) { Shot(TEXT("02-in-hand"),true); return true; }
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                if (!State->bTestedPutBack)
                {
                    if (!PressMorningButton(Overlay,TEXT("LifePutBack")) || Walker->HasHeldWardrobeProp(TEXT("shirt-indigo")))
                        return Fail(TEXT("return held item to shelf"));
                    State->bTestedPutBack=true;
                    Next(EMorningStep::HeldItem); break;
                }
                if (!PressMorningButton(Overlay,TEXT("LifeClose")) || !Walker->HasHeldWardrobeProp(TEXT("shirt-indigo")))
                    return Fail(TEXT("held item lost on exit"));
                InteractWithPlace();
                if (!DressButtonLabel().StartsWith(TEXT("Put on")) || !PressMorningButton(Overlay,TEXT("LifeDress")))
                    return Fail(TEXT("put on held top after reopening"));
                Next(EMorningStep::ConfirmOwned); break;
            }
            case EMorningStep::ConfirmOwned:
            {
                const auto* Saved=RiverfrontLife::Load(ProfileSlot);
                if (!Saved || Saved->EquippedOutfit!=TEXT("shirt-indigo")) return true;
                const auto* Body=Walker->GetMesh();
                auto* Denim=Body->GetMaterial(Body->GetMaterialIndex(TEXT("bottom_denim")));
                FLinearColor Dye;
                if (!Saved->HeldWardrobeItem.IsNone() || Walker->HasHeldWardrobeProp(TEXT("shirt-indigo")) || !Walker->HasWristwatchVisible()
                    || Saved->EquippedAccessory!=TEXT("watch") || Saved->CashRupees!=96950 || Saved->BankRupees!=500000
                    || !Denim || !Denim->GetVectorParameterValue(TEXT("BaseColorFactor"),Dye) || !Dye.Equals(State->DenimDye))
                    return Fail(TEXT("hand, denim, watch or balance after dressing"));
                if (!State->Pictures.Contains(TEXT("03-indigo-mirror.png"))) { Shot(TEXT("03-indigo-mirror"),true); return true; }
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                // Keep Slate painting just as it does during a fitting gesture, in both timing windows.
                Overlay->RegisterActiveTimer(0.f,FWidgetActiveTimerDelegate::CreateLambda([State](double,float)
                {
                    return State->Step==EMorningStep::MirrorIdlePerf || State->Step==EMorningStep::MirrorActivePerf
                        ? EActiveTimerReturnType::Continue : EActiveTimerReturnType::Stop;
                }));
                Next(EMorningStep::MirrorIdlePerf);
                break;
            }
            case EMorningStep::MirrorIdlePerf:
            case EMorningStep::MirrorActivePerf:
            {
                // Same camera, clothing, paused world and scene for both windows. Avoid profile I/O.
                const bool bActive=State->Step==EMorningStep::MirrorActivePerf;
                if (bActive && Now-State->LastMirrorRequest>=1./30.)
                {
                    RefreshWardrobeMirror();
                    State->LastMirrorRequest=Now;
                }
                if (Age>.6 && State->PhaseFrameAt>0.) State->MirrorFrameTimes.Add((Now-State->PhaseFrameAt)*1000.);
                State->PhaseFrameAt=Now;
                if (Age<3.6) return true;
                auto& Frames=State->MirrorFrameTimes;
                if (Frames.Num()<15) return Fail(TEXT("insufficient mirror timing samples"));
                Frames.Sort();
                UE_LOG(LogTemp,Display,TEXT("Sabarmati mirror fixed scene %s samples=%d median=%.2f ms p95=%.2f ms"),
                    bActive?TEXT("refresh"):TEXT("idle"),Frames.Num(),Frames[Frames.Num()/2],Frames[FMath::CeilToInt(Frames.Num()*.95)-1]);
                Frames.Reset();
                if (!bActive) { Next(EMorningStep::MirrorActivePerf); break; }
                if (!PressMorningButton(Overlay,TEXT("LifeItem.denim-dark")) ||
                    !PressMorningButton(Overlay,TEXT("LifeTailoring")) || FittingView!=EFittingView::Trousers ||
                    !PressMorningButton(Overlay,TEXT("LifeDress"))) return Fail(TEXT("start jeans removal in fitting view"));
                Next(EMorningStep::CancelBottom); break;
            }
            case EMorningStep::CancelBottom:
            {
                if (Age<.85) return true;
                if (Walker->GetComponentsByTag(UPoseableMeshComponent::StaticClass(),TEXT("WardrobeMovingJeans")).IsEmpty() ||
                    !PressMorningButton(Overlay,TEXT("LifeClose"))) return Fail(TEXT("close during jeans removal"));
                auto* Saved=RiverfrontLife::Load(ProfileSlot);
                auto* Body=Walker->GetMesh();
                if (!Saved || Saved->EquippedBottom!=RiverfrontLife::StarterBottom || !Saved->HeldWardrobeItem.IsNone() ||
                    !Body->IsMaterialSectionShown(Body->GetMaterialIndex(TEXT("bottom_denim")),0) ||
                    !Walker->GetComponentsByTag(UPoseableMeshComponent::StaticClass(),TEXT("WardrobeMovingJeans")).IsEmpty())
                    return Fail(TEXT("cancel restores worn denim and removes temporary garment"));
                InteractWithPlace();
                if (!PressMorningButton(Overlay,TEXT("LifeItem.denim-dark")) || !PressMorningButton(Overlay,TEXT("LifeTailoring")) ||
                    !PressMorningButton(Overlay,TEXT("LifeDress"))) return Fail(TEXT("retry jeans removal"));
                Next(EMorningStep::RemoveBottom); break;
            }
            case EMorningStep::RemoveBottom:
            {
                for (auto* Garment : Walker->GetComponentsByTag(UPoseableMeshComponent::StaticClass(),TEXT("WardrobeMovingJeans")))
                {
                    const auto* Mesh=CastChecked<UPoseableMeshComponent>(Garment);
                    if (auto* Pose=Walker->FindComponentByClass<UPoseableMeshComponent>(); Pose && Pose!=Mesh)
                    {
                        ++State->JeansPoseSamples;
                        for (int32 Side=0;Side<2;++Side)
                        {
                            const FName Foot=Side ? TEXT("Footr") : TEXT("Footl");
                            const double Lift=Pose->GetSocketLocation(Foot).Z-Walker->GetMesh()->GetSocketLocation(Foot).Z;
                            if (Lift>State->JeansFootLift[Side])
                            {
                                State->JeansFootLift[Side]=Lift;
                                State->JeansPeakTime[Side]=Age;
                            }
                        }
                    }
                    if (Mesh->GetRelativeScale3D().Z<.68 && Mesh->GetRelativeScale3D().Z>.24 &&
                        !State->Pictures.Contains(TEXT("05-lower-waistband.png"))) Shot(TEXT("05-lower-waistband"),true);
                }
                if (Walker->GetWardrobeBottom()!=RiverfrontLife::Underwear) return true;
                if (!State->Pictures.Contains(TEXT("05-lower-waistband.png")) || Walker->GetMesh()->IsMaterialSectionShown(
                    Walker->GetMesh()->GetMaterialIndex(TEXT("bottom_denim")),0)) return Fail(TEXT("continuous denim travel and empty bottom"));
                UE_LOG(LogTemp,Display,TEXT("Sabarmati denim steps samples=%d left=%.1f cm at %.2f s right=%.1f cm at %.2f s"),
                    State->JeansPoseSamples,State->JeansFootLift[0],State->JeansPeakTime[0],State->JeansFootLift[1],State->JeansPeakTime[1]);
                if (State->JeansFootLift[0]<10. || State->JeansFootLift[1]<10. || State->JeansPeakTime[1]-State->JeansPeakTime[0]<.2)
                    return Fail(TEXT("step out one foot at a time"));
                if (Walker->GetWardrobeOutfit()!=TEXT("shirt-indigo") || !Walker->HasWristwatchVisible()) return Fail(TEXT("separate waist slot"));
                Next(EMorningStep::CheckBottom); break;
            }
            case EMorningStep::CheckBottom:
            {
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                if (!State->Pictures.Contains(TEXT("05-female-lower.png"))) { Shot(TEXT("05-female-lower"),true); return true; }
                if (!PressMorningButton(Overlay,TEXT("LifeItem.sports-bra"))) return Fail(TEXT("select sports bra in wardrobe"));
                Next(EMorningStep::CheckCover); break;
            }
            case EMorningStep::CheckCover:
            {
                const auto Button=FindMorningControl(Overlay,TEXT("LifeDress"));
                if (!Button || Button->IsEnabled() || !DressButtonLabel().Contains(TEXT("Indigo")))
                    return Fail(TEXT("sports bra covered by shirt: ")+DressButtonLabel());
                Next(EMorningStep::InnerLayers); break;
            }
            case EMorningStep::InnerLayers:
            {
                using EAction=RiverfrontLife::EDressingAction;
                struct FLayerAction { FName Item; EAction Action; FName URiverfrontLocalProfile::*Worn; };
                using P=URiverfrontLocalProfile;
                const FLayerAction Actions[]={
                    {TEXT("shirt-indigo"),EAction::TakeOff,&P::EquippedOutfit},
                    {RiverfrontLife::SportsBra,EAction::TakeOff,&P::EquippedInnerTop},
                    {RiverfrontLife::Briefs,EAction::TakeOff,&P::EquippedInnerBottom},
                    {RiverfrontLife::StreetShoes,EAction::TakeOff,&P::EquippedShoes},
                    {RiverfrontLife::CottonSocks,EAction::TakeOff,&P::EquippedSocks},
                    {RiverfrontLife::CottonSocks,EAction::Take,&P::EquippedSocks},
                    {RiverfrontLife::CottonSocks,EAction::PutOn,&P::EquippedSocks},
                    {RiverfrontLife::StreetShoes,EAction::Take,&P::EquippedShoes},
                    {RiverfrontLife::StreetShoes,EAction::PutOn,&P::EquippedShoes},
                    {RiverfrontLife::Briefs,EAction::Take,&P::EquippedInnerBottom},
                    {RiverfrontLife::Briefs,EAction::PutOn,&P::EquippedInnerBottom},
                    {TEXT("shirt-indigo"),EAction::Take,&P::EquippedOutfit},
                    {TEXT("shirt-indigo"),EAction::PutOn,&P::EquippedOutfit},
                    {TEXT("shirt-indigo"),EAction::TakeOff,&P::EquippedOutfit},
                    {RiverfrontLife::SportsBra,EAction::Take,&P::EquippedInnerTop},
                    {RiverfrontLife::SportsBra,EAction::PutOn,&P::EquippedInnerTop},
                    {TEXT("shirt-indigo"),EAction::Take,&P::EquippedOutfit},
                    {TEXT("shirt-indigo"),EAction::PutOn,&P::EquippedOutfit}
                };
                if (State->InnerAction<UE_ARRAY_COUNT(Actions))
                {
                    const auto& Action=Actions[State->InnerAction];
                    if (!State->bInnerSelected)
                    {
                        if (FScreenshotRequest::IsScreenshotRequested()) return true;
                        if (State->InnerAction==3)
                        {
                            if (!PressMorningButton(Overlay,TEXT("LifeGenderMale"))) return Fail(TEXT("change uncovered preset"));
                            bool bMaleSkin=false;
                            TInlineComponentArray<USkeletalMeshComponent*> Meshes(Walker);
                            for (auto* Part : Meshes)
                            {
                                const int32 Slot=Part->GetMaterialIndex(TEXT("bare_lower_skin"));
                                if (Slot!=INDEX_NONE && Part->IsVisible() && Part->GetSkeletalMeshAsset()->GetFName()==TEXT("SK_MaleLowerBody"))
                                    bMaleSkin=Part->IsMaterialSectionShown(Slot,0);
                            }
                            if (!bMaleSkin || !PressMorningButton(Overlay,TEXT("LifeGenderFemale")))
                                return Fail(TEXT("uncovered geometry on both presets"));
                        }
                        if (!PressMorningButton(Overlay,FName(*(TEXT("LifeItem.")+Action.Item.ToString()))))
                            return Fail(TEXT("select dressing item ")+Action.Item.ToString());
                        if (Action.Item==RiverfrontLife::CottonSocks && Action.Action==EAction::TakeOff)
                            if (!PressMorningButton(Overlay,TEXT("LifeTailoring")) || FittingView!=EFittingView::Feet) return Fail(TEXT("inspect feet"));
                        State->bInnerSelected=true;
                        return true;
                    }
                    if (!State->bInnerActionStarted)
                    {
                        if (!PressMorningButton(Overlay,TEXT("LifeDress"))) return Fail(TEXT("start innerwear dressing action ")+DressButtonLabel());
                        State->bInnerActionStarted=true;
                        return true;
                    }
                    auto* Saved=RiverfrontLife::Load(ProfileSlot);
                    if (!Saved) return Fail(TEXT("layered fitting save"));
                    if (Action.Action==EAction::Take)
                    {
                        if (Saved->HeldWardrobeItem!=Action.Item || !Walker->HasHeldWardrobeProp(Action.Item))
                            return Fail(TEXT("held layer missing ")+Action.Item.ToString());
                    }
                    else if (((Saved->*Action.Worn)==Action.Item)!=(Action.Action==EAction::PutOn)) return true;
                    auto* Body=Walker->GetMesh();
                    if (Saved->EquippedOutfit==RiverfrontLife::BaseLayer)
                    {
                        const int32 Knit=Body->GetMaterialIndex(TEXT("foundation_knit")),Skin=Body->GetMaterialIndex(TEXT("skin"));
                        if (Knit==INDEX_NONE || Skin==INDEX_NONE || (Body->GetMaterial(Knit)==Body->GetMaterial(Skin))!=Saved->EquippedInnerTop.IsNone())
                            return Fail(TEXT("torso skin and bra disagree with wardrobe"));
                    }
                    if (Action.Item==RiverfrontLife::Briefs && Action.Action!=EAction::Take)
                    {
                        bool bFound=false;
                        TInlineComponentArray<USkeletalMeshComponent*> Meshes(Walker);
                        for (auto* Part : Meshes)
                        {
                            const int32 Skin=Part->GetMaterialIndex(TEXT("bare_lower_skin")),Brief=Part->GetMaterialIndex(TEXT("underwear_knit"));
                            if (Skin==INDEX_NONE || Brief==INDEX_NONE || !Part->IsVisible()) continue;
                            bFound=Part->IsMaterialSectionShown(Skin,0)==Saved->EquippedInnerBottom.IsNone() &&
                                Part->IsMaterialSectionShown(Brief,0)!=Saved->EquippedInnerBottom.IsNone();
                        }
                        if (!bFound) return Fail(TEXT("lower skin or briefs disagree with wardrobe"));
                        if (Action.Action==EAction::TakeOff)
                        {
                            if (!PressMorningButton(Overlay,TEXT("LifeClose"))) return Fail(TEXT("leave fitting on skin layer"));
                            InteractWithPlace();
                            if (Saved->EquippedInnerTop.IsNone() && Saved->EquippedInnerBottom.IsNone()) Shot(TEXT("06-skin-layer"),true);
                            else return Fail(TEXT("both layers removed"));
                        }
                    }
                    if (Action.Item==RiverfrontLife::CottonSocks && Action.Action!=EAction::Take)
                    {
                        TInlineComponentArray<USkeletalMeshComponent*> Parts(Walker);
                        bool bChecked=false;
                        for (auto* Part : Parts)
                        {
                            if (!Part->IsVisible() || Part->GetMaterialIndex(TEXT("foot_skin_l"))==INDEX_NONE) continue;
                            for (FName Side : {FName(TEXT("l")),FName(TEXT("r"))})
                            {
                                const FName Skin(*(TEXT("foot_skin_")+Side.ToString())),Sock(*(TEXT("cotton_sock_")+Side.ToString()));
                                if (Part->IsMaterialSectionShown(Part->GetMaterialIndex(Skin),0)!=Saved->EquippedSocks.IsNone() ||
                                    Part->IsMaterialSectionShown(Part->GetMaterialIndex(Sock),0)==Saved->EquippedSocks.IsNone()) return Fail(TEXT("foot layer state"));
                            }
                            bChecked=true;
                        }
                        if (!bChecked) return Fail(TEXT("feet missing"));
                        Shot(Action.Action==EAction::TakeOff ? TEXT("06-bare-feet") : TEXT("06-cotton-socks"),true);
                    }
                    if (Action.Item==TEXT("shirt-indigo") && Action.Action==EAction::TakeOff && State->InnerAction>0 && !Saved->EquippedInnerTop.IsNone())
                        return Fail(TEXT("shirt silently restored a bra"));
                    ++State->InnerAction;
                    State->bInnerSelected=false;
                    State->bInnerActionStarted=false;
                    return true;
                }
                UE_LOG(LogTemp,Display,TEXT("Sabarmati innerwear review: 18 wardrobe actions, torso, legs and feet removed and re-dressed to skin, covered action blocked, shirt worn over skin."));
                if (!PressMorningButton(Overlay,TEXT("LifeClose"))) return Fail(TEXT("leave in boxer briefs"));
                InteractWithPlace();
                if (!PressMorningButton(Overlay,TEXT("LifeGenderMale")) || Walker->GetWardrobeBottom()!=RiverfrontLife::Underwear)
                    return Fail(TEXT("male lower foundation after reload"));
                if (!PressMorningButton(Overlay,TEXT("LifeItem.denim-dark")) || !PressMorningButton(Overlay,TEXT("LifeDress")) ||
                    !Walker->HasHeldWardrobeProp(TEXT("denim-dark")) || !PressMorningButton(Overlay,TEXT("LifePutBack")) ||
                    !PressMorningButton(Overlay,TEXT("LifeClose"))) return Fail(TEXT("take and return jeans"));
                if (!Walker->TeleportTo(FRiverfrontFirstMorningWorld::ShopPoint(),FRotator::ZeroRotator)) return Fail(TEXT("return to Sutra"));
                InteractWithPlace();
                for (FName Button : {FName(TEXT("LifeItem.kurta")),FName(TEXT("LifeBuyCash")),FName(TEXT("LifeItem.denim-washed")),FName(TEXT("LifeBuyCash")),FName(TEXT("LifeDress"))})
                    if (!PressMorningButton(Overlay,Button)) return Fail(TEXT("buy and take stonewashed denim at Sutra"));
                if (!Walker->HasHeldWardrobeProp(TEXT("denim-washed")) || !PressMorningButton(Overlay,TEXT("LifeClose")))
                    return Fail(TEXT("carry purchased jeans"));
                if (!Walker->TeleportTo(FRiverfrontFirstMorningWorld::WardrobePoint(),FRotator::ZeroRotator)) return Fail(TEXT("return home with jeans"));
                InteractWithPlace();
                if (!DressButtonLabel().StartsWith(TEXT("Put on")) || !PressMorningButton(Overlay,TEXT("LifeDress")))
                    return Fail(TEXT("step into held jeans"));
                Next(EMorningStep::WearBottom); break;
            }
            case EMorningStep::WearBottom:
            {
                if (!State->Pictures.Contains(TEXT("05-step-into-jeans.png")))
                {
                    auto* Pose=Walker->FindComponentByClass<UPoseableMeshComponent>();
                    if (Pose && Pose->GetSocketLocation(TEXT("Footr")).Z-Walker->GetMesh()->GetSocketLocation(TEXT("Footr")).Z>15.)
                        Shot(TEXT("05-step-into-jeans"),true);
                }
                if (Walker->GetWardrobeBottom()!=TEXT("denim-washed")) return true;
                auto* Saved=RiverfrontLife::Load(ProfileSlot);
                auto* Body=Walker->GetMesh();
                const auto Denim=Body->GetMaterialIndex(TEXT("bottom_denim"));
                FLinearColor Dye;
                if (!State->Pictures.Contains(TEXT("05-step-into-jeans.png")) || !Saved || Saved->EquippedBottom!=TEXT("denim-washed") || !Saved->HeldWardrobeItem.IsNone() ||
                    Saved->EquippedOutfit!=TEXT("shirt-indigo") || !Walker->HasWristwatchVisible() ||
                    Denim==INDEX_NONE || !Body->IsMaterialSectionShown(Denim,0) ||
                    !Body->GetMaterial(Denim)->GetVectorParameterValue(TEXT("BaseColorFactor"),Dye) || Dye.Equals(State->DenimDye,.01))
                    return Fail(TEXT("stonewashed denim persists with original top and watch"));
                if (!State->Pictures.Contains(TEXT("05-washed-jeans.png"))) { Shot(TEXT("05-washed-jeans"),true); return true; }
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                if (!PressMorningButton(Overlay,TEXT("LifeClose"))) return Fail(TEXT("leave wearing denim"));
                if (!Walker->TeleportTo(FRiverfrontFirstMorningWorld::WardrobePoint(),FRotator::ZeroRotator)) return Fail(TEXT("return to mirror"));
                InteractWithPlace();
                if (!PressMorningButton(Overlay,TEXT("LifePortrait")) || LifeCamera->GetCameraComponent()->FieldOfView>50.
                    || !PressMorningButton(Overlay,TEXT("LifePortrait")) || FittingView!=EFittingView::Full)
                    return Fail(TEXT("inspect face and return to mirror"));
                if (!PressMorningButton(Overlay,TEXT("LifeItem.kurta"))) return Fail(TEXT("preview owned pullover"));
                Next(EMorningStep::WearPullover); break;
            }
            case EMorningStep::WearPullover:
                if (DressButtonLabel().StartsWith(TEXT("Take from")) && !State->Pictures.Contains(TEXT("03-male-fit.png")))
                {
                    const auto* Base=Walker->GetMesh()->GetSkeletalMeshAsset();
                    if (!Base || Base->GetFName()!=TEXT("SK_MaleFoundation") || Walker->GetMesh()->GetMaterialIndex(TEXT("top_teal_woven"))!=INDEX_NONE ||
                        Walker->GetMesh()->GetMaterialIndex(TEXT("foundation_knit"))!=INDEX_NONE || !Walker->HasWristwatchVisible())
                        return Fail(TEXT("male uncovered torso or retained watch"));
                    if (FittingView!=EFittingView::Tailoring)
                    {
                        if (!PressMorningButton(Overlay,TEXT("LifeTailoring"))) return Fail(TEXT("male fit view"));
                        return true;
                    }
                    Shot(TEXT("03-male-fit"),true); return true;
                }
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                if (FittingView!=EFittingView::Full)
                {
                    if (!PressMorningButton(Overlay,TEXT("LifeTailoring"))) return Fail(TEXT("return to mirror"));
                    return true;
                }
                if (!DressButtonLabel().StartsWith(TEXT("Put on")))
                {
                    PressMorningButton(Overlay,TEXT("LifeDress"));
                    return true;
                }
                if (!Walker->HasHeldWardrobeProp(TEXT("kurta")) || !PressMorningButton(Overlay,TEXT("LifeDress"))) return Fail(TEXT("start pullover gesture"));
                Next(EMorningStep::FinishPullover); break;
            case EMorningStep::FinishPullover:
            {
                if (auto* Pose=Walker->FindComponentByClass<UPoseableMeshComponent>(); Pose && !State->Pictures.Contains(TEXT("04-pullover.png")))
                    if (Pose->GetSocketLocation(TEXT("Handl")).Z>Pose->GetSocketLocation(TEXT("Shoulderl")).Z &&
                        Pose->GetSocketLocation(TEXT("Handr")).Z>Pose->GetSocketLocation(TEXT("Shoulderr")).Z)
                        Shot(TEXT("04-pullover"),true);
                const auto* Saved=RiverfrontLife::Load(ProfileSlot);
                if (!Saved || Saved->EquippedOutfit!=TEXT("kurta")) return true;
                if (!State->Pictures.Contains(TEXT("04-pullover.png")) || Saved->EquippedAccessory!=TEXT("watch")
                    || !Walker->HasWristwatchVisible() || !WearingResidentBody(*Walker,ERiverfrontGender::Male,true)
                    || !PressMorningButton(Overlay,TEXT("LifeClose"))) return Fail(TEXT("pullover gesture, body or retained watch"));
                if (!Walker->TeleportTo(FRiverfrontFirstMorningWorld::Bedside(),FRotator::ZeroRotator)
                    || !CanRestAtBed()) return Fail(TEXT("bedside action"));
                Next(EMorningStep::BedsideInput); break;
            }
            case EMorningStep::BedsideInput:
            {
                if (HomeScene!=EHomeScene::BedRest)
                {
                    if (Age>3.) return Fail(TEXT("repeat sleep input"));
                    if (Overlay) PressMorningButton(Overlay,TEXT("BedSleep"));
                    else GameKey(EKeys::E);
                    return true;
                }
                if (Age>15.) return Fail(TEXT("repeat sleep approach"));
                if (RestProgress<1.98f) return true;
                if (!Walker->IsSeatedInPlace()) return Fail(TEXT("repeat sleep pose"));
                Shot(TEXT("08-male-sleep"));
                Next(EMorningStep::RestAgain); break;
            }
            case EMorningStep::RestAgain:
                if (HomeScene==EHomeScene::BedRest || (GetViewTarget()!=Walker && Age<7.)) return true;
                if (Walker->IsLyingOnBed() || GetViewTarget()!=Walker || !Walker->GetCharacterMovement()->IsMovingOnGround())
                    return Fail(TEXT("bedside control after second wake"));
                UE_LOG(LogTemp,Display,TEXT("Sabarmati wardrobe review passed: browse and buy without equipping, remove, cancel, persist base layer, hold, put back, reopen, wear, retain top and watch, remove jeans one foot at a time, carry and wear purchased denim, pullover and bedside rest."));
                FPlatformMisc::RequestExitWithStatus(false,0); return false;
            case EMorningStep::HairChoice:
            {
                if (!Walker->SupportsPublicHaircut())
                {
                    const auto* Model=Walker->GetMesh()->GetSkeletalMeshAsset();
                    if (FPlatformProperties::RequiresCookedData() || !Model || !Model->GetPathName().StartsWith(TEXT("/Game/Sabarmati/Avatar/")))
                        return Fail(TEXT("public haircut assets unavailable"));
                    State->Results+=TEXT("haircut_review=optional_private_mesh_skipped\n");
                    Next(EMorningStep::Tone);
                    break;
                }
                if (!PressMorningButton(Overlay,TEXT("LifeHair.cropped"))) return Fail(TEXT("wardrobe cropped haircut"));
                Next(EMorningStep::Cropped);
                break;
            }
            case EMorningStep::Cropped:
            case EMorningStep::Swept:
            {
                const bool Cropped=State->Step==EMorningStep::Cropped;
                const auto* Saved=RiverfrontLife::Load(ProfileSlot);
                if (Walker->IsMetaHumanActive())
                {
                    if (!Saved || Saved->bCroppedHair!=Cropped || Walker->IsMetaHumanShortHair()!=Cropped)
                        return Fail(TEXT("MetaHuman haircut did not swap or persist"));
                    if (Cropped)
                    {
                        if (!State->Pictures.Contains(TEXT("02a-cropped-hair.png"))) { Shot(TEXT("02a-cropped-hair"),true); return true; }
                        if (FScreenshotRequest::IsScreenshotRequested()) return true;
                        if (!PressMorningButton(Overlay,TEXT("LifeHair.swept"))) return Fail(TEXT("wardrobe swept haircut"));
                        Next(EMorningStep::Swept);
                    }
                    else
                    {
                        State->Results+=TEXT("cropped_hair_saved=1\ncropped_mesh_visible_on_head=1\nswept_hair_saved=1\nswept_mesh_visible_on_head=1\n");
                        Next(EMorningStep::Tone);
                    }
                    break;
                }
                const auto* Hair=Cast<UStaticMeshComponent>(Walker->GetDefaultSubobjectByName(TEXT("SweptHair")));
                const bool Female = Walker->GetAvatarGender() == ERiverfrontGender::Female;
                const FName ExpectedCut(Female
                    ? (Cropped ? TEXT("SM_ResidentBob") : TEXT("SM_ResidentPonytail"))
                    : (Cropped ? TEXT("SM_ResidentCrop") : TEXT("SM_ResidentSweep")));
                if (!Saved || Saved->bCroppedHair!=Cropped || !Hair || !Hair->GetStaticMesh()
                    || !Hair->IsVisible() || Hair->GetAttachSocketName()!=TEXT("Head")
                    || Hair->GetStaticMesh()->GetFName()!=ExpectedCut)
                    return Fail(TEXT("persisted haircut or fitted mesh on head"));
                if (Cropped)
                {
                    if (!State->Pictures.Contains(TEXT("02a-cropped-hair.png"))) { Shot(TEXT("02a-cropped-hair"),true); return true; }
                    if (FScreenshotRequest::IsScreenshotRequested()) return true;
                    if (!PressMorningButton(Overlay,TEXT("LifeHair.swept"))) return Fail(TEXT("wardrobe swept haircut"));
                    Next(EMorningStep::Swept);
                }
                else
                {
                    State->Results+=TEXT("cropped_hair_saved=1\ncropped_mesh_visible_on_head=1\nswept_hair_saved=1\nswept_mesh_visible_on_head=1\n");
                    Next(EMorningStep::Tone);
                }
                break;
            }
            case EMorningStep::Tone:
                if (Age < .6) return true;
                if (!State->Pictures.Contains(TEXT("02-wardrobe.png"))) { Shot(TEXT("02-wardrobe"),true); return true; }
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                if (bBodyReview || FParse::Param(FCommandLine::Get(), TEXT("SabarmatiAvatarPortraitReview")))
                {
                    if (!PressMorningButton(Overlay,TEXT("LifePortrait")) || !LifeCamera.IsValid()
                        || LifeCamera->GetCameraComponent()->FieldOfView >= 50.f)
                        return Fail(TEXT("wardrobe face button or close camera"));
                    Next(EMorningStep::Portrait);
                    break;
                }
                if (!PressMorningButton(Overlay,TEXT("LifeClose"))) return Fail(TEXT("wardrobe close"));
                if (const auto* P=RiverfrontLife::Load(ProfileSlot); !P || P->AppearanceTone!=TEXT("warm") || P->CashRupees!=100000)
                    return Fail(TEXT("persisted free appearance change"));
                WalkAgain();
                break;
            case EMorningStep::Portrait:
                if (Age < 1.) return true;
                if (!State->Pictures.Contains(TEXT("02b-avatar-face.png")))
                {
                    const auto* Body = Walker->GetAvatarMesh();
                    const auto Size = GetWorld()->GetGameViewport()->Viewport->GetSizeXY();
                    const FVector Face = Body->DoesSocketExist(TEXT("Head")) ? Body->GetSocketLocation(TEXT("Head")) : Walker->GetPawnViewLocation();
                    FVector2D Pixel, Top, Bottom;
                    const FVector HeadExtent(0.,0.,12.);
                    if (Size.X <= 0 || Size.Y <= 0 || !ProjectWorldLocationToScreen(Face,Pixel,true)
                        || !ProjectWorldLocationToScreen(Face+HeadExtent,Top,true)
                        || !ProjectWorldLocationToScreen(Face-HeadExtent,Bottom,true)
                        || Pixel.X < Size.X*.05 || Pixel.X > Size.X*.75 || Top.Y < Size.Y*.02 || Bottom.Y > Size.Y*.98)
                        return Fail(TEXT("face outside portrait framing"));
                    State->Results += FString::Printf(TEXT("portrait_camera=%s\nportrait_fov=%.1f\nhead_screen_xy=%.3f,%.3f\nmesh=%s\n"),
                        *LifeCamera->GetActorLocation().ToString(),LifeCamera->GetCameraComponent()->FieldOfView,
                        Pixel.X / Size.X,Pixel.Y / Size.Y,*GetPathNameSafe(Body->GetSkeletalMeshAsset()));
                    Shot(TEXT("02b-avatar-face"));
                    return true;
                }
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                if (!PressMorningButton(Overlay,TEXT("LifePortrait")) || !LifeCamera.IsValid()
                    || LifeCamera->GetCameraComponent()->FieldOfView <= 50.f)
                    return Fail(TEXT("wardrobe full outfit button or restored camera"));
                Next(EMorningStep::RestoreOutfit);
                break;
            case EMorningStep::RestoreOutfit:
            {
                if (Age < 1.) return true;
                if (!State->Pictures.Contains(TEXT("02c-avatar-outfit.png"))) { Shot(TEXT("02c-avatar-outfit")); return true; }
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                if (const FString Error = VerifyFittingView(TEXT("restored")); !Error.IsEmpty()) return Fail(Error);
                for (const auto& File : State->Pictures)
                {
                    if (IFileManager::Get().FileSize(*FPaths::Combine(Folder,File)) <= 0)
                        return Fail(FString::Printf(TEXT("missing screenshot %s"), *File));
                }
                if (!FFileHelper::SaveStringToFile(State->Results,*FPaths::Combine(Folder,TEXT("portrait.txt"))))
                    return Fail(TEXT("portrait camera record"));
                UE_LOG(LogTemp,Display,TEXT("Sabarmati avatar portrait review complete: %s"),*Folder);
                if (bBodyReview)
                {
                    if (!PressMorningButton(Overlay,TEXT("LifeClose"))) return Fail(TEXT("leave wardrobe for shop"));
                    WalkAgain();
                    break;
                }
                FPlatformMisc::RequestExitWithStatus(false, 0);
                return false;
            }
            case EMorningStep::BodyFront:
            case EMorningStep::BodyQuarter:
            {
                if (Age < 1.) return true;
                const bool Front = State->Step == EMorningStep::BodyFront;
                const bool Kurta = State->bKurtaPreview;
                const TCHAR* Name = Kurta ? (Front ? TEXT("11-kurta-front") : TEXT("12-kurta-quarter"))
                                          : (Front ? TEXT("09-everyday-front") : TEXT("10-everyday-quarter"));
                if (!State->Pictures.Contains(FString(Name) + TEXT(".png")))
                {
                    const auto* Model = Walker->GetMesh()->GetSkeletalMeshAsset();
                    const FName Outfit = Kurta ? FName(TEXT("kurta")) : FName(TEXT("cotton-sand"));
                    if (!Model || Walker->GetWardrobeOutfit()!=Outfit || !LifeCamera.IsValid()
                        || !WearingResidentBody(*Walker,ExpectedGender,Kurta))
                        return Fail(TEXT("visible native shop preview or body mesh"));
                    State->Results += FString::Printf(TEXT("%s=%s actor_yaw=%.1f camera=%s fov=%.1f\n"),
                        Name,*Model->GetPathName(),Walker->GetActorRotation().Yaw,
                        *LifeCamera->GetActorLocation().ToString(),LifeCamera->GetCameraComponent()->FieldOfView);
                    Shot(Name);
                    return true;
                }
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                if (IFileManager::Get().FileSize(*FPaths::Combine(Folder,FString(Name)+TEXT(".png")))<=0)
                    return Fail(TEXT("missing shop body photograph"));
                if (Front)
                {
                    Walker->SetActorRotation(State->OutfitFront+FRotator(0,55,0));
                    Next(EMorningStep::BodyQuarter);
                    break;
                }
                Walker->SetActorRotation(State->OutfitFront);
                if (!Kurta)
                {
                    if (!PressMorningButton(Overlay,TEXT("LifeItem.kurta"))) return Fail(TEXT("preview kurta"));
                    State->bKurtaPreview = true;
                    Next(EMorningStep::FitBodyKurta);
                    break;
                }
                // A clean plate at the same camera and exposure lets QA measure the outfit silhouette.
                Walker->SetActorHiddenInGame(true);
                Next(EMorningStep::BodyBackground);
                break;
            }
            case EMorningStep::FitBodyKurta:
                if (const auto* Saved=RiverfrontLife::Load(ProfileSlot); Saved && !Saved->OwnedItems.Contains(TEXT("kurta")))
                {
                    if (!PressMorningButton(Overlay,TEXT("LifeBuyCash"))) return Fail(TEXT("buy kurta for isolated fit photographs"));
                    return true;
                }
                if (!FinishWearing(TEXT("kurta"))) return true;
                Next(EMorningStep::BodyFront); break;
            case EMorningStep::BodyBackground:
            {
                if (Age < 1.) return true;
                if (!State->Pictures.Contains(TEXT("13-shop-background.png"))) { Shot(TEXT("13-shop-background")); return true; }
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                Walker->SetActorHiddenInGame(false);
                if (IFileManager::Get().FileSize(*FPaths::Combine(Folder,TEXT("13-shop-background.png")))<=0)
                    return Fail(TEXT("missing shop background photograph"));
                if (!PressMorningButton(Overlay,TEXT("LifeClose"))) return Fail(TEXT("close shop preview"));
                ProfileSlot=TEXT("SabarmatiQA-")+Id;
                RefreshLifeAppearance();
                UGameplayStatics::DeleteGameInSlot(State->BodyReviewSlot,0);
                const auto* Saved = RiverfrontLife::Load(ProfileSlot);
                if (!Saved || Saved->EquippedOutfit!=TEXT("cotton-sand") || Walker->GetWardrobeOutfit()!=Saved->EquippedOutfit
                    || Saved->OwnedItems.Contains(TEXT("kurta")) || Saved->CashRupees!=100000 || Saved->BankRupees!=500000)
                    return Fail(TEXT("shop preview did not restore original outfit and wallet"));
                if (!FFileHelper::SaveStringToFile(State->Results,*FPaths::Combine(Folder,TEXT("body.txt"))))
                    return Fail(TEXT("body review report"));
                UE_LOG(LogTemp,Display,TEXT("Sabarmati body review complete: %s"),*Folder);
                if (bGenderReview)
                {
                    State->bBodyCaptured = true;
                    InteractWithPlace();
                    Next(EMorningStep::Store);
                    break;
                }
                FPlatformMisc::RequestExitWithStatus(false,0);
                return false;
            }
            case EMorningStep::Store:
                if (bBodyReview && !State->bBodyCaptured)
                {
                    if (Screen!=EScreen::Life || !PressMorningButton(Overlay,TEXT("LifeItem.cotton-sand")))
                        return Fail(TEXT("preview everyday outfit"));
                    if (!PressMorningButton(Overlay,TEXT("LifeClose"))) return Fail(TEXT("start isolated body fitting"));
                    State->BodyReviewSlot=TEXT("SabarmatiQA-")+FGuid::NewGuid().ToString(EGuidFormats::Digits);
                    auto* Copy=RiverfrontLife::Load(ProfileSlot);
                    if (!Copy || !UGameplayStatics::SaveGameToSlot(Copy,State->BodyReviewSlot,0)) return Fail(TEXT("body fitting profile"));
                    ProfileSlot=State->BodyReviewSlot;
                    InteractWithPlace();
                    State->OutfitFront = Walker->GetActorRotation();
                    Next(EMorningStep::BodyFront);
                    break;
                }
                if (Screen!=EScreen::Life || !PressMorningButton(Overlay,TEXT("LifeItem.shirt-indigo")))
                    return Fail(TEXT("shop shirt preview"));
                Next(EMorningStep::Preview);
                break;
            case EMorningStep::Preview:
            {
                if (const FString ViewError=VerifyFittingView(TEXT("shop")); !ViewError.IsEmpty()) return Fail(ViewError);
                const auto* P=RiverfrontLife::Load(ProfileSlot);
                if (!P || P->CashRupees!=100000 || P->EquippedOutfit==TEXT("shirt-indigo") || P->OwnedItems.Contains(TEXT("shirt-indigo"))
                    || !Walker->GetWardrobeShirtColor(State->IndigoShirt) || !State->IndigoShirt.Equals(State->OriginalShirt,.01f))
                    return Fail(TEXT("browsing must preserve the live material and save"));
                if (!PressMorningButton(Overlay,TEXT("LifeBuyCash"))) return Fail(TEXT("native cash checkout button"));
                Next(EMorningStep::Purchase);
                break;
            }
            case EMorningStep::Purchase:
            {
                if (Age < .6) return true;
                if (!State->Pictures.Contains(TEXT("04-shop-receipt.png")))
                {
                    const auto Receipt=FindMorningControl(Overlay,TEXT("LifeReceipt"));
                    if (!Receipt || Receipt->GetType()!=FName(TEXT("STextBlock"))) return Fail(TEXT("missing purchase receipt"));
                    const FString Text=StaticCastSharedPtr<STextBlock>(Receipt)->GetText().ToString();
                    if (!Text.Contains(TEXT("1,250")) || Walker->GetWardrobeOutfit()!=TEXT("cotton-sand"))
                        return Fail(TEXT("checkout changed the outfit or lost the amount"));
                    State->Results+=TEXT("receipt=")+Text+TEXT("\n");
                    Shot(TEXT("04-shop-receipt"),true);
                    return true;
                }
                if (FScreenshotRequest::IsScreenshotRequested() || !FinishWearing(TEXT("shirt-indigo"))) return true;
                if (!HasMorningPurchase(RiverfrontLife::Load(ProfileSlot)) || Walker->GetWardrobeOutfit()!=TEXT("shirt-indigo"))
                    return Fail(TEXT("shop fitting or account balances"));
                Next(EMorningStep::CloseStore);
                break;
            }
            case EMorningStep::CloseStore:
                if (Age<.6 || FScreenshotRequest::IsScreenshotRequested()) return true;
                if (!PressMorningButton(Overlay,TEXT("LifeClose")) || IsShowingMenu()) return Fail(TEXT("return to dressed character"));
                Shot(TEXT("05-equipped-shirt"));
                Next(EMorningStep::Wallet);
                break;
            case EMorningStep::Wallet:
                if (Age<.75) return true;
                if (!IsShowingMenu()) { GameKey(EKeys::I); return true; }
                if (!FindMorningControl(Overlay,TEXT("LifeClose")) || !MorningBalanceVisible(Overlay,TEXT("₹98,750"),TEXT("₹5,00,000"))) return Fail(TEXT("wallet keyboard shortcut or visible balance"));
                if (!State->Pictures.Contains(TEXT("06-wallet.png"))) { Shot(TEXT("06-wallet"),true); return true; }
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                if (!PressMorningButton(Overlay,TEXT("LifeClose"))) return Fail(TEXT("wallet close"));
                Next(EMorningStep::ObserveStreet);
                break;
            case EMorningStep::ObserveStreet:
            {
                FVector FamilyCentre=FVector::ZeroVector;
                TArray<FVector> FamilyPositions;
                int32 Family=0, Visitors=0, MovingVisitors=0, Waits=0, Crossed=0, Shops=0, Shoppers=0;
                bool InCrosswalk=false;
                for (TActorIterator<ARiverfrontPedestrian> It(GetWorld());It;++It)
                {
                    auto* Person=*It;
                    if (!Person->IsFamilyMember() && !Person->IsInternationalVisitor()) continue;
                    const FVector Position=Person->GetActorLocation();
                    const auto Key=TWeakObjectPtr<ARiverfrontPedestrian>(Person);
                    if (!State->FirstPositions.Contains(Key)) State->FirstPositions.Add(Key,Position);
                    const double Travel=FVector::Dist2D(Position,State->FirstPositions[Key]);
                    if (Person->IsFamilyMember())
                    {
                        ++Family; FamilyCentre+=Position; FamilyPositions.Add(Position); InCrosswalk|=Person->IsCrossingStreet();
                        Waits+=Person->FamilyKerbWaits();
                        Crossed+=Person->CrossingsCompleted()>0;
                        Shops+=Person->ShopVisits(); Shoppers+=Person->ShopVisits()>0;
                        State->FamilyTravelCm=FMath::Max(State->FamilyTravelCm,Travel);
                    }
                    if (Person->IsInternationalVisitor())
                    {
                        ++Visitors;
                        double& Seen = State->VisitorDistances.FindOrAdd(Key);
                        Seen = FMath::Max(Seen,Travel);
                        MovingVisitors += Seen > 150.;
                        if (Person->IsVisitingPrintmaker()) State->PrintmakerVisits=FMath::Max(State->PrintmakerVisits,Person->ShopVisits());
                    }
                }
                if (Family<2 || Visitors<2) return Fail(FString::Printf(TEXT("crowd composition: relatives=%d visitors=%d"),Family,Visitors));
                State->VisitorTravelCm=TNumericLimits<double>::Max();
                for (const auto& Entry:State->VisitorDistances) State->VisitorTravelCm=FMath::Min(State->VisitorTravelCm,Entry.Value);
                State->FamilySize=Family; State->Visitors=Visitors; State->KerbWaits=Waits; State->Crossed=Crossed; State->ShopVisits=Shops;
                FamilyCentre/=Family;
                if (!State->bFamilyPhoto && !State->FamilyView.IsValid())
                {
                    auto* Camera=GetWorld()->SpawnActor<ACameraActor>();
                    if (!Camera) return Fail(TEXT("family observation camera"));
                    Camera->GetCameraComponent()->SetFieldOfView(64.f);
                    State->FamilyView=Camera; SetViewTarget(Camera);
                    if (auto* HUD=GetHUD()) { State->bOldHUD=HUD->bShowHUD; HUD->bShowHUD=false; }
                }
                if (State->FamilyView.IsValid())
                {
                    if (State->bFamilyPhoto && !FScreenshotRequest::IsScreenshotRequested())
                    {
                        SetViewTarget(Walker); State->FamilyView->Destroy(); State->FamilyView.Reset();
                        if (auto* HUD=GetHUD()) HUD->bShowHUD=State->bOldHUD;
                    }
                    else
                    {
                        FVector Eye=FamilyCentre+FVector(90.,355.,155.);
                        if (InCrosswalk && !State->bCrosswalkSample)
                        { State->FirstCrosswalkPosition=FamilyCentre; State->bCrosswalkSample=true; }
                        if (!State->bFamilyPhoto && InCrosswalk && Waits>0 && State->bCrosswalkSample
                            && FVector::Dist2D(FamilyCentre,State->FirstCrosswalkPosition)>250.)
                        {
                            const int32 Angle=ClearFamilyCamera(*GetWorld(),FamilyCentre,FamilyPositions,Eye);
                            if (Angle != State->FamilyCameraAngle) { State->FamilyCameraAngle=Angle; State->FamilyCameraSince=Now; }
                            if (Angle!=INDEX_NONE && Now-State->FamilyCameraSince>.14)
                            {
                                State->FamilyView->SetActorLocationAndRotation(Eye,(FamilyCentre+FVector(0.,0.,94.)-Eye).Rotation());
                                if (PlayerCameraManager) PlayerCameraManager->UpdateCamera(0.f);
                                Shot(TEXT("07-family-walk")); State->bFamilyPhoto=true;
                                State->Results+=FString::Printf(TEXT("clear_family_view=%d sight_lines=%d\n"),Angle,FamilyPositions.Num()*3);
                            }
                        }
                        State->FamilyView->SetActorLocationAndRotation(Eye,(FamilyCentre+FVector(0.,0.,94.)-Eye).Rotation());
                    }
                }
                if (Crossed<Family || Shoppers<Family || !Waits || MovingVisitors!=Visitors || !State->PrintmakerVisits || !State->bFamilyPhoto || State->FamilyView.IsValid()) return true;
                Next(EMorningStep::Checkpoint);
                break;
            }
            case EMorningStep::Checkpoint:
            {
                if (IsShowingMenu() || State->WalkFrames.Num()<12 || State->WalkCm<300.) return Fail(TEXT("insufficient traversal"));
                State->WalkFrames.Sort();
                const int32 P95=FMath::CeilToInt(State->WalkFrames.Num()*.95)-1;
                State->Results+=FString::Printf(TEXT("walk_metres=%.2f\nwalk_frames=%d\nwalk_p95_ms=%.2f\nfamily_members=%d\nfamily_kerb_waits=%d\nfamily_crossed=%d\nfamily_shop_visits=%d\nfamily_displacement_m=%.2f\nvisitors=%d\nleast_visitor_displacement_m=%.2f\nprintmaker_shop_visits=%d\n"),
                    State->WalkCm/100.,State->WalkFrames.Num(),State->WalkFrames[P95],State->FamilySize,State->KerbWaits,
                    State->Crossed,State->ShopVisits,State->FamilyTravelCm/100.,State->Visitors,State->VisitorTravelCm/100.,State->PrintmakerVisits);
                State->Results+=TEXT("cash_after_purchase=98750\nbank_after_purchase=500000\n");
                TogglePauseMenu();
                Next(EMorningStep::Quit);
                break;
            }
            case EMorningStep::Quit:
            {
                const auto* P=RiverfrontLife::Load(ProfileSlot);
                if (Screen!=EScreen::Paused || !HasMorningPurchase(P) || !P->bHasLifeCheckpoint
                    || FVector::Dist2D(P->CheckpointLocation,FRiverfrontFirstMorningWorld::ShopPoint())>150.)
                    return Fail(TEXT("shop checkpoint on pause"));
                if (bGenderReview && !State->Pictures.Contains(TEXT("07-pause.png"))) { Shot(TEXT("07-pause"),true); return true; }
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                for (const auto& Pic : State->Pictures)
                    if (IFileManager::Get().FileSize(*FPaths::Combine(Folder,Pic))<1000) return Fail(TEXT("missing capture ")+Pic);
                if (!FFileHelper::SaveStringToFile(State->Results,*FPaths::Combine(Folder,TEXT("first-morning.txt")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
                    return Fail(TEXT("cannot write first-morning evidence"));
                UE_LOG(LogTemp,Display,TEXT("Sabarmati first morning complete: %s"),*Folder);
                if (bColdRun)
                {
                    if (!PressMorningButton(Overlay,TEXT("MorningQuit"))) return Fail(TEXT("quit game button"));
                }
                else
                {
                    bTravelling=true; SetPause(false);
                    const FString Options=TEXT("SabarmatiRiverfront?SabarmatiMorningContinue?SabarmatiQAProfile=")+Id;
                    UGameplayStatics::OpenLevel(this,FName(TEXT("/Engine/Maps/Entry")),true,Options);
                }
                return false;
            }
            case EMorningStep::Continue:
            {
                if (Age<1.35) return true;
                const auto* P=RiverfrontLife::Load(ProfileSlot);
                if (!HasMorningPurchase(P) || IsShowingMenu() || IsPaused() || !P->bFirstMorningSeen || !P->bHasLifeCheckpoint || GetViewTarget()!=Walker
                    || FVector::Dist2D(Walker->GetActorLocation(),FRiverfrontFirstMorningWorld::ShopPoint())>150.
                    || !Walker->GetCharacterMovement()->IsMovingOnGround() || Walker->GetWardrobeOutfit()!=TEXT("shirt-indigo"))
                    return Fail(TEXT("continue at shop with paid appearance and saved balances"));
                if ((bGenderReview || FParse::Param(FCommandLine::Get(),TEXT("SabarmatiLegacyAvatarReview")))
                    && (P->AvatarGender != ExpectedGender || !WearingResidentBody(*Walker,ExpectedGender)))
                    return Fail(TEXT("cold restart did not restore the saved body"));
                if (State->Pictures.IsEmpty()) { Shot(TEXT("08-continued-at-shop")); return true; }
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                const auto Capture=FPaths::Combine(Folder,State->Pictures[0]);
                if (IFileManager::Get().FileSize(*Capture)<1000) return Age < 20. || Fail(TEXT("continue photograph"));
                if (!FFileHelper::SaveStringToFile(FString::Printf(
                    TEXT("cold_process=%d\ncontinued_at_shop=1\nrun_at=%s\ncash=%lld\nbank=%lld\nequipped=%s\nappearance=%s\nbody_mesh=%s\n"),
                    bColdRun,*Walker->GetActorLocation().ToString(),P->CashRupees,P->BankRupees,*P->EquippedOutfit.ToString(),*P->AppearanceTone.ToString(),*GetNameSafe(Walker->GetMesh()->GetSkeletalMeshAsset())),
                    *FPaths::Combine(Folder,TEXT("continued.txt")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) return Fail(TEXT("continue evidence"));
                UE_LOG(LogTemp,Display,TEXT("Sabarmati morning continue verified: %s"),*Folder);
                if (!FParse::Param(FCommandLine::Get(), TEXT("SabarmatiMorningDelivery")))
                {
                    TogglePauseMenu(); QuitDrive(); return false;
                }
                TActorIterator<ARiverfrontWorld> District(GetWorld());
                if (!District || !Walker->TeleportTo(District->GetPressCounter(),FRotator(0,90.,0))) return Fail(TEXT("print counter arrival"));
                const auto& PrintRoute=District->GetShopVisit(false);
                const auto& TeaRoute=District->GetShopVisit(true);
                if (PrintRoute.Num()<3 || TeaRoute.Num()<3) return Fail(TEXT("missing delivery foot route"));
                State->Route.Reset();
                for (int32 I=PrintRoute.Num()-1; I>=0; --I) State->Route.Add(PrintRoute[I]+FVector(0,0,92));
                for (const FVector& Point:TeaRoute) State->Route.Add(Point+FVector(0,0,92));
                State->NextLeg=1; State->bDeliveryWalk=true;
                SetControlRotation(FRotator(-7,90.,0));
                Next(EMorningStep::PickUp);
                break;
            }
            case EMorningStep::PickUp:
            {
                if (Age<.5) return true;
                if (!PlacePrompt().Contains(TEXT("Pick up"))) return Fail(TEXT("offered print job"));
                InteractWithPlace();
                const auto* P=RiverfrontLife::Load(ProfileSlot);
                if (!HasMorningPurchase(P) || !P->bPrintDeliveryActive || !Destination() || Destination()->Kind!=ERiverSiteKind::Tea)
                    return Fail(TEXT("accepted print order and destination"));
                Shot(TEXT("09-print-order"));
                WalkAgain();
                break;
            }
            case EMorningStep::Paid:
            {
                if (Age<.4) return true;
                const auto* Paid=RiverfrontLife::Load(ProfileSlot);
                if (!Paid || Paid->bPrintDeliveryActive || Paid->CompletedPrintDeliveries!=1 || Paid->CashRupees!=98750
                    || Paid->BankRupees!=500850 || !Paid->LastReceipt.Contains(TEXT("850")) || State->WalkCm<300.)
                    return Fail(TEXT("delivery at the tea shop"));
                InteractWithPlace();
                const auto* Again=RiverfrontLife::Load(ProfileSlot);
                if (!Again || Again->BankRupees!=500850 || Again->CompletedPrintDeliveries!=1)
                    return Fail(TEXT("duplicate delivery payout"));
                if (!FFileHelper::SaveStringToFile(FString::Printf(TEXT("pickup=Kagaz Print House\ndropoff=Nadi Chai\nwalk_metres=%.2f\ncredit=850\nbank=500850\ncash=98750\ndeliveries=1\n"),State->WalkCm/100.),
                    *FPaths::Combine(Folder,TEXT("delivery.txt")))) return Fail(TEXT("delivery record"));
                UE_LOG(LogTemp,Display,TEXT("Sabarmati delivery verified: %s"),*Folder);
                if (!FParse::Param(FCommandLine::Get(),TEXT("SabarmatiMorningFittingReview")))
                {
                    TogglePauseMenu(); QuitDrive(); return false;
                }
                if (!Walker->TeleportTo(FRiverfrontFirstMorningWorld::ShopPoint(),FRotator(0,90.,0)))
                    return Fail(TEXT("isolated fitting review transfer to shop counter"));
                UE_LOG(LogTemp,Display,TEXT("Morning fitting review: positioned player at Sutra counter after completing paid delivery."));
                Next(EMorningStep::ReturnToStore);
                break;
            }
            case EMorningStep::ReturnToStore:
                if (Age<.5) return true;
                if (!Walker->GetMesh()->GetSkeletalMeshAsset()) return Fail(TEXT("dressed character mesh"));
                State->InitialMesh=Walker->GetMesh()->GetSkeletalMeshAsset()->GetPathName();
                InteractWithPlace(); Next(EMorningStep::Watch);
                break;
            case EMorningStep::Watch:
                if (!MorningBalanceVisible(Overlay,TEXT("₹98,750"),TEXT("₹5,00,850")) || !PressMorningButton(Overlay,TEXT("LifeItem.watch")))
                    return Fail(TEXT("watch in shop after delivery"));
                Next(EMorningStep::PayWatch);
                break;
            case EMorningStep::PayWatch:
                if (!PressMorningButton(Overlay,TEXT("LifeBuyBank"))) return Fail(TEXT("pay from bank for wristwatch"));
                Next(EMorningStep::Kurta);
                break;
            case EMorningStep::Kurta:
            {
                if (!FinishWearing(TEXT("watch"))) return true;
                const auto* Saved=RiverfrontLife::Load(ProfileSlot);
                const bool PublicMesh=State->InitialMesh.StartsWith(TEXT("/Game/Sabarmati/Riverfront/People/"));
                if (!Saved || Saved->CashRupees!=98750 || Saved->BankRupees!=499050 || Saved->EquippedAccessory!=TEXT("watch") ||
                    !Saved->OwnedItems.Contains(TEXT("watch")) || !MorningBalanceVisible(Overlay,TEXT("₹98,750"),TEXT("₹4,99,050"))
                    || Walker->GetWardrobeAccessory()!=TEXT("watch") || (FPlatformProperties::RequiresCookedData() && !PublicMesh)
                    || (PublicMesh && !Walker->HasWristwatchVisible())) return Fail(TEXT("wristwatch mesh attachment, payment or save"));
                if (!PressMorningButton(Overlay,TEXT("LifeItem.kurta"))) return Fail(TEXT("select kurta"));
                Next(EMorningStep::PayKurta);
                break;
            }
            case EMorningStep::PayKurta:
                if (!PressMorningButton(Overlay,TEXT("LifeBuyCash"))) return Fail(TEXT("pay for kurta"));
                Next(EMorningStep::FinishedFitting);
                break;
            case EMorningStep::FinishedFitting:
            {
                if (!FinishWearing(TEXT("kurta"))) return true;
                const auto* Saved=RiverfrontLife::Load(ProfileSlot);
                const auto* Mesh=Walker->GetMesh()->GetSkeletalMeshAsset();
                const bool PublicMesh=State->InitialMesh.StartsWith(TEXT("/Game/Sabarmati/Riverfront/People/"));
                const bool Switched=Mesh && Mesh->GetPathName()!=State->InitialMesh && WearingResidentBody(*Walker,ExpectedGender,true);
                if (!Saved || Saved->CashRupees!=96550 || Saved->BankRupees!=499050 || Saved->EquippedOutfit!=TEXT("kurta")
                    || Saved->EquippedAccessory!=TEXT("watch") || !Saved->OwnedItems.Contains(TEXT("kurta"))
                    || !Saved->OwnedItems.Contains(TEXT("shirt-indigo")) || !Saved->OwnedItems.Contains(TEXT("watch"))
                    || Walker->GetWardrobeOutfit()!=TEXT("kurta") || !MorningBalanceVisible(Overlay,TEXT("₹96,550"),TEXT("₹4,99,050"))
                    || (PublicMesh && (!Switched || !Walker->HasWristwatchVisible())))
                    return Fail(TEXT("persisted kurta, wearable silhouette or watch after dressing"));
                if (!State->Pictures.Contains(TEXT("10-kurta-and-watch.png"))) { Shot(TEXT("10-kurta-and-watch"),true); return true; }
                if (FScreenshotRequest::IsScreenshotRequested() || IFileManager::Get().FileSize(*FPaths::Combine(Folder,TEXT("10-kurta-and-watch.png")))<1000)
                    return true;
                const FString Evidence=FString::Printf(TEXT("repositioned_at_shop=1\nwatch_bank_debit=1800\nkurta_cash_debit=2200\ncash=96550\nbank=499050\nsaved_outfit=kurta\nsaved_accessory=watch\nwatch_attached=%d\npublic_mesh_changed=%d\noriginal_mesh=%s\nfinal_mesh=%s\n"),
                    Walker->HasWristwatchVisible(),Switched,*State->InitialMesh,*GetPathNameSafe(Mesh));
                if (!FFileHelper::SaveStringToFile(Evidence,*FPaths::Combine(Folder,TEXT("fitting.txt")))) return Fail(TEXT("fitting evidence"));
                UE_LOG(LogTemp,Display,TEXT("Sabarmati fitting purchases verified: %s"),*Folder);
                PressMorningButton(Overlay,TEXT("LifeClose")); TogglePauseMenu(); QuitDrive(); return false;
            }
            }
            return true;
        }));
}

void ARiverfrontPlayerController::RunPartnerReview(bool bContinue, const FString& Folder)
{
    struct FReview
    {
        enum class EStep { Start, Home, Wardrobe, Invite, Street, Chai, Wait } Step = EStep::Start;
        TArray<FVector> Route;
        int32 Leg = 0;
        double ReadyAt = FPlatformTime::Seconds() + .6;
        double Deadline = FPlatformTime::Seconds() + 105.;
        TWeakObjectPtr<ARiverfrontPartner> Original;
    };
    using EStep = FReview::EStep;
    auto Review = MakeShared<FReview>();
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this,
        [this, Review, bContinue, Folder](float)
        {
            auto* Walker = Cast<ARiverfrontCharacter>(GetPawn());
            auto* Person = Partner.Get();
            const auto Fail = [&](const TCHAR* Text)
            {
                UE_LOG(LogTemp, Error, TEXT("Grand City partner review failed: %s stage=%d leg=%d player=%s partner=%s prompt=%s"),
                    Text, int32(Review->Step), Review->Leg, Walker ? *Walker->GetActorLocation().ToCompactString() : TEXT("none"),
                    Person ? *Person->GetActorLocation().ToCompactString() : TEXT("none"), *PlacePrompt());
                FPlatformMisc::RequestExitWithStatus(false, 1);
                return false;
            };
            const double Now = FPlatformTime::Seconds();
            if (!Walker || Now > Review->Deadline) return Fail(TEXT("player or route timed out"));
            if (Now < Review->ReadyAt) return true;

            const auto WalkTo = [&](const FVector& Goal)
            {
                const FVector Delta = Goal - Walker->GetActorLocation();
                if (Delta.Size2D() <= 24.)
                {
                    Walker->GetCharacterMovement()->StopMovementImmediately();
                    return true;
                }
                SetControlRotation(FRotator(-8., Delta.Rotation().Yaw, 0.));
                Walker->AddMovementInput(Delta.GetSafeNormal2D(), 1.f);
                return false;
            };
            const auto Focus = [&](const FVector& Point)
            {
                SetControlRotation(FRotator(-6., (Point - Walker->GetActorLocation()).Rotation().Yaw, 0.));
                return UpdateInteractionPrompt();
            };
            const auto InteractKey = [&]
            {
                auto* View = GetWorld()->GetGameViewport()->Viewport;
                for (const auto Event : {IE_Pressed, IE_Released})
                    InputKey(FInputKeyEventArgs(View, FInputDeviceId::CreateFromInternalId(0), EKeys::E, Event, FPlatformTime::Cycles64()));
                ProcessPlayerInput(0.f, IsPaused());
            };
            const auto OpenPartner = [&]
            {
                if (Focus(Person->GetActorLocation()).Subject != Person->PartnerName()) return false;
                InteractKey();
                const auto Text = FindMorningControl(Overlay, TEXT("PartnerConnection"));
                return Text && StaticCastSharedPtr<STextBlock>(Text)->GetText().ToString() == TEXT("100% connection");
            };
            switch (Review->Step)
            {
            case EStep::Start:
                if (!HasLocalProfile())
                {
                    auto Name = FindMorningControl(Overlay, TEXT("MorningName"));
                    if (bContinue || !Name) return Fail(TEXT("isolated profile name field"));
                    StaticCastSharedPtr<SEditableTextBox>(Name)->SetText(FText::FromString(TEXT("Partner Playtest")));
                    if (!PressMorningButton(Overlay, TEXT("MorningCreateProfile")) || !HasLocalProfile())
                        return Fail(TEXT("create isolated profile"));
                    Review->ReadyAt = Now + .3;
                    return true;
                }
                if (!PressMorningButton(Overlay, TEXT("MorningStart"))) return Fail(TEXT("Start or Continue button"));
                Review->Step = EStep::Home;
                return true;
            case EStep::Home:
                if (bWaking || !Walker->GetCharacterMovement()->IsMovingOnGround()) return true;
                if (!Person) return Fail(TEXT("partner missing in Flat 2B"));
                if (bContinue)
                {
                    const auto* Saved = RiverfrontLife::Load(ProfileSlot);
                    if (!Saved || Saved->PartnerConnection != 100 || Saved->SharedPartnerActivities != 3 ||
                        Person->GetAvatarGender() != ERiverfrontGender::Male ||
                        !WearingResidentBody(*Walker, ERiverfrontGender::Female))
                        return Fail(TEXT("cold continue profile"));
                    UE_LOG(LogTemp, Display, TEXT("Grand City partner cold continue passed: connection=100 activities=3."));
                    FPlatformMisc::RequestExitWithStatus(false, 0);
                    return false;
                }
                if (Person->GetAvatarGender() != ERiverfrontGender::Female || !Person->GetAvatarMesh()->GetSkeletalMeshAsset() ||
                    !OpenPartner()) return Fail(TEXT("female partner appearance, interaction key and 100% connection"));
                FScreenshotRequest::RequestScreenshot(Folder / TEXT("partner-at-home.png"), true, false, false, FIntRect(), true);
                Review->Original = Person;
                Review->Step = EStep::Wardrobe;
                return true;
            case EStep::Wardrobe:
                if (FScreenshotRequest::IsScreenshotRequested()) return true;
                if (FindMorningControl(Overlay, TEXT("PartnerTalk")))
                {
                    if (!PressMorningButton(Overlay, TEXT("PartnerTalk"))) return Fail(TEXT("conversation button"));
                    if (const auto* Saved = RiverfrontLife::Load(ProfileSlot); !Saved || Saved->SharedPartnerActivities != 1)
                        return Fail(TEXT("record shared conversation"));
                }
                if (!WalkTo(FRiverfrontFirstMorningWorld::WardrobePoint())) return true;
                Focus(FRiverfrontFirstMorningWorld::MirrorCentre());
                InteractKey();
                if (!PressMorningButton(Overlay, TEXT("LifeGenderFemale")) || !PressMorningButton(Overlay, TEXT("LifeClose")))
                    return Fail(TEXT("switch primary avatar via wardrobe"));
                Review->Step = EStep::Invite;
                return true;
            case EStep::Invite:
            {
                if (!Person || Review->Original.Get() != Person || Person->GetAvatarGender() != ERiverfrontGender::Male ||
                    !WearingResidentBody(*Walker, ERiverfrontGender::Female)) return Fail(TEXT("opposite gender after wardrobe change"));
                const FVector Wardrobe = FRiverfrontFirstMorningWorld::WardrobePoint();
                const FVector Meet = Wardrobe + (Person->GetActorLocation() - Wardrobe).GetSafeNormal2D() * 78.;
                if (!WalkTo(Meet)) return true;
                if (!OpenPartner() ||
                    !PressMorningButton(Overlay, TEXT("PartnerChai")) || !Person->IsFollowing() ||
                    !Destination() || Destination()->Kind != ERiverSiteKind::Tea)
                    return Fail(TEXT("chai invite"));
                Review->Route = FRiverfrontFirstMorningWorld::ExitRoute();
                Review->Route.SetNum(9);
                Review->Leg = 1;
                Review->Step = EStep::Street;
                return true;
            }
            case EStep::Street:
            case EStep::Chai:
                if (!Person || !Person->IsFollowing()) return Fail(TEXT("partner stopped following"));
                if (Review->Route.IsValidIndex(Review->Leg))
                {
                    if (WalkTo(Review->Route[Review->Leg])) ++Review->Leg;
                    return true;
                }
                if (FVector::Dist(Person->GetActorLocation(), Walker->GetActorLocation()) > 210.) return true;
                if (Review->Step == EStep::Street)
                {
                    const auto* Saved = RiverfrontLife::Load(ProfileSlot);
                    TActorIterator<ARiverfrontWorld> World(GetWorld());
                    if (!World || !Saved || Saved->SharedPartnerActivities != 2 || Person->GetActorLocation().Z > 138.)
                        return Fail(TEXT("stairs, street landing and shared walk saved"));
                    const auto& TeaRoute = World->GetShopVisit(true);
                    if (TeaRoute.Num() < 3) return Fail(TEXT("missing tea shop approach"));
                    FVector Street = FRiverfrontFirstMorningWorld::StreetPoint() - FVector(0, 230, 0);
                    Review->Route = {Street, FVector(TeaRoute[0].X, Street.Y, Street.Z)};
                    for (const FVector& Step : TeaRoute) Review->Route.Add(Step + FVector(0,0,92.));
                    Review->Leg = 0;
                    Review->Step = EStep::Chai;
                    return true;
                }
                if (Focus(Destination()->Point + FVector(0, 60, 0)).Action != TEXT("Share chai")) return Fail(TEXT("chai counter interaction"));
                InteractKey();
                if (const auto* Saved = RiverfrontLife::Load(ProfileSlot); !Saved || Saved->SharedPartnerActivities != 3)
                    return Fail(TEXT("save chai date with partner at counter"));
                Review->Step = EStep::Wait;
                return true;
            case EStep::Wait:
                if (!Person || !OpenPartner() || !PressMorningButton(Overlay, TEXT("PartnerWait")) || Person->IsFollowing())
                    return Fail(TEXT("ask partner to wait"));
                SaveLifeCheckpoint();
                UE_LOG(LogTemp, Display, TEXT("Grand City partner review passed: opposite gender, 100%% connection, walk down the stairs, chai date, and wait."));
                FPlatformMisc::RequestExitWithStatus(false, 0);
                return false;
            }
            return false;
        }));
}

void ARiverfrontPlayerController::RunRadioReview(const FString& Folder, bool Reopen)
{
    enum class EStep { Title, SetUp, InviteWalk, Doorway, Porch, Tune, Cancel, Repeat, Dance, Door, Drive, Listen, Playing };
    struct FCheck { EStep Step=EStep::Title; double Start=FPlatformTime::Seconds(), Mark=0.; bool Picture=false; };
    auto Test=MakeShared<FCheck>();
    if (!FParse::Param(FCommandLine::Get(),TEXT("DeterministicAudio"))) FApp::SetVolumeMultiplier(0.f);
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this,[this,Folder,Reopen,Test](float)
    {
        const double Now=FPlatformTime::Seconds();
        const auto End=[&](bool Pass,const TCHAR* Reason)
        {
            UE_LOG(LogTemp,Display,TEXT("Grand City radio %s at %d: %s; reopened=%d"),Pass?TEXT("passed"):TEXT("failed"),int(Test->Step),Reason,Reopen);
            FPlatformMisc::RequestExitWithStatus(false,Pass?0:1); return false;
        };
        if (Now-Test->Start>105.) return End(false,TEXT("timeout"));
        const auto Click=[&](FName Tag){return PressMorningButton(Overlay,Tag);};
        const auto At=FRiverfrontFirstMorningWorld::HomePoint;
        auto* Walker=Cast<ARiverfrontCharacter>(GetPawn());
        const auto* Mode=GetWorld()->GetAuthGameMode<ARiverfrontGameMode>();
        auto* Car=Mode?Mode->GetCar():nullptr;
        switch(Test->Step)
        {
        case EStep::Title:
            if (!HasLocalProfile())
            {
                auto Name=FindMorningControl(Overlay,TEXT("MorningName"));
                if (!Name) break;
                StaticCastSharedPtr<SEditableTextBox>(Name)->SetText(FText::FromString(TEXT("Porch Review")));
                if (!Click(TEXT("MorningCreateProfile"))) return End(false,TEXT("create"));
                break;
            }
            if (Click(TEXT("MorningStart"))) { Test->Step=EStep::SetUp; Test->Mark=Now; }
            break;
        case EStep::SetUp:
            if (bWaking || !Walker || !Partner.IsValid() || Now-Test->Mark<5.) break;
            if (Reopen)
            {
                if (!RiverfrontLife::Load(ProfileSlot)->bSharedPorchSong) return End(false,TEXT("saved preset"));
                Test->Step=EStep::Door; break;
            }
            if (!Walker->TeleportTo(At(5,77,95),FRotator::ZeroRotator)
                || !Partner->TeleportTo(At(-88,92,95),FRotator::ZeroRotator)) return End(false,TEXT("set up living room"));
            Test->Mark=Now; Test->Step=EStep::InviteWalk; break;
        case EStep::InviteWalk:
            if (!Walker || Now-Test->Mark<.45) break;
            SetControlRotation((Partner->GetActorLocation()-Walker->GetActorLocation()).Rotation());
            if (UpdateInteractionPrompt().Subject!=Partner->PartnerName()) return End(false,TEXT("speak to partner"));
            Interact();
            if (!Click(TEXT("PartnerWalk")) || !Partner->IsFollowing()) return End(false,TEXT("walk together"));
            Test->Step=EStep::Doorway; break;
        case EStep::Doorway:
        case EStep::Porch:
        {
            const bool AtDoor=Test->Step==EStep::Doorway;
            const FVector Target=At(AtDoor?0.:137.,-60,95);
            const FVector Delta=Target-Walker->GetActorLocation();
            if (Delta.SizeSquared2D()>FMath::Square(5.))
            {
                Walker->AddMovementInput(Delta.GetSafeNormal2D(),FMath::Clamp(float(Delta.Size2D()/48.),.14f,.60f));
                break;
            }
            Walker->GetCharacterMovement()->StopMovementImmediately();
            Test->Step=AtDoor ? EStep::Porch : EStep::Tune;
            Test->Mark=Now; break;
        }
        case EStep::Tune:
            if (!Walker || Now-Test->Mark<.45) break;
            SetControlRotation(FRotator(-8,78,0));
            if (UpdateInteractionPrompt().Action!=TEXT("Tune the porch radio"))
            {
                UE_LOG(LogTemp,Display,TEXT("Porch review location %s grounded=%d prompt='%s'"),*Walker->GetActorLocation().ToString(),
                    Walker->GetCharacterMovement()->IsMovingOnGround(),*UpdateInteractionPrompt().Action);
                return End(false,TEXT("radio prompt"));
            }
            Interact(); if (!Click(TEXT("RadioDance"))) return End(false,TEXT("accept"));
            Test->Step=EStep::Cancel; break;
        case EStep::Cancel:
            if (DanceStart<0. || GetWorld()->GetTimeSeconds()-DanceStart<1.) break;
            TogglePauseMenu(); Test->Step=EStep::Repeat; break;
        case EStep::Repeat:
            if (HomeScene!=EHomeScene::None) break;
            if (IsMoveInputIgnored() || RiverfrontLife::Load(ProfileSlot)->bSharedPorchSong
                || UpdateInteractionPrompt().Action!=TEXT("Tune the porch radio")) return End(false,TEXT("cancel without earning preset"));
            Interact(); if (!Click(TEXT("RadioDance"))) return End(false,TEXT("second invitation"));
            Test->Step=EStep::Dance; break;
        case EStep::Dance:
            if (HomeScene!=EHomeScene::None)
            {
                if (DanceStart>=0. && !Test->Picture && GetWorld()->GetTimeSeconds()-DanceStart>2.)
                { FScreenshotRequest::RequestScreenshot(Folder/TEXT("porch-two-step.png"),true,false,false,FIntRect(),true); Test->Picture=true; }
                break;
            }
            if (!Test->Picture || IsMoveInputIgnored() || !RiverfrontLife::Load(ProfileSlot)->bSharedPorchSong)
                return End(false,TEXT("refrain and save"));
            Test->Step=EStep::Door; break;
        case EStep::Door:
            if (!Walker || !Car) return End(false,TEXT("parked car"));
            {
                const FVector Door=Car->DoorInteractionPoint(Walker->GetActorLocation());
                const FVector Out=(Door-Car->GetActorLocation()).GetSafeNormal2D();
                if (!Walker->TeleportTo(Door+Out*53.+FVector::UpVector*88.,(-Out).Rotation())) return End(false,TEXT("reach parked door"));
                SetControlRotation((-Out).Rotation()); Test->Mark=Now; Test->Step=EStep::Drive;
            }
            break;
        case EStep::Drive:
            if (Now-Test->Mark<.4) break;
            if (!UpdateInteractionPrompt().Action.StartsWith(TEXT("Enter")) || ShownInteraction.Actor!=Car)
                return End(false,TEXT("enter selected vehicle"));
            Interact(); Test->Mark=Now; Test->Step=EStep::Listen; break;
        case EStep::Listen:
            if (Now-Test->Mark<.7) break;
            if (GetPawn()!=Car) return End(false,TEXT("driver possession"));
            InputKey(FInputKeyEventArgs(GetWorld()->GetGameViewport()->Viewport,FInputDeviceId::CreateFromInternalId(0),EKeys::J,IE_Pressed,FPlatformTime::Cycles64()));
            Test->Mark=Now; Test->Step=EStep::Playing; break;
        case EStep::Playing:
            if (Now-Test->Mark<.18) break;
            UE_LOG(LogTemp,Display,TEXT("Dashboard verification: notice='%s', audio=%d, playing=%d"),
                *InteractionMessage, SharedTune.IsValid(), SharedTune.IsValid() && SharedTune->IsPlaying());
            return End(SharedTune.IsValid() && SharedTune->IsPlaying(),TEXT("dashboard audio component"));
        }
        return true;
    }));
}

void ARiverfrontPlayerController::RunPostureReview(const FString& Folder)
{
    enum class EStep { Title, Wake, Down, Blocked, Clear, Enter, Sitting, Lie, Rest, Leave, Interrupted, Recovered, Sleep, Walk };
    struct FReview
    {
        EStep Step=EStep::Title;
        double Mark=0., Started=FPlatformTime::Seconds(), Last=0.;
        TWeakObjectPtr<AActor> Ceiling;
        FString Trace;
        bool bShot=false;
        FVector WalkFrom;
        int64 Minute=0;
    };
    const bool Old=FParse::Param(FCommandLine::Get(),TEXT("PostureBaseline"));
    const bool Female=FParse::Param(FCommandLine::Get(),TEXT("BedReviewArjun"));
    auto State=MakeShared<FReview>();
    State->Trace=TEXT("stage,t,ms,actorX,actorY,actorZ,half,hipX,hipY,hipZ,headX,headY,headZ,leftX,leftY,leftZ,rightX,rightY,rightZ,cameraX,cameraY,cameraZ,otherHipX,otherHipY,otherHipZ\n");
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this,[this,State,Folder,Old,Female](float)
    {
        const double Now=FPlatformTime::Seconds(), Age=Now-State->Mark;
        const auto End=[&](bool Pass,const TCHAR* Why)
        {
            FFileHelper::SaveStringToFile(State->Trace,*(Folder/TEXT("posture.csv")));
            UE_LOG(LogTemp,Display,TEXT("Grand City posture %s at %d: %s"),Pass?TEXT("passed"):TEXT("failed"),int(State->Step),Why);
            FPlatformMisc::RequestExitWithStatus(false,Pass?0:1); return false;
        };
        if (Now-State->Started>110.) return End(false,TEXT("timeout"));
        const auto Next=[&](EStep Step){ State->Step=Step; State->Mark=Now; State->bShot=false; };
        const auto Click=[&](FName Tag){return PressMorningButton(Overlay,Tag);};
        const auto Shot=[&](const TCHAR* Tag){if (!State->bShot){ FScreenshotRequest::RequestScreenshot(Folder/Tag,true,false,false,FIntRect(),true); State->bShot=true;}};
        const auto Key=[&](FKey Code,EInputEvent Event)
        {
            InputKey(FInputKeyEventArgs(GetWorld()->GetGameViewport()->Viewport,FInputDeviceId::CreateFromInternalId(0),Code,Event,FPlatformTime::Cycles64()));
        };
        auto* W=Cast<ARiverfrontCharacter>(GetPawn());
        const auto* Mode=GetWorld()->GetAuthGameMode<ARiverfrontGameMode>();
        auto* District=Mode ? Mode->GetDistrict() : nullptr;
        if (W && Partner.IsValid() && State->Step>=EStep::Down)
        {
            const auto V=[](FVector A){return FString::Printf(TEXT(",%.2f,%.2f,%.2f"),A.X,A.Y,A.Z);};
            State->Trace+=FString::Printf(TEXT("%d,%.4f,%.3f"),int(State->Step),Age,1000.*(Now-State->Last))+V(W->GetActorLocation())
                +FString::Printf(TEXT(",%.2f"),W->GetCapsuleComponent()->GetScaledCapsuleHalfHeight())+V(W->BedBone(TEXT("Pelvis")))
                +V(W->BedBone(TEXT("Head")))+V(W->BedBone(TEXT("Footl")))+V(W->BedBone(TEXT("Footr")))
                +V(PlayerCameraManager->GetCameraLocation())+V(Partner->BedBone(TEXT("Pelvis")))+TEXT("\n");
        }
        State->Last=Now;
        switch (State->Step)
        {
        case EStep::Title:
            if (!HasLocalProfile())
            {
                auto Name=FindMorningControl(Overlay,TEXT("MorningName"));
                if (!Name) break;
                if (Female && !Click(TEXT("ProfileGenderFemale"))) return End(false,TEXT("select female"));
                StaticCastSharedPtr<SEditableTextBox>(Name)->SetText(FText::FromString(TEXT("Posture Review")));
                if (!Click(TEXT("MorningCreateProfile"))) return End(false,TEXT("create"));
                break;
            }
            if (Click(TEXT("MorningStart"))) Next(EStep::Wake);
            break;
        case EStep::Wake:
            if (bWaking || !W || !Partner.IsValid() || !W->GetCharacterMovement()->IsMovingOnGround() || Age<5.) break;
            if (W->GetAvatarGender()!=(Female ? ERiverfrontGender::Female : ERiverfrontGender::Male)
                || Partner->GetAvatarGender()==W->GetAvatarGender()) return End(false,TEXT("profile roles"));
            SetControlRotation(FRotator(-11,-155,0));
            Key(EKeys::LeftControl,IE_Pressed); Next(EStep::Down); break;
        case EStep::Down:
            if (Age>.7) Shot(TEXT("crouch.png"));
            if (Age<1.1) break;
            if (!Old && !W->bIsCrouched) return End(false,TEXT("crouch key"));
            if (!Old)
            {
                auto* Block=GetWorld()->SpawnActor<AActor>();
                auto* Box=NewObject<UBoxComponent>(Block);
                Block->SetRootComponent(Box); Block->AddInstanceComponent(Box);
                Box->SetBoxExtent(FVector(58,58,5)); Box->SetCollisionProfileName(TEXT("BlockAll"));
                Box->SetWorldLocation(W->GetActorLocation()+FVector(0,0,148.-W->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
                Box->RegisterComponent(); State->Ceiling=Block;
            }
            Key(EKeys::LeftControl,IE_Released); Next(EStep::Blocked); break;
        case EStep::Blocked:
            if (Age<.55) break;
            if (!Old && !W->bIsCrouched) return End(false,TEXT("stood through ceiling"));
            if (State->Ceiling.IsValid()) State->Ceiling->Destroy();
            Next(EStep::Clear); break;
        case EStep::Clear:
            if (Age>.75) Shot(TEXT("standing.png"));
            if (Age<1.05) break;
            if (W->bIsCrouched) return End(false,TEXT("did not stand after clearance"));
            SetControlRotation(FRotator(-8,166,0)); UpdateInteractionPrompt(); Interact();
            if (!Click(Old ? TEXT("BedRomance") : Female ? TEXT("BedSitLeft") : TEXT("BedSitRight"))) return End(false,TEXT("bed entry"));
            State->Minute=District->GetClock().Minute;
            Next(EStep::Enter); break;
        case EStep::Enter:
            if (Age>.6) Shot(TEXT("approach.png"));
            if (Age<7.5 || (!Old && RestPhase!=ERestPhase::Seated && Age<14.)) break;
            Next(EStep::Sitting); break;
        case EStep::Sitting:
            if (Age>.2) Shot(TEXT("seated.png"));
            if (Age<2.) break;
            if (Old) { if (!Click(TEXT("BedLeave"))) return End(false,TEXT("baseline exit")); Next(EStep::Walk); }
            else { if (!IsShowingMenu()) Interact(); if (!Click(TEXT("RestRecline"))) return End(false,TEXT("lie down")); Next(EStep::Lie); }
            break;
        case EStep::Lie:
            if (Age>1.) Shot(TEXT("lying-down.png"));
            if (Age>3.5) Next(EStep::Rest); break;
        case EStep::Rest:
            Shot(TEXT("settled.png"));
            if (Age<3.) break;
            if (District->GetClock().Minute-State->Minute>55) return End(false,TEXT("unrequested clock advance"));
            TogglePauseMenu();
            Next(EStep::Leave); break;
        case EStep::Leave:
            if (Age>1.4) Shot(TEXT("getting-up.png"));
            if (Age<4.) break;
            if (IsMoveInputIgnored() || IsShowingMenu() || HomeScene!=EHomeScene::None) return End(false,TEXT("release control"));
            SetControlRotation(FRotator(-12,90,0));
            if (UpdateInteractionPrompt().Action!=TEXT("Use bedside")) return End(false,TEXT("bed target from foot"));
            Interact();
            if (!Click(Female ? TEXT("BedSitLeft") : TEXT("BedSitRight"))) return End(false,TEXT("re-enter from foot"));
            Next(EStep::Interrupted); break;
        case EStep::Interrupted:
            if (Age>7.) return End(false,TEXT("interruption setup"));
            if (RestPhase!=ERestPhase::Sit || RestProgress<.36f) break;
            TogglePauseMenu(); Next(EStep::Recovered); break;
        case EStep::Recovered:
            if (HomeScene!=EHomeScene::None || IsMoveInputIgnored()) break;
            UpdateInteractionPrompt(); Interact();
            if (!Click(TEXT("BedSleep"))) return End(false,TEXT("explicit sleep choice"));
            State->Minute=District->GetClock().Minute;
            Next(EStep::Sleep); break;
        case EStep::Sleep:
            if (Age>18.) return End(false,TEXT("sleep and wake timeout"));
            if (HomeScene!=EHomeScene::None) break;
            if (IsMoveInputIgnored() || District->GetClock().Minute<State->Minute+60) return End(false,TEXT("explicit sleep and regain control"));
            Next(EStep::Walk); break;
        case EStep::Walk:
            if (State->WalkFrom.IsZero()) State->WalkFrom=W->GetActorLocation();
            W->AddMovementInput(FVector::ForwardVector);
            if (Age>1.2) return End(FVector::Dist2D(W->GetActorLocation(),State->WalkFrom)>20.,TEXT("ordinary movement after activity"));
            break;
        }
        return true;
    }));
}

void ARiverfrontPlayerController::RunBedActivitiesReview(const FString& Folder)
{
    enum class EVisit { Title, Bed, Fight, Camera, Retake, Keep, Archive, Invite, Answer, ChangeMind, Return, Kiss, Night, Finish, Sleep, Clothes, SelectCovered, CheckCovered, Change, Shop, Shelf, Back };
    struct FCheck
    {
        EVisit Step=EVisit::Title;
        double Start=FPlatformTime::Seconds();
        bool bOpenEyesShot=false, bPillowShot=false, bKissShot=false, bTrialShot=false, bHugShot=false, bChanging=false, bSelected=false, bTaken=false;
        bool RetriedInvite=false;
        int32 Garment=0;
        double ChangeAt=0.;
        TArray<FName> Layers;
        int32 Shared=0;
        int64 StartMinute=0;
        double StartWorldTime=0.;
        FString FirstDraft;
        bool bMeasureFrames=FParse::Param(FCommandLine::Get(),TEXT("EveningFrameSample"));
        double LastFrame=0.;
        TArray<float> FrameMs;
    };
    auto Check=MakeShared<FCheck>();
    const bool bColdContinue=HasLocalProfile();
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this,[this,Check,Folder,bColdContinue](float)
    {
        const auto Fail=[&](const TCHAR* Why)
        {
            UE_LOG(LogTemp,Error,TEXT("Grand City bedside review failed at %d: %s"),int32(Check->Step),Why);
            FPlatformMisc::RequestExitWithStatus(false,1); return false;
        };
        if (FPlatformTime::Seconds()-Check->Start>135.) return Fail(TEXT("timeout"));
        const auto Click=[&](FName Key) { return PressMorningButton(Overlay,Key); };
        const auto Curve=[](const ARiverfrontCharacter* Resident,FName Name)
        {
            const auto* Pose=Resident->FindComponentByClass<UPoseableMeshComponent>();
            if (!Pose || !Pose->IsVisible()) return -1.f;
            const auto* Weight=Pose->ActiveMorphTargets.Find(Pose->FindMorphTarget(Name));
            return Weight && Pose->MorphTargetWeights.IsValidIndex(*Weight) ? Pose->MorphTargetWeights[*Weight] : 0.f;
        };
        const auto Bed=[&]()
        {
            SetControlRotation(FRotator(-8,166,0));
            if (UpdateInteractionPrompt().Action!=TEXT("Use bedside")) return false;
            Interact();
            return FindMorningControl(Overlay,TEXT("BedSleep")).IsValid();
        };
        const auto Shot=[&](const TCHAR* Name)
        {
            FScreenshotRequest::RequestScreenshot(Folder / Name,true,false,false,FIntRect(),true);
        };
        auto* Walker=Cast<ARiverfrontCharacter>(GetPawn());
        const auto* Mode=GetWorld()->GetAuthGameMode<ARiverfrontGameMode>();
        auto* District=Mode?Mode->GetDistrict():nullptr;
        switch (Check->Step)
        {
        case EVisit::Title:
            if (!HasLocalProfile())
            {
                auto Name=FindMorningControl(Overlay,TEXT("MorningName"));
                if (!Name) return true;
                if (FParse::Param(FCommandLine::Get(),TEXT("BedReviewArjun"))) Click(TEXT("ProfileGenderFemale"));
                StaticCastSharedPtr<SEditableTextBox>(Name)->SetText(FText::FromString(TEXT("Bedside Playtest")));
                if (!Click(TEXT("MorningCreateProfile"))) return Fail(TEXT("create profile"));
                return true;
            }
            if (!Click(TEXT("MorningStart"))) return true;
            Check->Step=EVisit::Bed; break;
        case EVisit::Bed:
            if (bWaking || !Walker || !Partner.IsValid() || !District || !Walker->GetCharacterMovement()->IsMovingOnGround()) return true;
            if (!Walker->TeleportTo(FRiverfrontFirstMorningWorld::Bedside(),FRotator::ZeroRotator)) return Fail(TEXT("approach bed"));
            if (bColdContinue)
            {
                const auto* Profile=RiverfrontLife::Load(ProfileSlot);
                if (!Profile || Profile->PhoneWallpaper.IsEmpty() || IFileManager::Get().FileSize(*(AlbumDirectory()/Profile->PhoneWallpaper))<1000
                    || !Bed() || !Click(TEXT("BedAlbum")) || !FindMorningControl(Overlay,TEXT("BedSetWallpaper")))
                    return Fail(TEXT("saved album and wallpaper after relaunch"));
                if (FParse::Param(FCommandLine::Get(),TEXT("BedReviewLayers")))
                {
                    const auto* Look=RiverfrontLife::PartnerAppearance(*Profile);
                    if (Look->EquippedOutfit!=TEXT("tee-ecru") || Look->EquippedBottom!=RiverfrontLife::Underwear
                        || !Look->EquippedInnerBottom.IsNone() || !Look->EquippedInnerTop.IsNone() ||
                        !Look->EquippedSocks.IsNone() || !Look->EquippedShoes.IsNone() || Partner->GetWardrobeOutfit()!=Look->EquippedOutfit)
                        return Fail(TEXT("relaunch restored individual partner layers"));
                }
                UE_LOG(LogTemp,Display,TEXT("Grand City bedside album passed after relaunch: %s"),*Profile->PhoneWallpaper);
                FPlatformMisc::RequestExitWithStatus(false,0); return false;
            }
            if (FParse::Param(FCommandLine::Get(),TEXT("BedReviewEvening")))
            {
                TogglePauseMenu();
                for (int32 Hour=0; Hour<14; ++Hour)
                    if (!Click(TEXT("AdvanceTimeHour"))) return Fail(TEXT("set up evening through the pause menu"));
                ResumeDrive();
            }
            Check->Shared=RiverfrontLife::Load(ProfileSlot)->SharedPartnerActivities;
            Check->StartMinute=District->GetClock().Minute;
            Check->StartWorldTime=GetWorld()->GetTimeSeconds();
            if (!Bed() || !Click(TEXT("BedPillows"))) return Fail(TEXT("start first rally"));
            TogglePauseMenu();
            if (HomeScene!=EHomeScene::None || IsMoveInputIgnored()) return Fail(TEXT("truce and return to control"));
            if (!Bed() || !Click(TEXT("BedPillows")) || HomeScene!=EHomeScene::PillowFight) return Fail(TEXT("start pillow fight"));
            Check->Step=EVisit::Fight; break;
        case EVisit::Fight:
            if (HomeScene==EHomeScene::None)
            {
                if (PillowRound!=3 || PillowDodges<1 || IsMoveInputIgnored()) return Fail(TEXT("rounds, dodge and input restoration"));
                Check->Step=EVisit::Camera; break;
            }
            if (PillowBeat==EPillowBeat::Ready) Interact();
            if (PillowBeat==EPillowBeat::Reply && GetWorld()->GetTimeSeconds()-BedBeatStart>.39 && PillowRound!=1) PillowDodge();
            if (PillowBeat==EPillowBeat::Swing && !Check->bPillowShot && GetWorld()->GetTimeSeconds()-BedBeatStart>.36)
            {
                Shot(TEXT("pillow-fight.png")); Check->bPillowShot=true;
            }
            break;
        case EVisit::Camera:
            if (!Bed() || !Click(TEXT("BedPhoto")) || !Click(TEXT("BedPose0"))) return Fail(TEXT("pose timer"));
            Check->Step=EVisit::Retake; break;
        case EVisit::Retake:
            if (!IsShowingMenu()) return true;
            Check->FirstDraft=DraftPhoto;
            if (IFileManager::Get().FileSize(*DraftPhoto)<1000 || !Click(TEXT("BedRetake"))
                || IFileManager::Get().FileExists(*Check->FirstDraft) || !Click(TEXT("BedPose2"))) return Fail(TEXT("retake"));
            Check->Step=EVisit::Keep; break;
        case EVisit::Keep:
            if (!IsShowingMenu()) return true;
            if (!Check->bTrialShot)
            {
                Shot(TEXT("phone-review.png")); Check->bTrialShot=true; return true;
            }
            if (FScreenshotRequest::IsScreenshotRequested()) return true;
            if (!Click(TEXT("BedWallpaper"))) return Fail(TEXT("keep and use wallpaper"));
            Check->Step=EVisit::Archive; break;
        case EVisit::Archive:
        {
            auto* Saved=RiverfrontLife::Load(ProfileSlot);
            if (!Saved || Saved->PhoneWallpaper.IsEmpty() || IFileManager::Get().FileSize(*(AlbumDirectory()/Saved->PhoneWallpaper))<1000)
                return Fail(TEXT("persistent photo and wallpaper"));
            if (!Bed() || !Click(TEXT("BedAlbum")) || !FindMorningControl(Overlay,TEXT("BedSetWallpaper")) || !Click(TEXT("RoutineBack")))
                return Fail(TEXT("open album"));
            Check->Step=EVisit::Invite; break;
        }
        case EVisit::Invite:
            if (!Bed() || !Click(TEXT("BedRomance"))) return Fail(TEXT("approach for invitation"));
            TogglePauseMenu();
            if (HomeScene!=EHomeScene::None || IsMoveInputIgnored() || !Bed() || !Click(TEXT("BedRomance")))
                return Fail(TEXT("decline and invite again"));
            Check->Step=EVisit::Answer; break;
        case EVisit::Answer:
            SetControlRotation(FRotator(-10,89,0));
            if (!IsShowingMenu()) return true;
            if (Check->RetriedInvite && FParse::Param(FCommandLine::Get(),TEXT("EveningPortraitQA")))
            {
                auto* Arm=Walker->FindComponentByClass<USpringArmComponent>();
                auto* Camera=Walker->FindComponentByClass<UCameraComponent>();
                const FVector Heads=(Walker->BedBone(TEXT("Head"))+Partner->BedBone(TEXT("Head")))*.5;
                Arm->TargetOffset=Heads-Walker->GetActorLocation()-FVector(0.,0.,18.);
                Arm->SocketOffset=FVector::ZeroVector;
                Arm->TargetArmLength=135.f;
                Camera->SetFieldOfView(46.f);
            }
            if (!Click(TEXT("BedKiss"))) return Fail(TEXT("respond to invitation"));
            Check->Step=Check->RetriedInvite ? EVisit::Kiss : EVisit::ChangeMind; break;
        case EVisit::ChangeMind:
            if (GetWorld()->GetTimeSeconds()-BedBeatStart<.85) return true;
            TogglePauseMenu(); Check->Step=EVisit::Return; break;
        case EVisit::Return:
            if (HomeScene!=EHomeScene::None) return true;
            if (IsMoveInputIgnored() || RiverfrontLife::Load(ProfileSlot)->SharedPartnerActivities!=Check->Shared+2)
                return Fail(TEXT("interrupt kiss before contact"));
            SetControlRotation(FRotator(-12,90,0)); UpdateInteractionPrompt(); Interact();
            if (!Click(TEXT("BedRomance"))) return Fail(TEXT("retry after withdrawing"));
            Check->RetriedInvite=true; Check->Step=EVisit::Answer; break;
        case EVisit::Kiss:
            if (!Check->bOpenEyesShot && GetWorld()->GetTimeSeconds()-BedBeatStart>.55
                && FParse::Param(FCommandLine::Get(),TEXT("EveningPortraitQA")))
            {
                Shot(TEXT("evening-anticipation.png")); Check->bOpenEyesShot=true;
            }
            if (RomanceBeat==ERomanceBeat::LeanIn && GetWorld()->GetTimeSeconds()-BedBeatStart>1.85 && !Check->bKissShot)
            {
                UE_LOG(LogTemp,Display,TEXT("Evening contact check: outer lip separation %.1f cm; head joints %.1f cm"),
                    FVector::Distance(Walker->LipPoint(),Partner->LipPoint()),
                    FVector::Distance(Walker->BedBone(TEXT("Head")),Partner->BedBone(TEXT("Head"))));
                if (FVector::Distance(Walker->LipPoint(),Partner->LipPoint())>3.
                    || FVector::Distance(Walker->BedBone(TEXT("Head")),Partner->BedBone(TEXT("Head")))<18.)
                    return Fail(TEXT("kiss contact and facial clearance"));
                const float A=Curve(Walker,TEXT("EveningBlink")), B=Curve(Partner.Get(),TEXT("EveningBlink"));
                UE_LOG(LogTemp,Display,TEXT("Evening eyelid closure: %.2f, %.2f"),A,B);
                if (A<.90f || B<.90f || Curve(Walker,TEXT("EveningSmile"))>.1f) return Fail(TEXT("eyelid and lip timing"));
                Shot(TEXT("quiet-kiss.png")); Check->bKissShot=true;
            }
            if (!IsShowingMenu()) return true;
            if (!Click(TEXT("BedEmbrace"))) return Fail(TEXT("accept embrace"));
            Check->Step=EVisit::Night; break;
        case EVisit::Night:
            if (RomanceBeat!=ERomanceBeat::Embrace || !PlayerCameraManager || GetViewTarget()!=Walker
                || (PlayerCameraManager->bEnableFading && PlayerCameraManager->FadeAmount>.01f))
                return Fail(TEXT("continuous visible embrace"));
            if (GetWorld()->GetTimeSeconds()-BedBeatStart<3.1) return true;
            if (!Check->bHugShot)
            {
                const double A=FVector::Distance(Walker->BedBone(TEXT("Handr")),Partner->BedBone(TEXT("Shoulderr")));
                const FVector Sleeve=FMath::Lerp(Walker->BedBone(TEXT("Shoulderr")),Walker->BedBone(TEXT("Elbowr")),.35);
                const double B=FVector::Distance(Partner->BedBone(TEXT("Handl")),Sleeve);
                UE_LOG(LogTemp,Display,TEXT("Grand City embrace wrist to far shoulder %.1f cm, responding wrist to upper arm %.1f cm"),A,B);
                if (A>18. || B>18.) return Fail(TEXT("paired shoulder and upper sleeve contact"));
                const float Left=Curve(Walker,TEXT("EveningHandL")), Right=Curve(Walker,TEXT("EveningHandR"));
                const float Other=Curve(Partner.Get(),TEXT("EveningHandL")), Smile=Curve(Partner.Get(),TEXT("EveningSmile"));
                UE_LOG(LogTemp,Display,TEXT("Evening hands: resting %.2f, shoulder %.2f, partner sleeve %.2f, smile %.2f"),Left,Right,Other,Smile);
                const float LookR=Curve(Walker,TEXT("EveningGazeR")), LookL=Curve(Partner.Get(),TEXT("EveningGazeL"));
                if (LookR<.1f || LookL<.1f || Curve(Walker,TEXT("EveningGazeL"))>.01f
                    || Curve(Partner.Get(),TEXT("EveningGazeR"))>.01f) return Fail(TEXT("gaze toward the other resident"));
                if (Right<.7f || Other<.45f || Other>.6f || Left<.15f || Left>.4f || Smile<.45f) return Fail(TEXT("reciprocal hand and cheek shapes"));
                Shot(TEXT("evening-embrace.png")); Check->bHugShot=true; return true;
            }
            if (Check->bMeasureFrames)
            {
                const double Age=GetWorld()->GetTimeSeconds()-BedBeatStart;
                const double Now=FPlatformTime::Seconds();
                if (Age<4.) return true;
                if (Check->LastFrame>0.) Check->FrameMs.Add(float(1000.*(Now-Check->LastFrame)));
                Check->LastFrame=Now;
                if (Age<10.) return true;
                if (Check->FrameMs.Num()<20) return Fail(TEXT("insufficient embrace frames"));
                Check->FrameMs.Sort();
                const int32 N=Check->FrameMs.Num();
                UE_LOG(LogTemp,Display,TEXT("Evening embrace frame time: %d frames, median %.2f ms, p95 %.2f ms"),N,
                    Check->FrameMs[N/2],Check->FrameMs[FMath::CeilToInt(N*.95)-1]);
                Check->bMeasureFrames=false;
            }
            if (FScreenshotRequest::IsScreenshotRequested()) return true;
            Interact();
            if (!Click(TEXT("BedLinger"))) return Fail(TEXT("stay together in view"));
            TogglePauseMenu();
            Check->Step=EVisit::Finish; break;
        case EVisit::Finish:
            if (HomeScene==EHomeScene::Romance && RestPhase==ERestPhase::Rise) return true;
            if (!Walker || !District || HomeScene!=EHomeScene::None || Walker->IsSeatedInPlace() || Partner->IsSeatedInPlace()
                || IsMoveInputIgnored() || FMath::Abs((District->GetClock().Minute-Check->StartMinute)
                    -(GetWorld()->GetTimeSeconds()-Check->StartWorldTime)*RiverfrontCalendar::GameMinutesPerSecond)>3.
                || RiverfrontLife::Load(ProfileSlot)->SharedPartnerActivities!=Check->Shared+3)
                return Fail(TEXT("end scenes, clock and relationship persistence"));
            SetControlRotation(FRotator(-12,90,0)); UpdateInteractionPrompt(); Interact();
            if (!Click(TEXT("BedSleep")) || HomeScene!=EHomeScene::BedRest) return Fail(TEXT("original sleep choice"));
            Check->Step=EVisit::Sleep; break;
        case EVisit::Sleep:
            if (HomeScene==EHomeScene::BedRest) return true;
            if (FParse::Param(FCommandLine::Get(),TEXT("BedReviewLayers")))
            {
                Check->Step=EVisit::Clothes;
                return true;
            }
            UE_LOG(LogTemp,Display,TEXT("Grand City bedside review passed: partner=%s rounds=%d dodged=%d photo retained, retake, album, wallpaper, kiss, visible embrace and return to control."),Partner->PartnerName(),PillowRound,PillowDodges);
            FPlatformMisc::RequestExitWithStatus(false,0); return false;
        case EVisit::Clothes:
        {
            const auto At=FRiverfrontFirstMorningWorld::HomePoint;
            if (!Walker->TeleportTo(At(83,498,95),FRotator::ZeroRotator)
                || !Partner->TeleportTo(At(110,576,95),FRotator::ZeroRotator)) return Fail(TEXT("wardrobe marks"));
            SetControlRotation(FRotator(-7,(Partner->GetActorLocation()-Walker->GetActorLocation()).Rotation().Yaw,0));
            if (UpdateInteractionPrompt().Subject!=Partner->PartnerName()) return Fail(TEXT("partner interaction"));
            Interact();
            if (!Click(TEXT("PartnerWardrobe"))) return Fail(TEXT("open assisted wardrobe"));
            Check->Step=EVisit::SelectCovered; break;
        }
        case EVisit::SelectCovered:
            if (!Click(TEXT("LifeItem.boxer-briefs"))) return Fail(TEXT("select covered briefs in partner list"));
            Check->Step=EVisit::CheckCovered; break;
        case EVisit::CheckCovered:
        {
            const auto Button=FindMorningControl(Overlay,TEXT("LifeDress"));
            if (!Button || Button->IsEnabled()) return Fail(TEXT("covered partner layer is selectable for removal"));
            Shot(TEXT("assisted-wardrobe.png"));
            Check->Layers={Partner->GetWardrobeOutfit(),Partner->GetWardrobeBottom(),RiverfrontLife::StreetShoes,
                RiverfrontLife::CottonSocks,RiverfrontLife::Briefs};
            if (Partner->GetAvatarGender()==ERiverfrontGender::Female) Check->Layers.Add(RiverfrontLife::SportsBra);
            Check->Step=EVisit::Change; break;
        }
        case EVisit::Change:
        {
            const bool bRemove=Check->Garment<Check->Layers.Num();
            const FName Id=bRemove ? Check->Layers[Check->Garment] : FName(TEXT("tee-ecru"));
            if (!Check->bChanging)
            {
                if (!Check->bSelected)
                {
                    if (!Click(FName(*(TEXT("LifeItem.")+Id.ToString())))) return Fail(TEXT("select partner layer"));
                    Check->bSelected=true; return true;
                }
                if (!Click(TEXT("LifeDress"))) return Fail(TEXT("use selected garment action"));
                if (!bRemove && !Check->bTaken)
                {
                    if (!Walker->HasHeldWardrobeProp(Id)) return Fail(TEXT("take a clean garment in helper’s hand"));
                    Check->bTaken=true; return true;
                }
                Check->bChanging=true;
                Check->ChangeAt=FPlatformTime::Seconds();
                return true;
            }
            if (FPlatformTime::Seconds()-Check->ChangeAt<3.5) return true;
            const auto* Saved=RiverfrontLife::Load(ProfileSlot);
            const auto* Item=RiverfrontLife::FindItem(Id);
            if (!Saved || !Item || !Saved->PartnerLayers.Contains(Item->Slot) || !Saved->PartnerHeldItem.IsNone()
                || Saved->PartnerLayers.FindRef(Item->Slot)!=(bRemove ? Item->Slot==ERiverfrontWearSlot::Top ? RiverfrontLife::BaseLayer :
                    Item->Slot==ERiverfrontWearSlot::Bottom ? RiverfrontLife::Underwear : NAME_None : Id)
                || Saved->EquippedOutfit!=Walker->GetWardrobeOutfit() || Saved->EquippedBottom!=Walker->GetWardrobeBottom())
                return Fail(TEXT("independent partner wardrobe save"));
            ++Check->Garment;
            Check->bChanging=false;
            Check->bSelected=false;
            if (bRemove && Check->Garment==Check->Layers.Num())
            {
                bool bFoundation=false;
                TInlineComponentArray<USkeletalMeshComponent*> Parts(Partner.Get());
                for (auto* Part : Parts)
                {
                    const int32 Skin=Part->GetMaterialIndex(TEXT("bare_lower_skin")), Brief=Part->GetMaterialIndex(TEXT("underwear_knit"));
                    if (Part->IsVisible() && Skin!=INDEX_NONE && Brief!=INDEX_NONE)
                        bFoundation|=Part->IsMaterialSectionShown(Skin,0) && !Part->IsMaterialSectionShown(Brief,0);
                }
                if (!bFoundation || Partner->GetWardrobeOutfit()!=RiverfrontLife::BaseLayer) return Fail(TEXT("empty layers on rendered partner"));
            }
            if (bRemove) break;
            if (!Click(TEXT("LifeClose")) || Partner->GetWardrobeOutfit()!=Id || IsMoveInputIgnored() || IsShowingMenu())
                return Fail(TEXT("close assisted wardrobe"));
            const FVector Fitting=FRiverfrontFirstMorningWorld::FittingRoomPoint();
            if (!Walker->TeleportTo(Fitting,FRotator(0,90,0)) || !Partner->TeleportTo(Fitting+FVector(105,18,0),FRotator(0,-90,0)))
                return Fail(TEXT("fitting room marks"));
            SetControlRotation(FRotator(-7,(FRiverfrontFirstMorningWorld::ShopMirrorCentre()-Fitting).Rotation().Yaw,0));
            UpdateInteractionPrompt();
            Interact();
            Check->Step=EVisit::Shop; break;
        }
        case EVisit::Shop:
            if (!Click(TEXT("LifePartnerCollection"))) return Fail(TEXT("fitting room partner collection"));
            Check->Step=EVisit::Shelf; break;
        case EVisit::Shelf:
            if (!Click(TEXT("ShopPartnerWardrobe"))) return Fail(TEXT("assisted fitting room entrance"));
            Check->Step=EVisit::Back; break;
        case EVisit::Back:
            if (!Click(TEXT("LifeItem.tee-ecru")) || !Click(TEXT("LifeClose")) || IsShowingMenu() || IsMoveInputIgnored())
                return Fail(TEXT("leave fitting room with chosen clothes"));
            UE_LOG(LogTemp,Display,TEXT("Grand City bedside review passed: partner=%s. Tested on-screen embrace and all %d worn garments through partner wardrobe, including re-dressing and the Sutra fitting room."),Partner->PartnerName(),Check->Layers.Num());
            FPlatformMisc::RequestExitWithStatus(false,0); return false;
        }
        return true;
    }));
}

// Home routines share the same isolated profile and real Slate controls as the morning review.
void ARiverfrontPlayerController::RunHomeRoutineReview(bool bContinue, const FString& Folder)
{
    enum class EStep { Start, Wake, Bath, Shower, Meal, FinishMeal, Couch, Film, Dress, Sleep, Shop, TryOn, Buy, Saved };
    struct FReview
    {
        EStep Step = EStep::Start;
        double Ready = FPlatformTime::Seconds() + .7;
        double Deadline = FPlatformTime::Seconds() + 115.;
        TArray<FVector> Route;
        int32 Leg = 0;
        bool bCaughtSleeper = false;
        bool bFilmCaptured = false, bMealSeated = false;
        bool bGiftCaptured = false;
    };
    const auto Review = MakeShared<FReview>();
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this, Review, Folder, bContinue](float)
    {
        const double Now = FPlatformTime::Seconds();
        const auto Fail = [&](const TCHAR* Reason)
        {
            const FString Position = GetPawn() ? GetPawn()->GetActorLocation().ToCompactString() : TEXT("none");
            UE_LOG(LogTemp, Error, TEXT("Grand City home review failed: %s stage=%d leg=%d at %s prompt=%s"),
                Reason, int32(Review->Step), Review->Leg, *Position, *PlacePrompt());
            FPlatformMisc::RequestExitWithStatus(false,1);
            return false;
        };
        if (Now > Review->Deadline) return Fail(TEXT("timed out"));
        if (Now < Review->Ready) return true;
        const auto Next = [&](EStep Step) { Review->Step=Step; Review->Ready=Now+.22; };
        const auto Button = [&](FName Tag) { return PressMorningButton(Overlay,Tag); };
        const auto Shot = [&](const TCHAR* Name)
        {
            FScreenshotRequest::RequestScreenshot(Folder / Name, true, false, false, FIntRect(), true);
        };
        auto* Walker = Cast<ARiverfrontCharacter>(GetPawn());
        auto* Person = Partner.Get();
        auto* Mode = GetWorld()->GetAuthGameMode<ARiverfrontGameMode>();
        auto* World = Mode ? Mode->GetDistrict() : nullptr;
        if (!Walker || !World) return Fail(TEXT("missing player or district"));
        const auto Aim = [&](const FVector& Point) -> FRiverfrontInteractionPrompt
        {
            SetControlRotation(FRotator(-7., (Point-Walker->GetActorLocation()).Rotation().Yaw, 0.));
            return UpdateInteractionPrompt();
        };
        const auto WalkRoute = [&]
        {
            if (!Review->Route.IsValidIndex(Review->Leg)) return true;
            const FVector Delta = Review->Route[Review->Leg] - Walker->GetActorLocation();
            if (Delta.Size2D() <= 23.)
            {
                ++Review->Leg;
                Walker->GetCharacterMovement()->StopMovementImmediately();
            }
            else
            {
                SetControlRotation(FRotator(-8.,Delta.Rotation().Yaw,0.));
                Walker->AddMovementInput(Delta.GetSafeNormal2D(),1.f);
            }
            return false;
        };
        const auto At = FRiverfrontFirstMorningWorld::HomePoint;
        switch (Review->Step)
        {
        case EStep::Start:
            if (!HasLocalProfile())
            {
                const auto Name = FindMorningControl(Overlay,TEXT("MorningName"));
                if (!Name || bContinue) return Fail(TEXT("new isolated profile"));
                StaticCastSharedPtr<SEditableTextBox>(Name)->SetText(FText::FromString(TEXT("Home Playtest")));
                if (!Button(TEXT("MorningCreateProfile")) || !HasLocalProfile()) return Fail(TEXT("create profile button"));
                Review->Ready=Now+.32;
                return true;
            }
            if (!Button(TEXT("MorningStart"))) return Fail(TEXT("Start or Continue button"));
            Next(EStep::Wake);
            return true;
        case EStep::Wake:
            if (bWaking || !Walker->GetCharacterMovement()->IsMovingOnGround()) return true;
            if (!Person) return Fail(TEXT("partner spawned at home"));
            if (bContinue)
            {
                const auto* Saved = RiverfrontLife::Load(ProfileSlot);
                if (!Saved || Saved->PartnerTop != TEXT("partner-jacket-ink") || Saved->BankRupees != 496650
                    || Saved->FilmBookmarks.FindRef(TEXT("RiverLights")) < 4000 ||
                    Person->GetWardrobeOutfit() != Saved->PartnerTop || Saved->LastBathMinute <= RiverfrontCalendar::Morning)
                    return Fail(TEXT("cold resume of gift, film and shower"));
                UE_LOG(LogTemp,Display,TEXT("Grand City home cold continue passed: gift worn, film saved and last shower restored."));
                FPlatformMisc::RequestExitWithStatus(false,0);
                return false;
            }
            TogglePauseMenu();
            {
                const int64 Before = World->GetClock().Minute;
                if (!Button(TEXT("AdvanceTimeHour")) || World->GetClock().Minute != Before+60)
                    return Fail(TEXT("manual pause-menu one-hour advance"));
                for (int32 Hour=1; Hour<24; ++Hour)
                    if (!Button(TEXT("AdvanceTimeHour"))) return Fail(TEXT("advance through midnight"));
                if (World->GetClock().Minute != Before+1440 || HygienePercent(World->GetClock().Minute) != 0 ||
                    !Button(TEXT("MorningStart"))) return Fail(TEXT("date, hygiene and resume"));
            }
            Review->Route = {At(248,546,95), At(250,303,95), FRiverfrontFirstMorningWorld::ShowerPoint()};
            Next(EStep::Bath);
            return true;
        case EStep::Bath:
            if (!WalkRoute()) return true;
            if (Aim(At(250,80,95)).Action != TEXT("Take a shower")) return Fail(TEXT("walk-up shower prompt"));
            Interact();
            if (!bShowering) return Fail(TEXT("shower starts"));
            Shot(TEXT("home-shower.png"));
            Next(EStep::Shower);
            return true;
        case EStep::Shower:
            if (bShowering) return true;
            if (HygienePercent(World->GetClock().Minute) < 99 || IsMoveInputIgnored())
                return Fail(TEXT("shower restores hygiene and control"));
            Review->Route = {At(250,302,95), At(247,515,95), At(-86,515,95), FRiverfrontFirstMorningWorld::DinnerPoint()};
            Review->Leg = 0;
            Next(EStep::Meal);
            return true;
        case EStep::Meal:
            if (!WalkRoute()) return true;
            if (!Person || !Aim(At(73,191,95)).Action.Contains(TEXT("meal together"))) return Fail(TEXT("dining table prompt"));
            Interact();
            if (HomeScene != EHomeScene::Meal || RestPhase!=ERestPhase::Approach)
                return Fail(TEXT("shared seated meal"));
            Next(EStep::FinishMeal);
            return true;
        case EStep::FinishMeal:
            if (HomeScene != EHomeScene::None)
            {
                if (!Review->bMealSeated && RestPhase==ERestPhase::Seated && Walker->IsSeatedInPlace() && Person && Person->IsSeatedInPlace())
                {
                    Review->bMealSeated=true;
                    Shot(TEXT("home-dining-seated.png"));
                }
                return true;
            }
            if (!Review->bMealSeated) return Fail(TEXT("both residents reached their chair"));
            if (!ActivityText().Contains(TEXT("Shared a meal")) || IsMoveInputIgnored()) return Fail(TEXT("meal completed"));
            Review->Route = {At(-86,507,95), At(196,507,95), FRiverfrontFirstMorningWorld::TelevisionPoint()};
            Review->Leg = 0;
            Next(EStep::Couch);
            return true;
        case EStep::Couch:
            if (!WalkRoute()) return true;
            if (Aim(At(322,359,96)).Action != TEXT("Choose a film")) return Fail(TEXT("television interaction"));
            Interact();
            if (!Button(TEXT("RiverLights")) || HomeScene != EHomeScene::Film)
                return Fail(TEXT("start the documentary"));
            Next(EStep::Film);
            return true;
        case EStep::Film:
            if (HomeScene==EHomeScene::Film && (RestPhase==ERestPhase::Approach || RestPhase==ERestPhase::Sit)) return true;
            if (HomeScene!=EHomeScene::Film || !Walker->IsSeatedInPlace() || !Person || !Person->IsSeatedInPlace())
                return Fail(TEXT("two seated actors and a playing television"));
            if (!Review->bFilmCaptured && HomeFilmPlayer && HomeFilmPlayer->GetTime().GetTotalSeconds() >= 2.2)
            {
                Shot(TEXT("home-film.png"));
                Review->bFilmCaptured=true;
                return true;
            }
            if (!bPartnerAskedToSwitch) return true;
            if (!HomeFilmPlayer || HomeFilmPlayer->GetTime().GetTotalSeconds() < 5.
                || !HomeFilmTexture || HomeFilmTexture->GetWidth() < 320)
                return Fail(TEXT("Mac film decoding did not advance"));
            if (FScreenshotRequest::IsScreenshotRequested()) return true;
            Interact();
            if (!Button(TEXT("FilmBedtime")) || RestPhase!=ERestPhase::Rise)
                return Fail(TEXT("save film and get ready for bed"));
            Next(EStep::Dress);
            return true;
        case EStep::Dress:
            if (UsingFurniture()) return true;
            if (bPartnerChanging) return true;
            if (!Person) return Fail(TEXT("partner missing for bedtime"));
            if (const auto* Saved=RiverfrontLife::Load(ProfileSlot); Saved && Saved->bPartnerSleepwear)
            {
                if (Saved->FilmBookmarks.FindRef(TEXT("RiverLights")) < 4000 || Person->GetWardrobeOutfit()!=TEXT("tee-ecru"))
                    return Fail(TEXT("saved movie position or applied sleepwear"));
                if (!Walker->TeleportTo(FRiverfrontFirstMorningWorld::Bedside(), FRotator::ZeroRotator)) return Fail(TEXT("bedside"));
                Person->StopWalk();
                PlayWakeup();
                Review->bCaughtSleeper = Person->IsLyingOnBed();
                Next(EStep::Sleep);
                return true;
            }
            if (!Walker->TeleportTo(At(83,498,95),FRotator::ZeroRotator)) return Fail(TEXT("approach wardrobe"));
            Person->StopWalk();
            if (!Person->TeleportTo(At(110,576,95),FRotator::ZeroRotator)) return Fail(TEXT("partner wardrobe mark"));
            if (Aim(Person->GetActorLocation()).Subject!=Person->PartnerName()) return Fail(TEXT("partner wardrobe prompt"));
            Interact();
            if (!Button(TEXT("PartnerGetReady")) || !bPartnerChanging) return Fail(TEXT("assisted bedtime action"));
            return true;
        case EStep::Sleep:
            if (bWaking) return true;
            if (!Review->bCaughtSleeper || IsMoveInputIgnored() || !Person || Person->IsLyingOnBed())
                return Fail(TEXT("paired wakeup and control"));
            {
                const FVector Fitting = FRiverfrontFirstMorningWorld::FittingRoomPoint();
                if (!Walker->TeleportTo(Fitting,FRotator(0,90,0)) ||
                    !Person->TeleportTo(Fitting+FVector(105,18,0),FRotator(0,-90,0)))
                    return Fail(TEXT("shop fitting room marks"));
                Aim(FRiverfrontFirstMorningWorld::ShopMirrorCentre());
                Interact();
            }
            Next(EStep::Shop);
            return true;
        case EStep::Shop:
            if (!Button(TEXT("LifePartnerCollection")) || !Button(TEXT("partner-jacket-ink")))
                return Fail(TEXT("Sutra partner collection and jacket selection"));
            Next(EStep::TryOn);
            return true;
        case EStep::TryOn:
            if (!Button(TEXT("TryPartnerGarment")) || !bPartnerChanging) return Fail(TEXT("assisted shop fitting"));
            Next(EStep::Buy);
            return true;
        case EStep::Buy:
            if (bPartnerChanging) return true;
            if (!bPartnerPreview || !Person || Person->GetWardrobeOutfit()!=TEXT("partner-jacket-ink"))
                return Fail(TEXT("preview jacket"));
            if (!Review->bGiftCaptured)
            {
                Shot(TEXT("home-gift.png"));
                Review->bGiftCaptured=true;
                return true;
            }
            if (FScreenshotRequest::IsScreenshotRequested()) return true;
            if (!Button(TEXT("BuyPartnerBank"))) return Fail(TEXT("buy jacket from bank"));
            Next(EStep::Saved);
            return true;
        case EStep::Saved:
            if (const auto* Saved = RiverfrontLife::Load(ProfileSlot); !Saved || Saved->BankRupees!=496650 ||
                !Saved->PartnerOwnedItems.Contains(TEXT("partner-jacket-ink")) || Saved->OwnedItems.Contains(TEXT("partner-jacket-ink")))
                return Fail(TEXT("paid partner wardrobe isolation"));
            SaveLifeCheckpoint();
            UE_LOG(LogTemp,Display,TEXT("Grand City home review passed: manual hour, shower, film boredom and bookmark, bedtime and Sutra partner purchase."));
            FPlatformMisc::RequestExitWithStatus(false,0);
            return false;
        }
        return false;
    }));
}
#endif
