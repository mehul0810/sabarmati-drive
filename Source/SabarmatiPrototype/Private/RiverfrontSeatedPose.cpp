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
    AnimationCore::SolveTwoBoneIK(Root, Joint, Tip, Frame.InverseTransformPosition(Pole),
        Frame.InverseTransformPosition(Point), false, 1., 1.);
    Tip.SetRotation(TipRotation);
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
    SeatedHead = ChangingMesh->GetBoneTransformByName(TEXT("Head"), EBoneSpaces::ComponentSpace);
    ChangingMesh->RefreshBoneTransforms();
    ChangingMesh->RefreshFollowerComponents();
    bSharedSeated = true;
    return true;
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
