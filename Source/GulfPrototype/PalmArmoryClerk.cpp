#include "PalmArmory.h"

#include "GulfCharacter.h"
#include "PalmMotion.h"
#include "Animation/AnimSequence.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
constexpr double ClerkYaw = 110.;
constexpr double ClerkReach = 3060.;

void StaffOnly(AActor& Owner, const FTransform& Frame, FVector Centre, FVector Radius)
{
    // Prevent vaulting behind the till. The player's camera, the wall previews
    // and the target traces must still see past the counter.
    UBoxComponent* Gate = NewObject<UBoxComponent>(&Owner, NAME_None, RF_Transient);
    Owner.AddInstanceComponent(Gate);
    Gate->SetMobility(EComponentMobility::Movable);
    Gate->SetupAttachment(Owner.GetRootComponent());
    Gate->SetRelativeTransform((FTransform(Centre) * Frame).GetRelativeTransform(Owner.GetActorTransform()));
    Gate->InitBoxExtent(Radius);
    Gate->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Gate->SetCollisionResponseToAllChannels(ECR_Ignore);
    Gate->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
    Gate->SetGenerateOverlapEvents(false);
    Gate->SetCanEverAffectNavigation(false);
    Gate->RegisterComponent();
}
}

void FPalmArmory::Staff(AActor& Holder)
{
    StaffOnly(Holder, Frame, {-373., 564., 161.}, {178., 116., 161.});
    StaffOnly(Holder, Frame, {-651., 268., 161.}, {93., 386., 161.});
    const AGulfCharacter* Roster = GetDefault<AGulfCharacter>();
    const FGulfPreset* Look = Roster->GetConfiguredPreset(14);
    USkeletalMesh* Base = Roster->GetMesh()->GetSkeletalMeshAsset();
    if (!Look || !Base || !Base->GetSkeleton() || !Look->Asset.LoadSynchronous()) return;
    TMap<FName, TObjectPtr<UAnimSequence>> Clips;
    TMap<FName, float> Speeds;
    const FName Family = Look->Asset.ToSoftObjectPath().GetLongPackageName().Contains(TEXT("/Female/"))
        ? FName(TEXT("Female")) : FName(TEXT("Male"));
    GetMutableDefault<UPalmMotionLibrary>()->LoadFamily(Family, UPalmMotionLibrary::ActivePlan(),
        Base->GetSkeleton(), Clips, Speeds);
    Stand = Clips.FindRef(TEXT("Idle")).Get();
    Greet = Clips.FindRef(TEXT("Wave")).Get();
    Talk = Clips.FindRef(TEXT("Talk")).Get();
    if (!Stand.IsValid()) return;

    auto Body = [&](USceneComponent* Parent)
    {
        auto* Part = NewObject<USkeletalMeshComponent>(&Holder, NAME_None, RF_Transient);
        Holder.AddInstanceComponent(Part);
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetupAttachment(Parent);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        Part->SetReceivesDecals(false);
        Part->SetCullDistance(ClerkReach - 210.);
        return Part;
    };

    USkeletalMeshComponent* Rig = Body(Holder.GetRootComponent());
    // Stand on the service side of the return, between bays 2 and 3.
    // That keeps the lower displays visible even in the greeting pose.
    const FVector Feet = Frame.TransformPosition(FVector(-456., 580., 1.2));
    const FTransform Pose(FRotator(0., ClerkYaw - 90., 0.), Feet);
    Rig->SetRelativeTransform(Pose.GetRelativeTransform(Holder.GetActorTransform()));
    Rig->SetSkeletalMeshAsset(Base);
    Rig->SetCastShadow(false);
    Rig->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Rig->SetAnimInstanceClass(UPalmMotionAnimInstance::StaticClass());
    Rig->SetVisibility(false);
    Rig->RegisterComponent();
    auto* Driver = Cast<UPalmMotionAnimInstance>(Rig->GetAnimInstance());
    if (!Driver) { Rig->DestroyComponent(); return; }
    Driver->bRootLock = true;
    Driver->SetMotion(Stand.Get(), true, .94f, false, .23f, 0.f);

    USkeletalMeshComponent* Outfit = Body(Rig);
    if (!AGulfCharacter::FitOutfit(Rig, Outfit, *Look))
    {
        Outfit->DestroyComponent();
        Rig->DestroyComponent();
        return;
    }
    Outfit->RegisterComponent();
    Clerk = Rig;
    UE_LOG(LogTemp, Display, TEXT("PALM_STORE attendant=%s welcome=%d talk=%d"),
        *Outfit->GetSkeletalMeshAsset()->GetName(), Greet.IsValid(), Talk.IsValid());
}

void FPalmArmory::Attend(double Now)
{
    USkeletalMeshComponent* Rig = Clerk.Get();
    if (!Rig || !Rig->GetWorld()) return;
    const auto* PC = Rig->GetWorld()->GetFirstPlayerController();
    const auto* Lens = PC ? PC->PlayerCameraManager.Get() : nullptr;
    const FVector Feet = Rig->GetComponentLocation();
    const bool bNear = Lens && FVector::DistSquared(Lens->GetCameraLocation(), Feet) < FMath::Square(ClerkReach);
    if (Rig->IsComponentTickEnabled() != bNear) Rig->SetComponentTickEnabled(bNear);
    if (!bNear) { bServed = false; return; }
    auto* Anim = Cast<UPalmMotionAnimInstance>(Rig->GetAnimInstance());
    if (!Anim || !Stand.IsValid()) return;

    const auto* Player = Cast<AGulfCharacter>(PC->GetPawn());
    const FVector P = Player ? Player->GetActorLocation() : FVector::ZeroVector;
    const FVector Local = Frame.InverseTransformPosition(P);
    const bool bCustomer = Player && InShowroom(P) && Local.Y > -117. && Local.X > -553.;
    const float Dt = FMath::Min(.1f, Rig->GetWorld()->GetDeltaSeconds());
    const float Yaw = bCustomer ? float(FMath::FindDeltaAngleDegrees(ClerkYaw, (P - Feet).Rotation().Yaw)) : 0.f;
    Anim->GazeYaw = FMath::FInterpTo(Anim->GazeYaw, FMath::Clamp(Yaw, -43.f, 43.f), Dt, 5.f);
    if (Now >= GestureUntil)
    {
        UAnimSequence* Next = nullptr;
        if (bCustomer && !bServed && Now >= WelcomeAfter)
        {
            const bool bAtDesk = AtCounter(P);
            Next = bAtDesk ? Talk.Get() : Greet.Get();
            WelcomeAfter = Now + 15.;
            bServed = true;
            UE_LOG(LogTemp, Display, TEXT("PALM_STORE welcome=%s"), *GetNameSafe(Next));
        }
        if (Next)
        {
            Anim->SetMotion(Next, false, 1.f, false, 0.f, .23f);
            GestureUntil = Now + FMath::Max(.4f, Next->GetPlayLength() - .18f);
        }
        else if (Anim->ActiveSequence != Stand.Get())
            Anim->SetMotion(Stand.Get(), true, .94f, false, .23f, .32f);
    }
    if (!Player || !InShowroom(P)) bServed = false;
}
