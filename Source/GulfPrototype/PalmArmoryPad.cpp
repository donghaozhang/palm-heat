#include "PalmArmory.h"

#include "GulfCharacter.h"
#include "PalmModel.h"
#include "PalmSound.h"
#include "PalmText.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"

void FPalmArmory::StandPad(AActor& Owner, TConstArrayView<UMaterialInterface*> Skins, FVector At)
{
    using Ink = EPalmInk;
    // A weighted foot and a separate flexible post. The body, scoring
    // surface and collision rotate together about the rubber pivot.
    auto Mount = [&](FPalmModel& M, const FTransform& Pose, TConstArrayView<FBox> Boxes)
        -> UStaticMeshComponent*
    {
        UStaticMesh* Mesh=FPalmCast::Of(M).Mesh(&Owner,Skins,Boxes);
        if (!Mesh) return nullptr;
        auto* P=NewObject<UStaticMeshComponent>(&Owner,NAME_None,RF_Transient);
        Owner.AddInstanceComponent(P);
        P->SetMobility(EComponentMobility::Movable);
        P->SetupAttachment(Owner.GetRootComponent());
        P->SetStaticMesh(Mesh);
        P->SetRelativeTransform(Pose.GetRelativeTransform(Owner.GetActorTransform()));
        P->SetCollisionProfileName(TEXT("BlockAllDynamic"));
        P->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        P->SetGenerateOverlapEvents(false);
        P->SetCanEverAffectNavigation(false);
        P->SetCastShadow(true);
        P->SetReceivesDecals(false);
        P->SetVisibleInRayTracing(false);
        P->bAffectDistanceFieldLighting=false;
        P->bAffectDynamicIndirectLighting=false;
        P->RegisterComponent();
        return P;
    };
    FPalmModel Foot;
    Foot.bInside=false;
    const FVector2f Tyre[]={{39,-16},{39,10},{36,15},{26,19},{14,20},{9,28},{0,28}};
    Foot.Lathe(FVector::ZeroVector,Tyre,32,Ink::Coal);
    const FVector2f Pinstripe[]={{39.3f,7},{39.3f,9}};
    Foot.Lathe(FVector::ZeroVector,Pinstripe,32,Ink::Mint);
    for (int32 I=0; I<12; ++I)
    {
        const double A=UE_DOUBLE_TWO_PI*I/12.;
        Foot.Blob({26.*FMath::Cos(A),19.,26.*FMath::Sin(A)},{1.5,1.1,1.5},6,3,Ink::Steel);
    }
    const FBox FootShape[]={FBox::BuildAABB(FVector(0,0,7),FVector(32,32,16))};
    if (!Mount(Foot,FTransform(Frame.GetRotation(),At),FootShape)) return;

    FPalmModel M;
    M.bInside=false;
    M.Pipe({0,0,0},{0,51,0},7.,Ink::Coal,1.f,16);
    for (int32 I=0; I<7; ++I)
        M.Pipe({0,4.+I*4.,0},{0,6.4+I*4.,0},9.,Ink::Slate,1.f,16);
    const FVector2f Cover[]={{0,32},{20,32},{26,37},{27,42},{27,125},{25,131},{19,135},{0,135}};
    M.Lathe(FVector::ZeroVector,Cover,36,Ink::Wine,1.31f,.13f);
    const FVector2f Sleeve[]={{27.2f,48},{27.2f,119}};
    M.Lathe(FVector::ZeroVector,Sleeve,36,Ink::Red,1.12f,.12f);
    for (float H : {43.f,122.f})
    {
        const FVector2f Stripe[]={{27.3f,H},{27.3f,H+2.f}};
        M.Lathe(FVector::ZeroVector,Stripe,36,Ink::Cream);
    }
    for (int32 Side=0; Side<4; ++Side)
    {
        M.Yaw=90.*Side;
        for (const double Radius : {8.,17.})
        {
            auto Ring=[&](int32 I)
            {
                const double A=UE_DOUBLE_TWO_PI*I/28.;
                const double X=Radius*FMath::Sin(A);
                return FVector(X,94.+Radius*FMath::Cos(A),FMath::Sqrt(27.54*27.54-X*X));
            };
            for (int32 I=0; I<28; ++I) M.Pipe(Ring(I),Ring(I+1),1.16,Ink::Cream,1.19f,6);
        }
        M.Blob({0,94,27.3},{3,3,1},10,4,Ink::Yellow);
        // A stitched N echoes the key on the shop counter.
        M.Pipe({-5,55,27},{-5,68,27},1.,Ink::Cream);
        M.Pipe({-5,68,27},{5,55,27},1.,Ink::Cream);
        M.Pipe({5,55,27},{5,68,27},1.,Ink::Cream);
    }
    const FBox BagShape[]={FBox::BuildAABB(FVector(0,0,84),FVector(26,26,51)),
                           FBox::BuildAABB(FVector(0,0,17),FVector(8,8,17))};
    PadRest=FTransform(Frame.GetRotation(),At+FVector(0,0,25));
    Pad=Mount(M,PadRest,BagShape);
    UE_LOG(LogTemp,Display,TEXT("PALM_BEAN pad=%d foot=%s"),Pad.IsValid(),*At.ToCompactString());
}

bool FPalmArmory::BumpPad(AGulfCharacter& Hero, const FHitResult& Hit, double Now)
{
    if (!Pad.IsValid() || Hit.GetComponent()!=Pad.Get()) return false;
    const FVector Away=(PadRest.GetLocation()-Hero.GetActorLocation()).GetSafeNormal2D();
    PadAxis=Away.IsNearlyZero() ? FVector::RightVector : (FVector::UpVector ^ Away);
    Tapped=Now;
    ++PadHits;
    UPalmSound::Play(&Hero,TEXT("punch_hit"),Hit.ImpactPoint,.71f,1.28f);
    Hero.Feedback(FString::Printf(TEXT("%s  %d"),PalmText::Chinese() ? TEXT("豆橛子   ·   击中沙袋") : TEXT("Yardlong   /   Pad hits"),PadHits),1.05f);
    UE_LOG(LogTemp,Display,TEXT("PALM_BEAN pad_hit=%d t=%.3f at=%s"),PadHits,Now,*Hit.ImpactPoint.ToCompactString());
    return true;
}

void FPalmArmory::EasePad(double Now)
{
    if (Tapped<0. || !Pad.IsValid()) return;
    const double T=FMath::Max(0.,Now-Tapped);
    const double Bend=.39*FMath::Sin(16.5*T)*FMath::Exp(-4.8*T);
    if (T>=1.25)
    {
        Pad->SetWorldTransform(PadRest);
        Tapped=-1.;
        UE_LOG(LogTemp,Display,TEXT("PALM_BEAN pad_home=%d"),PadHits);
        return;
    }
    Pad->SetWorldRotation(FQuat(PadAxis,Bend)*PadRest.GetRotation());
}
