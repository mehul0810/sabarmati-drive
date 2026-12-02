#include "RiverfrontPartner.h"
#include "RiverfrontBungalowWorld.h"
#include "RiverfrontLifeProfile.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"

namespace
{
constexpr double FollowingGap = 135.;
constexpr double SideBySideOffset = 74.;
constexpr double HandHoldOffset = 55.;
constexpr double TrailSpacing = 45.;
constexpr double CompletedWalkDistance = 700.;
constexpr double PersonalSpaceRadius = 56.;
}

ARiverfrontPartner::ARiverfrontPartner()
{
    AutoPossessAI = EAutoPossessAI::Disabled;
    GetCharacterMovement()->bRunPhysicsWithNoController = true;
    GetCapsuleComponent()->SetCanEverAffectNavigation(false);
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    // Keep doorways passable; UpdatePersonalSpace handles soft body-to-body avoidance.
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
    if (auto* Arm = FindComponentByClass<USpringArmComponent>())
        Arm->PrimaryComponentTick.bStartWithTickEnabled = false;
    if (auto* Camera = FindComponentByClass<UCameraComponent>())
        Camera->SetAutoActivate(false);
}

void ARiverfrontPartner::PreviewTop(FName Top)
{
    ApplyWardrobeLook(Top, NAME_None, GetAvatarGender() == ERiverfrontGender::Male ? TEXT("umber") : TEXT("warm"));
}

const TCHAR* ARiverfrontPartner::PartnerName() const
{
    return GetAvatarGender() == ERiverfrontGender::Female ? TEXT("Mira") : TEXT("Arjun");
}

void ARiverfrontPartner::LookAtPlayer(ARiverfrontCharacter& Player)
{
    LookTarget = &Player;
    LookTime = 4.5f;
    SetSocialLookTarget(&Player, 4.5f);
}

void ARiverfrontPartner::StartWalk(ARiverfrontCharacter& Player, bool bInHoldHands)
{
    StopBodyGesture();
    bHoldingHands = bInHoldHands;
    if (WalkLeader.Get() == &Player) return;
    WalkLeader = &Player;
    WalkTrail.Reset();
    WalkTrail.Add(Player.GetActorLocation());
    LastWalkPosition = GetActorLocation();
    WalkDistance = 0.;
    BlockedTime = 0.f;
    bWalkCounted = false;
    const double SideDot = FVector::DotProduct(GetActorLocation() - Player.GetActorLocation(), Player.GetActorRightVector());
    WalkSideSign = SideDot < -5. ? -1.f : 1.f;
}

void ARiverfrontPartner::SetHoldingHands(bool bInHoldHands)
{
    bHoldingHands = bInHoldHands;
    if (!bInHoldHands)
    {
        ClearSocialHandGoals();
        if (auto* Leader = WalkLeader.Get()) Leader->ClearSocialHandGoals();
    }
}

void ARiverfrontPartner::StopWalk()
{
    UnCrouch();
    bHoldingHands = false;
    ClearSocialHandGoals();
    if (auto* Leader = WalkLeader.Get()) Leader->ClearSocialHandGoals();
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

void ARiverfrontPartner::SetBungalowHomeMode(bool bInBungalow)
{
    bBungalowHome = bInBungalow;
    BungalowPauseLeft = 2.f;
}

void ARiverfrontPartner::StartBodyGesture(ARiverfrontCharacter& Player, EPartnerBodyGesture Gesture)
{
    if (Gesture == EPartnerBodyGesture::None) { StopBodyGesture(); return; }
    StopWalk();
    GesturePartner = &Player;
    BodyGesture = Gesture;
    GestureElapsed = 0.f;
    GestureDuration = Gesture == EPartnerBodyGesture::Hug ? 3.8f
        : Gesture == EPartnerBodyGesture::CheekKiss ? 2.9f : 3.2f;
    SetSocialLookTarget(&Player, GestureDuration + 1.f);
    Player.SetSocialLookTarget(this, GestureDuration + 1.f);
}

void ARiverfrontPartner::StopBodyGesture()
{
    if (BodyGesture == EPartnerBodyGesture::None) return;
    BodyGesture = EPartnerBodyGesture::None;
    ClearSocialHandGoals();
    SetBodyGesturePose(0.f, 0.f, 0.14f, false);
    if (auto* Player = GesturePartner.Get())
    {
        Player->ClearSocialHandGoals();
        Player->SetBodyGesturePose(0.f, 0.f, 0.08f, false);
    }
    GesturePartner.Reset();
}

void ARiverfrontPartner::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (IsSeatedInPlace() || IsLyingOnBed() || IsPorchDancing())
    {
        StopBodyGesture();
        return;
    }

    if (BodyGesture != EPartnerBodyGesture::None)
    {
        UpdateBodyGesture(DeltaSeconds);
        return;
    }

    if (IsFollowing())
    {
        FollowWalk(DeltaSeconds);
    }
    else if (bBungalowHome)
    {
        UpdateBungalowRoutine(DeltaSeconds);
    }

    UpdatePersonalSpace(DeltaSeconds);

    // Ambient proximity warmth: look at nearby player and smile gently.
    if (const auto* PC = GetWorld()->GetFirstPlayerController())
    {
        if (auto* PlayerPawn = Cast<ARiverfrontCharacter>(PC->GetPawn()))
        {
            const double DistSq = FVector::DistSquared(PlayerPawn->GetActorLocation(), GetActorLocation());
            const bool bVeryClose = DistSq < FMath::Square(320.)
                && FMath::Abs(PlayerPawn->GetActorLocation().Z - GetActorLocation().Z) < 110.;
            if (bVeryClose)
            {
                SetSocialLookTarget(PlayerPawn, 0.4f);
                SetBodyGesturePose(0.f, 0.f, bHoldingHands ? 0.34f : 0.24f, false);
                if (!PlayerPawn->IsHidden()) PlayerPawn->SetSocialLookTarget(this, 0.4f);
            }
            else if (!bHoldingHands)
            {
                SetBodyGesturePose(0.f, 0.f, 0.10f, false);
            }
        }
    }

    LookTime = FMath::Max(0.f, LookTime - DeltaSeconds);
    const auto* Player = LookTarget.Get();
    if (LookTime <= 0.f || !Player || GetVelocity().SizeSquared2D() > 100.) return;
    const FVector ToPlayer = Player->GetActorLocation() - GetActorLocation();
    if (ToPlayer.SizeSquared() > FMath::Square(265.)) return;
    const FRotator Aim(0., ToPlayer.Rotation().Yaw, 0.);
    SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Aim, DeltaSeconds, 195.f));
}

void ARiverfrontPartner::UpdatePersonalSpace(float DeltaSeconds)
{
    if (bHoldingHands) return;
    const auto* PC = GetWorld()->GetFirstPlayerController();
    auto* Player = PC ? Cast<ARiverfrontCharacter>(PC->GetPawn()) : nullptr;
    if (!Player || Player->IsHidden() || Player->IsSeatedInPlace() || Player->IsLyingOnBed()) return;
    const FVector Here = GetActorLocation();
    const FVector There = Player->GetActorLocation();
    if (FMath::Abs(Here.Z - There.Z) > 90.) return;
    const FVector Away2D(Here.X - There.X, Here.Y - There.Y, 0.);
    const double Dist = Away2D.Size2D();
    if (Dist >= PersonalSpaceRadius) return;

    const FVector PushDir = Dist > 1. ? Away2D / Dist : GetActorRightVector();
    // Side-step cleanly rather than clipping straight through the player's torso.
    if (Dist < 42.)
    {
        const double PushStep = FMath::Min(44. - Dist, 140. * DeltaSeconds);
        FHitResult Sweep;
        SetActorLocation(Here + PushDir * PushStep, true, &Sweep);
    }
    const FVector Tangent(-PushDir.Y * WalkSideSign, PushDir.X * WalkSideSign, 0.);
    AddMovementInput((PushDir * 0.7f + Tangent * 0.6f).GetSafeNormal2D(), 0.45f);
}

void ARiverfrontPartner::UpdateBungalowRoutine(float DeltaSeconds)
{
    const TArray<FVector> Spots = FRiverfrontBungalowWorld::PartnerWanderPoints();
    if (Spots.IsEmpty()) return;
    if (!Spots.IsValidIndex(BungalowSpotIndex)) BungalowSpotIndex = 0;

    // Pause politely if the player is right beside us.
    if (const auto* PC = GetWorld()->GetFirstPlayerController())
    {
        if (const APawn* PlayerPawn = PC->GetPawn(); PlayerPawn
            && FVector::DistSquared2D(PlayerPawn->GetActorLocation(), GetActorLocation()) < FMath::Square(210.))
        {
            GetCharacterMovement()->StopMovementImmediately();
            const FRotator Aim(0., (PlayerPawn->GetActorLocation() - GetActorLocation()).Rotation().Yaw, 0.);
            SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Aim, DeltaSeconds, 175.f));
            return;
        }
    }

    if (BungalowPauseLeft > 0.f)
    {
        BungalowPauseLeft -= DeltaSeconds;
        if (BungalowPauseLeft <= 0.f)
            BungalowSpotIndex = (BungalowSpotIndex + 1) % Spots.Num();
        return;
    }

    const FVector Target = Spots[BungalowSpotIndex];
    const FVector Gap = Target - GetActorLocation();
    if (Gap.SizeSquared2D() <= FMath::Square(32.))
    {
        GetCharacterMovement()->StopMovementImmediately();
        BungalowPauseLeft = FMath::FRandRange(7.f, 12.f);
        return;
    }
    GetCharacterMovement()->MaxWalkSpeed = 112.f;
    AddMovementInput(Gap.GetSafeNormal2D(), 0.75f);
}

void ARiverfrontPartner::UpdateBodyGesture(float DeltaSeconds)
{
    auto* Player = GesturePartner.Get();
    if (!Player || Player->IsHidden() || !Player->CanUseWorldInteraction()
        || FVector::DistSquared(Player->GetActorLocation(), GetActorLocation()) > FMath::Square(240.))
    {
        StopBodyGesture();
        return;
    }

    GestureElapsed += DeltaSeconds;
    const FVector Here = GetActorLocation();
    const FVector PlayerPos = Player->GetActorLocation();
    const FVector ToPartner = (Here - PlayerPos).GetSafeNormal2D();
    const FVector Dir = ToPartner.IsNearlyZero() ? Player->GetActorForwardVector() : ToPartner;
    const FVector Right = FVector::CrossProduct(FVector::UpVector, Dir).GetSafeNormal();

    const double ContactDist = BodyGesture == EPartnerBodyGesture::Hug ? 50.
        : BodyGesture == EPartnerBodyGesture::CheekKiss ? 46. : 102.;
    const double Dist2D = FVector::Dist2D(Here, PlayerPos);

    // Move smoothly into personal contact range during the opening 0.65s.
    if (GestureElapsed < 0.75f && FMath::Abs(Dist2D - ContactDist) > 4.)
    {
        const FVector Ideal = FVector(PlayerPos.X, PlayerPos.Y, Here.Z) + Dir * ContactDist;
        const FVector Step = Ideal - Here;
        if (Step.SizeSquared2D() > 9.)
        {
            const double MoveAmt = FMath::Min(Step.Size2D(), 155. * DeltaSeconds);
            SetActorLocation(Here + Step.GetSafeNormal2D() * MoveAmt, true);
        }
    }

    const FRotator PlayerAim(0., Dir.Rotation().Yaw, 0.);
    const FRotator PartnerAim(0., (-Dir).Rotation().Yaw, 0.);
    Player->SetActorRotation(FMath::RInterpConstantTo(Player->GetActorRotation(), PlayerAim, DeltaSeconds, 260.f));
    SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), PartnerAim, DeltaSeconds, 260.f));

    const float In = FMath::SmoothStep(0.15f, 0.85f, GestureElapsed);
    const float Out = 1.f - FMath::SmoothStep(GestureDuration - 0.65f, GestureDuration, GestureElapsed);
    const float Weight = In * Out;

    if (BodyGesture == EPartnerBodyGesture::Hug)
    {
        const FVector PlayerChest = Player->GetMesh()->GetSocketLocation(TEXT("Chest"));
        const FVector PartnerChest = GetMesh()->GetSocketLocation(TEXT("Chest"));
        const FVector PlayerSpine = Player->GetMesh()->GetSocketLocation(TEXT("Spine"));
        const FVector PartnerSpine = GetMesh()->GetSocketLocation(TEXT("Spine"));

        // Bilateral embrace: right arm around lower back/waist, left arm over shoulder.
        const FVector PlayerHandR = PartnerSpine + Dir * 13. - Right * 11.;
        const FVector PlayerHandL = PartnerChest + Dir * 12. + Right * 13. + FVector(0., 0., 6.);
        Player->SetSocialHandGoal(true, PlayerHandR, PlayerChest - Right * 32. + Dir * 6., Weight, 0.72f);
        Player->SetSocialHandGoal(false, PlayerHandL, PlayerChest + Right * 34. + Dir * 10., Weight, 0.68f);

        const FVector PartnerHandR = PlayerSpine - Dir * 13. + Right * 11.;
        const FVector PartnerHandL = PlayerChest - Dir * 12. - Right * 13. + FVector(0., 0., 7.);
        SetSocialHandGoal(true, PartnerHandR, PartnerChest + Right * 32. - Dir * 6., Weight, 0.72f);
        SetSocialHandGoal(false, PartnerHandL, PartnerChest - Right * 34. - Dir * 10., Weight, 0.68f);

        const bool bClosed = Weight > 0.55f;
        Player->SetBodyGesturePose(13.f * Weight, 9.f * Weight, 0.58f * Weight + 0.12f, bClosed);
        SetBodyGesturePose(12.f * Weight, -9.f * Weight, 0.64f * Weight + 0.14f, bClosed);
    }
    else if (BodyGesture == EPartnerBodyGesture::CheekKiss)
    {
        const FVector PartnerHead = GetMesh()->GetSocketLocation(TEXT("Head"));
        const FVector PlayerChest = Player->GetMesh()->GetSocketLocation(TEXT("Chest"));
        const FVector PartnerChest = GetMesh()->GetSocketLocation(TEXT("Chest"));

        const FVector CupCheek = PartnerHead - Right * 9. - Dir * 4. - FVector(0., 0., 3.);
        Player->SetSocialHandGoal(true, CupCheek, PlayerChest - Right * 26. + Dir * 16., Weight * 0.95f, 0.60f);
        SetSocialHandGoal(false, PlayerChest - Right * 11. + FVector(0., 0., 4.), PartnerChest - Right * 28. - Dir * 10., Weight * 0.9f, 0.58f);

        const bool bClosed = Weight > 0.45f;
        Player->SetBodyGesturePose(11.f * Weight, -6.f * Weight, 0.46f * Weight + 0.15f, bClosed);
        SetBodyGesturePose(10.f * Weight, 6.f * Weight, 0.56f * Weight + 0.18f, bClosed);
    }
    else
    {
        const FVector PartnerChest = GetMesh()->GetSocketLocation(TEXT("Chest"));
        const FVector GestureHand = PartnerChest - Dir * 24. + Right * 16. - FVector(0., 0., 12.);
        SetSocialHandGoal(true, GestureHand, PartnerChest + Right * 28. - Dir * 8., Weight * 0.75f, 0.42f);
        Player->SetBodyGesturePose(2.f * Weight, 0.f, 0.36f * Weight + 0.10f, false);
        SetBodyGesturePose(3.f * Weight, 3.f * Weight, 0.44f * Weight + 0.12f, false);
    }

    if (GestureElapsed >= GestureDuration) StopBodyGesture();
}

void ARiverfrontPartner::FollowWalk(float DeltaSeconds)
{
    auto* Player = WalkLeader.Get();
    if (!Player || !Player->IsPlayerControlled() || Player->IsHidden() || !Player->CanUseWorldInteraction())
    {
        StopWalk();
        return;
    }
    if (Player->bIsCrouched) Crouch();
    else UnCrouch();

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

    const double SinceLastStep = FVector::DistSquared(WalkTrail.Last(), PlayerPosition);
    if (SinceLastStep > FMath::Square(540.) || WalkTrail.Num() >= 64)
    {
        StopWalk();
        return;
    }
    if (SinceLastStep >= FMath::Square(TrailSpacing) && Player->GetCharacterMovement()->IsMovingOnGround())
        WalkTrail.Add(PlayerPosition);
    while (WalkTrail.Num() > 1 && FVector::DistSquared2D(Here, WalkTrail[0]) < FMath::Square(26.)
        && FMath::Abs(Here.Z - WalkTrail[0].Z) < 55.)
        WalkTrail.RemoveAt(0, EAllowShrinking::No);

    // Check whether walking side-by-side beside the player has clearance (otherwise fall back to trail).
    const FVector PlayerFwd = Player->GetActorForwardVector().GetSafeNormal2D();
    const FVector PlayerRight = FVector::CrossProduct(FVector::UpVector, PlayerFwd).GetSafeNormal();
    const double SideDist = bHoldingHands ? HandHoldOffset : SideBySideOffset;
    const FVector SideSlot = PlayerPosition + PlayerRight * (WalkSideSign * SideDist) - PlayerFwd * (bHoldingHands ? 4. : 16.);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PartnerSideSlot), false, Player);
    Query.AddIgnoredActor(this);
    FHitResult SideBlock;
    const bool bSideClear = !GetWorld()->SweepSingleByChannel(SideBlock, PlayerPosition + FVector(0., 0., 10.),
        SideSlot + FVector(0., 0., 10.), FQuat::Identity, ECC_WorldStatic, FCollisionShape::MakeSphere(24.f), Query);

    const bool bUseSideSlot = bSideClear && Gap < 260. && FMath::Abs(Here.Z - PlayerPosition.Z) < 42.;
    const FVector MoveGoal = bUseSideSlot ? SideSlot : WalkTrail[0];
    const double StopRadius = bUseSideSlot ? (bHoldingHands ? 18. : 24.) : FollowingGap;
    const double DistToGoal = FVector::Dist2D(Here, MoveGoal);

    // Live bilateral hand-in-hand IK when walking beside the player.
    if (bHoldingHands && bUseSideSlot && DistToGoal < 54. && Gap < 96.)
    {
        const FVector PlayerShoulder = Player->GetMesh()->GetSocketLocation(WalkSideSign > 0.f ? TEXT("Shoulderr") : TEXT("Shoulderl"));
        const FVector PartnerShoulder = GetMesh()->GetSocketLocation(WalkSideSign > 0.f ? TEXT("Shoulderl") : TEXT("Shoulderr"));
        const double GaitSwing = FMath::Sin(GetWorld()->GetTimeSeconds() * (Player->GetVelocity().Size2D() > 15. ? 6.2 : 1.5)) * 7.;
        const FVector Clasped = (PlayerShoulder + PartnerShoulder) * 0.5
            + PlayerFwd * (8. + GaitSwing) - FVector::UpVector * 48.;
        const FVector PlayerPole = PlayerShoulder + PlayerRight * (WalkSideSign * 18.) - PlayerFwd * 24. - FVector::UpVector * 28.;
        const FVector PartnerPole = PartnerShoulder - PlayerRight * (WalkSideSign * 18.) - PlayerFwd * 24. - FVector::UpVector * 28.;
        Player->SetSocialHandGoal(WalkSideSign > 0.f, Clasped, PlayerPole, 1.f, 0.74f);
        SetSocialHandGoal(WalkSideSign <= 0.f, Clasped, PartnerPole, 1.f, 0.74f);
    }
    else
    {
        ClearSocialHandGoals();
        Player->ClearSocialHandGoals();
    }

    if ((bUseSideSlot && DistToGoal <= StopRadius) || (!bUseSideSlot && WalkTrail.Num() <= 3 && Gap <= FollowingGap))
    {
        BlockedTime = 0.f;
        if (bUseSideSlot && Player->GetVelocity().SizeSquared2D() < 25.)
        {
            const FRotator MatchYaw(0., Player->GetActorRotation().Yaw, 0.);
            SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), MatchYaw, DeltaSeconds, 175.f));
        }
        return;
    }

    BlockedTime = Moved > 10. * DeltaSeconds ? 0.f : BlockedTime + DeltaSeconds;
    if (BlockedTime > 2.6f)
    {
        StopWalk();
        return;
    }
    const float PlayerSpeed = Player->GetVelocity().Size2D();
    GetCharacterMovement()->MaxWalkSpeed = bUseSideSlot
        ? FMath::Clamp(float(PlayerSpeed + DistToGoal * 1.4), 105.f, 345.f)
        : FMath::Clamp(float(PlayerSpeed + FMath::Max(0., Gap - FollowingGap) * .62), 115.f, 347.f);
    AddMovementInput((MoveGoal - Here).GetSafeNormal2D());
}
