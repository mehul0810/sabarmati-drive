#pragma once

#include "RiverfrontCharacter.h"
#include "RiverfrontPartner.generated.h"

UCLASS()
class ARiverfrontPartner final : public ARiverfrontCharacter
{
    GENERATED_BODY()

public:
    ARiverfrontPartner();
    void MatchPlayer(ERiverfrontGender PlayerGender, FName PurchasedTop, bool bSleepwear);
    void PreviewTop(FName Top);
    const TCHAR* PartnerName() const;
    void LookAtPlayer(ARiverfrontCharacter& Player);
    void StartWalk(ARiverfrontCharacter& Player);
    void StopWalk();
    bool IsFollowing() const { return WalkLeader.IsValid(); }
    bool TakeCompletedWalk();

    void Tick(float DeltaSeconds) override;

private:
    void FollowWalk(float DeltaSeconds);

    TWeakObjectPtr<ARiverfrontCharacter> WalkLeader;
    TWeakObjectPtr<ARiverfrontCharacter> LookTarget;
    TArray<FVector, TInlineAllocator<64>> WalkTrail;
    FVector LastWalkPosition = FVector::ZeroVector;
    double WalkDistance = 0.;
    float BlockedTime = 0.f;
    float LookTime = 0.f;
    bool bDressed = false;
    bool bWalkCounted = false;
    bool bCompletedWalk = false;
};
