#include "PalmCarPaint.h"
#include "PalmVehicle.h"
#include "PalmVehicleCabin.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
TAutoConsoleVariable<int32> CVarCarPaint(TEXT("palm.CarPaint"), 1,
    TEXT("1: every car of the traffic has a colour of its own, new or faded paint, some have luggage or a bar, and there are more plain cars than strong ones. 0: as from the factory. Read when a session starts."));
TAutoConsoleVariable<int32> CVarSpareDoor(TEXT("palm.CarPaint.Door"), 1,
    TEXT("1: the door that an old car got from another one stands in primer, grey or red, or is an old white or black one. 0: it has any colour of the street, yellow on lilac, too. Read when a session starts."));

// The paint of the time and the place, as light and not as numbers on a screen: how metallic, how often on an ordinary car, how often on a strong one.
struct FPaint { FLinearColor Colour; float Metallic; int32 Plain, Strong; };
const FPaint Paints[] = {
    {{.80f, .77f, .66f, 0.f}, .05f, 10, 3},     // milk
    {{.80f, .66f, .42f, 0.f}, .05f, 9, 2},      // cream
    {{.44f, .46f, .48f, 0.f}, .60f, 9, 6},      // silver
    {{.30f, .52f, .68f, 0.f}, .15f, 7, 3},      // sky
    {{.36f, .64f, .48f, 0.f}, .10f, 6, 2},      // mint
    {{.74f, .40f, .44f, 0.f}, .10f, 6, 3},      // pale pink
    {{.15f, .16f, .175f, 0.f}, .50f, 6, 6},     // grey
    {{.012f, .026f, .085f, 0.f}, .35f, 6, 6},   // navy
    {{.42f, .008f, .012f, 0.f}, .20f, 5, 12},   // red
    {{.105f, .007f, .015f, 0.f}, .35f, 5, 6},   // wine
    {{.012f, .050f, .027f, 0.f}, .30f, 5, 4},   // dark green
    {{.115f, .050f, .021f, 0.f}, .35f, 5, 3},   // brown
    {{.66f, .145f, .085f, 0.f}, .10f, 5, 7},    // coral
    {{.028f, .33f, .32f, 0.f}, .25f, 5, 8},     // turquoise
    {{.40f, .30f, .17f, 0.f}, .45f, 5, 3},      // sand
    {{.75f, .44f, .040f, 0.f}, .10f, 4, 9},     // yellow
    {{.40f, .32f, .58f, 0.f}, .25f, 3, 6},      // lilac
    {{.0075f, .0075f, .009f, 0.f}, .30f, 4, 11},// black
};
static_assert(UE_ARRAY_COUNT(Paints) <= 32);

// What a scrapyard has: a loud door on a quiet car looks like a mistake of ours, one in primer like a car with a story.
const FLinearColor Spares[] = { {.16f, .16f, .155f, 0.f}, {.13f, .042f, .027f, 0.f}, {.55f, .53f, .47f, 0.f}, {.014f, .014f, .015f, 0.f} };

const FName NameNew(TEXT("PaintNew")), NameMiddling(TEXT("PaintMiddling")), NameOld(TEXT("PaintOld")), NameLoaded(TEXT("PaintLoaded"));       // on the car, for whoever paints it over
const FName NameAhead(TEXT("PlateFront"));       // the piece itself

// The next of a row of dice that never throws the same twice in a row, from 0 to 1.
float Dice(int32 Car, double Step, double From) { return float(FMath::Frac(From + double(Car) * Step)); }
}

bool FPalmCarPaint::IsOn()
{
    return CVarCarPaint.GetValueOnGameThread() != 0;
}

float FPalmCarPaint::Share(const TCHAR* Model)
{
    if (!IsOn()) return 1.f;
    static const TPair<const TCHAR*, float> Shares[] = {{TEXT("Palmetto"), 1.6f}, {TEXT("Brisa"), 1.6f}, {TEXT("Pico"), 1.4f}, {TEXT("PalmCab"), 1.3f}, {TEXT("GladesXL"), 1.2f}, {TEXT("Drover"), 1.1f},
        {TEXT("Cabana"), .8f}, {TEXT("Meteora"), .6f}, {TEXT("Vespera"), .5f}, {TEXT("Scythe"), .5f}, {TEXT("ThresherGT"), .5f}, {TEXT("VantaGT"), .5f}};
    for (const TPair<const TCHAR*, float>& Each : Shares) if (FCString::Strcmp(Each.Key, Model) == 0) return Each.Value;
    return 1.f;
}

void FPalmCarPaint::Dress(APalmVehicle& V)
{
    if (!IsOn() || !V.PackRow || V.Kind != EPalmVehicleKind::Car || V.bPatrolUnit || V.ModelId == TEXT("Ronin") || V.ModelId == TEXT("PalmCab") || V.ModelId.StartsWith(TEXT("Police"))) return;
    const int32 Car = Cars++;
    const FString Shape = V.GetBodyKey();
    const bool bStrong = Shape == TEXT("pack:Muscle"), bHigh = Shape == TEXT("pack:SUV"), bPickup = Shape == TEXT("pack:Pickup");

    const auto Pick = [bStrong](float Throw)
    {
        int32 All = 0;
        for (const FPaint& Each : Paints) All += bStrong ? Each.Strong : Each.Plain;
        float Left = Throw * float(All);
        for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Paints)); ++I)
        {
            Left -= float(bStrong ? Paints[I].Strong : Paints[I].Plain);
            if (Left < 0.f) return I;
        }
        return 0;
    };
    const int32 Mine = Pick(Dice(Car, .6180339887, .13));
    const float Age = Dice(Car, .7548776662, .41);          // a fifth new, half of them ordinary, the rest long in the sun
    const bool bNew = Age < .2f, bOld = Age >= .7f;
    const bool bOther = bOld && Dice(Car, .5698402910, .77) < .22f;
    const float DoorThrow = Dice(Car, .3247179572, .05);
    const int32 DoorPaint = bOther ? (Mine + 1 + int32(DoorThrow * float(UE_ARRAY_COUNT(Paints) - 1))) % int32(UE_ARRAY_COUNT(Paints)) : Mine;
    const bool bLeftDoor = Dice(Car, .2451223338, .3) < .5f;
    V.Tags.AddUnique(bNew ? NameNew : bOld ? NameOld : NameMiddling);
    Colours |= 1u << Mine;
    Old += bOld;
    Doors += bOther;

    // Each piece has materials of its own, as the dents are written into them.
    for (UStaticMeshComponent* const Piece : {V.Body.Get(), V.LeftDoor.Get(), V.RightDoor.Get()})
    {
        if (!Piece) continue;
        const bool bStrange = bOther && Piece == (bLeftDoor ? V.LeftDoor.Get() : V.RightDoor.Get());
        FPaint Paint = Paints[bStrange ? DoorPaint : Mine];
        if (bStrange && CVarSpareDoor.GetValueOnGameThread() != 0) { Paint.Colour = Spares[int32(DoorThrow * float(UE_ARRAY_COUNT(Spares))) % int32(UE_ARRAY_COUNT(Spares))]; Paint.Metallic = 0.f; }
        UMaterialInterface* From = nullptr;
        UMaterialInstanceDynamic* Coat = nullptr;
        for (int32 Slot = 0; Slot < Piece->GetNumMaterials(); ++Slot)
        {
            UMaterialInterface* const Worn = Piece->GetMaterial(Slot);
            const UMaterial* const Master = Worn ? Worn->GetMaterial() : nullptr;
            if (!Master || Master->GetFName() != TEXT("M_Pack_Carpaint") || !Worn->GetName().StartsWith(TEXT("MI_Paint_"))) continue;
            if (Worn != From)
            {
                From = Worn;
                Coat = UMaterialInstanceDynamic::Create(Worn, Piece);
                if (!Coat) continue;
                FLinearColor Colour = Paint.Colour;
                if (bOld) Colour = FMath::Lerp(Colour, FLinearColor(.34f, .31f, .27f, 0.f), .22f);
                Coat->SetVectorParameterValue(TEXT("Car Paint Color"), Colour);
                Coat->SetScalarParameterValue(TEXT("Car Paint Metallic"), bOld ? Paint.Metallic * .3f : Paint.Metallic);
                Coat->SetScalarParameterValue(TEXT("Clear Coat Top Roughness"), bNew ? .07f : bOld ? .42f : .15f);
                if (bOld)
                {
                    Coat->SetScalarParameterValue(TEXT("Bottom Roughness_01"), .5f);
                    Coat->SetScalarParameterValue(TEXT("Bottom Roughness_02"), .6f);
                }
            }
            if (Coat) Piece->SetMaterial(Slot, Coat);
        }
    }

    // As APalmVehicle::ConfigurePackBody hangs on the pieces of the body.
    const auto Add = [&V](const TCHAR* Name, float SeenFrom, bool bShadow)
    {
        UStaticMesh* const Mesh = LoadObject<UStaticMesh>(nullptr, *(FString(V.PackRow->MeshPrefix) + TEXT("_") + Name));
        if (!Mesh || !V.ModelRoot) return 0;
        UStaticMeshComponent* const Piece = NewObject<UStaticMeshComponent>(&V, FName(Name));
        V.AddInstanceComponent(Piece);
        Piece->SetupAttachment(V.ModelRoot);
        Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Piece->SetStaticMesh(Mesh);
        Piece->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator(0., 180., 0.));
        Piece->SetEvaluateWorldPositionOffset(false);
        Piece->SetCastShadow(bShadow);
        Piece->LDMaxDrawDistance = SeenFrom;
        Piece->SetCachedMaxDrawDistance(SeenFrom);
        Piece->RegisterComponent();
        V.Extras.Add(Piece);
        return 1;
    };
    const float Load = Dice(Car, .4656985312, .6), Bar = Dice(Car, .8191725134, .2), Plate = Dice(Car, .1787217000, .9);
    if ((bHigh && Load < .4f) || (bPickup && Load < .5f)) { Luggage += Add(TEXT("Cargo"), 22000.f, true); V.Tags.AddUnique(NameLoaded); }
    if ((bHigh || bPickup) && Bar < .3f) Bars += Add(TEXT("Bullbar"), 14000.f, false);
    if (Plate < .3f) Plates += Add(TEXT("PlateFront"), 5000.f, false);
}

FPalmCarPaint::FSkin FPalmCarPaint::SkinOf(const APalmVehicle& V)
{
    FSkin Skin;
    if (!V.PackRow || V.Kind != EPalmVehicleKind::Car || !V.Body || !V.LeftDoor || !V.RightDoor) return Skin;
    Skin.Row = V.PackRow;
    Skin.Pieces[0] = V.Body; Skin.Pieces[1] = V.LeftDoor; Skin.Pieces[2] = V.RightDoor;
    Skin.bDented = V.bDamageMaterialsReady;
    float Weight = 1.f;
    for (const APalmVehicle::FDamageZone& Zone : V.DamageZones)
    {
        Skin.Hurt += Weight * (Zone.Crush + 1.37f * Zone.Glazing);
        Weight *= 1.73f;
    }
    Skin.Age = V.ActorHasTag(NameNew) ? EAge::New : V.ActorHasTag(NameOld) ? EAge::Old : V.ActorHasTag(NameMiddling) ? EAge::Middling : EAge::Factory;
    Skin.bLoaded = V.ActorHasTag(NameLoaded);
    Skin.bPlateAhead = V.Extras.ContainsByPredicate([](const UStaticMeshComponent* Each) { return Each && Each->GetFName() == NameAhead; });
    return Skin;
}

APalmVehicle* FPalmCarPaint::Park(UWorld& World, const TCHAR* Model, const FVector& Ground, double Yaw)
{
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    APalmVehicle* const V = World.SpawnActor<APalmVehicle>(APalmVehicle::StaticClass(), Ground, FRotator(0., Yaw, 0.), Params);
    if (!V) return nullptr;
    if (!V->Configure(Model)) { V->Destroy(); return nullptr; }
    V->SetActorLocation(Ground + FVector(0., 0., V->GroundOffset));
    return V;
}

void FPalmCarPaint::Tell() const
{
    UE_LOG(LogTemp, Display, TEXT("PALM_PAINT on=%d cars=%d colours=%d old=%d other_door=%d cargo=%d bullbar=%d front_plate=%d"), IsOn() ? 1 : 0, Cars, int32(FMath::CountBits(Colours)), Old, Doors, Luggage, Bars, Plates);
}
