#include "RiverfrontPartner.h"
#include "RiverfrontLifeProfile.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"

namespace
{
constexpr double FollowingGap = 145.;
constexpr double TrailSpacing = 47.;
constexpr double CompletedWalkDistance = 700.;
}

ARiverfrontPartner::ARiverfrontPartner()
{
    AutoPossessAI = EAutoPossessAI::Disabled;
    GetCharacterMovement()->bRunPhysicsWithNoController = true;
    GetCapsuleComponent()->SetCanEverAffectNavigation(false);
    // Leave narrow doorways and stairs passable while the partner is waiting.
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
    if (auto* Arm = FindComponentByClass<USpringArmComponent>())
        Arm->PrimaryComponentTick.bStartWithTickEnabled = false;
    if (auto* Camera = FindComponentByClass<UCameraComponent>())
        Camera->SetAutoActivate(false);
}

void ARiverfrontPartner::MatchPlayer(ERiverfrontGender PlayerGender, FName PurchasedTop, bool bSleepwear)
{
    const ERiverfrontGender Gender = PlayerGender == ERiverfrontGender::Female
        ? ERiverfrontGender::Male : ERiverfrontGender::Female;
    const bool bMale = Gender == ERiverfrontGender::Male;
    FName Top = RiverfrontLife::FittedItem(PurchasedTop, Gender);
    if (bSleepwear) Top = TEXT("tee-ecru");
    else if (Top.IsNone()) Top = bMale ? TEXT("shirt-indigo") : TEXT("tee-jade");
    const FName Bottom = bSleepwear ? TEXT("shorts-chalk") : TEXT("chino-stone");
    if (bDressed && GetAvatarGender() == Gender && GetWardrobeOutfit() == Top && GetWardrobeBottom() == Bottom) return;

    auto* Appearance = NewObject<URiverfrontLocalProfile>(this);
    Appearance->AvatarGender = Gender;
    Appearance->EquippedOutfit = Top;
    Appearance->EquippedBottom = Bottom;
    Appearance->EquippedInnerTop = bMale ? NAME_None : RiverfrontLife::SportsBra;
    Appearance->EquippedInnerBottom = RiverfrontLife::Briefs;
    Appearance->EquippedShoes = bSleepwear ? NAME_None : RiverfrontLife::StreetShoes;
    Appearance->EquippedSocks = bSleepwear ? NAME_None : RiverfrontLife::CottonSocks;
    Appearance->AppearanceTone = bMale ? TEXT("umber") : TEXT("warm");
    Appearance->bCroppedHair = bMale;
    ApplyProfileAppearance(*Appearance);
    bDressed = true;
}

void ARiverfrontPartner::PreviewTop(FName Top)
{
    ApplyWardrobeLook(Top, NAME_None, GetAvatarGender()==ERiverfrontGender::Male ? TEXT("umber") : TEXT("warm"));
}

const TCHAR* ARiverfrontPartner::PartnerName() const
{
    return GetAvatarGender() == ERiverfrontGender::Female ? TEXT("Mira") : TEXT("Arjun");
}

void ARiverfrontPartner::LookAtPlayer(ARiverfrontCharacter& Player)
{
    LookTarget = &Player;
    LookTime = 4.f;
}

void ARiverfrontPartner::StartWalk(ARiverfrontCharacter& Player)
{
    if (WalkLeader.Get() == &Player) return;
    WalkLeader = &Player;
    WalkTrail.Reset();
    WalkTrail.Add(Player.GetActorLocation());
    LastWalkPosition = GetActorLocation();
    WalkDistance = 0.;
    BlockedTime = 0.f;
    bWalkCounted = false;
}

void ARiverfrontPartner::StopWalk()
{
    WalkLeader.Reset();
    WalkTrail.Reset();
    GetCharacterMovement()->StopMovementImmediately();
    ConsumeMovementInputVector();
}

bool ARiverfrontPartner::TakeCompletedWalk()
{
    const bool bCompleted = bCompletedWalk;
    bCompletedWalk = false;
    return bCompleted;
}

void ARiverfrontPartner::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (IsSeatedInPlace() || IsLyingOnBed()) return;
    if (IsFollowing()) FollowWalk(DeltaSeconds);
    LookTime = FMath::Max(0.f, LookTime - DeltaSeconds);
    const auto* Player = LookTarget.Get();
    if (LookTime <= 0.f || !Player || GetVelocity().SizeSquared2D() > 100.) return;
    const FVector ToPlayer = Player->GetActorLocation() - GetActorLocation();
    if (ToPlayer.SizeSquared() > FMath::Square(245.)) return;
    const FRotator Aim(0., ToPlayer.Rotation().Yaw, 0.);
    SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Aim, DeltaSeconds, 190.f));
}

void ARiverfrontPartner::FollowWalk(float DeltaSeconds)
{
    const auto* Player = WalkLeader.Get();
    if (!Player || !Player->IsPlayerControlled() || Player->IsHidden() || !Player->CanUseWorldInteraction())
    {
        StopWalk();
        return;
    }
    const FVector Here = GetActorLocation();
    const FVector PlayerPosition = Player->GetActorLocation();
    const double Gap = FVector::Dist(Here, PlayerPosition);
    const double Moved = FVector::Dist2D(LastWalkPosition, Here);
    LastWalkPosition = Here;
    WalkDistance += Moved;
    if (!bWalkCounted && WalkDistance >= CompletedWalkDistance && Gap < 230.)
    {
        bWalkCounted = true;
        bCompletedWalk = true;
    }

    // Record the player's grounded route so the partner takes the same doors and stairs.
    // Character Movement supplies floor contact and sweeps the partner through the world.
    const double SinceLastStep = FVector::DistSquared(WalkTrail.Last(), PlayerPosition);
    if (SinceLastStep > FMath::Square(500.) || WalkTrail.Num() >= 64)
    {
        StopWalk();
        return;
    }
    if (SinceLastStep >= FMath::Square(TrailSpacing) && Player->GetCharacterMovement()->IsMovingOnGround())
        WalkTrail.Add(PlayerPosition);
    while (WalkTrail.Num() > 1 && FVector::DistSquared2D(Here, WalkTrail[0]) < FMath::Square(25.)
        && FMath::Abs(Here.Z - WalkTrail[0].Z) < 55.)
        WalkTrail.RemoveAt(0, EAllowShrinking::No);

    if (WalkTrail.Num() <= 3 && Gap <= FollowingGap)
    {
        BlockedTime = 0.f;
        return;
    }
    BlockedTime = Moved > 12. * DeltaSeconds ? 0.f : BlockedTime + DeltaSeconds;
    if (BlockedTime > 2.3f)
    {
        StopWalk();
        return;
    }
    GetCharacterMovement()->MaxWalkSpeed = FMath::Clamp(
        float(Player->GetVelocity().Size2D() + FMath::Max(0., Gap - FollowingGap) * .62), 115.f, 347.f);
    AddMovementInput((WalkTrail[0] - Here).GetSafeNormal2D());
}
