#include "PalmShoulder.h"
#include "PalmImpactFeedback.h"
#include "PalmMapBeachProps.h"
#include "PalmRoster.h"
#include "PalmSound.h"
#include "PalmWorldDamage.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmShoulder, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarShoulder(TEXT("palm.Shoulder"), 1,
    TEXT("1 = chairs, tables, bags, cartons, boards and cans give way to whoever walks into them, by their weight; 0 = as before, they are walls to everybody on foot."));
TAutoConsoleVariable<int32> CVarShoulderChain(TEXT("palm.Shoulder.Chain"), 1,
    TEXT("1 = a thing that is thrown knocks other light things over and is heard when it lands; 0 = it does neither."));
TAutoConsoleVariable<float> CVarShoulderKg(TEXT("palm.Shoulder.Kg"), 30.f,
    TEXT("The heaviest thing that gives way to somebody on foot, kg (30: a big cafe table does, a litter bin and a pot with a tree do not)."));

constexpr float Man = 80.f;             // kg
constexpr float Light = 12.f;           // up to here a thing flies, from there on it is shoved
constexpr float Scrapes = 2.5f;         // what is shoved lies again after a few steps, however fast he came
constexpr int32 AFrame = 2;             // so many give way in one frame: each of them is a new actor
constexpr int32 KnocksASecond = 8, Deepest = 3;

bool IsSoft(const FPalmBeachPropRow& Row) { return Row.Class == 6; }        // bags and cartons
}

void UPalmShoulder::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!World || !World->HasBegunPlay()) return;
    const bool bTo = CVarShoulder.GetValueOnGameThread() != 0 && FPalmBeachProps::On(World);
    if (bTo != bOn) Turn(bTo);
    if (!bOn) return;
    const double Now = World->GetTimeSeconds();
    if (Now >= LooksAt)
    {
        LooksAt = Now + 1.;
        Lately = 0;
        Listen();
    }

    // The keeper of the loose things has woken them since the last frame. How they go is told here, by their weight.
    for (const FStart& Each : Starts)
        if (AStaticMeshActor* const Body = Each.Body.Get())
        {
            UStaticMeshComponent* const Its = Body->GetStaticMeshComponent();
            if (!Its->IsSimulatingPhysics()) Its->SetSimulatePhysics(true);
            if (Its->BodyInstance.GetMassOverride() > Light) Its->SetLinearDamping(Scrapes);
            Its->SetPhysicsLinearVelocity(Each.Velocity);
            Its->SetPhysicsAngularVelocityInRadians(Each.Spin);
        }
    Starts.Reset();

    int32 Room = AFrame;
    while (Bumps.Num() && Room > 0)
    {
        const FBump Bump = Bumps[0];
        Bumps.RemoveAt(0);
        Give(Bump);
        --Room;
    }
    if (Knocks.Num() && Room > 0)
    {
        const FKnock Knock = Knocks[0];
        Knocks.RemoveAt(0);
        Pass(Knock);
    }
    if (Knocks.Num() > 6) Knocks.SetNum(6);         // a knock that has to wait longer looks as if the thing moved by itself

    for (int32 I = Flying.Num() - 1; I >= 0; --I)
    {
        AStaticMeshActor* const Body = Flying[I].Body.Get();
        if (Body && Now < Flying[I].Since + 6.) continue;
        if (Body) Body->GetStaticMeshComponent()->SetNotifyRigidBodyCollision(false);
        Flying.RemoveAtSwap(I);
    }
}

void UPalmShoulder::Turn(bool bTo)
{
    UWorld* const World = GetWorld();
    bOn = bTo;
    LooksAt = 0.;
    Bumps.Reset();
    Starts.Reset();
    Knocks.Reset();
    Presses.Reset();
    if (FPalmBeachLoose* const Tells = FPalmBeachProps::Loosened(World))
    {
        if (Loose.IsValid()) Tells->Remove(Loose);
        Loose.Reset();
        if (bOn) Loose = Tells->AddUObject(this, &UPalmShoulder::Watch);
    }
    if (!bOn)
    {
        for (const TWeakObjectPtr<UStaticMeshComponent>& Each : NoStep) if (UStaticMeshComponent* const Part = Each.Get()) Part->CanCharacterStepUpOn = ECB_Yes;
        NoStep.Reset();
        for (const FBody& Each : Flying) if (AStaticMeshActor* const Body = Each.Body.Get()) Body->GetStaticMeshComponent()->SetNotifyRigidBodyCollision(false);
        Flying.Reset();
        Pieces = 0;
        UE_LOG(LogPalmShoulder, Display, TEXT("PALM_SHOULDER off: given=%d knocked_on=%d"), Given, Passed);
    }
}

void UPalmShoulder::Listen()
{
    UWorld* const World = GetWorld();
    int32 People = 0;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(World))
        if (ACharacter* const Who = Each.Get(); Who && Who->GetCapsuleComponent())
        {
            Who->GetCapsuleComponent()->OnComponentHit.AddUniqueDynamic(this, &UPalmShoulder::OnBump);
            ++People;
        }
    if (Presses.Num() > 32) Presses.Reset();

    // Nobody climbs a carton by walking on: he runs into it like into the rest. Again when more of the map has come in.
    const float Most = CVarShoulderKg.GetValueOnGameThread();
    int32 Gives = 0;
    const int32 Known = Pieces;
    Pieces = FPalmBeachProps::Each(World, Known, [this, Most, &Gives](UStaticMeshComponent& Part, const FPalmBeachPropRow& Row)
    {
        if (Row.bRides || Row.bCanopy || Row.Start != 0 || Row.Kg > Most) return;
        ++Gives;
        if (Part.CanCharacterStepUpOn != ECB_Yes) return;
        Part.CanCharacterStepUpOn = ECB_No;
        NoStep.Add(&Part);
    });
    if (Pieces == Known) return;
    UE_LOG(LogPalmShoulder, Display, TEXT("PALM_SHOULDER on: pieces=%d give_way=%d most_kg=%.0f chain=%d people=%d"), Pieces, Gives, Most, CVarShoulderChain.GetValueOnGameThread(), People);
}

void UPalmShoulder::OnBump(UPrimitiveComponent* Mine, AActor* Other, UPrimitiveComponent* Theirs, FVector Impulse, const FHitResult& Hit)
{
    auto* const Met = bOn && Bumps.Num() < 8 ? Cast<UStaticMeshComponent>(Theirs) : nullptr;
    auto* const Who = Met && Mine ? Cast<ACharacter>(Mine->GetOwner()) : nullptr;
    const FPalmBeachPropRow* Row = nullptr;
    UStaticMeshComponent* const Part = Who ? FPalmBeachProps::Movable(GetWorld(), Met, CVarShoulderKg.GetValueOnGameThread(), Row) : nullptr;
    const UCharacterMovementComponent* const Legs = Part ? Who->GetCharacterMovement() : nullptr;
    if (!Legs || !Legs->IsMovingOnGround() || Legs->CurrentFloor.HitResult.GetComponent() == Part) return;         // who stands on a table does not knock it over
    if (Bumps.ContainsByPredicate([Part](const FBump& Each) { return Each.Part == Part; })) return;

    FVector Into = -Hit.Normal.GetSafeNormal2D();
    if (Into.IsNearlyZero()) Into = (Part->Bounds.Origin - Who->GetActorLocation()).GetSafeNormal2D();
    // The move is over when this is told, and his velocity is what the piece has left of it. The pace he came with is the one of the frame before.
    FVector Pace = Legs->GetLastUpdateVelocity();
    Pace.Z = 0.;
    const double Now = GetWorld()->GetTimeSeconds();
    // Who only walks along the street goes round what stands there, and a guest must not push the chair away that he comes for: others have to run, or to get no further for a while.
    const bool bHero = Who->IsPlayerControlled(), bLight = Row->Kg <= Light;
    bool bPressed = false;
    if (FVector::DotProduct(Pace, Into) < (bHero && bLight ? 60. : 230.))
    {
        // He stands against it already. A push moves it as well, a table after a moment.
        if (FVector::DotProduct(Legs->GetCurrentAcceleration().GetSafeNormal2D(), Into) < .5) return;
        FPress& Press = Presses.FindOrAdd(Who);
        if (Press.Part != Part || Now > Press.Last + .25) { Press.Part = Part; Press.Since = Now; }
        Press.Last = Now;
        if (Now < Press.Since + (!bHero ? .8 : bLight ? .12 : .4)) return;
        Pace = Into * 170.;
        bPressed = true;
    }
    Bumps.Add({Who, Part, Hit.ImpactPoint, Pace, bPressed});
}

void UPalmShoulder::Give(const FBump& Bump)
{
    UWorld* const World = GetWorld();
    ACharacter* const Who = Bump.Who.Get();
    const FPalmBeachPropRow* Row = nullptr;
    UStaticMeshComponent* const Part = Who ? FPalmBeachProps::Movable(World, Bump.Part.Get(), CVarShoulderKg.GetValueOnGameThread(), Row) : nullptr;
    if (!Part) return;
    const double Began = FPlatformTime::Seconds();
    const FVector Stood = Part->GetComponentLocation();
    TArray<AStaticMeshActor*> Bodies;
    Deep = 0;
    if (!FPalmBeachProps::LoosenAll(World, Part, Bodies)) return;

    auto* const Keeper = World->GetSubsystem<UPalmWorldDebris>();
    const double Pace = Bump.Pace.Size2D();
    const FVector Along = Bump.Pace.GetSafeNormal2D(), Side(-Along.Y, Along.X, 0.);
    float All = 0.f, First = 0.f;
    for (AStaticMeshActor* const Body : Bodies)
    {
        UStaticMeshComponent* const Its = Body->GetStaticMeshComponent();
        const float Kg = FMath::Max(Its->BodyInstance.GetMassOverride(), .5f);       // GetMass complains about a body that does not move yet
        All += Kg;
        if (Keeper)
        {
            // His body goes on pushing it until it is out of his way: the keeper does that for what lies on the ground, and here it is asked for the same.
            Keeper->BeginKnock(nullptr, Body->GetActorTransform());
            Keeper->Track(Body);
            Keeper->EndKnock();
            FHitResult Touch;
            Touch.ImpactNormal = -Along;
            Keeper->OnLooseHit(Its, Who, Who->GetCapsuleComponent(), FVector::ZeroVector, Touch);
        }
        const bool bLight = Kg <= Light, bSoft = Kg < 7.f && Its->Bounds.BoxExtent.Z < 36.;
        const double Tall = 2. * Its->Bounds.BoxExtent.Z;
        const double Go = Pace * (bLight ? 1.15 : .75) * Man / (Man + 1.5 * Kg) + 40.;
        const double Off = FMath::Clamp(FVector::DotProduct(Its->Bounds.Origin - Who->GetActorLocation(), Side) / 45., -1., 1.);
        const FVector Way = (Along + Side * (Off * .6)).GetSafeNormal2D();
        const double Up = !bLight ? 10. : Pace < 220. ? 0. : bSoft ? FMath::Min(Go * .28, 190.) : FMath::Min(Go * .1, 70.);
        // Struck above its middle it goes over forwards; struck beside it, it turns.
        double Over = !bLight ? FMath::Min(Go * .0015, .6) : Pace < 220. ? .25 : FMath::Min(Go * .0065, 4.2);
        if (Tall < 45.) Over *= -.6;
        const FVector Spin = FVector::CrossProduct(FVector::UpVector, Way) * Over + FVector::UpVector * (-Off * FMath::Min(Go * .0045, 2.6))
            + (bSoft && Pace >= 220. ? FMath::VRand() * 2.2 : FVector::ZeroVector);
        if (Starts.IsEmpty()) First = float(Go);
        Starts.Add({Body, Way * Go * (Body == Bodies[0] ? 1. : FMath::FRandRange(.6, .95)) + FVector::UpVector * Up, Spin});
    }

    // The piece stopped him for a frame. He goes on with what it has not taken.
    const float Kept = Man / (Man + 1.5f * All);
    UCharacterMovementComponent* const Legs = Who->GetCharacterMovement();
    if (!Bump.bPressed && Legs && Legs->IsMovingOnGround() && FVector::DotProduct(Legs->GetCurrentAcceleration(), Along) > 0.)
        Legs->Velocity = FVector(Along.X * Pace * Kept, Along.Y * Pace * Kept, Legs->Velocity.Z);
    const auto* const PC = Cast<APlayerController>(Who->GetController());
    if (PC && PC->PlayerCameraManager && Pace > 330. && All > 5.f)
        UPalmCrashCameraModifier::Jolt(*PC->PlayerCameraManager, -Along, FMath::Min(.08f + All * .008f, .32f) * float(Pace) / 600.f);
    Sound(Bump.At, *Row, float(Pace) * .8f);
    ++Given;
    UE_LOG(LogPalmShoulder, Display, TEXT("PALM_SHOULDER give n=%d by=%s label=%s kg=%.1f pace=%.0f kept=%.2f go=%.0f bodies=%d pressed=%d ms=%.2f at=%s"), Given, PC ? TEXT("hero") : TEXT("walker"),
        *Row->Label.ToString(), All, Pace, Kept, First, Bodies.Num(), Bump.bPressed ? 1 : 0, (FPlatformTime::Seconds() - Began) * 1000., *Stood.ToCompactString());
}

// ---- what is thrown

void UPalmShoulder::Watch(AStaticMeshActor* Body)
{
    if (!bOn || !Body || CVarShoulderChain.GetValueOnGameThread() == 0) return;
    UStaticMeshComponent* const Its = Body->GetStaticMeshComponent();
    Its->SetNotifyRigidBodyCollision(true);
    Its->OnComponentHit.AddUniqueDynamic(this, &UPalmShoulder::OnFlies);
    Flying.Add({Body, GetWorld()->GetTimeSeconds(), 0., Deep});
}

void UPalmShoulder::OnFlies(UPrimitiveComponent* Mine, AActor* Other, UPrimitiveComponent* Theirs, FVector Impulse, const FHitResult& Hit)
{
    if (!bOn || !Mine || !Mine->IsSimulatingPhysics()) return;
    const float Kg = FMath::Max(Mine->GetMass(), .5f), Jump = float(Impulse.Size()) / Kg;       // by so much its pace changed; lying or sliding it stays below 20
    if (Jump < 80.f) return;
    FBody* const One = Flying.FindByPredicate([Mine](const FBody& Each) { return Each.Body.Get() == Mine->GetOwner(); });
    if (!One) return;
    const double Now = GetWorld()->GetTimeSeconds();

    const FPalmBeachPropRow* Row = nullptr;
    auto* const Met = Cast<UStaticMeshComponent>(Theirs);
    UStaticMeshComponent* const Part = Met && One->Deep < Deepest ? FPalmBeachProps::Movable(GetWorld(), Met, CVarShoulderKg.GetValueOnGameThread(), Row) : nullptr;
    if (Part && Lately + Knocks.Num() < KnocksASecond && !Knocks.ContainsByPredicate([Part](const FKnock& Each) { return Each.Part == Part; }))
    {
        const double Go = FMath::Min(Jump * 1.3 * Kg / (Kg + FMath::Max(Row->Kg, .5f)), 420.);
        const FVector Way = (Part->Bounds.Origin - Mine->Bounds.Origin).GetSafeNormal2D();
        if (Go > 45. && !Way.IsNearlyZero()) Knocks.Add({Part, Hit.ImpactPoint, Way * Go, One->Deep + 1});
    }
    if (Now < One->Heard + .16) return;
    One->Heard = Now;
    const FPalmBeachPropRow* Own = nullptr;
    FPalmBeachProps::Movable(GetWorld(), Cast<UStaticMeshComponent>(Mine), UE_BIG_NUMBER, Own);
    if (Own) Sound(Mine->Bounds.Origin, *Own, Jump);
}

void UPalmShoulder::Pass(const FKnock& Knock)
{
    UWorld* const World = GetWorld();
    const FPalmBeachPropRow* Row = nullptr;
    UStaticMeshComponent* const Part = FPalmBeachProps::Movable(World, Knock.Part.Get(), CVarShoulderKg.GetValueOnGameThread(), Row);
    if (!Part) return;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(World))         // not from under anybody's feet
        if (const ACharacter* const Who = Each.Get(); Who && Who->GetCharacterMovement() && Who->GetCharacterMovement()->CurrentFloor.HitResult.GetComponent() == Part) return;
    TArray<AStaticMeshActor*> Bodies;
    Deep = Knock.Deep;
    const bool bLoose = FPalmBeachProps::LoosenAll(World, Part, Bodies);
    Deep = 0;
    if (!bLoose) return;
    auto* const Keeper = World->GetSubsystem<UPalmWorldDebris>();
    const double Go = Knock.Go.Size2D();
    const FVector Way = Knock.Go.GetSafeNormal2D();
    for (AStaticMeshActor* const Body : Bodies)
    {
        UStaticMeshComponent* const Its = Body->GetStaticMeshComponent();
        if (Keeper)
        {
            Keeper->BeginKnock(nullptr, Body->GetActorTransform());
            Keeper->Track(Body);
            Keeper->EndKnock();
        }
        Its->SetLinearDamping(.34f);
        Its->SetAngularDamping(.85f);
        Its->SetSimulatePhysics(true);
        Its->SetPhysicsLinearVelocity(Way * Go);
        Its->SetPhysicsAngularVelocityInRadians(FVector::CrossProduct(FVector::UpVector, Way) * FMath::Min(Go * .005, 2.4) + FVector::UpVector * FMath::FRandRange(-1., 1.));
    }
    ++Lately;
    ++Passed;
    Sound(Knock.At, *Row, float(Go));
    UE_LOG(LogPalmShoulder, Display, TEXT("PALM_SHOULDER knock n=%d label=%s kg=%.1f go=%.0f deep=%d bodies=%d at=%s"), Passed, *Row->Label.ToString(), Row->Kg, Go, Knock.Deep, Bodies.Num(),
        *Part->GetComponentLocation().ToCompactString());
}

void UPalmShoulder::Sound(const FVector& At, const FPalmBeachPropRow& Row, float Pace) const
{
    if (CVarShoulderChain.GetValueOnGameThread() == 0) return;
    float Threshold = 0.f, Transfer = 0.f, Spin = 0.f;
    int32 Of = 0;
    bool bAnchored = false;
    FPalmWorldDamage::ClassNumbers(Row.Class, Threshold, Transfer, Spin, Of, bAnchored);
    const TCHAR* const Name = IsSoft(Row) ? TEXT("impact_sand") : EPalmDebrisSurface(Of) == EPalmDebrisSurface::Metal ? TEXT("impact_metal") : TEXT("impact_wood");
    const float Small = FMath::Clamp(1.25f - Row.Kg * .015f, .8f, 1.25f);         // the lighter, the higher
    UPalmSound::Play(this, Name, At, FMath::Clamp(.1f + Pace / 1300.f, .12f, .5f), Small * FMath::FRandRange(.94f, 1.07f));
}
