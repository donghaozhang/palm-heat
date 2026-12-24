#include "PalmFarLights.h"

#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmMapBeachPalms.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
TAutoConsoleVariable<int32> CVarFarLights(TEXT("palm.FarLights"), 1,
    TEXT("1 = from the dusk on the strings of lights round the palms are seen from far away, too, as ribbons and sleeves that give as much light as the bulbs, which are smaller than a dot of the picture there. 0 = the bulbs only."));
TAutoConsoleVariable<float> CVarFarBright(TEXT("palm.FarLights.Bright"), 1.f, TEXT("How bright those ribbons and sleeves are, times this. The bulbs stay as they are."));

const FName Brightness(TEXT("Brightness")), Tint(TEXT("Color"));

constexpr double Pitch = 18.;           // a string climbs so much with every turn, in centimetres, and turns clockwise as seen from above
constexpr double Bulbs = 480.;          // so many square centimetres of light does a metre of a wound trunk show to one side
constexpr double Trunk = 17.;           // half as wide as a trunk is, about
// Where round the trunk a turn begins, by the number of the palm's kind: only then a ribbon lies on the bulbs that it takes over from.
constexpr double Starts[] = {0., .942, .985, .331, 0., .951, .554};

// Near and Far in metres; the renderer goes by every palm's own distance. Wide: a ribbon's, in centimetres, 0 for a sleeve. Out: how far off the bark, more where
// the trunk itself is drawn with fewer corners. Light: against that of the bulbs. The first one is short of it, for there the bulbs can still be seen, and the last
// ones are above it, as lamps in the dark look larger than they are. A ribbon or a sleeve is always at least about a dot of the picture wide.
struct FStep { float Near, Far; double Wide, Out; int32 Sides; double Light; };
constexpr FStep Steps[] = {{20.f, 45.f, 2.6, 1.5, 12, .5}, {45.f, 110.f, 9., 3., 8, 1.}, {110.f, 260.f, 0., 5., 6, 1.25}, {260.f, 800.f, 0., 22., 6, 1.6}};
constexpr int32 StepCount = UE_ARRAY_COUNT(Steps), Ribbons = 2;

/** How bright a step is against the bulbs, so that a metre of trunk gives the light it should. */
double ShareOf(const FStep& Step)
{
    const double Shown = Step.Wide > 0. ? 100. / Pitch * 2. * Trunk * Step.Wide : 100. * 2. * (Trunk + Step.Out);
    return Step.Light * Bulbs / Shown;
}

/** The middle of the trunk at a height, and how far it is to the bark there. */
FVector Core(int32 Kind, double High, double& Wide)
{
    FVector Middle = FVector::ZeroVector, Round[4];
    for (int32 I = 0; I < 4; ++I) Middle += (Round[I] = UPalmMapBeachPalms::Bark(Kind, High, I * .25, 0.)) * .25;
    Wide = 0.;
    for (const FVector& Each : Round) Wide += FVector::Dist(Each, Middle) * .25;
    return Middle;
}

float Reach()
{
    static const IConsoleVariable* const Scale = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ViewDistanceScale"));
    return Scale ? FMath::Max(.1f, Scale->GetFloat()) : 1.f;
}
}

void UPalmFarLights::Deinitialize()
{
    Holder = nullptr;
    Clear();
    Super::Deinitialize();
}

void UPalmFarLights::Clear()
{
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Sleeve = nullptr;
    Sources.Reset();
    Skins.Reset();
    Meshes.Reset();
    Glows.Reset();
    Groups.Reset();
    Parts.Reset();
    Watched.Reset();
    Stage = EStage::Waits;
    Began = Dark = -1.;
    Looked = FVector(1.e9);
    Seconds = WatchAt = 0.;
    Next = Palms = Pieces = Triangles = WatchNext = 0;
    bTold = false;
}

void UPalmFarLights::Plan()
{
    const UPalmMapBeachPalms* const Trees = GetWorld()->GetSubsystem<UPalmMapBeachPalms>();
    if (!Trees) return;
    for (const UPalmMapBeachPalms::FWound& Each : Trees->Wound())
    {
        const UStaticMeshComponent* const Part = Each.Part.Get();
        if (!Part || !Part->GetStaticMesh() || !Part->IsVisible() || !Part->GetOwner() || Part->GetOwner()->IsHidden()) continue;
        // The wire has a brightness of nothing; the bulbs are what shines.
        UMaterialInterface* Source = nullptr;
        int32 Bulb = 0;
        FGlow Glow;
        for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
        {
            UMaterialInterface* const Of = Part->GetMaterial(Slot);
            float Value = 0.f;
            if (Of && Of->GetScalarParameterValue(Brightness, Value) && Value > Glow.Bright) { Source = Of; Bulb = Slot; Glow.Bright = Value; }
        }
        if (!Source || !Source->GetVectorParameterValue(Tint, Glow.Colour)) continue;
        int32 Colour = Glows.IndexOfByPredicate([&](const FGlow& G) { return FMath::IsNearlyEqual(G.Bright, Glow.Bright, .01f) && G.Colour.Equals(Glow.Colour, .01f); });
        if (Colour == INDEX_NONE) { Colour = Glows.Add(Glow); Sources.Add(Source); }
        const FBox Box = Part->GetStaticMesh()->GetBoundingBox();
        FGroup* Group = Groups.FindByPredicate([&](const FGroup& G) { return G.Kind == Each.Kind && G.Glow == Colour; });
        if (!Group) Group = &Groups.Add_GetRef({Each.Kind, Colour, Box.Min.Z, Box.Max.Z});
        Group->Low = FMath::Max(4., FMath::Min(Group->Low, Box.Min.Z));
        Group->High = FMath::Max(Group->High, Box.Max.Z);
        Group->At.Add(Part->GetComponentTransform());
        Watched.Add({Each.Part, Bulb, Colour});
        ++Palms;
    }
}

// The paint of the houses takes the strings on their palms, too, some of them a moment after they were looked at here, and all anew when he chooses other colours.
bool UPalmFarLights::Painted(int32 Many)
{
    for (int32 Left = FMath::Min(Many, Watched.Num()); Left > 0; --Left)
    {
        const FWatch& Each = Watched[WatchNext++ % Watched.Num()];
        const UStaticMeshComponent* const Part = Each.Part.Get();
        if (!Part) continue;
        const UMaterialInterface* const Of = Part->GetMaterial(Each.Slot);
        FLinearColor Colour = Glows[Each.Glow].Colour;
        float Value = Glows[Each.Glow].Bright;
        if (Of) { Of->GetVectorParameterValue(Tint, Colour); Of->GetScalarParameterValue(Brightness, Value); }
        if (!Colour.Equals(Glows[Each.Glow].Colour, .02f) || !FMath::IsNearlyEqual(Value, Glows[Each.Glow].Bright, .02f)) return true;
    }
    return false;
}

UMaterialInstanceDynamic* UPalmFarLights::Skin(int32 Glow, int32 Step)
{
    if (Skins.Num() == 0) Skins.SetNum(Glows.Num() * StepCount);
    TObjectPtr<UMaterialInstanceDynamic>& Made = Skins[Glow * StepCount + Step];
    if (!Made && Sources[Glow])
    {
        // A painted string wears an instance made in the game, and of such a one no other can be made: only of what it was made of.
        const UMaterialInstanceDynamic* const Copy = Cast<UMaterialInstanceDynamic>(Sources[Glow].Get());
        Made = UMaterialInstanceDynamic::Create(Copy ? Copy->Parent.Get() : Sources[Glow].Get(), this);
        if (!Made) return nullptr;
        Made->SetVectorParameterValue(Tint, Glows[Glow].Colour);
        Made->SetScalarParameterValue(Brightness, float(Glows[Glow].Bright * ShareOf(Steps[Step])) * Bright);
    }
    return Made;
}

void UPalmFarLights::Put(UStaticMesh* Mesh, int32 Glow, int32 Step, const TArray<FTransform>& At, TArray<FVector>&& Where)
{
    UInstancedStaticMeshComponent* const Many = PalmTinyMany(Holder, Mesh, false, false);
    if (!Many || At.Num() == 0) return;
    const int32 Far = FMath::RoundToInt32(Steps[Step].Far * 100.f);
    Many->SetMaterial(0, Skin(Glow, Step));
    Many->SetCullDistances(Far - 100, Far);
    // Every step begins a little before the last one ends, for the pieces of a sleeve are measured one by one. It covers what it takes over from.
    Many->InstanceMinDrawDistance = FMath::RoundToInt32(Steps[Step].Near * 100.f) - (Step > 0 ? 150 : 0);
    // The pieces of a sleeve would each sway round their own foot. They begin where the palms stand still.
    Many->SetEvaluateWorldPositionOffset(Step < Ribbons);
    Many->SetWorldPositionOffsetDisableDistance(FMath::RoundToInt32(Wind));
    Many->SetVisibility(false);
    Many->AddInstances(At, false, true);
    Many->RegisterComponent();
    // Not all in one moment: every part has a dusk of its own.
    Parts.Add({Many, Step, .05f + .05f * FMath::Frac(Parts.Num() * .618f), MoveTemp(Where)});
    Pieces += At.Num();
    Triangles += Mesh->GetNumTriangles(0);
}

bool UPalmFarLights::Build()
{
    const int32 First = Groups.Num() * Ribbons, All = First + Glows.Num() * (StepCount - Ribbons);
    if (Next >= All) return true;
    const int32 I = Next++;
    FPalmTiny Shape;
    TArray<FVector> Where;
    if (I < First)
    {
        const FGroup& Group = Groups[I / Ribbons];
        const int32 Step = I % Ribbons, Number = UPalmMapBeachPalms::Number(Group.Kind);
        const FStep& S = Steps[Step];
        const double Start = Number > 0 && Number < UE_ARRAY_COUNT(Starts) ? Starts[Number] : 0., Tall = Group.High - Group.Low;
        const int32 Count = FMath::Clamp(FMath::CeilToInt32(Tall / Pitch * S.Sides), 1, 2000);
        const auto At = [&](int32 K, double Up)
        {
            const double Z = Group.Low + Tall * K / Count;
            return UPalmMapBeachPalms::Bark(Group.Kind, Z + Up, Start - Z / Pitch, S.Out);
        };
        for (int32 K = 0; K < Count; ++K) Shape.Quad(At(K + 1, S.Wide * .5), At(K, S.Wide * .5), At(K, S.Wide * -.5), At(K + 1, S.Wide * -.5), 0);
        for (const FTransform& Each : Group.At) Where.Add(Each.TransformPosition(FVector(0., 0., (Group.Low + Group.High) * .5)));
        UStaticMesh* const Mesh = Shape.Make(this, {Skin(Group.Glow, Step)}, false);
        Meshes.Add(Mesh);
        if (Mesh) Put(Mesh, Group.Glow, Step, Group.At, MoveTemp(Where));
        return false;
    }

    // One piece of a sleeve, a metre of trunk, for all palms of a colour.
    const int32 Glow = (I - First) / (StepCount - Ribbons), Step = Ribbons + (I - First) % (StepCount - Ribbons);
    if (!Sleeve)
    {
        const int32 Sides = Steps[Step].Sides;
        const auto At = [&](int32 K, double Z) { const double A = UE_DOUBLE_TWO_PI * K / Sides; return FVector(FMath::Cos(A), FMath::Sin(A), Z); };
        for (int32 K = 0; K < Sides; ++K) Shape.Quad(At(K, 1.), At(K + 1, 1.), At(K + 1, 0.), At(K, 0.), 0);
        Sleeve = Shape.Make(this, {Skin(Glow, Step)}, false);
        if (!Sleeve) return true;
    }
    TArray<FTransform> At;
    for (const FGroup& Group : Groups)
    {
        if (Group.Glow != Glow) continue;
        const int32 Count = FMath::Clamp(FMath::CeilToInt32((Group.High - Group.Low) / 110.), 1, 16);
        for (const FTransform& Each : Group.At)
            for (int32 K = 0; K < Count; ++K)
            {
                double Wide = 0., Above = 0.;
                const FVector A = Each.TransformPosition(Core(Group.Kind, FMath::Lerp(Group.Low, Group.High, double(K) / Count), Wide));
                const FVector B = Each.TransformPosition(Core(Group.Kind, FMath::Lerp(Group.Low, Group.High, double(K + 1) / Count), Above));
                const double Round = (Wide + Above) * .5 * Each.GetScale3D().X + Steps[Step].Out;
                At.Emplace(FQuat::FindBetweenNormals(FVector::UpVector, (B - A).GetSafeNormal()), A, FVector(Round, Round, FVector::Dist(A, B)));
                Where.Add(A);
            }
    }
    Put(Sleeve, Glow, Step, At, MoveTemp(Where));
    return false;
}

void UPalmFarLights::Show(const FVector& Eye)
{
    if (const float Want = FMath::Clamp(CVarFarBright.GetValueOnGameThread(), 0.f, 20.f); Want != Bright)
    {
        Bright = Want;
        for (int32 I = 0; I < Skins.Num(); ++I)
            if (Skins[I]) Skins[I]->SetScalarParameterValue(Brightness, float(Glows[I / StepCount].Bright * ShareOf(Steps[I % StepCount])) * Bright);
    }
    const UPalmMapBeachPalms* const Trees = GetWorld()->GetSubsystem<UPalmMapBeachPalms>();
    if (Trees && Trees->WindStops() != Wind)
    {
        Wind = Trees->WindStops();
        for (const FPart& Each : Parts)
            if (UInstancedStaticMeshComponent* const Many = Each.Part.Get(); Many && Each.Step < Ribbons)
            {
                Many->SetWorldPositionOffsetDisableDistance(FMath::RoundToInt32(Wind));
                Many->MarkRenderStateDirty();
            }
    }

    // Each palm is left out by the renderer where a step is not meant for it. What is left out here is a whole part, when none of its palms is anywhere near its step.
    const float Now = UPalmMapStage::DayRaised(GetWorld()) ? 0.f : PalmCity::Dark(GetWorld());
    if (Now == Dark && FVector::DistSquared(Eye, Looked) < FMath::Square(300.)) return;
    Dark = Now;
    Looked = Eye;
    const double Scale = Reach() * 100.;
    int32 Shown = 0;
    for (const FPart& Each : Parts)
    {
        UInstancedStaticMeshComponent* const Many = Each.Part.Get();
        if (!Many) continue;
        const bool bWas = Many->GetVisibleFlag();
        // More room for one that shows than for one that does not, so that nobody who stands on the line turns it on and off.
        const double Room = bWas ? 2600. : 1400., Low = Steps[Each.Step].Near * Scale - Room, High = Steps[Each.Step].Far * Scale + Room;
        const bool bWant = Dark >= Each.From && Each.Where.ContainsByPredicate([&](const FVector& At)
        {
            const double Off = FVector::Dist(At, Eye);
            return Off > Low && Off < High;
        });
        if (bWant != bWas) Many->SetVisibility(bWant);
        Shown += bWant ? 1 : 0;
    }
    if (Shown == 0 || bTold) return;
    bTold = true;
    UE_LOG(LogTemp, Display, TEXT("PALM_FARLIGHTS lit dark=%.2f parts=%d of %d bright=%.2f wind_m=%.0f"), Dark, Shown, Parts.Num(), Bright, Wind / 100.f);
}

void UPalmFarLights::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!CVarFarLights.GetValueOnGameThread())
    {
        if (Stage != EStage::Waits) Clear();
        return;
    }
    if (Stage == EStage::Nothing || !PalmMap::Of(World).bPalms || !Black.Look(World)) return;
    if (Stage != EStage::Waits && !IsValid(Holder)) { Clear(); return; }
    if (Stage == EStage::Stands)
    {
        if (const double Now = FPlatformTime::Seconds(); Now >= WatchAt)
        {
            WatchAt = Now + .2;
            if (Painted(Black.bNow ? Watched.Num() : 4)) { Clear(); Began = 0.; return; }
        }
        const APlayerController* const PC = World->GetFirstPlayerController();
        if (PC && PC->PlayerCameraManager) Show(PC->PlayerCameraManager->GetCameraLocation());
        return;
    }
    if (!Black.bGround) return;
    if (Stage == EStage::Waits)
    {
        if (!Black.bNow)
        {
            if (Began < 0.) Began = World->GetTimeSeconds();
            if (World->GetTimeSeconds() < Began + 3.) return;
        }
        Bright = FMath::Clamp(CVarFarBright.GetValueOnGameThread(), 0.f, 20.f);
        if (const UPalmMapBeachPalms* const Trees = World->GetSubsystem<UPalmMapBeachPalms>()) Wind = Trees->WindStops();
        Plan();
        Holder = Groups.Num() ? PalmTinyHolder(*World) : nullptr;
        Stage = Holder ? EStage::Builds : EStage::Nothing;
        if (!Holder) UE_LOG(LogTemp, Display, TEXT("PALM_FARLIGHTS no strings of lights on this map"));
        return;
    }
    const double From = FPlatformTime::Seconds();
    const bool bDone = Black.Build([this]() { return Build(); });
    Seconds += FPlatformTime::Seconds() - From;
    if (!bDone) return;
    Stage = EStage::Stands;
    UE_LOG(LogTemp, Display, TEXT("PALM_FARLIGHTS done palms=%d kinds=%d colours=%d parts=%d pieces=%d triangles=%d ms=%.0f"),
        Palms, Groups.Num(), Glows.Num(), Parts.Num(), Pieces, Triangles, Seconds * 1000.);
}
