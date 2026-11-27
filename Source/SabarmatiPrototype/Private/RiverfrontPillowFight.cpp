#include "RiverfrontPlayerController.h"
#include "RiverfrontCharacter.h"
#include "RiverfrontPartner.h"
#include "Camera/CameraActor.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Sound/SoundWaveProcedural.h"

namespace
{
// Two softly crowned panels meet at a pinched, piped edge. Dimensions are in centimetres.
UProceduralMeshComponent* MakePillow(ACameraActor& Owner, FLinearColor Cloth)
{
    auto* Mesh = NewObject<UProceduralMeshComponent>(&Owner);
    Owner.AddInstanceComponent(Mesh);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetCanEverAffectNavigation(false);
    constexpr int32 Cells=12, Stride=Cells+1, Panel=Stride*Stride;
    TArray<FVector> Points, Normals;
    TArray<FVector2D> UV;
    TArray<int32> Triangles;
    for (int32 Side=0; Side<2; ++Side)
    {
        const double Sign=Side==0 ? 1. : -1.;
        for (int32 Row=0; Row<=Cells; ++Row)
            for (int32 Col=0; Col<=Cells; ++Col)
            {
                const double U=2.*Col/Cells-1., V=2.*Row/Cells-1.;
                const double Crown=FMath::Max(0.,(1.-U*U)*(1.-V*V));
                Points.Add(FVector(23.*U*(1.-.09*V*V),16.*V*(1.-.10*U*U),
                    Sign*(.65+7.4*FMath::Sqrt(Crown))+.65*U*V));
                UV.Add({(U+1.)*.5,(V+1.)*.5});
                if (Col==Cells || Row==Cells) continue;
                const int32 A=Side*Panel+Row*Stride+Col, B=A+1, C=A+Stride, E=C+1;
                if (Side==0) Triangles.Append({A,C,B,B,C,E});
                else Triangles.Append({A,B,C,B,E,C});
            }
    }
    const auto Seam = [&](int32 A,int32 B)
    {
        Triangles.Append({A,B,B+Panel,A,B+Panel,A+Panel});
    };
    for (int32 I=0; I<Cells; ++I)
    {
        Seam(I,I+1); Seam(Cells*Stride+I+1,Cells*Stride+I);
        Seam((I+1)*Stride,I*Stride); Seam(I*Stride+Cells,(I+1)*Stride+Cells);
    }
    Normals.Init(FVector::ZeroVector,Points.Num());
    for (int32 I=0; I<Triangles.Num(); I+=3)
    {
        const int32 A=Triangles[I], B=Triangles[I+1], C=Triangles[I+2];
        const FVector Normal=FVector::CrossProduct(Points[C]-Points[A],Points[B]-Points[A]);
        Normals[A]+=Normal; Normals[B]+=Normal; Normals[C]+=Normal;
    }
    for (FVector& N: Normals) N.Normalize();
    Mesh->CreateMeshSection_LinearColor(0,Points,Triangles,Normals,UV,{}, {},false);
    if (auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Sabarmati/Riverfront/M_DistrictCanvas")))
    {
        auto* Fabric=UMaterialInstanceDynamic::Create(Base,Mesh);
        Fabric->SetVectorParameterValue(TEXT("Color"),Cloth);
        Mesh->SetMaterial(0,Fabric);
    }
    Mesh->RegisterComponent();
    return Mesh;
}

void PlayCushionSound(UWorld& World, FVector Point, bool bContact)
{
    constexpr int32 Rate=22050, Count=4400;
    TArray<int16> Samples;
    Samples.SetNumUninitialized(Count);
    FRandomStream Noise(FMath::Rand());
    float Filtered=0.f;
    for (int32 I=0; I<Count; ++I)
    {
        const float T=float(I)/Rate;
        Filtered=FMath::Lerp(Filtered,Noise.FRandRange(-1.f,1.f),bContact?.16f:.30f);
        const float Envelope=FMath::Min(T/.009f,1.f)*FMath::Exp(-T*(bContact?28.f:21.f));
        const float Thud=bContact ? .22f*FMath::Sin(2.f*PI*(97.f*T-105.f*T*T)) : 0.f;
        Samples[I]=int16(28000.f*Envelope*(Filtered*.65f+Thud));
    }
    auto* Wave=NewObject<USoundWaveProcedural>();
    Wave->SetSampleRate(Rate); Wave->NumChannels=1;
    Wave->QueueAudio(reinterpret_cast<const uint8*>(Samples.GetData()),Samples.Num()*sizeof(int16));
    if (auto* Audio=UGameplayStatics::SpawnSoundAtLocation(&World,Wave,Point))
        Audio->FadeOut(.21f,0.f);
}
}

void ARiverfrontPlayerController::BeginPillowFight()
{
    auto* Camera=HomeSceneCamera.Get();
    if (!Camera) { EndHomeScene(); return; }
    Pillows[0]=MakePillow(*Camera,FLinearColor(.13,.26,.38));
    Pillows[1]=MakePillow(*Camera,FLinearColor(.69,.44,.24));
    PillowRound=PillowDodges=0;
    DodgeStart=-10.;
    PillowBeat=EPillowBeat::Ready;
    UpdatePillowFight(GetWorld()->GetTimeSeconds());
    Notice(FString(ScenePartner->PartnerName())+TEXT(" · Three rounds? You go first."));
}

bool ARiverfrontPlayerController::PillowDodge()
{
    if (HomeScene!=EHomeScene::PillowFight) return false;
    const double Now=GetWorld()->GetTimeSeconds();
    if (Now-DodgeStart>.78 && (PillowBeat==EPillowBeat::Reply || PillowBeat==EPillowBeat::Tease))
        DodgeStart=Now;
    return true;
}

void ARiverfrontPlayerController::UpdatePillowFight(double Now)
{
    const double Age=Now-BedBeatStart;
    double Swing=0., Reply=0., Wind=0., Flinch=0.;
    const double Dodge=FMath::SmoothStep(0.,.13,Now-DodgeStart)*(1.-FMath::SmoothStep(.41,.65,Now-DodgeStart));
    const auto Next=[&](EPillowBeat Beat) { PillowBeat=Beat; BedBeatStart=Now; };
    if (PillowBeat==EPillowBeat::Swing)
    {
        Wind=FMath::Sin(PI*FMath::Clamp(Age/.25,0.,1.));
        Swing=FMath::SmoothStep(.22,.46,Age)*(1.-FMath::SmoothStep(.48,.84,Age));
        Flinch=FMath::SmoothStep(.39,.50,Age)*(1.-FMath::SmoothStep(.52,.82,Age));
        if (Age>=.42 && !bReplyLanded)
        {
            bReplyLanded=true;
            PlayCushionSound(*GetWorld(),ScenePartner->BedBone(TEXT("Shoulderl")),true);
        }
        if (Age>=.91)
        {
            bReplyLanded=false;
            Next(PillowRound==1 ? EPillowBeat::Tease : EPillowBeat::Reply);
            Notice(PillowRound==1 ? TEXT("Watch the pillow…") : TEXT("Here it comes · Dodge"));
        }
    }
    else if (PillowBeat==EPillowBeat::Tease)
    {
        Reply=.48*FMath::Sin(PI*FMath::Clamp(Age/.60,0.,1.));
        if (Age>=.72) { Next(EPillowBeat::Reply); Notice(TEXT("A feint! Now dodge")); }
    }
    else if (PillowBeat==EPillowBeat::Reply)
    {
        Reply=FMath::SmoothStep(.42,.73,Age)*(1.-FMath::SmoothStep(.80,1.18,Age));
        if (Age>=.71 && !bReplyLanded)
        {
            // Evaluate at the instant of contact even if a slow frame crosses the window.
            const double Lead=BedBeatStart+.71-DodgeStart;
            const bool bDodged=Lead>=.05 && Lead<=.55;
            if (bDodged) ++PillowDodges;
            bReplyLanded=true;
            PlayCushionSound(*GetWorld(),SceneWalker->BedBone(TEXT("Shoulderr")),!bDodged);
            Notice(bDodged ? TEXT("Missed you!") : TEXT("A soft tap on the shoulder"));
        }
        if (Age>=1.25)
        {
            ++PillowRound;
            bReplyLanded=false;
            Next(EPillowBeat::Rest);
        }
    }
    else if (PillowBeat==EPillowBeat::Rest && Age>=.60)
    {
        if (PillowRound==3)
        {
            EndHomeScene();
            RecordPartnerActivity(FString::Printf(TEXT("Truce · %d of 3 returns dodged"),PillowDodges));
            return;
        }
        Next(EPillowBeat::Ready);
        Notice(FString::Printf(TEXT("Round %d of 3 · Your turn"),PillowRound+1));
    }

    const double Bob=.65*FMath::Sin(Now*3.);
    for (int32 I=0; I<2; ++I)
    {
        auto* Person=I ? static_cast<ARiverfrontCharacter*>(ScenePartner.Get()) : SceneWalker.Get();
        const double Sign=I ? -1. : 1.;
        const double Hit=I ? Reply : Swing, Duck=I ? Flinch*.37 : Dodge;
        const FVector Hand(15.+40.*Hit-14.*(I?0.:Wind),Sign*(19.-10.*Hit),43.+8.*Hit+17.*(I?0.:Wind)+Bob);
        const FVector Free(21.,-Sign*19.,27.+Duck*23.);
        Person->PoseBedActivity(I?Hand:Free,I?Free:Hand,
            FRotator(13.*Duck-12.*Hit,Sign*(15.*Hit-9.*Wind),-Sign*Duck*25.),Sign*(12.*Hit+6.*Duck));
        if (auto* Pillow=Pillows[I].Get())
        {
            const FVector Palm=Person->BedBone(I?TEXT("Handl"):TEXT("Handr"));
            const double Yaw=I?-159.:-21.;
            const FRotator Angle(16.+Hit*36.,Yaw+Sign*(Hit*49.-25.),Sign*(12.+Duck*15.));
            Pillow->SetWorldLocationAndRotation(Palm+Angle.RotateVector(FVector(10,0,1)),Angle);
            Pillow->SetWorldScale3D(FVector(1.,1.,1.-.23*Hit));
        }
    }
}
