// Reads what the game needs for the first time in the middle of the play while the picture is still black, and keeps it until the level ends:
// the weapons, the walk with a raised weapon, the materials of a wrecked car and of a broken house. Whatever is drawn is also drawn once, too small to be
// seen: in the editor's program a pipeline is only made when something is first drawn with it, and that stops the picture for a moment.
// The sounds have PalmSound for this, the explosions and flashes PalmBlastFx.
#include "Camera/PlayerCameraManager.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/PackageName.h"
#include "PalmMap.h"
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

// Our own materials, each on the kind of thing that wears it: what comes near him for the first time in the play - a car, a face, a shop front - would have to
// read its material from the disk with the picture waiting. A name that is not in the package is left out.
const TCHAR* const OnParts[] = { TEXT("M_PalmCarPaint"), TEXT("M_PalmCarTrim"), TEXT("M_PalmGlazing"), TEXT("M_PalmDash"), TEXT("M_PalmWheel"),
    TEXT("M_PalmLamp"), TEXT("M_PalmLampSedan"), TEXT("M_PalmLampMuscle"), TEXT("M_PalmLampPickup"), TEXT("M_PalmLampSUV"), TEXT("M_PalmLampHatchback"),
    TEXT("M_PalmBeam"), TEXT("M_PalmStreak"), TEXT("M_PalmHouse"), TEXT("M_PalmHouseWall"), TEXT("M_PalmAwning"), TEXT("M_PalmStain"), TEXT("M_PalmVine"),
    TEXT("M_PalmYard"), TEXT("M_PalmPool") };
const TCHAR* const OnMany[] = { TEXT("M_PalmPane"), TEXT("M_PalmRoom"), TEXT("M_PalmHouse"), TEXT("M_PalmTyreSmoke"), TEXT("M_PalmTyreWater") };
const TCHAR* const OnBodies[] = { TEXT("M_PalmSkin"), TEXT("M_PalmFace"), TEXT("M_PalmEye"), TEXT("M_PalmLash"), TEXT("M_PalmMouth"), TEXT("M_PalmHair"),
    TEXT("M_PalmHairSoft"), TEXT("M_PalmCloth") };
const TCHAR* const OnGround[] = { TEXT("M_PalmContact"), TEXT("M_PalmLane") };

TSharedPtr<FStreamableHandle> Held;
FTimerHandle Again;

// The engine forgets how to draw whatever nobody has seen for a minute or two, and makes it anew when it comes back into the picture. In one city the same cars, coats and
// explosions come back all the time, and there are only so many of them.
TAutoConsoleVariable<int32> CVarKeep(TEXT("palm.Preload.Keep"), 900, TEXT("Seconds for which the engine keeps the pipelines of things nobody sees, so that they need not be made anew when they come back. 0 = as the engine has it, 60."));

FString Equipment(const FString& Name) { return TEXT("/Game/PalmHeat/Equipment/") + Name; }
FString House(const FString& Name) { return TEXT("/Game/PalmHeat/HotelNew/") + Name; }
FString Own(const FString& Name) { return TEXT("/Game/PalmDetail/") + Name; }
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
    // One material for the lamps of every body takes the place of one for each. Where it is in the package nobody wears the five any more.
    const bool bOneLamp = FPackageName::DoesPackageExist(Own(TEXT("M_PalmLamp")));
    for (const TCHAR* Name : OnParts) if (!bOneLamp || !FString(Name).StartsWith(TEXT("M_PalmLamp")) || FString(Name) == TEXT("M_PalmLamp")) All.Add(Own(Name));
    for (const TCHAR* Name : OnMany) All.AddUnique(Own(Name));
    for (const TCHAR* Name : OnBodies) All.Add(Own(Name));
    for (const TCHAR* Name : OnGround) All.Add(Own(Name));
    // Sounds PalmSound does not read beforehand: birds that fly up, and mostly it is a blast that frightens them, and the first bullets that miss him.
    for (const TCHAR* Name : { TEXT("cloth_rustle"), TEXT("cloth_rustle_2"), TEXT("cloth_rustle_3"), TEXT("bullet_whiz"), TEXT("bullet_whiz_2"), TEXT("bullet_whiz_3") })
        All.Add(FString(TEXT("/Game/PalmHeat/Audio/")) + Name);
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
    for (const TCHAR* Name : OnParts) if (UMaterialInterface* M = Skin(Own(Name))) Put(One, Cube, M, nullptr);
    for (const TCHAR* Name : OnMany) if (UMaterialInterface* M = Skin(Own(Name))) Put(UInstancedStaticMeshComponent::StaticClass(), Cube, M, nullptr);
    // Skin and hair go on a body with bones, which takes other pipelines than a stiff thing: his own figure stands in for everybody's.
    const APawn* const Him = UGameplayStatics::GetPlayerPawn(&World, 0);
    const USkeletalMeshComponent* const His = Him ? Him->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
    if (USkeletalMesh* const Figure = His ? His->GetSkeletalMeshAsset() : nullptr)
        for (const TCHAR* Name : OnBodies)
        {
            UMaterialInterface* const M = Skin(Own(Name));
            if (!M) continue;
            USkeletalMeshComponent* const Part = NewObject<USkeletalMeshComponent>(Show);
            Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Part->SetCanEverAffectNavigation(false);
            Part->bDisableClothSimulation = true;
            Part->SetSkeletalMeshAsset(Figure);
            for (int32 K = 0; K < Part->GetNumMaterials(); ++K) Part->SetMaterial(K, M);
            Part->SetForcedLOD(1);          // the finest: that is the one he sees from near
            Part->SetupAttachment(Root);
            Part->RegisterComponent();
            ++Shown;
        }
    for (const TCHAR* Name : OnGround)
        if (UMaterialInterface* const M = Skin(Own(Name)))
        {
            UDecalComponent* const Part = NewObject<UDecalComponent>(Show);
            Part->SetDecalMaterial(M);
            Part->DecalSize = FVector(100.);
            Part->SetupAttachment(Root);
            Part->RegisterComponent();
            ++Shown;
        }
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
        // Once more in the light he plays in: the camera may have jumped away from the first ones before they were drawn. That light is there when the page before
        // the first picture is about to go, and what these cost is then paid behind the last of it, not a second into the play.
        World.GetTimerManager().SetTimer(Again, FTimerDelegate::CreateWeakLambda(&World, [&World]
        {
            if (World.GetTimeSeconds() < 8.f && UPalmMapStage::Cover(&World) >= 1.f) return;
            const int32 Num = DrawOnce(World);
            UE_LOG(LogPalmPreload, Display, TEXT("PALM_PRELOAD again shown=%d cover=%.2f t=%.1f"), Num, UPalmMapStage::Cover(&World), World.GetTimeSeconds());
            World.GetTimerManager().ClearTimer(Again);      // last: what this function holds goes with it
        }), .1f, true, FMath::Max(3.f - World.GetTimeSeconds(), 1.f));
    }));
}

void Keep(IConsoleVariable*)
{
    static IConsoleVariable* const Var = IConsoleManager::Get().FindConsoleVariable(TEXT("r.pso.evictiontime"));
    if (!Var) return;
    static const int32 Own = Var->GetInt();
    const int32 Want = CVarKeep.GetValueOnGameThread();
    Var->Set(Want > 0 ? Want : Own, ECVF_SetByGameSetting);         // weaker than what somebody types into the console: that stays as it is
    UE_LOG(LogPalmPreload, Display, TEXT("PALM_PRELOAD keep asked_s=%d engine_had_s=%d now_s=%d"), Want, Own, Var->GetInt());
}

FDelayedAutoRegisterHelper KeepStart(EDelayedRegisterRunPhase::EndOfEngineInit, []
{
    if (!IsRunningGame()) return;
    CVarKeep->SetOnChangedCallback(FConsoleVariableDelegate::CreateStatic(&Keep));
    Keep(nullptr);
});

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
