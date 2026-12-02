#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "RiverfrontCalendar.h"
#include "RiverfrontResidentAppearance.h"
#include "RiverfrontPlayerController.generated.h"

class SWidget;
class FReply;
class ACameraActor;
class ALevelSequenceActor;
class UMediaPlayer;
class UMediaTexture;
class UMediaSoundComponent;
class UProceduralMeshComponent;
enum class ERiverfrontLifeMenu : uint8;
enum class ERiverfrontPartnerAction : uint8;
enum class EFittingView : uint8 { Full, Face, Tailoring, Trousers, Feet };
class ARiverfrontWorld;
class ARiverfrontPedestrian;
class ARiverfrontPartner;

enum class ERiverSiteKind : uint8 { Visit, Tea, Print, Service, Wardrobe, ClothesShop, FittingRoom, Shuttle };
struct FRiverSite
{
    FName Id;
    FString Name, Action, Discovery;
    FVector Point;
    ERiverSiteKind Kind;
    float Reach;
    TOptional<double> StreetHeading;
};

struct FRiverfrontInteractionPrompt
{
    FString Action, Subject;
    FName Binding;
    TOptional<FVector> Anchor;
};

UCLASS()
class SABARMATIPROTOTYPE_API ARiverfrontPlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    bool IsShowingMenu() const { return Screen != EScreen::Playing; }
    void RefreshWardrobeMirror();
    bool SetFittingView(EFittingView Mode);

    void InteractWithPlace();
    void Interact();
    void OpenFocusedVehicleDoor();
    void Drowned();
    void NotifyResidentReaction(const ARiverfrontPedestrian& Person, int32 Count);
    FString PlacePrompt() const;
    FRiverfrontInteractionPrompt UpdateInteractionPrompt();
    const TArray<FRiverSite>& GetPlaces() const { return Sites; }
    const FRiverSite* Destination() const;
    FVector NextWaypoint() const;
    bool PillowDodge();
    bool TakingCouplePhoto() const;
    bool IsWaking() const { return bWaking; }
    FString NavigationText() const;
    FString ActivityText() const;
    bool HasHomeCalendar() const { return bLifeActive; }
    int32 HygienePercent(int64 Now) const;
    bool MapVisible() const { return bMiniMap; }
    bool ControlsVisible() const { return bControls; }
    int32 Discovered() const { return Visited.Num(); }
    virtual void PlayerTick(float DeltaSeconds) override;
#if !UE_BUILD_SHIPPING
    bool VerifyReviewProfile(float& RecordedTime) const;
#endif

    void AddYawInput(float Value) override;
    void AddPitchInput(float Value) override;

protected:
    void BeginPlay() override;
    void EndPlay(const EEndPlayReason::Type Reason) override;
    void SetupInputComponent() override;

private:
    enum class EScreen : uint8 { Title, Playing, Paused, Life };

    EScreen Screen = EScreen::Title;
    TSharedPtr<SWidget> Overlay;
    TWeakObjectPtr<ACameraActor> TitleCamera;
    FTimerHandle OpeningMenuTimer;
    double LookReadyAt = 0.0;
    float MouseSensitivity = 0.30f, MasterVolume=1.f;
    void ApplyVolume(float V);
    bool bSensitivityChanged = false;

    FString ProfileSlot = TEXT("SabarmatiPlayerProfileV1");
    FString LocalDisplayName;
    bool bUnreadableProfile = false;
    bool bTravelling = false;

    TArray<FRiverSite> Sites;
    TArray<FName> Visited;
    TArray<FVector> Checkpoints;
    int32 SelectedSite=INDEX_NONE, NextCheckpoint=INDEX_NONE;
    bool bMiniMap=true, bControls=false, bCitySites=false;
    float BestTrial=0.f;
    double TrialStart=0., MessageUntil=0.;
    FString InteractionMessage;
    enum class EInteraction : uint8 { None, Bed, Wardrobe, Place, Shower, Dinner, Television, Balcony, PorchRadio, VerandaSwing, BackyardBench, BackyardFirepit, Partner, Pedestrian, ParkedCar, Traffic };
    struct FInteractionTarget
    {
        EInteraction Kind = EInteraction::None;
        TWeakObjectPtr<AActor> Actor;
        int32 Site = INDEX_NONE;
        FVector Anchor = FVector::ZeroVector;

        bool Matches(const FInteractionTarget& Other) const
        {
            return Kind==Other.Kind && Actor==Other.Actor && Site==Other.Site;
        }
    };
    FInteractionTarget FindInteraction() const;
    FInteractionTarget ConfirmInteraction() const;
    FRiverfrontInteractionPrompt DescribeInteraction(const FInteractionTarget& Target) const;
    void UseInteraction(const FInteractionTarget& Target, bool bPlaceOnly);
    FInteractionTarget ShownInteraction;
    TWeakObjectPtr<APawn> ShownInteractionPawn;
    FVector ShownInteractionLocation=FVector::ZeroVector;
    uint64 ShownInteractionFrame=0;
    void BeginLifeSession();
    void FinishWakeup();
    void PlayWakeup();
    bool CanRestAtBed() const;
    void SaveLifeCheckpoint();
    void CommitLifeCheckpoint(const FVector& Location, float Yaw);
    bool CommitLifeClock(FRiverfrontClockState Clock, bool bBathed = false);
    void StartShower();
    void FinishShower();
    bool bShowering = false;
    bool bBungalowShower = false;
    FTimerHandle ShowerTimer;
    TWeakObjectPtr<ACameraActor> ShowerCamera;
    enum class EHomeScene : uint8 { None, Meal, Film, Balcony, VerandaSwing, BackyardBench, BackyardFirepit, PillowFight, CouplePhoto, Romance, BedRest, PorchDance };
    EHomeScene HomeScene = EHomeScene::None;
    bool bBungalowScene = false;
    class ARiverfrontCharacter* HomeWalker() const;
    bool StartHomeScene(EHomeScene Scene);
    void EndHomeScene();
    void FinishHomeVisit();
    bool UsingFurniture() const;
    void UpdateFurniture(float Seconds);
    void UpdateCozySit(float Seconds);
    void RiseFromFurniture();
    void OpenHomeFilmSource(int32 Film);
    void CloseHomeFilmSource(bool KeepBookmark);
    int32 RequestedFilm=INDEX_NONE;
    bool bWardrobeAfterFilm=false;
    float FurniturePose[2]={0.f,0.f};
    FVector FurnitureSeat[2];
    double FurnitureYaw[2]={0.,0.};
    double FurnitureStart=0.;
    TArray<FVector> FurnitureApproach[2];
    int32 FurnitureLeg[2]={0,0};
    void OpenBedMenu();
    void ChooseBedScene(EHomeScene Scene);
    void StartBedSleep();
    void InvitePorchDance();
    void StartPorchDance();
    void UpdatePorchDance(float Dt);
    void StopPorchDance();
    void CarRadio();
    bool PlaySharedTune(USceneComponent* Speaker);
    TWeakObjectPtr<class UAudioComponent> SharedTune;
    double DanceStart=-1., DanceStop=-1., RadioInvited=0.;
    bool bWalkerWest=false;
    enum class ERestPhase : uint8 { Approach, Sit, Seated, Recline, Settled, Rise };
    ERestPhase RestPhase = ERestPhase::Approach;
    float RestProgress = 0.f;
    float RestApproachTime = 0.f;
    bool bReachedFarAisle = false;
    bool bBedInvitation = false;
    float EveningBlend = 0.f;
    double ReleaseGestureAge = 0.;
    bool bLeftBed = false, bRestTogether = false, bSleepAfterRest = false, bBungalowBed = false;
    void StartBedRest(bool Left, bool Sleep);
    void UpdateBedRest(float DeltaSeconds);
    void ChooseRest(bool LieDown, bool Sleep);
    void OpenRestChoices();
    void RiseFromBed();
    void EndBedVisit();
    void UpdateBedActivity();
    FString BedPrompt() const;
    void BedInteract();
    void BeginPillowFight();
    void UpdatePillowFight(double Now);
    TWeakObjectPtr<class UProceduralMeshComponent> Pillows[2];
    enum class EPillowBeat : uint8 { Ready, Swing, Tease, Reply, Rest };
    EPillowBeat PillowBeat = EPillowBeat::Ready;
    int32 PillowRound = 0, PillowDodges = 0;
    double BedBeatStart = 0., DodgeStart = -10.;
    bool bReplyLanded = false;
    void BeginRomance();
    void UpdateRomance(double Age);
    void OpenRomanceChoice();
    void ChooseRomance(bool bEmbrace);
    enum class ERomanceBeat : uint8 { LeanIn, Close, Embrace };
    ERomanceBeat RomanceBeat = ERomanceBeat::LeanIn;
    bool bRomanceRecorded = false;
    float EmbraceAtKissStart = 0.f;
    void SetUpPhone();
    void OpenPhotoPoses();
    void SetAlbumWallpaper(FString Photo);
    void TakeCouplePhoto(int32 Pose);
    void UpdatePhoto(double Age);
    void ReviewPhoto();
    void KeepPhoto(bool bWallpaper);
    void RetakePhoto();
    void OpenPhoneAlbum(int32 Offset = 0);
    FString AlbumDirectory() const;
    FDelegateHandle PhotoCaptureHandle;
    void WritePhonePhoto(int32 Width, int32 Height, const TArray<FColor>& Pixels);
    void ReleasePhotoCapture();
    FString DraftPhoto;
    int32 PhotoPose = 0, PartnerPose = 0, AlbumIndex = 0;
    bool bPhotoRequested = false;
    int32 CountdownShown = 0;
    void OpenFilmMenu();
    void PlayHomeFilm(int32 Film);
    void StopHomeFilm(bool bKeepBookmark, bool bHeadToWardrobe = false);
    void KeepWatchingFilm();
    void TickHomeFilm();
    void ResumeFilmMenu();
    UFUNCTION() void FinishHomeFilm();
    int32 PlayingFilm = INDEX_NONE;
    int32 FilmBookmarkMs = 0;
    double FilmOpenedAt = 0.;
    double FilmWatchStart = 0.;
    bool bFilmStarted = false;
    bool bPartnerAskedToSwitch = false;
    bool bPartnerLeftFilm = false;
    bool bFilmPausedForMenu = false;
    FTimerHandle HomeSceneTimer;
    TWeakObjectPtr<class ARiverfrontCharacter> SceneWalker;
    TWeakObjectPtr<ARiverfrontPartner> ScenePartner;
    TWeakObjectPtr<ACameraActor> HomeSceneCamera;
    UPROPERTY(Transient) TObjectPtr<UMediaPlayer> HomeFilmPlayer;
    UPROPERTY(Transient) TObjectPtr<UMediaTexture> HomeFilmTexture;
    UPROPERTY(Transient) TObjectPtr<UMediaSoundComponent> HomeFilmAudio;
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> FilmSurface;
    void OpenWallet();
    void OpenLifeMenu(ERiverfrontLifeMenu Page);
    void ShowLifeOverlay(TSharedRef<SWidget> Menu);
    void CloseLifeMenu();
    void OpenPartnerCollection(bool bFittingRoom);
    void ShowPartnerCheckout(FName Item, bool bFittingRoom);
    void ClosePartnerCheckout();
    void BuyPartnerGarment(FName Item, bool bFromBank);
    void BeginPartnerChanging(FName Item, bool bFittingRoom);
    void TickPartnerChanging();
    void HelpPartnerGetReady();
    void OpenAssistedWardrobe();
    void RefreshAssistedWardrobe();
    void CloseAssistedWardrobe();
    bool CanAssistPartner(bool bFittingRoom) const;
    bool bPartnerChanging = false;
    bool bPartnerPreview = false;
    bool bChangeInShop = false;
    bool bChangingIntoSleepwear = false;
    FName ChangingPartnerTop, PriorPartnerTop;
    FTimerHandle PartnerChangeTimer;
    double PartnerChangeStart = 0.;
    int32 PartnerChangeStage = 0;
    void RefreshLifeAppearance();
    void PrepareFittingCamera();
    bool OpenWardrobeMirror(bool bAtShop=false);
    TWeakObjectPtr<class USceneCaptureComponent2D> MirrorCapture;
    FVector BeforeMirrorLocation = FVector::ZeroVector;
    EFittingView FittingView = EFittingView::Full;
    uint32 MirrorUpdates = 0;
    uint64 LastMirrorFrame = MAX_uint64;
    bool UpdatePrintDelivery(ERiverSiteKind Kind);
    void PointToChai();
    void GreetCompanion(ARiverfrontPedestrian& Person);
    TArray<TWeakObjectPtr<ARiverfrontPedestrian>> Neighbours;
    void SetUpPartner(const class URiverfrontLocalProfile& Profile);
    void OpenPartnerMenu();
    void ClosePartnerMenu();
    void ChoosePartnerAction(ERiverfrontPartnerAction Action);
    void UpdatePartnerActivity();
    bool RecordPartnerActivity(const FString& Feedback);
    bool FinishPartnerTea(const FRiverSite& Site);
    TWeakObjectPtr<ARiverfrontPartner> Partner;
    TWeakObjectPtr<ACameraActor> PartnerCamera;
    bool bPartnerFollowing = false;
    bool bPartnerTeaPlanned = false;
    bool HasLifeCheckpoint() const;
    bool bLifeActive = false;
    bool bParcelInHand = false;
    bool bParcelDelivered = false;
    bool bWaking = false;
    bool bHasExperiencedWake = false;
    bool bHaveLastCheckpoint = false;
    FVector LastLifeLocation = FVector::ZeroVector;
    float LastLifeYaw = 0.f;
    int64 LastSavedClockMinute = INDEX_NONE;
    int64 LastBathMinute = RiverfrontCalendar::Morning;
    FRotator BeforeFittingRotation = FRotator::ZeroRotator;
    FTransform FullOutfitView;
    FTimerHandle WakeupTimer, QuiltTimer, LifeSaveTimer;
    TWeakObjectPtr<ACameraActor> LifeCamera;
    TWeakObjectPtr<ALevelSequenceActor> WakeupSequence;
    void LoadSites();
    void CycleDestination();
    void TravelToDestination();
    void ToggleMap() { bMiniMap=!bMiniMap; }
    void ToggleControls() { bControls=!bControls; }
    void ToggleChallenge();
    bool SaveExploration();
    void Notice(const FString& Text);
    void SetMouseSensitivity(float Value);
    void LoadLocalProfile();
    FText CreateLocalProfile(const FString& RequestedName, ERiverfrontGender Gender = ERiverfrontGender::Male);
    bool HasLocalProfile() const { return !LocalDisplayName.IsEmpty(); }

    void ShowTitle();
    void ApplyGraphicsPreset(int32 Quality, bool bSave);
#if !UE_BUILD_SHIPPING
    void RunMorningReview();
    void RunBedActivitiesReview(const FString& Folder);
    void RunPostureReview(const FString& Folder);
    void RunRadioReview(const FString& Folder, bool Reopen);
    void RunPartnerReview(bool bContinue, const FString& Folder);
    void RunHomeRoutineReview(bool bContinue, const FString& Folder);
    void RunAwarenessReview();
    void RunErrandReview();
    void RunTrafficFlowReview();
    void RunNavigationReview();
    void RunRenderingBenchmark();
    void RunDistrictReview();
    void RunGaitReview();
    void RunSystemsReview();
    void RunGrandCityReview();
    void RunRiverReview();
    void RunImpactReview();
    void RunNeighbourhoodReview();
    int32 ReviewGraphicsPreset = INDEX_NONE;
    double LastStreetTravelMs=0.;
#endif
    void TogglePauseMenu();
    void CycleDistrictTime();
    void CycleDistrictWeather();
    void ToggleDistrictClock();
    void AdvanceLifeHour();
    FText AdvanceLifeHourLabel() const;
    void ShowMenu(EScreen Target);
    void ResumeDrive();
    FReply QuitDrive();
    void SaveLookPreference();
    void SwitchFreeRoamMap();
    void ReturnHome();
    void RestartAfterDrowning();
    void LoadFreeRoamMap(FString Options);
    void RemoveOverlay();
};
