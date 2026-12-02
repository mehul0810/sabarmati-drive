#include "RiverfrontPlayerController.h"
#include "RiverfrontCharacter.h"
#include "RiverfrontFirstMorningWorld.h"
#include "RiverfrontBungalowWorld.h"
#include "RiverfrontLifeMenu.h"
#include "RiverfrontLifeProfile.h"
#include "RiverfrontPartner.h"
#include "RiverfrontProfileSlot.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/GameViewportClient.h"
#include "ImageWriteQueue.h"
#include "Modules/ModuleManager.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Widgets/SWidget.h"

namespace
{
const TCHAR* PhotoPoses[] = { TEXT("Moose antlers"), TEXT("Movie star"), TEXT("The dramatic swoon") };

void PoseForLens(ARiverfrontCharacter& Person, int32 Pose, double Weight, double Side)
{
    FVector Left(24,-15,18), Right(24,15,18);
    FRotator Lean=FRotator::ZeroRotator;
    float Turn=0.f;
    switch (Pose)
    {
    case 0:
        Left=FVector(8,-19,77); Right=FVector(8,19,77);
        Lean.Roll=Side*5.; Turn=Side*6.; break;
    case 1:
        Left=FVector(30,4,60); Right=FVector(0,27,29);
        Lean.Yaw=Side*11.; Lean.Roll=Side*9.; Turn=-Side*13.; break;
    case 2:
        Left=FVector(15,-3,83); Right=FVector(10,39,34);
        Lean.Pitch=11.; Lean.Roll=Side*19.; Turn=Side*19.; break;
    default: break;
    }
    Person.PoseBedActivity(FMath::Lerp(FVector(24,-15,18),Left,Weight),
        FMath::Lerp(FVector(24,15,18),Right,Weight),Lean*Weight,Turn*Weight);
}
}

FString ARiverfrontPlayerController::AlbumDirectory() const
{
    const auto Storage=FRiverfrontProfileSlot::ForLaunch(ProfileSlot);
    const FString Saved=Storage.DirectSaveDirectory.IsSet() ? FPaths::GetPath(Storage.DirectSaveDirectory.GetValue())
        : FPaths::ProjectSavedDir();
    return FPaths::ConvertRelativePathToFull(Saved / TEXT("CouplePhotos") / ProfileSlot);
}

void ARiverfrontPlayerController::SetUpPhone()
{
    auto* Camera=HomeSceneCamera.Get();
    if (!Camera) return;
    auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube"));
    auto* Parent=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial"));
    if (!Cube || !Parent) return;
    auto* Finish=UMaterialInstanceDynamic::Create(Parent,Camera);
    Finish->SetVectorParameterValue(TEXT("Color"),FLinearColor(.035,.052,.061));
    const FVector Base = bBungalowScene ? FRiverfrontBungalowWorld::Point(-355., 1265., 0.)
        : FRiverfrontFirstMorningWorld::HomePoint(-216., 362., 0.);
    const FRotator Facing = bBungalowScene ? FRotator(0., 90., 0.) : FRotator::ZeroRotator;
    const auto Local = [&](double X, double Y, double Z) { return Base + Facing.RotateVector(FVector(X, Y, Z)); };
    const auto Part=[&](FVector Centre,FVector Size,FRotator Rot)
    {
        auto* Piece=NewObject<UStaticMeshComponent>(Camera);
        Camera->AddInstanceComponent(Piece);
        Piece->SetStaticMesh(Cube);
        Piece->SetMaterial(0,Finish);
        Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Piece->SetCanEverAffectNavigation(false);
        Piece->SetWorldTransform(FTransform(Rot,Centre,Size/100.));
        Piece->RegisterComponent();
    };
    // A folding phone stand at the foot of the bed, with the lens facing the headboard.
    for (int32 I=0; I<3; ++I)
    {
        const FVector Floor=Local(0.,0.,2.)+FRotator(0,I*120.,0).RotateVector(FVector(23,0,0));
        const FVector Hub=Local(0.,0.,54.);
        Part((Floor+Hub)*.5,FVector(1.6,1.6,FVector::Dist(Floor,Hub)),FRotationMatrix::MakeFromZ(Hub-Floor).Rotator());
    }
    Part(Local(0.,0.,97.),FVector(1.8,1.8,87),FRotator::ZeroRotator);
    Part(Local(0.,0.,143.),FVector(15,.95,7.4),FRotator(0,Facing.Yaw,-9));
    Part(Local(-5.,0.7,144.8),FVector(2.2,.65,2.2),Facing);
}

void ARiverfrontPlayerController::OpenPhotoPoses()
{
    if (HomeScene!=EHomeScene::CouplePhoto) return;
    if (IsShowingMenu()) RemoveOverlay();
    auto* Camera=HomeSceneCamera.Get();
    if (Camera)
    {
        const FVector Eye = bBungalowScene ? FRiverfrontBungalowWorld::Point(-325., 1130., 153.)
            : FRiverfrontFirstMorningWorld::HomePoint(-76,344,153);
        const FVector Look = bBungalowScene ? FRiverfrontBungalowWorld::Point(-490., 1265., 109.)
            : FRiverfrontFirstMorningWorld::HomePoint(-217,487,109);
        Camera->SetActorLocationAndRotation(Eye,(Look-Eye).Rotation());
        SetViewTarget(Camera);
    }
    TArray<FRiverfrontLifeChoice> Choices;
    for (int32 Pose=0; Pose<UE_ARRAY_COUNT(PhotoPoses); ++Pose)
        Choices.Add({FName(*FString::Printf(TEXT("BedPose%d"),Pose)), PhotoPoses[Pose],
            FSimpleDelegate::CreateUObject(this,&ThisClass::TakeCouplePhoto,Pose)});
    ShowLifeOverlay(MakeRiverfrontChoiceMenu(TEXT("Camera timer"),TEXT("Pick your pose. Your partner picks theirs. Three seconds."),Choices,
        FSimpleDelegate::CreateUObject(this,&ThisClass::EndBedVisit)));
}

void ARiverfrontPlayerController::TakeCouplePhoto(int32 Pose)
{
    ResumeDrive();
    auto* Camera=HomeSceneCamera.Get();
    if (!Camera || HomeScene!=EHomeScene::CouplePhoto) { EndHomeScene(); return; }
    PhotoPose=Pose;
    PartnerPose=FMath::RandRange(0,UE_ARRAY_COUNT(PhotoPoses)-1);
    BedBeatStart=GetWorld()->GetTimeSeconds();
    CountdownShown=0;
    bPhotoRequested=false;
    const FVector Lens = bBungalowScene ? FRiverfrontBungalowWorld::Point(-355.7, 1260., 144.8)
        : FRiverfrontFirstMorningWorld::HomePoint(-221,363.5,144.8);
    const FVector Target = bBungalowScene ? FRiverfrontBungalowWorld::Point(-490., 1265., 123.)
        : FRiverfrontFirstMorningWorld::HomePoint(-218,485,123);
    Camera->SetActorLocationAndRotation(Lens,(Target-Lens).Rotation());
    Camera->GetCameraComponent()->SetFieldOfView(64.f);
    if (PlayerCameraManager) PlayerCameraManager->SetGameCameraCutThisFrame();
}

bool ARiverfrontPlayerController::TakingCouplePhoto() const
{
    return HomeScene==EHomeScene::CouplePhoto && bPhotoRequested;
}

void ARiverfrontPlayerController::ReleasePhotoCapture()
{
    UGameViewportClient::OnScreenshotCaptured().Remove(PhotoCaptureHandle);
    PhotoCaptureHandle.Reset();
}

void ARiverfrontPlayerController::WritePhonePhoto(int32 Width, int32 Height, const TArray<FColor>& Pixels)
{
    ReleasePhotoCapture();
    if (DraftPhoto.IsEmpty() || FScreenshotRequest::GetFilename() != DraftPhoto) return;
    const FString Draft = DraftPhoto;
    const FString Pending = FPaths::ChangeExtension(Draft,TEXT("writing.png"));
    TArray64<FColor> Copy(Pixels.GetData(), Pixels.Num());
    auto Task = MakeUnique<FImageWriteTask>();
    Task->Format = EImageFormat::PNG;
    Task->Filename = Pending;
    Task->PixelData = MakeUnique<TImagePixelData<FColor>>(FIntPoint(Width,Height),MoveTemp(Copy));
    Task->AddPreProcessorToSetAlphaOpaque();
    Task->OnCompleted = [Weak=TWeakObjectPtr<ARiverfrontPlayerController>(this),Draft,Pending](bool Saved)
    {
        auto& Files = IFileManager::Get();
        // Publish the complete preview on the game thread. A cancelled shot cannot replace a retake.
        if (Saved && Weak.IsValid() && Weak->DraftPhoto == Draft && Files.Move(*Draft,*Pending,false)) return;
        Files.Delete(*Pending,false,true,true);
        if (Weak.IsValid() && Weak->DraftPhoto == Draft)
        {
            Weak->EndBedVisit();
            Weak->Notice(TEXT("The camera could not save this photo."));
        }
    };
    auto& Queue = FModuleManager::LoadModuleChecked<IImageWriteQueueModule>(TEXT("ImageWriteQueue")).GetWriteQueue();
    if (!Queue.Enqueue(MoveTemp(Task),false).IsValid())
    {
        EndBedVisit();
        Notice(TEXT("The camera is busy. Try another photo."));
    }
}

void ARiverfrontPlayerController::UpdatePhoto(double Age)
{
    PoseForLens(*SceneWalker.Get(),PhotoPose,FMath::SmoothStep(.2,1.15,Age),1.);
    PoseForLens(*ScenePartner.Get(),PartnerPose,FMath::SmoothStep(1.35,2.65,Age),-1.);
    const int32 Remaining=FMath::CeilToInt(3.-Age);
    if (Remaining>0 && Remaining!=CountdownShown)
    {
        CountdownShown=Remaining;
        Notice(FString::Printf(TEXT("%d"),Remaining));
    }
    if (Age<3.) return;
    if (!bPhotoRequested)
    {
        if (FScreenshotRequest::IsScreenshotRequested()) return;
        if (!IFileManager::Get().MakeDirectory(*AlbumDirectory(),true))
        {
            EndHomeScene(); Notice(TEXT("Could not open your photo album.")); return;
        }
        DraftPhoto=AlbumDirectory() / (TEXT("Preview-")+FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".png"));
        bPhotoRequested=true;
        PhotoCaptureHandle = UGameViewportClient::OnScreenshotCaptured().AddUObject(this,&ThisClass::WritePhonePhoto);
        FScreenshotRequest::RequestScreenshot(DraftPhoto,false,false,false);
        return;
    }
    if (!FScreenshotRequest::IsScreenshotRequested() && PhotoCaptureHandle.IsValid()) ReleasePhotoCapture();
    if (!FScreenshotRequest::IsScreenshotRequested() && IFileManager::Get().FileSize(*DraftPhoto)>0) ReviewPhoto();
    else if (Age>10.) { EndHomeScene(); Notice(TEXT("The camera could not save this photo.")); }
}

void ARiverfrontPlayerController::ReviewPhoto()
{
    TArray<FRiverfrontLifeChoice> Choices = {
        {TEXT("BedKeep"),TEXT("Keep in album"),FSimpleDelegate::CreateUObject(this,&ThisClass::KeepPhoto,false)},
        {TEXT("BedWallpaper"),TEXT("Keep and set as phone wallpaper"),FSimpleDelegate::CreateUObject(this,&ThisClass::KeepPhoto,true)},
        {TEXT("BedRetake"),TEXT("Retake"),FSimpleDelegate::CreateUObject(this,&ThisClass::RetakePhoto)}
    };
    ShowLifeOverlay(MakeRiverfrontChoiceMenu(TEXT("Camera roll"),FString::Printf(TEXT("You · %s\n%s · %s"),
        PhotoPoses[PhotoPose],ScenePartner->PartnerName(),PhotoPoses[PartnerPose]),Choices,
        FSimpleDelegate::CreateUObject(this,&ThisClass::EndBedVisit),DraftPhoto));
}

void ARiverfrontPlayerController::RetakePhoto()
{
    if (!DraftPhoto.IsEmpty()) IFileManager::Get().Delete(*DraftPhoto);
    DraftPhoto.Reset(); bPhotoRequested=false;
    OpenPhotoPoses();
}

void ARiverfrontPlayerController::KeepPhoto(bool bWallpaper)
{
    const FString Name=TEXT("Together-")+FDateTime::UtcNow().ToString(TEXT("%Y%m%d-%H%M%S-"))
        +FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".png");
    if (DraftPhoto.IsEmpty() || !IFileManager::Get().Move(*(AlbumDirectory()/Name),*DraftPhoto,false))
    {
        EndBedVisit(); Notice(TEXT("The photo could not be kept.")); return;
    }
    DraftPhoto.Reset();
    EndBedVisit();
    RecordPartnerActivity(TEXT("Photo saved to your bedside phone"));
    if (bWallpaper) SetAlbumWallpaper(Name);
}

void ARiverfrontPlayerController::SetAlbumWallpaper(FString Photo)
{
    const FText Error=RiverfrontLife::SetPhoneWallpaper(ProfileSlot,Photo);
    if (IsShowingMenu()) ResumeDrive();
    Notice(Error.IsEmpty() ? TEXT("Bedside phone wallpaper set") : Error.ToString());
}

void ARiverfrontPlayerController::OpenPhoneAlbum(int32 Offset)
{
    RemoveOverlay();
    TArray<FString> Files;
    IFileManager::Get().FindFiles(Files,*(AlbumDirectory()/TEXT("Together-*.png")),true,false);
    Files.Sort([](const FString& A,const FString& B) { return A>B; });
    TArray<FRiverfrontLifeChoice> Choices;
    FString Photo,Detail=TEXT("Your first photo together will appear here.");
    if (!Files.IsEmpty())
    {
        AlbumIndex=(FMath::Clamp(AlbumIndex,0,Files.Num()-1)+Offset+Files.Num())%Files.Num();
        Photo=AlbumDirectory()/Files[AlbumIndex];
        Detail=FString::Printf(TEXT("%d of %d"),AlbumIndex+1,Files.Num());
        if (Files.Num()>1)
            for (int32 Direction : {-1,1})
                Choices.Add({Direction<0?TEXT("Previous"):TEXT("Next"),Direction<0?TEXT("Previous photo"):TEXT("Next photo"),
                    FSimpleDelegate::CreateUObject(this,&ThisClass::OpenPhoneAlbum,Direction)});
        Choices.Add({TEXT("BedSetWallpaper"),TEXT("Set as phone wallpaper"),FSimpleDelegate::CreateUObject(this,&ThisClass::SetAlbumWallpaper,Files[AlbumIndex])});
    }
    ShowLifeOverlay(MakeRiverfrontChoiceMenu(TEXT("Our photos"),Detail,Choices,
        FSimpleDelegate::CreateUObject(this,&ThisClass::ResumeDrive),Photo));
}
