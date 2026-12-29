#include "PalmMantisPawn.h"
#include "PalmMantisParts.h"
#include "PalmCarPart.h"
#include "PalmPuffs.h"
#include "PalmWorldInstances.h"

#include "Components/AudioComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace PalmTreads
{
static void Prepare(UStaticMeshComponent& Part, USceneComponent* On, UStaticMesh* Shape)
{
    Part.SetMobility(EComponentMobility::Movable);
    Part.SetupAttachment(On);
    Part.SetStaticMesh(Shape);
    Part.SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part.SetGenerateOverlapEvents(false);
    Part.SetCanEverAffectNavigation(false);
    Part.SetVisibleInRayTracing(false);
    Part.bAffectDistanceFieldLighting = false;
    Part.bAffectDynamicIndirectLighting = false;
    Part.SetReceivesDecals(false);
    Part.SetCastShadow(true);
}

static FQuat Back() { return FRotator(0.,180.,0.).Quaternion(); }
}

bool APalmMantisPawn::Assemble(const FPalmMantisParts& Kit)
{
    using FSet = FPalmMantisParts;
    if (!Kit.Ready()) return false;
    auto* Shoe = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"),nullptr,LOAD_NoWarn | LOAD_Quiet);
    auto* Pin = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"),nullptr,LOAD_NoWarn | LOAD_Quiet);
    auto* Steel = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/PalmHeat/Destruction/M_ImpactChip.M_ImpactChip"),nullptr,LOAD_NoWarn | LOAD_Quiet);
    if (!Shoe || !Pin || !Steel) return false;

    const auto Joint = [&](USceneComponent* Base, FVector At)
    {
        auto* Node = NewObject<USceneComponent>(this,NAME_None,RF_Transient);
        AddInstanceComponent(Node);
        Node->SetMobility(EComponentMobility::Movable);
        Node->SetupAttachment(Base);
        Node->SetRelativeLocation(At);
        Node->RegisterComponent();
        return Node;
    };
    Carriage = Joint(ModelRoot,FVector::ZeroVector);
    Turret = Joint(Carriage.Get(),FVector::ZeroVector);
    Barrel = Joint(Turret.Get(),FSet::Pivot(FSet::Tube));
    for (int32 I=0; I<FSet::Count; ++I)
    {
        auto* Piece = NewObject<UPalmCarPart>(this,NAME_None,RF_Transient);
        AddInstanceComponent(Piece);
        USceneComponent* Base = I < FSet::Tower ? Carriage.Get() : I < FSet::Tube ? Turret.Get() :
            I == FSet::Tube ? Barrel.Get() : ModelRoot.Get();
        PalmTreads::Prepare(*Piece,Base,Kit.Mesh[I].Get());
        const FVector At = I == FSet::Tube ? FVector::ZeroVector : FSet::Pivot(I);
        Piece->SetRelativeTransform(FTransform(PalmTreads::Back(), At));
        Piece->RegisterComponent();
        if (I >= FSet::Wheel) RoadWheels07[I-FSet::Wheel] = Piece;
    }

    // The two chains share three draws. Keep the buffers for the duration of
    // the ride, including for pivot turns where the centre never moves.
    RollTracks();
    const auto Group = [&](UStaticMesh* Shape, FLinearColor Tint, float Metal, float Rough,
                           const TArray<FTransform>& Places)
    {
        auto* Batch = NewObject<UInstancedStaticMeshComponent>(this,NAME_None,RF_Transient);
        AddInstanceComponent(Batch);
        PalmTreads::Prepare(*Batch,ModelRoot,Shape);
        auto* Skin = UMaterialInstanceDynamic::Create(Steel,Batch);
        Skin->SetVectorParameterValue(TEXT("Tint"),Tint);
        Skin->SetScalarParameterValue(TEXT("Metallic"),Metal);
        Skin->SetScalarParameterValue(TEXT("Roughness"),Rough);
        Batch->SetMaterial(0,Skin);
        Batch->AddInstances(Places,false,false);
        Batch->RegisterComponent();
        return Batch;
    };
    ShoePads = Group(Shoe,FLinearColor(.075f,.068f,.056f),.68f,.59f,PadTransforms);
    ShoeRibs = Group(Shoe,FLinearColor(.162f,.144f,.114f),.82f,.45f,RibTransforms);
    ShoePins = Group(Pin,FLinearColor(.244f,.172f,.092f),.79f,.38f,PinTransforms);
    return true;
}

void APalmMantisPawn::RollTracks()
{
    if (LeftAnim==Transmission.LeftRun && RightAnim==Transmission.RightRun) return;
    LeftAnim = Transmission.LeftRun;
    RightAnim = Transmission.RightRun;
    const FQuat Flip = PalmTreads::Back();
    for (int32 I=0; I<16; ++I)
    {
        if (auto* Wheel = RoadWheels07[I].Get())
        {
            const double DrivenSide = I%8<4 ? LeftAnim : RightAnim;
            const double R = (I%4 == 3) ? 40. : 34.;
            Wheel->SetRelativeRotation(FQuat(FVector::RightVector, DrivenSide/R)*Flip);
        }
    }

    constexpr int32 Count = PalmCrawler::Shoes;
    const double Pitch = PalmCrawler::Pitch();
    PadTransforms.Reset(2*Count);
    RibTransforms.Reset(2*Count);
    PinTransforms.Reset(2*Count);
    const FQuat Across(FVector::ForwardVector,-UE_DOUBLE_PI*.5);
    for (double Sign : {-1.,1.})
    {
        const double Phase = Sign<0. ? LeftAnim : RightAnim;
        for (int32 I=0; I<Count; ++I)
        {
            const auto Link = PalmCrawler::At((I+.5)*Pitch-Phase);
            const FVector Centre(Link.X,Sign*131.,Link.Z);
            const FVector Normal(Link.TZ,0.,-Link.TX);
            const FQuat Q = FRotator(FMath::RadiansToDegrees(FMath::Atan2(Link.TZ,Link.TX)),0.,0.).Quaternion();
            PadTransforms.Emplace(Q,Centre,FVector(Pitch*.00943,.475,.060));
            RibTransforms.Emplace(Q,Centre+Normal*3.36,FVector(.035,.442,.015));
            PinTransforms.Emplace(Across,Centre+FVector(Link.TX*Pitch*.415,Sign*24.1,Link.TZ*Pitch*.415),FVector(.055,.055,.031));
        }
    }
    if (ShoePads.IsValid()) ShoePads->BatchUpdateInstancesTransforms(0,PadTransforms,false,PalmInstancesAnew(),false);
    if (ShoeRibs.IsValid()) ShoeRibs->BatchUpdateInstancesTransforms(0,RibTransforms,false,PalmInstancesAnew(),false);
    if (ShoePins.IsValid()) ShoePins->BatchUpdateInstancesTransforms(0,PinTransforms,false,PalmInstancesAnew(),false);
}

void APalmMantisPawn::Animate(float Dt)
{
    RollTracks();
    if (!Turret.IsValid() || !Barrel.IsValid() || !Carriage.IsValid()) return;
    const double Age = FMath::Max(0.,double(GetWorld()->GetTimeSeconds())-FiredAt);
    const double Kick = FMath::Exp(-Age*7.) * FMath::Min(1.,Age*31.);
    const float Nose = float(FMath::Clamp(Transmission.Accel*.0025,-2.1,1.1));
    const float Tilt = float(FMath::Clamp(-Transmission.YawRate*Transmission.Speed*.0028,-1.4,1.4));
    WeightPitch = FMath::FInterpTo(WeightPitch,Nose,Dt,6.4f);
    WeightRoll = FMath::FInterpTo(WeightRoll,Tilt,Dt,6.4f);
    const double RingYaw = FMath::DegreesToRadians(Azimuth);
    Carriage->SetRelativeRotation(FRotator(WeightPitch + FMath::Cos(RingYaw)*Kick*1.42,0.,
        WeightRoll - FMath::Sin(RingYaw)*Kick*1.42));
    Turret->SetRelativeRotation(FRotator(0.,Azimuth,0.));
    Barrel->SetRelativeLocationAndRotation(FPalmMantisParts::Pivot(FPalmMantisParts::Tube) -
        FRotator(Elevation+3.205,0.,0.).Vector()*(Kick*23.), FRotator(Elevation,0.,0.));
}

void APalmMantisPawn::Wake(float Dt)
{
    const float Pace = float(FMath::Clamp(FMath::Abs(Transmission.Speed)/PalmCrawler::Top,0.,1.));
    const float Spin = float(FMath::Abs(Transmission.YawRate));
    const float Load = FMath::Clamp(Pace*.76f+Spin*.5f+FMath::Abs(Throttle)*.28f,0.f,1.f);
    const auto Mix = [](UAudioComponent* Loop, float Level, float Pitch)
    {
        if (!Loop) return;
        Loop->SetPitchMultiplier(Pitch);
        if (Level<.004f) { if (Loop->IsPlaying()) Loop->Stop(); return; }
        Loop->SetVolumeMultiplier(Level);
        if (!Loop->IsPlaying()) Loop->Play();
    };
    Mix(Bass.Get(),.53f-.2f*Pace,.70f+Load*.30f);
    Mix(Growl.Get(),Load*.46f,.58f+Load*.32f);
    Mix(Tracks.Get(),.28f*Pace+Spin*.15f,.65f+Pace*.56f+Spin*.17f);

    const double Now = GetWorld()->GetTimeSeconds();
    const float Scrub = FMath::Min(1.f, (bBrake||bParking ? Pace : .46f*Pace) + .76f*Spin);
    if (Scrub<.075f || Now<DustAt) return;
    DustAt = Now + .096 - Scrub*.053;
    UPalmPuffs* Dust = UPalmPuffs::In(this);
    if (!Dust) return;
    const FQuat Q = Grade.Quaternion();
    for (double Side : {-1.,1.})
    {
        const double Local = Transmission.Speed-Side*PalmCrawler::HalfGauge*Transmission.YawRate;
        const double Tail = Local<0. ? 1. : -1.;
        if (FMath::Abs(Local)<60.) continue;
        FPalmPuff P;
        P.Cloud = Dust->NewCloud();
        P.At = Foot+Q.RotateVector(FVector(Tail*222.,Side*146.,14.));
        P.V = Q.RotateVector(FVector(Tail*Scrub*130.,Side*Plume.FRandRange(26.f,65.f),35.+51.*Scrub));
        P.Width = 45.f+Scrub*36.f;
        P.Grow = Plume.FRandRange(70.f,125.f);
        P.Floor = float(P.At.Z-11.);
        P.Dark = .37f; P.DarkTo = .04f;
        P.Rise = 12.f; P.Drag = 2.9f;
        P.Opacity = Scrub*.16f + .025f;
        P.Life = .44f + .41f*Scrub;
        Dust->Add(P);
    }
}
