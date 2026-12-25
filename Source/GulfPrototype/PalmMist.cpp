#include "PalmMist.h"

#include "PalmAir.h"
#include "PalmMap.h"
#include "PalmMapBeachTraffic.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/LightComponent.h"
#include "Components/LocalFogVolumeComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<int32> CVarBanks(TEXT("palm.Air.Banks"), 1,
    TEXT("1 = the mist round sunrise lies in soft banks that drift, with clear air between them. 0 = it lies everywhere the same."));

constexpr double Square = 7000.;                    // one bank at the most in each such square of the map, in centimetres as all of these
constexpr float Common = .6f;                       // so many of the squares have one
constexpr double Reach = 60000., Beside = 3000.;    // how far from the eye they are seen; and up to where it does not matter which way one looks
constexpr double WideLeast = 2400., WideMost = 5200., Foot = 240.;          // a radius, and in which height a bank thins out to a third
constexpr float Body = .6f, Thick = .12f;           // the renderer's two densities, one through the round of it, one by the height. What is seen is the one times the other
constexpr float Clean = 2500.f;                     // nothing of them nearer than that: a room stays a room, and nobody runs into a wall
constexpr double Drift = 600., SeaDown = 290.;      // how far one wanders; and how far under the street the sea is, which has no ground to ask for
constexpr double NoGround = 1.e9;

float Dice(const FIntPoint& Of, uint32 Which)
{
    uint32 H = uint32(Of.X) * 374761393u + uint32(Of.Y) * 668265263u + Which * 2246822519u;
    H = (H ^ (H >> 13)) * 1274126177u;
    return float((H ^ (H >> 16)) & 0xffffff) / float(0x1000000);
}

FVector2D Middle(const FIntPoint& Of) { return FVector2D(Of.X + .15 + .7 * Dice(Of, 2), Of.Y + .15 + .7 * Dice(Of, 3)) * Square; }
}

bool UPalmMist::InBanks() { return CVarBanks.GetValueOnGameThread() != 0; }

void UPalmMist::Deinitialize()
{
    Parts.Reset();
    Holder = nullptr;
    Super::Deinitialize();
}

void UPalmMist::Build(UWorld& World)
{
    bBuilt = true;
    Holder = PalmTinyHolder(World);
    if (!Holder) return;
    for (int32 I = 0; I < Most; ++I)
    {
        ULocalFogVolumeComponent* const Part = NewObject<ULocalFogVolumeComponent>(Holder, NAME_None, RF_Transient);
        Part->SetRadialFogExtinction(Body);
        Part->SetHeightFogExtinction(.0005f);
        Part->SetFogStartDistance(Clean);
        Part->SetFogAlbedo(FLinearColor::Black);        // its light is that of the fog behind it, and what a lamp or the sky would add is in there already
        Part->SetVisibility(false);
        Part->SetupAttachment(Holder->GetRootComponent());
        Part->RegisterComponent();
        Parts.Add(Part);
    }
    Banks.SetNum(Most);
    Warm = 10;          // the first one ever drawn has its shaders made ready: now, behind the black picture, and not at the first sunrise
    UE_LOG(LogTemp, Display, TEXT("PALM_MIST ready banks=%d"), Most);
}

// How high the ground is there. On a roof there is to be no bank, and none in the rooms under it.
bool UPalmMist::Ground(UWorld& World, const FIntPoint& Of, int32& Asks, double& Z)
{
    if (const double* const Known = Floor.Find(Of)) { Z = *Known; return Z < NoGround; }
    if (--Asks < 0) return false;
    const FVector2D At = Middle(Of);
    const double Street = PalmBeachTraffic::RoadZ();
    FHitResult Hit;
    Z = Street - SeaDown;
    if (!World.LineTraceSingleByObjectType(Hit, FVector(At, Street + 12000.), FVector(At, Street - 1500.), FCollisionObjectQueryParams(ECC_WorldStatic),
        FCollisionQueryParams(SCENE_QUERY_STAT(PalmMist), false))) return true;         // the sea, or a part of the town that is not there yet: it is asked again
    Z = Hit.ImpactPoint.Z > Street + 150. ? NoGround : FMath::Max(Hit.ImpactPoint.Z, Z);
    Floor.Add(Of, Z);
    return Z < NoGround;
}

// The nearest ones in the picture, and a good deal to the left and right of it, for a camera that turns.
void UPalmMist::Choose(UWorld& World, const FVector& Eye, const FVector& Ahead, bool bCut)
{
    struct FWish { FIntPoint Of; double Away; };
    TArray<FWish, TInlineAllocator<256>> Wishes;
    const FVector2D From(Eye), Way = FVector2D(Ahead).GetSafeNormal();
    const FIntPoint Here(FMath::FloorToInt32(Eye.X / Square), FMath::FloorToInt32(Eye.Y / Square));
    const int32 Far = FMath::CeilToInt32(Reach / Square);
    for (int32 Y = -Far; Y <= Far; ++Y)
        for (int32 X = -Far; X <= Far; ++X)
        {
            const FIntPoint Of = Here + FIntPoint(X, Y);
            if (Dice(Of, 1) > Common) continue;
            const FVector2D To = Middle(Of) - From;
            const double Away = To.Size();
            if (Away < Reach && (Away < Beside || (To | Way) > .5 * Away)) Wishes.Add({Of, Away});
        }
    Wishes.Sort([](const FWish& A, const FWish& B) { return A.Away < B.Away; });
    for (FBank& Each : Banks) { Each.bWanted = false; if (bCut) Each.Share = 0.f; }
    TArray<FWish, TInlineAllocator<Most>> New;
    int32 Asks = bCut ? 80 : 6, Left = Most;
    for (const FWish& Wish : Wishes)
    {
        if (Left == 0) break;
        double Z = 0.;
        if (FBank* const Has = Banks.FindByPredicate([&](const FBank& Each) { return Each.Share > 0.f && Each.Cell == Wish.Of; })) Has->bWanted = true;
        else if (Ground(World, Wish.Of, Asks, Z)) New.Add(Wish);
        else continue;
        --Left;
    }
    for (const FWish& Wish : New)
    {
        const int32 I = Banks.IndexOfByPredicate([](const FBank& Each) { return Each.Share <= 0.f && !Each.bWanted; });
        if (I == INDEX_NONE) break;         // the others have not gone yet
        int32 One = 1;
        double Z = 0.;
        Ground(World, Wish.Of, One, Z);
        FBank& Bank = Banks[I];
        Bank = FBank();
        Bank.Cell = Wish.Of;
        Bank.At = FVector(Middle(Wish.Of), Z);
        Bank.Much = .6f + .8f * Dice(Wish.Of, 5);
        Bank.bWanted = true;
        const double Wide = FMath::Lerp(WideLeast, WideMost, double(Dice(Wish.Of, 4)));
        Parts[I]->SetWorldScale3D(FVector(Wide / ULocalFogVolumeComponent::GetBaseVolumeSize()));
        Parts[I]->SetHeightFogFalloff(float(100. * Wide / (Foot * (.75 + .5 * Dice(Wish.Of, 6)))));        // by its radius, in hundredths
    }
}

void UPalmMist::Hide(const TCHAR* Why)
{
    if (!bLies) return;
    bLies = false;
    for (FBank& Each : Banks) Each = FBank();
    for (ULocalFogVolumeComponent* const Part : Parts) if (Part) Part->SetVisibility(false);
    UE_LOG(LogTemp, Display, TEXT("PALM_MIST off: %s"), Why);
}

void UPalmMist::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!bBuilt && InBanks() && PalmMap::Of(World).bBeachLook && Black.Look(World)) Build(*World);
    const APlayerController* const PC = World->GetFirstPlayerController();
    if (Parts.Num() == 0 || !IsValid(Holder) || !PC || !PC->PlayerCameraManager) return;
    const FVector Eye = PC->PlayerCameraManager->GetCameraLocation(), Ahead = PC->PlayerCameraManager->GetCameraRotation().Vector();
    if (Warm > 0)
    {
        Parts[0]->SetWorldLocation(Eye + Ahead * 6000.);
        Parts[0]->SetVisibility(--Warm > 0);
        return;
    }
    const UPalmAir* const Air = World->GetSubsystem<UPalmAir>();
    const UPalmAir::FMist Mist = Air && InBanks() ? Air->Mist() : UPalmAir::FMist();
    if (Mist.Much < .03f) { Hide(InBanks() ? TEXT("the air is dry") : TEXT("palm.Air.Banks 0")); return; }

    const bool bCut = !bLies || FVector::DistSquared(Eye, EyeWas) > FMath::Square(1500.);
    EyeWas = Eye;
    if (const double Now = FPlatformTime::Seconds(); bCut || Now >= Next)
    {
        Next = Now + .25;
        // The strongest that shines: the map marks none of its lights as the sun of the sky.
        float Best = .05f;
        Sun = nullptr;
        for (TActorIterator<ADirectionalLight> It(World); It; ++It)
            if (const ULightComponent* const Light = It->GetLightComponent(); Light && Light->IsVisible() && Light->Intensity > Best) { Best = Light->Intensity; Sun = Light; }
        Choose(*World, Eye, Ahead, bCut);
    }
    const FVector ToSun = Sun.IsValid() ? -Sun->GetDirection() : FVector::UpVector;
    const double Time = World->GetTimeSeconds();
    int32 Lie = 0;
    for (int32 I = 0; I < Banks.Num(); ++I)
    {
        FBank& Each = Banks[I];
        ULocalFogVolumeComponent* const Part = Parts[I];
        const float Was = Each.Share, Goal = Each.bWanted ? 1.f : 0.f;
        Each.Share = bCut ? Goal : FMath::FInterpConstantTo(Was, Goal, DeltaSeconds, .8f);
        if (Each.Share <= 0.f) { Part->SetVisibility(false); continue; }
        ++Lie;
        if (Was == Each.Share && !bCut && (GFrameCounter + I) % 6 != 0) continue;           // nothing about them is quick, so each has its turn ten times a second
        const double Turn = 2. * UE_PI * Dice(Each.Cell, 7);
        const FVector At = Each.At + FVector(FMath::Sin(Time * .031 + Turn), FMath::Sin(Time * .023 + 2.3 * Turn), 0.) * Drift;
        const FLinearColor Light = Mist.Fog + Mist.Sun * FMath::Pow(FMath::Max(float((At - Eye).GetSafeNormal() | ToSun), 0.f), Mist.Ring);
        const float Now = Thick * Each.Much * Each.Share * Mist.Much;
        Part->SetWorldLocation(At);
        if (FMath::Abs(Now - Each.Shown) > .01f * Thick) { Each.Shown = Now; Part->SetHeightFogExtinction(Now); }
        if (!Light.Equals(Each.Light, .02f * Light.GetMax())) { Each.Light = Light; Part->SetFogEmissive(Light); }
        Part->SetVisibility(true);
    }
    if (bLies || Lie == 0) return;
    bLies = true;
    UE_LOG(LogTemp, Display, TEXT("PALM_MIST on banks=%d much=%.2f colour=%.2f,%.2f,%.2f sun=%d"), Lie, Mist.Much, Mist.Fog.R, Mist.Fog.G, Mist.Fog.B, Sun.IsValid() ? 1 : 0);
}
