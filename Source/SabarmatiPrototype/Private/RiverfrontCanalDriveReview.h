#pragma once
#if !UE_BUILD_SHIPPING
#include "CoreMinimal.h"
class ARiverfrontCar;
class ARiverfrontPlayerController;
void StartCanalDriveReview(ARiverfrontPlayerController& Player, ARiverfrontCar& Car, const FString& Folder, int32 Seconds);
#endif
