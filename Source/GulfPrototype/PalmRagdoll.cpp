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
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmRagdollFloor), false, &Body);
    int32 Tiles = 0;
    for (int32 Ix = -Far; Ix <= Far; ++Ix)
        for (int32 Iy = -Far; Iy <= Far; ++Iy)
        {
            const FVector Off(Ix * Tile, Iy * Tile, 0.);
            if (Reach > 0. && FMath::PointDistToSegment(Off, FVector::ZeroVector, Way * Reach) > Tile * 1.5) continue;
            const FVector At(Centre.X + Off.X, Centre.Y + Off.Y, Feet);
            FHitResult Ground;
            if (!World->LineTraceSingleByObjectType(Ground, At + FVector(0., 0., 60.), At - FVector(0., 0., 250.), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
                continue;
            UBoxComponent* Box = NewObject<UBoxComponent>(Slab);
            Box->SetMobility(EComponentMobility::Static);
            Box->SetBoxExtent(FVector(Tile * .5, Tile * .5, Deep));
            Box->SetCollisionObjectType(ECC_WorldStatic);
            Box->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
            Box->SetCollisionResponseToAllChannels(ECR_Ignore);
            Box->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
            Box->SetGenerateOverlapEvents(false);
            Box->SetCanEverAffectNavigation(false);
            if (Tiles == 0) Slab->SetRootComponent(Box);
            Box->SetWorldLocation(FVector(At.X, At.Y, Ground.ImpactPoint.Z - Deep));
            Box->RegisterComponent();
            ++Tiles;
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
