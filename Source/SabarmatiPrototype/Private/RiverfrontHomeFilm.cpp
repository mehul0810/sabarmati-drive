#include "RiverfrontPlayerController.h"
#include "RiverfrontGameMode.h"
#include "RiverfrontLifeMenu.h"
#include "RiverfrontLifeProfile.h"
#include "RiverfrontPartner.h"
#include "RiverfrontWorld.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "FileMediaSource.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MediaPlayer.h"
#include "MediaSoundComponent.h"
#include "MediaTexture.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "TimerManager.h"
#include "Widgets/SWidget.h"

namespace
{
struct FHomeFilm
{
    const TCHAR* Key;
    const TCHAR* Title;
    const TCHAR* Genre;
};

constexpr FHomeFilm HomeFilms[] = {
    {TEXT("RiverLights"), TEXT("River Lights"), TEXT("Travelogue")},
    {TEXT("LastFare"), TEXT("The Last Fare"), TEXT("Mystery")}
};

bool HasHomeFilm(int32 Film) { return Film >= 0 && Film < UE_ARRAY_COUNT(HomeFilms); }
}

void ARiverfrontPlayerController::OpenFilmMenu()
{
    if (IsShowingMenu() || !HomeWalker()) return;
    TArray<FRiverfrontLifeChoice> Choices;
    const bool bWatching = HomeScene == EHomeScene::Film;
    FString Title = TEXT("Movie night");
    FString Detail = TEXT("Choose a short film to watch together.");
    if (bWatching && HasHomeFilm(PlayingFilm))
    {
        Title = HomeFilms[PlayingFilm].Title;
        if (bPartnerAskedToSwitch && !bPartnerLeftFilm && ScenePartner.IsValid())
            Detail = FString(ScenePartner->PartnerName()) + TEXT(" · Want to watch something else?");
        else
            Detail = TEXT("Keep watching, change the film, or save your place.");
        bFilmPausedForMenu = HomeFilmPlayer && HomeFilmPlayer->IsPlaying();
        if (bFilmPausedForMenu) HomeFilmPlayer->Pause();
        Choices.Add({TEXT("FilmKeep"), TEXT("Keep watching"),
            FSimpleDelegate::CreateUObject(this,&ARiverfrontPlayerController::KeepWatchingFilm)});
    }
    const auto* Profile = RiverfrontLife::Load(ProfileSlot);
    for (int32 Film = 0; Film < UE_ARRAY_COUNT(HomeFilms); ++Film)
    {
        if (bWatching && Film == PlayingFilm) continue;
        const auto& Entry = HomeFilms[Film];
        const bool bResume = Profile && Profile->FilmBookmarks.Contains(FName(Entry.Key));
        Choices.Add({FName(Entry.Key), FString::Printf(TEXT("%s%s   ·   %s"), bResume ? TEXT("Resume ") : TEXT(""),
            Entry.Title, Entry.Genre), FSimpleDelegate::CreateUObject(this,&ARiverfrontPlayerController::PlayHomeFilm,Film)});
    }
    if (bWatching)
    {
        Choices.Add({TEXT("FilmBreak"), TEXT("Save my place and take a break"),
            FSimpleDelegate::CreateUObject(this,&ARiverfrontPlayerController::StopHomeFilm,true,false)});
        Choices.Add({TEXT("FilmBedtime"), TEXT("Get ready for bed"),
            FSimpleDelegate::CreateUObject(this,&ARiverfrontPlayerController::StopHomeFilm,true,true)});
    }
    ShowLifeOverlay(MakeRiverfrontChoiceMenu(Title, Detail, Choices,
        FSimpleDelegate::CreateUObject(this,&ARiverfrontPlayerController::ResumeFilmMenu)));
}

void ARiverfrontPlayerController::ResumeFilmMenu()
{
    ResumeDrive();
    if (HomeScene == EHomeScene::Film && HomeFilmPlayer && bFilmPausedForMenu) HomeFilmPlayer->Play();
    bFilmPausedForMenu = false;
}

void ARiverfrontPlayerController::KeepWatchingFilm()
{
    ResumeFilmMenu();
    if (HomeScene != EHomeScene::Film || !bPartnerAskedToSwitch || bPartnerLeftFilm) return;
    if (auto* Person=ScenePartner.Get())
    {
        bPartnerLeftFilm = true;
        Notice(FString(Person->PartnerName()) + TEXT(" · I’ll get ready while you finish."));
    }
}

void ARiverfrontPlayerController::PlayHomeFilm(int32 Film)
{
    if (!HasHomeFilm(Film)) return;
    ResumeDrive();
    if (HomeScene == EHomeScene::Film)
    {
        CloseHomeFilmSource(true);
        OpenHomeFilmSource(Film);
    }
    else if (StartHomeScene(EHomeScene::Film)) RequestedFilm=Film;
}

void ARiverfrontPlayerController::OpenHomeFilmSource(int32 Film)
{
    auto* Mode = GetWorld()->GetAuthGameMode<ARiverfrontGameMode>();
    const auto* World = Mode ? Mode->GetDistrict() : nullptr;
    auto* Television = World ? World->GetTelevision(bBungalowScene) : nullptr;
    const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Movies") /
        (FString(HomeFilms[Film].Key) + TEXT(".mp4")));
    if (!Television || !FPaths::FileExists(File))
    {
        RiseFromFurniture();
        Notice(TEXT("This film is unavailable."));
        return;
    }
    auto* Base = LoadObject<UMaterialInterface>(nullptr,TEXT("/MediaPlate/M_MediaPlate_Opaque.M_MediaPlate_Opaque"));
    if (!Base) { RiseFromFurniture(); Notice(TEXT("The television could not start.")); return; }
    if (!HomeFilmPlayer)
    {
        HomeFilmPlayer = NewObject<UMediaPlayer>(this);
        HomeFilmPlayer->PlayOnOpen = true;
        HomeFilmPlayer->OnEndReached.AddDynamic(this, &ARiverfrontPlayerController::FinishHomeFilm);
#if PLATFORM_MAC
        HomeFilmPlayer->SetDesiredPlayerName(TEXT("AvfMedia"));
#endif
        HomeFilmTexture = NewObject<UMediaTexture>(this);
        HomeFilmTexture->NewStyleOutput = true;
        HomeFilmTexture->SetMediaPlayer(HomeFilmPlayer);
        HomeFilmTexture->UpdateResource();
        HomeFilmAudio = NewObject<UMediaSoundComponent>(this);
        AddInstanceComponent(HomeFilmAudio);
        HomeFilmAudio->SetupAttachment(Television);
        HomeFilmAudio->SetMediaPlayer(HomeFilmPlayer);
        HomeFilmAudio->RegisterComponent();
        // The apartment owns the visible screen because Unreal hides the controller in game.
        auto* TelevisionOwner = Television->GetOwner();
        FilmSurface = NewObject<UProceduralMeshComponent>(TelevisionOwner);
        TelevisionOwner->AddInstanceComponent(FilmSurface);
        FilmSurface->SetupAttachment(Television);
        FilmSurface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        FilmSurface->SetCanEverAffectNavigation(false);
        FilmSurface->SetCastShadow(false);
        FilmSurface->RegisterComponent();
        FilmSurface->SetWorldScale3D(FVector::OneVector);
        FilmSurface->SetWorldLocation(Television->GetComponentLocation()-FVector(1.,0,0));
        constexpr double HalfWidth = 60.8, HalfHeight = 34.2;
        FilmSurface->CreateMeshSection_LinearColor(0,{{0,-HalfWidth,HalfHeight},{0,HalfWidth,HalfHeight},
            {0,HalfWidth,-HalfHeight},{0,-HalfWidth,-HalfHeight}}, {0,2,1,0,3,2}, {}, {{0,0},{1,0},{1,1},{0,1}}, {}, {}, false);
        auto* DisplayMaterial = UMaterialInstanceDynamic::Create(Base, FilmSurface);
        DisplayMaterial->SetTextureParameterValue(TEXT("MediaTexture"), HomeFilmTexture);
        FilmSurface->SetMaterial(0,DisplayMaterial);
    }
    if (HomeFilmAudio && HomeFilmAudio->GetAttachParent() != Television)
        HomeFilmAudio->AttachToComponent(Television, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
    if (FilmSurface)
    {
        if (FilmSurface->GetAttachParent() != Television)
            FilmSurface->AttachToComponent(Television, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
        FilmSurface->SetWorldScale3D(FVector::OneVector);
        FilmSurface->SetWorldLocation(Television->GetComponentLocation() - FVector(1., 0., 0.));
    }
    FilmSurface->SetVisibility(true);
    PlayingFilm = Film;
    FilmBookmarkMs = 0;
    if (const auto* Profile = RiverfrontLife::Load(ProfileSlot))
        FilmBookmarkMs = Profile->FilmBookmarks.FindRef(FName(HomeFilms[Film].Key));
    FilmOpenedAt = GetWorld()->GetTimeSeconds();
    FilmWatchStart = 0.;
    bFilmStarted = bPartnerAskedToSwitch = bFilmPausedForMenu = false;
    auto* Source = NewObject<UFileMediaSource>(HomeFilmPlayer);
    Source->SetFilePath(File);
    if (!HomeFilmPlayer->OpenSource(Source))
    {
        StopHomeFilm(false);
        Notice(TEXT("The television could not open this film."));
        return;
    }
    GetWorldTimerManager().SetTimer(HomeSceneTimer, this, &ARiverfrontPlayerController::TickHomeFilm, .22f, true);
}

void ARiverfrontPlayerController::TickHomeFilm()
{
    if (HomeScene != EHomeScene::Film || !HomeFilmPlayer) return;
    const double Now = GetWorld()->GetTimeSeconds();
    if (!bFilmStarted)
    {
        if (!HomeFilmPlayer->IsReady())
        {
            if (Now - FilmOpenedAt < 7.) return;
            StopHomeFilm(false);
            Notice(TEXT("The television could not start the film."));
            return;
        }
        if (FilmBookmarkMs > 0) HomeFilmPlayer->Seek(FTimespan::FromMilliseconds(FilmBookmarkMs));
        FilmWatchStart = Now;
        bFilmStarted = true;
    }
    if (bPartnerAskedToSwitch || !HomeFilmPlayer->IsPlaying() || Now - FilmWatchStart < 8.) return;
    if (auto* Person = ScenePartner.Get())
    {
        // Mira likes mysteries. Arjun prefers the river documentary.
        const bool bPrefersMystery = Person->GetAvatarGender() == ERiverfrontGender::Female;
        if (bPrefersMystery != (PlayingFilm == 1))
        {
            bPartnerAskedToSwitch = true;
            Person->LookAsideWhileSeated(-39.f);
            Notice(FString(Person->PartnerName()) + TEXT(" · Want to put something else on?"));
        }
    }
}

void ARiverfrontPlayerController::StopHomeFilm(bool bKeepBookmark, bool bHeadToWardrobe)
{
    if (HomeScene != EHomeScene::Film) return;
    CloseHomeFilmSource(bKeepBookmark);
    if (Screen==EScreen::Life && !GetWorld()->bIsTearingDown) ResumeDrive();
    bWardrobeAfterFilm=bHeadToWardrobe;
    RiseFromFurniture();
}

void ARiverfrontPlayerController::CloseHomeFilmSource(bool bKeepBookmark)
{
    FText Error;
    GetWorldTimerManager().ClearTimer(HomeSceneTimer);
    if (HomeFilmPlayer && HasHomeFilm(PlayingFilm))
    {
        if (bFilmStarted)
        {
            const int32 Ms = bKeepBookmark ? FMath::RoundToInt(HomeFilmPlayer->GetTime().GetTotalMilliseconds()) : 0;
            Error = RiverfrontLife::SaveFilmBookmark(ProfileSlot, FName(HomeFilms[PlayingFilm].Key), Ms);
        }
        HomeFilmPlayer->Close();
    }
    if (FilmSurface) FilmSurface->SetVisibility(false);
    PlayingFilm = INDEX_NONE;
    bFilmPausedForMenu = false;
    if (!Error.IsEmpty()) Notice(Error.ToString());
}

void ARiverfrontPlayerController::FinishHomeFilm()
{
    if (HomeScene != EHomeScene::Film) return;
    const bool bTogether = !bPartnerLeftFilm && ScenePartner.IsValid();
    StopHomeFilm(false);
    if (bTogether) RecordPartnerActivity(TEXT("Finished a film together"));
    else Notice(TEXT("The film has finished"));
}
