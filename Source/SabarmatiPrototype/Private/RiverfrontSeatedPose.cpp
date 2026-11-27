#include "RiverfrontCharacter.h"

#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "TwoBoneIK.h"
#include "GameFramework/SpringArmComponent.h"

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

bool ARiverfrontCharacter::BeginBedRest(const FVector& Seat)
{
    if (bSharedSeated || bLyingOnBed || bIsCrouched || !SupportsClothingChange()) return false;
    auto* Body=GetMesh();
    BeforeSharedSeat=Body->GetRelativeTransform();
    SetFittingPose(true);
    if (!PreparePosedMesh()) { SetFittingPose(false); return false; }
    for (int32 I=0; I<2; ++I) RestFeet[I]=Body->GetSocketLocation(I ? TEXT("Footr") : TEXT("Footl"));
    SeatOrigin=Seat;
    SeatFacing=FRotator(0.,-90.,0.);
    bSharedSeated=true;
    SampleBedRest(0.f,0.f);
    return true;
}

void ARiverfrontCharacter::SampleBedRest(float Sit, float Recline)
{
    if (!bSharedSeated || !ChangingMesh) return;
    auto* Body=GetMesh();
    const FTransform Standing=BeforeSharedSeat*GetRootComponent()->GetComponentTransform();
    const FVector Scale=Standing.GetScale3D();
    ChangingMesh->CopyPoseFromSkeletalComponent(Body);
    const FVector Hip=Body->GetSocketTransform(TEXT("Pelvis"),RTS_Component).GetLocation();
    const FVector Head=Body->GetSocketTransform(TEXT("Head"),RTS_Component).GetLocation();
    const FVector Forward=SeatFacing.Vector(), Up=FVector::UpVector;
    const FVector ForwardAxis=SeatFacing.RotateVector(FVector::RightVector);
    const double Transfer=FMath::Sin(PI*Sit);
    const FQuat Upright=FQuat(ForwardAxis,FMath::DegreesToRadians(17.*Transfer))*Standing.GetRotation();
    // Lower the pelvis onto the near edge before letting the shoulders roll back.
    const FQuat Supine=FQuat(ForwardAxis,FMath::DegreesToRadians(-85.))*Standing.GetRotation();
    const FQuat Orientation=FQuat::Slerp(Upright,Supine,Recline);
    const FVector Pillow=SeatOrigin-Forward*151.+Up*15.;
    const FVector LyingHip=Pillow-Supine.RotateVector((Head-Hip)*Scale);
    FVector Pelvis=FMath::Lerp(Standing.TransformPosition(Hip),SeatOrigin+Up*13.,Sit)+Forward*7.*Transfer;
    Pelvis=FMath::Lerp(Pelvis,LyingHip,Recline);
    Body->SetWorldLocationAndRotation(Pelvis-Orientation.RotateVector(Hip*Scale),Orientation);
    if (IsPlayerControlled())
        Arm->TargetOffset=FVector(0,0,54)+(Pelvis-Standing.TransformPosition(Hip))*.78;
    for (int32 I=0; I<2; ++I)
    {
        const bool Right=I==1;
        const double Side=Right ? 1. : -1.;
        const float Lift=FMath::SmoothStep(Right?.08f:0.f,Right?1.f:.92f,Recline);
        const FVector End=SeatOrigin+SeatFacing.RotateVector(FVector(4.,Side*12.,12.));
        // Draw each foot back in turn before the hips take weight on the edge.
        // Keep the planted ankle still while the other heel clears the floor.
        const float Step=FMath::SmoothStep(Right?.34f:.02f,Right?.78f:.38f,Sit);
        FVector Plant=SeatOrigin+SeatFacing.RotateVector(FVector(30.,Side*12.,0.));
        Plant.Z=RestFeet[I].Z;
        Plant=FMath::Lerp(RestFeet[I],Plant,Step)+Up*(6.*FMath::Sin(PI*Step));
        const FVector Foot=FMath::Lerp(Plant,End,Lift)+Up*(28.*FMath::Sin(PI*Lift));
        const FName Ankle=Right ? TEXT("Footr") : TEXT("Footl");
        ReachSeated(Right?TEXT("Hipr"):TEXT("Hipl"),Right?TEXT("Kneer"):TEXT("Kneel"),Ankle,
            Foot,Foot+Forward*(85.*(1.-Lift))+Up*(42.+65.*Lift));
        auto AnklePose=ChangingMesh->GetBoneTransformByName(Ankle,EBoneSpaces::ComponentSpace);
        const FQuat Neutral=Body->GetSocketTransform(Ankle,RTS_Component).GetRotation();
        AnklePose.SetRotation(Orientation.Inverse()*FQuat::Slerp(Standing.GetRotation(),Supine,Lift)*Neutral);
        ChangingMesh->SetBoneTransformByName(Ankle,AnklePose,EBoneSpaces::ComponentSpace);
        const FName HandName=Right?TEXT("Handr"):TEXT("Handl");
        const FVector Free=Standing.TransformPosition(Body->GetSocketTransform(HandName,RTS_Component).GetLocation());
        const FVector Lap=SeatOrigin+SeatFacing.RotateVector(FVector(24.,Side*15.,22.));
        const FVector Brace=SeatOrigin+SeatFacing.RotateVector(FVector(-32.,Side*28.,7.));
        const FVector Rest=Pelvis+Forward*4.+ForwardAxis*(Side*23.)+Up*7.;
        const FVector Hand=FMath::Lerp(FMath::Lerp(Free,Lap,Sit),
            FMath::Lerp(Brace,Rest,FMath::SmoothStep(.42f,1.f,Recline)),FMath::SmoothStep(0.f,.48f,Recline));
        ReachSeated(Right?TEXT("Shoulderr"):TEXT("Shoulderl"),Right?TEXT("Elbowr"):TEXT("Elbowl"),HandName,
            Hand,Hand-Forward*21.+ForwardAxis*(Side*30.));
    }
    ChangingMesh->RefreshBoneTransforms();
    ChangingMesh->RefreshFollowerComponents();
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
    if (IsPlayerControlled()) Arm->TargetOffset=FVector(0,0,54);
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
