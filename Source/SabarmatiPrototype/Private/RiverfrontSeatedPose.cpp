#include "RiverfrontCharacter.h"

#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "TwoBoneIK.h"

void ARiverfrontCharacter::ReachSeated(FName Upper, FName Middle, FName End, const FVector& Point, const FVector& Pole)
{
    const FTransform Frame = GetMesh()->GetComponentTransform();
    auto Root = ChangingMesh->GetBoneTransformByName(Upper, EBoneSpaces::ComponentSpace);
    auto Joint = ChangingMesh->GetBoneTransformByName(Middle, EBoneSpaces::ComponentSpace);
    auto Tip = ChangingMesh->GetBoneTransformByName(End, EBoneSpaces::ComponentSpace);
    const FQuat TipRotation = Tip.GetRotation();
    const FQuat WristLocal = Joint.GetRotation().Inverse() * TipRotation;
    AnimationCore::SolveTwoBoneIK(Root, Joint, Tip, Frame.InverseTransformPosition(Pole),
        Frame.InverseTransformPosition(Point), false, 1., 1.);
    const bool bHand = End == TEXT("Handl") || End == TEXT("Handr");
    Tip.SetRotation(bHand ? Joint.GetRotation() * WristLocal : TipRotation);
    ChangingMesh->SetBoneTransformByName(Upper, Root, EBoneSpaces::ComponentSpace);
    ChangingMesh->SetBoneTransformByName(Middle, Joint, EBoneSpaces::ComponentSpace);
    ChangingMesh->SetBoneTransformByName(End, Tip, EBoneSpaces::ComponentSpace);
}

bool ARiverfrontCharacter::SitInPlace(const FVector& Seat, double Yaw)
{
    if (bSharedSeated || bLyingOnBed || !SupportsClothingChange()) return false;
    auto* Body = GetMesh();
    BeforeSharedSeat = Body->GetRelativeTransform();
    SetFittingPose(true);
    if (!PreparePosedMesh())
    {
        SetFittingPose(false);
        return false;
    }
    ChangingMesh->CopyPoseFromSkeletalComponent(Body);
    const FRotator Facing(0., Yaw, 0.);
    const FQuat Rotation = Facing.Quaternion() * BeforeSharedSeat.GetRotation();
    const FVector Hips = (ChangingMesh->GetBoneLocationByName(TEXT("Hipl"), EBoneSpaces::ComponentSpace)
        + ChangingMesh->GetBoneLocationByName(TEXT("Hipr"), EBoneSpaces::ComponentSpace)) * .5;
    Body->SetWorldLocationAndRotation(Seat + FVector(0,0,9.)
        - Rotation.RotateVector(Hips * Body->GetComponentScale()), Rotation);
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const bool bRight = Side==1;
        const double Sign = bRight ? 1. : -1.;
        const FVector Foot = Seat + Facing.RotateVector(FVector(46., Sign*12., -41.));
        ReachSeated(bRight ? TEXT("Hipr") : TEXT("Hipl"), bRight ? TEXT("Kneer") : TEXT("Kneel"),
            bRight ? TEXT("Footr") : TEXT("Footl"), Foot, Seat + Facing.RotateVector(FVector(85., Sign*12., 9.)));
        const FVector Hand = Seat + Facing.RotateVector(FVector(33., Sign*13., 15.));
        ReachSeated(bRight ? TEXT("Shoulderr") : TEXT("Shoulderl"), bRight ? TEXT("Elbowr") : TEXT("Elbowl"),
            bRight ? TEXT("Handr") : TEXT("Handl"), Hand, Seat + Facing.RotateVector(FVector(12., Sign*42., 28.)));
    }
    SeatOrigin = Seat;
    SeatFacing = Facing;
    SeatedSpine = ChangingMesh->GetBoneTransformByName(TEXT("Spine"), EBoneSpaces::ComponentSpace);
    SeatedHead = ChangingMesh->GetBoneTransformByName(TEXT("Head"), EBoneSpaces::ComponentSpace);
    ChangingMesh->RefreshBoneTransforms();
    ChangingMesh->RefreshFollowerComponents();
    bSharedSeated = true;
    return true;
}

FVector ARiverfrontCharacter::BedBone(FName Bone) const
{
    return ChangingMesh ? ChangingMesh->GetSocketLocation(Bone) : GetMesh()->GetSocketLocation(Bone);
}

void ARiverfrontCharacter::PoseBedActivity(const FVector& Left, const FVector& Right, const FRotator& Lean, float HeadYaw)
{
    if (!bSharedSeated) return;
    const FQuat Frame = GetMesh()->GetComponentQuat();
    const FQuat Axes = Frame.Inverse() * SeatFacing.Quaternion();
    const FQuat Tilt = Axes * Lean.Quaternion() * Axes.Inverse();
    auto Spine = SeatedSpine;
    Spine.SetRotation(Tilt * SeatedSpine.GetRotation());
    ChangingMesh->SetBoneTransformByName(TEXT("Spine"), Spine, EBoneSpaces::ComponentSpace);
    auto Head = SeatedHead;
    Head.SetLocation(Spine.GetLocation() + Tilt.RotateVector(SeatedHead.GetLocation() - Spine.GetLocation()));
    Head.SetRotation(FQuat(Frame.UnrotateVector(FVector::UpVector), FMath::DegreesToRadians(HeadYaw)) * Tilt * SeatedHead.GetRotation());
    ChangingMesh->SetBoneTransformByName(TEXT("Head"), Head, EBoneSpaces::ComponentSpace);
    const auto At = [this](FVector Local) { return SeatOrigin + SeatFacing.RotateVector(Local); };
    ReachSeated(TEXT("Shoulderl"), TEXT("Elbowl"), TEXT("Handl"), At(Left), At(Left + FVector(-18,-34,-8)));
    ReachSeated(TEXT("Shoulderr"), TEXT("Elbowr"), TEXT("Handr"), At(Right), At(Right + FVector(-18,34,-8)));
    ChangingMesh->RefreshBoneTransforms();
    ChangingMesh->RefreshFollowerComponents();
}

void ARiverfrontCharacter::RestArmOnShoulder(bool bRight, const ARiverfrontCharacter& Other, float Weight)
{
    if (!bSharedSeated || !Other.bSharedSeated || Weight <= 0.f) return;
    const FName Shoulder = bRight ? TEXT("Shoulderr") : TEXT("Shoulderl");
    const FName Elbow = bRight ? TEXT("Elbowr") : TEXT("Elbowl");
    const FName Wrist = bRight ? TEXT("Handr") : TEXT("Handl");
    // Reach around the near shoulder and let the elbow open out as the partner leans in.
    const FVector Contact = Other.BedBone(bRight ? TEXT("Shoulderl") : TEXT("Shoulderr"))
        + Other.SeatFacing.RotateVector(FVector(-5., 0., bRight ? 4. : -3.));
    const FVector Hand = FMath::Lerp(BedBone(Wrist), Contact, Weight);
    const FVector Pole = BedBone(Shoulder) + SeatFacing.RotateVector(FVector(19.,bRight ? 48. : -48.,8.));
    ReachSeated(Shoulder,Elbow,Wrist,Hand,Pole);
    ChangingMesh->RefreshBoneTransforms();
    ChangingMesh->RefreshFollowerComponents();
}

void ARiverfrontCharacter::LeaveSeatedPose()
{
    if (!bSharedSeated) return;
    bSharedSeated = false;
    GetMesh()->SetRelativeTransform(BeforeSharedSeat);
    SetFittingPose(false);
}

void ARiverfrontCharacter::LookAsideWhileSeated(float Yaw)
{
    if (!bSharedSeated || !ChangingMesh) return;
    FTransform Head = SeatedHead;
    Head.SetRotation(FQuat(FVector::UpVector, FMath::DegreesToRadians(Yaw)) * SeatedHead.GetRotation());
    ChangingMesh->SetBoneTransformByName(TEXT("Head"), Head, EBoneSpaces::ComponentSpace);
    ChangingMesh->RefreshBoneTransforms();
    ChangingMesh->RefreshFollowerComponents();
}
