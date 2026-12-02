#include "RiverfrontCharacter.h"
#include "GroomAsset.h"
#include "GroomBindingAsset.h"
#include "GroomComponent.h"
#include "Misc/PackageName.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "UObject/UnrealType.h"
#include "Components/PoseableMeshComponent.h"
#include "TwoBoneIK.h"
#include "SabarmatiDistrict.h"
#include "RiverfrontAvatarMotion.h"
#include "RiverfrontLocalProfile.h"
#include "RiverfrontLifeProfile.h"
#include "RiverfrontLocomotionInstance.h"
#include "RiverfrontResidentOrientation.h"
#include "Sound/SoundWave.h"
#include "Perception/AISense_Hearing.h"
#include "Kismet/GameplayStatics.h"

#include "Algo/AllOf.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/BlendSpace1D.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "ReferenceSkeleton.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RiverfrontCar.h"
#include "RiverfrontTraffic.h"
#include "RiverfrontGameMode.h"
#include "RiverfrontPlayerController.h"
#include "RiverfrontWorld.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
constexpr float WalkSpeed = 145.f;
constexpr float SprintSpeed = 335.f;
const TCHAR* AvatarRoot = TEXT("/Game/Sabarmati/Avatar/");

USkeletalMesh* LoadPlayerMesh()
{
    const bool bPrivate = FParse::Param(FCommandLine::Get(), TEXT("SabarmatiPrivateAvatar"));
    const bool bForcePublic = FParse::Param(FCommandLine::Get(), TEXT("SabarmatiPublicAvatar"));
    if (bPrivate && !bForcePublic && FPackageName::DoesPackageExist(FString(AvatarRoot) + TEXT("SK_Sabarmati")))
    {
        if (auto* Local = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Sabarmati/Avatar/SK_Sabarmati.SK_Sabarmati")))
            return Local;
    }

    if (auto* Everyday = RiverfrontResident::LoadOutfitMesh(ERiverfrontGender::Male, false))
        return Everyday;
    return LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Sabarmati/Riverfront/People/SK_RiverResident.SK_RiverResident"));
}
}

ARiverfrontCharacter::ARiverfrontCharacter()
{
    PrimaryActorTick.bCanEverTick = true;
    GetCapsuleComponent()->InitCapsuleSize(33.f, 92.f);
    bUseControllerRotationYaw = false;

    UCharacterMovementComponent* Movement = GetCharacterMovement();
    Movement->bOrientRotationToMovement = true;
    Movement->RotationRate = FRotator(0, 585, 0);
    Movement->MaxWalkSpeed = WalkSpeed;
    Movement->GetNavAgentPropertiesRef().bCanCrouch = true;
    Movement->SetCrouchedHalfHeight(63.f);
    Movement->MaxWalkSpeedCrouched = 120.f;
    Movement->MaxAcceleration = 850.f;
    Movement->BrakingDecelerationWalking = 900.f;
    Movement->JumpZVelocity = 440.f;
    Movement->GetNavAgentPropertiesRef().bCanSwim=true;
    Movement->MaxSwimSpeed=190.f;
    Movement->Buoyancy=1.f;
    Movement->AirControl = .36f;

    Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("OrbitArm"));
    Arm->SetupAttachment(GetRootComponent());
    Arm->TargetArmLength = 440.f;
    Arm->TargetOffset = FVector(0, 0, 54);
    Arm->SocketOffset = FVector(0, 38, 9);
    Arm->bUsePawnControlRotation = true;
    Arm->bEnableCameraLag = true;
    Arm->CameraLagSpeed = 13.f;
    Arm->CameraLagMaxDistance = 70.f;
    Arm->ProbeSize = 11.f;
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("OrbitCamera"));
    Camera->SetupAttachment(Arm, USpringArmComponent::SocketName);
    Camera->SetFieldOfView(77.f);

    GetMesh()->SetRelativeLocation(FVector(0, 0, -92));
    GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Hair = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SweptHair"));
    Hair->SetupAttachment(GetMesh());
    Hair->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Hair->SetGenerateOverlapEvents(false);
    Hair->SetCanEverAffectNavigation(false);
    Hair->bUseAttachParentBound = true;
    Hair->SetVisibility(false);
    Wristwatch = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wristwatch"));
    Wristwatch->SetupAttachment(GetMesh());
    Wristwatch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Wristwatch->SetGenerateOverlapEvents(false);
    Wristwatch->SetCanEverAffectNavigation(false);
    Wristwatch->SetVisibility(false);
    PreviewRig = CreateDefaultSubobject<USceneComponent>(TEXT("FallbackRig"));
    PreviewRig->SetupAttachment(GetRootComponent());
    PreviewRig->SetRelativeLocation(FVector(0, 0, -92));

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    PreviewSphere = Sphere.Object;
    BaseMaterial = Material.Object;

    const FColor Shirt(46, 85, 91);
    const FColor Trousers(43, 48, 57);
    const FColor Skin(163, 112, 84);
    const FColor Shoe(202, 190, 164);
    MakePiece(TEXT("Torso"), PreviewRig, FVector(0, 0, 124), FVector(31, 47, 61), Shirt);
    MakePiece(TEXT("Hips"), PreviewRig, FVector(1, 0, 97), FVector(28, 38, 30), Trousers);
    MakePiece(TEXT("Neck"), PreviewRig, FVector(1, 0, 151), FVector(13, 13, 20), Skin);
    MakePiece(TEXT("Head"), PreviewRig, FVector(2, 0, 171), FVector(24, 24, 29), Skin);
    MakePiece(TEXT("Hair"), PreviewRig, FVector(-1, 0, 181), FVector(25, 24, 17), FColor(41, 32, 28));

    LeftLeg = CreateDefaultSubobject<USceneComponent>(TEXT("LeftHip"));
    RightLeg = CreateDefaultSubobject<USceneComponent>(TEXT("RightHip"));
    LeftArm = CreateDefaultSubobject<USceneComponent>(TEXT("LeftShoulder"));
    RightArm = CreateDefaultSubobject<USceneComponent>(TEXT("RightShoulder"));
    const auto SetJoint = [this](USceneComponent* Joint, const FVector& Position)
    {
        Joint->SetupAttachment(PreviewRig);
        Joint->SetRelativeLocation(Position);
    };
    SetJoint(LeftLeg, FVector(0, -10, 95));
    SetJoint(RightLeg, FVector(0, 10, 95));
    SetJoint(LeftArm, FVector(0, -24, 141));
    SetJoint(RightArm, FVector(0, 24, 141));

    MakePiece(TEXT("LeftLegBody"), LeftLeg, FVector(0, 0, -37), FVector(18, 17, 77), Trousers);
    MakePiece(TEXT("RightLegBody"), RightLeg, FVector(0, 0, -37), FVector(18, 17, 77), Trousers);
    MakePiece(TEXT("LeftShoe"), LeftLeg, FVector(7, 0, -85), FVector(33, 15, 14), Shoe);
    MakePiece(TEXT("RightShoe"), RightLeg, FVector(7, 0, -85), FVector(33, 15, 14), Shoe);
    MakePiece(TEXT("LeftSleeve"), LeftArm, FVector(0, -4, -15), FVector(18, 18, 35), Shirt);
    MakePiece(TEXT("RightSleeve"), RightArm, FVector(0, 4, -15), FVector(18, 18, 35), Shirt);
    MakePiece(TEXT("LeftForearm"), LeftArm, FVector(0, -5, -43), FVector(12, 12, 30), Skin);
    MakePiece(TEXT("RightForearm"), RightArm, FVector(0, 5, -43), FVector(12, 12, 30), Skin);
}

void ARiverfrontCharacter::MakePiece(const TCHAR* Name, USceneComponent* Parent,
    const FVector& Offset, const FVector& Size, FColor Tone)
{
    UStaticMeshComponent* Piece = CreateDefaultSubobject<UStaticMeshComponent>(FName(Name));
    Piece->SetupAttachment(Parent);
    Piece->SetStaticMesh(PreviewSphere.Get());
    Piece->SetRelativeLocation(Offset);
    Piece->SetRelativeScale3D(Size / 100.0);
    Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    PreviewPieces.Add(Piece);
    PreviewColors.Add(Tone);
}

void ARiverfrontCharacter::BeginPlay()
{
    Super::BeginPlay();
    StoneStep=LoadObject<USoundWave>(nullptr,TEXT("/Game/Sabarmati/Riverfront/Audio/S_FootStone.S_FootStone"));
    GritStep=LoadObject<USoundWave>(nullptr,TEXT("/Game/Sabarmati/Riverfront/Audio/S_FootGrit.S_FootGrit"));

    if (bUseBlueprintAvatar)
    {
        TInlineComponentArray<USkeletalMeshComponent*> Bodies;
        GetComponents(Bodies, true);
        bBlueprintAvatarActive = Bodies.ContainsByPredicate([](const USkeletalMeshComponent* Body)
        {
            return Body && Body->GetSkeletalMeshAsset();
        });
        if (bBlueprintAvatarActive)
        {
            PreviewRig->SetVisibility(false, true);
            PreviewRig->SetHiddenInGame(true, true);
            if (AuthoredAvatarMotion)
            {
                auto* TaggedBody = Bodies.FindByPredicate([](const USkeletalMeshComponent* Body)
                {
                    return Body && Body->ComponentHasTag(TEXT("RiverfrontAvatarBody"));
                });
                BindAuthoredAvatarMotion(TaggedBody ? *TaggedBody : GetMesh());
            }
            ApplyWardrobeLook(WardrobeOutfit, WardrobeAccessory, WardrobeTone);
            return;
        }
        UE_LOG(LogTemp, Warning, TEXT("Sabarmati avatar %s has no assembled skeletal mesh; loading the riverfront character."),
            *GetClass()->GetPathName());
    }

    if (!FParse::Param(FCommandLine::Get(), TEXT("SabarmatiPublicAvatar")) &&
        FPackageName::DoesPackageExist(TEXT("/Game/Sabarmati/MetaHumans/Arjun/SKM_Arjun_Body")) &&
        FPackageName::DoesPackageExist(TEXT("/Game/Sabarmati/MetaHumans/Mira/SKM_Mira_Body")) &&
        FPackageName::DoesPackageExist(TEXT("/Game/Characters/Motion/SandboxCharacter_CMC_ABP")) &&
        FPackageName::DoesPackageExist(TEXT("/Game/Blueprints/RetargetedCharacters/ABP_GenericRetarget")))
    {
        SetupMetaHumanAvatar(AvatarGender);
        return;
    }

    // A cooked Unreal Skeletal Mesh, not a runtime read of the raw GLB.
    if (USkeletalMesh* ImportedMesh = LoadPlayerMesh())
    {
        DefaultAvatarMesh = ImportedMesh;
        CottonMaterial = LoadObject<UMaterialInterface>(nullptr,
            TEXT("/Game/Sabarmati/Riverfront/People/Wardrobe/M_ResidentCotton.M_ResidentCotton"));
        const bool bPublic = ImportedMesh->GetPathName().StartsWith(TEXT("/Game/Sabarmati/Riverfront/People/"));
        if (bPublic)
        {
            SweptHaircut = LoadObject<UStaticMesh>(nullptr,
                TEXT("/Game/Sabarmati/Riverfront/People/Wardrobe/Hair/SM_ResidentSweep.SM_ResidentSweep"));
            CroppedHaircut = LoadObject<UStaticMesh>(nullptr,
                TEXT("/Game/Sabarmati/Riverfront/People/Wardrobe/Hair/SM_ResidentCrop.SM_ResidentCrop"));
            TiedBackHaircut = LoadObject<UStaticMesh>(nullptr,
                TEXT("/Game/Sabarmati/Riverfront/People/Wardrobe/Hair/SM_ResidentPonytail.SM_ResidentPonytail"));
            BobHaircut = LoadObject<UStaticMesh>(nullptr,
                TEXT("/Game/Sabarmati/Riverfront/People/Wardrobe/Hair/SM_ResidentBob.SM_ResidentBob"));
            EyeMaterial = LoadObject<UMaterialInterface>(nullptr,
                TEXT("/Game/Sabarmati/Riverfront/People/Wardrobe/M_RiverEyes.M_RiverEyes"));
            TailoredCloth = LoadObject<UMaterialInterface>(nullptr,
                TEXT("/Game/Sabarmati/Riverfront/People/Wardrobe/M_RiverTailoredCloth.M_RiverTailoredCloth"));
        }
        Wristwatch->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,
            TEXT("/Game/Sabarmati/Riverfront/People/Wardrobe/SM_RiverWristwatch/StaticMeshes/SM_RiverWristwatch.SM_RiverWristwatch")));
        PreviewRig->SetVisibility(false, true);
        PreviewRig->SetHiddenInGame(true, true);
        bUsesImportedMesh = true;
        ApplyWardrobeLook(WardrobeOutfit, WardrobeAccessory, WardrobeTone);
        return;
    }

    if (BaseMaterial)
    {
        for (int32 Index = 0; Index < PreviewPieces.Num(); ++Index)
        {
            if (UMaterialInstanceDynamic* Material =
                UMaterialInstanceDynamic::Create(BaseMaterial, PreviewPieces[Index].Get()))
            {
                Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(PreviewColors[Index]));
                PreviewPieces[Index]->SetMaterial(0, Material);
            }
        }
    }
}

USkeletalMeshComponent* ARiverfrontCharacter::GetAvatarMesh() const
{
    if (bMetaHumanActive && MetaHumanBody)
    {
        return MetaHumanBody.Get();
    }
    return AuthoredMotionBody ? AuthoredMotionBody.Get() : GetMesh();
}

void ARiverfrontCharacter::BindAuthoredAvatarMotion(USkeletalMeshComponent* Body)
{
    const USkeletalMesh* Mesh = Body ? Body->GetSkeletalMeshAsset() : nullptr;
    const auto* Skeleton = Mesh ? Mesh->GetSkeleton() : nullptr;
    const auto* Motion = AuthoredAvatarMotion.Get();
    const UAnimSequence* Clips[] = {Motion->FittingIdle, Motion->Takeoff, Motion->Fall,
        Motion->Landing, Motion->FenceVault, Motion->WallMantle};
    if (!Skeleton || !Motion->Gait || Motion->Gait->GetSkeleton() != Skeleton ||
        !Algo::AllOf(Clips, [Skeleton](const UAnimSequence* Clip)
        {
            return Clip && Clip->GetSkeleton() == Skeleton && Clip->GetPlayLength() > 0.f;
        }))
    {
        UE_LOG(LogTemp, Warning, TEXT("Sabarmati avatar: %s needs a compatible body and complete retargeted motion set."),
            *GetClass()->GetPathName());
        return;
    }

    AuthoredMotionBody = Body;
    LocomotionBlend = Motion->Gait;
    AirClips = {Motion->Takeoff, Motion->Fall, Motion->Landing};
    FenceVault = Motion->FenceVault;
    WallMantle = Motion->WallMantle;
    Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    if (Body->GetOwner() != this) Body->GetOwner()->SetActorEnableCollision(false);
    Wristwatch->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,
        TEXT("/Game/Sabarmati/Riverfront/People/Wardrobe/SM_RiverWristwatch/StaticMeshes/SM_RiverWristwatch.SM_RiverWristwatch")));
    StartResidentGait();
    UE_LOG(LogTemp, Display, TEXT("Sabarmati avatar: native movement bound to %s with %s."),
        *Mesh->GetPathName(), *Motion->GetPathName());
}

UMaterialInterface* ARiverfrontCharacter::ChinoFabric() const
{
    // The everyday trouser charts share the stitched fly and pocket UVs. The kurta has a separate atlas.
    const auto* Mesh=GetMesh()->GetSkeletalMeshAsset();
    const int32 Slot=GetMesh()->GetMaterialIndex(TEXT("bottom_denim"));
    if (Mesh && Mesh->GetMaterials().IsValidIndex(Slot))
    {
        const auto* Original=Mesh->GetMaterials()[Slot].MaterialInterface.Get();
        if (Original && Original->GetFName()==TEXT("M_EverydayFabric"))
            if (auto* Twill=LoadObject<UMaterialInterface>(nullptr,
                TEXT("/Game/Sabarmati/Riverfront/People/Wardrobe/Jersey/M_ChinoTwill.M_ChinoTwill"))) return Twill;
    }
    return CottonMaterial.Get();
}

void ARiverfrontCharacter::UseWardrobeMesh(USkeletalMesh* Model, bool bKurta)
{
    if (!Model || GetMesh()->GetSkeletalMeshAsset() == Model) return;

    FinishTraversal(true);
    GetMesh()->EmptyOverrideMaterials();
    GetMesh()->SetSkeletalMesh(Model);
    GetMesh()->SetRelativeRotation(FRotator(0, RiverfrontResident::YawToActorForward(*Model), 0));
    GetMesh()->SetAnimationMode(EAnimationMode::AnimationSingleNode);
    ActiveSequence = nullptr;
    AnimationClips.Reset(3);
    const bool bPublic = Model->GetPathName().StartsWith(TEXT("/Game/Sabarmati/Riverfront/People/"));
    const FString ClipFolder = bPublic ? (bKurta ? TEXT("/Game/Sabarmati/Riverfront/People/Kurta/")
        : TEXT("/Game/Sabarmati/Riverfront/People/")) : AvatarRoot;
    for (const TCHAR* Clip : {TEXT("A_Idle"), TEXT("A_Walk"), TEXT("A_Jog")})
    {
        const FString Package = ClipFolder + Clip;
        auto* Sequence = FPackageName::DoesPackageExist(Package)
            ? LoadObject<UAnimSequence>(nullptr, *(Package + TEXT(".") + Clip)) : nullptr;
        AnimationClips.Add(Sequence && Sequence->GetSkeleton() == Model->GetSkeleton() ? Sequence : nullptr);
    }
    const FString BlendPath = ClipFolder + TEXT("BS_ResidentGait");
    LocomotionBlend = bPublic && FPackageName::DoesPackageExist(BlendPath)
        ? LoadObject<UBlendSpace1D>(nullptr, *(BlendPath + TEXT(".BS_ResidentGait"))) : nullptr;
    if (LocomotionBlend && LocomotionBlend->GetSkeleton() != Model->GetSkeleton()) LocomotionBlend = nullptr;
    AirClips.Reset(3);
    FenceVault = WallMantle = nullptr;
    if (LocomotionBlend)
    {
        const FString AirFolder = TEXT("/Game/Sabarmati/Riverfront/People/Motion/") + FString(bKurta ? TEXT("Kurta/") : TEXT("Everyday/"));
        const auto LoadClip = [&](const TCHAR* Clip) -> UAnimSequence*
        {
            const FString Package = AirFolder + Clip;
            auto* Animation = FPackageName::DoesPackageExist(Package)
                ? LoadObject<UAnimSequence>(nullptr, *(Package + TEXT(".") + Clip)) : nullptr;
            return Animation && Animation->GetSkeleton() == Model->GetSkeleton() ? Animation : nullptr;
        };
        for (const TCHAR* Clip : {TEXT("MM_Jump"), TEXT("MM_Fall_Loop"), TEXT("MM_Land")})
        {
            if (auto* Animation = LoadClip(Clip))
                AirClips.Add(Animation);
            else
            {
                AirClips.Reset();
                break;
            }
        }
        FenceVault = LoadClip(TEXT("A_FenceVault"));
        WallMantle = LoadClip(TEXT("A_WallMantle"));
        StartResidentGait();
    }
    else if (AnimationClips[0])
    {
        ActiveSequence = AnimationClips[0];
        GetMesh()->PlayAnimation(ActiveSequence, true);
    }
    UE_LOG(LogTemp, Display, TEXT("Sabarmati avatar: skeletal mesh loaded, %s; clips idle=%d walk=%d jog=%d."),
        *Model->GetName(), IsValid(AnimationClips[0].Get()), IsValid(AnimationClips[1].Get()), IsValid(AnimationClips[2].Get()));
}

void ARiverfrontCharacter::StartResidentGait()
{
    bWasAirborne = bPlayedFall = false;
    auto* Body = GetAvatarMesh();
    if (AirClips.Num() == 3 || FenceVault || WallMantle)
    {
        Body->SetAnimInstanceClass(URiverfrontLocomotionInstance::StaticClass());
        if (auto* Instance = Cast<URiverfrontLocomotionInstance>(Body->GetAnimInstance()))
        {
            Instance->SetGait(LocomotionBlend, this);
            return;
        }
    }
    Body->PlayAnimation(LocomotionBlend, true);
}

void ARiverfrontCharacter::UpdateAirAnimation()
{
    auto* Instance = Cast<URiverfrontLocomotionInstance>(GetAvatarMesh()->GetAnimInstance());
    if (!Instance || IsHidden() || TraversalSource || AirClips.Num() != 3) return;

    const bool bAirborne = GetCharacterMovement()->IsFalling();
    const double VerticalSpeed = GetVelocity().Z;
    if (bAirborne && !bWasAirborne && VerticalSpeed > 100.)
    {
        bPlayedFall = false;
        Instance->PlaySlotAnimationAsDynamicMontage(AirClips[0], TEXT("DefaultSlot"), .09f, .12f);
    }
    else if (bAirborne && VerticalSpeed < -105. && !bPlayedFall)
    {
        bPlayedFall = true;
        Instance->PlaySlotAnimationAsDynamicMontage(AirClips[1], TEXT("DefaultSlot"), .14f, .13f, 1.f, 64);
    }
    else if (!bAirborne && bWasAirborne && bPlayedFall)
    {
        Instance->PlaySlotAnimationAsDynamicMontage(AirClips[2], TEXT("DefaultSlot"), .075f, .20f);
        bPlayedFall = false;
    }
    bWasAirborne = bAirborne;
}

bool ARiverfrontCharacter::SupportsPublicHaircut() const
{
    if (bMetaHumanActive) return MetaHumanHairAlternate != nullptr;
    if (bBlueprintAvatarActive) return bSupportsBlueprintHaircuts;
    return DefaultAvatarMesh && SweptHaircut && CroppedHaircut &&
        DefaultAvatarMesh->GetPathName().StartsWith(TEXT("/Game/Sabarmati/Riverfront/People/"));
}

void ARiverfrontCharacter::SetCroppedHair(bool bCropped)
{
    const bool bChanged = bCroppedHair != bCropped;
    bCroppedHair = bCropped;
    if (bBlueprintAvatarActive)
    {
        if (bChanged) ReceiveAvatarAppearance(WardrobeOutfit, WardrobeAccessory, WardrobeTone, bCroppedHair);
        return;
    }
    if (bMetaHumanActive)
    {
        ApplyMetaHumanHaircut(bCroppedHair);
        return;
    }
    UpdateHair();
}

void ARiverfrontCharacter::UpdateHair()
{
    // The original scalp is part of the skeletal material sections. Replace it
    // only when the complete new haircut can follow this public head bone.
    Hair->SetVisibility(false);
    const USkeletalMesh* Model = GetMesh()->GetSkeletalMeshAsset();
    if (!Model || !SupportsPublicHaircut()) return;
    const FReferenceSkeleton& Skeleton = Model->GetRefSkeleton();
    const int32 HeadIndex = Skeleton.FindBoneIndex(TEXT("Head"));
    if (HeadIndex != INDEX_NONE)
    {
        const FTransform Head = Skeleton.GetBoneAbsoluteTransform(HeadIndex);
        const FTransform MeshAxesAtHead(FQuat::Identity, Head.GetLocation());
        Hair->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("Head"));
        Hair->SetRelativeTransform(MeshAxesAtHead.GetRelativeTransform(Head));
        auto* Cut = bCroppedHair ? CroppedHaircut.Get() : SweptHaircut.Get();
        if (AvatarGender == ERiverfrontGender::Female)
        {
            if (auto* FittedCut = bCroppedHair ? BobHaircut.Get() : TiedBackHaircut.Get())
                Cut = FittedCut;
        }
        Hair->SetStaticMesh(Cut);
        const int32 SkinSlot = GetMesh()->GetMaterialIndex(TEXT("skin"));
        if (SkinSlot != INDEX_NONE)
            Hair->SetMaterialByName(TEXT("scalp"), GetMesh()->GetMaterial(SkinSlot));
        Hair->SetVisibility(true);
        const int32 HairSlot = GetMesh()->GetMaterialIndex(TEXT("hair"));
        if (HairSlot != INDEX_NONE)
            for (int32 LOD = 0; LOD < GetMesh()->GetNumLODs(); ++LOD)
                GetMesh()->ShowMaterialSection(HairSlot, INDEX_NONE, false, LOD);
    }
}

void ARiverfrontCharacter::ApplyProfileAppearance(const URiverfrontLocalProfile& Profile)
{
    EndChangingPose();
    WardrobeShoes=Profile.EquippedShoes;
    WardrobeSocks=Profile.EquippedSocks;
    WardrobeInnerTop=RiverfrontLife::FittedItem(Profile.EquippedInnerTop,Profile.AvatarGender);
    WardrobeInnerBottom=Profile.EquippedInnerBottom;
    WardrobeBottom = Profile.EquippedBottom.IsNone() ? RiverfrontLife::StarterBottom : Profile.EquippedBottom;
    AvatarGender = Profile.AvatarGender;
    bCroppedHair = Profile.bCroppedHair;
    if (bMetaHumanActive && AvatarGender != ActiveMetaHumanGender)
    {
        SetupMetaHumanAvatar(AvatarGender);
    }
    ApplyWardrobeLook(Profile.EquippedOutfit, Profile.EquippedAccessory, Profile.AppearanceTone);
    if (bMetaHumanActive)
    {
        ApplyMetaHumanHaircut(bCroppedHair);
    }
    ShowHeldWardrobeItem(Profile.HeldWardrobeItem);
}

USkeletalMesh* ARiverfrontCharacter::LoadFittedTop(ERiverfrontGarmentCut Cut) const
{
    const TCHAR* Style;
    switch (Cut)
    {
    case ERiverfrontGarmentCut::FineKnit: Style=TEXT("FineKnit"); break;
    case ERiverfrontGarmentCut::Quilted: Style=TEXT("Quilted"); break;
    case ERiverfrontGarmentCut::Blazer: Style=TEXT("Blazer"); break;
    case ERiverfrontGarmentCut::Tank: Style=TEXT("TankFoundation"); break;
    default: return nullptr;
    }
    const FString Asset=FString::Printf(TEXT("SK_%s%s"),AvatarGender==ERiverfrontGender::Female ? TEXT("Female") : TEXT("Male"),Style);
    return LoadObject<USkeletalMesh>(nullptr,*FString::Printf(TEXT("/Game/Sabarmati/Riverfront/People/Wardrobe/Western/%s.%s"),*Asset,*Asset));
}

USkeletalMesh* ARiverfrontCharacter::LoadFoundationMesh(FName Item) const
{
    if (const auto* Inner=RiverfrontLife::FindItem(Item); Inner && Inner->Cut==ERiverfrontGarmentCut::Tank)
        return LoadFittedTop(Inner->Cut);
    const TCHAR* Path=AvatarGender==ERiverfrontGender::Female
        ? TEXT("/Game/Sabarmati/Riverfront/People/Wardrobe/Foundation/SK_FemaleFoundation.SK_FemaleFoundation")
        : TEXT("/Game/Sabarmati/Riverfront/People/Wardrobe/Foundation/SK_MaleFoundation.SK_MaleFoundation");
    return LoadObject<USkeletalMesh>(nullptr,Path);
}

void ARiverfrontCharacter::ApplyWardrobeLook(FName Outfit, FName Accessory, FName Tone)
{
    EndChangingPose();
    WardrobeOutfit = Outfit.IsNone() ? FName(TEXT("cotton-sand")) : Outfit;
    WardrobeAccessory = Accessory;
    WardrobeTone = Tone;
    if (bBlueprintAvatarActive)
    {
        ReceiveAvatarAppearance(WardrobeOutfit, WardrobeAccessory, WardrobeTone, bCroppedHair);
        if (AuthoredMotionBody) UpdateWatchAttachment();
        return;
    }
    if (bMetaHumanActive)
    {
        UpdateMetaHumanWardrobeMaterials();
        AttachWristwatchToActiveBody();
        return;
    }
    if (!DefaultAvatarMesh) return;

    const bool bBaseLayer = WardrobeOutfit == TEXT("fitting-base");
    const bool bIndigo = WardrobeOutfit == TEXT("shirt-indigo");
    const auto* Top=RiverfrontLife::FindItem(WardrobeOutfit);
    const auto* Bottom=RiverfrontLife::FindItem(WardrobeBottom);
    const bool bKurta=Top && Top->Cut==ERiverfrontGarmentCut::Kurta;
    const bool bTee=Top && Top->Cut==ERiverfrontGarmentCut::CrewTee;
    const bool bChino=Bottom && Bottom->Cut==ERiverfrontGarmentCut::Chino;
    const bool bPublic = DefaultAvatarMesh->GetPathName().StartsWith(TEXT("/Game/Sabarmati/Riverfront/People/"));
    USkeletalMesh* Model = DefaultAvatarMesh;
    bool bUsingKurtaRig = false;
    if (bPublic && bBaseLayer)
    {
        if (auto* Foundation=LoadFoundationMesh(WardrobeInnerTop)) Model=Foundation;
    }
    else if (bPublic && bTee)
    {
        const TCHAR* Jersey=AvatarGender==ERiverfrontGender::Female
            ? TEXT("/Game/Sabarmati/Riverfront/People/Wardrobe/Jersey/SK_FemaleCrewTee.SK_FemaleCrewTee")
            : TEXT("/Game/Sabarmati/Riverfront/People/Wardrobe/Jersey/SK_MaleCrewTee.SK_MaleCrewTee");
        if (auto* Fitted=LoadObject<USkeletalMesh>(nullptr,Jersey)) Model=Fitted;
    }
    else if (bPublic && Top)
    {
        if (USkeletalMesh* Western=LoadFittedTop(Top->Cut)) Model=Western;
        else if (bKurta || AvatarGender==ERiverfrontGender::Female)
        {
            if (USkeletalMesh* Fitted=RiverfrontResident::LoadOutfitMesh(AvatarGender,bKurta))
            {
                Model=Fitted;
                bUsingKurtaRig=bKurta;
            }
        }
    }
    UseWardrobeMesh(Model, bUsingKurtaRig);

    // The fabric is UV-mapped on the garment and moves with the animated body.
    const bool bNewDye=bTee || (bKurta && WardrobeOutfit!=TEXT("kurta"));
    const FColor Shirt = bNewDye ? Top->Tint.ToFColorSRGB() : bIndigo ? FColor(60, 85, 132) : bKurta ? FColor(135, 63, 48) : FColor(202, 183, 150);
    const FColor Trim = bNewDye ? (Top->Tint*.73f).ToFColorSRGB() : bIndigo ? FColor(39, 54, 79) : bKurta ? FColor(98, 44, 42) : FColor(144, 125, 99);
    const FColor Trousers = Bottom && (bChino || WardrobeBottom==TEXT("denim-black")) ? Bottom->Tint.ToFColorSRGB() :
        WardrobeBottom==TEXT("denim-washed") ? FColor(121,149,173) : FColor(53,62,73);
    const FColor Skin = Tone == TEXT("umber") ? FColor(141, 91, 66) : Tone == TEXT("warm") ?
        FColor(205, 150, 107) : FColor(180, 133, 105);

    auto SetSurface = [this, Shirt, Trousers](FName SlotName, UMaterialInterface* Surface, const FLinearColor& Colour)
    {
        const int32 Index = GetMesh()->GetMaterialIndex(SlotName);
        if (Index == INDEX_NONE) return;
        UMaterialInterface* Parent = Surface ? Surface : GetMesh()->GetSkeletalMeshAsset()->GetMaterials()[Index].MaterialInterface.Get();
        if (!Parent) return;
        auto* MID = Cast<UMaterialInstanceDynamic>(GetMesh()->GetMaterial(Index));
        if (!MID || MID->Parent != Parent) MID = GetMesh()->CreateDynamicMaterialInstance(Index, Parent);
        if (!MID) return;
        if (TailoredCloth && Surface == TailoredCloth.Get())
        {
            MID->SetVectorParameterValue(TEXT("BaseColorFactor"), FLinearColor(Shirt));
            MID->SetVectorParameterValue(TEXT("TrouserDye"), FLinearColor(Trousers));
        }
        else
        {
            MID->SetVectorParameterValue(TEXT("BaseColorFactor"), Colour);
        }
    };
    // The everyday shirt and jeans have their own complete clothing UV atlas and normal maps.
    // Passing a null override keeps the material assigned to each skeletal mesh section.
    UMaterialInterface* Cloth = nullptr;
    if (!bPublic || bUsingKurtaRig)
        Cloth = CottonMaterial.Get();
    else if (Model->GetFName() == TEXT("SK_RiverResident"))
        Cloth = TailoredCloth ? TailoredCloth.Get() : CottonMaterial.Get();
    SetSurface(TEXT("top_teal_woven"), Cloth, Shirt);
    SetSurface(TEXT("top_seams"), Cloth, Trim);
    SetSurface(TEXT("bottom_denim"), bChino ? ChinoFabric() : Cloth, Trousers);
    if (Top) SetSurface(TEXT("western_top"),nullptr,Top->Tint);
    if (bTee)
    {
        SetSurface(TEXT("jersey_knit"),nullptr,Shirt);
        SetSurface(TEXT("jersey_binding"),nullptr,Trim);
    }
    SetSurface(TEXT("scarf"), CottonMaterial, FColor(195, 149, 91));
    if (bPublic)
    {
        // The albedo already contains the resident's complexion and lip colour.
        const FLinearColor Complexion = Tone == TEXT("umber") ? FLinearColor(.72f, .65f, .62f)
            : Tone == TEXT("warm") ? FLinearColor(1.15f, 1.06f, .98f) : FLinearColor::White;
        UMaterialInterface* FaceMaterial = RiverfrontResident::LoadSkinMaterial(AvatarGender);
        SetSurface(TEXT("skin"), FaceMaterial, Complexion);
        SetSurface(TEXT("lips"), FaceMaterial, Complexion);
        SetSurface(TEXT("hair"), nullptr, FColor(34,25,21));
        const int32 HairSlot = GetMesh()->GetMaterialIndex(TEXT("hair"));
        if (HairSlot != INDEX_NONE)
            if (auto* Material = Cast<UMaterialInstanceDynamic>(GetMesh()->GetMaterial(HairSlot)))
                Material->SetScalarParameterValue(TEXT("RoughnessFactor"), .68f);
        if (EyeMaterial)
            for (FName Name : {FName(TEXT("iris")), FName(TEXT("sclera"))})
            {
                const int32 Index = GetMesh()->GetMaterialIndex(Name);
                if (Index != INDEX_NONE) GetMesh()->SetMaterial(Index, EyeMaterial);
            }
    }
    else
    {
        // Keep the optional local mesh, its original face material and its rig.
        const FName SkinSlot(TEXT("skin_golden_brown"));
        const int32 Index = GetMesh()->GetMaterialIndex(SkinSlot);
        if (Index != INDEX_NONE && Tone.IsNone())
            GetMesh()->SetMaterial(Index, GetMesh()->GetSkeletalMeshAsset()->GetMaterials()[Index].MaterialInterface);
        else
            SetSurface(SkinSlot, nullptr, Skin);
    }
    SetInnerTopVisible(true);
    SetLowerBodyVisible(bPublic && WardrobeBottom==RiverfrontLife::Underwear);
    UpdateHair();
    UpdateWatchAttachment();
    if (bInFittingPose) SetFittingPose(true);
}

void ARiverfrontCharacter::EndChangingPose()
{
    if (MovingGarment || ChangingFoot!=INDEX_NONE)
    {
        if (MovingGarment) MovingGarment->DestroyComponent();
        MovingGarment=nullptr;
        ChangingFoot=INDEX_NONE;
        ChangingFootwear=NAME_None;
        SetInnerTopVisible(true);
        SetLowerBodyVisible(WardrobeBottom==RiverfrontLife::Underwear);
    }
    if (!ChangingMesh) return;
    if (LowerBody) LowerBody->SetLeaderPoseComponent(GetMesh());
    for (auto* Part : { Hair.Get(), Wristwatch.Get() })
        if (Part && Part->GetAttachParent()==ChangingMesh)
            Part->AttachToComponent(GetMesh(),FAttachmentTransformRules::KeepRelativeTransform,Part->GetAttachSocketName());
    if (HeldProp && HeldProp->GetAttachParent()==ChangingMesh)
        HeldProp->AttachToComponent(GetMesh(),FAttachmentTransformRules::KeepRelativeTransform,HeldProp->GetAttachSocketName());
    GetMesh()->SetVisibility(true);
    ChangingMesh->DestroyComponent();
    ChangingMesh=nullptr;
}

bool ARiverfrontCharacter::SupportsClothingChange() const
{
    if (bMetaHumanActive)
    {
        return true;
    }
    return !bBlueprintAvatarActive && DefaultAvatarMesh
        && DefaultAvatarMesh->GetPathName().StartsWith(TEXT("/Game/Sabarmati/Riverfront/People/"));
}

bool ARiverfrontCharacter::PreparePosedMesh()
{
    auto* Source=GetMesh();
    if (!bInFittingPose || bBlueprintAvatarActive || !Source->GetSkeletalMeshAsset()) return false;
    if (!ChangingMesh)
    {
        if (!Source->IsVisible() || Source->GetBoneIndex(TEXT("Shoulderl"))==INDEX_NONE) return false;
        ChangingMesh=NewObject<UPoseableMeshComponent>(this);
        AddInstanceComponent(ChangingMesh);
        ChangingMesh->SetupAttachment(Source);
        ChangingMesh->SetSkinnedAssetAndUpdate(Source->GetSkeletalMeshAsset());
        ChangingMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        for (int32 I=0;I<Source->GetNumMaterials();++I) ChangingMesh->SetMaterial(I,Source->GetMaterial(I));
        ChangingMesh->RegisterComponent();
        // Keep the original scalp hidden beneath the fitted haircut on the posing mesh.
        for (int32 Slot=0;Slot<Source->GetNumMaterials();++Slot)
            for (int32 LOD=0;LOD<Source->GetNumLODs();++LOD)
                if (!Source->IsMaterialSectionShown(Slot,LOD))
                    ChangingMesh->ShowMaterialSection(Slot,INDEX_NONE,false,LOD);
        if (LowerBody) LowerBody->SetLeaderPoseComponent(ChangingMesh);
        for (auto* Part : { Hair.Get(), Wristwatch.Get() })
            if (Part && Part->GetAttachParent()==Source)
                Part->AttachToComponent(ChangingMesh,FAttachmentTransformRules::KeepRelativeTransform,Part->GetAttachSocketName());
        if (HeldProp && HeldProp->GetAttachParent()==Source)
            HeldProp->AttachToComponent(ChangingMesh,FAttachmentTransformRules::KeepRelativeTransform,HeldProp->GetAttachSocketName());
        Source->SetVisibility(false);
    }
    return true;
}

void ARiverfrontCharacter::PoseChangingSleeves(float Lift,float PulloverWeight,float SleevePass)
{
    if (!PreparePosedMesh()) return;
    ApplySleevePose(Lift,PulloverWeight,SleevePass);
    // The fitting room pauses the world; publish the pose on Slate's active timer.
    ChangingMesh->RefreshBoneTransforms();
    ChangingMesh->RefreshFollowerComponents();
}

void ARiverfrontCharacter::ApplySleevePose(float Lift,float PulloverWeight,float SleevePass)
{
    auto* Source=GetMesh();
    ChangingMesh->CopyPoseFromSkeletalComponent(Source);
    for (int32 Index=0;Index<2;++Index)
    {
        const FString Side=Index?TEXT("r"):TEXT("l");
        const double Sign=Index?1.:-1.;
        const auto Aim=[&](const TCHAR* Joint,const TCHAR* Next,const FVector& Direction)
        {
            const FName Bone(*(FString(Joint)+Side)), Child(*(FString(Next)+Side));
            auto Transform=ChangingMesh->GetBoneTransformByName(Bone,EBoneSpaces::ComponentSpace);
            const FVector From=(ChangingMesh->GetBoneLocationByName(Child,EBoneSpaces::ComponentSpace)-Transform.GetLocation()).GetSafeNormal();
            const FVector To=Source->GetRelativeRotation().UnrotateVector(Direction.GetSafeNormal());
            const float Reach=Index ? FMath::SmoothStep(.12f,1.f,Lift) : FMath::SmoothStep(0.f,.84f,Lift);
            const FQuat Delta=FQuat::Slerp(FQuat::Identity,FQuat::FindBetweenNormals(From,To),Reach);
            Transform.SetRotation(Delta*Transform.GetRotation());
            ChangingMesh->SetBoneTransformByName(Bone,Transform,EBoneSpaces::ComponentSpace);
        };
        // Lead with one elbow, then reach across the placket to free the other sleeve.
        const float FreeSleeve=FMath::Clamp((Index ? SleevePass : -SleevePass),0.f,1.f);
        const FVector ShirtUpper=FMath::Lerp(Index?FVector(.39,.31,-.78):FVector(.56,-.24,-.67),
            FVector(.24,.78*Sign,-.52),FreeSleeve);
        const FVector ShirtForearm=FMath::Lerp(Index?FVector(.37,-.52,.68):FVector(.78,.22,-.15),
            FVector(.38,-.72*Sign,.35),FreeSleeve);
        Aim(TEXT("Shoulder"),TEXT("Elbow"),FMath::Lerp(ShirtUpper,FVector(.52,.59*Sign,.61),PulloverWeight));
        Aim(TEXT("Elbow"),TEXT("Hand"),FMath::Lerp(ShirtForearm,FVector(-.10,-.69*Sign,.78),PulloverWeight));
    }
}

bool ARiverfrontCharacter::LieOnBed(const FVector& Pillow)
{
    auto* Body=GetAvatarMesh();
    // An assembled Blueprint may have additional components outside the body hierarchy.
    if (bLyingOnBed || bBlueprintAvatarActive || !Body || !Body->IsVisible()
        || !Body->DoesSocketExist(TEXT("Head"))) return false;
    SetFittingPose(true);
    BeforeBed=Body->GetRelativeTransform();
    HeadInMesh=Body->GetSocketTransform(TEXT("Head"),RTS_Component).GetLocation();
    BedHead=Pillow;
    const int32 Shoes=Body->GetMaterialIndex(TEXT("shoe"));
    if (Shoes!=INDEX_NONE)
        for (int32 LOD=0;LOD<Body->GetSkinnedAsset()->GetLODNum();++LOD)
            if (Body->IsMaterialSectionShown(Shoes,LOD))
            {
                Body->ShowMaterialSection(Shoes,INDEX_NONE,false,LOD);
                BedShoeLODs.Add(LOD);
            }
    BedTime=0.f;
    bLyingOnBed=true;
    if (SupportsClothingChange()) SetLowerBodyVisible(WardrobeBottom==RiverfrontLife::Underwear);
    UpdateBedPose();
    return true;
}

void ARiverfrontCharacter::UpdateBedPose()
{
    auto* Body=GetAvatarMesh();
    const FTransform Standing=BeforeBed*Body->GetAttachParent()->GetComponentTransform();
    const FQuat Sleep=FRotationMatrix::MakeFromXZ(FVector(-.88,0,.45),FVector::RightVector).ToQuat()*BeforeBed.GetRotation();
    const FVector Scale=Standing.GetScale3D();
    const FVector Pillow=BedHead+FVector(0,0,.38*FMath::Sin(BedTime*1.6));
    const FVector SleepOrigin=Pillow-Sleep.RotateVector(HeadInMesh*Scale);
    if (BedTime<=.9f || Body!=GetMesh() || !PreparePosedMesh())
    {
        Body->SetWorldLocationAndRotation(SleepOrigin,Sleep);
        return;
    }
    const auto Ease=[this](float Start,float End){ return FMath::SmoothStep(Start,End,BedTime); };
    const float Roll=Ease(.9f,1.7f), Sit=Ease(1.42f,2.68f), Stand=Ease(3.0f,4.32f);
    const FQuat Side=FRotationMatrix::MakeFromXZ(FVector(.86,0,.5),FVector::RightVector).ToQuat()*BeforeBed.GetRotation();
    // Drive the pelvis through the mattress edge. The capsule stays grounded at the final stance.
    const FVector Hip=(Body->GetSocketTransform(TEXT("Hipl"),RTS_Component).GetLocation()
                      +Body->GetSocketTransform(TEXT("Hipr"),RTS_Component).GetLocation())*.5;
    const FVector Seated=BedHead+FVector(42,-67,-14);
    const FVector StartHip=SleepOrigin+Sleep.RotateVector(Hip*Scale);
    FVector Pelvis=FMath::Lerp(StartHip,Seated,Sit)+FVector(9*Roll*(1.-Sit),0,0);
    Pelvis=FMath::Lerp(Pelvis,Standing.TransformPosition(Hip),Stand);
    const double Lean=13.*FMath::Sin(PI*Stand);
    const FQuat Upright=FQuat(FVector::RightVector,FMath::DegreesToRadians(Lean))*Standing.GetRotation();
    const FQuat Rotation=FQuat::Slerp(FQuat::Slerp(Sleep,Side,Roll),Upright,Sit);
    Body->SetWorldLocationAndRotation(Pelvis-Rotation.RotateVector(Hip*Scale),Rotation);

    ChangingMesh->CopyPoseFromSkeletalComponent(Body);
    const FTransform Frame=Body->GetComponentTransform();
    const auto Reach=[&](FName Upper,FName Middle,FName End,const FVector& Goal,const FVector& Pole,float Weight)
    {
        if (Weight<=0.f || Body->GetBoneIndex(End)==INDEX_NONE) return;
        auto A=ChangingMesh->GetBoneTransformByName(Upper,EBoneSpaces::ComponentSpace);
        auto B=ChangingMesh->GetBoneTransformByName(Middle,EBoneSpaces::ComponentSpace);
        auto C=ChangingMesh->GetBoneTransformByName(End,EBoneSpaces::ComponentSpace);
        const FVector Target=FMath::Lerp(C.GetLocation(),Frame.InverseTransformPosition(Goal),Weight);
        AnimationCore::SolveTwoBoneIK(A,B,C,Frame.InverseTransformPosition(Pole),Target,false,1.,1.);
        ChangingMesh->SetBoneTransformByName(Upper,A,EBoneSpaces::ComponentSpace);
        ChangingMesh->SetBoneTransformByName(Middle,B,EBoneSpaces::ComponentSpace);
        if (End==TEXT("Footl") || End==TEXT("Footr"))
        {
            const FQuat Flat=Standing.GetRotation()*Body->GetSocketTransform(End,RTS_Component).GetRotation();
            C.SetRotation(FQuat::Slerp(C.GetRotation(),Frame.GetRotation().Inverse()*Flat,Weight));
            ChangingMesh->SetBoneTransformByName(End,C,EBoneSpaces::ComponentSpace);
        }
    };
    for (int32 Index=0;Index<2;++Index)
    {
        const bool Right=Index!=0;
        const FName Foot=Right ? TEXT("Footr") : TEXT("Footl");
        const float Swing=Ease(Right?1.65f:1.45f,Right?2.76f:2.58f);
        FVector Target=Standing.TransformPosition(Body->GetSocketTransform(Foot,RTS_Component).GetLocation());
        Target.Z+=18.*FMath::Sin(PI*Swing);
        Reach(Right?TEXT("Hipr"):TEXT("Hipl"),Right?TEXT("Kneer"):TEXT("Kneel"),Foot,
            Target,Target+FVector(95,Right?8:-8,45),Swing);
    }
    const FVector Palm=BedHead+FVector(28,-89,-16);
    Reach(TEXT("Shoulderl"),TEXT("Elbowl"),TEXT("Handl"),Palm,Palm+FVector(-20,-55,40),
        Ease(1.35f,2.18f)*(1.f-Ease(3.f,3.65f)));
    ChangingMesh->RefreshBoneTransforms();
    ChangingMesh->RefreshFollowerComponents();
}

void ARiverfrontCharacter::LeaveBed()
{
    if (!bLyingOnBed) return;
    bLyingOnBed=false;
    auto* Body=GetAvatarMesh();
    for (int32 LOD:BedShoeLODs) Body->ShowMaterialSection(Body->GetMaterialIndex(TEXT("shoe")),INDEX_NONE,true,LOD);
    BedShoeLODs.Reset();
    Body->SetRelativeTransform(BeforeBed);
    SetFittingPose(false);
    if (SupportsClothingChange()) SetLowerBodyVisible(WardrobeBottom==RiverfrontLife::Underwear);
}

void ARiverfrontCharacter::SetFittingPose(bool bFitting)
{
    if (bMetaHumanActive)
    {
        bInFittingPose = bFitting;
        return;
    }
    auto* Movement = GetCharacterMovement();
    if (!bFitting)
    {
        EndChangingPose();
        if (!bInFittingPose) return;
        bInFittingPose = false;
        Movement->bOrientRotationToMovement = bOrientBeforeFitting;
        if (bBlueprintAvatarActive) ReceiveAvatarFittingPose(false);
        if (LocomotionBlend)
            StartResidentGait();
        else if (!bBlueprintAvatarActive)
            GetMesh()->SetPlayRate(1.f);
        return;
    }
    FinishTraversal(true);
    if (!bInFittingPose) bOrientBeforeFitting = Movement->bOrientRotationToMovement;
    bInFittingPose = true;
    Movement->StopMovementImmediately();
    ConsumeMovementInputVector();
    Movement->bOrientRotationToMovement = false;
    if (bBlueprintAvatarActive)
    {
        ReceiveAvatarFittingPose(true);
        if (!AuthoredMotionBody) return;
    }
    UAnimSequence* Idle = AuthoredMotionBody ? AuthoredAvatarMotion->FittingIdle.Get()
        : AnimationClips.IsValidIndex(0) ? AnimationClips[0].Get() : nullptr;
    if (!Idle) return;

    // Menus can pause the world before the next animation tick. Evaluate a
    // neutral stance now so the fitting view cannot inherit a frozen footstep.
    auto* Body = GetAvatarMesh();
    ActiveSequence = Idle;
    Body->PlayAnimation(ActiveSequence, true);
    Body->SetPosition(ActiveSequence->GetPlayLength() * .25f, false);
    Body->SetPlayRate(0.f);
    Body->TickAnimation(0.f, false);
    Body->RefreshBoneTransforms();
    Body->UpdateChildTransforms();
    Body->MarkRenderDynamicDataDirty();
}

void ARiverfrontCharacter::AdvanceFittingIdle(float DeltaSeconds)
{
    // Close-ups can breathe while the simulation is paused. Keep held and dressing poses in charge.
    if (!bInFittingPose || bBlueprintAvatarActive || ChangingMesh || HeldProp || !ActiveSequence) return;
    const float Length=ActiveSequence->GetPlayLength();
    if (Length<=KINDA_SMALL_NUMBER) return;
    auto* Body=GetAvatarMesh();
    Body->SetPosition(FMath::Fmod(Body->GetPosition()+FMath::Clamp(DeltaSeconds,0.f,.10f),Length),false);
    Body->TickAnimation(0.f,false);
    Body->RefreshBoneTransforms();
    Body->RefreshFollowerComponents();
    Body->UpdateChildTransforms();
    Body->MarkRenderDynamicDataDirty();
}

void ARiverfrontCharacter::UpdateWatchAttachment()
{
    Wristwatch->SetVisibility(false);
    const auto* Item=RiverfrontLife::FindItem(WardrobeAccessory);
    if (!Item || Item->Slot!=ERiverfrontWearSlot::Accessory || !Wristwatch->GetStaticMesh()) return;
    auto* Body = GetAvatarMesh();
    const USkeletalMesh* Model = Body->GetSkeletalMeshAsset();
    if (!Model) return;
    const FReferenceSkeleton& Skeleton = Model->GetRefSkeleton();
    int32 Wrist = Skeleton.FindBoneIndex(TEXT("Handl"));
    if (Wrist == INDEX_NONE) Wrist = Skeleton.FindBoneIndex(TEXT("Hand_L"));
    if (Wrist == INDEX_NONE) return;
    const int32 Elbow = Skeleton.GetParentIndex(Wrist);
    if (Elbow == INDEX_NONE) return;
    // Derive the bracelet's rotation in the bone's local reference frame so it
    // stays around the wrist throughout locomotion on either supported rig.
    const FTransform Hand = Skeleton.GetBoneAbsoluteTransform(Wrist);
    const FVector Axis = (Hand.GetLocation() - Skeleton.GetBoneAbsoluteTransform(Elbow).GetLocation()).GetSafeNormal();
    const FVector Outside = Body->GetComponentTransform().InverseTransformVectorNoScale(-GetActorRightVector());
    const FTransform Fit(FRotationMatrix::MakeFromZX(Axis, Outside).ToQuat(), Hand.GetLocation()-Axis*2.7);
    Wristwatch->AttachToComponent(Body, FAttachmentTransformRules::SnapToTargetNotIncludingScale, Skeleton.GetBoneName(Wrist));
    Wristwatch->SetRelativeTransform(Fit.GetRelativeTransform(Hand));
    DyeWatch(*Wristwatch,WardrobeAccessory);
    Wristwatch->SetVisibility(true);
}

void ARiverfrontCharacter::DyeWatch(UStaticMeshComponent& Watch,FName Item)
{
    const auto* Entry=RiverfrontLife::FindItem(Item);
    const FName Case(TEXT("brushed_case"));
    const int32 Index=Watch.GetMaterialIndex(Case);
    if (!Entry || Index==INDEX_NONE) return;
    if (Item==TEXT("watch")) Watch.SetMaterial(Index,Watch.GetStaticMesh()->GetStaticMaterials()[Index].MaterialInterface);
    else DyeWardrobeSection(Watch,Case,Entry->Tint);
}

bool ARiverfrontCharacter::GetWardrobeShirtColor(FLinearColor& Out) const
{
    // MetaHuman garments keep their synthesized fabric look; the catalogue tint is the
    // visible shirt colour the wardrobe and mirror systems reason about.
    if (bMetaHumanActive)
    {
        const auto* Item = RiverfrontLife::FindItem(WardrobeOutfit);
        if (!Item) return false;
        Out = Item->Tint;
        return true;
    }
    int32 Slot=GetMesh()->GetMaterialIndex(TEXT("western_top"));
    if (Slot==INDEX_NONE) Slot=GetMesh()->GetMaterialIndex(TEXT("top_teal_woven"));
    auto* MID = Slot != INDEX_NONE ? Cast<UMaterialInstanceDynamic>(GetMesh()->GetMaterial(Slot)) : nullptr;
    if (!MID) return false;
    Out = MID->K2_GetVectorParameterValue(TEXT("BaseColorFactor"));
    return true;
}

bool ARiverfrontCharacter::HasWristwatchVisible() const
{
    return Wristwatch->IsVisible() && Wristwatch->GetStaticMesh() && !Wristwatch->GetAttachSocketName().IsNone();
}

void ARiverfrontCharacter::UpdateSwimPose(float DeltaSeconds,bool InWater)
{
    if (!InWater && !bSwimPose) return;
    auto* Body=GetAvatarMesh();
    if (!Body || Body!=GetMesh()) return;
    if (!bSwimPose)
    {
        DryMeshTransform=Body->GetRelativeTransform();
        bSwimPose=true;
        if (auto* Anim=Body->GetAnimInstance()) Anim->Montage_Stop(.18f);
        bWasAirborne=bPlayedFall=false;
    }
    const float Cruise=FMath::Clamp(float(GetVelocity().Size2D()/145.),0.f,1.f);
    const float Target=InWater?FMath::Lerp(12.f,68.f,Cruise):0.f;
    SwimPitch=FMath::FInterpConstantTo(SwimPitch,Target,DeltaSeconds,120.f);
    const FQuat Lean(FVector::RightVector,FMath::DegreesToRadians(SwimPitch));
    // Rotate the swimmer about the hips rather than the mesh origin under the feet.
    const FVector Pivot(0,0,88.);
    Body->SetRelativeLocationAndRotation(DryMeshTransform.GetLocation()+Pivot-Lean.RotateVector(Pivot),
        Lean*DryMeshTransform.GetRotation());
    if (!InWater && SwimPitch<=0.f) { Body->SetRelativeTransform(DryMeshTransform); bSwimPose=false; }
}

void ARiverfrontCharacter::BeginSeatExit(const FVector& Seat,const FVector& Landing,const FVector& Out)
{
    Tags.Add(TEXT("DisplacedDriver"));
    ExitStart=Seat; ExitStart.Z=FMath::Max(Seat.Z,Landing.Z-28.);
    ExitLanding=Landing; ExitDirection=Out; ExitElapsed=0.f;
    SetActorEnableCollision(false);
    GetCharacterMovement()->bRunPhysicsWithNoController=true;
    GetCharacterMovement()->DisableMovement();
    SetActorLocationAndRotation(ExitStart,Out.Rotation());
    SetLifeSpan(24.f);
}

void ARiverfrontCharacter::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bIsCrouched || CrouchCameraDrop > 0.f)
    {
        CrouchCameraDrop = FMath::FInterpConstantTo(CrouchCameraDrop, bIsCrouched ? 36.f : 0.f, DeltaSeconds, 110.f);
        Arm->TargetOffset.Z = 54. + (92. - GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()) - CrouchCameraDrop;
    }
    if (ExitElapsed>=0.f)
    {
        ExitElapsed+=DeltaSeconds;
        const float T=FMath::Min(ExitElapsed/.38f,1.f);
        SetActorLocation(FMath::Lerp(ExitStart,ExitLanding,T)+FVector(0,0,39.*FMath::Sin(T*PI)));
        GetMesh()->SetRelativeRotation(FRotator(0,GetMesh()->GetRelativeRotation().Yaw,26.f*FMath::Sin(T*PI)));
        if (T>=1.f)
        {
            ExitElapsed=-1.f;
            SetActorEnableCollision(true);
            GetCharacterMovement()->SetMovementMode(MOVE_Falling);
            LaunchCharacter(ExitDirection*230.+FVector(0,0,140.),true,true);
        }
        return;
    }
    if (bLyingOnBed) { BedTime+=DeltaSeconds; UpdateBedPose(); return; }
    if (bInFittingPose || bDrowned) return;
    const bool Swimming=IsPlayerControlled() && GetCharacterMovement()->IsSwimming();
    UpdateSwimPose(DeltaSeconds,Swimming);
    if (Swimming)
    {
        const double Depth=SabarmatiDistrict::SurfaceZ-GetActorLocation().Z;
        // Tread water with the face above the surface until the player holds Dive.
        const float Vertical=bDiving ? -1.f : FMath::Clamp(float((Depth-38.)/45.),-.7f,1.f);
        AddMovementInput(FVector::UpVector,Vertical);
        Breath=Depth>65. ? FMath::Max(0.f,Breath-DeltaSeconds) : FMath::Min(16.f,Breath+3.f*DeltaSeconds);
        if (Breath<=0.f)
        {
            bDrowned=true;
            if (auto* PC=Cast<ARiverfrontPlayerController>(Controller)) PC->Drowned();
        }
        return;
    }
    Breath=FMath::Min(16.f,Breath+3.f*DeltaSeconds);
    UpdateTraversal();
    if (bMetaHumanActive)
    {
        if (JustLandedTimer > 0.f)
        {
            JustLandedTimer = FMath::Max(0.f, JustLandedTimer - DeltaSeconds);
            if (JustLandedTimer <= 0.f)
            {
                bJustLandedMotion = false;
            }
        }
        return;
    }
    UpdateGroundedBodyDynamics(DeltaSeconds);
    UpdateFacialExpressions(DeltaSeconds);
    const float FlatSpeed = GetVelocity().Size2D();
    const auto* Body = GetAvatarMesh();
    UpdateAirAnimation();
    if (!IsHidden() && FlatSpeed > 12.f && GetCharacterMovement()->IsMovingOnGround())
    {
        bool bContact = false;
        FVector Foot = GetActorLocation() - FVector(0,0,87);
        const auto* Resident = Cast<URiverfrontLocomotionInstance>(Body->GetAnimInstance());
        if (!AuthoredMotionBody && LocomotionBlend && (Resident || Body->GetSingleNodeInstance()))
        {
            // Unreal advances blend spaces in normalized time. The clips strike
            // left at 0 and right at 0.5 throughout the walk-to-run transition.
            const float Phase = Resident ? Resident->GetGaitPhase() : Body->GetPosition();
            const int32 ContactHalf = Phase < .5f ? 0 : 1;
            bContact = LastContactHalf != INDEX_NONE && ContactHalf != LastContactHalf;
            LastContactHalf = ContactHalf;
            if (bContact) Foot = Body->GetSocketLocation(ContactHalf ? TEXT("Footr") : TEXT("Footl"));
        }
        else
        {
            StepTravel += FlatSpeed * DeltaSeconds;
            const float StepLength = FMath::Lerp(69.f,112.f,FMath::Clamp(FlatSpeed/600.f,0.f,1.f));
            bContact = StepTravel >= StepLength;
            if (bContact) StepTravel = FMath::Fmod(StepTravel,StepLength);
        }
        if (bContact)
        {
            ++StepIndex;
            USoundWave* Step = StepIndex % 3 == 0 ? GritStep.Get() : StoneStep.Get();
            if (Step) UGameplayStatics::PlaySoundAtLocation(this,Step,Foot,.18f+FMath::Min(FlatSpeed/1600.f,.3f),.94f+(StepIndex%4)*.042f);
            if (IsPlayerControlled()) UAISense_Hearing::ReportNoiseEvent(this, Foot, 1.f, this, 400.f, TEXT("PlayerFootstep"));
        }
    }
    else
    {
        LastContactHalf = INDEX_NONE;
        StepTravel = 0.f;
    }
    if (bBlueprintAvatarActive) return;
    if (bUsesImportedMesh)
    {
        if (LocomotionBlend)
        {
            if (auto* Player = GetMesh()->GetSingleNodeInstance())
                Player->SetBlendSpacePosition(FVector(FlatSpeed,0,0));
            return;
        }
        const int32 State = FlatSpeed < 9 ? 0 : FlatSpeed < (WalkSpeed + SprintSpeed) * .5f ? 1 : 2;
        UAnimSequence* Sequence = AnimationClips[State].Get();
        if (!Sequence)
        {
            Sequence = AnimationClips[0].Get();
        }
        if (Sequence && Sequence != ActiveSequence.Get())
        {
            ActiveSequence = Sequence;
            GetMesh()->PlayAnimation(Sequence, true);
        }
        if (Sequence)
        {
            const float Rate = State == 0 ? 1.f
                : FMath::Clamp(static_cast<float>(FlatSpeed / (State == 1 ? WalkSpeed : SprintSpeed)), .65f, 1.35f);
            GetMesh()->SetPlayRate(Rate);
        }
        return;
    }

    if (FlatSpeed > 9)
    {
        GaitPhase = FMath::Fmod(GaitPhase + DeltaSeconds * (3.0 + FlatSpeed * .020), 2.0 * UE_PI);
    }
    const double Swing = GetCharacterMovement()->IsFalling() ? 13.0
        : FMath::Sin(GaitPhase) * FMath::Min(38.0, FlatSpeed * .085);
    const auto Animate = [DeltaSeconds](USceneComponent* Joint, double Angle)
    {
        Joint->SetRelativeRotation(FMath::RInterpTo(Joint->GetRelativeRotation(),
            FRotator(Angle, 0, 0), DeltaSeconds, 18.f));
    };
    Animate(LeftLeg, Swing);
    Animate(RightLeg, -Swing);
    Animate(LeftArm, -Swing * .62);
    Animate(RightArm, Swing * .62);
}

void ARiverfrontCharacter::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindAxis(TEXT("Forward"), this, &ARiverfrontCharacter::MoveForward);
    Input->BindAxis(TEXT("Side"), this, &ARiverfrontCharacter::MoveSide);
    Input->BindAxis(TEXT("LookYaw"), this, &APawn::AddControllerYawInput);
    Input->BindAxis(TEXT("LookPitch"), this, &APawn::AddControllerPitchInput);
    Input->BindAction(TEXT("BrakeOrJump"), IE_Pressed, this, &ARiverfrontCharacter::JumpOrTraverse);
    Input->BindAction(TEXT("BrakeOrJump"), IE_Released, this, &ACharacter::StopJumping);
    Input->BindAction(TEXT("Crouch"), IE_Pressed, this, &ARiverfrontCharacter::BeginCrouch);
    Input->BindAction(TEXT("Crouch"), IE_Released, this, &ARiverfrontCharacter::EndCrouch);
    Input->BindAction(TEXT("Sprint"), IE_Pressed, this, &ARiverfrontCharacter::Sprint);
    Input->BindAction(TEXT("Sprint"), IE_Released, this, &ARiverfrontCharacter::StopSprint);
    Input->BindAction(TEXT("Interact"), IE_Pressed, this, &ARiverfrontCharacter::Interact);
    Input->BindAction(TEXT("VehicleDoor"),IE_Pressed,this,&ARiverfrontCharacter::OpenCarDoor);
    Input->BindAction(TEXT("Reset"), IE_Pressed, this, &ARiverfrontCharacter::ResetWalk);
    Input->BindAction(TEXT("DebugStats"), IE_Pressed, this, &ARiverfrontCharacter::ToggleStats);
}

void ARiverfrontCharacter::BeginCrouch()
{
    if (!bInFittingPose && !TraversalSource && !IsMoveInputIgnored() && GetCharacterMovement()->IsMovingOnGround())
        Crouch();
}

void ARiverfrontCharacter::EndCrouch()
{
    UnCrouch();
}

void ARiverfrontCharacter::JumpOrTraverse()
{
    if (auto* Player = Cast<ARiverfrontPlayerController>(Controller); Player && Player->PillowDodge()) return;
    if (IsMoveInputIgnored() || TraversalSource || bInFittingPose || bIsCrouched || GetCharacterMovement()->IsSwimming()) return;
    if (bBlueprintAvatarActive && TryAvatarTraversal()) return;
    if (TryStreetTraversal()) return;
    Jump();
}

void ARiverfrontCharacter::MoveForward(float Amount)
{
    if (Controller && !TraversalSource)
    {
        AddMovementInput(FRotator(0, Controller->GetControlRotation().Yaw, 0).Vector(), Amount);
    }
}

void ARiverfrontCharacter::MoveSide(float Amount)
{
    if (Controller && !TraversalSource)
    {
        AddMovementInput(FRotator(0, Controller->GetControlRotation().Yaw + 90, 0).Vector(), Amount);
    }
}

FString ARiverfrontCharacter::GetWaterHint() const
{
    if (bDrowned) return TEXT("Drowned  ·  Returning to Flat 2B");
    if (!GetCharacterMovement()->IsSwimming()) return {};
    return FString::Printf(TEXT("Swimming   ·   Hold sprint to dive   ·   Air %d%%"),FMath::RoundToInt(Breath*6.25f));
}

void ARiverfrontCharacter::Sprint()
{
    if (IsMoveInputIgnored()) return;
    bDiving=true;
    GetCharacterMovement()->MaxWalkSpeed = SprintSpeed;
}

void ARiverfrontCharacter::StopSprint()
{
    bDiving=false;
    GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
}

void ARiverfrontCharacter::OpenCarDoor()
{
    if (auto* Player=Cast<ARiverfrontPlayerController>(GetController())) Player->OpenFocusedVehicleDoor();
}

bool ARiverfrontCharacter::CanUseWorldInteraction() const
{
    return !TraversalSource && !bDrowned && !GetCharacterMovement()->IsSwimming();
}

void ARiverfrontCharacter::Interact()
{
    if (auto* Player=Cast<ARiverfrontPlayerController>(GetController())) Player->Interact();
}

void ARiverfrontCharacter::SetInCar(bool bInCar)
{
    FinishTraversal(true);
    SetActorHiddenInGame(bInCar);
    if (AuthoredMotionBody && AuthoredMotionBody->GetOwner() != this)
        AuthoredMotionBody->GetOwner()->SetActorHiddenInGame(bInCar);
    if (bBlueprintAvatarActive) ReceiveAvatarInCar(bInCar);
    if (bMetaHumanActive)
    {
        if (MetaHumanClothTop) MetaHumanClothTop->SetComponentTickEnabled(!bInCar);
        if (MetaHumanClothBottom) MetaHumanClothBottom->SetComponentTickEnabled(!bInCar);
        if (MetaHumanShoes) MetaHumanShoes->SetComponentTickEnabled(!bInCar);
        for (UGroomComponent* Groom : MetaHumanGrooms)
        {
            if (Groom) Groom->SetComponentTickEnabled(!bInCar);
        }
    }
    SetActorEnableCollision(!bInCar);
    SetActorTickEnabled(!bInCar);
    GetCharacterMovement()->StopMovementImmediately();
    StopSprint();
    StopJumping();
    if (bInCar)
    {
        GetCharacterMovement()->DisableMovement();
    }
    else
    {
        GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    }
}

void ARiverfrontCharacter::ResetWalk()
{
    if (bSharedSeated) return;
    if (IsMoveInputIgnored()) return;
    FinishTraversal(true);
    GetCharacterMovement()->StopMovementImmediately();
    const ARiverfrontGameMode* Mode = GetWorld()->GetAuthGameMode<ARiverfrontGameMode>();
    const FVector Spawn = Mode ? Mode->GetWalkSpawn() : ARiverfrontWorld::SpawnPoint;
    const double Yaw = Mode ? Mode->GetSpawnYaw() : ARiverfrontWorld::SpawnYaw;
    for (TActorIterator<ARiverfrontWorld> It(GetWorld()); It; ++It) It->PrepareCityTravel(Spawn);
    if (TeleportTo(Spawn, FRotator(0, Yaw, 0)))
    {
        if (Controller)
        {
            Controller->SetControlRotation(FRotator(-7.0, Yaw, 0.0));
        }
        GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    }
}

void ARiverfrontCharacter::ToggleStats()
{
    if (APlayerController* Player = Cast<APlayerController>(Controller))
    {
        Player->ConsoleCommand(TEXT("stat unit"));
    }
}

void ARiverfrontCharacter::SetSocialLookTarget(AActor* Target, float Duration)
{
    SocialLookTarget = Target;
    SocialLookTimer = Target ? Duration : 0.f;
}

void ARiverfrontCharacter::SetSocialHandGoal(bool bRight, const FVector& WorldPalm, const FVector& WorldElbowPole, float Alpha, float FingerCurl)
{
    if (bMetaHumanActive)
    {
        return;
    }
    const int32 Index = bRight ? 1 : 0;
    bSocialHandGoal[Index] = Alpha > 0.f;
    SocialHandPalm[Index] = WorldPalm;
    SocialHandPole[Index] = WorldElbowPole;
    SocialHandTargetAlpha[Index] = FMath::Clamp(Alpha, 0.f, 1.f);
    SocialFingerTarget[Index] = FMath::Clamp(FingerCurl, 0.f, 1.f);
}

void ARiverfrontCharacter::ClearSocialHandGoals()
{
    for (int32 I = 0; I < 2; ++I)
    {
        bSocialHandGoal[I] = false;
        SocialHandTargetAlpha[I] = 0.f;
        SocialFingerTarget[I] = 0.22f;
    }
}

float ARiverfrontCharacter::GetSocialHandContact(bool bRight, FVector& OutPalm, FVector& OutElbow) const
{
    const int32 Index = bRight ? 1 : 0;
    if (SocialHandCurrentAlpha[Index] <= 0.005f) return 0.f;
    OutPalm = SocialHandPalm[Index];
    OutElbow = SocialHandPole[Index];
    return SocialHandCurrentAlpha[Index];
}

void ARiverfrontCharacter::SetBodyGesturePose(float ForwardLeanDeg, float HeadTiltDeg, float Smile, bool bCloseEyes)
{
    TargetChestLean = FMath::Clamp(ForwardLeanDeg, -12.f, 28.f);
    TargetHeadTilt = FMath::Clamp(HeadTiltDeg, -22.f, 22.f);
    TargetSocialSmile = FMath::Clamp(Smile, 0.f, 1.f);
    bCloseEyesForGesture = bCloseEyes;
}

void ARiverfrontCharacter::GetLocomotionRealism(float& OutBreathSignal, float& OutLeanPitch, float& OutBankRoll,
    float& OutLookYaw, float& OutLookPitch, float& OutHeadTilt, float& OutChestLean,
    float& OutPelvisDrop, float& OutFootOffsetL, float& OutFootOffsetR,
    FVector& OutFootNormalL, FVector& OutFootNormalR, float& OutFootIKAlpha) const
{
    OutBreathSignal = BreathSignal;
    OutLeanPitch = SmoothedLeanPitch;
    OutBankRoll = SmoothedBankRoll;
    OutLookYaw = SmoothedLookYaw;
    OutLookPitch = SmoothedLookPitch;
    OutHeadTilt = SmoothedHeadTilt;
    OutChestLean = SmoothedChestLean;
    OutPelvisDrop = PelvisDropOffset;
    OutFootOffsetL = FootOffsetL;
    OutFootOffsetR = FootOffsetR;
    OutFootNormalL = FootNormalL;
    OutFootNormalR = FootNormalR;
    OutFootIKAlpha = FootIKAlpha;
}

void ARiverfrontCharacter::UpdateGroundedBodyDynamics(float DeltaSeconds)
{
    const float SafeDt = FMath::Clamp(DeltaSeconds, 0.001f, 0.1f);
    const FVector Velocity = GetVelocity();
    const float FlatSpeed = Velocity.Size2D();
    const float CurrentYaw = GetActorRotation().Yaw;
    if (!bHasMotionHistory)
    {
        PreviousYaw = CurrentYaw;
        PreviousVelocity = Velocity;
        bHasMotionHistory = true;
    }

    const float YawRate = FMath::FindDeltaAngleDegrees(PreviousYaw, CurrentYaw) / SafeDt;
    const FVector Accel = (Velocity - PreviousVelocity) / SafeDt;
    const float ForwardAccel = FVector::DotProduct(Accel, GetActorForwardVector());
    PreviousYaw = CurrentYaw;
    PreviousVelocity = Velocity;

    BreathExertion = FMath::FInterpTo(BreathExertion, FMath::Clamp(FlatSpeed / SprintSpeed, 0.f, 1.f),
        SafeDt, FlatSpeed > 150.f ? 0.65f : 0.25f);
    BreathPhase = FMath::Fmod(BreathPhase + SafeDt * FMath::Lerp(1.65f, 3.7f, BreathExertion), 2.f * PI);
    BreathSignal = FMath::Sin(BreathPhase) * FMath::Lerp(0.9f, 1.9f, BreathExertion);

    const float TargetBank = FMath::Clamp(YawRate * 0.022f * FMath::Clamp(FlatSpeed / 120.f, 0.f, 1.f), -7.f, 7.f);
    const float TargetPitch = FMath::Clamp(ForwardAccel * 0.007f + FlatSpeed * 0.008f, -5.f, 6.f);
    SmoothedBankRoll = FMath::FInterpTo(SmoothedBankRoll, TargetBank, SafeDt, 7.f);
    SmoothedLeanPitch = FMath::FInterpTo(SmoothedLeanPitch, TargetPitch, SafeDt, 7.f);
    SmoothedChestLean = FMath::FInterpTo(SmoothedChestLean, TargetChestLean, SafeDt, 7.f);
    SmoothedHeadTilt = FMath::FInterpTo(SmoothedHeadTilt, TargetHeadTilt, SafeDt, 7.f);

    float GoalLookYaw = 0.f, GoalLookPitch = 0.f;
    if (SocialLookTimer > 0.f) SocialLookTimer = FMath::Max(0.f, SocialLookTimer - SafeDt);
    if (SocialLookTarget.IsValid() && SocialLookTimer > 0.f)
    {
        const FVector Eye = GetActorLocation() + FVector(0., 0., 62.);
        FVector Aim = SocialLookTarget->GetActorLocation() + FVector(0., 0., 62.);
        if (const auto* OtherChar = Cast<ARiverfrontCharacter>(SocialLookTarget.Get()))
            if (const auto* OtherMesh = OtherChar->GetAvatarMesh(); OtherMesh && OtherMesh->DoesSocketExist(TEXT("Head")))
                Aim = OtherMesh->GetSocketLocation(TEXT("Head"));
        const FRotator ToTarget = (Aim - Eye).Rotation();
        const float RelYaw = FMath::FindDeltaAngleDegrees(CurrentYaw, ToTarget.Yaw);
        if (FMath::Abs(RelYaw) < 105.f)
        {
            GoalLookYaw = FMath::Clamp(RelYaw, -46.f, 46.f);
            GoalLookPitch = FMath::Clamp(FMath::FindDeltaAngleDegrees(0.f, ToTarget.Pitch), -22.f, 22.f);
        }
    }
    else if (IsPlayerControlled() && Controller && !IsMoveInputIgnored())
    {
        const FRotator Control = Controller->GetControlRotation();
        const float RelYaw = FMath::FindDeltaAngleDegrees(CurrentYaw, Control.Yaw);
        if (FMath::Abs(RelYaw) < 95.f)
        {
            GoalLookYaw = FMath::Clamp(RelYaw * 0.55f, -34.f, 34.f);
            GoalLookPitch = FMath::Clamp(FMath::FindDeltaAngleDegrees(0.f, Control.Pitch) * 0.42f, -16.f, 16.f);
        }
    }
    SmoothedLookYaw = FMath::FInterpTo(SmoothedLookYaw, GoalLookYaw, SafeDt, 6.5f);
    SmoothedLookPitch = FMath::FInterpTo(SmoothedLookPitch, GoalLookPitch, SafeDt, 6.5f);

    for (int32 I = 0; I < 2; ++I)
    {
        SocialHandCurrentAlpha[I] = FMath::FInterpConstantTo(SocialHandCurrentAlpha[I],
            bSocialHandGoal[I] ? SocialHandTargetAlpha[I] : 0.f, SafeDt, 4.5f);
        SocialFingerCurrent[I] = FMath::FInterpTo(SocialFingerCurrent[I],
            bSocialHandGoal[I] ? SocialFingerTarget[I] : 0.22f, SafeDt, 8.f);
    }

    const bool bCanFootIK = !bIsCrouched && !TraversalSource && !bInFittingPose && !bSharedSeated
        && !bPorchDancing && !bLyingOnBed && GetCharacterMovement()->IsMovingOnGround()
        && !GetCharacterMovement()->IsSwimming();
    const float SpeedScale = 1.f - FMath::Clamp((FlatSpeed - 150.f) / 220.f, 0.f, 0.55f);
    FootIKAlpha = FMath::FInterpTo(FootIKAlpha, bCanFootIK ? SpeedScale : 0.f, SafeDt, 10.f);
    if (FootIKAlpha > 0.02f && GetMesh()->DoesSocketExist(TEXT("Footl")) && GetMesh()->DoesSocketExist(TEXT("Footr")))
    {
        const double ActorFeetZ = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        const FCollisionObjectQueryParams StaticOnly(ECC_WorldStatic);
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(ResidentFootIK), false, this);
        const auto SampleFoot = [&](FName Socket, float& OutOffset, FVector& OutNormal)
        {
            const FVector FootPos = GetMesh()->GetSocketLocation(Socket);
            FHitResult Hit;
            if (GetWorld()->LineTraceSingleByObjectType(Hit, FVector(FootPos.X, FootPos.Y, ActorFeetZ + 32.),
                FVector(FootPos.X, FootPos.Y, ActorFeetZ - 34.), StaticOnly, Query) && Hit.ImpactNormal.Z > 0.55f)
            {
                const float Raw = FMath::Clamp(float(Hit.ImpactPoint.Z - ActorFeetZ), -24.f, 20.f);
                OutOffset = FMath::FInterpTo(OutOffset, Raw, SafeDt, 14.f);
                OutNormal = FMath::VInterpTo(OutNormal, Hit.ImpactNormal, SafeDt, 14.f).GetSafeNormal();
            }
            else
            {
                OutOffset = FMath::FInterpTo(OutOffset, 0.f, SafeDt, 10.f);
                OutNormal = FMath::VInterpTo(OutNormal, FVector::UpVector, SafeDt, 10.f).GetSafeNormal();
            }
        };
        SampleFoot(TEXT("Footl"), FootOffsetL, FootNormalL);
        SampleFoot(TEXT("Footr"), FootOffsetR, FootNormalR);
        PelvisDropOffset = FMath::FInterpTo(PelvisDropOffset, FMath::Min(0.f, FMath::Min(FootOffsetL, FootOffsetR)), SafeDt, 14.f);
    }
    else
    {
        FootOffsetL = FMath::FInterpTo(FootOffsetL, 0.f, SafeDt, 10.f);
        FootOffsetR = FMath::FInterpTo(FootOffsetR, 0.f, SafeDt, 10.f);
        PelvisDropOffset = FMath::FInterpTo(PelvisDropOffset, 0.f, SafeDt, 10.f);
    }
}

void ARiverfrontCharacter::UpdateFacialExpressions(float DeltaSeconds)
{
    auto* Body = GetAvatarMesh();
    if (!Body || !Body->GetSkeletalMeshAsset() || bInFittingPose || bSharedSeated || bPorchDancing || bLyingOnBed)
        return;

    const float SafeDt = FMath::Clamp(DeltaSeconds, 0.001f, 0.1f);
    if (bCloseEyesForGesture)
    {
        BlinkDuration = 0.f;
        Body->SetMorphTarget(TEXT("EveningBlink"), 0.92f);
    }
    else
    {
        BlinkCountdown -= SafeDt;
        if (BlinkCountdown <= 0.f)
        {
            BlinkDuration = 0.21f;
            BlinkCountdown = FMath::FRandRange(2.6f, 5.1f);
        }
        float BlinkWeight = 0.f;
        if (BlinkDuration > 0.f)
        {
            BlinkDuration = FMath::Max(0.f, BlinkDuration - SafeDt);
            const float T = 1.f - BlinkDuration / 0.21f;
            BlinkWeight = FMath::SmoothStep(0.f, 0.35f, T) * (1.f - FMath::SmoothStep(0.45f, 1.f, T));
        }
        Body->SetMorphTarget(TEXT("EveningBlink"), BlinkWeight);
    }

    SmoothedSocialSmile = FMath::FInterpTo(SmoothedSocialSmile, TargetSocialSmile, SafeDt, 4.f);
    Body->SetMorphTarget(TEXT("EveningSmile"), SmoothedSocialSmile);

    const float GazeRatio = FMath::Clamp(SmoothedLookYaw / 42.f, -1.f, 1.f);
    Body->SetMorphTarget(TEXT("EveningGazeL"), FMath::Max(0.f, -GazeRatio) * 0.72f);
    Body->SetMorphTarget(TEXT("EveningGazeR"), FMath::Max(0.f, GazeRatio) * 0.72f);

    Body->SetMorphTarget(TEXT("EveningHandL"), SocialFingerCurrent[0]);
    Body->SetMorphTarget(TEXT("EveningHandR"), SocialFingerCurrent[1]);
}

void ARiverfrontCharacter::Landed(const FHitResult& Hit)
{
    Super::Landed(Hit);
    LastLandVelocity = GetVelocity();
    bJustLandedMotion = true;
    JustLandedTimer = 0.25f;
}

DEFINE_FUNCTION(ARiverfrontCharacter::execFillMotionProperties)
{
    Stack.MostRecentPropertyAddress = nullptr;
    Stack.MostRecentPropertyContainer = nullptr;
    Stack.StepCompiledIn<FStructProperty>(nullptr);
    void* StructAddr = Stack.MostRecentPropertyAddress;
    FStructProperty* StructProp = CastField<FStructProperty>(Stack.MostRecentProperty);
    P_FINISH;
    P_NATIVE_BEGIN;
    if (StructProp && StructAddr && StructProp->Struct)
    {
        P_THIS->WriteSandboxMotionProperties(StructProp->Struct, StructAddr);
    }
    P_NATIVE_END;
}

namespace
{
uint8 FindEnumIndexByTokens(const UEnum* Enum, std::initializer_list<const TCHAR*> Tokens, uint8 DefaultValue)
{
    if (!Enum)
    {
        return DefaultValue;
    }
    const int32 Num = Enum->NumEnums();
    for (int32 Index = 0; Index < Num; ++Index)
    {
        const FString Display = Enum->GetDisplayNameTextByIndex(Index).ToString();
        const FString NameStr = Enum->GetNameStringByIndex(Index);
        for (const TCHAR* Token : Tokens)
        {
            if (Display.Equals(Token, ESearchCase::IgnoreCase) || NameStr.Equals(Token, ESearchCase::IgnoreCase))
            {
                return static_cast<uint8>(Enum->GetValueByIndex(Index));
            }
        }
    }
    for (int32 Index = 0; Index < Num; ++Index)
    {
        const FString Display = Enum->GetDisplayNameTextByIndex(Index).ToString();
        for (const TCHAR* Token : Tokens)
        {
            if (Display.Contains(Token, ESearchCase::IgnoreCase))
            {
                return static_cast<uint8>(Enum->GetValueByIndex(Index));
            }
        }
    }
    return DefaultValue;
}
}

void ARiverfrontCharacter::WriteSandboxMotionProperties(const UScriptStruct* Struct, void* OutAddr) const
{
    if (!Struct || !OutAddr)
    {
        return;
    }

    const UCharacterMovementComponent* Move = GetCharacterMovement();
    const FVector Vel = GetVelocity();
    const float Speed = Vel.Size2D();
    const FVector Accel = Move ? Move->GetCurrentAcceleration() : FVector::ZeroVector;
    const FVector GroundLoc = (Move && Move->CurrentFloor.bBlockingHit)
        ? FVector(Move->CurrentFloor.HitResult.ImpactPoint)
        : (GetActorLocation() - FVector(0.0, 0.0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
    const FVector GroundNorm = (Move && Move->CurrentFloor.bBlockingHit)
        ? FVector(Move->CurrentFloor.HitResult.ImpactNormal)
        : FVector::UpVector;

    const FRotator AimRot = Controller ? Controller->GetControlRotation() : GetActorRotation();
    const FRotator IntentRot = Vel.SizeSquared2D() > 100.0
        ? Vel.ToOrientationRotator()
        : GetActorRotation();

    const bool bInAir = Move && Move->IsFalling();
    const bool bCrouch = bIsCrouched || (Move && Move->IsCrouching());

    for (TFieldIterator<FProperty> It(Struct); It; ++It)
    {
        FProperty* Prop = *It;
        const FString Name = Prop->GetName();
        void* FieldPtr = Prop->ContainerPtrToValuePtr<void>(OutAddr);

        if (Name.StartsWith(TEXT("Velocity_")))
        {
            if (auto* VecProp = CastField<FStructProperty>(Prop))
            {
                *static_cast<FVector*>(FieldPtr) = Vel;
            }
        }
        else if (Name.StartsWith(TEXT("InputAcceleration_")))
        {
            if (CastField<FStructProperty>(Prop))
            {
                *static_cast<FVector*>(FieldPtr) = Accel;
            }
        }
        else if (Name.StartsWith(TEXT("CurrentMaxAcceleration_")))
        {
            if (auto* DblProp = CastField<FDoubleProperty>(Prop))
            {
                DblProp->SetPropertyValue(FieldPtr, Move ? Move->GetMaxAcceleration() : 650.0);
            }
            else if (auto* FltProp = CastField<FFloatProperty>(Prop))
            {
                FltProp->SetPropertyValue(FieldPtr, Move ? Move->GetMaxAcceleration() : 650.f);
            }
        }
        else if (Name.StartsWith(TEXT("CurrentMaxDeceleration_")))
        {
            const float Decel = Move ? Move->GetMaxBrakingDeceleration() : 1200.f;
            if (auto* DblProp = CastField<FDoubleProperty>(Prop))
            {
                DblProp->SetPropertyValue(FieldPtr, Decel);
            }
            else if (auto* FltProp = CastField<FFloatProperty>(Prop))
            {
                FltProp->SetPropertyValue(FieldPtr, Decel);
            }
        }
        else if (Name.StartsWith(TEXT("ActorTransform_")))
        {
            *static_cast<FTransform*>(FieldPtr) = GetActorTransform();
        }
        else if (Name.StartsWith(TEXT("AimingRotation_")))
        {
            *static_cast<FRotator*>(FieldPtr) = AimRot;
        }
        else if (Name.StartsWith(TEXT("OrientationIntent_")))
        {
            if (auto* StructField = CastField<FStructProperty>(Prop); StructField && StructField->Struct)
            {
                if (StructField->Struct->GetFName() == NAME_Quat)
                {
                    *static_cast<FQuat*>(FieldPtr) = IntentRot.Quaternion();
                }
                else
                {
                    *static_cast<FRotator*>(FieldPtr) = IntentRot;
                }
            }
        }
        else if (Name.StartsWith(TEXT("RotationMode_")))
        {
            if (auto* ByteProp = CastField<FByteProperty>(Prop))
            {
                ByteProp->SetPropertyValue(FieldPtr, FindEnumIndexByTokens(ByteProp->Enum, {TEXT("OrientToMovement"), TEXT("Orient")}, 0));
            }
        }
        else if (Name.StartsWith(TEXT("Stance_")))
        {
            if (auto* ByteProp = CastField<FByteProperty>(Prop))
            {
                const uint8 Val = bCrouch
                    ? FindEnumIndexByTokens(ByteProp->Enum, {TEXT("Crouch")}, 1)
                    : FindEnumIndexByTokens(ByteProp->Enum, {TEXT("Stand")}, 0);
                ByteProp->SetPropertyValue(FieldPtr, Val);
            }
        }
        else if (Name.StartsWith(TEXT("Gait_")))
        {
            if (auto* ByteProp = CastField<FByteProperty>(Prop))
            {
                uint8 Val = 0;
                if (Speed > 265.f)
                {
                    Val = FindEnumIndexByTokens(ByteProp->Enum, {TEXT("Sprint")}, 2);
                }
                else if (Speed > 155.f)
                {
                    Val = FindEnumIndexByTokens(ByteProp->Enum, {TEXT("Run")}, 1);
                }
                else
                {
                    Val = FindEnumIndexByTokens(ByteProp->Enum, {TEXT("Walk")}, 0);
                }
                ByteProp->SetPropertyValue(FieldPtr, Val);
            }
        }
        else if (Name.StartsWith(TEXT("MovementMode_")))
        {
            if (auto* ByteProp = CastField<FByteProperty>(Prop))
            {
                const uint8 Val = bInAir
                    ? FindEnumIndexByTokens(ByteProp->Enum, {TEXT("InAir")}, 1)
                    : FindEnumIndexByTokens(ByteProp->Enum, {TEXT("OnGround")}, 0);
                ByteProp->SetPropertyValue(FieldPtr, Val);
            }
        }
        else if (Name.StartsWith(TEXT("MovementDirection_")))
        {
            if (auto* ByteProp = CastField<FByteProperty>(Prop))
            {
                ByteProp->SetPropertyValue(FieldPtr, FindEnumIndexByTokens(ByteProp->Enum, {TEXT("F"), TEXT("Forward")}, 0));
            }
        }
        else if (Name.StartsWith(TEXT("JustLanded_")))
        {
            if (auto* BoolProp = CastField<FBoolProperty>(Prop))
            {
                BoolProp->SetPropertyValue(FieldPtr, bJustLandedMotion);
            }
        }
        else if (Name.StartsWith(TEXT("LandVelocity_")))
        {
            if (CastField<FStructProperty>(Prop))
            {
                *static_cast<FVector*>(FieldPtr) = LastLandVelocity;
            }
        }
        else if (Name.StartsWith(TEXT("GroundLocation_")))
        {
            if (CastField<FStructProperty>(Prop))
            {
                *static_cast<FVector*>(FieldPtr) = GroundLoc;
            }
        }
        else if (Name.StartsWith(TEXT("GroundNormal_")))
        {
            if (CastField<FStructProperty>(Prop))
            {
                *static_cast<FVector*>(FieldPtr) = GroundNorm;
            }
        }
        else if (Name.StartsWith(TEXT("SteeringTime_")))
        {
            if (auto* DblProp = CastField<FDoubleProperty>(Prop))
            {
                DblProp->SetPropertyValue(FieldPtr, 0.0);
            }
        }
        else if (Name.StartsWith(TEXT("BasedMovementDelta_")))
        {
            *static_cast<FTransform*>(FieldPtr) = FTransform::Identity;
        }
        else if (Name.StartsWith(TEXT("InputState_")))
        {
            if (auto* SubStructProp = CastField<FStructProperty>(Prop); SubStructProp && SubStructProp->Struct)
            {
                for (TFieldIterator<FProperty> SIt(SubStructProp->Struct); SIt; ++SIt)
                {
                    if (auto* SubBool = CastField<FBoolProperty>(*SIt))
                    {
                        const FString SName = SubBool->GetName();
                        void* SubPtr = SubBool->ContainerPtrToValuePtr<void>(FieldPtr);
                        if (SName.StartsWith(TEXT("WantsToCrouch_"))) SubBool->SetPropertyValue(SubPtr, bCrouch);
                        else if (SName.StartsWith(TEXT("WantsToSprint_"))) SubBool->SetPropertyValue(SubPtr, Speed > 265.f);
                        else if (SName.StartsWith(TEXT("WantsToWalk_"))) SubBool->SetPropertyValue(SubPtr, Speed <= 155.f);
                        else SubBool->SetPropertyValue(SubPtr, false);
                    }
                }
            }
        }
    }
}

void ARiverfrontCharacter::SetupMetaHumanAvatar(ERiverfrontGender Gender)
{
    const double AvatarLoadStart = FPlatformTime::Seconds();
    const FString CharacterFolder = (Gender == ERiverfrontGender::Female)
        ? TEXT("/Game/Sabarmati/MetaHumans/Mira")
        : TEXT("/Game/Sabarmati/MetaHumans/Arjun");
    const FString Prefix = (Gender == ERiverfrontGender::Female) ? TEXT("Mira") : TEXT("Arjun");

    USkeletalMesh* DriverMesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin.SKM_UEFN_Mannequin"));
    UClass* MotionAnimClass = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Characters/Motion/SandboxCharacter_CMC_ABP.SandboxCharacter_CMC_ABP_C"));
    UClass* RetargetAnimClass = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Blueprints/RetargetedCharacters/ABP_GenericRetarget.ABP_GenericRetarget_C"));
    UObject* RetargetAsset = LoadObject<UObject>(nullptr, TEXT("/Game/MetaHumans/Common/Common/Rigs/RTG_UEFN_to_Metahuman_nrw.RTG_UEFN_to_Metahuman_nrw"));
    UClass* FaceAnimClass = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/MetaHumans/Common/Face/Face_AnimBP.Face_AnimBP_C"));

    USkeletalMesh* BodyMesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("%s/SKM_%s_Body.SKM_%s_Body"), *CharacterFolder, *Prefix, *Prefix));
    USkeletalMesh* FaceMesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("%s/SKM_%s_Face.SKM_%s_Face"), *CharacterFolder, *Prefix, *Prefix));

    if (!DriverMesh || !MotionAnimClass || !RetargetAnimClass || !RetargetAsset || !BodyMesh || !FaceMesh)
    {
        UE_LOG(LogTemp, Warning, TEXT("SetupMetaHumanAvatar(%s): missing required MetaHuman or Motion Matching asset."), *Prefix);
        return;
    }

    bMetaHumanActive = true;
    ActiveMetaHumanGender = Gender;

    if (PreviewRig)
    {
        PreviewRig->SetVisibility(false, true);
        PreviewRig->SetHiddenInGame(true, true);
    }

    const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 92.f;
    USkeletalMeshComponent* Driver = GetMesh();
    Driver->SetSkeletalMesh(DriverMesh);
    Driver->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -HalfHeight), FRotator(0.f, -90.f, 0.f));
    Driver->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Driver->bEnableUpdateRateOptimizations = false;
    Driver->SetAnimationMode(EAnimationMode::AnimationBlueprint);
    Driver->SetAnimInstanceClass(MotionAnimClass);
    Driver->SetVisibility(false, false);
    Driver->SetHiddenInGame(true, false);

    if (!MetaHumanBody)
    {
        MetaHumanBody = NewObject<USkeletalMeshComponent>(this, TEXT("MetaHumanBody"));
        MetaHumanBody->SetupAttachment(Driver);
        MetaHumanBody->RegisterComponent();
    }
    MetaHumanBody->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
    MetaHumanBody->ComponentTags.Reset();
    MetaHumanBody->ComponentTags.Add(TEXT("Metahuman_nrw"));
    MetaHumanBody->SetSkeletalMesh(BodyMesh);
    MetaHumanBody->SetCollisionProfileName(TEXT("CharacterMesh"));
    MetaHumanBody->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    MetaHumanBody->SetCastShadow(true);
    MetaHumanBody->SetHiddenInGame(false);
    MetaHumanBody->SetVisibility(true, false);
    MetaHumanBody->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    MetaHumanBody->bEnableUpdateRateOptimizations = false;
    MetaHumanBody->SetDisablePostProcessBlueprint(false);
    MetaHumanBody->SetAnimationMode(EAnimationMode::AnimationBlueprint);
    MetaHumanBody->SetAnimInstanceClass(RetargetAnimClass);
    if (UAnimInstance* RetargetInst = MetaHumanBody->GetAnimInstance())
    {
        if (FObjectProperty* Prop = FindFProperty<FObjectProperty>(RetargetInst->GetClass(), TEXT("RetargetAsset")))
        {
            Prop->SetObjectPropertyValue_InContainer(RetargetInst, RetargetAsset);
        }
        if (FObjectProperty* SourceProp = FindFProperty<FObjectProperty>(RetargetInst->GetClass(), TEXT("SourceMeshComponent")))
        {
            SourceProp->SetObjectPropertyValue_InContainer(RetargetInst, Driver);
        }
    }

    if (!MetaHumanFace)
    {
        MetaHumanFace = NewObject<USkeletalMeshComponent>(this, TEXT("MetaHumanFace"));
        MetaHumanFace->SetupAttachment(MetaHumanBody);
        MetaHumanFace->RegisterComponent();
    }
    MetaHumanFace->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
    MetaHumanFace->SetSkeletalMesh(FaceMesh);
    MetaHumanFace->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    MetaHumanFace->SetCastShadow(true);
    MetaHumanFace->SetHiddenInGame(false);
    MetaHumanFace->SetVisibility(true, false);
    MetaHumanFace->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    MetaHumanFace->bEnableUpdateRateOptimizations = false;
    if (FaceAnimClass)
    {
        MetaHumanFace->SetAnimationMode(EAnimationMode::AnimationBlueprint);
        MetaHumanFace->SetAnimInstanceClass(FaceAnimClass);
    }

    UE_LOG(LogTemp, Display, TEXT("Sabarmati startup: MetaHuman %s body+face %.1f ms"),
        *Prefix, (FPlatformTime::Seconds() - AvatarLoadStart) * 1000.0);
    for (UGroomComponent* OldGroom : MetaHumanGrooms)
    {
        if (OldGroom)
        {
            OldGroom->DestroyComponent();
        }
    }
    MetaHumanGrooms.Reset();
    MetaHumanHair = nullptr;
    MetaHumanHairPrimary = nullptr;
    MetaHumanHairAlternate = nullptr;
    bMetaHumanShortHair = false;

    const TCHAR* GroomSlots[] = {TEXT("Hair"), TEXT("Eyebrows"), TEXT("Eyelashes"), TEXT("Beard"), TEXT("Mustache")};
    for (const TCHAR* Slot : GroomSlots)
    {
        const FString BindingPath = FString::Printf(TEXT("%s/Grooms/GB_%s_%s.GB_%s_%s"), *CharacterFolder, *Prefix, Slot, *Prefix, Slot);
        if (!FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(BindingPath)))
        {
            continue;
        }
        if (UGroomBindingAsset* Binding = LoadObject<UGroomBindingAsset>(nullptr, *BindingPath))
        {
            if (UGroomAsset* Groom = Binding->GetGroom())
            {
                UGroomComponent* GroomComp = NewObject<UGroomComponent>(this, *FString::Printf(TEXT("MetaHuman_%s"), Slot));
                GroomComp->SetupAttachment(MetaHumanFace);
                GroomComp->RegisterComponent();
                GroomComp->SetGroomAsset(Groom, Binding, true);
                GroomComp->SetEnableSimulation(false);
                // Hair keeps its strand geometry indoors and on the riverfront walk; brows,
                // lashes and facial hair fall back to their card LODs, which read the same
                // at head distance and cost far fewer strands.
                const bool bStrandHair = FString(Slot) == TEXT("Hair");
                if (bStrandHair)
                {
                    GroomComp->SetForcedLOD(0);
                    GroomComp->SetCastShadow(true);
                }
                else
                {
                    GroomComp->SetForcedLOD(2);
                    GroomComp->SetCastShadow(false);
                }
                if (FString(Slot) == TEXT("Hair"))
                {
                    MetaHumanHair = GroomComp;
                    MetaHumanHairPrimary = Binding;
                }
                MetaHumanGrooms.Add(GroomComp);
            }
        }
    }

    const FString AlternateHairPath = FString::Printf(TEXT("%s/Grooms/GB_%s_HairAlt.GB_%s_HairAlt"),
        *CharacterFolder, *Prefix, *Prefix);
    if (MetaHumanHair && FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(AlternateHairPath)))
    {
        MetaHumanHairAlternate = LoadObject<UGroomBindingAsset>(nullptr, *AlternateHairPath);
    }
    UE_LOG(LogTemp, Display, TEXT("Sabarmati startup: MetaHuman %s grooms %.1f ms"),
        *Prefix, (FPlatformTime::Seconds() - AvatarLoadStart) * 1000.0);
    auto AttachSkeletalGarment = [&](TObjectPtr<USkeletalMeshComponent>& SlotComp, const TCHAR* CompName,
        const TCHAR* MeshPath, const TCHAR* MatPath, const TCHAR* AnimClassPath, bool bUseLeaderPose)
    {
        if (USkeletalMesh* GarmentMesh = LoadObject<USkeletalMesh>(nullptr, MeshPath))
        {
            if (!SlotComp)
            {
                SlotComp = NewObject<USkeletalMeshComponent>(this, CompName);
                SlotComp->SetupAttachment(MetaHumanBody);
                SlotComp->RegisterComponent();
            }
            SlotComp->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
            SlotComp->SetSkeletalMesh(GarmentMesh);
            SlotComp->SetLeaderPoseComponent(bUseLeaderPose ? MetaHumanBody.Get() : nullptr);
            if (!bUseLeaderPose && AnimClassPath)
            {
                if (UClass* GarmentAnimClass = LoadClass<UObject>(nullptr, AnimClassPath))
                {
                    SlotComp->SetAnimationMode(EAnimationMode::AnimationBlueprint);
                    SlotComp->SetAnimInstanceClass(GarmentAnimClass);
                }
            }
            else if (bUseLeaderPose)
            {
                SlotComp->SetAnimationMode(EAnimationMode::AnimationSingleNode);
            }
            if (MatPath)
            {
                if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, MatPath))
                {
                    SlotComp->SetMaterial(0, Mat);
                }
            }
            SlotComp->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
            SlotComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            SlotComp->SetCastShadow(true);
            SlotComp->SetVisibility(true, false);
        }
    };

    AttachSkeletalGarment(
        MetaHumanClothTop,
        TEXT("MetaHumanOutfitTop"),
        TEXT("/Game/MetaHumans/Common/Male/Medium/NormalWeight/Tops/Hoodie/Meshes/m_med_nrw_top_hoodie_nrm_High.m_med_nrw_top_hoodie_nrm_High"),
        nullptr,
        TEXT("/Game/MetaHumans/Common/Male/Medium/NormalWeight/Tops/Hoodie/Meshes/m_med_nrw_top_hoodie_Skeleton_AnimBP.m_med_nrw_top_hoodie_Skeleton_AnimBP_C"),
        false);
    AttachSkeletalGarment(
        MetaHumanClothBottom,
        TEXT("MetaHumanOutfitBottom"),
        TEXT("/Game/MetaHumans/Common/Male/Medium/NormalWeight/Bottoms/Cargopants/m_med_nrw_btm_cargopants_High.m_med_nrw_btm_cargopants_High"),
        nullptr,
        nullptr,
        true);
    AttachSkeletalGarment(
        MetaHumanShoes,
        TEXT("MetaHumanShoes"),
        TEXT("/Game/MetaHumans/Common/Male/Medium/NormalWeight/Shoes/RunningShoes/m_med_nrw_shs_runningshoes_High.m_med_nrw_shs_runningshoes_High"),
        nullptr,
        TEXT("/Game/MetaHumans/Common/Female/Medium/NormalWeight/Shoes/CasualSneakers/mh_casualsneakers_Skeleton_ABP.mh_casualsneakers_Skeleton_ABP_C"),
        false);

    UE_LOG(LogTemp, Display, TEXT("Sabarmati startup: MetaHuman %s garments %.1f ms"),
        *Prefix, (FPlatformTime::Seconds() - AvatarLoadStart) * 1000.0);
    if (UStaticMesh* WatchMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Sabarmati/Riverfront/People/Wardrobe/SM_RiverWristwatch/StaticMeshes/SM_RiverWristwatch.SM_RiverWristwatch")))
    {
        Wristwatch->SetStaticMesh(WatchMesh);
    }

    ApplyMetaHumanHaircut(bCroppedHair);
    UpdateMetaHumanWardrobeMaterials();
    AttachWristwatchToActiveBody();
    UE_LOG(LogTemp, Display, TEXT("Sabarmati startup: MetaHuman %s %.1f ms"),
        *Prefix, (FPlatformTime::Seconds() - AvatarLoadStart) * 1000.0);
}

void ARiverfrontCharacter::ApplyMetaHumanHaircut(bool bCropped)
{
    if (!bMetaHumanActive || !MetaHumanHair)
    {
        return;
    }
    UGroomBindingAsset* Binding = bCropped ? MetaHumanHairAlternate.Get() : MetaHumanHairPrimary.Get();
    if (!Binding || !Binding->GetGroom())
    {
        return;
    }
    MetaHumanHair->SetGroomAsset(Binding->GetGroom(), Binding, true);
    bMetaHumanShortHair = bCropped;
    MetaHumanHair->SetEnableSimulation(false);
    MetaHumanHair->SetForcedLOD(0);
    MetaHumanHair->SetCastShadow(true);
}

void ARiverfrontCharacter::UpdateMetaHumanWardrobeMaterials()
{
    if (!bMetaHumanActive)
    {
        return;
    }

    const bool bBaseLayer = WardrobeOutfit == TEXT("fitting-base");
    if (MetaHumanClothTop)
    {
        MetaHumanClothTop->SetVisibility(!bBaseLayer, false);
    }
    if (MetaHumanShoes)
    {
        const bool bBarefoot = WardrobeShoes.IsNone() || WardrobeShoes == TEXT("barefoot");
        MetaHumanShoes->SetVisibility(!bBarefoot, false);
    }
}

void ARiverfrontCharacter::AttachWristwatchToActiveBody()
{
    if (!Wristwatch)
    {
        return;
    }
    if (bMetaHumanActive && MetaHumanBody)
    {
        const bool bHasWatch = !WardrobeAccessory.IsNone() && WardrobeAccessory != TEXT("none");
        Wristwatch->AttachToComponent(MetaHumanBody, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("hand_l"));
        Wristwatch->SetRelativeLocation(FVector(-3.5f, 0.f, 0.f));
        Wristwatch->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
        Wristwatch->SetVisibility(bHasWatch, true);
        return;
    }
    UpdateWatchAttachment();
}
