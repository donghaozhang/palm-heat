#include "PalmBean.h"

#include "GulfCharacter.h"
#include "PalmModel.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Math/RotationMatrix.h"
#include "MeshDescription.h"

namespace PalmPods
{
using Ink = EPalmInk;
constexpr double Span = FPalmBeanGrip::Link;

// Continuous coordinates in the modeller's right, up, out convention.
// A single bunch has six irregular pods. They are bound at the wrist, then
// spread into different arcs with a faint ridge over each row of seeds.
struct FPod
{
    double Width, Depth, Splay, Curve, End, Phase;
    Ink Shade;
};
constexpr FPod Crop[] =
{
    {-1.88,-.61,-6.3, 2.9,82.7, .4, Ink::Green},
    {  .12,-1.9,  .8,-3.1,74.2,2.2, Ink::Leaf},
    { 1.79,-.87, 5.2, 1.4,87.6,1.1, Ink::Green},
    { 1.62,1.06, 2.3, 3.6,77.1,3.6, Ink::Lime},
    {-.20, 1.89,-2.4,-.5,85.0,5.4, Ink::Leaf},
    {-1.91, .95,-4.1,-3.1,71.6,4.5, Ink::Green}
};

FVector Centre(const FPod& Pod, double S, double Base)
{
    const double U = FMath::Clamp((S-12.) / (Pod.End-12.), 0., 1.);
    const double Wave = FMath::Sin(Pod.Phase + S * .115);
    const double Bow = U * U;
    return {Pod.Width + Pod.Splay * (.45*U+.55*Bow) + Wave*(.09+1.2*U),
            S - Base, Pod.Depth + Pod.Curve*U + U*FMath::Cos(.16*S+Pod.Phase) - 1.7*Bow};
}

void PodPiece(FPalmModel& M, const FPod& Pod, double Base)
{
    constexpr int32 Sides = 8;
    const double From = Base < 1. ? -10. - Pod.Phase*.6 : Base - .67;
    const double Until = FMath::Min(Pod.End, Base+Span+.67);
    if (Until <= From) return;
    const int32 Count = FMath::Max(2, FMath::CeilToInt((Until-From) / 1.3));
    auto At = [&](double S, int32 Face)
    {
        const double Tip = FMath::Clamp((Pod.End-S)/6.,0.,1.);
        const double Radius = (.91 + .079*FMath::Cos(1.35*S+Pod.Phase))*(.13+.87*Tip);
        const double A = UE_DOUBLE_TWO_PI*Face/Sides+.22*Pod.Phase;
        return Centre(Pod,S,Base) + FVector(FMath::Cos(A)*Radius,0.,FMath::Sin(A)*Radius*.91);
    };
    for (int32 J=0; J<Count; ++J)
    {
        const double A=FMath::Lerp(From,Until,double(J)/Count);
        const double B=FMath::Lerp(From,Until,double(J+1)/Count);
        for (int32 I=0; I<Sides; ++I)
        {
            const float Light = I == 1 ? 1.30f : I == 5 ? .68f : 1.04f;
            M.Quad(At(B,I),At(B,I+1),At(A,I+1),At(A,I),Pod.Shade,Light);
        }
    }
    if (Base < 1.)
    {
        const FVector Root = Centre(Pod,From,Base);
        M.Blob(Root,{.95,.53,.88},7,4,Ink::Olive);
        M.Pipe(Root,Root+FVector(.2,-1.84,.1),.32,Ink::LeafDark,1.f,6);
    }
    if (Until >= Pod.End)
    {
        const FVector Tip = Centre(Pod,Until,Base);
        M.Pipe(Tip,Tip+FVector(.28,.71,.08),.12,Ink::Lime,.83f,5);
    }
}

void Ties(FPalmModel& M)
{
    // Red cotton binding with two loops, a central knot and loose tails.
    for (const double Start : {-7.8,6.1})
    {
        for (int32 I=0; I<4; ++I)
        {
            auto Thread = [&](int32 J)
            {
                const double A=UE_DOUBLE_TWO_PI*J/16.;
                return FVector(2.96*FMath::Cos(A),Start+.86*I+.29*FMath::Sin(2.*A),2.96*FMath::Sin(A));
            };
            for (int32 J=0; J<16; ++J)
                M.Pipe(Thread(J),Thread(J+1),.55,I==2?Ink::Coral:Ink::Red,1.25f,5);
        }
    }
    M.Blob({0,7.7,3.12},{1.65,1.64,1.15},9,5,Ink::Red,1.31f);
    for (double Sign : {-1.,1.})
    {
        auto Bow = [Sign](int32 J)
        {
            const double A=UE_DOUBLE_TWO_PI*J/14.;
            return FVector(Sign*(3.1-3.1*FMath::Cos(A)),7.75+2.2*FMath::Sin(A),3.05+.35*FMath::Sin(A*2.));
        };
        for (int32 I=0; I<14; ++I) M.Pipe(Bow(I),Bow(I+1),.68,Ink::Red,1.38f,6);
        M.Pipe({0,7.8,3.35},{Sign*3.5,3.8,4.45},.73,Ink::Coral,1.19f,6);
        M.Pipe({Sign*3.5,3.8,4.45},{Sign*5.7,2.45+Sign,4.15},.68,Ink::Red,1.24f,6);
    }
}

UStaticMeshComponent* Part(AActor& Owner, UStaticMesh& Mesh, bool bMoving, const FTransform& Pose)
{
    auto* P = NewObject<UStaticMeshComponent>(&Owner, NAME_None, RF_Transient);
    Owner.AddInstanceComponent(P);
    P->SetMobility(EComponentMobility::Movable);
    P->SetupAttachment(Owner.GetRootComponent());
    P->SetStaticMesh(&Mesh);
    P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    P->SetGenerateOverlapEvents(false);
    P->SetCanEverAffectNavigation(false);
    P->SetReceivesDecals(false);
    P->SetCastShadow(true);
    P->SetVisibleInRayTracing(false);
    P->bAffectDistanceFieldLighting = false;
    P->bAffectDynamicIndirectLighting = false;
    if (bMoving)
    {
        P->SetAbsolute(true,true,true);
        P->SetVisibility(false);
    }
    else P->SetCachedMaxDrawDistance(2550.f);
    P->SetRelativeTransform(bMoving ? Pose : Pose.GetRelativeTransform(Owner.GetRootComponent()->GetComponentTransform()));
    P->RegisterComponent();
    return P;
}

void Remove(FPalmBeanGrip::FParts& Parts)
{
    for (const auto& Ref : Parts)
        if (auto* P=Ref.Get())
        {
            if (auto* Owner=P->GetOwner()) Owner->RemoveInstanceComponent(P);
            P->DestroyComponent();
        }
    Parts.Reset();
}
}

bool FPalmBeanGrip::Display(AActor& Owner, TConstArrayView<UMaterialInterface*> Skins, const FTransform& Root, FParts& Rack)
{
    if (!Owner.GetRootComponent() || !Rack.IsEmpty()) return false;
    for (int32 I=0; I<Links; ++I)
    {
        FPalmModel M;
        M.bInside = false;
        for (const auto& Pod : PalmPods::Crop) PalmPods::PodPiece(M,Pod,I*Link);
        if (I==0) PalmPods::Ties(M);
        UStaticMesh* Mesh=FPalmCast::Of(M).Mesh(&Owner,Skins);
        if (!Mesh) { PalmPods::Remove(Rack); return false; }
        const FTransform Pose=FTransform(FVector(0.,0.,I*Link))*Root;
        Rack.Add(PalmPods::Part(Owner,*Mesh,false,Pose));
    }
    return true;
}

TSharedPtr<FPalmBeanGrip> FPalmBeanGrip::Take(AGulfCharacter& Hero, USceneComponent& Camera, const FParts& Rack)
{
    if (Rack.Num()!=Links || !Hero.GetMesh() || !Hero.GetRootComponent()) return {};
    for (const auto& Ref : Rack)
        if (!Ref.IsValid() || !Ref->GetStaticMesh()) return {};

    auto Grip=MakeShared<FPalmBeanGrip>();
    Grip->Carrier=&Hero;
    Grip->View=&Camera;
    for (const auto& Ref : Rack)
        Grip->Parts.Add(PalmPods::Part(Hero,*Ref->GetStaticMesh(),true,Hero.GetActorTransform()));

    // Sample the animated wrist after movement, so the bean and the fist
    // are from the same skeleton pose even when the camera cuts.
    Grip->AfterTick=FWorldDelegates::OnWorldPostActorTick.AddSP(Grip,&FPalmBeanGrip::Pose);
    Grip->Pose(Hero.GetWorld(),LEVELTICK_All,.0f);
    return Grip;
}

void FPalmBeanGrip::Store()
{
    if (AfterTick.IsValid()) FWorldDelegates::OnWorldPostActorTick.Remove(AfterTick);
    AfterTick.Reset();
    PalmPods::Remove(Parts);
    Carrier.Reset();
    View.Reset();
}

void FPalmBeanGrip::Swing(double Now)
{
    SwingAt=Now;
}

void FPalmBeanGrip::Pose(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
    AGulfCharacter* Hero=Carrier.Get();
    if (!Hero || Hero->GetWorld()!=World || !World || Parts.Num()!=Links) return;
    USkeletalMeshComponent* Body=Hero->GetMesh();
    USceneComponent* Lens=View.Get();
    const bool bVisible=Body && !Hero->IsDead() && Hero->IsPlayerControlled() && !Hero->IsHidden()
        && !Hero->IsSwimmingNow() && !Hero->IsParachuteOpen() && !Hero->IsBoardWalking();
    if (!bVisible)
    {
        for (const auto& P:Parts) if (P.IsValid()) P->SetVisibility(false);
        bFresh=true;
        return;
    }
    const bool First=Hero->IsFirstPerson() && Lens;
    const double Now=World->GetTimeSeconds();
    const double Since=Now-SwingAt;
    const FVector Forward=First ? Lens->GetForwardVector() : Hero->GetActorForwardVector();
    const FVector Right=First ? Lens->GetRightVector() : Hero->GetActorRightVector();
    const FVector Up=First ? Lens->GetUpVector() : FVector::UpVector;
    const double Scale=First ? .55 : 1.;
    const double Extend=FMath::SmoothStep(.105,.30,Since)-FMath::SmoothStep(.36,.67,Since);
    const FTransform Hand=Body->GetSocketTransform(TEXT("hand_r"));
    const FVector Wrist=First ? Lens->GetComponentLocation() + Forward*(34.+16.*Extend)
            + Right*(15.-11.*Extend) + Up*(-13.+8.*Extend)
        : Hand.TransformPosition(FVector(-8.5,2.6,-.3));
    const double Dt=FMath::Clamp(double(DeltaSeconds),.001,.08);
    if (bFresh || First!=bFirst || FVector::DistSquared(LastWrist,Wrist)>FMath::Square(65.))
        Drift=FVector::ZeroVector;
    else
    {
        const FVector Velocity=(Wrist-LastWrist)/Dt-Hero->GetVelocity();
        Drift=FMath::Lerp(Drift,Velocity.GetClampedToMaxSize(460.),1.-FMath::Exp(-11.*Dt));
    }
    LastWrist=Wrist; bFresh=false; bFirst=First;
    const double Sway=FMath::Sin(3.3*Now)*1.65;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmBeanTip),false,Hero);
    FVector Pivot=Wrist;
    FVector Previous=Forward;
    bool bFree=true;
    // An impulse travels outwards along the bundle. Keep the grip rigid,
    // let the free ends droop and rebound. Stop the visible chain at walls.
    for (int32 I=0; I<Links; ++I)
    {
        UStaticMeshComponent* Part=Parts[I].Get();
        if (!Part) return;
        if (!bFree) { Part->SetVisibility(false); continue; }

        const double End=double(I)/(Links-1);
        const double T=Since-.071*End;
        const double Raise=FMath::SmoothStep(0.,.125,T);
        const double Snap=FMath::SmoothStep(.115,.266,T);
        const double Settle=FMath::SmoothStep(.325,.663,T);
        const double Tail=FMath::Max(T-.304,0.);
        const double Spring=FMath::Sin(23.*Tail)*FMath::Exp(-7.9*Tail);
        const double Yaw=(First ? -9. : 23.)*(1.-Raise+Settle) + 52.*(Raise-Snap)
            - 11.*(Snap-Settle) - 13.*Spring + Sway*End;
        const double Droop=First ? 19.-20.*End : 12.-39.*End;
        const double Pitch=(Droop+Sway)*(1.-Raise+Settle)+46.*(Raise-Snap)
            + 3.*(Snap-Settle) - (13.+End*11.)*Spring;
        const double A=FMath::DegreesToRadians(Yaw), E=FMath::DegreesToRadians(Pitch);
        FVector Axis=(Forward*FMath::Cos(A)+Right*FMath::Sin(A))*FMath::Cos(E)+Up*FMath::Sin(E);
        Axis=(Axis-Drift*(End*.00061*(1.-Extend))).GetSafeNormal();
        if (I>0)
        {
            const double Angle=FMath::Acos(FMath::Clamp(Previous|Axis,-1.,1.));
            if (Angle>.133) Axis=FMath::Lerp(Previous,Axis,.133/Angle).GetSafeNormal();
        }
        Previous=Axis;
        double Travel=Link*Scale;
        FHitResult Block;
        if (World->SweepSingleByChannel(Block,Pivot,Pivot+Axis*Travel,FQuat::Identity,ECC_Visibility,
            FCollisionShape::MakeSphere(float((4.6+End*5.8)*Scale)),Query))
        {
            Travel=FMath::Max(0.,double(Block.Distance)-.55);
            bFree=false;
        }
        const bool Show=Travel>=.8;
        if (Show)
        {
            // X is the broad face of the bundle. The knot faces the camera
            // in first person and faces out when worn on the right hand.
            const FVector Radial=First ? -Up : -Up+Right*.35;
            FQuat Rotation=FRotationMatrix::MakeFromZX(Axis,Radial).ToQuat();
            Part->SetWorldTransform(FTransform(Rotation,Pivot,FVector(Scale,Scale,Travel/Link)),
                                    false,nullptr,ETeleportType::TeleportPhysics);
        }
        Part->SetVisibility(Show);
        Pivot+=Axis*Travel;
    }
}
