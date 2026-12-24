// Reads what the game needs for the first time in the middle of the play while the picture is still black, and keeps it until the level ends:
// the weapons, the walk with a raised weapon, the materials of a wrecked car and of a broken house. Whatever is drawn is also drawn once, too small to be
// seen: in the editor's program a pipeline is only made when something is first drawn with it, and that stops the picture for a moment.
// The sounds have PalmSound for this, the explosions and flashes PalmBlastFx.
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/PackageName.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmPreload, Log, All);

namespace
{
const TCHAR* const Guns[] = { TEXT("pistol"), TEXT("smg"), TEXT("shotgun"), TEXT("rifle"), TEXT("revolver"), TEXT("rpg") };     // W_ in his hand, FP_ over the sights
const TCHAR* const Things[] = { TEXT("W_grenade"), TEXT("P_rocket"), TEXT("PK_ammo"), TEXT("PK_rounds"), TEXT("PK_medkit"), TEXT("PK_vest"), TEXT("PK_cash") };

// On a model of its own; as a swarm of instances, which takes other pipelines; laid over the paint of a car.
const TCHAR* const Plain[] = { TEXT("MI_LB_Bar"), TEXT("MI_LB_Frame"), TEXT("MI_LB_Cut"), TEXT("MI_LB_Rubble"), TEXT("MI_LB_Crack"),
    TEXT("MI_HN_Cut"), TEXT("MI_HN_Rubble"), TEXT("MI_HN_Crack"), TEXT("MI_HN_Bar") };
const TCHAR* const Swarm[] = { TEXT("M_LB_Spark"), TEXT("M_LB_Dust"), TEXT("MI_LB_Debris"), TEXT("MI_LB_Brick"), TEXT("MI_LB_White"), TEXT("MI_LB_Glass"),
    TEXT("M_HN_Dust"), TEXT("MI_HN_Debris"), TEXT("MI_HN_Brick"), TEXT("MI_HN_White"), TEXT("M_HN_Glass") };
const TCHAR* const Over[] = { TEXT("/Game/PalmDetail/M_RoninWear"), TEXT("/Game/PalmHeat/HotelNew/M_LB_CarDust") };

TSharedPtr<FStreamableHandle> Held;

FString Equipment(const FString& Name) { return TEXT("/Game/PalmHeat/Equipment/") + Name; }
FString House(const FString& Name) { return TEXT("/Game/PalmHeat/HotelNew/") + Name; }
FSoftObjectPath PathOf(const FString& Package) { return FSoftObjectPath(Package + TEXT(".") + FPackageName::GetShortName(Package)); }

TArray<FSoftObjectPath> Wanted()
{
    TArray<FString> All;
    for (const TCHAR* Gun : Guns) { All.Add(Equipment(FString(TEXT("W_")) + Gun)); All.Add(Equipment(FString(TEXT("FP_")) + Gun)); }
    for (const TCHAR* Thing : Things) All.Add(Equipment(Thing));
    for (const TCHAR* Kind : { TEXT("Pistol"), TEXT("Rifle") })
    {
        All.Add(FString::Printf(TEXT("/Game/Characters/Mannequins/Anims/%s/MF_%s_Idle_ADS"), Kind, Kind));
        for (const TCHAR* Pace : { TEXT("Walk"), TEXT("Jog") })
            for (const TCHAR* Way : { TEXT("Fwd"), TEXT("Right"), TEXT("Left"), TEXT("Bwd") })
                All.Add(FString::Printf(TEXT("/Game/Characters/Mannequins/Anims/%s/%s/MF_%s_%s_%s"), Kind, Pace, Kind, Pace, Way));
    }
    for (const TCHAR* Name : Plain) All.Add(House(Name));
    for (const TCHAR* Name : Swarm) All.Add(House(Name));
    for (const TCHAR* Name : Over) All.Add(Name);
    // Birds that fly up: a sound PalmSound does not read beforehand, and mostly it is a blast that frightens them.
    for (const TCHAR* Name : { TEXT("cloth_rustle"), TEXT("cloth_rustle_2"), TEXT("cloth_rustle_3") }) All.Add(FString(TEXT("/Game/PalmHeat/Audio/")) + Name);
    TArray<FSoftObjectPath> Out;
    for (const FString& Package : All) if (FPackageName::DoesPackageExist(Package)) Out.Add(PathOf(Package));
    return Out;
}

int32 DrawOnce(UWorld& World)
{
    const APlayerCameraManager* Lens = UGameplayStatics::GetPlayerCameraManager(&World, 0);
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (!Lens || !Cube) return 0;
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    AActor* Show = World.SpawnActor<AActor>(Params);
    if (!Show) return 0;
    USceneComponent* Root = NewObject<USceneComponent>(Show);
    Show->SetRootComponent(Root);
    Root->RegisterComponent();
    Show->SetActorLocation(Lens->GetCameraLocation() + Lens->GetCameraRotation().Vector() * 200.);
    Show->SetActorScale3D(FVector(.002));
    Show->SetLifeSpan(.5f);
    int32 Shown = 0;
    auto Put = [&](UClass* Class, UStaticMesh* Mesh, UMaterialInterface* Skin, UMaterialInterface* Film)
    {
        if (!Mesh) return;
        UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Show, Class);
        Part->SetMobility(EComponentMobility::Movable);
        Part->SetStaticMesh(Mesh);
        if (Skin) Part->SetMaterial(0, Skin);
        if (Film) Part->SetOverlayMaterial(Film);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        Part->SetupAttachment(Root);
        if (auto* Many = Cast<UInstancedStaticMeshComponent>(Part)) Many->AddInstance(FTransform::Identity);
        Part->RegisterComponent();
        ++Shown;
    };
    auto Skin = [](const FString& Package) { return Cast<UMaterialInterface>(PathOf(Package).ResolveObject()); };
    auto Model = [](const FString& Name) { return Cast<UStaticMesh>(PathOf(Equipment(Name)).ResolveObject()); };
    UClass* const One = UStaticMeshComponent::StaticClass();
    for (const TCHAR* Gun : Guns) { Put(One, Model(FString(TEXT("W_")) + Gun), nullptr, nullptr); Put(One, Model(FString(TEXT("FP_")) + Gun), nullptr, nullptr); }
    for (const TCHAR* Thing : Things) Put(One, Model(Thing), nullptr, nullptr);
    for (const TCHAR* Name : Plain) if (UMaterialInterface* M = Skin(House(Name))) Put(One, Cube, M, nullptr);
    for (const TCHAR* Name : Swarm) if (UMaterialInterface* M = Skin(House(Name))) Put(UInstancedStaticMeshComponent::StaticClass(), Cube, M, nullptr);
    for (const TCHAR* Name : Over) if (UMaterialInterface* M = Skin(Name)) Put(One, Cube, nullptr, M);
    return Shown;
}

void Begin(UWorld& World)
{
    TArray<FSoftObjectPath> Paths = Wanted();
    const int32 Num = Paths.Num();
    Held = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths), FStreamableDelegate::CreateWeakLambda(&World, [&World, Num, Began = FPlatformTime::Seconds()]
    {
        const double Ms = 1000. * (FPlatformTime::Seconds() - Began);
        const int32 Shown = DrawOnce(World);
        UE_LOG(LogPalmPreload, Display, TEXT("PALM_PRELOAD wanted=%d shown=%d ms=%.0f t=%.1f"), Num, Shown, Ms, World.GetTimeSeconds());
        // Once more in the light he plays in, together with the explosions: the camera may have jumped away from the first ones before they were drawn.
        FTimerHandle Again;
        World.GetTimerManager().SetTimer(Again, FTimerDelegate::CreateWeakLambda(&World, [&World] { DrawOnce(World); }), FMath::Max(8.f - World.GetTimeSeconds(), 1.f), false);
    }));
}

// Not EndOfEngineInit: the engine opens the first level before that phase, and this would never hear of it.
FDelayedAutoRegisterHelper Register(EDelayedRegisterRunPhase::ObjectSystemReady, []
{
    FWorldDelegates::OnWorldInitializedActors.AddLambda([](const FActorsInitializedParams& In)
    {
        if (In.World && In.World->IsGameWorld() && In.World->GetNetMode() != NM_DedicatedServer) Begin(*In.World);
    });
    FWorldDelegates::OnWorldCleanup.AddLambda([](UWorld* World, bool, bool) { if (World && World->IsGameWorld()) Held.Reset(); });
});
}
