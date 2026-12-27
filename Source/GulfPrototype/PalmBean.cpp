#include "PalmBean.h"

#include "GulfCharacter.h"
#include "PalmModel.h"
#include "PalmArmory.h"
#include "PalmRiftTank.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/PlayerController.h"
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

// The six tips spread beyond the nominal centreline. Keep a small cloud of
// just the unique positions used by the rack. No world objects or mesh reads
// on the render thread. The rack and the swing are both built on the game thread.
constexpr int32 Pieces = FPalmBeanGrip::Links;
static TArray<FVector3f> Shell[Pieces];

static void Remember(int32 I, const FPalmModel& Model)
{
    if (!Shell[I].IsEmpty()) return;
    TSet<FVector3f> Found;
    for (const FPalmFace& Face : Model.Faces)
        for (const FVector3f& V : Face.P) Found.Add(V);
    Shell[I]=Found.Array();
}

static double Reach(int32 I, const FQuat& Rotation, double Scale, const FVector& In)
{
    FVector Local = Rotation.UnrotateVector(In);
    Local.Z *= Scale;
    double Most = -100.;
    for (const auto& V : Shell[I]) Most=FMath::Max(Most,Local|FVector(V));
    return Most;
}

// An inextensible bunch buckles between the fist and a rigid plate. A
// circular arc with equal turns has chord L*sin(N*a/2)/sin(a/2). Solve
// for the turn, keeping the cross-section parallel during the bend. A
// small amount of longitudinal compression handles a very short reach.
struct FPress
{
    FQuat Turn[Pieces];
    double Weight = 0., Length = Span;
    static double Chord(double Step)
    {
        return Step<1.e-7 ? Pieces*Span : Span*FMath::Sin(Pieces*.5*Step)/FMath::Sin(.5*Step);
    }

    bool Fit(const FVector& To, const FVector& In, const FVector& Lift)
    {
        const double D = To.Size();
        // The grab rail sits up to 12 cm ahead of the lower plate. Let
        // the loaded tips gather a little more underneath that ledge,
        // without relaxing the approach test on ordinary panels.
        const double Shortest = Lift.Z<0. ? 37. : 47.;
        if (D<Shortest || D>Pieces*Span+4.) return false;
        const FVector Along=To/D;
        const double Approach=Along|In;
        if (Approach<.20) return false;
        double Lo=0., Hi=.429;
        for (int32 K=0; K<17; ++K)
        {
            const double M=(Lo+Hi)*.5;
            if (Chord(M)>D) Lo=M;
            else Hi=M;
        }
        const double Step=(Lo+Hi)*.5;
        Length=Span*FMath::Min(1.,D/Chord(Step));
        FVector Bow=FVector::VectorPlaneProject(Lift,Along).GetSafeNormal();
        if (Bow.IsNearlyZero()) return false;
        // At an oblique hit keep the last link pointing into the plane.
        // The tip can slide along the armour but never curl back from inside.
        const double Limit=.90*Approach/FMath::Max(.001,FMath::Tan(.5*(Pieces-1)*Step));
        if ((Bow|In)>Limit)
        {
            const FVector Side=FVector::VectorPlaneProject(In,Along);
            const double W=Side.Size();
            if (W<.0001) return false;
            const FVector U=Side/W;
            FVector V=FVector::CrossProduct(Along,U);
            if ((V|Bow)<0.) V=-V;
            const double T=FMath::Clamp(Limit/W,0.,1.);
            Bow=U*T+V*FMath::Sqrt(1.-T*T);
        }
        for (int32 I=0; I<Pieces; ++I)
        {
            const double A=(.5*(Pieces-1)-I)*Step;
            const double C=FMath::Cos(A), S=FMath::Sin(A);
            Turn[I]=FRotationMatrix::MakeFromZX(Along*C+Bow*S,Along*S-Bow*C).ToQuat();
        }
        return true;
    }

    void Plant(const FVector& To, const FVector& In, const FVector& Lift, double Blend)
    {
        // Account for the splayed ends and knot on the actual cooked shape.
        // The broad-phase box is 1 cm inside the centre skirt. Leave a skin
        // for its paint and keep the original per-link sweeps for other props.
        double Pad=2.40;
        const double Depth=To|In;
        for (int32 Pass=0; Pass<5; ++Pass)
        {
            if (!Fit(To-In*Pad,In,Lift)) return;
            double End=0., Gap=Depth;
            for (int32 I=0; I<Pieces; ++I)
            {
                Gap=FMath::Min(Gap,Depth-End-Reach(I,Turn[I],Length/Span,In));
                End+=Length*(Turn[I].GetAxisZ()|In);
            }
            if (Gap>=1.60)
            {
                Weight=Blend;
                return;
            }
            Pad+=1.87-Gap;
        }
    }
};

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
        PalmPods::Remember(I,M);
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

void FPalmBeanGrip::Swing(double Now, const FVector& AimPoint, bool bHasSurface)
{
    SwingAt=Now;
    Surface=AimPoint;
    bGuided=bHasSurface;
}

FVector FPalmBeanGrip::TipAxis(FVector Wrist, FVector Forward, FVector Right) const
{
    if (bGuided)
    {
        const FVector Direction=(Surface-Wrist).GetSafeNormal();
        if ((Forward|Direction)>.16) return Direction;
    }
    return (Forward-Right*.12).GetSafeNormal();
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
    FVector Wrist=Hand.TransformPosition(FVector(-8.5,2.6,-.3));
    if (First)
    {
        // The first-person outfit is hidden. Keep the grip crossing the
        // bottom edge, including at full extension and on wider displays.
        int32 W=0,H=0;
        if (const auto* Player=Cast<APlayerController>(Hero->GetController()))
            Player->GetViewportSize(W,H);
        const auto* Eye=Cast<UCameraComponent>(Lens);
        const double Half=FMath::DegreesToRadians(Eye ? Eye->FieldOfView*.5 : 39.);
        const double Slope=FMath::Tan(Half)*(W>0 && H>0 ? double(H)/W : 9./16.);
        const double Depth=33.+11.*Extend;
        Wrist=Lens->GetComponentLocation()+Forward*Depth
            +Right*(15.-5.*Extend)-Up*(Depth*Slope+1.9);
    }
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
    // Predict the contact plane before posing the links. A flexible bunch
    // sweeps down that plane instead of losing its ends inside the bag.
    const double Aim=First ? 0. : FMath::SmoothStep(.175,.296,Since)-FMath::SmoothStep(.351,.544,Since);
    const FVector StrikeAxis=TipAxis(Wrist,Forward,Right);
    const FVector Forecast=FMath::Lerp((Forward+.40*Right-.14*Up).GetSafeNormal(),StrikeAxis,Aim).GetSafeNormal();
    FHitResult SurfaceHit;
    constexpr double Length=Link*Links;
    const bool bSurface=!First && World->SweepSingleByChannel(SurfaceHit,Wrist,Wrist+Forecast*Length,
        FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(3.9f),Query) && !SurfaceHit.bStartPenetrating;
    const FVector Inward=bSurface ? -SurfaceHit.ImpactNormal : FVector::ZeroVector;
    const double Span=bSurface ? FMath::Max(.0,((SurfaceHit.ImpactPoint-Wrist)|Inward)-5.) : Length;
    const double Cosine=FMath::Max(.01,Forecast|Inward);
    const double Ratio=FMath::Clamp(Span/(Length*Cosine),.0,1.);
    const FVector Down=FVector::VectorPlaneProject(-Up+Right*.24,Inward).GetSafeNormal();
    PalmPods::FPress Press;
    double Under=0.;
    const bool ContactFrame=Since>=Windup-.0001 && Since<Windup+Dt-.0001;
    // Only brace a guided third-person swing against the exhibit. Keep
    // ordinary props, the practice bag and the first-person rig independent.
    if (bSurface && bGuided && Since>.205 && Since<.469)
    {
        const FPalmArmory* Shop=FPalmArmory::Find(World);
        if (Shop && Shop->Exhibit && Shop->Exhibit->Owns(SurfaceHit.GetComponent()))
        {
            const double Brace=FMath::SmoothStep(.205,.293,Since)-FMath::SmoothStep(.348,.469,Since);
            // If the plate sits under a shelf (the lower nose under the
            // glacis), a high arc would meet the lip before reaching the
            // target. Sense the overhang in front of the original aim
            // point and flex sideways beneath it instead.
            const FVector Above=Surface+Up*20.;
            FHitResult Lip;
            if (World->LineTraceSingleByChannel(Lip,Above-Inward*48.,Above-Inward*2.,
                ECC_Visibility,Query) && Shop->Exhibit->Owns(Lip.GetComponent()))
                Under=FMath::SmoothStep(2.,7.,(Above-Lip.ImpactPoint)|Inward);
            const FVector Lift=FMath::Lerp(Up*.80-Right*.60,-Up*.42-Right*.91,Under);
            Press.Plant(SurfaceHit.ImpactPoint-Wrist,Inward,Lift,Brace);
        }
    }
    double SkinGap=1000.;
    int32 Visible=0;
    double Curve=0.;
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
        const double Yaw=(First ? -10. : 23.)*(1.-Raise+Settle) + (First?24.:52.)*(Raise-Snap)
            - (First?16.:11.)*(Snap-Settle) - 13.*Spring + Sway*End;
        const double Droop=First ? 37.-20.*End : 12.-39.*End;
        const double Pitch=(Droop+Sway)*(1.-Raise+Settle)+(First?61.:46.)*(Raise-Snap)
            + (First?31.:3.)*(Snap-Settle) - (13.+End*11.)*Spring;
        const double A=FMath::DegreesToRadians(Yaw), E=FMath::DegreesToRadians(Pitch);
        FVector Axis=(Forward*FMath::Cos(A)+Right*FMath::Sin(A))*FMath::Cos(E)+Up*FMath::Sin(E);
        Axis=(Axis-Drift*(End*.00061*(1.-Extend))).GetSafeNormal();
        if (Aim>0.) Axis=FMath::Lerp(Axis,StrikeAxis,Aim*(1.-.065*End)).GetSafeNormal();
        if (bSurface && Ratio<1. && Cosine>.14)
        {
            // Distribute the remaining normal travel over a quarter-circle
            // arc. The cosine weights sum to Links, preserving contour length.
            const double HalfArc=UE_DOUBLE_PI*.5;
            const double Weight=2.*Links*FMath::Sin(HalfArc/(2.*Links))*FMath::Cos((I+.5)*HalfArc/Links);
            const double Bias=FMath::Min(1.,(1.-Ratio)*2.65);
            const double Cap=FMath::Clamp(Ratio*Cosine*FMath::Lerp(1.,Weight,Bias),.0,1.);
            if ((Axis|Inward)>Cap)
            {
                const FVector Slide=FVector::VectorPlaneProject(Axis,Inward);
                const FVector Tangent=(Slide+Down*FMath::Max(.15,Cosine*Cosine)).GetSafeNormal();
                Axis=(Inward*Cap+Tangent*FMath::Sqrt(1.-Cap*Cap)).GetSafeNormal();
                Curve+=1.-Cap;
            }
        }
        if (I>0)
        {
            const double Angle=FMath::Acos(FMath::Clamp(Previous|Axis,-1.,1.));
            const double MaxTurn=bSurface?.24:.133;
            if (Angle>MaxTurn) Axis=FMath::Lerp(Previous,Axis,MaxTurn/Angle).GetSafeNormal();
        }
        Previous=Axis;
        double Travel=Link*Scale;
        double Radius=(3.55+End*.65)*Scale;
        FVector Radial=First ? -Up : -Up+Right*.35;
        if (Press.Weight>0.)
        {
            const FQuat Loose=FRotationMatrix::MakeFromZX(Axis,Radial).ToQuat();
            const FQuat Loaded=FQuat::Slerp(Loose,Press.Turn[I],Press.Weight);
            Axis=Loaded.GetAxisZ();
            Radial=Loaded.GetAxisX();
            Travel=FMath::Lerp(Travel,Press.Length,Press.Weight);
            // At full load the vertex test has already kept this section
            // outside the plate. Trim just its probe to the distance left
            // to that plane. A second obstruction still stops the swing.
            if (Press.Weight>=.99999)
            {
                const double Room=((SurfaceHit.ImpactPoint-Pivot)|Inward)-FMath::Max(0.,(Axis|Inward)*Travel);
                Radius=FMath::Clamp(Room-.15,.5,Radius);
            }
        }
        FHitResult Block;
        if (World->SweepSingleByChannel(Block,Pivot,Pivot+Axis*Travel,FQuat::Identity,ECC_Visibility,
            FCollisionShape::MakeSphere(float(Radius)),Query))
        {
            // At an edge or a second obstacle the forecast may become
            // invalid. Try a tangent once, then clip only the blocked part.
            const FVector Normal=Block.ImpactNormal;
            const FVector Slide=(FVector::VectorPlaneProject(Axis,Normal)+Normal*.12-Up*.31).GetSafeNormal();
            FHitResult Follow;
            if (I>0 && !Block.bStartPenetrating && (Slide|Axis)>.52 &&
                !World->SweepSingleByChannel(Follow,Pivot,Pivot+Slide*Travel,FQuat::Identity,ECC_Visibility,
                    FCollisionShape::MakeSphere(float(3.5*Scale)),Query))
                Axis=Previous=Slide;
            else
            {
                Travel=FMath::Max(0.,double(Block.Distance)-.25);
                bFree=false;
            }
        }
        const bool Show=Travel>=.8;
        if (Show)
        {
            ++Visible;
            // X is the broad face of the bundle. The knot faces the camera
            // in first person and faces out when worn on the right hand.
            FQuat Rotation=FRotationMatrix::MakeFromZX(Axis,Radial).ToQuat();
            if (ContactFrame && Press.Weight>0.)
            {
                const double Room=(SurfaceHit.ImpactPoint-Pivot)|Inward;
                SkinGap=FMath::Min(SkinGap,Room-PalmPods::Reach(I,Rotation,Travel/Link,Inward));
            }
            Part->SetWorldTransform(FTransform(Rotation,Pivot,FVector(Scale,Scale,Travel/Link)),
                                    false,nullptr,ETeleportType::TeleportPhysics);
        }
        Part->SetVisibility(Show);
        Pivot+=Axis*Travel;
    }
    if (ContactFrame && Press.Weight>0.)
    {
        // Record the actual posing plane. At the corner of a handle
        // a wider presentation sweep can land on a different face
        // from the narrower damage sweep.
        const FVector& At=SurfaceHit.ImpactPoint;
        UE_LOG(LogTemp,Display,TEXT("PALM_BEAN plant load=%.4f gap=%.3f tip_cm=%.3f links=%d shelf=%.4f face=%.4f,%.4f,%.4f inward=%.6f,%.6f,%.6f"),
               Press.Weight,SkinGap,FVector::Dist(Pivot,At),Visible,Under,
               At.X,At.Y,At.Z,Inward.X,Inward.Y,Inward.Z);
    }
    if (ContactFrame)
        UE_LOG(LogTemp,Display,TEXT("PALM_BEAN pose links=%d first=%d plane=%d curve=%.2f wrist=%s tip=%s"),
            Visible,int32(First),int32(bSurface),Curve,*Wrist.ToCompactString(),*Pivot.ToCompactString());
}
