#include "PalmCarCloseUp.h"
#include "PalmCarWreck.h"
#include "PalmDent.h"
#include "PalmCarGrenade.h"
#include "PalmCarSignals.h"
#include "PalmCityState.h"
#include "PalmDriverFit.h"
#include "PalmMap.h"
#include "PalmMapBeachWk.h"
#include "PalmRoster.h"
#include "PalmTiny.h"
#include "PalmVehicle.h"

#include "Algo/Find.h"
#include "Components/PointLightComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"

// Where things are in each body, in the space of the model: the middle of the steering wheel and its size, the middle of the speedometer and the size of the instruments, and for each wiper where
// its axle is across and up, how far it reaches and from how near on.
struct FPalmCarInside
{
    const TCHAR* Body;
    const TCHAR* Lamp;
    FLinearColor Wheel, Dials, Wipes[2];
};

namespace
{
TAutoConsoleVariable<int32> CVarCarLampBowl(TEXT("palm.CarLampBowl"), 1,
    TEXT("1: from close by the lamps of the cars have a bowl, a bulb and ribbed glass, and cells at the rear that shine from within. 0: a flat picture with a glow before it, as before."));
TAutoConsoleVariable<int32> CVarCarGlazing(TEXT("palm.CarGlazing"), 1,
    TEXT("1: from close by the glass of the cars shows who sits behind it and the sky at once, and has drops and wipers in the rain. 0: dark glass, as before."));
TAutoConsoleVariable<int32> CVarCarDash(TEXT("palm.CarDash"), 1,
    TEXT("1: from close by the steering wheel turns with the front wheels and with the hands on it, and the needles of the instruments move. 0: they stand still, as before."));
TAutoConsoleVariable<float> CVarCarCabin(TEXT("palm.CarCabinLight"), 1.f,
    TEXT("How strong the small lights without shadows are in the cabins of the three cars nearest to the camera: what the sky leaves there by day, and what the instruments throw on him at night. 0: none, as before."));
TAutoConsoleVariable<float> CVarCarDoorLight(TEXT("palm.CarDoorLight"), 1.f,
    TEXT("How strong the lamp in the roof of a car near the camera is, which burns after dark while one of its doors is open: on whoever gets in, on the seats, and out on the road. 0: none, as before."));
TAutoConsoleVariable<float> CVarCarLampShine(TEXT("palm.CarLampBowl.Shine"), 1.f, TEXT("How bright bulbs, bowls and cells are, against what is right for them."));
TAutoConsoleVariable<float> CVarCarLampDay(TEXT("palm.CarLampBowl.Day"), .2f, TEXT("How far on the head lamps of a car that is driven are under the sun, 0 to 1. 0: dark until the evening."));

constexpr uint8 IsLamp = 1, IsPane = 2, IsDash = 4, IsTrim = 8;
constexpr int32 Most = 6, MostLate = 3, MostKept = 24, MostLamps = 3, MostRoofs = 3, MostSpills = 4;
constexpr float Comes = 1500.f, Goes = 1900.f, WheelTurns = 1300.f;         // cm from the camera, through a lens of ninety degrees
constexpr float HeadDazzle[] = {45.f, 17.f, 21.f, 21.f, 15.f};            // how much brighter head lamps are where they are exchanged than from a step away, when their material cannot say itself how bright the ones before them were
constexpr float WheelRatio = 3.2f, WheelMost = 1.95f;       // radians of the steering wheel for one of the front wheels: a real one takes more, and hands that stay on it cannot follow that

const FPalmCarInside Insides[] = {
    {TEXT("pack:Sedan"), TEXT("Sedan"), {40.15f, -35.64f, 94.24f, 1.f}, {67.33f, -42.92f, 97.83f, 1.f}, {{-60.7f, 103.3f, 70.7f, 23.3f}, {-1.4f, 104.f, 68.6f, 21.8f}}},
    {TEXT("pack:Muscle"), TEXT("Muscle"), {21.29f, -34.6f, 83.4f, .9259f}, {47.79f, -41.67f, 86.86f, .9711f}, {{-56.2f, 88.4f, 65.5f, 21.6f}, {-1.3f, 89.2f, 63.5f, 20.2f}}},
    {TEXT("pack:Pickup"), TEXT("Pickup"), {56.59f, -40.33f, 127.08f, 1.0135f}, {87.1f, -48.49f, 132.44f, 1.1302f}, {{-70.7f, 138.5f, 74.3f, 23.8f}, {3.4f, 138.8f, 71.7f, 22.f}}},
    {TEXT("pack:SUV"), TEXT("SUV"), {34.79f, -40.33f, 127.08f, 1.0135f}, {65.3f, -48.49f, 132.44f, 1.1302f}, {{-70.7f, 138.5f, 74.3f, 23.8f}, {3.4f, 138.8f, 71.7f, 22.f}}},
    {TEXT("pack:Hatchback"), TEXT("Hatchback"), {29.58f, -35.64f, 90.2f, 1.f}, {56.75f, -42.92f, 93.78f, 1.f}, {{-58.1f, 94.f, 69.4f, 18.f}, {.2f, 94.2f, 67.1f, 16.4f}}},
};
constexpr int32 Coupe = 1;          // of those: beside its rear window its cabin is as white as paper, and any lamp of the street makes a white patch of that. A cabin of its own (M_PalmCabin) has it grey, like the lining above.
constexpr int32 SkinLamp = 0, SkinPane = 1, SkinDash = 2, SkinTrim = 3, Skins_Num = 4, Pics = 6;
const TCHAR* const SkinNames[Skins_Num] = {TEXT("M_PalmLamp"), TEXT("M_PalmGlazing"), TEXT("M_PalmDash"), TEXT("M_PalmCabin")};

// The pictures of the lamps, by how the names of those in the car's own material end, and what the new material calls them.
const TCHAR* const PicEnds[Pics] = {TEXT("_BaseColor"), TEXT("_OcclusionRoughnessMetallic"), TEXT("_Normal"), TEXT("_Emissive"), TEXT("_Emissive_Brake"), TEXT("_Emissive_Reverse")};
const FName PicNames[Pics] = {TEXT("Pic"), TEXT("Orm"), TEXT("Nm"), TEXT("Night"), TEXT("Stop"), TEXT("Back")};

const FName NameLights(TEXT("Lights")), NameStop(TEXT("Light_stop")), NameBack(TEXT("Light_reverse")), NameLeft(TEXT("Turn_left")), NameRight(TEXT("Turn_right")), NameShine(TEXT("Shine")),
    NameWet(TEXT("Wet")), NameDoor(TEXT("Door")), NameOwn(TEXT("Own")), NameWipe1(TEXT("Wipe1")), NameWipe2(TEXT("Wipe2")), NameWheel(TEXT("Wheel")), NameDials(TEXT("Dials")), NameSteer(TEXT("Steer")),
    NameSpeed(TEXT("Speed")), NameRevs(TEXT("Revs")), NameBody(TEXT("Body")), NameCover(TEXT("Cover")), NameNeon(TEXT("Neon")), NameClear(TEXT("Clear")), NameTail(TEXT("TailShare")), NameAfar(TEXT("Afar")), NameDay(TEXT("Day")), NameDark(TEXT("Transparency Lerp A"));
const FName NameDents[8] = {TEXT("CrashC0"), TEXT("CrashC1"), TEXT("CrashC2"), TEXT("CrashC3"), TEXT("CrashD0"), TEXT("CrashD1"), TEXT("CrashD2"), TEXT("CrashD3")};

bool Number(const UMaterialInterface& Of, FName Name, float& Out) { return Of.GetScalarParameterValue(FHashedMaterialParameterInfo(Name), Out); }
bool Colour(const UMaterialInterface& Of, FName Name, FLinearColor& Out) { return Of.GetVectorParameterValue(FHashedMaterialParameterInfo(Name), Out); }

// Which of the three it is, by what it can do and not by its name. The rear window of the low coupe is nearly black on purpose (.77), and the red one is a lamp: they stay. All the others have .66, and .2 to .27 on his own car.
// Cracked, that window wants the new glass as well: the rays of the old one are as broad as beams of light.
uint8 KindOf(const UMaterialInterface& Skin, bool bBody, bool bCracked)
{
    float Value = 0.f;
    FLinearColor Dent;
    if (!Colour(Skin, NameDents[0], Dent)) return 0;
    if (IsTranslucentBlendMode(Skin.GetBlendMode()))
    {
        if (Number(Skin, TEXT("Refr"), Value)) return bBody ? IsLamp : 0;       // the glass before a round head lamp
        FLinearColor Tint(.5f, .5f, .5f);           // its alpha is one, so GetMax would call no glass dark
        return Colour(Skin, TEXT("Color"), Tint) && FMath::Max3(Tint.R, Tint.G, Tint.B) < .06f && Number(Skin, NameDark, Value) && (bCracked || Value < .72f) ? IsPane : 0;
    }
    if (!bBody) return 0;
    if (Number(Skin, NameStop, Value)) return IsLamp;
    if (Number(Skin, NameLights, Value)) return IsDash;
    const UMaterial* const Base = Skin.GetMaterial();
    return Base && Base->GetName().EndsWith(TEXT("_Interior")) ? IsTrim : 0;
}

/** SetMaterial has the engine draw nothing at all until the pipelines of the new material are ready; this way the old one stays until then (PalmVehicleDamage.cpp). */
void Put(UStaticMeshComponent& Piece, int32 Slot, UMaterialInterface* Skin)
{
    if (Piece.OverrideMaterials.Num() <= Slot) Piece.OverrideMaterials.SetNumZeroed(Slot + 1);
    Piece.OverrideMaterials[Slot] = Skin;
}
void Draw(UStaticMeshComponent& Piece)
{
    Piece.PrecachePSOs();
    if (!Piece.IsPSOPrecaching()) Piece.MarkRenderStateDirty();
}

/** How far a door stands open, 0 to 1. */
float Ajar(const UStaticMeshComponent* Leaf) { return Leaf ? FMath::Min(1.f, float(FMath::Abs(FRotator::NormalizeAxis(Leaf->GetRelativeRotation().Yaw - 180.))) / 66.f) : 0.f; }
bool Stands(const FPalmCarLook& Look) { return Ajar(Look.Pieces[1]) > .05f || Ajar(Look.Pieces[2]) > .05f; }

/** Lamps for the picture alone: a light without shadows, as bright in the picture wherever he plays. */
void Plain(UPointLightComponent& Lamp, AActor& Holder, float Reach, const FLinearColor& Tint)
{
    Lamp.SetMobility(EComponentMobility::Movable);
    Lamp.bUseInverseSquaredFalloff = false;
    Lamp.AttenuationRadius = Reach;
    Lamp.InverseExposureBlend = 1.f;
    Lamp.Intensity = 0.f;
    Lamp.LightColor = Tint.ToFColor(true);
    Lamp.SourceRadius = 9.f;
    Lamp.IndirectLightingIntensity = 0.f;
    Lamp.VolumetricScatteringIntensity = 0.f;
    Lamp.CastShadows = false;
    Lamp.bAffectReflection = false;
    Lamp.bAffectTranslucentLighting = false;
    Lamp.SetVisibility(false);
    Lamp.SetupAttachment(Holder.GetRootComponent());
}

// By the marks on the dial: they stand a little closer together at its beginning.
float SpeedNeedle(float Kmh) { const float V = FMath::Clamp(Kmh, 0.f, 224.f); return FMath::DegreesToRadians(V * (.9f + .00105f * V)); }

// What an engine with five gears would do at this speed, in radians on its dial: three degrees for every hundred turns a minute.
float RevsNeedle(float Kmh, float Pedal)
{
    static const float Tops[] = {38.f, 68.f, 102.f, 142.f, 235.f};
    int32 Gear = 0;
    while (Gear < 4 && Kmh > Tops[Gear]) ++Gear;
    const float Turns = FMath::Max(8.5f + 6.f * Pedal * FMath::Clamp(1.f - Kmh / 12.f, 0.f, 1.f), 54.f * Kmh / Tops[Gear]);
    return FMath::DegreesToRadians(FMath::Min(Turns + 5.f * Pedal, 74.f) * 3.02f);
}

FAutoConsoleCommandWithWorldAndArgs CmdCarCloseUp(TEXT("palm.CarCloseUp.Status"), TEXT("One line in the log: which cars show their lamps, glass and instruments from close by now."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) { if (const UPalmCarCloseUp* S = World ? World->GetSubsystem<UPalmCarCloseUp>() : nullptr) S->Tell(); }));
}

void UPalmCarCloseUp::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    Skins.Reset();
    Pictures.Reset();
    Pictures.SetNum(UE_ARRAY_COUNT(Insides) * Pics);
    Learnt.Init(0, UE_ARRAY_COUNT(Insides));
    FString Missing;
    int32 Have = 0;
    for (const FString Name : SkinNames)
    {
        const FString Path = TEXT("/Game/PalmDetail/") + Name + TEXT(".") + Name;
        Skins.Add(LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
        if (Skins.Last()) ++Have; else Missing += TEXT(" ") + Name;
    }
    float Unused = 0.f;
    bAfar = Skins[SkinLamp] && Number(*Skins[SkinLamp], NameAfar, Unused);
    UE_LOG(LogTemp, Display, TEXT("PALM_CARINSIDE start skins=%d of %d afar=%d%s%s"), Have, Skins_Num, bAfar ? 1 : 0, Missing.IsEmpty() ? TEXT("") : TEXT(" no material"), *Missing);
}

void UPalmCarCloseUp::Deinitialize()
{
    Cars.Reset();
    Lamps.Reset();
    Domes.Reset();
    Spills.Reset();
    Skins.Reset();
    Pictures.Reset();
    Holder = Roofs = nullptr;
    Super::Deinitialize();
}

// One material serves the lamps of all bodies, with the pictures the car's own one has: several materials that differ in nothing but a few numbers become a single one when they are cooked,
// and four bodies had the lamps of the fifth.
bool UPalmCarCloseUp::Learn(int32 Row, const UStaticMeshComponent& Body)
{
    if (Learnt[Row]) return Learnt[Row] > 0;
    int32 Have = 0;
    for (int32 Slot = 0; Slot < Body.GetNumMaterials() && Have < Pics; ++Slot)
    {
        const UMaterialInterface* const Its = Body.GetMaterial(Slot);
        float Unused = 0.f;
        if (!Its || !Number(*Its, NameStop, Unused)) continue;
        TArray<UTexture*> Used;
        Its->GetUsedTextures(Used);
        Have = 0;
        for (int32 I = 0; I < Pics; ++I)
            if (UTexture* const* const Found = Used.FindByPredicate([I](const UTexture* T) { return T && T->GetName().EndsWith(PicEnds[I]); }))
            {
                Pictures[Row * Pics + I] = *Found;
                ++Have;
            }
    }
    Learnt[Row] = Have == Pics ? 1 : -1;
    if (Have != Pics) UE_LOG(LogTemp, Display, TEXT("PALM_CARINSIDE body=%s pictures=%d of %d: it keeps its old lamps"), Insides[Row].Body, Have, Pics);
    return Have == Pics;
}

namespace
{
/** A web of cracks (over 1) means nothing to the old glass: it has rays of its own, and falls out from .69 on. */
FLinearColor Told(const FLinearColor& Dent, int32 Which) { return FLinearColor(Dent.R, Dent.G, Dent.B, Which > 3 && Dent.A > 1.f ? FMath::Min(.66f, FMath::Frac(Dent.A)) : Dent.A); }
}

static bool Cracks(const APalmVehicle* Car)
{
    FPalmDish Webs[4];
    return Car && UPalmDents::Stars(*Car, 0, Webs) && Webs[0].Level > 0.f;
}

UMaterialInterface* UPalmCarCloseUp::Under(const UStaticMeshComponent* Piece, int32 Slot, UMaterialInterface* Seen) const
{
    for (const FPalmCloseCar& Each : Cars)
        for (const FPalmWornSlot& Worn : Each.Worn)
            if (Worn.Now == Seen && Worn.Slot == Slot && Worn.Piece.Get() == Piece) return Worn.Was;
    return Seen;
}

void UPalmCarCloseUp::PutOn(FPalmCloseCar& Each, const FPalmCarLook& Look, uint8 What)
{
    const double From = FPlatformTime::Seconds();
    const int32 Row = int32(Each.Inside - Insides);
    if ((What & IsLamp) && !Learn(Row, *Look.Pieces[0])) What &= ~IsLamp;
    if (!What) return;
    Each.Wears |= What;
    if (What & IsPane) Each.bCracked = Cracks(Each.Car.Get());
    int32 Counts[3] = {}, Waiting = 0;
    for (int32 Side = 0; Side < 3; ++Side)
    {
        UStaticMeshComponent* const Piece = Look.Pieces[Side];
        if (!Piece || !Piece->GetStaticMesh()) continue;
        bool bNew = false;
        for (int32 Slot = 0; Slot < Piece->GetNumMaterials(); ++Slot)
        {
            UMaterialInterface* const Seen = Piece->GetMaterial(Slot);
            if (!Seen) continue;
            FPalmWornSlot* Worn = Each.Worn.FindByPredicate([Piece, Slot](const FPalmWornSlot& W) { return W.Piece.Get() == Piece && W.Slot == Slot; });
            if (Worn && (!(Worn->What & What) || Worn->Now == Seen)) continue;
            const uint8 Kind = Worn && Worn->Was == Seen ? Worn->What : KindOf(*Seen, Side == 0, Each.bCracked) & What;
            UMaterialInterface* const Skin = !Kind ? nullptr : Skins[Kind == IsLamp ? SkinLamp : Kind == IsPane ? SkinPane : Kind == IsDash ? SkinDash : SkinTrim].Get();
            if (!Skin) continue;
            if (!Worn || Worn->Was != Seen)
            {
                if (!Worn) Worn = &Each.Worn.AddDefaulted_GetRef();
                Worn->Piece = Piece;
                Worn->Slot = Slot;
                Worn->What = Kind;
                float Has = 0.f;
                Worn->bCover = Kind == IsLamp && !Number(*Seen, NameLights, Has);
                Worn->Now = UMaterialInstanceDynamic::Create(Skin, Piece);
                Worn->Was = Seen;
                // Others look for a copy of their own to write into, and have to find the same one before and after: it is made now.
                if (Kind != IsPane && !Seen->IsA<UMaterialInstanceDynamic>()) Worn->Was = UMaterialInstanceDynamic::Create(Seen, Piece);
                Worn->Lights = 0.f;
                for (int32 I = 0; I < 8; ++I) Worn->Dents[I] = FLinearColor(0.f, 0.f, 0.f, I < 4 ? 1.f : 0.f);
                if (Kind == IsLamp)
                {
                    for (int32 I = 0; I < Pics; ++I) Worn->Now->SetTextureParameterValue(PicNames[I], Pictures[Row * Pics + I]);
                    Worn->Now->SetScalarParameterValue(NameBody, float(Row));
                    Worn->Now->SetScalarParameterValue(NameCover, Worn->bCover ? 1.f : 0.f);
                    Worn->Now->SetScalarParameterValue(NameTail, .27f);
                }
                if (Kind == IsPane)
                {
                    Worn->Now->SetScalarParameterValue(NameDoor, float(Side == 0 ? 0 : Side == 1 ? -1 : 1));
                    Worn->Now->SetScalarParameterValue(NameOwn, FMath::Frac(float(Piece->GetUniqueID()) * .137f));
                    float Dark = Each.Dark;
                    Number(*Seen, NameDark, Dark);
                    if (Dark < .72f) Each.Dark = Dark;
                    else Worn->Stays = Dark;
                }
                if (Kind == IsDash)
                {
                    Worn->Now->SetVectorParameterValue(NameWheel, Each.Inside->Wheel);
                    Worn->Now->SetVectorParameterValue(NameDials, Each.Inside->Dials);
                }
            }
            if (Kind == IsPane)
            {
                if (Worn->Stays <= 0.f) Each.Smoke = Each.Dark;
                Worn->Now->SetScalarParameterValue(NameClear, Worn->Stays > 0.f ? Worn->Stays : Each.Smoke);
            }
            Put(*Piece, Slot, Worn->Now);
            // The shadow of a wheel that turns is seen by nobody: that of a car that waits at a light stays as it is, and is not drawn again in every frame. The engine reads this together with the new skin.
            if (Kind == IsDash) Piece->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Rigid;
            if (Kind != IsTrim) ++Counts[Kind == IsLamp ? 0 : Kind == IsPane ? 1 : 2];
            bNew = true;
        }
        if (!bNew) continue;
        Draw(*Piece);
        Waiting += Piece->IsPSOPrecaching() ? 1 : 0;
    }
    Follow(Each, true);
    if (APalmVehicle* const Hit = Each.Car.Get(); Hit && UPalmDents::Panes(*Hit)) UPalmCarWreck::Redraw(*Hit);         // the new glass can draw cracks that the old one cannot
    Each.Wet = -1.f;
    Each.Wipes = -1;
    Each.Shine = -1.f;
    if (What & IsLamp) Each.Day = 0.f;
    if (const APalmVehicle* const V = Each.Car.Get(); V && !Said.Contains(V->GetBodyKey()))
    {
        Said.Add(V->GetBodyKey());
        UE_LOG(LogTemp, Display, TEXT("PALM_CARINSIDE body=%s lamps=%d panes=%d dash=%d waiting=%d far=%.0f ms=%.2f"), *V->GetBodyKey(), Counts[0], Counts[1], Counts[2], Waiting, Each.Far,
            (FPlatformTime::Seconds() - From) * 1000.);
    }
}

void UPalmCarCloseUp::TakeOff(FPalmCloseCar& Each, uint8 What)
{
    if (!(Each.Wears & What)) return;
    const APalmVehicle* const V = Each.Car.Get();
    const FPalmCarLook Look = V ? UPalmCarSignals::LookOf(*V) : FPalmCarLook();
    if ((What & IsDash) && Each.bTurns)
    {
        FPalmCarLook Still = Look;
        Still.bDriven = false;
        Drive(Each, Still, 0.f);
    }
    if (V) Follow(Each, true);
    Each.Wears &= ~What;
    TArray<UStaticMeshComponent*, TInlineAllocator<3>> Changed;
    for (int32 I = Each.Worn.Num() - 1; I >= 0; --I)
    {
        FPalmWornSlot& Worn = Each.Worn[I];
        UStaticMeshComponent* const Piece = Worn.Piece.Get();
        if (Piece && !(Worn.What & What)) continue;
        if (!Piece || Piece->GetMaterial(Worn.Slot) != Worn.Now)            // somebody has put something else there: a window that is down, a burnt body
        {
            Each.Worn.RemoveAt(I);
            continue;
        }
        // Dents that came meanwhile belong to the old skin as well, which may have been one that all cars share.
        if (!Worn.Was->IsA<UMaterialInstanceDynamic>() && Look.bDented)
        {
            UMaterialInstanceDynamic* const Own = UMaterialInstanceDynamic::Create(Worn.Was, Piece);
            for (int32 D = 0; D < 8; ++D) Own->SetVectorParameterValue(NameDents[D], Told(Worn.Dents[D], D));
            Worn.Was = Own;
        }
        Put(*Piece, Worn.Slot, Worn.Was);
        if (Worn.What == IsDash) Piece->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Auto;
        Changed.AddUnique(Piece);
    }
    for (UStaticMeshComponent* const Piece : Changed) Draw(*Piece);
}

// What others have written since into the one of the two materials they know goes into the other one.
void UPalmCarCloseUp::Follow(FPalmCloseCar& Each, bool bAll)
{
    const FPalmWornSlot* const Bulbs = Each.Worn.FindByPredicate([](const FPalmWornSlot& W) { return W.What == IsLamp && !W.bCover; });
    for (FPalmWornSlot& Worn : Each.Worn)
    {
        UMaterialInstanceDynamic* const Was = Cast<UMaterialInstanceDynamic>(Worn.Was);
        if (!Worn.Now) continue;
        if (Worn.bCover)            // of its own it knows nothing of the evening
        {
            if (Bulbs && Bulbs->Lights != Worn.Lights) { Worn.Lights = Bulbs->Lights; Worn.Now->SetScalarParameterValue(NameLights, Worn.Lights); }
        }
        else if (Was && Worn.What != IsPane)
        {
            float Old = Worn.Lights, New = Worn.Lights;
            Number(*Was, NameLights, Old);
            Number(*Worn.Now, NameLights, New);
            if (Old != Worn.Lights) { Worn.Now->SetScalarParameterValue(NameLights, Old); Worn.Lights = Old; }
            else if (New != Worn.Lights) { Was->SetScalarParameterValue(NameLights, New); Worn.Lights = New; }
        }
        if (!bAll) continue;
        for (int32 D = 0; D < 8; ++D)
        {
            FLinearColor Old = Worn.Dents[D], New = Worn.Dents[D];
            if (Was) Colour(*Was, NameDents[D], Old);
            Colour(*Worn.Now, NameDents[D], New);
            if (Old != Worn.Dents[D] && Old != Told(Worn.Dents[D], D)) { Worn.Now->SetVectorParameterValue(NameDents[D], Old); Worn.Dents[D] = Old; }
            else if (New != Worn.Dents[D]) { if (Was) Was->SetVectorParameterValue(NameDents[D], Told(New, D)); Worn.Dents[D] = New; }
        }
    }
}

// Five times a second: who is near enough.
void UPalmCarCloseUp::Choose(const FVector& Eye, float Zoom, const APalmVehicle* His, bool bSpare)
{
    for (int32 I = Cars.Num() - 1; I >= 0; --I)
        if (!Cars[I].Car.IsValid()) Cars.RemoveAt(I);
        else Cars[I].Far = 1.e9f;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        APalmVehicle* const V = Each.Get();
        if (!V || V->IsHidden()) continue;
        const float Far = float(FVector::Dist(V->GetActorLocation(), Eye)) / Zoom;
        if (Far > Goes && V != His) continue;
        FPalmCloseCar* Entry = Cars.FindByPredicate([V](const FPalmCloseCar& C) { return C.Car.Get() == V; });
        if (!Entry)
        {
            if (Far > Comes && V != His) continue;
            const FString Key = V->GetBodyKey();
            const FPalmCarInside* const Inside = Algo::FindByPredicate(Insides, [&Key](const FPalmCarInside& Row) { return Key == Row.Body; });
            if (!Inside) continue;
            Entry = &Cars.AddDefaulted_GetRef();
            Entry->Car = V;
            Entry->Inside = Inside;
        }
        Entry->Far = V == His ? FMath::Min(Far, 1.f) : Stands(UPalmCarSignals::LookOf(*V)) ? .6f * Far : Far;       // one with an open door, which somebody gets into or out of, comes before the others
    }
    Cars.StableSort([](const FPalmCloseCar& A, const FPalmCloseCar& B) { return A.Far < B.Far; });
    for (int32 I = 0; I < Cars.Num(); ++I)
    {
        FPalmCloseCar& Each = Cars[I];
        // What a car has on it keeps while the frames come late: to change it back and forth would be seen, and would cost more than it spares. It is only that no more than the nearest get anything new.
        if (Each.Wears && (I >= Most || Each.Far > Goes)) TakeOff(Each, Each.Wears);
        // Who has the wheel in his hands: he, or whoever sits there for the traffic.
        const APalmVehicle* const V = Each.Car.Get();
        if (I >= Most || (bSpare && I >= MostLate && !Each.Wears) || Each.Far > Goes || !V) continue;
        const FPalmCarLook Look = UPalmCarSignals::LookOf(*V);
        UPoseableMeshComponent* Sits = Look.Rider;
        if (!Sits && Look.Root)
            for (USceneComponent* const Part : Look.Root->GetAttachChildren())
                if (UPoseableMeshComponent* const Body = Cast<UPoseableMeshComponent>(Part); Body && !Body->CastShadow && Body->GetName().StartsWith(TEXT("SeatedStranger"))) Sits = Body;       // with a shadow he is getting out
        if (Each.Rider.Get() != Sits) { Each.Rider = Sits; Each.Hands = 0.f; }
    }
    if (Cars.Num() > MostKept) Cars.SetNum(MostKept);
}

bool UPalmCarCloseUp::Signal(const APalmVehicle& Car, float Stop, float Back, float Left, float Right)
{
    FPalmCloseCar* const Each = Cars.FindByPredicate([&Car](const FPalmCloseCar& C) { return C.Car.Get() == &Car; });
    if (!Each || !(Each->Wears & IsLamp)) return false;
    Each->Aims[0] = Stop;
    Each->Aims[1] = Back;
    Each->Aims[2] = Left;
    Each->Aims[3] = Right;
    Each->HeardAt = GetWorld()->GetTimeSeconds();
    return true;
}

float UPalmCarCloseUp::Outside(const APalmVehicle& Car, const FVector& Eye) const
{
    const FPalmCloseCar* const Each = Cars.FindByPredicate([&Car](const FPalmCloseCar& C) { return C.Car.Get() == &Car; });
    return Each && (Each->Wears & IsLamp) ? FMath::SmoothStep(900.f, Comes, float(FVector::Dist(Car.GetActorLocation(), Eye)) / Lens) : 1.f;
}

// The wheel, the hands on it and the needles.
void UPalmCarCloseUp::Drive(FPalmCloseCar& Each, const FPalmCarLook& Look, float Dt)
{
    UStaticMeshComponent* const Body = Look.Pieces[0];
    const FPalmWornSlot* const Dash = Each.Worn.FindByPredicate([](const FPalmWornSlot& W) { return W.What == IsDash; });
    if (!Body || !Dash || !Dash->Now) return;
    const bool bTurns = (Each.Wears & IsDash) && Look.bDriven && Each.Far < (Each.bTurns ? WheelTurns + 200.f : WheelTurns);
    if (bTurns != Each.bTurns)
    {
        Each.bTurns = bTurns;
        if (!Look.bDented) Body->SetEvaluateWorldPositionOffset(bTurns);        // a car with dents has it on for good
    }
    const auto Write = [Dash](FName Name, float& Shown, float Value, float Step)
    {
        if (FMath::Abs(Shown - Value) < Step && (Value != 0.f || Shown == 0.f)) return false;
        Shown = Value;
        Dash->Now->SetScalarParameterValue(Name, Value);
        return true;
    };
    const float Kmh = bTurns ? FMath::Abs(Look.Speed) * .036f : 0.f;
    Each.Turning = bTurns ? FMath::FInterpTo(Each.Turning, FMath::Clamp(Look.Steer * WheelRatio, -WheelMost, WheelMost), Dt, 14.f) : 0.f;
    Write(NameSteer, Each.Steer, Each.Turning, .006f);
    Write(NameSpeed, Each.Speed, bTurns ? FMath::FInterpTo(Each.Speed, SpeedNeedle(Kmh), Dt, 6.f) : 0.f, .008f);
    Write(NameRevs, Each.Revs, bTurns ? FMath::FInterpTo(Each.Revs, RevsNeedle(Kmh, FMath::Max(0.f, Look.Throttle)), Dt, 5.f) : 0.f, .012f);
    UPoseableMeshComponent* const Sits = Each.Rider.Get();
    if (!Sits || !bTurns || Look.bBoards || !FPalmDriverFit::On() || FMath::Abs(Each.Hands - Each.Turning) < .012f) return;
    if (const APalmVehicle* const V = Each.Car.Get())
    {
        FVector Head;
        if (V->GetDriverCharacter() && UPalmCarGrenade::SeatedHead(*V, Head)) return;       // his hands are at something else
        Each.Hands = Each.Turning;
        FPalmDriverFit::Steer(*Sits, V->GetBodyKey(), Each.Turning);
    }
}

// Three small lights without shadows. They hang on no car, for what does counts as a part of it elsewhere.
void UPalmCarCloseUp::Light(const FVector& Eye, float Dt)
{
    const float Want = FMath::Clamp(CVarCarCabin.GetValueOnGameThread(), 0.f, 4.f);
    if (Want <= 0.f && !Holder) return;
    if (Want <= 0.f)
    {
        Holder->Destroy();
        Holder = nullptr;
        Lamps.Reset();
        return;
    }
    if (!IsValid(Holder))
    {
        Lamps.Reset();
        Shines.Init(0.f, MostLamps);
        Holder = PalmTinyHolder(*GetWorld());
        if (!Holder) return;
        for (int32 I = 0; I < MostLamps; ++I)
        {
            UPointLightComponent* const Lamp = NewObject<UPointLightComponent>(Holder, NAME_None, RF_Transient);
            Lamp->SetMobility(EComponentMobility::Movable);
            Lamp->bUseInverseSquaredFalloff = false;
            Lamp->LightFalloffExponent = 2.f;
            Lamp->AttenuationRadius = 150.f;
            Lamp->InverseExposureBlend = 1.f;           // measured in the picture, not in the world
            Lamp->Intensity = 0.f;
            Lamp->SpecularScale = 0.f;                  // it has no shadow, so it goes through the scuttle: with any shine it lies as a white block in the clear coat under the windscreen
            Lamp->SourceRadius = 12.f;
            Lamp->IndirectLightingIntensity = 0.f;
            Lamp->VolumetricScatteringIntensity = 0.f;
            Lamp->CastShadows = false;
            Lamp->bAffectReflection = false;
            Lamp->bAffectTranslucentLighting = false;
            Lamp->SetVisibility(false);
            Lamp->SetupAttachment(Holder->GetRootComponent());
            Lamp->RegisterComponent();
            Lamps.Add(Lamp);
        }
    }
    const float Dark = FMath::SmoothStep(.2f, .75f, PalmCity::Dark(GetWorld()));
    for (int32 I = 0; I < Lamps.Num(); ++I)
    {
        UPointLightComponent* const Lamp = Lamps[I];
        const APalmVehicle* const V = Cars.IsValidIndex(I) && Cars[I].Far < 1200.f ? Cars[I].Car.Get() : nullptr;
        const FPalmCarLook Look = V ? UPalmCarSignals::LookOf(*V) : FPalmCarLook();
        // At night the instruments of a parked car are dark, and so is its cabin.
        const bool bLit = V && Look.Root && !V->IsHidden() && (Dark < .9f || Look.bDriven);
        const float Aim = bLit ? Want * FMath::Lerp(1.5f, Look.bDriven ? .32f : 0.f, Dark) * (1.f - FMath::SmoothStep(700.f, 1200.f, Cars[I].Far)) : 0.f;
        Shines[I] = bLit ? FMath::FInterpTo(Shines[I], Aim, Dt, 5.f) : 0.f;
        const bool bOn = Shines[I] > .01f;
        if (Lamp->GetVisibleFlag() != bOn) Lamp->SetVisibility(bOn);
        if (!bOn) continue;
        const FLinearColor& Wheel = Cars[I].Inside->Wheel;
        const FVector Place = FMath::Lerp(FVector(Wheel.R - 14.f, 0., Wheel.B + 27.f), FVector(Wheel.R + 14.f, Wheel.G, Wheel.B + 7.f), Dark);
        Lamp->SetWorldLocation(Look.Root->GetComponentTransform().TransformPosition(Place));
        if (!FMath::IsNearlyEqual(Lamp->Intensity, Shines[I], .01f))
        {
            Lamp->SetIntensity(Shines[I]);
            Lamp->SetLightColor(FMath::Lerp(FLinearColor(.93f, .97f, 1.f), FLinearColor(1.f, .74f, .46f), Dark));
        }
    }
}

bool UPalmCarCloseUp::HangRoofs()
{
    if (IsValid(Roofs)) return true;
    Domes.Reset();
    Spills.Reset();
    Roofs = PalmTinyHolder(*GetWorld());
    if (!Roofs) return false;
    for (int32 I = 0; I < MostRoofs; ++I)
    {
        UPointLightComponent* const Dome = NewObject<UPointLightComponent>(Roofs, NAME_None, RF_Transient);
        Plain(*Dome, *Roofs, 118.f, FLinearColor(1.f, .82f, .6f));
        Dome->LightFalloffExponent = .6f;
        Dome->SpecularScale = 0.f;                      // the same, and five times as strong; and the wheel and the mirror, at arm's length, would turn white
        Dome->SourceRadius = 4.f;
        Dome->RegisterComponent();
        Domes.Add(Dome);
    }
    for (int32 I = 0; I < MostSpills; ++I)
    {
        USpotLightComponent* const Spill = NewObject<USpotLightComponent>(Roofs, NAME_None, RF_Transient);
        Plain(*Spill, *Roofs, 360.f, FLinearColor(1.f, .79f, .54f));
        Spill->LightFalloffExponent = 1.f;
        Spill->SpecularScale = .25f;
        Spill->InnerConeAngle = 10.f;
        Spill->OuterConeAngle = 42.f;
        Spill->RegisterComponent();
        Spills.Add(Spill);
    }
    return true;
}

// The lamp in the roof is there with the door, and dies away when that is shut. It shines on whoever gets in and on the seats, and out over the sill on the road.
void UPalmCarCloseUp::Doors(float Dt)
{
    const float Asked = FMath::Clamp(CVarCarDoorLight.GetValueOnGameThread(), 0.f, 4.f), Want = Asked * FMath::SmoothStep(.2f, .75f, PalmCity::Dark(GetWorld()));
    if (Asked <= 0.f && Roofs)
    {
        Roofs->Destroy();
        Roofs = nullptr;
        Domes.Reset();
        Spills.Reset();
    }
    int32 Lit = 0, Fallen = 0;
    for (int32 I = 0; I < Cars.Num(); ++I)
    {
        FPalmCloseCar& Each = Cars[I];
        const APalmVehicle* const V = I < MostRoofs && Want > 0.f && Each.Far < 1400.f ? Each.Car.Get() : nullptr;
        const FPalmCarLook Look = V ? UPalmCarSignals::LookOf(*V) : FPalmCarLook();
        if (!Look.Root || V->IsHidden() || V->GetPowerFactor() < .02f) { Each.Roof = 0.f; continue; }
        const bool bOpen = Stands(Look);
        Each.Roof = FMath::FInterpTo(Each.Roof, bOpen ? 1.f : 0.f, Dt, bOpen ? 14.f : 2.4f);
        const float Shine = Want * (1.f - FMath::SmoothStep(900.f, 1400.f, Each.Far));
        if (Shine * Each.Roof < .004f || !HangRoofs()) continue;
        const FTransform& Model = Look.Root->GetComponentTransform();
        const FVector Top = Model.TransformPosition(FVector(Each.Inside->Wheel.R - 20.f, 0., Each.Inside->Wheel.B + 27.f));
        UPointLightComponent* const Dome = Domes[Lit++];
        const float Reach = Each.Inside->Wheel.B + 25.f;            // down to the floor, and not through it to the road
        if (!FMath::IsNearlyEqual(Dome->AttenuationRadius, Reach, .5f)) Dome->SetAttenuationRadius(Reach);
        Dome->SetWorldLocation(Top);
        Dome->SetIntensity(6.f * Shine * Each.Roof);
        if (!Dome->GetVisibleFlag()) Dome->SetVisibility(true);
        for (int32 Side = 1; Side < 3 && bOpen && Fallen < Spills.Num(); ++Side)
        {
            const float Open = Ajar(Look.Pieces[Side]);
            if (Open <= .05f) continue;
            USpotLightComponent* const Spill = Spills[Fallen++];
            Spill->SetWorldLocationAndRotation(Top, Model.TransformVectorNoScale(FVector(-.25, Side == 1 ? -1. : 1., -.5)).Rotation());
            Spill->SetIntensity(6.f * Shine * FMath::SmoothStep(.05f, .8f, Open));
            if (!Spill->GetVisibleFlag()) Spill->SetVisibility(true);
        }
        if (Said.Contains(TEXT("Roof"))) continue;
        Said.Add(TEXT("Roof"));
        UE_LOG(LogTemp, Display, TEXT("PALM_CARINSIDE roof lamp body=%s left=%.2f right=%.2f dark=%.2f far=%.0f"), *V->GetBodyKey(), Ajar(Look.Pieces[1]), Ajar(Look.Pieces[2]), Want, Each.Far);
    }
    for (; Lit < Domes.Num(); ++Lit) if (Domes[Lit]->GetVisibleFlag()) Domes[Lit]->SetVisibility(false);
    for (; Fallen < Spills.Num(); ++Fallen) if (Spills[Fallen]->GetVisibleFlag()) Spills[Fallen]->SetVisibility(false);
}

void UPalmCarCloseUp::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    const APlayerController* const PC = World->GetFirstPlayerController();
    FVector Eye;
    FRotator Looking;
    float Fov = 80.f;
    if (Skins.Num() != Skins_Num || !PC || !PalmBeachWalk::View(*PC, Eye, Looking, Fov)) return;
    const uint8 Want = uint8((CVarCarLampBowl.GetValueOnGameThread() ? IsLamp : 0) | (CVarCarGlazing.GetValueOnGameThread() && Skins[SkinPane] ? IsPane : 0) | (CVarCarDash.GetValueOnGameThread() && Skins[SkinDash] ? IsDash : 0) |
        (CVarCarGlazing.GetValueOnGameThread() && Skins[SkinTrim] ? IsTrim : 0));
    if (!Want && !Wants && CVarCarCabin.GetValueOnGameThread() <= 0.f && CVarCarDoorLight.GetValueOnGameThread() <= 0.f && !Holder && !Roofs) return;
    const FPalmCityState& City = PalmCity::Now(World);
    const double Now = World->GetTimeSeconds();
    Lens = FMath::Clamp(1.f / FMath::Max(.1f, FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Fov, 10.f, 160.f) * .5f))), .8f, 2.6f);
    if (Want != Wants)
    {
        for (FPalmCloseCar& Each : Cars) TakeOff(Each, Each.Wears & ~Want);
        UE_LOG(LogTemp, Display, TEXT("PALM_CARINSIDE switch lamps=%d panes=%d dash=%d was=%d%d%d"), Want & IsLamp ? 1 : 0, Want & IsPane ? 1 : 0, Want & IsDash ? 1 : 0, Wants & IsLamp ? 1 : 0, Wants & IsPane ? 1 : 0, Wants & IsDash ? 1 : 0);
        Wants = Want;
        LookAt = 0.;
    }
    const bool bCut = FVector::DistSquared(Eye, EyeWas) > FMath::Square(1200.);
    EyeWas = Eye;
    if (bCut) CutAt = Now;
    const bool bFresh = Now - CutAt < .6;           // a new picture. The drivers of its cars come a moment later than the picture: until then what has to change is changed at once, or one would watch it change
    if (Now >= LookAt || bCut)
    {
        LookAt = Now + (bFresh ? .05 : .2);
        Choose(Eye, Lens, Cast<APalmVehicle>(PC->GetPawn()), City.Late > .2f);
    }

    const int32 Close = FMath::Min(Cars.Num(), Most);
    const float Shine = FMath::Clamp(CVarCarLampShine.GetValueOnGameThread(), 0.f, 20.f);
    const bool bBurns = UPalmMapStage::NightShown(World);
    const float Wet = FMath::Max(City.Rain, City.Wet > .3f ? .25f * City.Wet : 0.f);
    const float Dark = PalmCity::Dark(World), Night = Wet > 0.f ? FMath::SmoothStep(.2f, .75f, Dark) : 0.f;          // after dark the drops gather the lights of the street
    for (int32 I = 0; I < Close; ++I)
    {
        FPalmCloseCar& Each = Cars[I];
        const APalmVehicle* const V = Each.Car.Get();
        if (!V || Each.Far > Goes) continue;
        const FPalmCarLook Look = UPalmCarSignals::LookOf(*V);
        if (!Look.Pieces[0]) continue;
        // One car at a time, and the two nearest at once where the picture is a new one anyway.
        uint8 Mine = Skins[SkinLamp] && Learnt[int32(Each.Inside - Insides)] >= 0 ? Wants : Wants & ~IsLamp;
        if (Each.Inside != &Insides[Coupe]) Mine &= ~IsTrim;
        // Only a few cars have a driver (PalmDrivers.cpp). Clear glass on one of the others would show an empty seat that drives: it stays dark until somebody sits there.
        if (Look.bDriven && !Look.Rider && !Each.Rider.IsValid())
        {
            Mine &= ~IsPane;
            if (FMath::Abs(Look.Speed) > 150.f) TakeOff(Each, IsPane);          // not while it stands: he may have got out before the camera
        }
        if ((Each.Wears & Mine) != Mine && (Each.Wears || I < MostLate || City.Late < .2f) && (Now >= WearAt || (bFresh && I < 2)))
        {
            WearAt = Now + .08;
            PutOn(Each, Look, Mine & ~Each.Wears);
        }
        Each.bDriven = Look.bDriven;
        if (Each.Wears & IsLamp)
        {
            // Filaments: they are there at once, and take a moment to go out.
            static const FName Names[4] = {NameStop, NameBack, NameLeft, NameRight};
            float Next[4];
            bool bChange = false;
            if (Now > Each.HeardAt + .3) for (float& Aim : Each.Aims) Aim = 0.f;
            for (int32 K = 0; K < 4; ++K)
            {
                Next[K] = FMath::FInterpConstantTo(Each.Shows[K], Each.Aims[K], DeltaSeconds, Each.Aims[K] > Each.Shows[K] ? 18.f : 9.f);
                bChange |= Next[K] != Each.Shows[K];
            }
            // The material measures its light in the picture, by day and by night alike. From a step away one sees the bulb in its bowl, from ten metres off a lamp is a light and nothing else.
            // Where the lamps are exchanged the head lamps dazzle by night as much as the ones before them, or their glow would go out at a stroke while the car drives up; the tail lamps and the indicators never do.
            const FVector To = Eye - V->GetActorLocation();
            const float Off = FMath::SmoothStep(400.f, Comes, float(To.Size()) / Lens), Ahead = FMath::SmoothStep(50.f, 350.f, float(FVector::DotProduct(To, V->GetActorForwardVector())));
            const float Afar = Off * Ahead, Dazzle = bAfar ? 1.f : FMath::Pow(HeadDazzle[int32(Each.Inside - Insides)] / 1.6f, Afar * FMath::SmoothStep(.55f, .95f, Dark)), Bright = Shine * FMath::Lerp(1.f, 1.6f, Off) * Dazzle;
            // By day, too, whoever drives has them on: the glows outside (PalmMapBeachCarLamps.cpp) show it from afar, the bulbs from here on.
            const float Noon = Look.bDriven && bBurns ? FMath::Clamp(CVarCarLampDay.GetValueOnGameThread(), 0.f, 1.f) * (1.f - Off) : 0.f;
            const float Day = FMath::Abs(Noon - Each.Day) > .012f || Noon == 0.f ? FMath::FInterpConstantTo(Each.Day, Noon, DeltaSeconds, bFresh ? 14.f : .5f) : Each.Day;
            // Brake lamps change three times as much with the distance as the others, and coming up behind one that brakes they would be seen to go down in steps.
            const bool bShine = FMath::Abs(Each.Shine - Bright) > (Next[0] > 0.f ? .012f : .06f) * Bright || Day != Each.Day || (bAfar && FMath::Abs(Each.Afar - Afar) > .01f);
            if (bChange || bShine)
                for (const FPalmWornSlot& Worn : Each.Worn)
                {
                    if (Worn.What != IsLamp || !Worn.Now) continue;
                    // Brake lamps at their full strength are one flat red plate from behind the car. From near by they have a part of it, less after dark, when the tail lamps burn beside them: so their two bulbs still stand out.
                    for (int32 K = 0; K < 4; ++K)
                        if (Next[K] != Each.Shows[K] || (bShine && (K == 0 || Next[K] > 0.f)))
                            Worn.Now->SetScalarParameterValue(Names[K], Next[K] / Dazzle * (K ? 1.f : FMath::Lerp(FMath::Lerp(.5f, .32f, FMath::SmoothStep(.25f, .55f, Dark)), 1.f, Off)));
                    if (bShine) Worn.Now->SetScalarParameterValue(NameShine, Bright);
                    if (bShine && bAfar)
                    {
                        Worn.Now->SetScalarParameterValue(NameAfar, Afar);
                        Worn.Now->SetScalarParameterValue(NameDay, Day);
                    }
                }
            for (int32 K = 0; K < 4; ++K) Each.Shows[K] = Next[K];
            if (bShine) { Each.Shine = Bright; Each.Afar = Afar; Each.Day = Day; }
        }
        if ((Each.Wears & IsPane) && Cracks(V) != Each.bCracked)
        {
            Each.bCracked = !Each.bCracked;
            if (Each.bCracked) PutOn(Each, Look, IsPane);
            int32 Deep = 0;
            for (int32 K = Each.Worn.Num() - 1; K >= 0; --K)
            {
                const FPalmWornSlot& Worn = Each.Worn[K];
                if (Worn.Stays <= 0.f) continue;
                ++Deep;
                if (Each.bCracked) continue;
                // Repaired, or fallen out: only this one goes back, the others are clear already and would be seen to darken.
                if (UStaticMeshComponent* const Piece = Worn.Piece.Get(); Piece && Piece->GetMaterial(Worn.Slot) == Worn.Now) { Put(*Piece, Worn.Slot, Worn.Was); Draw(*Piece); }
                Each.Worn.RemoveAt(K);
            }
            UE_LOG(LogTemp, Display, TEXT("PALM_CARINSIDE body=%s cracked=%d dark_windows=%d"), *V->GetBodyKey(), Each.bCracked ? 1 : 0, Deep);
        }
        if (Each.Wears & IsPane)
        {
            // Where a pane is exchanged it is as dark as the one before it, so that nobody sees it happen, and it clears as the car draws near.
            const float Aim = FMath::Lerp(.08f, FMath::Max(.08f, Each.Dark), FMath::SmoothStep(1050.f, Comes, Each.Far)), Smoke = bCut ? Aim : FMath::FInterpConstantTo(Each.Smoke, Aim, DeltaSeconds, bFresh ? 14.f : 1.6f);
            if (Smoke != Each.Smoke)
            {
                Each.Smoke = Smoke;
                for (const FPalmWornSlot& Worn : Each.Worn) if (Worn.What == IsPane && Worn.Now && Worn.Stays <= 0.f) Worn.Now->SetScalarParameterValue(NameClear, Smoke);
            }
            const int8 Wipes = Look.bDriven && City.Rain > .05f ? 1 : 0;
            if (FMath::Abs(Each.Wet - Wet) > .03f || (Wet == 0.f && Each.Wet != 0.f) || Wipes != Each.Wipes || FMath::Abs(Each.Night - Night) > .05f)
            {
                Each.Wet = Wet;
                Each.Night = Night;
                Each.Wipes = Wipes;
                for (const FPalmWornSlot& Worn : Each.Worn)
                {
                    if (Worn.What != IsPane || !Worn.Now) continue;
                    Worn.Now->SetScalarParameterValue(NameWet, Wet);
                    Worn.Now->SetScalarParameterValue(NameNeon, Night);
                    if (Worn.Piece.Get() != Look.Pieces[0]) continue;
                    Worn.Now->SetVectorParameterValue(NameWipe1, Wipes ? Each.Inside->Wipes[0] : FLinearColor(0.f, 0.f, 0.f, 0.f));
                    Worn.Now->SetVectorParameterValue(NameWipe2, Wipes ? Each.Inside->Wipes[1] : FLinearColor(0.f, 0.f, 0.f, 0.f));
                }
            }
        }
        if (Each.Wears & IsDash) Drive(Each, Look, DeltaSeconds);
        if (V->IsResponding()) Follow(Each, false);         // its head lamps flash
    }
    // The others in turn, one a frame.
    if (Cars.Num())
    {
        Turn = (Turn + 1) % FMath::Max(12, Cars.Num());
        if (Turn < Cars.Num()) Follow(Cars[Turn], Cars[Turn].Wears != 0);
    }
    Light(Eye, DeltaSeconds);
    Doors(DeltaSeconds);
}

void UPalmCarCloseUp::Tell() const
{
    int32 Counts[3] = {}, Wheels = 0, Lit = 0;
    for (const FPalmCloseCar& Each : Cars)
    {
        for (int32 K = 0; K < 3; ++K) Counts[K] += (Each.Wears >> K) & 1;
        Wheels += Each.bTurns ? 1 : 0;
    }
    for (const UPointLightComponent* const Lamp : Lamps) Lit += Lamp && Lamp->GetVisibleFlag() ? 1 : 0;
    const FPalmCloseCar* const First = Cars.Num() ? &Cars[0] : nullptr;
    UE_LOG(LogTemp, Display, TEXT("PALM_CARINSIDE now=%d%d%d cars=%d lamps=%d panes=%d dash=%d wheels=%d cabins=%d first=%s far=%.0f steer=%.2f speed=%.2f shine=%.1f stop=%.1f left=%.1f right=%.1f"), Wants & IsLamp ? 1 : 0, Wants & IsPane ? 1 : 0,
        Wants & IsDash ? 1 : 0, Cars.Num(), Counts[0], Counts[1], Counts[2], Wheels, Lit, First ? First->Inside->Lamp : TEXT("-"), First ? First->Far : 0.f, First ? First->Steer : 0.f, First ? First->Speed : 0.f, First ? First->Shine : 0.f,
        First ? First->Shows[0] : 0.f, First ? First->Shows[2] : 0.f, First ? First->Shows[3] : 0.f);
}
