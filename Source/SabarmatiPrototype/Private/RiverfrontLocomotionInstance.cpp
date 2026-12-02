#include "RiverfrontLocomotionInstance.h"
#include "RiverfrontCharacter.h"
#include "TwoBoneIK.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeSpaceConversions.h"
#include "AnimNodes/AnimNode_BlendSpacePlayer.h"
#include "AnimNodes/AnimNode_Slot.h"
#include "BoneControllers/AnimNode_TwoBoneIK.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
void RotateAboutPivot(FTransform& Bone, const FVector& Pivot, const FQuat& Delta)
{
    Bone.SetLocation(Pivot + Delta.RotateVector(Bone.GetLocation() - Pivot));
    Bone.SetRotation((Delta * Bone.GetRotation()).GetNormalized());
}

// Applies natural breathing, turn/accel banking, and Spine/Chest/Neck/Head look-at tracking.
struct FResidentPostureNode : FAnimNode_SkeletalControlBase
{
    FBoneReference PelvisBone, SpineBone, ChestBone, NeckBone, HeadBone;
    FVector Forward = FVector::ForwardVector;
    FVector Right = FVector::RightVector;
    FVector Up = FVector::UpVector;
    float BreathSignal = 0.f;
    float LeanPitch = 0.f;
    float BankRoll = 0.f;
    float LookYaw = 0.f;
    float LookPitch = 0.f;
    float HeadTilt = 0.f;
    float ChestLean = 0.f;
    float PelvisDrop = 0.f;

    void InitializeBoneReferences(const FBoneContainer& Required) override
    {
        PelvisBone.BoneName = TEXT("Pelvis"); PelvisBone.Initialize(Required);
        SpineBone.BoneName = TEXT("Spine"); SpineBone.Initialize(Required);
        ChestBone.BoneName = TEXT("Chest"); ChestBone.Initialize(Required);
        NeckBone.BoneName = TEXT("Neck"); NeckBone.Initialize(Required);
        HeadBone.BoneName = TEXT("Head"); HeadBone.Initialize(Required);
    }

    bool IsValidToEvaluate(const USkeleton*, const FBoneContainer& Required) override
    {
        return PelvisBone.IsValidToEvaluate(Required) && SpineBone.IsValidToEvaluate(Required)
            && NeckBone.IsValidToEvaluate(Required) && HeadBone.IsValidToEvaluate(Required);
    }

    void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& Out) override
    {
        const auto& Required = Output.Pose.GetPose().GetBoneContainer();
        const auto Idx = [&](const FBoneReference& Ref) { return Ref.GetCompactPoseIndex(Required); };
        const auto PoseAt = [&](const FBoneReference& Ref) { return Output.Pose.GetComponentSpaceTransform(Idx(Ref)); };

        const bool bHasChest = ChestBone.IsValidToEvaluate(Required);
        FTransform Pelvis = PoseAt(PelvisBone);
        FTransform Spine = PoseAt(SpineBone);
        FTransform Chest = bHasChest ? PoseAt(ChestBone) : FTransform::Identity;
        FTransform Neck = PoseAt(NeckBone);
        FTransform Head = PoseAt(HeadBone);

        const FVector Drop = Up * PelvisDrop;
        Pelvis.AddToTranslation(Drop);
        Spine.AddToTranslation(Drop);
        if (bHasChest) Chest.AddToTranslation(Drop);
        Neck.AddToTranslation(Drop);
        Head.AddToTranslation(Drop);

        const FQuat PelvisBank(Forward, FMath::DegreesToRadians(BankRoll * 0.25f));
        Pelvis.SetRotation((PelvisBank * Pelvis.GetRotation()).GetNormalized());

        const FQuat SpineDelta =
            FQuat(Up, FMath::DegreesToRadians(LookYaw * 0.16f)) *
            FQuat(Right, FMath::DegreesToRadians(LeanPitch * 0.45f + ChestLean * 0.35f)) *
            FQuat(Forward, FMath::DegreesToRadians(BankRoll * 0.40f));
        const FVector SpinePivot = Spine.GetLocation();
        RotateAboutPivot(Spine, SpinePivot, SpineDelta);
        if (bHasChest) RotateAboutPivot(Chest, SpinePivot, SpineDelta);
        RotateAboutPivot(Neck, SpinePivot, SpineDelta);
        RotateAboutPivot(Head, SpinePivot, SpineDelta);

        const FQuat ChestDelta =
            FQuat(Up, FMath::DegreesToRadians(LookYaw * 0.24f)) *
            FQuat(Right, FMath::DegreesToRadians(LeanPitch * 0.55f + ChestLean * 0.65f - BreathSignal * 1.4f)) *
            FQuat(Forward, FMath::DegreesToRadians(BankRoll * 0.35f));
        if (bHasChest)
        {
            const FVector ChestPivot = Chest.GetLocation();
            RotateAboutPivot(Chest, ChestPivot, ChestDelta);
            RotateAboutPivot(Neck, ChestPivot, ChestDelta);
            RotateAboutPivot(Head, ChestPivot, ChestDelta);
            const FVector BreathExpand = Forward * (BreathSignal * 0.38f) + Up * (BreathSignal * 0.20f);
            Chest.AddToTranslation(BreathExpand);
            Neck.AddToTranslation(BreathExpand * 0.45f);
            Head.AddToTranslation(BreathExpand * 0.35f);
        }

        const FQuat NeckDelta =
            FQuat(Up, FMath::DegreesToRadians(LookYaw * 0.26f)) *
            FQuat(Right, FMath::DegreesToRadians(LookPitch * 0.35f));
        const FVector NeckPivot = Neck.GetLocation();
        RotateAboutPivot(Neck, NeckPivot, NeckDelta);
        RotateAboutPivot(Head, NeckPivot, NeckDelta);

        const FQuat HeadDelta =
            FQuat(Up, FMath::DegreesToRadians(LookYaw * 0.34f)) *
            FQuat(Right, FMath::DegreesToRadians(LookPitch * 0.65f)) *
            FQuat(Forward, FMath::DegreesToRadians(HeadTilt));
        RotateAboutPivot(Head, Head.GetLocation(), HeadDelta);

        Out.Emplace(Idx(PelvisBone), Pelvis);
        Out.Emplace(Idx(SpineBone), Spine);
        if (bHasChest) Out.Emplace(Idx(ChestBone), Chest);
        Out.Emplace(Idx(NeckBone), Neck);
        Out.Emplace(Idx(HeadBone), Head);
        Out.Sort(FCompareBoneTransformIndex());
    }
};

// Work from this frame's walking pose so planted and swinging ankles keep their gait trajectory.
struct FResidentCrouch : FAnimNode_SkeletalControlBase
{
    FBoneReference Bones[8];
    FVector Forward = FVector::ForwardVector;
    FVector Up = FVector::UpVector;
    float Depth = 0.f;

    void InitializeBoneReferences(const FBoneContainer& Required) override
    {
        const TCHAR* Names[] = {TEXT("Pelvis"), TEXT("Spine"), TEXT("Hipl"), TEXT("Kneel"),
            TEXT("Footl"), TEXT("Hipr"), TEXT("Kneer"), TEXT("Footr")};
        for (int32 I=0; I<8; ++I) { Bones[I].BoneName=Names[I]; Bones[I].Initialize(Required); }
    }
    bool IsValidToEvaluate(const USkeleton*, const FBoneContainer& Required) override
    {
        for (const auto& Bone : Bones) if (!Bone.IsValidToEvaluate(Required)) return false;
        return true;
    }
    void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& Out) override
    {
        const auto& Required = Output.Pose.GetPose().GetBoneContainer();
        const auto Index=[&](int32 I){ return Bones[I].GetCompactPoseIndex(Required); };
        const auto At=[&](int32 I){ return Output.Pose.GetComponentSpaceTransform(Index(I)); };
        const FVector Sink=(-57.*Up-9.*Forward)*Depth;
        FTransform Pelvis=At(0), Spine=At(1);
        Pelvis.AddToTranslation(Sink);
        Spine.AddToTranslation(Sink);
        Spine.SetRotation(FQuat(FVector::CrossProduct(Up,Forward).GetSafeNormal(),
            FMath::DegreesToRadians(21.*Depth))*Spine.GetRotation());
        Out.Emplace(Index(0),Pelvis);
        Out.Emplace(Index(1),Spine);
        for (int32 I : {2,5})
        {
            FTransform Hip=At(I), Knee=At(I+1), Foot=At(I+2);
            const FVector Goal=Foot.GetLocation();
            const FQuat Ankle=Foot.GetRotation();
            Hip.AddToTranslation(Sink);
            Knee.AddToTranslation(Sink);
            Foot.AddToTranslation(Sink);
            AnimationCore::SolveTwoBoneIK(Hip,Knee,Foot,Goal+85.*Forward+42.*Up,Goal,false,1.,1.);
            Foot.SetRotation(Ankle);
            Out.Emplace(Index(I),Hip); Out.Emplace(Index(I+1),Knee); Out.Emplace(Index(I+2),Foot);
        }
        Out.Sort(FCompareBoneTransformIndex());
    }
};

// Plants feet cleanly onto stairs, slopes, veranda steps, and garden pavers.
struct FResidentFootIKNode : FAnimNode_SkeletalControlBase
{
    FBoneReference Bones[6];
    FVector Forward = FVector::ForwardVector;
    FVector Up = FVector::UpVector;
    float PelvisDrop = 0.f;
    float OffsetL = 0.f;
    float OffsetR = 0.f;
    FVector NormalL = FVector::UpVector;
    FVector NormalR = FVector::UpVector;

    void InitializeBoneReferences(const FBoneContainer& Required) override
    {
        const TCHAR* Names[] = {TEXT("Hipl"), TEXT("Kneel"), TEXT("Footl"), TEXT("Hipr"), TEXT("Kneer"), TEXT("Footr")};
        for (int32 I = 0; I < 6; ++I) { Bones[I].BoneName = Names[I]; Bones[I].Initialize(Required); }
    }

    bool IsValidToEvaluate(const USkeleton*, const FBoneContainer& Required) override
    {
        for (const auto& Bone : Bones) if (!Bone.IsValidToEvaluate(Required)) return false;
        return true;
    }

    void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& Out) override
    {
        const auto& Required = Output.Pose.GetPose().GetBoneContainer();
        const auto Idx = [&](int32 I) { return Bones[I].GetCompactPoseIndex(Required); };
        const auto At = [&](int32 I) { return Output.Pose.GetComponentSpaceTransform(Idx(I)); };
        const FVector Drop = Up * PelvisDrop;
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const int32 Base = Side * 3;
            FTransform Hip = At(Base), Knee = At(Base + 1), Foot = At(Base + 2);
            const FVector OrigFootPos = Foot.GetLocation();
            const FQuat OrigAnkle = Foot.GetRotation();
            // Scale ground adjustment by how close the animated foot is to the floor so swing lift stays intact.
            const double FootLift = FVector::DotProduct(OrigFootPos, Up);
            const float Plant = 1.f - FMath::Clamp(float((FootLift - 12.) / 16.), 0.f, 1.f);
            const float Offset = (Side == 0 ? OffsetL : OffsetR) * Plant;
            const FVector Goal = OrigFootPos + Up * Offset;
            const FVector PoleHint = (Knee.GetLocation() - (Hip.GetLocation() + OrigFootPos) * 0.5).GetSafeNormal();
            Hip.AddToTranslation(Drop);
            Knee.AddToTranslation(Drop);
            Foot.AddToTranslation(Drop);
            const FVector Pole = Hip.GetLocation() + Forward * 68. + PoleHint * 36.;
            AnimationCore::SolveTwoBoneIK(Hip, Knee, Foot, Pole, Goal, false, 1., 1.);
            const FVector GroundN = (Side == 0 ? NormalL : NormalR).GetSafeNormal();
            const FQuat SlopeAlign = FQuat::FindBetweenNormals(Up, GroundN);
            const FQuat ClampedSlope = FQuat::Slerp(FQuat::Identity, SlopeAlign, Plant * 0.7f);
            Foot.SetRotation((ClampedSlope * OrigAnkle).GetNormalized());
            Out.Emplace(Idx(Base), Hip);
            Out.Emplace(Idx(Base + 1), Knee);
            Out.Emplace(Idx(Base + 2), Foot);
        }
        Out.Sort(FCompareBoneTransformIndex());
    }
};

struct FRiverfrontLocomotionProxy : FAnimInstanceProxy
{
    explicit FRiverfrontLocomotionProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance)
    {
        Action.SlotName = TEXT("DefaultSlot");
        Action.bAlwaysUpdateSourcePose = true;
        Action.Source.SetLinkNode(&Ground);
        ToComponent.LocalPose.SetLinkNode(&Action);
        for (int32 Index = 0; Index < 2; ++Index)
        {
            auto& Hand = Hands[Index];
            Hand.EffectorLocationSpace = BCS_WorldSpace;
            Hand.JointTargetLocationSpace = BCS_WorldSpace;
            Hand.bAllowStretching = false;
            Hand.Alpha = 0.f;
        }
        Posture.ComponentPose.SetLinkNode(&ToComponent);
        Crouching.ComponentPose.SetLinkNode(&Posture);
        FootIK.ComponentPose.SetLinkNode(&Crouching);
        Hands[0].ComponentPose.SetLinkNode(&FootIK);
        Hands[1].ComponentPose.SetLinkNode(&Hands[0]);
        ToLocal.ComponentPose.SetLinkNode(&Hands[1]);
    }

    FAnimNode_BlendSpacePlayer_Standalone Ground;
    FAnimNode_Slot Action;
    FAnimNode_ConvertLocalToComponentSpace ToComponent;
    FResidentPostureNode Posture;
    FResidentCrouch Crouching;
    FResidentFootIKNode FootIK;
    FAnimNode_TwoBoneIK Hands[2];
    FAnimNode_ConvertComponentToLocalSpace ToLocal;
    TWeakObjectPtr<ARiverfrontCharacter> Player;
    float StrokePhase=0.f;

    virtual void Initialize(UAnimInstance* Instance) override
    {
        const auto* Body = Instance->GetOwningComponent();
        const bool bEpicHands = Body && Body->GetBoneIndex(TEXT("hand_l")) != INDEX_NONE;
        Hands[0].IKBone.BoneName = bEpicHands ? TEXT("hand_l") : TEXT("Handl");
        Hands[1].IKBone.BoneName = bEpicHands ? TEXT("hand_r") : TEXT("Handr");
        FAnimInstanceProxy::Initialize(Instance);
    }

    virtual FAnimNode_Base* GetCustomRootNode() override { return &ToLocal; }

    virtual void GetCustomNodes(TArray<FAnimNode_Base*>& OutNodes) override
    {
        OutNodes.Add(&Action);
        OutNodes.Add(&Ground);
        OutNodes.Add(&ToComponent);
        OutNodes.Add(&Posture);
        OutNodes.Add(&Crouching);
        OutNodes.Add(&FootIK);
        OutNodes.Add(&Hands[0]);
        OutNodes.Add(&Hands[1]);
        OutNodes.Add(&ToLocal);
    }

    virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
    {
        FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
        const auto* Resident = Player.Get();
        Crouching.Depth=FMath::FInterpConstantTo(Crouching.Depth, Resident && Resident->bIsCrouched ? 1.f : 0.f, DeltaSeconds, 3.f);
        Crouching.Alpha=Crouching.Depth>0.f ? 1.f : 0.f;
        const FTransform Frame = Instance->GetOwningComponent()->GetComponentTransform();
        const FVector CompUp = Frame.InverseTransformVector(FVector::UpVector).GetSafeNormal();
        const FVector CompForward = Resident ? Frame.InverseTransformVector(Resident->GetActorForwardVector()).GetSafeNormal() : FVector::ForwardVector;
        const FVector CompRight = Resident ? Frame.InverseTransformVector(Resident->GetActorRightVector()).GetSafeNormal() : FVector::RightVector;
        if (Resident && Crouching.Depth>0.f)
        {
            Crouching.Up = CompUp;
            Crouching.Forward = CompForward;
        }
        if (Resident && Crouching.Depth <= 0.f)
        {
            float BreathSig = 0.f, LeanP = 0.f, BankR = 0.f, LookY = 0.f, LookP = 0.f, HeadT = 0.f, ChestL = 0.f;
            float PelvisD = 0.f, OffL = 0.f, OffR = 0.f, FootAlpha = 0.f;
            FVector NormL = FVector::UpVector, NormR = FVector::UpVector;
            Resident->GetLocomotionRealism(BreathSig, LeanP, BankR, LookY, LookP, HeadT, ChestL,
                PelvisD, OffL, OffR, NormL, NormR, FootAlpha);
            Posture.Forward = CompForward;
            Posture.Right = CompRight;
            Posture.Up = CompUp;
            Posture.BreathSignal = BreathSig;
            Posture.LeanPitch = LeanP;
            Posture.BankRoll = BankR;
            Posture.LookYaw = LookY;
            Posture.LookPitch = LookP;
            Posture.HeadTilt = HeadT;
            Posture.ChestLean = ChestL;
            Posture.PelvisDrop = PelvisD * FootAlpha;
            Posture.Alpha = 1.f;

            FootIK.Forward = CompForward;
            FootIK.Up = CompUp;
            FootIK.PelvisDrop = PelvisD;
            FootIK.OffsetL = OffL;
            FootIK.OffsetR = OffR;
            FootIK.NormalL = Frame.InverseTransformVector(NormL).GetSafeNormal();
            FootIK.NormalR = Frame.InverseTransformVector(NormR).GetSafeNormal();
            FootIK.Alpha = FootAlpha;
        }
        else
        {
            Posture.Alpha = 0.f;
            FootIK.Alpha = 0.f;
        }

        const bool Swimming=Resident && Resident->GetCharacterMovement()->IsSwimming();
        const float Cruise=Resident?FMath::Clamp(float(Resident->GetVelocity().Size2D()/145.),0.f,1.f):0.f;
        Ground.SetPosition(FVector(Swimming ? Cruise*95. : Resident ? Resident->GetVelocity().Size2D() : 0.,0.,0.));
        if (Swimming) StrokePhase=FMath::Fmod(StrokePhase+DeltaSeconds*FMath::Lerp(2.4f,4.5f,Cruise),2.f*PI);
        for (int32 Index = 0; Index < 2; ++Index)
        {
            auto& Hand = Hands[Index];
            if (Swimming)
            {
                const float Phase=StrokePhase+Index*PI, Side=Index?1.f:-1.f;
                const auto& T=Resident->GetActorTransform();
                Hand.EffectorLocation=T.TransformPosition(FVector(32.+Cruise*41.f*FMath::Cos(Phase),
                    Side*(34.f+12.f*FMath::Sin(Phase)),16.+14.*FMath::Sin(Phase)));
                Hand.JointTargetLocation=T.TransformPosition(FVector(18.,Side*68.,35.));
                Hand.Alpha=1.f;
                continue;
            }
            const float TraversalAlpha = Resident ? Resident->GetTraversalHandContact(Index != 0,
                Hand.EffectorLocation, Hand.JointTargetLocation) : 0.f;
            if (TraversalAlpha > 0.f)
            {
                Hand.Alpha = TraversalAlpha;
                continue;
            }
            Hand.Alpha = Resident ? Resident->GetSocialHandContact(Index != 0,
                Hand.EffectorLocation, Hand.JointTargetLocation) : 0.f;
        }
    }
};
}

void URiverfrontLocomotionInstance::SetGait(UBlendSpace* Gait, ARiverfrontCharacter* Player)
{
    auto& Proxy = GetProxyOnGameThread<FRiverfrontLocomotionProxy>();
    Proxy.Player = Player;
    Proxy.Ground.SetBlendSpace(Gait);
}

float URiverfrontLocomotionInstance::GetGaitPhase() const
{
    return GetProxyOnGameThread<FRiverfrontLocomotionProxy>().Ground.GetAccumulatedTime();
}

FAnimInstanceProxy* URiverfrontLocomotionInstance::CreateAnimInstanceProxy()
{
    return new FRiverfrontLocomotionProxy(this);
}

void URiverfrontLocomotionInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy)
{
    delete Proxy;
}
