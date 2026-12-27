#include "PalmRiftTank.h"
#include "PalmMantisParts.h"

#include "GulfCharacter.h"
#include "PalmSound.h"
#include "CollisionQueryParams.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PhysicsEngine/BodySetup.h"
#include "UObject/UObjectIterator.h"

namespace PalmRift
{
// Trim the camera aisle and open a strip across the two flower beds
// between the pad and the pavement. Keep instance IDs, collision and
// neighbouring plants intact. No change to the map without the exhibit.
static int32 Tend(UWorld* World, FVector At)
{
    const FBox Aisle(At+FVector(-1080.,-465.,-130.),At+FVector(-374.,381.,193.));
    const FBox Drive(At+FVector(-2340.,-232.,-176.),At+FVector(-294.,232.,145.));
    const FBox Garden = Drive + Aisle;
    int32 Cut = 0, Cleared = 0;
    for (TObjectIterator<UInstancedStaticMeshComponent> It; It; ++It)
    {
        auto* Group = *It;
        if (!IsValid(Group) || Group->GetWorld()!=World || !Group->IsRegistered()
            || !Group->Bounds.GetBox().Intersect(Garden)) continue;
        const UStaticMesh* Plant = Group->GetStaticMesh();
        if (!Plant) continue;
        const bool Shrub = Plant->GetName().Contains(TEXT("Shrub"));
        const bool Bed = Shrub || Plant->GetPathName().Contains(TEXT("/Foliage/"))
            || Group->GetClass()->GetName().Contains(TEXT("FoliageInstanced"));
        if (!Bed) continue;
        const FBox Bounds = Plant->GetBoundingBox();
        bool Changed = false;
        for (int32 I=0; I<Group->GetInstanceCount(); ++I)
        {
            FTransform Root;
            if (!Group->GetInstanceTransform(I,Root,true)) continue;
            const FBox Crown = Bounds.TransformBy(Root);
            // Small decorative boulders here are also foliage instances.
            // Set them below grade together with their collision proxies,
            // leaving the palms, posts, structures and pedestrians solid.
            if (Crown.Intersect(Drive) && Crown.GetSize().Z < 325. && Crown.GetSize().Size2D() < 560.)
            {
                Root.AddToTranslation(FVector(0.,0.,FMath::Min(-12.,At.Z-210.-Crown.Max.Z)));
                if (Group->UpdateInstanceTransform(I,Root,true,false,true))
                {
                    Changed = true;
                    ++Cleared;
                }
                continue;
            }
            if (!Shrub || !Crown.Intersect(Aisle) || Crown.Max.Z<At.Z+8.) continue;
            const double Limit = FMath::Clamp(At.Z+6.-Root.GetLocation().Z,36.,67.);
            const double Height = Crown.Max.Z-Root.GetLocation().Z;
            if (Height<=Limit) continue;
            const double Ratio = Limit/Height;
            const double Spread = FMath::Sqrt(Ratio);
            Root.SetScale3D(Root.GetScale3D()*FVector(Spread,Spread,Ratio));
            if (Group->UpdateInstanceTransform(I,Root,true,false,true))
            {
                Changed = true;
                ++Cut;
            }
        }
        if (Changed) Group->MarkRenderStateDirty();
    }
    UE_LOG(LogTemp,Display,TEXT("PALM_MANTIS aisle plants=%d recesses=%d width_cm=464"),Cut,Cleared);
    return Cut;
}

// In the model X runs from tail to nose, Y towards the sidewalk.
// The trim uploader reverses both horizontal axes in the mesh.
static void Blockers(UStaticMesh& Mesh, int32 Index)
{
    UBodySetup* Body = Mesh.GetBodySetup();
    check(Body);
    Body->CollisionTraceFlag = CTF_UseSimpleAsComplex;
    Body->bNeverNeedsCookedCollisionData = true;
    auto Slab = [Body](double A, double B, double Half, double Lo, double Hi)
    {
        FKBoxElem& K = Body->AggGeom.BoxElems.Emplace_GetRef(float(B-A),float(2.*Half),float(Hi-Lo));
        K.Center = FVector(-.5*(A+B),0.,.5*(Lo+Hi));
    };
    if (Index == PalmRiftKit::Stand)
    {
        for (int32 I=0; I<4; ++I)
        {
            const double End = 377.+16.*I;
            Slab(-End,End,242.+16.*I,-92.,-13.*I);
        }
        return;
    }
    const double Side = Index == PalmRiftKit::Aft ? -1. : 1.;
    auto Segment = [Side,&Slab](double A, double B, double Half, double Lo, double Hi)
    {
        Slab(Side>0. ? A : -B,Side>0. ? B : -A,Half,Lo,Hi);
    };
    Segment(0.,246.,154.,0.,76.);
    Segment(245.,284.,154.,23.,75.);
    Segment(282.,300.,151.,49.,86.);
    Segment(0.,258.,165.,74.,137.);
    Segment(258.,296.,160.,83.,136.);
    Segment(0.,260.,116.,136.,151.);
    Segment(0.,134.,124.,151.,207.);
    Segment(0.,106.,99.,207.,229.);
    if (Side>0.)
    {
        Segment(294.,319.,115.,100.,130.);

        // The two recovery handles project past the lower glacis. Follow
        // each return and the folded grip, leaving air under the arch.
        // Mirror the 53/72 cm mounts and the 17 cm reach in prow().
        for (double Sign : {-1.,1.})
        {
            auto Bar = [Body,Sign](double A,double B,double Inner,double Outer)
            {
                FKBoxElem& K = Body->AggGeom.BoxElems.Emplace_GetRef(
                    float(B-A),float(Outer-Inner),6.28f);
                K.Center = FVector(-.5*(A+B),Sign*.5*(Inner+Outer),89.);
            };
            Bar(291.,307.1,49.4,56.6);
            Bar(291.,307.1,68.4,75.6);
            Bar(303.5,310.2,51.1,73.9);
            Bar(307.,311.6,54.1,70.9);
        }
        Segment(128.,188.,31.,164.,209.);
        Segment(183.,487.,12.,179.,205.);
        Segment(480.,557.,16.,191.,219.);
    }
    else
    {
        Segment(295.,309.,122.,78.,133.);
        Segment(133.,189.,111.,165.,212.);
    }
}

static void Mount(AActor& Holder, USceneComponent* Parent, const FTransform& Dock,
                  UStaticMeshComponent& Part, UStaticMesh& Mesh, bool Blocks, bool Visible, bool Shadow)
{
    Holder.AddInstanceComponent(&Part);
    Part.SetMobility(EComponentMobility::Movable);
    Part.SetupAttachment(Parent);
    Part.SetStaticMesh(&Mesh);
    Part.SetRelativeTransform(Parent == Holder.GetRootComponent()
        ? Dock.GetRelativeTransform(Holder.GetActorTransform()) : FTransform::Identity);
    if (Blocks) Part.SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Part.SetCollisionEnabled(Blocks ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
    Part.SetGenerateOverlapEvents(false);
    Part.SetCanEverAffectNavigation(false);
    Part.SetCastShadow(Shadow);
    Part.SetVisibleInRayTracing(false);
    Part.bAffectDistanceFieldLighting = false;
    Part.bAffectDynamicIndirectLighting = false;
    Part.SetReceivesDecals(false);
    Part.SetVisibility(Visible);
    Part.RegisterComponent();
}
}

TSharedPtr<FPalmRiftTank> FPalmRiftTank::Raise(AActor& Holder)
{
    using namespace PalmRiftKit;
    if (FParse::Param(FCommandLine::Get(), TEXT("NoMantis"))) return {};
    const double Began = FPlatformTime::Seconds();
    UStaticMesh* Meshes[Count] = {};
    auto Mobile = MakeShared<FPalmMantisParts>();
    if (!Holder.GetRootComponent() || !Build(&Holder,Meshes,&Mobile.Get()))
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_RIFT unavailable; armory and practice bag remain active"));
        return {};
    }
    auto Tank = MakeShared<FPalmRiftTank>();
    if (Mobile->Ready()) Tank->Moving = MoveTemp(Mobile);
    Tank->Dock = FTransform(FRotator(0.,-90.,0.),FVector(3440.,5160.,91.));
    for (int32 I=0; I<Count; ++I)
    {
        if (I == Chip) continue;
        UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(&Holder, NAME_None, RF_Transient);
        const bool Blocks = I<=Fore;
        if (Blocks) PalmRift::Blockers(*Meshes[I],I);
        int32 Half = 0;
        if (I >= PalmRiftKit::Heat)
        {
            const int32 Band = (I-PalmRiftKit::Heat)/2;
            Half = (I-PalmRiftKit::Heat)%2;
            if (!Tank->Edge[Band].IsValid())
                Tank->Edge[Band] = UMaterialInstanceDynamic::Create(Meshes[I]->GetMaterial(0),&Holder);
        }
        else if (!Blocks) Half = (I-WheelsAft)%2;
        USceneComponent* Parent = Blocks ? Holder.GetRootComponent() : Tank->Parts[Aft+Half].Get();
        PalmRift::Mount(Holder,Parent,Tank->Dock,*Piece,*Meshes[I],Blocks,I<=WheelsFore,I<PalmRiftKit::Heat);
        if (I>=PalmRiftKit::Heat) Piece->SetMaterial(0,Tank->Edge[(I-PalmRiftKit::Heat)/2].Get());
        Tank->Parts[I] = Piece;
    }

    // The pooled flakes use the same instancing-ready, lit material as
    // car debris. No actor creation, collision cooking or loading on hit.
    auto* Shard = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/PalmHeat/Destruction/M_ImpactChip.M_ImpactChip"),nullptr,LOAD_NoWarn | LOAD_Quiet);
    if (Shard)
    {
        auto* Pool = NewObject<UInstancedStaticMeshComponent>(&Holder, NAME_None, RF_Transient);
        auto* Skin = UMaterialInstanceDynamic::Create(Shard,Pool);
        Skin->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.30f,.24f,.16f));
        Skin->SetScalarParameterValue(TEXT("Metallic"),.66f);
        Skin->SetScalarParameterValue(TEXT("Roughness"),.42f);
        Pool->SetMaterial(0,Skin);
        PalmRift::Mount(Holder,Holder.GetRootComponent(),Tank->Dock,*Pool,*Meshes[Chip],false,false,true);
        TArray<FTransform> Hidden;
        Hidden.Init(FTransform(FQuat::Identity,FVector::ZeroVector,FVector(.001)),24);
        Pool->AddInstances(Hidden,false,false);
        Tank->Flakes = Pool;

        // The prepared cylinders already used in street props provide
        // insulation and the fine conductors visible only after a snap.
        auto* Tube = LoadObject<UStaticMesh>(nullptr,
            TEXT("/Engine/BasicShapes/Cylinder.Cylinder"),nullptr,LOAD_NoWarn | LOAD_Quiet);
        if (Tube)
        {
            auto MakeRun = [&](int32 Many, FLinearColor Colour, float Metal, float Rough)
            {
                auto* Group = NewObject<UInstancedStaticMeshComponent>(&Holder, NAME_None, RF_Transient);
                auto* Coat = UMaterialInstanceDynamic::Create(Shard,Group);
                Coat->SetVectorParameterValue(TEXT("Tint"),Colour);
                Coat->SetScalarParameterValue(TEXT("Metallic"),Metal);
                Coat->SetScalarParameterValue(TEXT("Roughness"),Rough);
                Group->SetMaterial(0,Coat);
                PalmRift::Mount(Holder,Holder.GetRootComponent(),Tank->Dock,*Group,*Tube,false,false,false);
                TArray<FTransform> Pack;
                Pack.Init(FTransform(FQuat::Identity,FVector::ZeroVector,FVector(.001)),Many);
                Group->AddInstances(Pack,false,false);
                return Group;
            };
            constexpr int32 Ends = 4*PalmRiftLoom::Pairs;
            Tank->Sleeves = MakeRun(Ends*PalmRiftLoom::Links,FLinearColor(.087f,.036f,.019f),.19f,.51f);
            Tank->Copper = MakeRun(Ends*2,FLinearColor(.88f,.32f,.089f),.76f,.29f);
        }
    }
    auto* Beam = NewObject<UPointLightComponent>(&Holder, NAME_None, RF_Transient);
    Holder.AddInstanceComponent(Beam);
    Beam->SetMobility(EComponentMobility::Movable);
    Beam->SetupAttachment(Holder.GetRootComponent());
    Beam->SetLightColor(FLinearColor(1.f,.29f,.065f));
    Beam->SetCastShadows(false);
    Beam->SetIntensityUnits(ELightUnits::Candelas);
    Beam->SetAttenuationRadius(151.f);
    Beam->SetSourceRadius(14.f);
    Beam->SetVisibility(false);
    Beam->RegisterComponent();
    Tank->Flash = Beam;
    const int32 Low = PalmRift::Tend(Holder.GetWorld(),Tank->Dock.GetLocation());
    UE_LOG(LogTemp,Display,TEXT("PALM_RIFT aisle plants=%d"),Low);
    UE_LOG(LogTemp,Display,TEXT("PALM_RIFT built=%d dock=%s chips=%d ms=%.1f"),Count,
        *Tank->Dock.GetLocation().ToCompactString(),int32(Tank->Flakes.IsValid()),(FPlatformTime::Seconds()-Began)*1000.);
    return Tank;
}

void FPalmRiftTank::Parked(bool Visible, const FTransform& At)
{
    // The plinth remains a solid part of the street. Only the vehicle
    // travels, and no hidden shell is left blocking the old display bay.
    bOnRoad = !Visible;
    Dock = At;
    for (const int32 Half : {0,1})
    {
        auto* Hull = Parts[PalmRiftKit::Aft+Half].Get();
        if (!Hull) continue;
        if (Visible) Bank(Half, 0., 0.);
        Hull->SetCollisionEnabled(Visible ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
        Hull->SetVisibility(Visible);
        if (auto* Wheel = Parts[PalmRiftKit::WheelsAft+Half].Get()) Wheel->SetVisibility(Visible);
    }
}

bool FPalmRiftTank::Owns(const UPrimitiveComponent* Candidate) const
{
    return Candidate && (Candidate == Parts[PalmRiftKit::Aft].Get() || Candidate == Parts[PalmRiftKit::Fore].Get());
}

bool FPalmRiftTank::InReach(const FVector& At) const
{
    if (bOnRoad) return false;
    const FVector P = Relative(At);
    const double X = FMath::Max(0.,FMath::Abs(P.X)-165.);
    const double Y = FMath::Max(0.,FMath::Abs(P.Y)-295.);
    return P.Z > 10. && P.Z < 158. && X*X+Y*Y < 232.*232.;
}

bool FPalmRiftTank::Strike(AGulfCharacter& Hero, const FVector& Wrist, const FVector& Tip, double Now)
{
    // The wide chest sweep chose this exhibit first. Repeat on the
    // wrist path with the physical diameter of the stems, including cover.
    if (!Hero.IsBeanInHand() || !InReach(Hero.GetActorLocation()) || !Foundation()) return false;
    UWorld* World = Hero.GetWorld();
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmRiftStem),false,&Hero);
    FHitResult Stem;
    const bool Hit = World->SweepSingleByChannel(Stem,Wrist,Tip,FQuat::Identity,ECC_Visibility,
        FCollisionShape::MakeSphere(2.8f),Query) && Owns(Stem.GetComponent());
    UE_LOG(LogTemp,Display,TEXT("PALM_RIFT probe=%d first=%d wrist=%s tip=%s travel=%.2f"),int32(Hit),
        int32(Start<0.),*Wrist.ToCompactString(),*Tip.ToCompactString(),Stem.Distance);
    if (!Hit) return false;
    UPalmSound::Play(&Hero,TEXT("impact_metal"),Stem.ImpactPoint,.66f,.80f);
    if (Start >= 0.) return true;
    Start = Now;
    Loom.Reset();
    Broken = 0;
    Contact = Stem.ImpactPoint;
    Facing = Relative(Hero.GetActorLocation()).X <= 0. ? 1. : -1.;
    Delay = FMath::Min(.155,FMath::Abs(Relative(Contact).Y)/1960.);
    // Do not drive the end nearest a person into them. The opposite
    // half carries more of the travel if someone hit the nose or tail.
    const FVector P = Relative(Hero.GetActorLocation());
    Travel[0] = 19.;
    Travel[1] = 24.;
    if (FMath::Abs(P.Y)>285.)
    {
        const int32 Near = P.Y<0. ? 0 : 1;
        Travel[1-Near] += Travel[Near];
        Travel[Near] = 0.;
    }
    UE_LOG(LogTemp,Display,TEXT("PALM_RIFT contact t=%.3f at=%s lead=%.3f facing=%+.0f"),Now,
        *Contact.ToCompactString(),Delay,Facing);
    Tick(Now);
    return true;
}

void FPalmRiftTank::Bank(int32 Half, double Out, double Angle)
{
    auto* Part = Parts[PalmRiftKit::Aft+Half].Get();
    if (!Part) return;
    const double Sign = Half ? 1. : -1.;
    // Lever about the outer shoe. At rest the entire lower run is back
    // on the stand. All the attached tear, wheel and light strips follow.
    const FQuat Lift(FVector::ForwardVector,-Sign*Angle);
    const FVector Pivot(0.,Sign*248.,0.);
    const FVector Offset = Pivot - Lift.RotateVector(Pivot) + FVector(0.,Sign*Out,0.);
    const FQuat Tilt = Basis()*Lift*Basis().Inverse();
    Part->SetWorldTransform(FTransform(Tilt*Dock.GetRotation(),Place(Offset)),
                            false,nullptr,ETeleportType::TeleportPhysics);
}

bool FPalmRiftTank::Restore(AGulfCharacter& Hero)
{
    if (!bResting || !InReach(Hero.GetActorLocation()) || !Foundation()) return false;
    // Check the closing channel for bodies, including anyone standing
    // above the opening. The rest of the exhibit only retracts inwards.
    FCollisionObjectQueryParams Bodies;
    Bodies.AddObjectTypesToQuery(ECC_Pawn);
    Bodies.AddObjectTypesToQuery(ECC_Vehicle);
    if (Hero.GetWorld()->OverlapAnyTestByObjectType(Place(FVector(0.,0.,127.)),
        Basis(),Bodies,FCollisionShape::MakeBox(FVector(166.,49.,127.)),
        FCollisionQueryParams(SCENE_QUERY_STAT(PalmRiftClose),false,Foundation()->GetOwner()))) return false;
    Quiet();
    if (Flakes.IsValid()) Flakes->SetVisibility(false);
    if (Sleeves.IsValid()) Sleeves->SetVisibility(false);
    if (Copper.IsValid()) Copper->SetVisibility(false);
    for (int32 Half=0; Half<2; ++Half)
    {
        if (auto* Tear = Parts[PalmRiftKit::TearAft+Half].Get()) Tear->SetVisibility(false);
        Bank(Half,0.,0.);
    }
    Hot = Beats = 0;
    Start = -1.;
    bResting = false;
    UPalmSound::Play(&Hero,TEXT("weapon_switch"),Place(FVector(0.,0.,137.)),.55f,.76f);
    UE_LOG(LogTemp,Display,TEXT("PALM_RIFT restored t=%.3f"),Hero.GetWorld()->GetTimeSeconds());
    return true;
}
