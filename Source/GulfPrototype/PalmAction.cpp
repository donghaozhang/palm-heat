#include "PalmAction.h"
#include "PalmPierArms.h"
#include "PalmToss.h"
#include "PalmBlastFx.h"
#include "PalmCityState.h"
#include "PalmClips.h"
#include "PalmPackBlast.h"
#include "GulfCharacter.h"
#include "PalmImpactFeedback.h"
#include "PalmPopulation.h"
#include "PalmSound.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "UObject/ConstructorHelpers.h"

void PalmAction::Sound(AActor* Source, FName ID, float Volume)
{
    if (Source) UPalmSound::Play(Source, ID, Source->GetActorLocation(), Volume);
}

FVector PalmAction::Floor(UWorld* World, FVector Position, float Lift, const AActor* Ignore)
{
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmFloor), false, Ignore);
    if (World && World->LineTraceSingleByObjectType(Hit, Position + FVector(0, 0, 220),
        Position - FVector(0, 0, 700), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
        Position.Z = Hit.ImpactPoint.Z;
    Position.Z += Lift;
    return Position;
}

UStaticMesh* PalmAction::EquipmentMesh(FName ID)
{
    const FString Name = ID.ToString();
    if (UStaticMesh* Commission = PalmPierArms::Find(Name)) return Commission;
    const FString Path = TEXT("/Game/PalmHeat/Equipment/") + Name;
    return FPackageName::DoesPackageExist(Path) ? LoadObject<UStaticMesh>(nullptr, *(Path + TEXT(".") + Name)) : nullptr;
}

void PalmAction::Effect(const UObject* World, FName Rows, const FVector& At, const FVector& Way, float Seconds)
{
    if (!UPalmBlastFx::Enabled(World)) return;
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    if (auto* Fx = World->GetWorld()->SpawnActor<APalmBlastFxActor>(At, Way.Rotation(), Params))
        Fx->Begin(TEXT("Shot"), {Rows}, Seconds, nullptr, Way);
}

void PalmAction::BlastDamage(UWorld* World, const FVector& Where, TArray<AActor*> Spared, AActor* Causer, AController* By)
{
    PalmClips::Mark(TEXT("blast"));
    PalmCity::Happened(World, EPalmEvent::Blast, Where, 1.f, Causer);
    const float Near = 260.f, Far = 620.f;
    auto* Hero = Cast<AGulfCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
    if (Hero) Spared.AddUnique(Hero);
    UGameplayStatics::ApplyRadialDamageWithFalloff(World, 160.f, 20.f, Where, Near, Far, 3.f, nullptr, Spared, Causer, By);

    float Hurt = 0.f;
    if (Hero)
    {
        FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmBlastHero), false, Causer);
        Params.AddIgnoredActors(Spared);
        const FVector At = Hero->GetActorLocation();
        if (!World->LineTraceTestByChannel(Where + FVector(0, 0, 20), At, ECC_Visibility, Params))
            Hurt = FMath::GetMappedRangeValueClamped(FVector2f(Near, Far), FVector2f(45.f, 0.f), float(FVector::Dist(Where, At)));
        FRadialDamageEvent Event;           // it throws him away from the blast; the least it may do is Hurt, because the engine takes the rest off for the distance
        Event.Origin = Where;
        Event.Params = FRadialDamageParams(Hurt, Hurt, 0.f, 0.f, 1.f);
        if (Hurt > 0.f) Hero->TakeDamage(Hurt, Event, By, Causer);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_BURST at=%s hero_damage=%.0f"), *Where.ToCompactString(), Hurt);
}

APalmArcadeProjectile::APalmArcadeProjectile()
{
    PrimaryActorTick.bCanEverTick = true;
    Sphere = CreateDefaultSubobject<USphereComponent>(TEXT("ArcadeCollision"));
    SetRootComponent(Sphere);
    Sphere->InitSphereRadius(FPalmToss::Radius);
    Sphere->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Sphere->SetGenerateOverlapEvents(false);
    Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Visual"));
    Visual->SetupAttachment(Sphere);
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Ball(TEXT("/Engine/BasicShapes/Sphere"));
    Visual->SetStaticMesh(Ball.Object);
    Visual->SetRelativeScale3D(FVector(0.15f));
    Motion = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Flight"));
    Motion->UpdatedComponent = Sphere;
    Motion->bRotationFollowsVelocity = true;
}

void APalmArcadeProjectile::Launch(AGulfCharacter* Hero, const FVector& Location, const FVector& Direction, bool bLob, const TArray<AActor*>* Through)
{
    FActorSpawnParameters Params;
    Params.Owner = Hero;
    Params.Instigator = Hero;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* P = Hero->GetWorld()->SpawnActor<APalmArcadeProjectile>(Location, Direction.Rotation(), Params);
    if (!P) return;
    P->bBounce = bLob;
    if (bLob)
    {
        P->Motion->bForceSubStepping = true;
        P->Motion->MaxSimulationTimeStep = .016f;
        P->Motion->MaxSimulationIterations = 10;
        UE_LOG(LogTemp,Display,TEXT("PALM_TOSS launch at=%s left=%d t=%.3f"),
            *Location.ToCompactString(),Hero->GetGrenades(),Hero->GetWorld()->GetTimeSeconds());
    }
    P->Sphere->IgnoreActorWhenMoving(Hero, true);
    P->Motion->bShouldBounce = bLob;
    P->Motion->Bounciness = .35f;
    P->Motion->ProjectileGravityScale = bLob ? 1.f : 0.f;
    P->Motion->Velocity = bLob ? FPalmToss::Velocity(Direction) : Direction * 3300.;
    P->Remaining = bLob ? FPalmToss::Lifetime : 3.f;

    if (Through) for (AActor* Walker : *Through) if (Walker && Walker != Hero)
    {
        P->Sphere->IgnoreActorWhenMoving(Walker, true);
        P->Passed.Add(Walker);
    }
    if (UStaticMesh* Mesh = PalmAction::EquipmentMesh(bLob ? TEXT("W_grenade") : TEXT("P_rocket")))
    {
        P->Visual->SetStaticMesh(Mesh);
        const float Size = FMath::Max(1.f, Mesh->GetBounds().BoxExtent.GetMax() * 2.f);
        P->Visual->SetRelativeScale3D(FVector((bLob ? 15.f : 44.f) / Size));
    }

    if (bLob) PalmCity::Happened(Hero, EPalmEvent::Thrown, Location, 1.f, P);
    UPalmBlastFx::Launched(P, Hero, Location, Direction, bLob);
}

void APalmArcadeProjectile::Tick(float Dt)
{
    Super::Tick(Dt);
    Remaining -= Dt;
    if (Remaining <= 0.f) Burst();
}

void APalmArcadeProjectile::NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp,
    bool bSelfMoved, FVector Location, FVector Normal, FVector Impulse, const FHitResult& Hit)
{
    Super::NotifyHit(MyComp, Other, OtherComp, bSelfMoved, Location, Normal, Impulse, Hit);
    if (bBounce && Other!=GetOwner() && !bFinished)
    {
        // A fast scrape on the pavement may generate several contacts per
        // physics step. Only the speed across the surface drives the sound.
        const double Across=FMath::Abs(FVector::DotProduct(Motion->Velocity,Hit.ImpactNormal));
        const float Now=GetWorld()->GetTimeSeconds();
        if (Now-LastKnock>=.095f && Across>62.)
        {
            LastKnock=Now;
            const float Gain=FMath::Clamp(float(Across/880.),.06f,.32f);
            PalmAction::Sound(this,TEXT("shell_drop"),Gain);
            UE_LOG(LogTemp,Display,TEXT("PALM_TOSS bounce at=%s t=%.3f contact=%.1f gain=%.3f"),
                *GetActorLocation().ToCompactString(),Now,Across,Gain);
        }
    }
    if (!bBounce && Other != GetOwner() && !Passed.Contains(Other)) Burst(&Hit);
}

void APalmArcadeProjectile::Burst(const FHitResult* On)
{
    if (bFinished) return;
    bFinished = true;
    if (bBounce) UE_LOG(LogTemp,Display,TEXT("PALM_TOSS burst at=%s t=%.3f"),
        *GetActorLocation().ToCompactString(),GetWorld()->GetTimeSeconds());
    if (UPalmPackBlast::Enabled(this)) UPalmPackBlast::Blast(this, GetActorLocation(), 620.f, true);
    PalmAction::BlastDamage(GetWorld(), GetActorLocation(), {this}, this, GetInstigatorController());
    if (auto* Feedback = GetWorld()->GetSubsystem<UPalmImpactFeedback>()) Feedback->Blast(GetActorLocation(), On);
    PalmAction::Sound(this, TEXT("explosion_big"), .8f);
    if (auto* Population = APalmPopulation::Find(GetWorld())) Population->BroadcastAlarm(GetActorLocation());

    UPalmBlastFx::Burst(this, bBounce);
    Destroy();
}

APalmPickup::APalmPickup()
{
    PrimaryActorTick.bCanEverTick = true;
    Collision = CreateDefaultSubobject<USphereComponent>(TEXT("PickupRadius"));
    SetRootComponent(Collision);
    Collision->InitSphereRadius(82.f);
    Collision->SetCollisionProfileName(TEXT("OverlapOnlyPawn"));
    Collision->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);     // or the empty air round it would stop bullets
    Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PickupMesh"));
    Visual->SetupAttachment(Collision);
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Box(TEXT("/Engine/BasicShapes/Cube"));
    Visual->SetStaticMesh(Box.Object);
    Visual->SetRelativeScale3D(FVector(.32f, .16f, .17f));
}

void APalmPickup::SetItem(FName Item)
{
    Kind = Item;
    // The model called PK_ammo is damaged, the box of rounds is whole.
    if (auto* Mesh = PalmAction::EquipmentMesh(Item == TEXT("ammo") ? FName(TEXT("PK_rounds")) : FName(*(TEXT("PK_") + Item.ToString()))))
    {
        Visual->SetStaticMesh(Mesh);
        const float Size = FMath::Max(1.f, Mesh->GetBounds().BoxExtent.GetMax() * 2.f);
        Visual->SetRelativeScale3D(FVector(44.f / Size));
        AddActorWorldOffset(FVector(0, 0, -Mesh->GetBounds().Origin.Z * 44.f / Size));      // the rounds lie well above the zero of their model
    }
    else if (auto* Mat = Visual->CreateAndSetMaterialInstanceDynamic(0))
    {
        const FLinearColor Tint = Item == TEXT("medkit") ? FLinearColor(.9f,.2f,.18f)
            : Item == TEXT("cash") ? FLinearColor(.1f,.65f,.3f) : FLinearColor(.17f,.46f,.6f);
        Mat->SetVectorParameterValue(TEXT("Color"), Tint);
    }
}

void APalmPickup::NotifyActorBeginOverlap(AActor* Other)
{
    Super::NotifyActorBeginOverlap(Other);
    auto* Hero = Cast<AGulfCharacter>(Other);
    if (Wait > 0.f || !Hero || Hero->IsDead()) return;
    Hero->AddPickup(Kind);
    SetActorHiddenInGame(true);
    SetActorEnableCollision(false);
    Wait = 35.f;
}

void APalmPickup::Tick(float Dt)
{
    Super::Tick(Dt);
    if (Wait > 0.f)
    {
        Wait -= Dt;
        if (Wait <= 0.f) { SetActorHiddenInGame(false); SetActorEnableCollision(true); }
    }
    else
    {
        Visual->AddLocalRotation(FRotator(0, 36.f * Dt, 0));
        Visual->SetRelativeLocation(FVector(0, 0, 5.f * FMath::Sin(GetWorld()->GetTimeSeconds() * 2.f)));
    }
}
