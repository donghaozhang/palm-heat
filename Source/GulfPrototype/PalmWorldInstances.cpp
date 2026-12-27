#include "PalmWorldInstances.h"
#include "PalmWorldDamage.h"
#include "Engine/DamageEvents.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarInstancesQuick(TEXT("palm.Instances.Quick"), 1,
    TEXT("1 = the links of the crawler's tracks, chips off a wall and the dust of a falling house only hand their new places to the renderer. 0 = each of these parts is built anew in every frame it moves, as before."));

bool PalmInstancesAnew()
{
    const bool bQuick = CVarInstancesQuick.GetValueOnGameThread() != 0;
    static int32 Said = -1;
    if (Said != int32(bQuick))
    {
        Said = int32(bQuick);
        UE_LOG(LogTemp, Display, TEXT("PALM_INSTANCES quick=%d users=tracks,chips,dust"), Said);
    }
    return !bQuick;
}

APalmWorldInstances::APalmWorldInstances()
{
    PrimaryActorTick.bCanEverTick = false;
    Instances = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("Instances"));
    SetRootComponent(Instances);
    Instances->SetMobility(EComponentMobility::Static);
    Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Instances->SetCanEverAffectNavigation(false);
}

float APalmWorldInstances::TakeDamage(float Damage, const FDamageEvent& Event, AController* Instigator, AActor* Source)
{
    if (Event.IsOfType(FPointDamageEvent::ClassID))
    {
        const auto& Point = static_cast<const FPointDamageEvent&>(Event);
        FPalmWorldDamage::TryPointDamage(Point.HitInfo, Point.ShotDirection, Damage, Source);
    }
    return Super::TakeDamage(Damage, Event, Instigator, Source);
}
