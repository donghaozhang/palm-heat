#include "PalmNightWindows.h"

#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmMapBeachOursShapes.h"
#include "PalmMapBeachOursSigns.h"
#include "PalmMapBeachTraffic.h"
#include "PalmTiny.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
TAutoConsoleVariable<int32> CVarWindows(TEXT("palm.NightWindows"), 1, TEXT("1 = after sunset some rooms are dark, some dim, some bright, with coloured curtains and televisions, and lamps go on and off. 0 = every window shines alike, as the map has it."));
TAutoConsoleVariable<int32> CVarNeon(TEXT("palm.NightNeon"), 1, TEXT("1 = the neon of the houses lights up floor by floor, takes turns or breathes, and a sign flickers at times. 0 = all of it shines steadily."));
TAutoConsoleVariable<float> CVarCurtain(TEXT("palm.NightWindows.Curtain"), 2.2f, TEXT("How bright a lit curtain is."));
TAutoConsoleVariable<float> CVarBright(TEXT("palm.NightWindows.Bright"), .6f, TEXT("How much of their light the rooms of the houses keep at night, so that the room behind the glass is seen and not a pale pane. 1 = all of it."));
TAutoConsoleVariable<int32> CVarRound(TEXT("palm.NightWindows.Round"), 1, TEXT("1 = at night there is a lit or a dark room behind the round panes in the fronts by the sea. 0 = they are plain shining discs."));
TAutoConsoleVariable<float> CVarVivid(TEXT("palm.NightNeon.Vivid"), 1.7f, TEXT("How deep the colour of the neon is at night: what shines so bright turns white otherwise. 1 = the colour the map has."));
TAutoConsoleVariable<float> CVarNeonBright(TEXT("palm.NightNeon.Bright"), 1.35f, TEXT("The brightness of the neon at night, times this."));

TAutoConsoleVariable<float> CVarHalo(TEXT("palm.NightNeon.Halo"), .16f, TEXT("How bright the wall behind a neon tube is at night, in the colour of the tube. Cards that shine, not lamps. 0 = none."));

TAutoConsoleVariable<int32> CVarSunny(TEXT("palm.NightWindows.Sunny"), 1, TEXT("1 = by day the rooms behind the glass are dim and the neon is faint, as one sees them from a sunny street. 0 = the houses shine at noon as they do at night."));

struct FPartRow { int32 Role; const TCHAR* Path; };
// Role 22: the paint of a curtain with a light behind it. The table ends with a row that is not one, for there may be none.
const FPartRow Parts[] = {
#define PALM_DRESS_PART(Role, Path) {Role, TEXT(Path)},
#include "PalmMapBeach_Dress.inl"
    {-1, nullptr}};

const FName ColourName(TEXT("Color")), BrightName(TEXT("Brightness")), RandomName(TEXT("RandomScale")), TilingName(TEXT("Tiling")), GlowName(TEXT("EmissiveColour")), TintName(TEXT("TintColorAndOpacity"));
constexpr int32 HomeGroups = 32, ShopGroups = 12, FewGroups = 10, Phases = 4, TubeKinds = Phases + 1;       // the last kind of tube is worn out
constexpr double Storey = 350.;
enum EWay : int32 { Climbs, Turns, Breathes, Steady, Ways };

// Warm rooms, two with cold tubes, three coloured curtains, and the televisions: blue, blue, greenish.
const FLinearColor CurtainColours[] = {{1.f, .54f, .18f}, {1.f, .74f, .40f}, {.80f, .92f, 1.f}, {.62f, .84f, 1.f}, {1.f, .30f, .34f}, {.35f, .85f, .72f}, {.72f, .42f, 1.f}, {.36f, .56f, 1.f}, {.42f, .66f, 1.f}, {.40f, 1.f, .72f}};
constexpr int32 FirstTelevision = 7;
// The curtain's paint decides by the place of the window whether there is light behind it: with other sizes of its pattern it decides anew.
const double CurtainSizes[] = {1., 1.37, 1.83};
constexpr int32 CurtainTints = UE_ARRAY_COUNT(CurtainColours);
// How often each is taken, of fifteen: the two warm ones three times each, the first cold one twice, the others once.
const int32 CurtainDraw[] = {0, 0, 0, 1, 1, 1, 2, 2, 3, 4, 5, 6, 7, 8, 9};

// Behind the round panes: most rooms lit, no two neighbours alike. By CVarBright, as the other rooms.
// The last is not dealt out: it belongs to the tall window over the door, which is three rooms wide and three storeys high.
const float RoundLevels[] = {3.f, 2.2f, 3.6f, .9f, 2.7f, .12f, 3.2f, 1.5f, 2.6f};
constexpr int32 TallRoom = UE_ARRAY_COUNT(RoundLevels) - 1, RoundKinds = TallRoom;

float Hash(const FVector& At, int32 Salt)
{
    const uint32 H = HashCombine(HashCombine(GetTypeHash(FMath::RoundToInt32(At.X / 20.)), GetTypeHash(FMath::RoundToInt32(At.Y / 20.))), GetTypeHash(FMath::RoundToInt32(At.Z / 20.) + Salt * 7919));
    return ((H * 2654435761u) >> 8) / float(1 << 24);
}

// The weaker parts of a colour made weaker still.
FLinearColor Deep(const FLinearColor& Colour, float Power)
{
    const float Most = FMath::Max3(Colour.R, Colour.G, Colour.B);
    if (Most <= 0.f || Power == 1.f) return Colour;
    const auto Part = [&](float Is) { return Most * FMath::Pow(FMath::Max(Is, 0.f) / Most, Power); };
    return FLinearColor(Part(Colour.R), Part(Colour.G), Part(Colour.B), Colour.A);
}

// A card along a tube, flat on the wall it hangs on. False for one that is bent: there are few.
bool Halo(const UStaticMeshComponent& Tube, const FVector& Middle, FPalmTiny& Into)
{
    if (!Tube.GetStaticMesh()) return false;
    const FBoxSphereBounds Own = Tube.GetStaticMesh()->GetBounds();
    const FTransform& Is = Tube.GetComponentTransform();
    const FVector Half = Own.BoxExtent * Is.GetScale3D().GetAbs();
    const int32 Long = Half.X >= Half.Y && Half.X >= Half.Z ? 0 : Half.Y >= Half.Z ? 1 : 2;
    if (Half[Long] < 25. || FMath::Max(Half[(Long + 1) % 3], Half[(Long + 2) % 3]) > Half[Long] * .35) return false;
    const auto Axis = [&Is](int32 I) { return Is.GetUnitAxis(I == 0 ? EAxis::X : I == 1 ? EAxis::Y : EAxis::Z); };
    const FVector Along = Axis(Long);
    // The walls stand upright. Beside an upright tube the wall lies across the way the piece looks, which is its X.
    FVector Across = FMath::Abs(Along.Z) < .7 ? FVector::UpVector - Along * Along.Z : Axis(Long == 0 ? 1 : 0) ^ Along;
    if (!Across.Normalize()) return false;
    const FVector At = Is.TransformPosition(Own.Origin) - Middle, A = Along * (Half[Long] + 40.), B = Across * 55.;
    Into.Quad(At - A + B, At + A + B, At + A - B, At - A - B, 0);
    return true;
}

// How much of its light a room gives, for a roll from 0 to 1.
float Room(bool bShop, float Roll)
{
    if (bShop) return Roll < .22f ? .05f : Roll < .42f ? .5f : 1.45f;
    return Roll < .34f ? .03f : Roll < .56f ? .22f : Roll < .86f ? .7f + (Roll - .56f) * 1.8f : 2.f;
}

bool Named(const UMaterialInterface* Paint, const TCHAR* Word)
{
    for (int32 Deep = 0; Paint && Deep < 6; ++Deep)
    {
        if (Paint->GetName().Contains(Word)) return true;
        const UMaterialInstance* const Copy = Cast<UMaterialInstance>(Paint);
        Paint = Copy ? Copy->Parent.Get() : nullptr;
    }
    return false;
}
}

void UPalmNightWindows::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    bOn = PalmMap::Of(&World).bLanes;
    if (!bOn) return;
    Sources.AddDefaulted();
    Added = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &UPalmNightWindows::LevelAdded);
    for (ULevel* Level : World.GetLevels()) if (Level) Searches.Add({Level, 0});
}

void UPalmNightWindows::Deinitialize()
{
    if (Added.IsValid()) FWorldDelegates::LevelAddedToWorld.Remove(Added);
    Added.Reset();
    Places.Reset();
    Searches.Reset();
    Signs.Reset();
    Panes.Reset();
    Halos.Reset();
    HaloHolder = nullptr;       // it goes with the world
    Super::Deinitialize();
}

void UPalmNightWindows::LevelAdded(ULevel* Level, UWorld* World)
{
    if (Level && World == GetWorld()) Searches.Add({Level, 0});
}

int32 UPalmNightWindows::SourceOf(UMaterialInterface* Paint)
{
    if (!Paint) return 0;
    if (const int32* Is = Known.Find(Paint)) return *Is;
    FSource From;
    float Is = 0.f, Tiling = 0.f;
    if (Paint->GetScalarParameterValue(BrightName, From.Base) && From.Base > 0.f)
    {
        if (Paint->GetScalarParameterValue(RandomName, Is) && Paint->GetScalarParameterValue(TilingName, Tiling)) From.Kind = Named(Paint, TEXT("Shop")) ? EKind::Shops : EKind::Homes;
        else if (Paint->GetVectorParameterValue(ColourName, From.Colour) && Named(Paint, TEXT("Neon"))) From.Kind = EKind::Neon;
    }
    if (From.Kind == EKind::None) { Known.Add(Paint, 0); return 0; }

    From.Shown = From.Colour;
    From.First = Made.Num();
    From.Many = From.Kind == EKind::Neon ? TubeKinds : From.Base > 3.f ? FewGroups : From.Kind == EKind::Shops ? ShopGroups : HomeGroups;
    const int32 Index = Sources.Num();
    // By turns, so that the four ways are all to be seen however many paints there are.
    int32 Tubes = 0;
    for (const FSource& Each : Sources) Tubes += Each.Kind == EKind::Neon ? 1 : 0;
    From.Way = Tubes % Ways;
    // A copy cannot be made from a copy: it is made from what that one was made from, and gets its numbers.
    UMaterialInstanceDynamic* const First = Cast<UMaterialInstanceDynamic>(Paint);
    UMaterialInterface* const Parent = First ? First->Parent.Get() : Paint;
    if (!Parent || Parent->IsA<UMaterialInstanceDynamic>()) { Known.Add(Paint, 0); return 0; }
    for (int32 I = 0; I < From.Many; ++I)
    {
        UMaterialInstanceDynamic* const Copy = UMaterialInstanceDynamic::Create(Parent, this);
        if (First) Copy->CopyParameterOverrides(First);
        Made.Add(Copy);
        FGroup& Group = Groups.AddDefaulted_GetRef();
        if (From.Kind == EKind::Neon) continue;
        Group.Level = Room(From.Kind == EKind::Shops, FMath::Frac((I * 7 % From.Many + .5f) / From.Many));      // every kind of room from the start
        Group.Next = Dice.FRandRange(8.f, 150.f);
    }
    for (int32 I = From.First; I < Made.Num(); ++I) Known.Add(Made[I], 0);
    Kept.AddUnique(Paint);
    From.Worn = Kept.IndexOfByKey(Paint);
    Known.Add(Paint, Index);
    Sources.Add(From);
    return Index;
}

int32 UPalmNightWindows::Pick(const FSource& From, const UStaticMeshComponent& Part) const
{
    const FVector At = Part.Bounds.Origin;
    if (From.Kind == EKind::Neon)
    {
        if (Hash(At, 3) < .05f) return From.First + Phases;
        if (From.Way == Climbs) return From.First + (FMath::FloorToInt32(At.Z / Storey) % Phases + Phases) % Phases;
        return From.First + int32(Hash(At, 4) * Phases) % Phases;
    }
    // Behind the large panes of the houses by the sea, too, but not on the ground floor, where the shops and the bars are.
    const float Share = From.Kind == EKind::Homes ? .45f : From.Kind == EKind::Shops && At.Z > PalmBeachTraffic::RoadZ() + 480. ? .4f : 0.f;
    if (Curtains.Num() && Hash(At, 1) < Share)
    {
        // Only where there is light behind it does it hang.
        for (int32 First = 0; First + CurtainTints <= Curtains.Num(); First += CurtainTints)
        {
            float Scale = 0.f;
            Made[Curtains[First]]->GetScalarParameterValue(RandomName, Scale);
            if (Scale <= 1.f) continue;
            const double X = FMath::Frac(At.X / Scale), Y = FMath::Frac(At.Y / Scale), Z = FMath::Frac(At.Z / Scale);
            if (X + FMath::Sin(2. * UE_DOUBLE_PI * X) + Y + FMath::Sin(2. * UE_DOUBLE_PI * Z) < .42) return Curtains[First + CurtainDraw[int32(Hash(At, 2) * UE_ARRAY_COUNT(CurtainDraw)) % UE_ARRAY_COUNT(CurtainDraw)]];
        }
    }
    return From.First + int32(Hash(At, 5) * From.Many) % From.Many;
}

void UPalmNightWindows::Take(UStaticMeshComponent& Part)
{
    const int32 Slots = Part.GetNumMaterials();
    for (int32 Slot = 0; Slot < Slots; ++Slot)
    {
        UMaterialInterface* const Paint = Part.GetMaterial(Slot);
        const int32 Source = SourceOf(Paint);
        if (Source == 0) continue;
        FPlace& Place = Places.AddDefaulted_GetRef();
        Place.Part = &Part;
        Place.Slot = Slot;
        Place.bNeon = Sources[Source].Kind == EKind::Neon;
        if (Part.OverrideMaterials.IsValidIndex(Slot) && Part.OverrideMaterials[Slot]) Place.Was = Kept.AddUnique(Part.OverrideMaterials[Slot]);
        Place.Now = Pick(Sources[Source], Part);
        if (Place.bNeon ? bNeonOn : bWindows) Part.SetMaterial(Slot, Made[Place.Now]);
    }
}

void UPalmNightWindows::Look(int32 Actors)
{
    const double From = FPlatformTime::Seconds();
    if (!bCurtainAsked)
    {
        bCurtainAsked = true;
        for (const FPartRow& Row : Parts)
        {
            UMaterialInterface* const Curtain = Row.Role == 22 ? LoadObject<UMaterialInterface>(nullptr, Row.Path) : nullptr;
            FLinearColor Glow;
            if (!Curtain || !Curtain->GetVectorParameterValue(GlowName, Glow)) continue;
            Known.Add(Curtain, 0);
            float Pattern = 0.f;
            Curtain->GetScalarParameterValue(RandomName, Pattern);
            for (int32 I = 0; I < CurtainTints * int32(UE_ARRAY_COUNT(CurtainSizes)); ++I)
            {
                const FLinearColor& Colour = CurtainColours[I % CurtainTints];
                UMaterialInstanceDynamic* const Copy = UMaterialInstanceDynamic::Create(Curtain, this);
                if (Pattern > 1.f) Copy->SetScalarParameterValue(RandomName, float(Pattern * CurtainSizes[I / CurtainTints]));
                Copy->SetVectorParameterValue(GlowName, Colour);
                Known.Add(Copy, 0);
                Curtains.Add(Made.Add(Copy));
                Groups.AddDefaulted();
            }
        }
    }
    TInlineComponentArray<UStaticMeshComponent*> Found;
    while (Actors > 0 && Searches.Num())
    {
        ULevel* const Level = Searches[0].Level.Get();
        if (!Level || Searches[0].Next >= Level->Actors.Num()) { Searches.RemoveAt(0); continue; }
        AActor* const Actor = Level->Actors[Searches[0].Next++];
        --Actors;
        ++Looked;
        // What the program itself put up has its own keeper.
        if (!IsValid(Actor) || !Actor->HasAnyFlags(RF_WasLoaded)) continue;
        Found.Reset();
        Actor->GetComponents(Found);
        for (UStaticMeshComponent* Part : Found) if (Part && Part->GetStaticMesh()) Take(*Part);
    }
    Seconds += FPlatformTime::Seconds() - From;
    if (Searches.Num() == 0) bSay = true;
}

void UPalmNightWindows::Lay(bool bNeon, bool bOurs)
{
    Places.RemoveAll([](const FPlace& Place) { return !Place.Part.IsValid(); });
    for (const FPlace& Place : Places)
        if (Place.bNeon == bNeon) Place.Part->SetMaterial(Place.Slot, bOurs ? Made[Place.Now].Get() : Kept.IsValidIndex(Place.Was) ? Kept[Place.Was].Get() : nullptr);
    // Others may have taken one of ours for the paint of the house: the shapes that are added to it copy its numbers again and again.
    if (!bOurs) Rest(bNeon);
    PalmCity::Did(TEXT("window paints"), Places.Num());
}

void UPalmNightWindows::Follow(FSource& From)
{
    const UMaterialInterface* const Worn = Kept.IsValidIndex(From.Worn) ? Kept[From.Worn].Get() : nullptr;
    if (!Worn) return;
    FLinearColor Colour = From.Colour;
    Worn->GetVectorParameterValue(ColourName, Colour);
    Worn->GetScalarParameterValue(BrightName, From.Base);
    From.Colour = Colour;
    // Deep by night only: by day the tubes are what they are.
    const float Dark = bNeonOn && !UPalmMapStage::DayRaised(GetWorld()) ? PalmCity::Dark(GetWorld()) : 0.f;
    Colour = Deep(Colour, FMath::Lerp(1.f, FMath::Clamp(CVarVivid.GetValueOnGameThread(), 1.f, 4.f), Dark));
    if (Colour.Equals(From.Shown, .004f) && (Dark > 0.f || Colour == From.Shown)) return;
    From.Shown = Colour;
    for (int32 I = From.First; I < From.First + From.Many; ++I) Made[I]->SetVectorParameterValue(ColourName, Colour);
}

void UPalmNightWindows::Rest(bool bNeon)
{
    for (FSource& From : Sources)
    {
        if (From.Kind == EKind::None || (From.Kind == EKind::Neon) != bNeon) continue;
        if (bNeon) Follow(From);
        for (int32 I = From.First; I < From.First + From.Many; ++I)
        {
            if (Groups[I].Shown == From.Base) continue;
            Groups[I].Shown = From.Base;
            Made[I]->SetScalarParameterValue(BrightName, From.Base);
        }
    }
}

// A few groups a turn: whose lamp is switched, and what a television throws at its curtain.
void UPalmNightWindows::Homes(double Now, float Show)
{
    for (const FSource& From : Sources)
    {
        if (From.Kind != EKind::Homes && From.Kind != EKind::Shops) continue;
        const float Full = From.Kind == EKind::Homes || From.Base > 3.f ? FMath::Clamp(CVarBright.GetValueOnGameThread(), .1f, 1.f) : 1.f;
        const float Seen = FMath::Lerp(1.f, From.Kind == EKind::Homes ? .15f : .32f, Sun);
        for (int32 I = From.First; I < From.First + From.Many; ++I)
        {
            FGroup& Group = Groups[I];
            if (Now >= Group.Next)
            {
                Group.Next = Now + (From.Kind == EKind::Shops ? Dice.FRandRange(150.f, 400.f) : Dice.FRandRange(60.f, 180.f));
                if (Now > 5.) Group.Level = Room(From.Kind == EKind::Shops, Dice.FRand());
            }
            const float Want = From.Base * FMath::Lerp(1.f, Group.Level * Full, Show) * Seen;
            if (FMath::Abs(Want - Group.Shown) < .002f) continue;
            Group.Shown = Want;
            Made[I]->SetScalarParameterValue(BrightName, Want);
        }
    }
    const float Bright = CVarCurtain.GetValueOnGameThread() * Show * FMath::Lerp(1.f, .2f, Sun);
    for (int32 I = 0; I < Curtains.Num(); ++I)
    {
        FGroup& Group = Groups[Curtains[I]];
        float Want = Bright;
        if (I % CurtainTints >= FirstTelevision)
        {
            // The picture cuts every second or so, and flickers a little in between.
            if (Now >= Group.Next) { Group.Next = Now + Dice.FRandRange(.25f, 2.2f); Group.Level = Dice.FRandRange(.25f, 1.5f); }
            Want *= Group.Level * (.88f + .12f * FMath::Sin(float(FMath::Fmod(Now * 11. + I * 2., 2. * UE_DOUBLE_PI))));
        }
        if (FMath::Abs(Want - Group.Shown) < .01f) continue;
        Group.Shown = Want;
        Made[Curtains[I]]->SetScalarParameterValue(BrightName, Want);
    }
}

void UPalmNightWindows::Tubes(double Now, float Show)
{
    const float Boost = FMath::Lerp(1.f, FMath::Clamp(CVarNeonBright.GetValueOnGameThread(), .1f, 5.f), UPalmMapStage::DayRaised(GetWorld()) ? 0.f : PalmCity::Dark(GetWorld()));
    const bool bCheck = Now >= CheckAt;
    if (bCheck) CheckAt = Now + 2.;
    for (int32 S = 1; S < Sources.Num(); ++S)
    {
        FSource& From = Sources[S];
        if (From.Kind != EKind::Neon) continue;
        if (bCheck) Follow(From);           // the houses can be painted anew while he plays
        const double Clock = Now + S * 1.7;
        for (int32 K = 0; K < From.Many; ++K)
        {
            float Part = 1.f;
            if (K == Phases)
            {
                // Worn out: mostly on, at times it stutters, and now and then it is off for a while.
                const double Beat = FMath::Fmod(Clock, 9.);
                Part = Beat < 5.5 ? 1.f : Beat < 6.6 ? (FMath::Fmod(Clock * 13., 1.) < .5 ? .15f : 1.1f) : Beat < 8. ? .08f : FMath::Fmod(Clock * 9., 1.) < .4 ? .2f : 1.f;
            }
            else if (From.Way == Climbs)
            {
                // One storey after the other lights up, all shine for a while, and they go out the same way.
                const double Beat = FMath::Fmod(Clock, 7.) - K * .28;
                Part = Beat < 0. ? .12f : Beat < 5. ? 1.25f : .12f;
            }
            else if (From.Way == Turns) Part = ((FMath::FloorToInt32(Clock / .8) + K) & 1) ? 1.3f : .3f;
            else if (From.Way == Breathes) Part = .8f + .45f * float(FMath::Sin(Clock * 1.5 + K * 1.2));
            FGroup& Group = Groups[From.First + K];
            const float Want = From.Base * Boost * FMath::Lerp(1.f, Part, Show) * FMath::Lerp(1.f, .3f, Sun);
            if (FMath::Abs(Want - Group.Shown) < .015f * From.Base) continue;
            Group.Shown = Want;
            Made[From.First + K]->SetScalarParameterValue(BrightName, Want);
        }
    }
}

void UPalmNightWindows::PlanHalos()
{
    bHalosPlanned = true;
    HaloHolder = PalmTinyHolder(*GetWorld());
    UMaterialInterface* const Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/BlastFx/Materials/M_PalmGlow.M_PalmGlow"));
    if (!HaloHolder || !Base) return;
    TMap<int32, int32> Of;
    for (const FPlace& Place : Places)
    {
        const UStaticMeshComponent* const Part = Place.Part.Get();
        if (!Place.bNeon || !Part || !Part->IsVisible()) continue;
        const int32 Source = Sources.IndexOfByPredicate([&](const FSource& Each) { return Each.Kind == EKind::Neon && Place.Now >= Each.First && Place.Now < Each.First + Each.Many; });
        if (Source == INDEX_NONE) continue;
        int32& Index = Of.FindOrAdd(Place.Now, INDEX_NONE);
        if (Index == INDEX_NONE)
        {
            Index = Halos.AddDefaulted();
            Halos[Index].Source = Source;
            Halos[Index].Group = Place.Now;
            HaloPaints.Add(UMaterialInstanceDynamic::Create(Base, this));
            HaloMeshes.Add(nullptr);
        }
        Halos[Index].Tubes.Add({Place.Part, Part->GetComponentLocation()});
    }
}

void UPalmNightWindows::ShapeHalo(int32 Index)
{
    FHalo& Each = Halos[Index];
    Each.Tubes.RemoveAll([](const FTube& Tube) { return !Tube.Part.IsValid() || !Tube.Part->IsVisible() || !Tube.Part->GetComponentLocation().Equals(Tube.At, 5.); });
    UStaticMeshComponent* Card = Each.Card.Get();
    FPalmTiny Shape;
    FVector Middle = FVector::ZeroVector;
    for (const FTube& Tube : Each.Tubes) Middle += Tube.At / Each.Tubes.Num();
    int32 Many = 0;
    for (const FTube& Tube : Each.Tubes) Many += Halo(*Tube.Part, Middle, Shape) ? 1 : 0;
    HaloMeshes[Index] = Many ? Shape.Make(this, {HaloPaints[Index]}) : nullptr;
    PalmCity::Did(TEXT("neon halo"));
    if (!HaloMeshes[Index]) { if (Card) Card->DestroyComponent(); Each.Card = nullptr; return; }
    if (!Card)
    {
        Card = NewObject<UStaticMeshComponent>(HaloHolder, NAME_None, RF_Transient);
        HaloHolder->AddInstanceComponent(Card);
        Card->SetMobility(EComponentMobility::Movable);
        Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Card->SetGenerateOverlapEvents(false);
        Card->SetCanEverAffectNavigation(false);
        Card->SetCastShadow(false);
        Card->SetReceivesDecals(false);
        Card->SetVisibleInRayTracing(false);
        Card->bAffectDistanceFieldLighting = false;
        Card->bAffectDynamicIndirectLighting = false;
        Card->SetupAttachment(HaloHolder->GetRootComponent());
        Card->SetVisibility(false);
        Card->SetStaticMesh(HaloMeshes[Index]);
        Card->SetRelativeLocation(Middle);
        Card->RegisterComponent();
        Each.Card = Card;
        Each.Shown = -1.f;
        return;
    }
    Card->SetStaticMesh(HaloMeshes[Index]);
    Card->SetRelativeLocation(Middle);
}

void UPalmNightWindows::ShineHalos(float Dark)
{
    const float Most = bNeonOn ? FMath::Max(CVarHalo.GetValueOnGameThread(), 0.f) * FMath::GetMappedRangeValueClamped(FVector2f(.2f, .8f), FVector2f(0.f, 1.f), Dark) : 0.f;
    if (Most <= 0.f && !bHalosShown) return;
    bHalosShown = Most > 0.f;
    const float Boost = FMath::Lerp(1.f, FMath::Clamp(CVarNeonBright.GetValueOnGameThread(), .1f, 5.f), Dark);
    for (int32 I = 0; I < Halos.Num(); ++I)
    {
        FHalo& Each = Halos[I];
        UStaticMeshComponent* const Card = Each.Card.Get();
        UMaterialInstanceDynamic* const Paint = HaloPaints[I];
        if (!Card || !Paint) continue;
        const FSource& From = Sources[Each.Source];
        const float Want = Most * FMath::Clamp(Groups[Each.Group].Shown / FMath::Max(From.Base * Boost, .01f), 0.f, 1.5f);
        const bool bShow = Want > .004f;
        if (Card->GetVisibleFlag() != bShow) Card->SetVisibility(bShow);
        if (!bShow) continue;
        // Much tint and little glow: the heart of that paint is white by itself.
        const float Strongest = FMath::Max3(From.Shown.R, From.Shown.G, From.Shown.B);
        if (const FLinearColor Tint = From.Shown * (8.f / FMath::Max(Strongest, .01f)); !Tint.Equals(Each.Tint, .03f)) { Each.Tint = Tint; Paint->SetVectorParameterValue(TEXT("Tint"), Tint); }
        if (FMath::Abs(Want - Each.Shown) < .004f) continue;
        Each.Shown = Want;
        Paint->SetScalarParameterValue(TEXT("Glow"), Want / 8.f);
    }
    // One a turn: where a tube was blown off its wall, its card goes, too.
    if (Halos.Num() == 0) return;
    HaloWatch = (HaloWatch + 1) % Halos.Num();
    if (Halos[HaloWatch].Card.IsValid() && Halos[HaloWatch].Tubes.ContainsByPredicate([](const FTube& Tube) { return !Tube.Part.IsValid() || !Tube.Part->IsVisible() || !Tube.Part->GetComponentLocation().Equals(Tube.At, 5.); }))
        ShapeHalo(HaloWatch);
}

// The signs were put up by the program: their pictures belong to the keeper of the signs.
void UPalmNightWindows::FindSigns()
{
    const ULevel* const Level = GetWorld()->PersistentLevel;
    if (!Level) return;
    TInlineComponentArray<UStaticMeshComponent*> Found;
    for (int32 Left = 1500; Left > 0 && SignActor < Level->Actors.Num(); --Left)
    {
        const AActor* const Actor = Level->Actors[SignActor++];
        if (!IsValid(Actor) || Actor->HasAnyFlags(RF_WasLoaded) || Actor->GetClass() != AActor::StaticClass()) continue;
        Found.Reset();
        Actor->GetComponents(Found);
        for (UStaticMeshComponent* Part : Found)
        {
            UMaterialInstanceDynamic* const Paint = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0));
            if (!Paint || !Cast<UPalmMapBeachOursSigns>(Paint->GetOuter())) continue;
            FSign& Sign = Signs.AddDefaulted_GetRef();
            Sign.Part = Part;
            Sign.Paint = Paint;
            Sign.Seed = Signs.Num();
            Sign.From = GetWorld()->GetTimeSeconds() + 3. + (Sign.Seed * 37 % 29);
        }
    }
    if (SignActor < Level->Actors.Num()) return;
    SignActor = 0;
    SignsAt = Signs.Num() ? 1.e12 : GetWorld()->GetTimeSeconds() + 30.;         // none yet, or they are taken down for now
    if (Signs.Num() || !bSignsSaid) UE_LOG(LogTemp, Display, TEXT("PALM_NIGHTWINDOWS signs=%d"), Signs.Num());
    bSignsSaid = true;
}

void UPalmNightWindows::FindPanes()
{
    const ULevel* const Level = GetWorld()->PersistentLevel;
    if (!Level || FPlatformTime::Seconds() < PanesAt) return;
    TInlineComponentArray<UStaticMeshComponent*> Found;
    for (int32 Left = 1500; Left > 0 && PaneActor < Level->Actors.Num(); --Left)
    {
        const AActor* const Actor = Level->Actors[PaneActor++];
        if (!IsValid(Actor) || Actor->HasAnyFlags(RF_WasLoaded) || Actor->GetClass() != AActor::StaticClass()) continue;
        Found.Reset();
        Actor->GetComponents(Found);
        for (UStaticMeshComponent* Part : Found)
        {
            // A thin disc that stands upright, one by itself. The round lamps are thicker, and the dark panes are laid many in one.
            if (!Part || !Part->GetStaticMesh() || Part->IsA<UInstancedStaticMeshComponent>()) continue;
            const FVector Size = Part->GetComponentScale().GetAbs();
            const bool bRound = Part->GetStaticMesh()->GetFName() == TEXT("Cylinder") && Size.X > .9 && Size.X < 3. && FMath::IsNearlyEqual(Size.X, Size.Y, .01) && Size.Z < .06 && FMath::Abs(Part->GetUpVector().Z) < .1;
            const bool bTall = Part->GetStaticMesh()->GetFName() == TEXT("Cube") && Size.X > .2 && Size.X < .3 && Size.Y > 3. && Size.Y < 4. && Size.Z > 8. && Size.Z < 10.;
            if (!bRound && !bTall) continue;
            UMaterialInterface* const Paint = Part->GetMaterial(0);
            if (!Paint || !Cast<UPalmMapBeachOursShapes>(Paint->GetOuter())) continue;
            // They come row by row, so a pane and the ones beside it, above it and below it differ.
            Panes.Add({Part, Paint, bTall ? TallRoom : Panes.Num() * 3 % RoundKinds});
        }
    }
    if (PaneActor < Level->Actors.Num()) return;
    PaneActor = 0;
    PanesAt = FPlatformTime::Seconds() + 10.;
    if (Panes.Num()) UE_LOG(LogTemp, Display, TEXT("PALM_NIGHTWINDOWS round=%d"), Panes.Num());
}

void UPalmNightWindows::RoundRooms()
{
    // The houses can be put up anew, and then their panes are others.
    if (PaneActor == 0 && Panes.ContainsByPredicate([](const FPane& Pane) { return !Pane.Part.IsValid(); })) { Panes.Reset(); PanesAt = 0.; }
    if (Panes.Num() == 0 || PaneActor != 0) { FindPanes(); return; }
    if (RoundPaints.Num() == 0)
    {
        const FSource* const Home = Sources.FindByPredicate([](const FSource& Each) { return Each.Kind == EKind::Homes && Each.Base < 3.f; });
        UMaterialInstanceDynamic* const Like = Home ? Made[Home->First].Get() : nullptr;
        if (!Like || !Like->Parent) return;
        for (int32 I = 0; I <= TallRoom; ++I)
        {
            UMaterialInstanceDynamic* const Copy = UMaterialInstanceDynamic::Create(Like->Parent, this);
            Copy->CopyParameterOverrides(Like);
            Copy->SetScalarParameterValue(BrightName, Home->Base * RoundLevels[I] * FMath::Clamp(CVarBright.GetValueOnGameThread(), .1f, 1.f));
            if (I == TallRoom) Copy->SetScalarParameterValue(TilingName, 3.f);
            Known.Add(Copy, 0);
            RoundPaints.Add(Copy);
        }
    }
    if (FMath::Abs(Sun - RoundSun) > .02f)
        if (const FSource* const Home = Sources.FindByPredicate([](const FSource& Each) { return Each.Kind == EKind::Homes && Each.Base < 3.f; }))
        {
            RoundSun = Sun;
            for (int32 I = 0; I < RoundPaints.Num(); ++I) RoundPaints[I]->SetScalarParameterValue(BrightName, Home->Base * RoundLevels[I] * FMath::Clamp(CVarBright.GetValueOnGameThread(), .1f, 1.f) * FMath::Lerp(1.f, .15f, Sun));
        }
    // By day the houses' keeper lays a paint without light on them, and after dark the shining one again: ours follows.
    const bool bRooms = bWindows && CVarRound.GetValueOnGameThread() != 0 && !UPalmMapStage::DayRaised(GetWorld());
    for (FPane& Pane : Panes)
    {
        UStaticMeshComponent* const Part = Pane.Part.Get();
        if (!Part) continue;
        UMaterialInterface* const Ours = RoundPaints[Pane.Room];
        UMaterialInterface* const Is = Part->GetMaterial(0);
        if (bRooms && Is != Ours) { Pane.Was = Is; Part->SetMaterial(0, Ours); }
        else if (!bRooms && Is == Ours && Pane.Was.IsValid()) Part->SetMaterial(0, Pane.Was.Get());
    }
}

void UPalmNightWindows::Steady()
{
    for (FSign& Sign : Signs)
    {
        if (UMaterialInstanceDynamic* const Paint = Sign.Paint.Get(); Paint && Sign.Wrote >= 0.f) Paint->SetVectorParameterValue(TintName, Sign.Own);
        Sign.Wrote = -1.f;
    }
}

// A sign stutters for half a second every half a minute or so. Its brightness belongs to whoever put it up, so it gets back what it had.
void UPalmNightWindows::Buzz(double Now, float Show)
{
    // Where the signs were put up anew, the new ones are looked for.
    if (Signs.ContainsByPredicate([](const FSign& Sign) { return !Sign.Part.IsValid() || !Sign.Paint.IsValid(); }))
    {
        Steady();
        Signs.Reset();
        SignActor = 0;
        SignsAt = Now + 4.;
        return;
    }
    for (FSign& Sign : Signs)
    {
        if (Now < Sign.From) continue;
        UMaterialInstanceDynamic* const Paint = Sign.Paint.Get();
        if (!Paint) continue;
        if (Sign.Wrote < 0.f && (Show <= .3f || !Paint->GetVectorParameterValue(TintName, Sign.Own))) { Sign.From = Now + 10.; continue; }
        if (Sign.Wrote >= 0.f)
        {
            FLinearColor Is;
            // Somebody else wrote to it meanwhile, so what it had is no longer right.
            if (Paint->GetVectorParameterValue(TintName, Is) && FMath::Abs(Is.R - Sign.Wrote) > .01f) { Sign.Wrote = -1.f; Sign.From = Now + 20.; continue; }
        }
        const double Beat = Now - Sign.From;
        const bool bOver = Beat > .75;
        const float Part = bOver ? 1.f : FMath::Fmod(Beat * 7.3, 1.) < .45 ? .45f : 1.f;
        const FLinearColor Want(Sign.Own.R * Part, Sign.Own.G * Part, Sign.Own.B * Part, Sign.Own.A);
        if (Want.R != Sign.Wrote) Paint->SetVectorParameterValue(TintName, Want);
        Sign.Wrote = Want.R;
        if (bOver) { Sign.Wrote = -1.f; Sign.From = Now + 18. + (Sign.Seed * 13 % 31); }
    }
}

void UPalmNightWindows::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!bOn || !World) return;
    const bool bBlack = UPalmMapStage::Cover(World) > 0.f;
    if (const bool bWant = CVarWindows.GetValueOnGameThread() != 0; bWant != bWindows) { bWindows = bWant; Lay(false, bWant); }
    if (const bool bWant = CVarNeon.GetValueOnGameThread() != 0; bWant != bNeonOn)
    {
        bNeonOn = bWant;
        Lay(true, bWant);
        if (!bWant) Steady();
    }
    // Behind the black picture all of it at once, as the houses' paint is laid; afterwards a little a frame.
    if (Searches.Num() && (bWindows || bNeonOn)) Look(bBlack ? MAX_int32 : 300);
    if (Searches.Num() == 0 && Sources.Num() > 1) RoundRooms();
    if (bBlack || World->IsPaused()) return;
    if (bSay)
    {
        bSay = false;
        int32 Count[4] = {}, Coloured = 0;
        for (const FPlace& Place : Places)
        {
            Coloured += Curtains.Contains(Place.Now) ? 1 : 0;
            ++Count[Place.bNeon ? 1 : 0];
        }
        for (const FSource& From : Sources) Count[From.Kind == EKind::Neon ? 3 : 2] += From.Kind == EKind::None ? 0 : 1;
        UE_LOG(LogTemp, Display, TEXT("PALM_NIGHTWINDOWS windows=%d curtains=%d tubes=%d window_paints=%d neon_paints=%d made=%d actors=%d ms=%.1f"),
            Count[0], Coloured, Count[1], Count[2], Count[3], Made.Num(), Looked, Seconds * 1000.);
    }
    const double Now = World->GetTimeSeconds();
    if (SignsAt < 0.) SignsAt = Now + 4.;
    if (bNeonOn && Now >= SignsAt) FindSigns();
    // One shape a frame, and only once it gets dark.
    const float Dark = UPalmMapStage::DayRaised(World) ? 0.f : PalmCity::Dark(World);
    if (bNeonOn && Dark > .05f && Searches.Num() == 0 && CVarHalo.GetValueOnGameThread() > 0.f)
    {
        if (!bHalosPlanned) PlanHalos();
        else if (HaloNext < Halos.Num() && IsValid(HaloHolder))
        {
            ShapeHalo(HaloNext++);
            if (HaloNext == Halos.Num())
            {
                int32 Tubes = 0, Cards = 0;
                for (const FHalo& Each : Halos) { Tubes += Each.Tubes.Num(); Cards += Each.Card.IsValid() ? 1 : 0; }
                UE_LOG(LogTemp, Display, TEXT("PALM_NIGHTWINDOWS halos=%d tubes=%d"), Cards, Tubes);
            }
        }
    }
    if (Now < ThinkAt) return;
    ThinkAt = Now + 1. / 15.;
    // By full daylight everything is as the map has it, in the evening half of it, at night all.
    const float Show = UPalmMapStage::DayRaised(World) ? 0.f : FMath::Lerp(.45f, 1.f, PalmCity::Dark(World));
    Sun = !CVarSunny.GetValueOnGameThread() ? 0.f : UPalmMapStage::DayRaised(World) ? 1.f : FMath::RoundToFloat(50.f * FMath::GetMappedRangeValueClamped(FVector2f(.08f, .36f), FVector2f(1.f, 0.f), Dark)) / 50.f;       // in steps, or a hundred paints changed all evening
    if (bWindows) Homes(Now, Show);
    if (bNeonOn) { Tubes(Now, Show); Buzz(Now, Show); }
    else if (Now >= CheckAt) { CheckAt = Now + 2.; Rest(true); }
    if (IsValid(HaloHolder)) ShineHalos(Dark);
}
