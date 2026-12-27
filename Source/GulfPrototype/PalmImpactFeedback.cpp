#include "PalmImpactFeedback.h"
#include "PalmCrashFx.h"
#include "PalmDent.h"
#include "PalmMap.h"

#include "PalmAction.h"
#include "PalmMapBeachCar.h"
#include "PalmSound.h"
#include "PalmVehicle.h"
#include "PalmWorldInstances.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundWave.h"

namespace
{
int32 GCrashSound = 1;
FAutoConsoleVariableRef CVarCrashSound(TEXT("palm.CrashSound"), GCrashSound, TEXT("1 = a crash is made of layers by how hard it is and by what was hit, is heard once, and a scrape sounds for as long as it goes on; 0 = one recording for each contact, as before."), ECVF_Default);

int32 GPadRumble = 1;
FAutoConsoleVariableRef CVarPadRumble(TEXT("palm.PadRumble"), GPadRumble, TEXT("1 = the gamepad thuds with a crash and a blast and rattles along a wall; 0 = it lies still, as before."), ECVF_Default);

/** The two heavy motors are the thud, the two light ones the rattle. */
void ShakePad(APlayerController* PC, float Thud, float ThudFor, float Rattle, float RattleFor)
{
    if (!GPadRumble || !PC || !PC->IsLocalController()) return;
    if (Thud > .02f) PC->PlayDynamicForceFeedback(FMath::Min(Thud, 1.f), ThudFor, true, false, true, false);
    if (Rattle > .02f) PC->PlayDynamicForceFeedback(FMath::Min(Rattle, 1.f), RattleFor, false, true, false, true);
}

/** What a material is made of, by the first word of its name that tells. nullptr: none does. */
const EPalmGround* Tells(const UMaterialInterface* Of)
{
    while (const auto* Dynamic = Cast<UMaterialInstanceDynamic>(Of)) Of = Dynamic->Parent;
    struct FWord { const TCHAR* Word; EPalmGround Ground; };
    static const FWord Words[] = {          // the first that fits: a window's frame is no glass, a road of concrete no asphalt
        {TEXT("Trim"), EPalmGround::Concrete}, {TEXT("Concrete"), EPalmGround::Concrete}, {TEXT("Tile"), EPalmGround::Concrete},
        {TEXT("Pot"), EPalmGround::Concrete},
        {TEXT("Asphalt"), EPalmGround::Asphalt}, {TEXT("Road"), EPalmGround::Asphalt},
        {TEXT("Sand"), EPalmGround::Sand}, {TEXT("Landscape"), EPalmGround::Sand},
        {TEXT("Water"), EPalmGround::Water}, {TEXT("Ocean"), EPalmGround::Water},
        {TEXT("Window"), EPalmGround::Glass}, {TEXT("Glass"), EPalmGround::Glass}, {TEXT("Bottle"), EPalmGround::Glass},
        {TEXT("Grass"), EPalmGround::Grass}, {TEXT("Soil"), EPalmGround::Grass}, {TEXT("Hedge"), EPalmGround::Grass},
        {TEXT("Shrub"), EPalmGround::Grass}, {TEXT("Leaves"), EPalmGround::Grass}, {TEXT("Flower"), EPalmGround::Grass},
        {TEXT("Bag"), EPalmGround::Soft}, {TEXT("Cardboa"), EPalmGround::Soft}, {TEXT("Fabric"), EPalmGround::Soft},
        {TEXT("Cloth"), EPalmGround::Soft}, {TEXT("Carpet"), EPalmGround::Soft}, {TEXT("Curtain"), EPalmGround::Soft},
        {TEXT("Umbrella"), EPalmGround::Soft}, {TEXT("Rubber"), EPalmGround::Soft}, {TEXT("Plastic"), EPalmGround::Soft},
        {TEXT("Wood"), EPalmGround::Wood}, {TEXT("Bench"), EPalmGround::Wood}, {TEXT("Deck"), EPalmGround::Wood},
        {TEXT("Bark"), EPalmGround::Wood}, {TEXT("Trunk"), EPalmGround::Wood}, {TEXT("PalmTree"), EPalmGround::Wood},
        {TEXT("Pallet"), EPalmGround::Wood}, {TEXT("Garage"), EPalmGround::Metal}, {TEXT("Door"), EPalmGround::Wood},
        {TEXT("Chrome"), EPalmGround::Metal}, {TEXT("Chair"), EPalmGround::Metal}, {TEXT("Table"), EPalmGround::Wood},
        {TEXT("Metal"), EPalmGround::Metal}, {TEXT("Furniture"), EPalmGround::Metal}, {TEXT("Sign"), EPalmGround::Metal},
        {TEXT("Lamp"), EPalmGround::Metal}, {TEXT("Light"), EPalmGround::Metal}, {TEXT("Pole"), EPalmGround::Metal},
        {TEXT("Trash"), EPalmGround::Metal}, {TEXT("Bin"), EPalmGround::Metal}, {TEXT("Dumpster"), EPalmGround::Metal},
        {TEXT("Hydrant"), EPalmGround::Metal}, {TEXT("AirCon"), EPalmGround::Metal}, {TEXT("AirDuct"), EPalmGround::Metal},
        {TEXT("Pipe"), EPalmGround::Metal}, {TEXT("Gutter"), EPalmGround::Metal}, {TEXT("Electric"), EPalmGround::Metal} };
    const FString Name = GetNameSafe(Of);
    for (const FWord& W : Words) if (Name.Contains(W.Word, ESearchCase::CaseSensitive)) return &W.Ground;
    return nullptr;
}
}

void UPalmCrashCameraModifier::Impulse(FVector CameraNormal, float Strength)
{
    Pitch = FMath::Clamp((Age < .24f ? Pitch * .35f : 0.f) + Strength * (.22f + .87f * CameraNormal.X), -1.35f, 1.35f);
    Roll = FMath::Clamp((Age < .24f ? Roll * .35f : 0.f) - Strength * CameraNormal.Y, -1.2f, 1.2f);
    Age = 0.f;
    EnableModifier();
}

void UPalmCrashCameraModifier::Jolt(APlayerCameraManager& Cam, const FVector& Normal, float Strength)
{
    auto* Modifier = Cast<UPalmCrashCameraModifier>(Cam.FindCameraModifierByClass(StaticClass()));
    if (!Modifier) Modifier = Cast<UPalmCrashCameraModifier>(Cam.AddNewCameraModifier(StaticClass()));
    if (Modifier) Modifier->Impulse(Cam.GetCameraRotation().UnrotateVector(Normal), Strength);
}

bool UPalmCrashCameraModifier::ModifyCamera(float Dt, FMinimalViewInfo& POV)
{
    Age += Dt;
    const float T = FMath::Clamp(Age / .24f, 0.f, 1.f);
    const float Pulse = FMath::Sin(2.8f * UE_PI * T) * FMath::Square(1.f - T);
    POV.Rotation.Pitch += Pitch * Pulse;
    POV.Rotation.Roll += Roll * Pulse;
    if (T >= 1.f) DisableModifier(true);
    return false;
}

APalmImpactFragments::APalmImpactFragments()
{
    PrimaryActorTick.bCanEverTick = true;
    Meshes = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Chips"));
    SetRootComponent(Meshes);
    Meshes->SetMobility(EComponentMobility::Movable);
    Meshes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Meshes->SetGenerateOverlapEvents(false);
    Meshes->SetCanEverAffectNavigation(false);
    Meshes->SetCastShadow(false);
    Meshes->SetVisibleInRayTracing(false);
    Meshes->SetAffectDistanceFieldLighting(false);
}

void APalmImpactFragments::Launch(UStaticMesh* Shape, UMaterialInterface* Surface, EPalmDebrisSurface Kind,
                                  const FVector& Normal, float Speed, int32 Seed, bool bBullet)
{
    Meshes->SetStaticMesh(Shape);
    Meshes->SetMaterial(0, Surface);
    const FVector Origin = GetActorLocation();
    const FVector Out = Normal.GetSafeNormal(UE_SMALL_NUMBER,FVector::UpVector);

    FHitResult Floor;
    const FVector Start = Origin + Out * 15.f + FVector(0,0,15.f);
    if (GetWorld()->LineTraceSingleByObjectType(Floor, Start, Start - FVector(0,0,600.f),
        FCollisionObjectQueryParams(ECC_WorldStatic)) && Floor.ImpactNormal.Z > .45f)
        FloorZ = FMath::Min(0.f, float(Floor.ImpactPoint.Z - Origin.Z));

    FRandomStream Random(Seed);
    const float Strength = FMath::Clamp(Speed / 1050.f, .22f, 1.6f);
    const int32 Count = FMath::Clamp(FMath::RoundToInt((Kind == EPalmDebrisSurface::Glass ? 10.f : 5.f) * Strength), 3, 16);
    FVector Proportions(1.f, .75f, 1.f);
    if (Kind == EPalmDebrisSurface::Timber) Proportions = FVector(1.75f,.38f,.60f);
    if (Kind == EPalmDebrisSurface::Glass) Proportions = FVector(1.05f,.95f,.30f);
    for (int32 I = 0; I < Count; ++I)
    {
        FChip& Chip = Chips.AddDefaulted_GetRef();
        Chip.Offset = Random.VRand() * Random.FRandRange(1.f, 7.f) + Out * 10.f;
        Chip.Velocity = Out * Random.FRandRange(30.f, 120.f) + Random.VRand() * Random.FRandRange(55.f, 155.f);
        Chip.Velocity.Z = FMath::Abs(Chip.Velocity.Z) + Random.FRandRange(45.f, 155.f);
        Chip.Velocity *= FMath::Sqrt(Strength);
        Chip.Axis = Random.VRand();
        Chip.Rotation = FQuat(Chip.Axis, Random.FRandRange(-UE_PI, UE_PI));
        Chip.Spin = Random.FRandRange(-12.f, 12.f);
        Chip.Scale = Proportions * Random.FRandRange(.55f, 1.65f);
        Chip.Life = Random.FRandRange(1.15f, 2.15f);
        if (bBullet)            // smaller, faster and sooner gone
        {
            Chip.Velocity = (Out + Random.VRand() * .7f) * Random.FRandRange(120.f, 420.f);
            Chip.Scale *= .4f;
            Chip.Life *= .4f;
        }
        Transforms.Emplace(Chip.Rotation, Chip.Offset, Chip.Scale);
    }
    Meshes->AddInstances(Transforms, false, false, false);
    SetLifeSpan(bBullet ? .9f : 2.18f);
}

void APalmImpactFragments::Tick(float Dt)
{
    Super::Tick(Dt);
    Age += Dt;
    const float Gravity = GetWorld()->GetGravityZ();
    for (int32 I = 0; I < Chips.Num(); ++I)
    {
        FChip& Chip = Chips[I];
        if (!Chip.bSettled)
        {
            Chip.Offset += Chip.Velocity * Dt + FVector(0,0,.5f * Gravity * Dt * Dt);
            Chip.Velocity.Z += Gravity * Dt;
            Chip.Rotation = (FQuat(Chip.Axis, Chip.Spin * Dt) * Chip.Rotation).GetNormalized();
            if (Chip.Offset.Z <= FloorZ + .4f && Chip.Velocity.Z < 0.f)
            {
                Chip.Offset.Z = FloorZ + .4f;
                Chip.Velocity = FVector(Chip.Velocity.X * .52f, Chip.Velocity.Y * .52f, -Chip.Velocity.Z * .24f);
                Chip.Spin *= .4f;
                Chip.bSettled = Chip.Velocity.Z < 22.f;
            }
        }
        const float Fade = FMath::Clamp((Chip.Life - Age) / .24f, 0.f, 1.f);
        Transforms[I] = FTransform(Chip.Rotation, Chip.Offset, Chip.Scale * Fade);
    }
    Meshes->BatchUpdateInstancesTransforms(0, Transforms, false, PalmInstancesAnew(), true);
}

void UPalmImpactFeedback::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);

    bOn = (PalmMap::Of(&InWorld).bImpact || FPalmBeachCar::CrashFeedback(&InWorld)) && InWorld.GetNetMode() != NM_DedicatedServer;
    if (!bOn) return;
    ChipShape = LoadObject<UStaticMesh>(nullptr,TEXT("/Game/PalmHeat/Destruction/SM_ImpactChip.SM_ImpactChip"));
    UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PalmHeat/Destruction/M_ImpactChip.M_ImpactChip"));
    UMaterialInterface* Glass = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PalmHeat/Destruction/M_ImpactGlass.M_ImpactGlass"));
    struct FSurface { FLinearColor Tint; float Roughness, Metallic; };
    const FSurface Palette[] = {
        {FLinearColor(.19,.18,.15), .39f,.78f}, {FLinearColor(.33,.18,.081),.83f,0.f},
        {FLinearColor(.36,.57,.54),.10f,.12f}, {FLinearColor(.32,.28,.22),.90f,0.f},
        {FLinearColor(.065,.069,.064),.58f,.02f} };
    for (const auto& P : Palette)
    {
        auto* Mat = Base ? UMaterialInstanceDynamic::Create(Base,this) : nullptr;
        if (Mat)
        {
            Mat->SetVectorParameterValue(TEXT("Tint"),P.Tint);
            Mat->SetScalarParameterValue(TEXT("Roughness"),P.Roughness);
            Mat->SetScalarParameterValue(TEXT("Metallic"),P.Metallic);
        }
        Surfaces.Add(Mat);
    }
    if (Glass) Surfaces[static_cast<int32>(EPalmDebrisSurface::Glass)] = Glass;

    const auto Decal = [this](const TCHAR* Path, const FLinearColor& Tint)
    {
        UMaterialInterface* Of = LoadObject<UMaterialInterface>(nullptr, Path);
        UMaterialInstanceDynamic* Mat = Of ? UMaterialInstanceDynamic::Create(Of, this) : nullptr;
        if (Mat) Mat->SetVectorParameterValue(TEXT("Albedo Color"), Tint);
        return Mat;
    };
    // The outline of a puddle, black and dull, is the best scorch among the city's decals.
    Soot = Decal(TEXT("/Game/CityBeachStrip/Materials/Decals/Puddles/MI_RoadPuddle02.MI_RoadPuddle02"), FLinearColor(.012f,.011f,.010f));
    if (Soot) Soot->SetScalarParameterValue(TEXT("Roughness"), 4.f);
    BrokenRoad = Decal(TEXT("/Game/CityBeachStrip/Materials/Decals/Asphalt/MI_RoadDamage01.MI_RoadDamage01"), FLinearColor(.5f,.5f,.5f));
    BrokenWall = Decal(TEXT("/Game/CityBeachStrip/Materials/Decals/Stucco/MI_StuccoDamage01.MI_StuccoDamage01"), FLinearColor(.75f,.74f,.72f));
    if (BrokenWall)
    {
        // Only the one big hole in the plaster, out of a picture with holes scattered all over it.
        BrokenWall->SetScalarParameterValue(TEXT("Opacity"), 1.f);
        for (const TCHAR* Offset : { TEXT("U Offset"), TEXT("V Offset") }) BrokenWall->SetScalarParameterValue(Offset, .0195f);
        for (const TCHAR* Tile : { TEXT("TileU"), TEXT("TileV") }) BrokenWall->SetScalarParameterValue(Tile, -.8145f);
    }
}

EPalmGround UPalmImpactFeedback::GroundOf(const FHitResult& Hit)
{
    const UPrimitiveComponent* Part = Hit.GetComponent();
    if (!Part) return EPalmGround::Concrete;
    if (Cast<ACharacter>(Hit.GetActor())) return EPalmGround::Flesh;
    if (const auto* Car = Cast<APalmVehicle>(Hit.GetActor())) return UPalmDents::OnGlass(*Car, Hit.ImpactPoint, Hit.TraceEnd - Hit.TraceStart) ? EPalmGround::Glass : EPalmGround::Metal;
    if (Part->GetClass()->GetName().Contains(TEXT("Landscape"))) return EPalmGround::Sand;

    int32 Section = 0;
    const UMaterialInterface* Of = Hit.FaceIndex != INDEX_NONE ? Part->GetMaterialFromCollisionFaceIndex(Hit.FaceIndex, Section) : nullptr;
    const EPalmGround* Told = Tells(Of ? Of : Part->GetMaterial(0));
    return Told ? *Told : EPalmGround::Concrete;
}

EPalmGround UPalmImpactFeedback::Bullet(const FVector& From, const FVector& Way, const FHitResult* Struck, bool bHeard)
{
    // The sea has nothing a shot could strike.
    const double ToSea = Way.Z < -.01 && PalmMap::Of(GetWorld()).bBeachSea ? (-500. - From.Z) / Way.Z : -1.;
    const bool bSea = ToSea > 0. && ToSea < (Struck ? double(Struck->Distance) : 11500.);
    if (!bOn || (!Struck && !bSea)) return EPalmGround::None;

    FHitResult Hit = Struck && !bSea ? *Struck : FHitResult();
    if (!bSea && !Cast<APawn>(Hit.GetActor()))
    {
        // The shot goes by the simple shapes; the triangle that is seen there tells the material.
        FCollisionQueryParams Seen(SCENE_QUERY_STAT(PalmBulletFace), true, UGameplayStatics::GetPlayerPawn(this, 0));
        Seen.bReturnFaceIndex = true;
        FHitResult Face;
        if (GetWorld()->LineTraceSingleByChannel(Face, Hit.ImpactPoint - Way * 20., Hit.ImpactPoint + Way * 80., ECC_Visibility, Seen)) Hit = Face;
    }
    const EPalmGround Ground = bSea ? EPalmGround::Water : GroundOf(Hit);
    const FVector Where = bSea ? From + Way * ToSea : FVector(Hit.ImpactPoint), Out = bSea ? FVector::UpVector : FVector(Hit.ImpactNormal);
    const bool bHard = Ground == EPalmGround::Metal || Ground == EPalmGround::Concrete;
    if (bHeard)
    {
        static const TCHAR* const Names[] = { TEXT("impact_concrete"), TEXT("impact_asphalt"), TEXT("impact_sand"), TEXT("impact_sand"), TEXT("impact_wood"),
            TEXT("impact_metal"), TEXT("impact_glass"), TEXT("impact_sand"), TEXT("impact_water"), TEXT("impact_flesh") };
        UPalmSound::Play(this, Names[int32(Ground)], Where, .6f, Ground == EPalmGround::Soft ? .8f : 1.f);
        if (bHard && FMath::FRand() < .35f) UPalmSound::Play(this, TEXT("ricochet"), Where, .35f);
    }
    if (Ground == EPalmGround::Flesh) return Ground;

    const auto* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
    if (!Cam || FVector::DistSquared(Where, Cam->GetCameraLocation()) > FMath::Square(6000.)) return Ground;
    if (Ground != EPalmGround::Glass)
        PalmAction::Effect(this, Ground == EPalmGround::Metal ? TEXT("HitSpark") : Ground == EPalmGround::Sand ? TEXT("HitSand") : TEXT("HitDust"), Where, Out, 1.6f);
    ++Variation;
    if (bHard || Ground == EPalmGround::Asphalt || Ground == EPalmGround::Wood || Ground == EPalmGround::Glass)
        Fragments(Where, Out, 420.f, Ground == EPalmGround::Metal ? EPalmDebrisSurface::Metal : Ground == EPalmGround::Wood ? EPalmDebrisSurface::Timber
            : Ground == EPalmGround::Glass ? EPalmDebrisSurface::Glass : EPalmDebrisSurface::Masonry, true);
    return Ground;
}

void UPalmImpactFeedback::Blast(const FVector& Where, const FHitResult* On)
{
    if (!bOn) return;
    if (auto* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
    {
        const FVector Away = Cam->GetCameraLocation() - Where;
        UPalmCrashCameraModifier::Jolt(*Cam, Away.GetSafeNormal(), FMath::Clamp(1.f - float(Away.Size()) / 2500.f, 0.f, 1.f));
        const float Shove = FMath::Square(FMath::Clamp(1.f - float(Away.Size()) / 3000.f, 0.f, 1.f));
        ShakePad(Cam->GetOwningPlayerController(), Shove, .28f + .3f * Shove, .7f * Shove, .7f);
    }

    FHitResult Below;
    if (!On && GetWorld()->LineTraceSingleByObjectType(Below, Where + FVector(0, 0, 30), Where - FVector(0, 0, 250), FCollisionObjectQueryParams(ECC_WorldStatic))) On = &Below;
    const UPrimitiveComponent* Part = On ? On->GetComponent() : nullptr;
    // Not on a car, a person or anything that lies loose: it would carry the mark away.
    if (!Part || Part->Mobility == EComponentMobility::Movable) return;
    const EPalmGround Ground = GroundOf(*On);
    const bool bWall = FMath::Abs(On->ImpactNormal.Z) < .6f;
    if (Ground == EPalmGround::Water) return;
    Mark(Soot, *On, bWall ? 150.f : 200.f, 0);
    if (bWall) Mark(BrokenWall, *On, 75.f, 1);
    else if (Ground == EPalmGround::Asphalt || Ground == EPalmGround::Concrete) Mark(BrokenRoad, *On, 115.f, 1);
}

void UPalmImpactFeedback::Mark(UMaterialInterface* With, const FHitResult& On, float HalfSize, int32 Order)
{
    if (!With) return;
    Marks.RemoveAll([](const auto& Item) { return !Item.IsValid(); });
    if (Marks.Num() >= 30)
    {
        Marks[0]->DestroyComponent();
        Marks.RemoveAt(0);
    }
    // Flat, so that whoever walks through it gets black soles and not black trousers.
    const FVector N = On.ImpactNormal;
    const FQuat Into = FQuat(N, FMath::FRandRange(0., UE_DOUBLE_TWO_PI)) * FRotationMatrix::MakeFromX(-N).ToQuat();
    if (auto* Decal = UGameplayStatics::SpawnDecalAtLocation(this, With, FVector(15.f, HalfSize, HalfSize), On.ImpactPoint, Into.Rotator()))
    {
        Decal->SetSortOrder(Order);
        Marks.Add(Decal);
    }
}

void UPalmImpactFeedback::Fragments(const FVector& Where, const FVector& Normal, float Speed, EPalmDebrisSurface Surface, bool bBullet)
{
    const int32 Index = static_cast<int32>(Surface);
    const auto* Cam = UGameplayStatics::GetPlayerCameraManager(this,0);
    if (!ChipShape || !Surfaces.IsValidIndex(Index) || !Surfaces[Index] || !Cam ||
        FVector::DistSquared(Where,Cam->GetCameraLocation()) > FMath::Square(4200.f)) return;
    auto& Flying = bBullet ? Splinters : Bursts;
    Flying.RemoveAll([](const auto& Item){ return !Item.IsValid(); });
    if (Flying.Num() >= 10) return;
    FActorSpawnParameters Spawn;
    Spawn.ObjectFlags |= RF_Transient;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    if (auto* Burst = GetWorld()->SpawnActor<APalmImpactFragments>(Where, FRotator::ZeroRotator, Spawn))
    {
        Burst->Launch(ChipShape, Surfaces[Index], Surface, Normal, Speed, int32(Variation), bBullet);
        Flying.Add(Burst);
    }
}

void UPalmImpactFeedback::CarImpact(const FVector& Where, const FVector& Normal, float NormalSpeed,
                                     float SlideSpeed, bool bGlassBroke, AController* Driver, const FHitResult* On)
{
    if (!bOn) return;

    // What the car has just knocked over has made its own noise in this frame.
    const TCHAR* Crash = NormalSpeed > 715.f ? TEXT("car_crash_heavy") : NormalSpeed > 105.f && PropFrame != GFrameCounter ? TEXT("car_crash_light") : TEXT("none");
    UE_LOG(LogTemp, Display, TEXT("PALM_CS feedback normal_kmh=%.1f slide_kmh=%.1f sound=%s crunch=%d scrape=%d glass_burst=%d camera_kick=%.2f"),
        NormalSpeed * .036f, SlideSpeed * .036f, Crash,
        NormalSpeed > 1000.f ? 1 : 0, SlideSpeed > 260.f && SlideSpeed > NormalSpeed * 1.3f ? 1 : 0, bGlassBroke ? 1 : 0,
        NormalSpeed < 370.f || !Cast<APlayerController>(Driver) ? 0.f : FMath::Clamp((NormalSpeed - 310.f) / 1300.f, 0.f, 1.f));

    const float Pitch = 1.f + (int32(++Variation % 5u) - 2) * .025f;
    if (Layered(this)) this->Crash(Where, NormalSpeed, SlideSpeed, Pitch, On);
    else
    {
        UPalmSound::Play(this, Crash, Where, FMath::Clamp(NormalSpeed / 930.f, .14f, .90f), Pitch);
        if (NormalSpeed > 1000.f) UPalmSound::Play(this, TEXT("metal_crunch"), Where, .36f, Pitch);
        if (SlideSpeed > 260.f && SlideSpeed > NormalSpeed * 1.3f)
        {
            if (USoundWave* const Once = Cast<USoundWave>(UPalmSound::Take(this, TEXT("car_scrape")))) Once->bLooping = false;          // it has been a loop when the other way was on
            UPalmSound::Play(this, TEXT("car_scrape"), Where, FMath::Clamp(SlideSpeed / 1450.f, .13f, .53f), Pitch);
        }
    }
    if (bGlassBroke) PropBreak(Where, Normal, FMath::Max(420.f,NormalSpeed), EPalmDebrisSurface::Glass);
    auto* PC = Cast<APlayerController>(Driver);
    const float Blow = FMath::Clamp((NormalSpeed - 120.f) / 1450.f, 0.f, 1.f), Slide = FMath::Clamp((SlideSpeed - 240.f) / 1500.f, 0.f, 1.f);
    ShakePad(PC, Blow > 0.f ? .25f + .75f * Blow : 0.f, .1f + .26f * Blow, FMath::Max(.75f * Blow, .2f + .4f * Slide) * (Blow + Slide > 0.f ? 1.f : 0.f), .16f + .3f * FMath::Max(Blow, Slide));
    if (NormalSpeed < 370.f) return;
    auto* Cam = PC && PC->IsLocalController() ? PC->PlayerCameraManager.Get() : nullptr;
    if (!Cam) return;
    // A camera that stands beside the road does not sit in the car: it feels a little of it from close by, and nothing from eight metres on.
    const float Feels = Cam->GetViewTarget() == PC->GetPawn() || !UPalmCrashFx::In(this) ? 1.f : .4f * FMath::Clamp(1.f - float(FVector::Dist(Cam->GetCameraLocation(), Where)) / 800.f, 0.f, 1.f);
    if (Feels > 0.f) UPalmCrashCameraModifier::Jolt(*Cam, Normal, Feels * FMath::Clamp((NormalSpeed - 310.f) / 1300.f, .0f, 1.f));
}

bool UPalmImpactFeedback::Layered(const UObject* World) { return GCrashSound != 0 && UPalmCrashFx::In(World); }

// The dull body, the bang, the crunch of what folds, and the voice of what stood in the way: more of them the harder it is, all in the frame of the blow. The long scrape is
// UPalmCrashFx::Slides, the glass UPalmDents.
void UPalmImpactFeedback::Crash(const FVector& Where, float Hard, float Slide, float Pitch, const FHitResult* On)
{
    // Two things that have run into each other knock again while they come to rest. That is not another crash.
    const double Now = GetWorld()->GetTimeSeconds();
    const bool bAgain = Now - HeardAt < .5 && FVector::DistSquared(Where, HeardWhere) < FMath::Square(400. + .5 * Slide) && Hard < 1.4f * HeardHard;
    if (bAgain && Slide > 240.f && Slide > 2.f * Hard) { HeardAt = Now; HeardWhere = Where; }          // it grinds along: that has a voice of its own
    int32 Layers = 0;
    const EPalmGround Against = On ? GroundOf(*On) : EPalmGround::Metal;
    if (!bAgain && Hard > 60.f)
    {
        HeardAt = Now; HeardWhere = Where; HeardHard = Hard;
        const float Knock = FMath::Clamp((Hard - 60.f) / 420.f, 0.f, 1.f), Bang = FMath::Clamp((Hard - 260.f) / 900.f, 0.f, 1.f), Big = FMath::Clamp((Hard - 700.f) / 900.f, 0.f, 1.f);
        const auto Layer = [&](const TCHAR* Name, float Loud, float High)
        {
            if (Loud < .04f) return;
            ++Layers;
            UPalmSound::Play(this, Name, Where, Loud, High * Pitch);
        };
        Layer(TEXT("impact_metal"), (.14f + .42f * Knock) * (1.f - .45f * Big), FMath::Lerp(.88f, .62f, Bang));
        if (Hard > 260.f && PropFrame != GFrameCounter) Layer(TEXT("car_crash_light"), (.28f + .42f * Bang) * (1.f - .45f * Big), FMath::Lerp(1.05f, .84f, Bang));
        if (Hard > 700.f) Layer(TEXT("car_crash_heavy"), .45f + .45f * Big, FMath::Lerp(1.06f, .92f, Big));
        if (Hard > 880.f) Layer(TEXT("metal_crunch"), .2f + .32f * Big, .97f);
        if (Against == EPalmGround::Wood) Layer(TEXT("impact_wood"), .25f + .4f * Bang, .66f);
        else if (Against == EPalmGround::Concrete) Layer(TEXT("impact_concrete"), .18f + .3f * Bang, .7f);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_CRASH sound kmh=%.0f slide_kmh=%.0f against=%d layers=%d again=%d frame=%llu"), Hard * .036f, Slide * .036f, int32(Against), Layers, bAgain ? 1 : 0, (unsigned long long)GFrameCounter);
}

void UPalmImpactFeedback::PropBreak(const FVector& Where, const FVector& Normal, float Speed, EPalmDebrisSurface Surface, const UPrimitiveComponent* Body)
{
    if (!bOn) return;

    const float Loud = FMath::Clamp(.25f + Speed / 1400.f,.28f,.82f), Pitch = (++Variation & 1u) != 0 ? .96f : 1.035f;
    PropFrame = GFrameCounter;
    if (const EPalmGround* Told = Body ? Tells(Body->GetMaterial(0)) : nullptr)
        switch (*Told)
        {
            case EPalmGround::Soft: case EPalmGround::Grass:            // cardboard, bags, cloth, a hedge: a dull thud, nothing chips off
                UPalmSound::Play(this, TEXT("impact_sand"), Where, Loud, Pitch * .8f);
                return;
            case EPalmGround::Concrete: Surface = EPalmDebrisSurface::Masonry; break;
            case EPalmGround::Metal: Surface = EPalmDebrisSurface::Metal; break;
            case EPalmGround::Wood: Surface = EPalmDebrisSurface::Timber; break;
            default: break;
        }
    static const TCHAR* const Names[] = { TEXT("impact_metal"), TEXT("impact_wood"), TEXT("glass_break"), TEXT("impact_concrete"), TEXT("car_crash_light") };
    UPalmSound::Play(this, Names[int32(Surface)], Where, Loud, Pitch);
    Fragments(Where, Normal, Speed, Surface);
}
