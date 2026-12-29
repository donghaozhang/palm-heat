#include "PalmRagdoll.h"
#include "PalmMotion.h"
#include "PalmStagger.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "ReferenceSkeleton.h"

namespace
{
const TCHAR* RagdollBodiesPath = TEXT("/Game/Characters/Mannequins/Rigs/PA_Mannequin.PA_Mannequin");
const FName RagdollPelvis(TEXT("pelvis")), RagdollHead(TEXT("head")), RagdollChest(TEXT("spine_03")), RagdollWaist(TEXT("spine_02"));
const FName RagdollThighLeft(TEXT("thigh_l")), RagdollThighRight(TEXT("thigh_r"));
const FName RagdollProfile(TEXT("Ragdoll"));
}

UPhysicsAsset* FPalmRagdoll::Bodies() { return LoadObject<UPhysicsAsset>(nullptr, RagdollBodiesPath); }

void FPalmRagdoll::LayFloor(ACharacter& Body, const FVector& Toward)
{
    UWorld* World = Body.GetWorld();
    const UCapsuleComponent* Capsule = Body.GetCapsuleComponent();
    if (!World || !Capsule) return;
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Spawn.ObjectFlags |= RF_Transient;
    AActor* Slab = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Spawn);
    if (!Slab) return;
    // Small tiles all round him when he only drops, a row of larger ones as far as he flies and slides when he is thrown.
    const FVector Way = Toward.GetSafeNormal2D();
    const double Reach = FMath::Clamp(Toward.Size2D() * 1.3 - 250., 0., 1200.);
    const double Tile = Reach > 0. ? 150. : 90., Deep = 100.;
    const int32 Far = 2 + FMath::CeilToInt32(Reach / Tile);
    const double Feet = Fell.Z - Capsule->GetScaledCapsuleHalfHeight();
    const FVector Centre = Fell + Way * 60.;
    constexpr double StepUp = 25.;        // more than a kerb or a stair, less than a planter
    constexpr double Solid = 1.e9, Nothing = -1.e9;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmRagdollFloor), false, &Body);
    const auto Look = [&](double X, double Y, double From)
    {
        FHitResult Hit;
        if (!World->LineTraceSingleByObjectType(Hit, FVector(X, Y, From), FVector(X, Y, From - 310.), FCollisionObjectQueryParams(ECC_WorldStatic), Params)) return Nothing;
        return Hit.bStartPenetrating ? Solid : double(Hit.ImpactPoint.Z);
    };
    const auto Some = [](double Z) { return Z > Nothing && Z < Solid; };
    int32 Tiles = 0;
    const auto Lay = [&](double X, double Y, double HalfX, double HalfY, double Top)
    {
        UBoxComponent* Box = NewObject<UBoxComponent>(Slab);
        Box->SetMobility(EComponentMobility::Static);
        Box->SetBoxExtent(FVector(HalfX, HalfY, Deep));
        Box->SetCollisionObjectType(ECC_WorldStatic);
        Box->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
        Box->SetCollisionResponseToAllChannels(ECR_Ignore);
        Box->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
        Box->SetGenerateOverlapEvents(false);
        Box->SetCanEverAffectNavigation(false);
        if (Tiles == 0) Slab->SetRootComponent(Box);
        Box->SetWorldLocation(FVector(X, Y, Top - Deep));
        Box->RegisterComponent();
        ++Tiles;
    };
    // The nearest first: a tile in a wall is as high as the street before it, and goes on from there.
    TArray<FIntPoint> Order;
    for (int32 Ix = -Far; Ix <= Far; ++Ix)
        for (int32 Iy = -Far; Iy <= Far; ++Iy)
            if (Reach <= 0. || FMath::PointDistToSegment(FVector(Ix * Tile, Iy * Tile, 0.), FVector::ZeroVector, Way * Reach) <= Tile * 1.5) Order.Add(FIntPoint(Ix, Iy));
    const auto Away = [&](const FIntPoint& Of) { return FMath::Square(Centre.X + Of.X * Tile - Fell.X) + FMath::Square(Centre.Y + Of.Y * Tile - Fell.Y); };
    Order.Sort([&](const FIntPoint& One, const FIntPoint& Two) { return Away(One) < Away(Two); });
    TMap<FIntPoint, double> Seen, Level;        // what a look down found, four to a tile's side; and how high the street is at a tile
    const auto At = [&](const FIntPoint& Of, int32 A, int32 B)
    {
        const FIntPoint Key(Of.X * 4 + A, Of.Y * 4 + B);
        if (const double* Known = Seen.Find(Key)) return *Known;
        return Seen.Add(Key, Look(Centre.X + Key.X * Tile * .25, Centre.Y + Key.Y * Tile * .25, Feet + 60.));
    };
    for (const FIntPoint& Of : Order)
    {
        const double X = Centre.X + Of.X * Tile, Y = Centre.Y + Of.Y * Tile;
        const auto Street = [&]()
        {
            // From the street that is known beside it, or from his feet: what is not climbed that way is a wall, and he lies beside it.
            double Best = Away(Of), FromX = Fell.X, FromY = Fell.Y, Z = Feet;
            for (int32 A = -1; A <= 1; ++A)
                for (int32 B = -1; B <= 1; ++B)
                {
                    const FIntPoint Next(Of.X + A, Of.Y + B);
                    const double* Known = Level.Find(Next);
                    if (!Known || Away(Next) >= Best) continue;
                    Best = Away(Next);
                    FromX = Centre.X + Next.X * Tile;
                    FromY = Centre.Y + Next.Y * Tile;
                    Z = *Known;
                }
            const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FMath::Sqrt(FMath::Square(X - FromX) + FMath::Square(Y - FromY)) / 15.));
            bool bWall = false;
            for (int32 Step = 1; Step <= Steps; ++Step)
            {
                const double GoX = FromX + (X - FromX) * Step / Steps, GoY = FromY + (Y - FromY) * Step / Steps;
                double Found = Look(GoX, GoY, Z + StepUp);
                if (Found == Solid && !bWall)
                {
                    Found = Look(GoX, GoY, Z + 60.);        // a planter before the wall
                    bWall = Found == Solid;
                }
                if (!Some(Found)) continue;
                Z = Found;
                bWall = false;
            }
            return Z;
        };
        double Top = At(Of, 0, 0);
        if (Away(Of) < FMath::Square(260.))
        {
            // A planter, a terrace or stairs under a part of it: as high there as they are, and no higher beside them.
            const double Corner[4] = { At(Of, -2, -2), At(Of, 2, 2), At(Of, -2, 2), At(Of, 2, -2) };
            double Low = Solid, High = Nothing;
            bool bEven = Some(Top), bWallIn = false;
            for (const double Z : { Top, Corner[0], Corner[1], Corner[2], Corner[3] })
            {
                bEven &= Some(Z);
                bWallIn |= Z == Solid;
                if (Some(Z)) { Low = FMath::Min(Low, Z); High = FMath::Max(High, Z); }
            }
            if (bEven) bEven = FMath::Abs(Corner[0] + Corner[1] - 2. * Top) <= 4. && FMath::Abs(Corner[2] + Corner[3] - 2. * Top) <= 4.;        // a slope
            if (!bEven && (High > Low + StepUp || (bWallIn && High > Nothing)))        // before a wall there may be a planter too narrow to be met by five looks
            {
                double Part[4][4];
                bool bAny = false;
                for (int32 A = 0; A < 4; ++A)
                    for (int32 B = 0; B < 4; ++B)
                    {
                        Part[A][B] = Nothing;
                        bool bWall = false;
                        for (int32 C = 0; C < 4; ++C)
                        {
                            const double Z = At(Of, A - 2 + (C & 1), B - 2 + (C >> 1));
                            bWall |= Z == Solid;
                            if (Some(Z)) Part[A][B] = FMath::Max(Part[A][B], Z);
                        }
                        if (Part[A][B] == Nothing && bWall) Part[A][B] = Solid;
                        bAny |= Part[A][B] == Solid;
                    }
                const double Beside = Some(Top) ? Top : bAny ? Street() : Low;
                Level.Add(Of, Beside);
                bool bLaid[4][4] = {};
                for (int32 A = 0; A < 4; ++A)
                    for (int32 B = 0; B < 4; ++B)
                    {
                        if (bLaid[A][B]) continue;
                        const double Z = Part[A][B];
                        if (Z == Nothing) continue;
                        const auto Same = [&](int32 I, int32 J) { return !bLaid[I][J] && FMath::Abs(Part[I][J] - Z) <= 1.; };
                        int32 Wide = 1, Long = 1;
                        while (B + Wide < 4 && Same(A, B + Wide)) ++Wide;
                        for (bool bGoes = true; bGoes && A + Long < 4;)
                        {
                            for (int32 J = B; J < B + Wide; ++J) bGoes &= Same(A + Long, J);
                            if (bGoes) ++Long;
                        }
                        for (int32 I = A; I < A + Long; ++I)
                            for (int32 J = B; J < B + Wide; ++J) bLaid[I][J] = true;
                        Lay(X + (A + Long * .5 - 2.) * Tile * .25, Y + (B + Wide * .5 - 2.) * Tile * .25, Long * Tile * .125, Wide * Tile * .125, Z == Solid ? Beside : Z);
                    }
                continue;
            }
        }
        if (Top == Nothing) continue;
        if (Top == Solid) Top = Street();
        Level.Add(Of, Top);
        Lay(X, Y, Tile * .5, Tile * .5, Top);
    }
    if (Tiles == 0) Slab->Destroy();
    else
    {
        Slab->SetLifeSpan(900.f);
        Floor = Slab;
    }
}

bool FPalmRagdoll::Begin(ACharacter& Body, const FVector& Velocity, const FVector& ChestMore)
{
    USkeletalMeshComponent* Leader = Body.GetMesh();
    UCapsuleComponent* Capsule = Body.GetCapsuleComponent();
    UCharacterMovementComponent* Move = Body.GetCharacterMovement();
    if (bLimp || !Leader || !Capsule || !Move || !Leader->GetSkeletalMeshAsset()) return false;
    if (!Leader->GetPhysicsAsset())
    {

        UPhysicsAsset* Asset = Bodies();
        if (!Asset) return false;
        Leader->SetPhysicsAsset(Asset, true);
    }
    PalmStagger::Rest(Body);        // nobody else poses him from here on, and what is kept below is his own
    MeshLocation = Leader->GetRelativeLocation();
    MeshRotation = Leader->GetRelativeRotation();
    CapsuleCollision = Capsule->GetCollisionEnabled();
    KinematicUpdate = int32(Leader->KinematicBonesUpdateType.GetValue());
    bRateOptimizations = Leader->bEnableUpdateRateOptimizations;
    Fell = Body.GetActorLocation();

    Move->StopMovementImmediately();
    Move->DisableMovement();
    Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    Leader->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
    Leader->bEnableUpdateRateOptimizations = false;
    Leader->KinematicBonesUpdateType = EKinematicBonesUpdateToPhysics::SkipSimulatingBones;

    Leader->SetCollisionProfileName(RagdollProfile);
    Leader->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    // The limbs begin where the picture has them: a man who reels or lies is not where his clip is.
    if (PalmStagger::IsOn()) Leader->UpdateKinematicBonesToAnim(Leader->GetComponentSpaceTransforms(), ETeleportType::TeleportPhysics, false, EAllowKinematicDeferral::DisallowDeferral);
    Leader->SetAllBodiesSimulatePhysics(true);
    Leader->SetSimulatePhysics(true);
    Leader->WakeAllRigidBodies();
    if (Leader->Bodies.Num() == 0 || !Leader->IsSimulatingPhysics())
    {

        Leader->SetAllBodiesSimulatePhysics(false);
        Leader->SetSimulatePhysics(false);
        Leader->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
        Leader->AttachToComponent(Capsule, FAttachmentTransformRules::KeepWorldTransform);
        Leader->SetRelativeLocationAndRotation(MeshLocation, MeshRotation, false, nullptr, ETeleportType::TeleportPhysics);
        Leader->KinematicBonesUpdateType = EKinematicBonesUpdateToPhysics::Type(KinematicUpdate);
        Leader->bEnableUpdateRateOptimizations = bRateOptimizations;
        Capsule->SetCollisionEnabled(CapsuleCollision);
        Move->SetMovementMode(MOVE_Walking);
        return false;
    }
    // Limbs that turn as if in oil: no shivering on the ground, and none that is under it is shot out again.
    for (FBodyInstance* Limb : Leader->Bodies)
        if (Limb && PalmStagger::IsOn())
        {
            Limb->LinearDamping = .12f;
            Limb->AngularDamping = 2.2f;
            Limb->UpdateDampingProperties();
            Limb->SetMaxDepenetrationVelocity(140.f);
        }
    Leader->SetAllPhysicsLinearVelocity(Velocity);
    if (!ChestMore.IsNearlyZero()) Leader->AddImpulseToAllBodiesBelow(ChestMore, RagdollWaist, true, true);
    LayFloor(Body, Velocity);
    bLimp = true;
    bAsleep = bPutBack = false;
    Age = Still = 0.f;
    Hips = Rest = Leader->GetSocketLocation(RagdollPelvis);
    Lowest = float(Hips.Z);
    return true;
}

void FPalmRagdoll::Follow(ACharacter& Body, float Dt, float RestCm, float RestSeconds, float SimMost)
{
    USkeletalMeshComponent* Leader = Body.GetMesh();
    if (!bLimp || !Leader) return;
    Age += Dt;
    const FVector Now = Leader->GetSocketLocation(RagdollPelvis);
    Hips = Now;
    Lowest = FMath::Min(Lowest, float(Now.Z));

    Body.SetActorLocation(FVector(Now.X, Now.Y, Now.Z + 70.), false, nullptr, ETeleportType::TeleportPhysics);
    if (bAsleep) return;
    if (FVector::DistSquared(Now, Rest) > FMath::Square(RestCm))
    {
        Rest = Now;
        Still = 0.f;
    }
    else Still += Dt;
    if (Still >= RestSeconds || Age >= SimMost)
    {
        Leader->PutAllRigidBodiesToSleep();
        bAsleep = true;
    }
}

bool FPalmRagdoll::Rise(ACharacter& Body, FPalmMotionDriver& Motion, float BlendSeconds)
{
    USkeletalMeshComponent* Leader = Body.GetMesh();
    UCapsuleComponent* Capsule = Body.GetCapsuleComponent();
    UCharacterMovementComponent* Move = Body.GetCharacterMovement();
    UWorld* World = Body.GetWorld();
    if (!bLimp || !Leader || !Capsule || !Move || !World) return false;
    bLimp = bAsleep = false;
    if (AActor* Slab = Floor.Get()) Slab->Destroy();
    Floor.Reset();

    const FVector HipsAt = Leader->GetSocketLocation(RagdollPelvis);
    FVector Along = Leader->GetSocketLocation(RagdollHead) - HipsAt;
    Along.Z = 0.;
    const FVector BodyUp = (Leader->GetSocketLocation(RagdollChest) - HipsAt).GetSafeNormal();
    const FVector BodyRight = (Leader->GetSocketLocation(RagdollThighRight) - Leader->GetSocketLocation(RagdollThighLeft)).GetSafeNormal();
    const bool bFaceUp = FVector::CrossProduct(BodyRight, BodyUp).Z > 0.;
    if (Along.SizeSquared() < 1.) Along = Body.GetActorForwardVector();
    Along = Along.GetSafeNormal2D(1.e-4, FVector::ForwardVector);
    const FVector Face = bFaceUp ? -Along : Along;
    const float Half = Capsule->GetScaledCapsuleHalfHeight();
    FVector Stand = FVector(HipsAt.X, HipsAt.Y, HipsAt.Z);
    FHitResult Ground;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmRise), false, &Body);
    const bool bGround = World->LineTraceSingleByObjectType(Ground, HipsAt + FVector(0., 0., 60.), HipsAt - FVector(0., 0., 400.),
        FCollisionObjectQueryParams(ECC_WorldStatic), Params);
    if (bGround && Ground.ImpactPoint.Z > Fell.Z - Half - 300.) Stand.Z = Ground.ImpactPoint.Z + Half + 2.4;
    else
    {

        Stand = Fell;
        bPutBack = true;
    }

    const int32 Count = Leader->GetNumBones();
    TArray<FTransform> InWorld;
    InWorld.SetNumUninitialized(Count);
    for (int32 I = 0; I < Count; ++I) InWorld[I] = Leader->GetBoneTransform(I);

    Leader->SetAllBodiesSimulatePhysics(false);
    Leader->SetSimulatePhysics(false);
    Leader->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
    Leader->KinematicBonesUpdateType = EKinematicBonesUpdateToPhysics::Type(KinematicUpdate);
    Leader->bEnableUpdateRateOptimizations = bRateOptimizations;
    Body.SetActorLocationAndRotation(Stand, FRotator(0., Face.Rotation().Yaw, 0.), false, nullptr, ETeleportType::TeleportPhysics);
    Leader->AttachToComponent(Capsule, FAttachmentTransformRules::KeepWorldTransform);
    Leader->SetRelativeLocationAndRotation(MeshLocation, MeshRotation, false, nullptr, ETeleportType::TeleportPhysics);
    Capsule->SetCollisionEnabled(CapsuleCollision);
    Move->SetMovementMode(MOVE_Walking);
    Move->Velocity = FVector::ZeroVector;

    const FReferenceSkeleton& Skeleton = Leader->GetSkeletalMeshAsset()->GetRefSkeleton();
    const FTransform Component = Leader->GetComponentTransform();
    TArray<FTransform> Pose;
    Pose.SetNumUninitialized(Count);
    for (int32 I = 0; I < Count; ++I)
    {
        const int32 Parent = Skeleton.GetParentIndex(I);
        if (Parent == INDEX_NONE) Pose[I] = Skeleton.GetRefBonePose().IsValidIndex(I) ? Skeleton.GetRefBonePose()[I] : FTransform::Identity;
        else if (Skeleton.GetParentIndex(Parent) == INDEX_NONE) Pose[I] = InWorld[I].GetRelativeTransform(Pose[Parent] * Component);
        else Pose[I] = InWorld[I].GetRelativeTransform(InWorld[Parent]);
        Pose[I].NormalizeRotation();
    }
    Motion.RiseFrom(MoveTemp(Pose), BlendSeconds);
    return true;
}

bool FPalmRagdoll::Lies(const ACharacter& Body, TArray<FTransform>& Bones)
{
    const USkeletalMeshComponent* Leader = Body.GetMesh();
    Bones.Reset();
    if (!Leader) return true;
    for (int32 I = 0; I < Leader->GetNumBones(); ++I) Bones.Add(Leader->GetBoneTransform(I));
    const FVector Up = Leader->GetSocketLocation(RagdollChest) - Leader->GetSocketLocation(RagdollPelvis), Right = Leader->GetSocketLocation(RagdollThighRight) - Leader->GetSocketLocation(RagdollThighLeft);
    return FVector::CrossProduct(Right, Up).Z > 0.;
}

void FPalmRagdoll::ShowNow(ACharacter& Body)
{

    if (USkeletalMeshComponent* Leader = Body.GetMesh())
    {
        Leader->TickAnimation(0.f, false);
        Leader->RefreshBoneTransforms();
    }
}
