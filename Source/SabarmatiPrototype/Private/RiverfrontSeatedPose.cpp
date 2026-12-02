#include "RiverfrontCharacter.h"

#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "TwoBoneIK.h"
#include "AnimationRuntime.h"
#include "Engine/SkeletalMesh.h"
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
    if (bMetaHumanActive)
    {
        BeforeSharedSeat = MetaHumanBody ? MetaHumanBody->GetRelativeTransform() : FTransform::Identity;
        SetFittingPose(true);
        SeatOrigin = Seat;
        SeatFacing = FRotator(0., Yaw, 0.);
        SetActorLocationAndRotation(Seat + FVector(0., 0., 56.), SeatFacing);
        if (MetaHumanBody)
        {
            MetaHumanBody->SetRelativeLocation(FVector(0.f, 0.f, -26.f));
        }
        bSharedSeated = true;
        return true;
    }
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

bool ARiverfrontCharacter::PrepareGroundedPose()
{
    if (bSharedSeated || bPorchDancing || bLyingOnBed || bIsCrouched || !SupportsClothingChange()) return false;
    if (bMetaHumanActive)
    {
        BeforeSharedSeat = MetaHumanBody ? MetaHumanBody->GetRelativeTransform() : FTransform::Identity;
        SetFittingPose(true);
        return true;
    }
    auto* Body=GetMesh();
    BeforeSharedSeat=Body->GetRelativeTransform();
    SetFittingPose(true);
    if (!PreparePosedMesh()) { SetFittingPose(false); return false; }
    for (int32 I=0; I<2; ++I) RestFeet[I]=Body->GetSocketLocation(I ? TEXT("Footr") : TEXT("Footl"));
    return true;
}

bool ARiverfrontCharacter::BeginPorchDance()
{
    if (!PrepareGroundedPose()) return false;
    SeatFacing=GetActorRotation();
    bPorchDancing=true;
    return true;
}

void ARiverfrontCharacter::DanceStep(double Beats, float Weight, bool Reply)
{
    if (!bPorchDancing) return;
    if (bMetaHumanActive && MetaHumanBody)
    {
        const double Beat = PI * (Beats - (Reply ? .18 : 0.));
        const double Sway = FMath::Sin(Beat * .5);
        MetaHumanBody->SetRelativeLocationAndRotation(
            BeforeSharedSeat.GetLocation() + FVector(0., 3.5 * Sway * Weight, 2.5 * FMath::Abs(FMath::Cos(Beat)) * Weight),
            BeforeSharedSeat.GetRotation() * FRotator(0., 6. * Sway * Weight, 0.).Quaternion());
        return;
    }
    if (!ChangingMesh) return;
    auto* Body=GetMesh();
    const FTransform Standing=BeforeSharedSeat*GetRootComponent()->GetComponentTransform();
    const double Beat=PI*(Beats-(Reply?.18:0.));
    const double Sway=FMath::Sin(Beat*.5);
    const FVector Right=SeatFacing.RotateVector(FVector::RightVector), Forward=SeatFacing.Vector();
    const FQuat Turn(FVector::UpVector,FMath::DegreesToRadians(5.*Sway*Weight));
    const FVector Hip=Body->GetSocketTransform(TEXT("Pelvis"),RTS_Component).GetLocation();
    const FQuat Rotation=Turn*Standing.GetRotation();
    const FVector Pelvis=Standing.TransformPosition(Hip)+Weight*(Right*5.5*Sway-FVector::UpVector*(2.4+1.9*FMath::Cos(Beat*2.)));
    Body->SetWorldLocationAndRotation(Pelvis-Rotation.RotateVector(Hip*Standing.GetScale3D()),Rotation);
    ChangingMesh->CopyPoseFromSkeletalComponent(Body);
    for (int32 I=0; I<2; ++I)
    {
        const double Sign=I?1.:-1.;
        const double Lift=FMath::Max(0.,Sign*FMath::Sin(Beat));
        const FVector Foot=RestFeet[I]+Weight*Lift*(Right*Sign*10.+FVector::UpVector*5.);
        ReachSeated(I?TEXT("Hipr"):TEXT("Hipl"),I?TEXT("Kneer"):TEXT("Kneel"),
            I?TEXT("Footr"):TEXT("Footl"),Foot,Foot+Forward*73.+FVector::UpVector*40.);
        const FName Hand=I?TEXT("Handr"):TEXT("Handl");
        const FVector Free=Standing.TransformPosition(Body->GetSocketTransform(Hand,RTS_Component).GetLocation());
        const FVector Gesture=Pelvis+Right*Sign*(23.+Sway*4.)+Forward*(17.+Sign*Sway*6.)+FVector::UpVector*(12.+Sign*Sway*(Reply?8.:5.));
        const FVector Target=FMath::Lerp(Free,Gesture,double(Weight));
        ReachSeated(I?TEXT("Shoulderr"):TEXT("Shoulderl"),I?TEXT("Elbowr"):TEXT("Elbowl"),Hand,
            Target,Target+Right*Sign*27.-Forward*17.);
    }
    ChangingMesh->RefreshBoneTransforms();
    ChangingMesh->RefreshFollowerComponents();
}

bool ARiverfrontCharacter::BeginBedRest(const FVector& Seat, double Yaw)
{
    if (!PrepareGroundedPose()) return false;
    SeatOrigin=Seat;
    SeatFacing=FRotator(0.,Yaw,0.);
    bSharedSeated=true;
    SampleBedRest(0.f,0.f);
    return true;
}

void ARiverfrontCharacter::SampleBedRest(float Sit, float Recline)
{
    if (!bSharedSeated) return;
    if (bMetaHumanActive)
    {
        SetActorLocationAndRotation(SeatOrigin + FVector(0., 0., 56. - 14. * Recline), SeatFacing);
        if (MetaHumanBody)
        {
            const float Drop = 26.f * Sit + 34.f * Recline;
            MetaHumanBody->SetRelativeLocationAndRotation(
                BeforeSharedSeat.GetLocation() + FVector(0.f, -24.f * Recline, -Drop),
                BeforeSharedSeat.GetRotation() * FRotator(0.f, 0.f, -72.f * Recline).Quaternion());
        }
        return;
    }
    if (!ChangingMesh) return;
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
    SeatedSpine=ChangingMesh->GetBoneTransformByName(TEXT("Spine"),EBoneSpaces::ComponentSpace);
    SeatedHead=ChangingMesh->GetBoneTransformByName(TEXT("Head"),EBoneSpaces::ComponentSpace);
    ChangingMesh->RefreshBoneTransforms();
    ChangingMesh->RefreshFollowerComponents();
}

FVector ARiverfrontCharacter::BedBone(FName Bone) const
{
    return ChangingMesh ? ChangingMesh->GetSocketLocation(Bone) : GetMesh()->GetSocketLocation(Bone);
}

FVector ARiverfrontCharacter::RestingHeadPoint() const
{
    return GetMesh()->GetComponentTransform().TransformPosition(SeatedHead.GetLocation());
}

FVector ARiverfrontCharacter::LipPoint() const
{
    if (!ChangingMesh) return GetMesh()->GetSocketLocation(TEXT("Head"));
    const FQuat Neutral=GetMesh()->GetComponentQuat()*SeatedHead.GetRotation();
    const FTransform Head=ChangingMesh->GetSocketTransform(TEXT("Head"));
    // Outer lip centroid relative to joint-head on the neutral resident mesh, in cm.
    return Head.GetLocation()+(Head.GetRotation()*Neutral.Inverse()).RotateVector(
        SeatFacing.Vector()*13.02-FVector::UpVector*3.85);
}

void ARiverfrontCharacter::PoseBedActivity(const FVector& Left, const FVector& Right, const FRotator& Lean,
    float HeadYaw, const FVector* KissPoint, float KissWeight)
{
    if (!bSharedSeated) return;
    const FQuat Frame = GetMesh()->GetComponentQuat();
    const FQuat Axes = Frame.Inverse() * SeatFacing.Quaternion();
    const FQuat Tilt = Axes * Lean.Quaternion() * Axes.Inverse();
    auto Spine = SeatedSpine;
    Spine.SetRotation(Tilt * SeatedSpine.GetRotation());
    auto Head = SeatedHead;
    Head.SetLocation(Spine.GetLocation() + Tilt.RotateVector(SeatedHead.GetLocation() - Spine.GetLocation()));
    Head.SetRotation(FQuat(Frame.UnrotateVector(FVector::UpVector), FMath::DegreesToRadians(HeadYaw)) * Tilt * SeatedHead.GetRotation());
    // The face is weighted to both cervical joints. Keep the jaw and cheeks
    // on the same rigid head turn as the scalp at the point of contact.
    const FTransform NeutralNeck=GetMesh()->GetSocketTransform(TEXT("Neck"),RTS_Component);
    FTransform Neck=NeutralNeck.GetRelativeTransform(SeatedHead)*Head;
    if (KissPoint && KissWeight>0.f)
    {
        const FTransform Body=GetMesh()->GetComponentTransform();
        const FVector Aim=(*KissPoint-RestingHeadPoint()).GetSafeNormal2D();
        const double Side=FVector::DotProduct(Aim,SeatFacing.RotateVector(FVector::RightVector))>0. ? 1. : -1.;
        const FQuat Facing=FQuat(Aim,FMath::DegreesToRadians(Side*4.))
            * FRotationMatrix::MakeFromXZ(Aim,FVector::UpVector).ToQuat();
        const FVector TargetHead=*KissPoint-Facing.RotateVector(FVector(13.42,0.,-3.85));
        const FVector Axis=SeatedHead.GetLocation()-SeatedSpine.GetLocation();
        const FVector Toward=Body.InverseTransformPosition(TargetHead)-SeatedSpine.GetLocation();
        const FQuat Bend=FQuat::FindBetweenNormals(Axis.GetSafeNormal(),Toward.GetSafeNormal());
        const FQuat Twist(Axis.GetSafeNormal(),FMath::DegreesToRadians(Side*28.));
        FTransform KissSpine=SeatedSpine, KissHead=SeatedHead;
        KissSpine.SetRotation(Bend*Twist*SeatedSpine.GetRotation());
        KissHead.SetLocation(SeatedSpine.GetLocation()+Bend.RotateVector(Axis));
        KissHead.SetRotation(Frame.Inverse()*Facing*SeatFacing.Quaternion().Inverse()*Frame*SeatedHead.GetRotation());
        const FTransform KissNeck=NeutralNeck.GetRelativeTransform(SeatedHead)*KissHead;
        Neck.BlendWith(KissNeck,KissWeight);
        Spine.BlendWith(KissSpine,KissWeight);
        Head.BlendWith(KissHead,KissWeight);
    }
    ChangingMesh->SetBoneTransformByName(TEXT("Spine"), Spine, EBoneSpaces::ComponentSpace);
    ChangingMesh->SetBoneTransformByName(TEXT("Neck"), Neck, EBoneSpaces::ComponentSpace);
    ChangingMesh->SetBoneTransformByName(TEXT("Head"), Head, EBoneSpaces::ComponentSpace);
    const auto At = [this](FVector Local) { return SeatOrigin + SeatFacing.RotateVector(Local); };
    ReachSeated(TEXT("Shoulderl"), TEXT("Elbowl"), TEXT("Handl"), At(Left), At(Left + FVector(-18,-34,-8)));
    ReachSeated(TEXT("Shoulderr"), TEXT("Elbowr"), TEXT("Handr"), At(Right), At(Right + FVector(-18,34,-8)));
    ChangingMesh->RefreshBoneTransforms();
    ChangingMesh->RefreshFollowerComponents();
}

void ARiverfrontCharacter::ReachForEmbrace(bool bRight, const ARiverfrontCharacter& Other, float Weight)
{
    if (!bSharedSeated || !Other.bSharedSeated || Weight <= 0.f) return;
    const FName Shoulder = bRight ? TEXT("Shoulderr") : TEXT("Shoulderl");
    const FName Elbow = bRight ? TEXT("Elbowr") : TEXT("Elbowl");
    const FName Wrist = bRight ? TEXT("Handr") : TEXT("Handl");
    // One arm wraps behind the back. The partner returns the gesture with a hand on the near upper sleeve.
    const FVector UpperArm=FMath::Lerp(Other.BedBone(TEXT("Shoulderr")),Other.BedBone(TEXT("Elbowr")),.35);
    const FVector Contact=bRight ? Other.BedBone(TEXT("Shoulderr"))+Other.SeatFacing.RotateVector(FVector(2.5,1.,6.5))
        : UpperArm+Other.SeatFacing.RotateVector(FVector(8.,1.,-2.));
    const FVector Start=BedBone(Shoulder);
    const FVector Arc=SeatFacing.RotateVector(bRight ? FVector(-10.,0.,19.) : FVector(4.,0.,8.));
    const FVector Hand=FMath::Lerp(BedBone(Wrist),Contact,Weight)+Arc*FMath::Sin(PI*Weight);
    const FVector Pole=(Start+Contact)*.5+SeatFacing.RotateVector(bRight ? FVector(-42.,0.,20.) : FVector(18.,-8.,-30.));
    ReachSeated(Shoulder,Elbow,Wrist,Hand,Pole);
    ChangingMesh->RefreshBoneTransforms();
    ChangingMesh->RefreshFollowerComponents();
}

void ARiverfrontCharacter::PoseEveningDetails(bool bRightTouch, float SceneWeight, float Touch, float Blink, float Smile, const FVector& SleeveDirection)
{
    if (!bSharedSeated || !ChangingMesh) return;
    auto* Body=GetMesh();
    const auto* Mesh=Body->GetSkeletalMeshAsset();
    if (!Mesh) return;
    EveningCurves.FindOrAdd(TEXT("EveningBlink"))=Blink*SceneWeight;
    EveningCurves.FindOrAdd(TEXT("EveningSmile"))=Smile*SceneWeight;
    const float Gaze=SceneWeight*(1.f-.8f*Blink)*.90f;
    EveningCurves.FindOrAdd(TEXT("EveningGazeL"))=bRightTouch ? 0.f : Gaze;
    EveningCurves.FindOrAdd(TEXT("EveningGazeR"))=bRightTouch ? Gaze : 0.f;
    for (int32 I=0; I<2; ++I)
    {
        const bool Right=I!=0;
        const float Contact=Right==bRightTouch ? Touch : 0.f;
        EveningCurves.FindOrAdd(Right ? TEXT("EveningHandR") : TEXT("EveningHandL"))=
            SceneWeight*FMath::Lerp(.28f,Right ? .80f : .48f,Contact);
        const double Side=Right ? 1. : -1.;
        const FName Wrist=Right ? TEXT("Handr") : TEXT("Handl");
        const FName Elbow=Right ? TEXT("Elbowr") : TEXT("Elbowl");
        // The native resident's palm faces medially at bind and the middle finger
        // points forwards and down. Aim that frame into the lap or over the shoulder.
        const FQuat RestPalm=FRotationMatrix::MakeFromXZ(FVector(-Side*.47,1.26,-1.15),FVector(Side,0,0)).ToQuat();
        const FQuat Lap=FRotationMatrix::MakeFromXZ(FVector(.88,-Side*.30,-.30),-FVector::UpVector).ToQuat();
        const FQuat TouchFrame=Right
            ? FRotationMatrix::MakeFromXZ(FVector(.51,.15,-.85),FVector(-.80,-.18,-.30)).ToQuat()
            : FRotationMatrix::MakeFromXZ(SeatFacing.UnrotateVector(SleeveDirection)+FVector(-.15,0.,.20),FVector(-1.,0.,0.)).ToQuat();
        const FQuat Facing=SeatFacing.Quaternion()*FQuat::Slerp(Lap,TouchFrame,Contact);
        const FQuat Bind=Mesh->GetComposedRefPoseMatrix(Wrist).ToQuat();
        const FQuat Goal=Body->GetComponentQuat().Inverse()*Facing*RestPalm.Inverse()*Bind;
        const FQuat Local=Body->GetSocketTransform(Elbow,RTS_Component).GetRotation().Inverse()
            *Body->GetSocketTransform(Wrist,RTS_Component).GetRotation();
        const FQuat Unposed=ChangingMesh->GetBoneTransformByName(Elbow,EBoneSpaces::ComponentSpace).GetRotation()*Local;
        FTransform Hand=ChangingMesh->GetBoneTransformByName(Wrist,EBoneSpaces::ComponentSpace);
        Hand.SetRotation(FQuat::Slerp(Unposed,Goal,SceneWeight).GetNormalized());
        ChangingMesh->SetBoneTransformByName(Wrist,Hand,EBoneSpaces::ComponentSpace);
    }
    // The displayed component owns the pose; the animated source is hidden during the scene.
    FAnimationRuntime::AppendActiveMorphTargets(Mesh,EveningCurves,ChangingMesh->ActiveMorphTargets,ChangingMesh->MorphTargetWeights);
    ChangingMesh->RefreshBoneTransforms();
    ChangingMesh->RefreshFollowerComponents();
}

void ARiverfrontCharacter::LeaveSeatedPose()
{
    if (!bSharedSeated && !bPorchDancing) return;
    bPorchDancing = false;
    bSharedSeated = false;
    if (IsPlayerControlled()) Arm->TargetOffset=FVector(0,0,54);
    if (bMetaHumanActive)
    {
        if (MetaHumanBody)
        {
            MetaHumanBody->SetRelativeTransform(BeforeSharedSeat);
        }
        SetFittingPose(false);
        return;
    }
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
