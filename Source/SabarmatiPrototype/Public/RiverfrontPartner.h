#pragma once

#include "RiverfrontCharacter.h"
#include "RiverfrontPartner.generated.h"

UENUM()
enum class EPartnerBodyGesture : uint8
{
    None,
    Hug,
    CheekKiss,
    WarmTalk
};

UCLASS()
class ARiverfrontPartner final : public ARiverfrontCharacter
{
    GENERATED_BODY()

public:
    ARiverfrontPartner();
    void PreviewTop(FName Top);
    const TCHAR* PartnerName() const;
    void LookAtPlayer(ARiverfrontCharacter& Player);
    void StartWalk(ARiverfrontCharacter& Player, bool bInHoldHands = false);
    void StopWalk();
    void SetHoldingHands(bool bInHoldHands);
    bool IsHoldingHands() const { return bHoldingHands && IsFollowing(); }
    bool IsFollowing() const { return WalkLeader.IsValid(); }
    bool TakeCompletedWalk();

    void StartBodyGesture(ARiverfrontCharacter& Player, EPartnerBodyGesture Gesture);
    void StopBodyGesture();
    bool IsInBodyGesture() const { return BodyGesture != EPartnerBodyGesture::None; }

    void SetBungalowHomeMode(bool bInBungalow);
    bool IsInBungalowMode() const { return bBungalowHome; }

    void Tick(float DeltaSeconds) override;

private:
    void FollowWalk(float DeltaSeconds);
    void UpdateBodyGesture(float DeltaSeconds);
    void UpdatePersonalSpace(float DeltaSeconds);
    void UpdateBungalowRoutine(float DeltaSeconds);

    TWeakObjectPtr<ARiverfrontCharacter> WalkLeader;
    TWeakObjectPtr<ARiverfrontCharacter> LookTarget;
    TWeakObjectPtr<ARiverfrontCharacter> GesturePartner;
    TArray<FVector, TInlineAllocator<64>> WalkTrail;
    FVector LastWalkPosition = FVector::ZeroVector;
    double WalkDistance = 0.;
    float BlockedTime = 0.f;
    float LookTime = 0.f;
    bool bWalkCounted = false;
    bool bCompletedWalk = false;
    bool bHoldingHands = false;
    float WalkSideSign = 1.f;

    EPartnerBodyGesture BodyGesture = EPartnerBodyGesture::None;
    float GestureElapsed = 0.f;
    float GestureDuration = 0.f;

    bool bBungalowHome = false;
    int32 BungalowSpotIndex = 0;
    float BungalowPauseLeft = 4.f;
};
