#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "RiverfrontResidentAppearance.h"
#include "RiverfrontCharacter.generated.h"

class UAnimMontage;
class UCurveVector;

USTRUCT()
struct FRiverfrontTraversalSection
{
    GENERATED_BODY()

    FVector Start = FVector::ZeroVector;
    FVector End = FVector::ZeroVector;
    float From = 0.f;
    float To = 0.f;
    UPROPERTY(Transient) TObjectPtr<UCurveVector> Offset;
};

class UCameraComponent;
class USpringArmComponent;
class USceneComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
class UGroomComponent;
class UGroomBindingAsset;
class UStaticMesh;
class UStaticMeshComponent;
class UAnimSequence;
class UBlendSpace1D;
class UMaterialInterface;
class URiverfrontAvatarMotion;
class URiverfrontLocalProfile;
class UMeshComponent;
enum class ERiverfrontGarmentCut : uint8;

UCLASS()
class SABARMATIPROTOTYPE_API ARiverfrontCharacter : public ACharacter
{
    GENERATED_BODY()

public:
    ARiverfrontCharacter();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    FString GetWaterHint() const;
    bool CanUseWorldInteraction() const;
    void BeginSeatExit(const FVector& Seat,const FVector& Landing,const FVector& Out);
    void SetInCar(bool bInCar);
    void AdvanceFittingIdle(float DeltaSeconds);
    void SetFittingPose(bool bFitting);
    bool SitInPlace(const FVector& Seat, double Yaw);
    void LeaveSeatedPose();
    bool BeginBedRest(const FVector& Seat, double Yaw = -90.);
    bool BeginPorchDance();
    bool IsPorchDancing() const { return bPorchDancing; }
    void DanceStep(double Beats, float Weight, bool Reply);
    void SampleBedRest(float Sit, float Recline);
    bool IsSeatedInPlace() const { return bSharedSeated; }
    void PoseBedActivity(const FVector& Left, const FVector& Right, const FRotator& Lean, float HeadYaw, const FVector* KissPoint=nullptr, float KissWeight=0.f);
    void PoseEveningDetails(bool bRightTouch, float SceneWeight, float Touch, float Blink, float Smile, const FVector& SleeveDirection);
    FVector RestingHeadPoint() const;
    FVector LipPoint() const;
    FVector BedBone(FName Bone) const;
    void ReachForEmbrace(bool bRight, const ARiverfrontCharacter& Other, float Weight);
    void LookAsideWhileSeated(float Yaw);
    bool LieOnBed(const FVector& Pillow);
    void LeaveBed();
    float GetBedTime() const { return BedTime; }
    bool SupportsClothingChange() const;
    void PoseChangingSleeves(float Lift,float PulloverWeight,float SleevePass=0.f);
    void EndChangingPose();
    void PoseChangingFootwear(FName Item,float Undress);
    void PoseChangingInnerTop(FName Item,float Undress);
    void PoseChangingTrousers(FName Item, float Undress);
    FName GetWardrobeBottom() const { return WardrobeBottom; }
    bool IsLyingOnBed() const { return bLyingOnBed; }
    bool SupportsPublicHaircut() const;
    void SetCroppedHair(bool bCropped);
    void ApplyProfileAppearance(const URiverfrontLocalProfile& Profile);
    UFUNCTION(BlueprintPure, Category="Avatar")
    ERiverfrontGender GetAvatarGender() const { return AvatarGender; }
    void ApplyWardrobeLook(FName Outfit, FName Accessory, FName AppearanceTone = NAME_None);
    FName GetWardrobeOutfit() const { return WardrobeOutfit; }
    FName GetWardrobeAccessory() const { return WardrobeAccessory; }
    bool GetWardrobeShirtColor(FLinearColor& Out) const;
    bool HasWristwatchVisible() const;
    void ShowHeldWardrobeItem(FName Id);
    void PoseHeldWardrobeItem();
    bool HasHeldWardrobeProp(FName Id) const;
    USkeletalMeshComponent* GetAvatarMesh() const;
    float GetTraversalHandContact(bool bRight, FVector& OutPalm, FVector& OutElbow) const;
    float GetSocialHandContact(bool bRight, FVector& OutPalm, FVector& OutElbow) const;
    void SetSocialLookTarget(AActor* Target, float Duration = 3.5f);
    void SetSocialHandGoal(bool bRight, const FVector& WorldPalm, const FVector& WorldElbowPole, float Alpha, float FingerCurl = 0.55f);

    UFUNCTION(BlueprintPure, CustomThunk, Category="Sabarmati|Motion", meta=(CustomStructureParam="OutProperties"))
    void FillMotionProperties(int32& OutProperties);
    DECLARE_FUNCTION(execFillMotionProperties);

    bool IsMetaHumanActive() const { return bMetaHumanActive; }
    bool IsMetaHumanShortHair() const { return bMetaHumanShortHair; }
    virtual void Landed(const FHitResult& Hit) override;
    void ClearSocialHandGoals();
    void SetBodyGesturePose(float ForwardLeanDeg, float HeadTiltDeg, float Smile, bool bCloseEyes);
    void GetLocomotionRealism(float& OutBreathSignal, float& OutLeanPitch, float& OutBankRoll,
        float& OutLookYaw, float& OutLookPitch, float& OutHeadTilt, float& OutChestLean,
        float& OutPelvisDrop, float& OutFootOffsetL, float& OutFootOffsetR,
        FVector& OutFootNormalL, FVector& OutFootNormalR, float& OutFootIKAlpha) const;

protected:
    // The subclass supplies its own skeletal components, materials and animation Blueprint.
    UPROPERTY(EditDefaultsOnly, Category="Avatar")
    bool bUseBlueprintAvatar = false;

    UPROPERTY(EditDefaultsOnly, Category="Avatar", meta=(EditCondition="bUseBlueprintAvatar"))
    bool bSupportsBlueprintHaircuts = false;

    // Tag the assembled body RiverfrontAvatarBody when it lives in a child actor.
    // An empty asset lets the Blueprint supply its own animation graph.
    UPROPERTY(EditDefaultsOnly, Category="Avatar", meta=(EditCondition="bUseBlueprintAvatar"))
    TObjectPtr<URiverfrontAvatarMotion> AuthoredAvatarMotion;

    // Delivered on spawn, profile restoration and temporary wardrobe previews.
    UFUNCTION(BlueprintImplementableEvent, Category="Avatar", meta=(DisplayName="Apply Avatar Appearance"))
    void ReceiveAvatarAppearance(FName Outfit, FName Accessory, FName Tone, bool bCropped);

    UFUNCTION(BlueprintImplementableEvent, Category="Avatar", meta=(DisplayName="Set Avatar Fitting Pose"))
    void ReceiveAvatarFittingPose(bool bFitting);

    // Child actor assemblies can mirror their parent's vehicle visibility here.
    UFUNCTION(BlueprintImplementableEvent, Category="Avatar", meta=(DisplayName="Set Avatar In Car"))
    void ReceiveAvatarInCar(bool bInCar);

    // Return true only if the traversal system actually started a move.
    UFUNCTION(BlueprintImplementableEvent, Category="Avatar", meta=(DisplayName="Try Avatar Traversal"))
    bool TryAvatarTraversal();

private:
    void BeginCrouch();
    void EndCrouch();
    float CrouchCameraDrop = 0.f;
    bool PrepareGroundedPose();
    bool bPorchDancing = false;
    bool bSharedSeated = false;
    FTransform BeforeSharedSeat;
    FTransform SeatedHead, SeatedSpine;
    TMap<FName,float> EveningCurves;
    FVector RestFeet[2];
    FRotator SeatFacing;
    FVector SeatOrigin;
    void ReachSeated(FName Upper, FName Middle, FName End, const FVector& Point, const FVector& Pole);
    void UpdateSwimPose(float DeltaSeconds,bool InWater);
    FTransform DryMeshTransform=FTransform::Identity;
    float SwimPitch=0.f;
    bool bSwimPose=false;
    float ExitElapsed=-1.f;
    FVector ExitStart=FVector::ZeroVector, ExitLanding=FVector::ZeroVector, ExitDirection=FVector::ZeroVector;
    float Breath=16.f;
    bool bDrowned=false;
    bool bDiving=false;
    bool bBlueprintAvatarActive = false;
    UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> AuthoredMotionBody;
    void BindAuthoredAvatarMotion(USkeletalMeshComponent* Body);
    void JumpOrTraverse();
    bool TryStreetTraversal();
    void StartTraversalSection();
    void UpdateTraversal();
    void FinishTraversal(bool bInterrupted);
    uint16 TraversalSource = 0;
    int32 TraversalSection = 0;
    float TraversalDuration = 0.f;
    UPROPERTY(Transient) TArray<FRiverfrontTraversalSection> TraversalSections;
    TWeakObjectPtr<UAnimMontage> TraversalMontage;
    bool bMantling = false;
    bool bOrientBeforeTraversal = true;
    FVector TraversalEdge = FVector::ZeroVector;
    FVector TraversalFacing = FVector::ForwardVector;
    UPROPERTY() TObjectPtr<UAnimSequence> FenceVault;
    UPROPERTY() TObjectPtr<UAnimSequence> WallMantle;

    UPROPERTY(VisibleAnywhere)
    TObjectPtr<USpringArmComponent> Arm;
    UPROPERTY(VisibleAnywhere)
    TObjectPtr<UCameraComponent> Camera;
    UPROPERTY()
    TObjectPtr<USceneComponent> PreviewRig;
    UPROPERTY()
    TObjectPtr<USceneComponent> LeftLeg;
    UPROPERTY()
    TObjectPtr<USceneComponent> RightLeg;
    UPROPERTY()
    TObjectPtr<USceneComponent> LeftArm;
    UPROPERTY()
    TObjectPtr<USceneComponent> RightArm;
    UPROPERTY()
    TObjectPtr<UStaticMesh> PreviewSphere;
    UPROPERTY()
    TObjectPtr<UMaterialInterface> BaseMaterial;
    UPROPERTY()
    TObjectPtr<UAnimSequence> ActiveSequence;
    UPROPERTY()
    TObjectPtr<UBlendSpace1D> LocomotionBlend;
    UPROPERTY()
    TArray<TObjectPtr<UAnimSequence>> AirClips;
    bool bWasAirborne = false;
    bool bPlayedFall = false;
    void StartResidentGait();
    void UpdateAirAnimation();
    UPROPERTY()
    TArray<TObjectPtr<UAnimSequence>> AnimationClips;
    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> PreviewPieces;
    TArray<FColor> PreviewColors;
    UPROPERTY() TObjectPtr<class USoundWave> StoneStep;
    UPROPERTY() TObjectPtr<class USoundWave> GritStep;
    float StepTravel=0;
    int32 LastContactHalf = INDEX_NONE;
    int32 StepIndex=0;
    double GaitPhase = 0.0;
    bool bUsesImportedMesh = false;
    UPROPERTY(Transient) TObjectPtr<class UPoseableMeshComponent> ChangingMesh;
    bool bLyingOnBed=false;
    FTransform BeforeBed;
    FVector BedHead, HeadInMesh;
    TArray<int32,TInlineAllocator<4>> BedShoeLODs;
    float BedTime=0.f;
    void UpdateBedPose();
    bool PreparePosedMesh();
    void ApplySleevePose(float Lift,float PulloverWeight,float SleevePass);
    bool bInFittingPose = false;
    bool bOrientBeforeFitting = true;
    UPROPERTY() TObjectPtr<USkeletalMesh> DefaultAvatarMesh;
    ERiverfrontGender AvatarGender = ERiverfrontGender::Male;
    UPROPERTY() TObjectPtr<UMaterialInterface> CottonMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> TailoredCloth;
    UPROPERTY() TObjectPtr<UMaterialInterface> EyeMaterial;
    UPROPERTY() TObjectPtr<UStaticMesh> SweptHaircut;
    UPROPERTY() TObjectPtr<UStaticMesh> CroppedHaircut;
    UPROPERTY() TObjectPtr<UStaticMesh> TiedBackHaircut;
    UPROPERTY() TObjectPtr<UStaticMesh> BobHaircut;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Hair;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Wristwatch;
    FName WardrobeOutfit = TEXT("cotton-sand");
    FName WardrobeShoes = TEXT("street-shoes");
    FName WardrobeSocks = TEXT("cotton-socks");
    int32 ChangingFoot=INDEX_NONE;
    FName ChangingFootwear;
    FName WardrobeInnerTop;
    FName WardrobeInnerBottom = TEXT("boxer-briefs");
    FName WardrobeBottom = TEXT("denim-dark");
    UPROPERTY(Transient) TObjectPtr<USkeletalMeshComponent> LowerBody;
    UPROPERTY(Transient) TObjectPtr<class UPoseableMeshComponent> MovingGarment;
    void SetLowerBodyVisible(bool bVisible,bool bMovingBriefs=false,int32 ShoeMask=INDEX_NONE,int32 SockMask=INDEX_NONE);
    void SetInnerTopVisible(bool bVisible);
    USkeletalMesh* LoadFittedTop(ERiverfrontGarmentCut Cut) const;
    USkeletalMesh* LoadFoundationMesh(FName Item) const;
    USkeletalMesh* LoadLowerBodyMesh() const;
    static void DyeWardrobeSection(UMeshComponent& Mesh,FName Slot,const FLinearColor& Dye,UMaterialInterface* Parent=nullptr);
    static void DyeWatch(UStaticMeshComponent& Watch,FName Item);
    void PoseLowerDressingBody(float Undress,int32 OnlyFoot=INDEX_NONE,double FootLift=0.);
    UPoseableMeshComponent* CreateGarmentDisplay(FName Item,int32 Side=INDEX_NONE);
    FTransform FoldedGarmentTransform(const USkinnedMeshComponent& Wearer,FName Item) const;
    void PlaceHeldGarment();
    FName WardrobeAccessory;
    FName WardrobeTone;
    UPROPERTY(Transient) TObjectPtr<class UPrimitiveComponent> HeldProp;
    FName HeldPropItem;
    UMaterialInterface* ChinoFabric() const;
    void WriteSandboxMotionProperties(const UScriptStruct* Struct, void* OutAddr) const;
    void SetupMetaHumanAvatar(ERiverfrontGender Gender);
    void UpdateMetaHumanWardrobeMaterials();
    void ApplyMetaHumanHaircut(bool bCropped);
    void AttachWristwatchToActiveBody();
    void UseWardrobeMesh(USkeletalMesh* Model, bool bKurta);

    UPROPERTY() TObjectPtr<USkeletalMeshComponent> MetaHumanBody;
    UPROPERTY() TObjectPtr<USkeletalMeshComponent> MetaHumanFace;
    UPROPERTY() TArray<TObjectPtr<UGroomComponent>> MetaHumanGrooms;
    UPROPERTY() TObjectPtr<UGroomComponent> MetaHumanHair;
    UPROPERTY() TObjectPtr<UGroomBindingAsset> MetaHumanHairPrimary;
    UPROPERTY() TObjectPtr<UGroomBindingAsset> MetaHumanHairAlternate;
    bool bMetaHumanShortHair = false;
    UPROPERTY() TObjectPtr<USkeletalMeshComponent> MetaHumanClothTop;
    UPROPERTY() TObjectPtr<USkeletalMeshComponent> MetaHumanClothBottom;
    UPROPERTY() TObjectPtr<USkeletalMeshComponent> MetaHumanShoes;
    bool bMetaHumanActive = false;
    ERiverfrontGender ActiveMetaHumanGender = ERiverfrontGender::Male;
    bool bJustLandedMotion = false;
    FVector LastLandVelocity = FVector::ZeroVector;
    float JustLandedTimer = 0.f;
    void UpdateWatchAttachment();
    bool bCroppedHair = false;
    void UpdateHair();

    void UpdateGroundedBodyDynamics(float DeltaSeconds);
    void UpdateFacialExpressions(float DeltaSeconds);
    TWeakObjectPtr<AActor> SocialLookTarget;
    float SocialLookTimer = 0.f;
    float BreathPhase = 0.f;
    float BreathExertion = 0.f;
    float BreathSignal = 0.f;
    float SmoothedLeanPitch = 0.f;
    float SmoothedBankRoll = 0.f;
    float SmoothedLookYaw = 0.f;
    float SmoothedLookPitch = 0.f;
    float SmoothedHeadTilt = 0.f;
    float SmoothedChestLean = 0.f;
    float TargetHeadTilt = 0.f;
    float TargetChestLean = 0.f;
    float TargetSocialSmile = 0.08f;
    float SmoothedSocialSmile = 0.08f;
    bool bCloseEyesForGesture = false;
    float BlinkCountdown = 2.4f;
    float BlinkDuration = 0.f;
    float PreviousYaw = 0.f;
    FVector PreviousVelocity = FVector::ZeroVector;
    bool bHasMotionHistory = false;
    float FootOffsetL = 0.f;
    float FootOffsetR = 0.f;
    float PelvisDropOffset = 0.f;
    FVector FootNormalL = FVector::UpVector;
    FVector FootNormalR = FVector::UpVector;
    float FootIKAlpha = 0.f;
    bool bSocialHandGoal[2] = {false, false};
    FVector SocialHandPalm[2] = {FVector::ZeroVector, FVector::ZeroVector};
    FVector SocialHandPole[2] = {FVector::ZeroVector, FVector::ZeroVector};
    float SocialHandTargetAlpha[2] = {0.f, 0.f};
    float SocialHandCurrentAlpha[2] = {0.f, 0.f};
    float SocialFingerTarget[2] = {0.22f, 0.22f};
    float SocialFingerCurrent[2] = {0.22f, 0.22f};

    void MakePiece(const TCHAR* Name, USceneComponent* Parent, const FVector& Offset,
        const FVector& Size, FColor Tone);
    void MoveForward(float Amount);
    void MoveSide(float Amount);
    void Sprint();
    void StopSprint();
    void Interact();
    void OpenCarDoor();
    void ResetWalk();
    void ToggleStats();
};
