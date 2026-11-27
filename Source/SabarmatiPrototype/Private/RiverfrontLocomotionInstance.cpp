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
        Crouching.ComponentPose.SetLinkNode(&ToComponent);
        Hands[0].ComponentPose.SetLinkNode(&Crouching);
        Hands[1].ComponentPose.SetLinkNode(&Hands[0]);
        ToLocal.ComponentPose.SetLinkNode(&Hands[1]);
    }

    FAnimNode_BlendSpacePlayer_Standalone Ground;
    FAnimNode_Slot Action;
    FAnimNode_ConvertLocalToComponentSpace ToComponent;
    FResidentCrouch Crouching;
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
        OutNodes.Add(&Crouching);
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
        if (Resident && Crouching.Depth>0.f)
        {
            const FTransform Frame=Instance->GetOwningComponent()->GetComponentTransform();
            Crouching.Up=Frame.InverseTransformVector(FVector::UpVector);
            Crouching.Forward=Frame.InverseTransformVector(Resident->GetActorForwardVector());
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
            Hand.Alpha = Resident ? Resident->GetTraversalHandContact(Index != 0,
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
