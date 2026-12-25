#include "PalmFarLights.h"

#include "PalmCityState.h"
#include "PalmLawn.h"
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
    TEXT("1 = from the dusk on the strings of lights round the palms are seen from far away, too, as ribbons and sleeves that give as much light as the strings, which are thinner than a dot of the picture there. 0 = the strings only, as the map has them, by day, too."));
TAutoConsoleVariable<float> CVarFarBright(TEXT("palm.FarLights.Bright"), 1.f, TEXT("How bright those ribbons and sleeves are, times this. The strings stay as they are."));
TAutoConsoleVariable<int32> CVarDayOff(TEXT("palm.FarLights.DayOff"), 1, TEXT("1 = the strings round the palms are switched off by day. 0 = they shine at noon, too, as the map has them."));

const FName Brightness(TEXT("Brightness")), Tint(TEXT("Color"));

constexpr double Pitch = 18.;           // a string climbs so much with every turn, in centimetres, and turns anticlockwise on its way up, as seen from above
constexpr double Gives[2] = {480., 300.};       // so many square centimetres of light does a metre of a trunk show to one side: wound with bulbs, with a tube
constexpr double Trunk = 17.;           // half as wide as a trunk is, about
// Where round the trunk a turn begins, by the number of the palm's kind: only then a ribbon lies on the bulbs that it takes over from.
constexpr double Starts[] = {0., .942, .985, .331, 0., .951, .554};

// Near and Far in metres; the renderer goes by every palm's own distance. Wide: a ribbon's, in centimetres, 0 for a sleeve. Out: how far off the bark its corners are;
// between them it comes nearer, by a centimetre with ten sides a turn. Light: against that of the string. The first ribbons lie on the bark, below the outer edge of the
// string, and only fill in what it loses with the distance: in front of it they would hide a bright line behind a wide faint one. From where little is left of it they
// cover it and give all of its light. Bulbs are thicker than a tube and are seen for longer. The last sleeves are above it, as lamps in the dark look larger than they
// are and the air takes some. No step is much brighter than what was there before it. As he plays, at half the sharpness, none is thinner than about half a dot of the
// picture, which the renderer still catches, as it adds up a few frames.
struct FStep { float Near, Far; double Wide, Out; int32 Sides; double Light; };
constexpr int32 StepCount = 7, Ribbons = 4;
constexpr FStep Steps[2][StepCount] = {
    {{45.f, 60.f, 4.5, 1., 12, .25}, {60.f, 78.f, 7., 1.3, 10, .55}, {78.f, 110.f, 10., 3., 8, .9}, {0.f, 0.f, 0., 0., 0, 0.},
        {110.f, 320.f, 0., 5., 6, 1.}, {320.f, 520.f, 0., 14., 6, 1.1}, {520.f, 800.f, 0., 26., 6, 1.2}},
    {{30.f, 40.f, 3., .7, 16, .25}, {40.f, 52.f, 4.5, 1., 12, .55}, {52.f, 70.f, 7., 2.2, 8, 1.}, {70.f, 110.f, 10., 3., 8, 1.},
        {110.f, 320.f, 0., 5., 6, 1.}, {320.f, 520.f, 0., 14., 6, 1.1}, {520.f, 800.f, 0., 26., 6, 1.2}}};

/** By how many dots of the picture the renderer may be off when it simplifies the strings. The saving quality says two, and they are gone at half the distance.
 *  A lawn may ask for more for a moment. By night it does not take much from the strings, and ribbons that come nearer and go back would be seen. */
float EdgeNow()
{
    return FMath::Clamp(UPalmLawn::Plain(), 1.f, 4.f);
}

/** Where a step begins and ends, in centimetres. The ribbons go with what is left of the strings; where the sleeves take over is always the same. */
FVector2f Span(bool bTube, int32 Step, float Edge)
{
    const auto At = [Edge](float Metres) { return Metres * (Metres < Steps[0][Ribbons].Near ? 100.f / Edge : 100.f); };
    return FVector2f(At(Steps[bTube][Step].Near), At(Steps[bTube][Step].Far));
}

/** Every step begins a little before the last one ends, for the pieces of a sleeve are measured one by one. It covers what it takes over from. */
void Reaches(UInstancedStaticMeshComponent& Many, bool bTube, int32 Step, float Edge, float Wind)
{
    const FVector2f At = Span(bTube, Step, Edge);
    const int32 Far = FMath::RoundToInt32(At.Y);
    Many.SetCullDistances(Far - 100, Far);
    Many.InstanceMinDrawDistance = FMath::RoundToInt32(At.X) - (Step > 0 ? 150 : 0);
    Many.SetWorldPositionOffsetDisableDistance(FMath::RoundToInt32(Wind));
}

/** How bright a step is against the string, so that a metre of trunk gives the light it should. */
double ShareOf(bool bTube, int32 Step)
{
    const FStep& S = Steps[bTube][Step];
    const double Shown = S.Wide > 0. ? 100. / Pitch * 2. * Trunk * S.Wide : 100. * 2. * (Trunk + S.Out);
    return S.Light * Gives[bTube] / Shown;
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

void UPalmFarLights::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    After = FWorldDelegates::OnWorldPostActorTick.AddUObject(this, &UPalmFarLights::AfterCamera);
}

void UPalmFarLights::Deinitialize()
{
    FWorldDelegates::OnWorldPostActorTick.Remove(After);
    Holder = nullptr;       // it goes with the world, and so do the strings
    Watched.Reset();
    Clear();
    Super::Deinitialize();
}

void UPalmFarLights::Clear()
{
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    for (const FWatch& Each : Watched)
        if (UStaticMeshComponent* const Part = Each.bOff ? Each.Part.Get() : nullptr) Part->SetVisibility(true);
    Sleeve = nullptr;
    Sources.Reset();
    Skins.Reset();
    Meshes.Reset();
    Glows.Reset();
    Groups.Reset();
    Parts.Reset();
    Watched.Reset();
    Shapes.Reset();
    Stage = EStage::Waits;
    Began = Dark = -1.;
    Looked = FVector(1.e9);
    Seconds = WatchAt = 0.;
    Next = Palms = Pieces = Triangles = WatchNext = Wounds = Off = 0;
    bTold = false;
}

void UPalmFarLights::Plan()
{
    const UPalmMapBeachPalms* const Trees = GetWorld()->GetSubsystem<UPalmMapBeachPalms>();
    if (!Trees) return;
    Wounds = Trees->Wound().Num();
    for (const UPalmMapBeachPalms::FWound& Each : Trees->Wound())
    {
        const UStaticMeshComponent* const Part = Each.Part.Get();
        if (!Part || !Part->GetStaticMesh() || !Part->IsVisible() || !Part->GetOwner() || Part->GetOwner()->IsHidden()) continue;
        if (Watched.ContainsByPredicate([&](const FWatch& W) { return W.Part == Each.Part; })) continue;        // its level was shown twice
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
        Glow.bTube = Part->GetNumMaterials() == 1;      // bulbs have a wire and sockets, too
        int32 Colour = Glows.IndexOfByPredicate([&](const FGlow& G) { return G.bTube == Glow.bTube && FMath::IsNearlyEqual(G.Bright, Glow.Bright, .01f) && G.Colour.Equals(Glow.Colour, .01f); });
        if (Colour == INDEX_NONE) { Colour = Glows.Add(Glow); Sources.Add(Source); }
        const FBox Box = Part->GetStaticMesh()->GetBoundingBox();
        FGroup* Group = Groups.FindByPredicate([&](const FGroup& G) { return G.Kind == Each.Kind && G.Glow == Colour; });
        // Not all in one moment: the palms of a kind and colour have a dusk of their own.
        if (!Group) Group = &Groups.Add_GetRef({Each.Kind, Colour, Box.Min.Z, Box.Max.Z, .05f + .05f * FMath::Frac(Groups.Num() * .618f)});
        Group->Low = FMath::Max(4., FMath::Min(Group->Low, Box.Min.Z));
        Group->High = FMath::Max(Group->High, Box.Max.Z);
        Group->At.Add(Part->GetComponentTransform());
        Watched.Add({Each.Part, Bulb, Colour, Group->From});
        ++Palms;
    }
}

// The paint of the houses takes the strings on their palms, too, some of them a moment after they were looked at here, and all anew when he chooses other colours.
bool UPalmFarLights::Painted(int32 Many)
{
    if (const UPalmMapBeachPalms* const Trees = GetWorld()->GetSubsystem<UPalmMapBeachPalms>(); Trees && Trees->Wound().Num() != Wounds) return true;
    for (int32 Left = FMath::Min(Many, Watched.Num()); Left > 0; --Left)
    {
        const FWatch& Each = Watched[WatchNext++ % Watched.Num()];
        const UStaticMeshComponent* const Part = Each.Part.Get();
        if (!Part) return true;         // a palm that has left would leave its light standing in the air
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
        Made->SetScalarParameterValue(Brightness, float(Glows[Glow].Bright * ShareOf(Glows[Glow].bTube, Step)) * Bright);
    }
    return Made;
}

void UPalmFarLights::Put(UStaticMesh* Mesh, int32 Glow, int32 Step, float From, const TArray<FTransform>& At, TArray<FVector>&& Where)
{
    UInstancedStaticMeshComponent* const Many = PalmTinyMany(Holder, Mesh, false, false);
    if (!Many || At.Num() == 0) return;
    const bool bTube = Glows[Glow].bTube;
    Many->SetMaterial(0, Skin(Glow, Step));
    Reaches(*Many, bTube, Step, Edge, Wind);
    // The pieces of a sleeve would each sway round their own foot. They begin where the palms stand still.
    Many->SetEvaluateWorldPositionOffset(Step < Ribbons);
    Many->SetVisibility(false);
    Many->AddInstances(At, false, true);
    Many->RegisterComponent();
    Parts.Add({Many, Step, bTube, From, MoveTemp(Where)});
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
        const bool bTube = Glows[Group.Glow].bTube;
        const FStep& S = Steps[bTube][Step];
        if (S.Far <= 0.f) return false;         // bulbs do with one ribbon less
        // The palms of a kind wear the same ribbon, whatever its colour.
        const int32 Name = (Group.Kind * 2 + (bTube ? 1 : 0)) * StepCount + Step;
        int32 Is = Shapes.IndexOfByKey(Name);
        if (Is == INDEX_NONE)
        {
            const double Start = Number > 0 && Number < UE_ARRAY_COUNT(Starts) ? Starts[Number] : 0., Tall = Group.High - Group.Low;
            const int32 Count = FMath::Clamp(FMath::CeilToInt32(Tall / Pitch * S.Sides), 1, 2000);
            const auto At = [&](int32 K, double Up)
            {
                const double Z = Group.Low + Tall * K / Count;
                return UPalmMapBeachPalms::Bark(Group.Kind, Z + Up, Start - Z / Pitch, S.Out);
            };
            for (int32 K = 0; K < Count; ++K) Shape.Quad(At(K + 1, S.Wide * .5), At(K, S.Wide * .5), At(K, S.Wide * -.5), At(K + 1, S.Wide * -.5), 0);
            Is = Shapes.Add(Name);
            Meshes.Add(Shape.Make(this, {Skin(Group.Glow, Step)}, false));
        }
        for (const FTransform& Each : Group.At) Where.Add(Each.TransformPosition(FVector(0., 0., (Group.Low + Group.High) * .5)));
        if (Meshes[Is]) Put(Meshes[Is], Group.Glow, Step, Group.From, Group.At, MoveTemp(Where));
        return false;
    }

    // One piece of a sleeve, a metre of trunk, for all palms of a colour.
    const int32 Glow = (I - First) / (StepCount - Ribbons), Step = Ribbons + (I - First) % (StepCount - Ribbons);
    const FStep& S = Steps[Glows[Glow].bTube][Step];
    if (!Sleeve)
    {
        const auto At = [&](int32 K, double Z) { const double A = UE_DOUBLE_TWO_PI * K / S.Sides; return FVector(FMath::Cos(A), FMath::Sin(A), Z); };
        for (int32 K = 0; K < S.Sides; ++K) Shape.Quad(At(K, 1.), At(K + 1, 1.), At(K + 1, 0.), At(K, 0.), 0);
        Sleeve = Shape.Make(this, {Skin(Glow, Step)}, false);
        if (!Sleeve) return true;
    }
    float From = 1.f;
    TArray<FTransform> At;
    for (const FGroup& Group : Groups)
    {
        if (Group.Glow != Glow) continue;
        From = FMath::Min(From, Group.From);
        const int32 Count = FMath::Clamp(FMath::CeilToInt32((Group.High - Group.Low) / 110.), 1, 16);
        for (const FTransform& Each : Group.At)
            for (int32 K = 0; K < Count; ++K)
            {
                double Wide = 0., Above = 0.;
                const FVector A = Each.TransformPosition(Core(Group.Kind, FMath::Lerp(Group.Low, Group.High, double(K) / Count), Wide));
                const FVector B = Each.TransformPosition(Core(Group.Kind, FMath::Lerp(Group.Low, Group.High, double(K + 1) / Count), Above));
                const double Round = (Wide + Above) * .5 * Each.GetScale3D().X + S.Out;
                At.Emplace(FQuat::FindBetweenNormals(FVector::UpVector, (B - A).GetSafeNormal()), A, FVector(Round, Round, FVector::Dist(A, B)));
                Where.Add(A);
            }
    }
    Put(Sleeve, Glow, Step, From, At, MoveTemp(Where));
    return false;
}

// Each string goes off and on in the moment in which its ribbons do; a few a frame, where he looks on.
void UPalmFarLights::Switch()
{
    const bool bByDay = CVarDayOff.GetValueOnGameThread() == 0;
    const int32 Was = Off;
    int32 Left = Black.bNow ? Watched.Num() : 4;
    for (FWatch& Each : Watched)
    {
        const bool bOff = !bByDay && Dark < Each.From;
        if (bOff == Each.bOff) continue;
        if (Left-- <= 0) return;
        Each.bOff = bOff;
        Off += bOff ? 1 : -1;
        if (UStaticMeshComponent* const Part = Each.Part.Get()) Part->SetVisibility(!bOff);
    }
    if (Off != Was && (Off == 0 || Off == Watched.Num())) UE_LOG(LogTemp, Display, TEXT("PALM_FARLIGHTS strings off=%d of %d dark=%.2f"), Off, Watched.Num(), Dark);
}

void UPalmFarLights::Show(const FVector& Eye)
{
    if (const float Want = FMath::Clamp(CVarFarBright.GetValueOnGameThread(), 0.f, 20.f); Want != Bright)
    {
        Bright = Want;
        for (int32 I = 0; I < Skins.Num(); ++I)
            if (Skins[I]) Skins[I]->SetScalarParameterValue(Brightness, float(Glows[I / StepCount].Bright * ShareOf(Glows[I / StepCount].bTube, I % StepCount)) * Bright);
    }
    // Another quality: the palms stand still nearer by, and less of the strings is left.
    const UPalmMapBeachPalms* const Trees = GetWorld()->GetSubsystem<UPalmMapBeachPalms>();
    const float Stops = Trees ? Trees->WindStops() : Wind;
    if (const float Now = EdgeNow(); Now != Edge || Stops != Wind)
    {
        Edge = Now;
        Wind = Stops;
        Looked = FVector(1.e9);
        for (const FPart& Each : Parts)
            if (UInstancedStaticMeshComponent* const Many = Each.Part.Get(); Many && Each.Step < Ribbons)
            {
                Reaches(*Many, Each.bTube, Each.Step, Edge, Wind);
                Many->MarkRenderStateDirty();
            }
    }

    // Each palm is left out by the renderer where a step is not meant for it. What is left out here is a whole part, when none of its palms is anywhere near its step.
    const float Now = UPalmMapStage::DayRaised(GetWorld()) ? 0.f : PalmCity::Dark(GetWorld());
    const bool bSame = Now == Dark && FVector::DistSquared(Eye, Looked) < FMath::Square(300.);
    Dark = Now;
    Switch();
    if (bSame) return;
    Looked = Eye;
    const double Scale = Reach();
    int32 Shown = 0;
    for (const FPart& Each : Parts)
    {
        UInstancedStaticMeshComponent* const Many = Each.Part.Get();
        if (!Many) continue;
        const bool bWas = Many->GetVisibleFlag();
        // More room for one that shows than for one that does not, so that nobody who stands on the line turns it on and off.
        const FVector2f Its = Span(Each.bTube, Each.Step, Edge);
        const double Room = bWas ? 2600. : 1400., Low = Its.X * Scale - Room, High = Its.Y * Scale + Room;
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

// The camera finds its place after everybody's tick, and ours does nothing while the picture fades in. Asked there, the palms would lack their lights for a picture after
// every cut. The engine calls this in every frame but not in a pause; there Tick does.
void UPalmFarLights::AfterCamera(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
    if (World != GetWorld() || Stage != EStage::Stands || !IsValid(Holder)) return;
    const APlayerController* const PC = World->GetFirstPlayerController();
    if (PC && PC->PlayerCameraManager) Show(PC->PlayerCameraManager->GetCameraLocation());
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
    if (World->IsPaused()) AfterCamera(World, LEVELTICK_All, 0.f);      // the title page is a pause
    if (Stage == EStage::Nothing || !PalmMap::Of(World).bPalms || !Black.Look(World)) return;
    if (Stage != EStage::Waits && !IsValid(Holder)) { Clear(); return; }
    if (Stage == EStage::Stands)
    {
        if (const double Now = FPlatformTime::Seconds(); Now >= WatchAt)
        {
            WatchAt = Now + .2;
            if (Painted(Black.bNow ? Watched.Num() : 4)) { Clear(); Began = 0.; }
        }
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
        Edge = EdgeNow();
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
