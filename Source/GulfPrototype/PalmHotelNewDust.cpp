#include "PalmHotelNewDust.h"
#include "PalmWorldInstances.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Math/RotationMatrix.h"
#include "UObject/UObjectGlobals.h"

namespace
{
FTransform ParkDust(const FVector& At)
{
    return FTransform(FQuat::Identity, At, FVector(.001));
}

float DustRamp(float T)
{
    T = FMath::Clamp(T, 0.f, 1.f);
    return T * T * (3.f - 2.f * T);
}
}

void FPalmHotelDust::Start(AActor* Holder, UMaterialInterface* Material)
{
    Clear();
    if (!IsValid(Holder) || !Holder->GetWorld() || !IsValid(Material)) return;
    UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    if (!Plane) return;

    auto* Part = NewObject<UInstancedStaticMeshComponent>(Holder, NAME_None, RF_Transient);
    Holder->AddInstanceComponent(Part);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetCanEverAffectNavigation(false);
    Part->SetStaticMesh(Plane);
    Part->SetMaterial(0, Material);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetGenerateOverlapEvents(false);
    Part->SetCastShadow(false);
    Part->SetVisibleInRayTracing(false);
    Part->SetupAttachment(Holder->GetRootComponent());
    Part->SetUsingAbsoluteLocation(true);
    Part->SetUsingAbsoluteRotation(true);
    Part->SetUsingAbsoluteScale(true);
    Part->SetWorldTransform(FTransform::Identity);
    Part->SetNumCustomDataFloats(4);

    Sprites.Reserve(Capacity);
    DrawOrder.Reserve(Capacity);
    Transforms.Init(ParkDust(Holder->GetActorLocation()), Capacity);
    Part->AddInstances(Transforms, false, true);
    Part->SetVisibility(false);
    Part->RegisterComponent();
    Planes = Part;
}

void FPalmHotelDust::Clear()
{
    if (UInstancedStaticMeshComponent* Part = Planes.Get())
    {
        if (AActor* Holder = Part->GetOwner()) Holder->RemoveInstanceComponent(Part);
        Part->DestroyComponent();
    }
    Planes.Reset();
    Sprites.Reset();
    DrawOrder.Reset();
    Transforms.Reset();
}

int32 FPalmHotelDust::Num() const
{
    return Planes.IsValid() ? Sprites.Num() : 0;
}

void FPalmHotelDust::MakeRoom(int32 Count)
{
    const int32 Excess = Sprites.Num() + Count - Capacity;
    if (Excess > 0) Sprites.RemoveAt(0, Excess, EAllowShrinking::No);
}

FPalmHotelDust::FSprite& FPalmHotelDust::Spawn(EKind Kind, FRandomStream& Rng)
{
    FSprite& S = Sprites.AddDefaulted_GetRef();
    S.Kind = Kind;
    S.Seed = Rng.FRand();
    S.Roll = Rng.FRandRange(-UE_PI, UE_PI);
    S.Spin = Rng.FRandRange(-.26f, .26f);
    return S;
}

void FPalmHotelDust::Burst(const FVector& WorldAt, const FVector& WorldPush, float Size, int32 Count, FRandomStream& Rng)
{
    if (!Planes.IsValid() || Count <= 0 || Size <= 0.f) return;
    Count = FMath::Min(Count, Capacity);
    MakeRoom(Count);
    FVector Forward = WorldPush.GetSafeNormal2D();
    if (Forward.IsNearlyZero()) Forward = FVector::ForwardVector;
    const FVector Side(-Forward.Y, Forward.X, 0.);
    FVector Lobe, Jet;
    for (int32 I = 0; I < Count; ++I)
    {
        if (I % 5 == 0)
        {
            const float Fan = Rng.FRandRange(-1.f, 1.f);
            const float Lift = Rng.FRandRange(-.58f, .83f);
            Lobe = (Side * (Fan * .22) + FVector::UpVector * (Lift * .18)) * Size;
            Jet = WorldPush * Rng.FRandRange(.35f, 1.25f);
            Jet += (Side * Fan + FVector::UpVector * Lift + Forward * Rng.FRandRange(-.28f, .65f)) * Size;
        }
        FSprite& S = Spawn(EKind::Cloud, Rng);
        S.Position = WorldAt + Lobe + Rng.VRand() * (.09f * Size);
        S.Velocity = Jet + Rng.VRand() * (.34f * Size);
        S.Life = Rng.FRandRange(6.f, 14.f);
        S.Width = Size * Rng.FRandRange(.36f, 1.05f);
        S.Aspect = Rng.FRandRange(.65f, 1.07f);
        S.Opacity = Rng.FRandRange(.55f, .9f);
        S.Darkness = .7f * FMath::Square(Rng.FRand());
    }
}

void FPalmHotelDust::Landing(const FVector& WorldAt, float Size, FRandomStream& Rng)
{
    if (!Planes.IsValid() || Size <= 0.f) return;
    const int32 Count = Rng.RandRange(9, 15);
    MakeRoom(Count);
    const float Offset = Rng.FRand();
    for (int32 I = 0; I < Count; ++I)
    {
        const float A = 2.f * UE_PI * (Offset + (I + Rng.FRandRange(-.47f, .47f)) / Count);
        const FVector Radial(FMath::Cos(A), FMath::Sin(A), 0.);
        const FVector Tangent(-Radial.Y, Radial.X, 0.);
        FSprite& S = Spawn(EKind::Ring, Rng);
        S.Position = WorldAt + Radial * (Size * Rng.FRandRange(.12f, .37f));
        S.Position.Z += Size * .06;
        S.Velocity = Radial * (Size * Rng.FRandRange(1.25f, 2.75f));
        S.Velocity += Tangent * (Size * Rng.FRandRange(-.38f, .38f));
        S.Velocity.Z = Size * Rng.FRandRange(.13f, .32f);
        S.Life = Rng.FRandRange(2.f, 5.f);
        S.Width = Size * Rng.FRandRange(.8f, 1.55f);
        S.Aspect = Rng.FRandRange(.32f, .53f);
        S.Roll *= .04f;
        S.Spin *= .14f;
        S.Opacity = Rng.FRandRange(.35f, .68f);
        S.Darkness = Rng.FRandRange(.02f, .28f);
    }
}

void FPalmHotelDust::Trail(const FVector& WorldAt, const FVector& V, float Size, FRandomStream& Rng)
{
    if (!Planes.IsValid() || Size <= 0.f) return;
    MakeRoom(1);
    FSprite& S = Spawn(EKind::Wake, Rng);
    S.Position = WorldAt - V.GetSafeNormal() * (.42f * Size) + Rng.VRand() * (.14f * Size);
    S.Velocity = V * .16 + Rng.VRand() * (.45f * Size);
    S.Life = Rng.FRandRange(1.f, 2.f);
    S.Width = Size * Rng.FRandRange(.38f, .78f);
    S.Aspect = Rng.FRandRange(.56f, .9f);
    S.Opacity = Rng.FRandRange(.1f, .23f);
    S.Darkness = Rng.FRandRange(0.f, .24f);
}

void FPalmHotelDust::FSprite::Advance(float Dt, float FloorZ, const FVector& Wind)
{
    const float Early = FMath::Clamp(.4f - Time, 0.f, Dt);
    Time += Dt;
    Roll += Spin * Dt;

    const float Phase = Seed * 43.f + Time * (1.6f + Seed);
    const float Curl = Width * (.035f + .23f * FMath::Exp(-1.35f * Time));
    FVector Drift = Wind + FVector(FMath::Cos(Phase), FMath::Sin(Phase * 1.17f), FMath::Sin(Phase)) * Curl;
    if (Kind == EKind::Ring)
    {
        Drift *= .35;
        Drift.Z = -Width * .08;
    }
    else
    {
        Drift.Z += Curl * .45 - (18. + 23. * Seed);
    }

    const float Drag = Kind == EKind::Wake ? 7.f * Dt : 1.1f * Early + 6.5f * (Dt - Early);
    const FVector Next = Drift + (Velocity - Drift) * FMath::Exp(-Drag);
    Position += (Velocity + Next) * (.5f * Dt);
    Velocity = Next;

    const double Ground = FloorZ + .16 * Width * Aspect;
    if (Position.Z < Ground)
    {
        Position.Z = Ground;
        Velocity.Z = FMath::Max(0., Velocity.Z);
    }
}

FTransform FPalmHotelDust::FSprite::Billboard(const FVector& CameraAt) const
{
    FVector Normal = (CameraAt - Position).GetSafeNormal();
    if (Normal.IsNearlyZero()) Normal = FVector::UpVector;
    const FQuat Facing = FRotationMatrix::MakeFromZY(Normal, FVector::UpVector).ToQuat();
    const FQuat Rotation = Facing * FQuat(FVector::UpVector, Roll);
    const float Growth = .42f + .61f * (1.f - FMath::Exp(-4.5f * Time)) + .66f * Time / Life;
    const double Scale = Width * Growth / 100.;
    const double Height = Kind == EKind::Ring ? Aspect + (.88 - Aspect) * Normal.Z * Normal.Z : Aspect;
    return FTransform(Rotation, Position, FVector(Scale, Scale * Height, 1.));
}

void FPalmHotelDust::Tick(float Dt, const FVector& CameraAt, float FloorZ, const FVector& Wind)
{
    UInstancedStaticMeshComponent* Part = Planes.Get();
    if (!Part || Dt < 0.f) return;
    const int32 Previous = DrawOrder.Num();
    Sprites.RemoveAll([Dt](const FSprite& S) { return S.Time + Dt >= S.Life; });
    const int32 Live = Sprites.Num();
    if (Live == 0 && Previous == 0) return;

    DrawOrder.Reset();
    for (int32 I = 0; I < Live; ++I)
    {
        FSprite& S = Sprites[I];
        S.Advance(Dt, FloorZ, Wind);
        S.DistanceSq = FVector::DistSquared(S.Position, CameraAt);
        DrawOrder.Add(I);
    }
    DrawOrder.Sort([this](int32 A, int32 B)
    {
        const double DA = Sprites[A].DistanceSq, DB = Sprites[B].DistanceSq;
        return DA == DB ? A < B : DA > DB;
    });

    for (int32 I = 0; I < Live; ++I)
    {
        const FSprite& S = Sprites[DrawOrder[I]];
        Transforms[I] = S.Billboard(CameraAt);
        const float Age = S.Time / S.Life;
        const float Fade = DustRamp(S.Time / .09f) * DustRamp((1.f - Age) / .68f);
        const float Data[] = { S.Opacity * Fade, Age, S.Seed, S.Darkness };
        Part->SetCustomData(I, MakeArrayView(Data), false);
    }

    const FTransform Hidden = ParkDust(Transforms[0].GetLocation());
    for (int32 I = Live; I < Capacity; ++I) Transforms[I] = Hidden;
    for (int32 I = Live; I < Previous; ++I) Part->SetCustomDataValue(I, 0, 0.f, false);
    Part->BatchUpdateInstancesTransforms(0, Transforms, true, PalmInstancesAnew(), true);
    Part->UpdateBounds();
    if ((Live == 0) != (Previous == 0)) Part->SetVisibility(Live > 0);
}
