#include "PalmMapBeachFleet.h"

#include "PalmMap.h"
#include "PalmCoachLine.h"
#include "PalmCalima.h"
#include "PalmRide.h"
#include "PalmVehicle.h"
#include "Components/PrimitiveComponent.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Engine/EngineTypes.h"
#include "Engine/HitResult.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{

struct FBeachCar
{
    const TCHAR* Id;
    float X, Y, Base, Heading;
    int32 Role;
    int32 Place;
};
struct FBeachPlace
{
    float X, Y, Base, Heading;
    int32 StripCm, Flags, Bay, Slot;
};

#define PALM_BEACH_CAR(Id, X, Y, Base, Heading, Role, Place) {Id, X, Y, Base, Heading, Role, Place},
#define PALM_BEACH_PLACE(X, Y, Base, Heading, StripCm, Flags, Bay, Slot)
const FBeachCar GCars[] = {
#include "PalmMapBeach_Fleet.inl"
};
#undef PALM_BEACH_CAR
#undef PALM_BEACH_PLACE
#define PALM_BEACH_CAR(Id, X, Y, Base, Heading, Role, Place)
#define PALM_BEACH_PLACE(X, Y, Base, Heading, StripCm, Flags, Bay, Slot) {X, Y, Base, Heading, StripCm, Flags, Bay, Slot},
const FBeachPlace GPlaces[] = {
#include "PalmMapBeach_Fleet.inl"
};
#undef PALM_BEACH_CAR
#undef PALM_BEACH_PLACE

const double SeaZ = -500.;
const double SeaSkin = 2.;

const double ProbeUp = 170.;
const double ProbeDown = 2500.;

const double SeamReach = 60.;

const double LimitX0 = -55000., LimitX1 = 114000., LimitY0 = -277000., LimitY1 = 225000.;

const double BaseTrust = 6.;

double GLastEdgeLine = -10.;
}

bool FPalmBeachFleet::Spawn(UWorld* World, TFunctionRef<APalmVehicle*(const TCHAR* Id, float X, float Y, float Base, float Heading)> Make)
{
    if (!World || PalmMap::Of(World).FleetTable != 1) return false;

    const bool bMeet = !FParse::Param(FCommandLine::Get(), TEXT("NoGrid86"))
        && !FParse::Param(FCommandLine::Get(), TEXT("NoTideCars"))
        && !FParse::Param(FCommandLine::Get(), TEXT("PalmFactorySupers"))
        && !FParse::Param(FCommandLine::Get(), TEXT("PalmStockSupers"))
        && !FParse::Param(FCommandLine::Get(), TEXT("NoApex"));
    const bool bCalima = bMeet && PalmCalima::Available();
    int32 ParkedLimit = MAX_int32;
    const bool bLimited = FParse::Value(FCommandLine::Get(), TEXT("-PalmBeachParked="), ParkedLimit);
    ParkedLimit = FMath::Max(ParkedLimit, 0);
    if (bCalima && ParkedLimit>0) PalmCalima::Prepare();
    if (bMeet && ParkedLimit>0)
        for (const TCHAR* Id : PalmCalima::ElectricModels) PalmCalima::Prepare(Id);
    int32 Rows = 0, Made = 0, Failed = 0, His = 0, ByStart = 0, Parked = 0, Skipped = 0, Traced = 0, Kept = 0, Blocked = 0;
    double WorstBase = 0.;
    const FCollisionObjectQueryParams Static(ECC_WorldStatic);
    for (const FBeachCar& Row : GCars)
    {
        ++Rows;
        if (Row.Role == 3 && Parked + Skipped >= ParkedLimit) { ++Skipped; continue; }

        float Base = Row.Base;
        FHitResult Floor;
        const FVector At(Row.X, Row.Y, Row.Base);
        const bool bFloor = World->LineTraceSingleByObjectType(Floor, At + FVector(0., 0., 130.), At - FVector(0., 0., 150.), Static,
            FCollisionQueryParams(SCENE_QUERY_STAT(PalmBeachFleetFloor), false));
        const double Found = bFloor ? Floor.ImpactPoint.Z : 0.;
        const bool bTrusted = bFloor && FMath::Abs(Found - Row.Base) <= BaseTrust;
        if (bTrusted) { Base = float(Found); ++Traced; WorstBase = FMath::Max(WorstBase, FMath::Abs(Found - Row.Base)); }
        else ++Kept;

        FString Blocker;
        {
            TArray<FOverlapResult> Hits;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmBeachFleetRoom), false);
            World->OverlapMultiByChannel(Hits, FVector(Row.X, Row.Y, Base + 95.), FRotator(0.f, Row.Heading, 0.f).Quaternion(), ECC_Pawn,
                FCollisionShape::MakeBox(FVector(200., 85., 60.)), Query);
            for (const FOverlapResult& Hit : Hits)
            {
                if (!Hit.bBlockingHit) continue;
                Blocker = FString::Printf(TEXT("%s.%s"), Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("none"), Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("none"));
                ++Blocked;
                break;
            }
        }
        APalmVehicle* Vehicle = Make(Row.Id, Row.X, Row.Y, Base, Row.Heading);
        // Hardly anybody turns his front wheels straight when he has parked.
        constexpr float Turned[] = { 17.f, -19.f, 13.f, 2.f, -15.f, 18.f, -3.f, -11.f };
        if (Vehicle) FPalmRide::Leave(*Vehicle, Turned[(Rows - 1) % UE_ARRAY_COUNT(Turned)]);
        if (Vehicle) { ++Made; (Row.Role == 1 ? His : Row.Role == 2 ? ByStart : Parked) += 1; }
        else ++Failed;
        UE_LOG(LogTemp, Display, TEXT("PALM_FLEET_BEACH car n=%d id=%s role=%s at=(%.1f,%.1f) yaw=%.0f base_table=%.1f base_found=%s base=%.1f floor=%s place=%d room=%s made=%d"),
            Rows - 1, Row.Id, Row.Role == 1 ? TEXT("his") : Row.Role == 2 ? TEXT("by_start") : TEXT("parked"), Row.X, Row.Y, Row.Heading, Row.Base,
            bFloor ? *FString::Printf(TEXT("%.1f"), Found) : TEXT("none"), Base,
            bFloor && Floor.GetComponent() ? *Floor.GetComponent()->GetName() : TEXT("none"), Row.Place, Blocker.IsEmpty() ? TEXT("free") : *Blocker, Vehicle ? 1 : 0);
    }
    // A club meet across the avenue. Derive the bays from the two facing
    // rows, never from absolute coordinates. Do not consume a moving lane or
    // overwrite a reserved bay on another map. Keep the original fleet order.
    const FBeachCar* Across = nullptr;
    for (const FBeachCar& Row : GCars)
        if (Row.Role == 2 && FMath::Abs(FMath::Abs(FMath::FindDeltaAngleDegrees(Row.Heading, GCars[0].Heading)) - 180.f) < 1.f)
        { Across = &Row; break; }
    if (Across && ParkedLimit > Parked)
    {
        const FRotator Rot(0., Across->Heading, 0.);
        const FVector Along = Rot.Vector();
        const FVector Origin(Across->X, Across->Y, Across->Base);
        int32 Extra = 0;
        auto PlaceCar = [&](const TCHAR* Id, const FVector& Spot, float Steering, bool bSuper, bool bReturnSide = false, bool bShowBay = false)
        {
            const FRotator BayRotation(0., bReturnSide ? GCars[0].Heading : Across->Heading, 0.);
            if (Extra + Parked >= ParkedLimit) return false;
            const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmMeetFloor), false);
            FHitResult Road;
            auto AtRoad = [&](const FVector& P, double Z)
            {
                return World->LineTraceSingleByObjectType(Road, P + FVector(0,0,100), P - FVector(0,0,100), Static, Query)
                    && Road.ImpactNormal.Z > .985 && FMath::Abs(Road.ImpactPoint.Z - Z) < 5.;
            };
            auto Decline=[&](const TCHAR* Reason)
            {
                if (bShowBay)
                    UE_LOG(LogTemp, Display, TEXT("PALM_EV probe id=%s spot=%.0f,%.0f reason=%s"), Id, Spot.X, Spot.Y, Reason);
                return false;
            };
            if (!AtRoad(Spot, Origin.Z)) return Decline(TEXT("ground"));
            const FVector Base = Road.ImpactPoint;
            const bool bLong = FCString::Strcmp(Id,TEXT("Cybertruck"))==0;
            const double TestX=bLong ? 200. : 165., TestY=bLong ? 86. : 78.;
            bool Clear = true;
            for (const int32 End : {-1, 1}) for (const int32 Side : {-1, 1})
                Clear &= AtRoad(Base + BayRotation.RotateVector(FVector(End * TestX, Side * TestY, 0)), Base.Z);
            if (!Clear) return Decline(TEXT("wheels"));
            if (World->OverlapBlockingTestByChannel(Base + FVector(0,0,95), BayRotation.Quaternion(), ECC_Pawn,
                FCollisionShape::MakeBox(bLong ? FVector(299., 116., 94.) : FVector(260., 105., 80.)), Query)) return Decline(TEXT("body"));
            APalmVehicle* const V = Make(Id, float(Base.X), float(Base.Y), float(Base.Z), float(BayRotation.Yaw));
            if (!V) return false;
            V->Tags.AddUnique(TEXT("Grid86"));
            if (bSuper) V->Tags.AddUnique(TEXT("Apex"));
            FPalmRide::Leave(*V, Steering);
            UE_LOG(LogTemp, Display, TEXT("PALM_GRID86 parked=%s at=%.0f,%.0f,%.0f super=%d"), Id, Base.X, Base.Y, Base.Z, bSuper);
            ++Extra;
            return true;
        };
        if (!FParse::Param(FCommandLine::Get(), TEXT("NoGrid86")))
        {
            const TCHAR* Club[] = { TEXT("ThresherGT"), TEXT("Brisa"), TEXT("Pico") };
            int32 Added = 0;
            for (const FBeachCar& Row : GCars)
            {
                if (Added >= UE_ARRAY_COUNT(Club) || Extra + Parked >= ParkedLimit) break;
                if (Row.Role == 3 || FMath::Abs(FMath::FindDeltaAngleDegrees(Row.Heading, GCars[0].Heading)) > 1.f) continue;
                const FVector Spot = Origin + Along * FVector::DotProduct(FVector(Row.X, Row.Y, Row.Base) - Origin, Along);
                // The first kerb bay used to close the only exit from the
                // display. Keep the GT in the next free space beyond the row,
                // leaving a full track width and clearance for a turning tube.
                FVector BaySpot = Spot;
                if (FMath::Abs(Spot.Y-5160.)<510. &&
                    !FParse::Param(FCommandLine::Get(), TEXT("NoMantis")) &&
                    !FParse::Param(FCommandLine::Get(), TEXT("NoTideArms")))
                    BaySpot = Origin - Along * 4400.;
                if (PlaceCar(Club[Added], BaySpot, Added == 0 ? -12.f : Added == 1 ? 7.f : -4.f, false)) ++Added;
            }
        }
        // The rest of the meet is behind the SUV, out of the moving lane.
        // Skip a blocked or sloping bay instead of moving a parked car.
        if (!FParse::Param(FCommandLine::Get(), TEXT("NoApex")))
        {
            const TCHAR* Exotics[] = { TEXT("Scythe"), TEXT("Meteora"), TEXT("Vespera") };
            int32 Next = 0;
            for (int32 Bay = 1; Bay <= 5 && Next < 3 && Extra + Parked < ParkedLimit; ++Bay)
                if (PlaceCar(Exotics[Next], Origin - Along * (Bay * 1100.), Next == 0 ? 8.f : Next == 1 ? -10.f : 4.f, true)) ++Next;

            if (!FParse::Param(FCommandLine::Get(), TEXT("NoTideCars"))
                && !FParse::Param(FCommandLine::Get(), TEXT("PalmFactorySupers"))
                && !FParse::Param(FCommandLine::Get(), TEXT("PalmStockSupers")))
            {
                // Parallel to the starter car, opposite the original row. Check a full
                // footprint for every car and leave blocked or out-of-budget spaces empty.
                const FVector Home(GCars[0].X, GCars[0].Y, GCars[0].Base);
                const FVector Start = Origin + Along * FVector::DotProduct(Home - Origin, Along);
                const FVector ReturnRow = Origin + Home - Start;
                // Repeat the exact same bays and steering with the underlying cars for A/B footage.
                FString Replay;
                const bool bReference = FParse::Param(FCommandLine::Get(), TEXT("PalmTideReference"))
                    && FParse::Value(FCommandLine::Get(), TEXT("PalmPlaytest="), Replay) && !Replay.IsEmpty();
                int32 BayIndex = 0;
                for (const PalmCoachLine::FVariant& Option : PalmCoachLine::Specials)
                {
                    if (!PalmCoachLine::HasKit(Option)) continue;
                    while (BayIndex < 6 && Extra + Parked < ParkedLimit)
                    {
                        const FVector Spot = ReturnRow - Along * (BayIndex++ * 1100.);
                        const TCHAR* const Id = bReference ? Option.Body : Option.Kit;
                        if (PlaceCar(Id, Spot, Option.SteeringAtRest, true, true)) break;
                    }
                }
            }
            if (bCalima)
            {
                // Pick a real turnout beyond the other six exotics, outside the tank exit.
                const FVector Side = Origin + FVector::VectorPlaneProject(
                    FVector(GCars[0].X,GCars[0].Y,GCars[0].Base)-Origin,Along);
                for (int32 Bay=3; Bay<=7 && Extra+Parked<ParkedLimit; ++Bay)
                    if (PlaceCar(TEXT("Calima"),Side-Along*(1100.*Bay),0.f,true,true)) break;
            }
            if (bMeet)
            {
                // Check each model independently. A long pickup can fail a
                // kerb clearance test that both saloons would pass. Only a
                // successful placement consumes a space; never spend the
                // next model's attempts on the preceding car.
                const FVector Verge(GCars[0].X, GCars[0].Y, GCars[0].Base);
                const FVector Outbound=Origin+FVector::VectorPlaneProject(Verge-Origin, Along);
                const FVector Inward=(Origin-Outbound).GetSafeNormal2D();
                const FVector Bays[]={
                    Verge+Along*5500., Verge+Along*6600., Verge+Along*7700.,
                    Outbound-Along*4400., Outbound-Along*5500., Outbound-Along*6600.,
                    Outbound-Along*7700., Outbound-Along*8800.
                };
                uint32 Occupied=0;
                int32 Index=0;
                for (const TCHAR* Id : PalmCalima::ElectricModels)
                {
                    const int32 Preferred=Index++;
                    if (!PalmCalima::Available(Id)) continue;
                    bool bPlaced=false;
                    for (int32 Pass=0; Pass<int32(UE_ARRAY_COUNT(Bays)) && !bPlaced && Extra+Parked<ParkedLimit; ++Pass)
                    {
                        const int32 Slot=(Preferred+Pass)%UE_ARRAY_COUNT(Bays);
                        if ((Occupied & (1u<<Slot))!=0) continue;
                        // Stay within the parking strip, away from the white
                        // lane divider. Retest all five floor samples and
                        // the full body box even for a small lateral offset.
                        for (double Offset : {0., 16., 26.})
                        {
                            if (!PlaceCar(Id,Bays[Slot]+Inward*Offset,0.f,false,true,true)) continue;
                            Occupied|=(1u<<Slot);
                            bPlaced=true;
                            break;
                        }
                    }
                    UE_LOG(LogTemp,Display,TEXT("PALM_EV bay id=%s parked=%d"),Id,bPlaced ? 1 : 0);
                }
            }
            // In Breakaway the original parked row ends well before the
            // first 260 m. Leave options on both verges, including a car
            // pointing back towards the club. Never spawn a vehicle in
            // response to a gunshot, and never reserve an empty bay.
            if (FParse::Param(FCommandLine::Get(), TEXT("PalmPursuitStart"))
                && !FParse::Param(FCommandLine::Get(), TEXT("PalmMantisStart")))
            {
                const FVector StartBay(GCars[0].X, GCars[0].Y, GCars[0].Base);
                const FVector Outbound = Origin + FVector::VectorPlaneProject(StartBay-Origin, Along);
                const int32 CountBefore = Extra;
                auto ParkClose = [&](const TCHAR* Name, double Ahead, float Wheel, bool bOut, bool Exotic)
                {
                    const FVector Where = (bOut ? Outbound : Origin) - Along * Ahead;
                    for (double Shift : {0., 335., -350., 688., -705.})
                    {
                        if (Extra + Parked >= ParkedLimit) return;
                        if (PlaceCar(Name,Where+Along*Shift,Wheel,Exotic,bOut)) return;
                    }
                };
                ParkClose(TEXT("Scythe"), 27650., -5.f, true, true);
                ParkClose(TEXT("Cabana"), 26500., 7.f, false, false);
                // Keep the first 38 metres off the green coupe's nose
                // clear of parked metal. Moving traffic still owns the road.
                ParkClose(TEXT("GladesXL"), 31000., 3.f, false, false);
                UE_LOG(LogTemp,Display,TEXT("PALM_COAST bays=%d"),Extra-CountBefore);
            }
        }
    }
    const FPalmMapRecord& Map = PalmMap::Of(World);
    UE_LOG(LogTemp, Display, TEXT("PALM_FLEET_BEACH summary map=%s rows=%d made=%d failed=%d his=%d by_start=%d parked=%d parked_left_out=%d parked_limit=%s base_from_game=%d base_from_table=%d worst_base_cm=%.1f blocked=%d places=%d boats=0 helicopters=0 island_edge=%d"),
        *World->GetMapName(), Rows, Made, Failed, His, ByStart, Parked, Skipped, bLimited ? *FString::FromInt(ParkedLimit) : TEXT("none"), Traced, Kept, WorstBase, Blocked,
        int32(UE_ARRAY_COUNT(GPlaces)), Map.bIslandEdge ? 1 : 0);
    return true;
}

// Two bikes to ride, each in the middle of a gap between two cars that stand in one row at the kerb, turned towards the road so that it can leave.
void FPalmBeachFleet::SpawnBikes(UWorld* World, TFunctionRef<APalmVehicle*(const TCHAR* Id, float X, float Y, float Base, float Heading)> Make)
{
    int32 Row = 0;
    for (const TCHAR* Id : {TEXT("SportBike"), TEXT("Scooter")})
        for (bool bPlaced = false; !bPlaced && Row + 1 < UE_ARRAY_COUNT(GCars); ++Row)
        {
            const FBeachCar& One = GCars[Row];
            const FBeachCar& Next = GCars[Row + 1];
            if (One.Heading != Next.Heading) continue;
            const float Heading = One.Heading - 40.f;
            const FVector Middle = (FVector(One.X, One.Y, One.Base) + FVector(Next.X, Next.Y, Next.Base)) * .5;
            FHitResult Floor;
            if (!World->LineTraceSingleByObjectType(Floor, Middle + FVector(0., 0., 130.), Middle - FVector(0., 0., 150.), FCollisionObjectQueryParams(ECC_WorldStatic),
                    FCollisionQueryParams(SCENE_QUERY_STAT(PalmBeachBikeFloor), false))
                || World->OverlapBlockingTestByChannel(Floor.ImpactPoint + FVector(0., 0., 95.), FRotator(0.f, Heading, 0.f).Quaternion(), ECC_Pawn,
                    FCollisionShape::MakeBox(FVector(130., 50., 60.)))) continue;
            bPlaced = Make(Id, float(Middle.X), float(Middle.Y), float(Floor.ImpactPoint.Z), Heading) != nullptr;
            UE_LOG(LogTemp, Display, TEXT("PALM_FLEET_BEACH bike id=%s after_row=%d made=%d"), Id, Row, bPlaced ? 1 : 0);
        }
}

bool FPalmBeachFleet::OwnEdge(const UWorld* World)
{
    return World && !PalmMap::Of(World).bIslandEdge;
}

bool FPalmBeachFleet::IsWater(const APalmVehicle& Vehicle, const FVector& P, const FVector& Step)
{
    const UWorld* World = Vehicle.GetWorld();
    if (!World) return false;
    const FVector At = P + Step;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmBeachEdge), false, &Vehicle);
    if (const ACharacter* Driver = Vehicle.GetDriverCharacter()) Query.AddIgnoredActor(Driver);
    const FCollisionObjectQueryParams Static(ECC_WorldStatic);
    const auto Ground = [World, &Query, &Static](const FVector& Where, FHitResult& Hit)
    {
        return World->LineTraceSingleByObjectType(Hit, Where + FVector(0., 0., ProbeUp), Where - FVector(0., 0., ProbeDown), Static, Query);
    };
    FHitResult Hit;
    bool bGround = Ground(At, Hit);
    if (!bGround)
    {
        const FVector Around[] = {FVector(SeamReach, 0., 0.), FVector(-SeamReach, 0., 0.), FVector(0., SeamReach, 0.), FVector(0., -SeamReach, 0.)};
        for (const FVector& Offset : Around)
            if (Ground(At + Offset, Hit)) { bGround = true; break; }
    }
    if (bGround && Hit.ImpactPoint.Z > SeaZ + SeaSkin) return false;
    const double Now = FPlatformTime::Seconds();
    if (Now - GLastEdgeLine > 1.)
    {
        GLastEdgeLine = Now;
        UE_LOG(LogTemp, Display, TEXT("PALM_FLEET_BEACH edge why=%s id=%s at=(%.0f,%.0f,%.0f) ground_z=%s on=%s driver=%d (the vehicle is stopped there, as at the old island's shore)"),
            bGround ? TEXT("sea") : TEXT("no-ground"), *Vehicle.GetDisplayName(), At.X, At.Y, At.Z, bGround ? *FString::Printf(TEXT("%.1f"), Hit.ImpactPoint.Z) : TEXT("none"),
            bGround && Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("none"), Vehicle.GetDriverCharacter() ? 1 : 0);
    }
    return true;
}

bool FPalmBeachFleet::IsBeach(const APalmVehicle& Vehicle, const FVector& P)
{
    const UWorld* World = Vehicle.GetWorld();
    if (!OwnEdge(World)) return false;
    const FVector Out = P + FVector(11000., 0., 0.);         // the sea lies in the east
    FHitResult Hit;
    return !World->LineTraceSingleByObjectType(Hit, Out + FVector(0., 0., ProbeUp), Out - FVector(0., 0., ProbeDown), FCollisionObjectQueryParams(ECC_WorldStatic),
        FCollisionQueryParams(SCENE_QUERY_STAT(PalmBeachSand), false, &Vehicle)) || Hit.ImpactPoint.Z <= SeaZ + SeaSkin;
}

FVector FPalmBeachFleet::Limit(const UWorld* World, const FVector& Next)
{
    return FVector(FMath::Clamp(Next.X, LimitX0, LimitX1), FMath::Clamp(Next.Y, LimitY0, LimitY1), Next.Z);
}

int32 FPalmBeachFleet::NumPlaces()
{
    return int32(UE_ARRAY_COUNT(GPlaces));
}

bool FPalmBeachFleet::Place(int32 Index, FVector& OutAt, float& OutYaw, int32& OutFlags)
{
    if (Index < 0 || Index >= int32(UE_ARRAY_COUNT(GPlaces))) return false;
    const FBeachPlace& Row = GPlaces[Index];
    OutAt = FVector(Row.X, Row.Y, Row.Base);
    OutYaw = Row.Heading;
    OutFlags = Row.Flags;
    return true;
}
