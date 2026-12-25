#include "PalmLife.h"
#include "GulfCharacter.h"
#include "PalmCityState.h"
#include "PalmFear.h"
#include "PalmMap.h"
#include "PalmMapBeachTraffic.h"
#include "PalmMapBeachWk.h"
#include "PalmMotion.h"
#include "PalmPed.h"
#include "PalmPopulation.h"
#include "PalmReact.h"
#include "PalmRoster.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/Level.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"

namespace
{
TAutoConsoleVariable<int32> CVarLife(TEXT("palm.Life"), 1, TEXT("1 = people sit in the cafes and on the benches, read, drink, play the guitar, take pictures. 0 = they walk to and fro and stand, as before; those who were invited go."));
TAutoConsoleVariable<int32> CVarPose(TEXT("palm.Life.Pose"), 1, TEXT("0 = no pose but those of the clips and nothing in anybody's hands; then nobody sits either."));
TAutoConsoleVariable<int32> CVarSeats(TEXT("palm.Life.Seats"), 1, TEXT("0 = nobody sits down, and there are no guests on top of the people of the street."));
TAutoConsoleVariable<int32> CVarOffStage(TEXT("palm.Life.Seats.Follow"), 1, TEXT("1 = guests whom nobody sees, 45 m and more away, move to the free tables where one looks, and with a new picture into it. 0 = only from 130 m on, as before."));
TAutoConsoleVariable<int32> CVarExtra(TEXT("palm.Life.Extra"), 4, TEXT("How many guests of the cafes are made on top of the people of the street. 0 = none."));
TAutoConsoleVariable<int32> CVarStrolls(TEXT("palm.Life.Strolls"), 1, TEXT("1 = who gets up from a table walks along the pavement, up to 44 m, instead of four steps to and fro. 0 = as before."));
TAutoConsoleVariable<int32> CVarSteps(TEXT("palm.Life.Steps"), 1, TEXT("1 = who sits down steps before the chair first, and does not go through others; the same when he gets up. 0 = he glides onto it from beside it, as before."));
TAutoConsoleVariable<int32> CVarRoom(TEXT("palm.Life.Room"), 1, TEXT("1 = nobody stops to read, to take a picture or to look about right beside the player, between him and the camera or close before it: he goes on. 0 = anywhere, as before."));
TAutoConsoleVariable<int32> CVarBags(TEXT("palm.Life.Bags"), 5, TEXT("Of ten people in the street who have neither a cup nor run for their health so many carry something by its handle: the paper bag of a shop, a bag with a towel for the beach, a radio. 0 = their hands are empty, as before."));
TAutoConsoleVariable<int32> CVarHeights(TEXT("palm.Life.Heights"), 1, TEXT("1 = people are of different heights and walk at different paces. 0 = all alike, at once; who lies on the ground, once he is up."));

constexpr double HalfBody = 92.;        // from the floor to the middle of a pedestrian
constexpr double Reached = 11000.;      // so far from the player people sit
constexpr double Forgotten = 13000.;    // from here on his chair may go to a place nearer to the player
constexpr double OffStage = 4500.;      // from here on, too, if nobody sees him and there is a chair as near as that to where one looks
constexpr double PropsFrom = 4500.;     // what they hold is seen from here on
constexpr double RoofsFrom = 8400.;     // an umbrella is a good deal larger; in the usual picture

// Seats of the map's own furniture, and what its doors are called: from the table, measured on the meshes. The height, where the face goes and the places are in the space of the mesh.
struct FChair { const TCHAR* Mesh; bool bBench; float Height; FVector2f Face; int32 Count; FVector2f Places[3]; };
const TArray<FChair> Chairs = {
#define PALM_SEAT(Mesh, Bench, Height, FaceX, FaceY, Count, X0, Y0, X1, Y1, X2, Y2) {TEXT(Mesh), Bench != 0, Height, {FaceX, FaceY}, Count, {{X0, Y0}, {X1, Y1}, {X2, Y2}}},
#include "PalmMapBeach_Seats.inl"
};
struct FDoorName { const TCHAR* Part; const TCHAR* Not; const TCHAR* Nor; };
const TArray<FDoorName> DoorNames = {
#define PALM_SEAT_DOOR(Part, Not, Nor) {TEXT(Part), TEXT(Not), TEXT(Nor)},
#include "PalmMapBeach_Seats.inl"
};

FVector Way(double Yaw) { return FRotator(0., Yaw, 0.).Vector(); }
FVector Before(const FVector& At, double Yaw) { return At + Way(Yaw) * 66.; }      // the middle of the table, more or less
double Ease(double U) { return FMath::SmoothStep(0., 1., U); }

EPalmProp PropOf(EPalmPose Pose, EPalmProp Carries)
{
    switch (Pose)
    {
    case EPalmPose::SitTable: return EPalmProp::Cup;
    case EPalmPose::SitRead: case EPalmPose::Read: return EPalmProp::Paper;
    case EPalmPose::Photo: return EPalmProp::Camera;
    case EPalmPose::Coffee: return Carries;
    case EPalmPose::Tray: return EPalmProp::Tray;
    case EPalmPose::Guitar: return EPalmProp::Guitar;
    case EPalmPose::Umbrella: return EPalmProp::Umbrella;
    case EPalmPose::Phone: return EPalmProp::Phone;
    case EPalmPose::Carry: return EPalmProp::Bag;
    default: return EPalmProp::None;
    }
}
bool WantsBothHands(EPalmProp Prop) { return Prop == EPalmProp::Paper || Prop == EPalmProp::Camera || Prop == EPalmProp::Tray; }
}

void UPalmLife::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    for (ULevel* const Level : World.GetLevels()) Levels.Add(Level);
    LevelAdded = FWorldDelegates::LevelAddedToWorld.AddWeakLambda(this, [this](ULevel* Level, UWorld* Where) { if (Level && Where == GetWorld() && !Levels.Contains(Level)) Levels.Insert(Level, 0); });       // not at the end: that one is being looked through
}

void UPalmLife::Deinitialize()
{
    FWorldDelegates::LevelAddedToWorld.Remove(LevelAdded);
    Looks.Reset();
    Guests.Reset();
    Men.Reset();
    Seats.Reset();
    Levels.Reset();
    Super::Deinitialize();
}

// ---- The chairs.

void UPalmLife::AddSeat(UStaticMeshComponent& Part, const FTransform& Where, int32 Kind)
{
    if (Where.GetUnitAxis(EAxis::Z).Z < .97) return;       // it lies on its side
    const FChair& Chair = Chairs[Kind];
    for (int32 I = 0; I < Chair.Count; ++I)
    {
        FSeat& Seat = Seats.AddDefaulted_GetRef();
        Seat.Of = &Part;
        Seat.At = Where.TransformPosition(FVector(Chair.Places[I].X, Chair.Places[I].Y, Chair.Height));
        Seat.Yaw = float(Where.TransformVectorNoScale(FVector(Chair.Face.X, Chair.Face.Y, 0.)).Rotation().Yaw);
        Seat.bBench = Chair.bBench;
    }
}

void UPalmLife::LookForSeats(double Seconds)
{
    if (Levels.IsEmpty()) return;
    // What a mesh is good for, by its name; each name is read once.
    constexpr int32 DoorKind = 100, PaneKind = 101;
    static TMap<FName, int32> Kinds = [] { TMap<FName, int32> Out; for (int32 I = 0; I < Chairs.Num(); ++I) Out.Add(Chairs[I].Mesh, I); return Out; }();
    const auto KindOf = [](FName Name)
    {
        if (const int32* const Known = Kinds.Find(Name)) return *Known;
        const FString Text = Name.ToString();
        const bool bDoor = DoorNames.ContainsByPredicate([&Text](const FDoorName& Each) { return Text.Contains(Each.Part) && !Text.Contains(Each.Not) && !Text.Contains(Each.Nor); });
        const bool bPane = !bDoor && DoorNames.ContainsByPredicate([&Text](const FDoorName& Each) { return Text.Contains(Each.Part) && Text.Contains(Each.Not) && !Text.Contains(Each.Nor); });
        return Kinds.Add(Name, bDoor ? DoorKind : bPane ? PaneKind : INDEX_NONE);
    };
    const double Until = FPlatformTime::Seconds() + Seconds;
    TInlineComponentArray<UStaticMeshComponent*> Parts;
    while (!Levels.IsEmpty())
    {
        const ULevel* const Level = Levels.Last().Get();
        if (!Level || ActorAt >= Level->Actors.Num())
        {
            Levels.Pop(EAllowShrinking::No);
            ActorAt = 0;
            continue;
        }
        const int32 End = FMath::Min(ActorAt + 64, Level->Actors.Num());
        for (; ActorAt < End; ++ActorAt)
        {
            AActor* const Actor = Level->Actors[ActorAt];
            if (!Actor) continue;
            Parts.Reset();
            if (const AStaticMeshActor* const Plain = Cast<AStaticMeshActor>(Actor)) Parts.Add(Plain->GetStaticMeshComponent());
            else Actor->GetComponents(Parts);
            for (UStaticMeshComponent* const Part : Parts)
            {
                const UStaticMesh* const Mesh = Part ? Part->GetStaticMesh() : nullptr;
                const int32 Kind = Mesh ? KindOf(Mesh->GetFName()) : INDEX_NONE;
                if (Kind == INDEX_NONE) continue;
                bool bAgain = false;
                Knows.Add(Part, &bAgain);
                if (bAgain) continue;
                if (Kind == DoorKind) { AddDoor(*Part); continue; }
                if (Kind == PaneKind) { Panes.Add(Part); continue; }
                if (const UInstancedStaticMeshComponent* const Many = Cast<UInstancedStaticMeshComponent>(Part))
                {
                    FTransform One;
                    for (int32 I = 0; I < Many->GetInstanceCount(); ++I) if (Many->GetInstanceTransform(I, One, true)) AddSeat(*Part, One, Kind);
                }
                else AddSeat(*Part, Part->GetComponentTransform(), Kind);
            }
        }
        if (FPlatformTime::Seconds() > Until) return;
    }
    if (!bSeatsSaid && Seats.Num())
    {
        bSeatsSaid = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_LIFE seats=%d doors=%d t=%.1f"), Seats.Num(), Doors.Num(), GetWorld()->GetTimeSeconds());
    }
}

// The chair is still there: nothing has hidden it and no car has taken it along.
bool UPalmLife::Stands(const FSeat& Seat) const
{
    const UStaticMeshComponent* const Part = Seat.Of.Get();
    return Part && Part->IsRegistered() && Part->IsVisible() && !Part->bHiddenInGame && Part->GetOwner() && !Part->GetOwner()->IsHidden();
}

// Once for each chair, when somebody wants it: the floor, the table, and room for a body.
bool UPalmLife::Check(FSeat& Seat) const
{
    if (Seat.Known) return Seat.Known == 1;
    Seat.Known = 2;
    UStaticMeshComponent* const Part = Seat.Of.Get();
    if (!Part) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmLifeSeat), false);
    Query.AddIgnoredComponent(Part);
    const FCollisionObjectQueryParams Things(ECC_WorldStatic);
    FHitResult Hit;
    if (!GetWorld()->LineTraceSingleByObjectType(Hit, Seat.At + FVector(0., 0., 4.), Seat.At - FVector(0., 0., 110.), Things, Query)) return false;
    const double Floor = Hit.ImpactPoint.Z, Height = Seat.At.Z - Floor;
    if (Height < 32. || Height > 62. || PalmBeachTraffic::OnCarriageway(Seat.At.X, Seat.At.Y)) return false;
    const FVector Front = Way(Seat.Yaw), Place(Seat.At.X, Seat.At.Y, Floor);
    if (GetWorld()->OverlapAnyTestByObjectType(Place + Front * 4. + FVector(0., 0., Height + 52.), FQuat::Identity, Things, FCollisionShape::MakeSphere(17.f), Query)) return false;
    float Table = 0.f;
    if (GetWorld()->LineTraceSingleByObjectType(Hit, Place + Front * 46. + FVector(0., 0., 118.), Place + Front * 46. + FVector(0., 0., 52.), Things, Query))
    {
        Table = float(Hit.ImpactPoint.Z - Floor);
        if (Hit.bStartPenetrating || Table > 92.f) return false;       // a wall, or a planter, before his face
    }
    Seat.At = Place;
    Seat.Height = float(Height);
    Seat.TableZ = Table;
    Seat.bRoof = Roofed(Place);
    Seat.Known = 1;
    return true;
}

int32 UPalmLife::Mates(int32 Which) const
{
    const FVector Table = Before(Seats[Which].At, Seats[Which].Yaw);
    int32 Out = 0;
    for (const FGuest& Each : Guests)
        if (Seats.IsValidIndex(Each.Seat) && Each.Seat != Which && Each.Stage != EStage::Rises && FVector::DistSquared2D(Before(Seats[Each.Seat].At, Seats[Each.Seat].Yaw), Table) < FMath::Square(98.)) ++Out;
    return Out;
}

// The nearest to where he will be, but rather one beside somebody.
int32 UPalmLife::BestSeat(const FVector& At, const FVector& Ahead, double Least, double Most, const TArray<int32, TInlineAllocator<16>>& Not, int32 Bench) const
{
    int32 Best = INDEX_NONE;
    double BestScore = 1.e12;
    const bool bPicture = (bCut || bNewLens) && Bench == INDEX_NONE && CVarOffStage.GetValueOnGameThread() != 0;       // a new picture: the tables in it first
    for (int32 I = 0; I < Seats.Num(); ++I)
    {
        const FSeat& Seat = Seats[I];
        if (Seat.bTaken || Seat.Known == 2 || (bRains && Seat.Known == 1 && !Seat.bRoof) || (Bench != INDEX_NONE && Seat.bBench != (Bench != 0))) continue;
        const double Far = FVector::Dist2D(Seat.At, Ahead);
        double Score = Far + (I * 7919 % 977) * .8 + (bPicture && !InPicture(Seat.At) ? 6000. : 0.);
        if (bPicture && bNewLens && InPicture(Seat.At)) Score = FMath::Abs(FVector::Dist2D(Seat.At, Eyes) - 1000. / Wide()) + (I * 7919 % 977) * .4;       // near the lens rather than far down the street
        if (Far > Most || Score - 5100. >= BestScore || FVector::DistSquared2D(Seat.At, At) < FMath::Square(Least) || FMath::Abs(Seat.At.Z - At.Z) > 900. || Not.Contains(I) || !Stands(Seat)) continue;
        const int32 Beside = Mates(I);
        if (Beside >= 3) continue;
        Score -= (Beside == 1 ? 2600. : Beside == 2 ? 900. : 0.) + (Seat.bLent ? 2500. : 0.);
        if (Score < BestScore) { BestScore = Score; Best = I; }
    }
    return Best;
}

int32 UPalmLife::LendSeat(const FVector& Eye, double Least, double Most, uint32 Dice, FVector& OutAt, float& OutYaw, float& OutHeight)
{
    if (Seats.IsEmpty() || !Levels.IsEmpty() || CVarLife.GetValueOnGameThread() == 0 || CVarSeats.GetValueOnGameThread() == 0) return INDEX_NONE;
    int32 Best = INDEX_NONE;
    double BestScore = -1.;
    for (int32 Try = 0; Try < 10; ++Try)
    {
        const int32 I = int32(HashCombineFast(Dice, GetTypeHash(Try * 7919)) % uint32(Seats.Num()));
        const FSeat& Seat = Seats[I];
        const double Far = FVector::DistSquared(Seat.At, Eye);
        if (Seat.bTaken || Seat.bLent || Seat.Known == 2 || (bRains && Seat.Known == 1 && !Seat.bRoof) || Far < Least * Least || Far > Most * Most || !Stands(Seat)) continue;
        // Nobody likes to sit alone.
        const FVector Table = Before(Seat.At, Seat.Yaw);
        int32 Beside = 0;
        for (const FSeat& Each : Seats) if ((Each.bLent || Each.bTaken) && FVector::DistSquared2D(Before(Each.At, Each.Yaw), Table) < FMath::Square(98.)) ++Beside;
        if (Beside >= 4) continue;
        const double Score = Beside == 0 ? 1. : 3. - Beside * .5;
        if (Score > BestScore) { BestScore = Score; Best = I; }
    }
    if (Best == INDEX_NONE || !Check(Seats[Best]) || (bRains && !Seats[Best].bRoof)) return INDEX_NONE;
    FSeat& Seat = Seats[Best];
    Seat.bLent = true;
    OutAt = Seat.At;
    OutYaw = Seat.Yaw;
    OutHeight = Seat.Height;
    return Best;
}

bool UPalmLife::IsLent(int32 Seat) const
{
    return Seats.IsValidIndex(Seat) && Seats[Seat].bLent && !Seats[Seat].bTaken && !(bRains && !Seats[Seat].bRoof) && Stands(Seats[Seat]) && CVarLife.GetValueOnGameThread() != 0 && CVarSeats.GetValueOnGameThread() != 0;
}

void UPalmLife::GiveBack(int32 Seat) { if (Seats.IsValidIndex(Seat)) Seats[Seat].bLent = false; }

// Whether somebody may be there all at once: nobody sees it, or one of the simple figures sits there already and is far enough off to change places with him.
bool UPalmLife::MayAppear(const FSeat& Seat) const
{
    return (Seat.bLent && FVector::DistSquared(Seat.At, Eyes) > FMath::Square(3300. / Zoom)) || Hidden(Seat.At + FVector(0., 0., HalfBody));
}

// Where he can stand beside his chair: to the side of it first, then behind.
bool UPalmLife::FreeSpot(const FSeat& Seat, const APalmPed& For, FVector& Out, bool bThrough) const
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmLifeSpot), false, &For);
    if (const UStaticMeshComponent* const Part = Seat.Of.Get()) Query.AddIgnoredComponent(Part);
    const FCollisionObjectQueryParams Things(ECC_WorldStatic);
    const FCollisionQueryParams Solid(SCENE_QUERY_STAT(PalmLifeSpot), false, &For);
    const bool bRound = CVarSteps.GetValueOnGameThread() != 0 && !bThrough;
    for (const double Away : {78., 112.})
        for (const double Aside : {90., -90., 135., -135., 180., 50., -50., 0.})
        {
            const FVector To = Seat.At + Way(Seat.Yaw + Aside) * Away;
            if (PalmBeachTraffic::OnCarriageway(To.X, To.Y)) continue;
            // Not through somebody who sits there; in a fright nobody asks.
            if (bRound && Guests.ContainsByPredicate([this, &For, &Seat, &To](const FGuest& Each)
                {
                    if (Each.Ped.Get() == &For || !Seats.IsValidIndex(Each.Seat) || (Each.Stage != EStage::Sits && Each.Stage != EStage::Sinks)) return false;
                    const FVector& His = Seats[Each.Seat].At;
                    return FMath::PointDistToSegment(FVector(His.X, His.Y, 0.), FVector(Seat.At.X, Seat.At.Y, 0.), FVector(To.X, To.Y, 0.)) < 48.;
                })) continue;
            // Nobody is there yet, but somebody from the next table is just getting up, or coming, to there.
            if (Guests.ContainsByPredicate([&For, &To](const FGuest& Each) { return (Each.Stage == EStage::Rises || Each.Stage == EStage::Comes) && Each.Ped.Get() != &For && FVector::DistSquared2D(Each.To, To) < FMath::Square(70.); })) continue;
            FHitResult Hit;
            if (!GetWorld()->LineTraceSingleByObjectType(Hit, To + FVector(0., 0., 70.), To - FVector(0., 0., 60.), Things, Solid) || Hit.bStartPenetrating || FMath::Abs(Hit.ImpactPoint.Z - Seat.At.Z) > 36.) continue;
            const FVector Middle(To.X, To.Y, Hit.ImpactPoint.Z + HalfBody + 2.);
            if (GetWorld()->LineTraceTestByObjectType(Seat.At + FVector(0., 0., 105.), Middle, Things, Query)) continue;
            if (GetWorld()->OverlapBlockingTestByChannel(Middle, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(31.f, 87.f), Solid)) continue;
            Out = Middle;
            return true;
        }
    return false;
}

// ---- For who was frightened.

bool UPalmLife::HasLeftSeat(const APalmPed& Ped, FVector& OutAt) const
{
    const FMan* const Man = Men.FindByPredicate([&Ped](const FMan& Each) { return Each.Ped.Get() == &Ped; });
    if (bAwake && Man && Man->LeftScene != 0)
        if (const FPlace* const Place = LeftPlaceOf(*Man)) { OutAt = Place->At; return true; }
    if (!bAwake || !Man || !Seats.IsValidIndex(Man->Left) || CVarSeats.GetValueOnGameThread() == 0) return false;
    const FSeat& Seat = Seats[Man->Left];
    if (Seat.bTaken || Seat.Known != 1 || (bRains && !Seat.bRoof) || !Stands(Seat)) return false;
    OutAt = Seat.At;
    return true;
}

bool UPalmLife::SitAgain(APalmPed& Ped)
{
    FMan* const Man = ManOf(&Ped);
    FVector Chair, Spot;
    if (!Man || Man->Job != EJob::None || GuestOf(&Ped) || !HasLeftSeat(Ped, Chair)) return false;
    const FVector P = Ped.GetActorLocation();
    FHitResult Hit;
    if (LeftPlaceOf(*Man))
    {
        FScene& Scene = *Scenes.FindByPredicate([Man](const FScene& Each) { return Each.Id == Man->LeftScene; });
        if (FMath::Abs(Chair.Z + HalfBody - P.Z) > 50. ||
            GetWorld()->SweepSingleByObjectType(Hit, P, Chair + FVector(0., 0., HalfBody + 2.), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(28.f, 50.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmLifeWay), false, &Ped))) return false;
        const double Time = GetWorld()->GetTimeSeconds();
        UE_LOG(LogTemp, Display, TEXT("PALM_LIFE %d goes back to %s t=%.1f"), Ped.GetRosterIndex(), Scene.Kind != EScene::Music ? TEXT("the others") : Man->LeftPlace == 0 ? TEXT("his music") : TEXT("the music"), Time);
        Enter(*Man, Scene.Places[Man->LeftPlace], false, Time);
        Scene.KeptUntil = FMath::Max(Scene.KeptUntil, Man->Until + 15.);
        return true;
    }
    if (!Seats.IsValidIndex(Man->Left)) return false;
    FSeat& Seat = Seats[Man->Left];
    if (!FreeSpot(Seat, Ped, Spot) || FMath::Abs(Spot.Z - P.Z) > 50. ||
        GetWorld()->SweepSingleByObjectType(Hit, P, Spot, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(28.f, 50.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmLifeWay), false, &Ped))) return false;
    const double Now = GetWorld()->GetTimeSeconds();
    FGuest& New = Guests.AddDefaulted_GetRef();
    New.Ped = &Ped;
    New.Seat = Man->Left;
    New.Stage = EStage::Comes;
    New.To = Spot;
    New.Since = Now;
    New.Until = Now + 4. + FVector::Dist2D(P, Spot) / 70.;
    Seat.bTaken = Ped.bTaken = true;
    Ped.Phase = 0.f;
    Ped.Goal = Spot;
    Man->Pose = EPalmPose::None;
    Man->Left = INDEX_NONE;
    UE_LOG(LogTemp, Display, TEXT("PALM_LIFE goes back to his chair %d t=%.1f"), Ped.GetRosterIndex(), Now);
    return true;
}

// Of a couple, of those who talk in the street, of those at one table: there they all go with the first.
APalmPed* UPalmLife::MateOf(const APalmPed& Ped, bool& bOutLeads) const
{
    bOutLeads = false;
    for (const FPair& Each : Pairs)
    {
        bOutLeads = Each.Leads.Get() == &Ped;
        if (bOutLeads || Each.With.Get() == &Ped) return bOutLeads ? Each.With.Get() : Each.Leads.Get();
    }
    for (const FScene& Scene : Scenes)
        for (int32 I = 0; I < Scene.Places.Num() && Scene.Kind != EScene::Music; ++I)
        {
            if (Scene.Places[I].Ped.Get() != &Ped) continue;
            if (!Scene.Places.IsValidIndex(I ^ 1) || !Scene.Places[I].bTalks || !Scene.Places[I ^ 1].bTalks) return nullptr;
            bOutLeads = I % 2 == 0;
            return Scene.Places[I ^ 1].Ped.Get();
        }
    const FGuest* const His = Guests.FindByPredicate([&Ped](const FGuest& Each) { return Each.Ped.Get() == &Ped; });
    if (!His || !Seats.IsValidIndex(His->Seat)) return nullptr;
    const FVector Table = Before(Seats[His->Seat].At, Seats[His->Seat].Yaw);
    APalmPed* First = nullptr;
    for (const FGuest& Each : Guests)
    {
        APalmPed* const Other = Each.Ped.Get();
        if (!Other || Other == &Ped || Each.Stage != EStage::Sits || !Seats.IsValidIndex(Each.Seat) || FVector::DistSquared2D(Before(Seats[Each.Seat].At, Seats[Each.Seat].Yaw), Table) > FMath::Square(98.)) continue;
        if (!First || Other->GetRosterIndex() < First->GetRosterIndex()) First = Other;
    }
    bOutLeads = First && Ped.GetRosterIndex() < First->GetRosterIndex();
    return First;
}

// ---- The people.

UPalmLife::FMan* UPalmLife::ManOf(const APalmPed* Ped) { return Men.FindByPredicate([Ped](const FMan& Each) { return Each.Ped.Get() == Ped; }); }
// It is his from the beginning, so that no bag comes into a hand while one looks. Those who sit down to a meal have none.
bool UPalmLife::HasBag(const FMan& Man)
{
    const APalmPed* const Ped = Man.Ped.Get();
    return Ped && !Man.bGuest && !Man.bServes && Man.Carries == EPalmProp::None && Man.Hash % 4 != 1 && Man.Hash % 5 != 2 && int32((Man.Hash >> 13) % 10) < CVarBags.GetValueOnGameThread() && (Ped->GetRole() == EPalmRole::Resident || Ped->GetRole() == EPalmRole::Beachgoer);
}
bool UPalmLife::HasFreeHands(const APalmPed& Ped) const
{
    const FMan* const Man = Men.FindByPredicate([&Ped](const FMan& Each) { return Each.Ped.Get() == &Ped; });
    return Man && !bRains && !Man->bGuest && !Man->bServes && !Man->bJogs && Man->Job == EJob::None && Man->Carries == EPalmProp::None && !HasBag(*Man);
}
UPalmLife::FGuest* UPalmLife::GuestOf(const APalmPed* Ped) { return Guests.FindByPredicate([Ped](const FGuest& Each) { return Each.Ped.Get() == Ped; }); }

UPalmLife::FMan& UPalmLife::Meet(APalmPed& Ped, bool bGuest)
{
    FMan& Man = Men.AddDefaulted_GetRef();
    Man.Ped = &Ped;
    Man.bGuest = bGuest;
    Man.Hash = HashCombineFast(GetTypeHash(Ped.GetRosterIndex()), GetTypeHash(Men.Num() * 7919));
    Man.Seed = (Man.Hash >> 7) % 997 / 997.f;
    if (Ped.GetRole() == EPalmRole::Waiter && !bGuest) Man.bServes = Waiters++ % 5 == 2;
    if (Ped.GetRole() == EPalmRole::Resident || Ped.GetRole() == EPalmRole::Beachgoer)
        if (Man.Hash % 4 == 1) Man.Carries = (Man.Hash >> 4) % 5 < 3 ? EPalmProp::Cup : EPalmProp::IceCream;
    if (bHeights || bRains) Measure(Man);
    return Man;
}

// His own height and pace, or everybody's. A ragdoll keeps the measure it fell with: Mend does it when he is up.
void UPalmLife::Measure(FMan& Man)
{
    APalmPed* const Ped = Man.Ped.Get();
    if (!Ped || Ped->IsOfficer()) return;
    if (!Ped->IsAvailable()) { Down.AddUnique(Ped); return; }
    const float U = (Man.Hash >> 12) % 101 / 100.f;
    Man.Scale = !bHeights ? 1.f : Ped->GetRosterIndex() < 40 ? FMath::Lerp(.95f, 1.04f, U) : FMath::Lerp(.92f, 1.f, U);
    Ped->GetMesh()->SetRelativeScale3D(FVector(Man.Scale));
    Ped->Pace = Man.bJogs ? 1.7f : bHeights ? FMath::Lerp(.82f, 1.14f, (Man.Hash >> 20) % 101 / 100.f) : 1.f;
    if (bRains && !HasUmbrella(Man)) Ped->Pace *= 1.28f;
}

void UPalmLife::Mend()
{
    for (int32 I = Down.Num() - 1; I >= 0; --I)
    {
        APalmPed* const Ped = Down[I].Get();
        if (Ped && !Ped->IsAvailable()) continue;
        Down.RemoveAtSwap(I);
        if (!Ped) continue;
        if (FMan* const Man = ManOf(Ped)) { Measure(*Man); continue; }
        Ped->GetMesh()->SetRelativeScale3D(FVector::OneVector);        // palm.Life has been switched off since
        Ped->Pace = 1.f;
    }
}

void UPalmLife::MeetAll()
{
    for (int32 I = Men.Num() - 1; I >= 0; --I)
    {
        if (Men[I].Ped.IsValid()) continue;
        if (Men[I].bGuest) --Invited;
        Men.RemoveAtSwap(I);
    }
    TArray<APalmPed*, TInlineAllocator<16>> Fresh;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
        if (APalmPed* const Ped = Cast<APalmPed>(Each.Get()); Ped && Ped->GetRosterIndex() != INDEX_NONE && !ManOf(Ped)) Fresh.Add(Ped);
    for (APalmPed* const Ped : Fresh) Meet(*Ped, false);
}

// Those who are on their feet, a quarter of them at a time.
void UPalmLife::Alone(double Now)
{
    Quarter = (Quarter + 1) % 4;
    static const IConsoleVariable* const Minds = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.Life.Mind"));
    const bool bMinds = Minds && Minds->GetInt() != 0;
    const UPalmReact* const React = UPalmReact::Of(GetWorld());
    // Nobody stops to read or to look about right beside the player, between him and the camera, or so close before it that he fills the picture.
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const APawn* const Him = PC ? PC->GetPawn() : nullptr;
    const FVector His = Him ? Him->GetActorLocation() : Eyes;
    const auto IsInTheWay = [this, &His, bRoom = CVarRoom.GetValueOnGameThread() != 0](const FVector& P)
    {
        return bRoom && FMath::Abs(P.Z - His.Z) < 300. && (FVector::DistSquared2D(P, His) < FMath::Square(260.) || (FVector::DistSquared2D(P, Eyes) < FMath::Square(520.) && FVector::DotProduct((P - Eyes).GetSafeNormal2D(), Gaze) > GazeEdge) ||
            FMath::PointDistToSegment(FVector(P.X, P.Y, 0.), FVector(Eyes.X, Eyes.Y, 0.), FVector(His.X, His.Y, 0.)) < 130.);
    };
    for (int32 I = Quarter; I < Men.Num(); I += 4)
    {
        FMan& Man = Men[I];
        APalmPed* const Ped = Man.Ped.Get();
        if (!Ped || Ped->IsOfficer() || GuestOf(Ped) || Man.Job != EJob::None) continue;
        const bool bCalm = Ped->IsAvailable() && !Ped->IsHidden() && Ped->FleeLeft <= 0.f && !Ped->bAsked && !Ped->bChasing && !Ped->IsTaken();
        if (!bCalm || FVector::DistSquared(Ped->GetActorLocation(), Eyes) > FMath::Square(bRains && FPalmHeld::HasCanopy() ? RoofsFrom / FMath::Min(1., Zoom) - 300. : 7000.))
        {
            if (!UPalmFear::IsOn() || Man.Pose != EPalmPose::Coffee || Ped->bScared || Ped->FleeLeft <= 0.f || Ped->FleeLeft > .71f || !Ped->IsAvailable()) Man.Pose = EPalmPose::None;       // who only steps out of the way of a car keeps his cup up
            Man.Leg = Ped->Leg;
            continue;
        }
        if (Man.Lost != EPalmProp::None && Now > Man.LostAt + 60. && !Ped->bScared && !InPicture(Ped->GetActorLocation())) { if (Man.Carries == EPalmProp::None) Man.Carries = Man.Lost; Man.Lost = EPalmProp::None; }
        const bool bStill = Ped->GetVelocity().SizeSquared2D() < 100.;
        const EPalmRole Role = Ped->GetRole();
        if (Role == EPalmRole::Musician) { Man.Pose = bStill ? EPalmPose::Guitar : EPalmPose::None; continue; }
        if (Role == EPalmRole::Vendor || Role == EPalmRole::Lifeguard)
        {
            if (bMinds && bRains && bStill)
            {
                if (Man.Pose != EPalmPose::Umbrella && !Roofed(Ped->GetActorLocation() - FVector(0., 0., 94.))) Man.Pose = EPalmPose::Umbrella;
                if (Man.Pose == EPalmPose::Umbrella) continue;
            }
            const int32 Way3 = int32(Now / 14. + Man.Seed * 9.) % 3;
            Man.Pose = !bStill || Way3 == 0 ? EPalmPose::None : Way3 == 1 ? EPalmPose::Crossed : EPalmPose::Hips;
            continue;
        }
        if (Man.bServes) { Man.Pose = EPalmPose::Tray; continue; }
        const EPalmPose Else = bRains ? (HasUmbrella(Man) ? EPalmPose::Umbrella : EPalmPose::None) : Man.bJogs ? EPalmPose::None : Man.Carries != EPalmProp::None ? EPalmPose::Coffee : Man.Adds;
        if (bMinds && bStill && React && React->IsOnlooker(*Ped) && (Ped->Phase > 0.f || !UPalmFear::IsOn()))       // he is there, and not only held up on his way
        {
            const uint32 Does = (Man.Hash >> 6) % 10;
            Man.Pose = Does < 4 ? EPalmPose::Photo : Does < 7 ? EPalmPose::Crossed : Does < 8 ? EPalmPose::Hips : EPalmPose::None;
            Man.Leg = Ped->Leg;
            continue;
        }
        if (Ped->bFollowing || Ped->ReplyState != APalmPed::EReplyState::None) { Man.Pose = Else; continue; }
        if (bStill && Ped->Phase > .6f && React && React->IsFilming(*Ped))      // the player's car goes by
        {
            Man.Pose = EPalmPose::Photo;
            Man.Leg = Ped->Leg;
            continue;
        }
        // He belongs to a terrace and has no chair: a walk, and not four steps to and fro.
        if (Role == EPalmRole::Waiter && !Man.bWalked && CVarStrolls.GetValueOnGameThread() != 0)
        {
            Man.bWalked = true;
            Settle(*Ped);
            Ped->NextStop();
            Ped->Phase = FMath::Min(Ped->Phase, .5f);
        }
        else if (Ped->HalfWay > 0.f && CVarStrolls.GetValueOnGameThread() == 0)
        {
            Ped->HalfWay = 0.f;
            Man.bWalked = false;
        }

        const bool bStopped = Ped->Phase > 0.f && bStill, bNew = Man.Leg != Ped->Leg;
        if (!bStopped) { Man.Pose = Else; if (Ped->Phase <= 0.f) Man.Leg = Ped->Leg; continue; }
        // Nobody stands about in the rain without an umbrella: he turns round and goes on.
        if (bMinds && bRains && Else != EPalmPose::Umbrella) Ped->Phase = FMath::Min(Ped->Phase, .3f + .5f * Man.Seed);
        const bool bOwn = Man.Pose == EPalmPose::Read || Man.Pose == EPalmPose::Photo || Man.Pose == EPalmPose::Crossed || Man.Pose == EPalmPose::Hips || Man.Pose == EPalmPose::Pockets || Man.Pose == EPalmPose::OneHip;
        if (bOwn)
        {
            if (Now < LensAt + 1.5 && Ped->Phase > .5f && IsInTheWay(Ped->GetActorLocation())) Ped->Phase = .5f;       // the camera is somewhere else all at once, and he stands before it
            if (Ped->Phase < .6f || (Ped->FacesFor > 0.f && Man.Pose != EPalmPose::Photo)) Man.Pose = Else;      // he goes on, or somebody talks to him
            continue;
        }
        if (!bNew || Ped->FacesFor > 0.f) { Man.Pose = Else; continue; }

        // He has just come to the end of his way.
        Man.Leg = Ped->Leg;
        const uint32 Dice = HashCombineFast(Man.Hash, GetTypeHash(Ped->Leg));
        Man.Pose = Else;
        if (IsInTheWay(Ped->GetActorLocation())) { Ped->Phase = FMath::Min(Ped->Phase, .25f); continue; }
        if (bRains || Man.Carries != EPalmProp::None || Dice % 100 > (Man.bJogs ? 30u : 58u)) continue;
        static constexpr EPalmPose Ways[] = {EPalmPose::Read, EPalmPose::Photo, EPalmPose::Pockets, EPalmPose::Photo, EPalmPose::Hips, EPalmPose::Read, EPalmPose::Crossed, EPalmPose::OneHip};
        Man.Pose = Man.bJogs ? EPalmPose::Hips : Ways[(Dice >> 8) % UE_ARRAY_COUNT(Ways)];       // who jogs is out of breath
        Ped->Phase = 8.f + (Dice >> 16) % 11;
        if (Man.Pose != EPalmPose::Photo) continue;
        Ped->Faces = Ped->GetActorLocation() + FVector(5000., 1500. - 3000. * Man.Seed, 0.);       // the sea
        Ped->FacesFor = Ped->Phase;
    }
}

// From now on UPalmLife has him: he does not walk by himself.
void UPalmLife::Hold(APalmPed& Ped)
{
    Ped.bTaken = Ped.bSits = true;
    Ped.ConsumeMovementInputVector();
    Ped.Phase = 1.e6f;
    Ped.FacesFor = 0.f;
    UCharacterMovementComponent* const Move = Ped.GetCharacterMovement();
    Move->StopMovementImmediately();
    Move->StopActiveMovement();
    Move->DisableMovement();
    Move->SetComponentTickEnabled(false);
    if (Ped.Outfit) Ped.Outfit->SetBoundsScale(1.35f);
}

void UPalmLife::Free(APalmPed& Ped, bool bMoves)
{
    Ped.bTaken = Ped.bSits = false;
    Ped.ConsumeMovementInputVector();
    UCharacterMovementComponent* const Move = Ped.GetCharacterMovement();
    Move->SetComponentTickEnabled(true);
    if (Ped.Outfit) Ped.Outfit->SetBoundsScale(1.f);
    if (!bMoves) return;
    Move->SetMovementMode(MOVE_Walking);
    const FVector P = Ped.GetActorLocation();
    Ped.LastPosition = P;
    FMan* const Man = ManOf(&Ped);
    const bool bGoesFor = CVarStrolls.GetValueOnGameThread() != 0 && Ped.GetRole() == EPalmRole::Waiter && !(Man && Man->bServes);
    if ((Man && Man->bGuest) || bGoesFor || FVector::DistSquared2D(Ped.Home, P) > FMath::Square(1500.)) Settle(Ped);
    if (Man && bGoesFor) Man->bWalked = true;
    if (Ped.FleeLeft > 0.f) { Ped.Phase = 0.f; Ped.ThinkTimer = .37f; }
    else if (Ped.bAsked || Ped.bFollowing) Ped.Phase = 0.f;
    else Ped.NextStop();
}

// He has no way of his own here: the pavement beside him, or the line through this place that keeps off the road and the tables.
void UPalmLife::Settle(APalmPed& Ped) const
{
    const EPalmRole Role = Ped.GetRole();
    const FMan* const Man = Men.FindByPredicate([&Ped](const FMan& Each) { return Each.Ped.Get() == &Ped; });
    const bool bStrolls = CVarStrolls.GetValueOnGameThread() != 0 && Role != EPalmRole::Beachgoer && !(Role == EPalmRole::Waiter && Man && Man->bServes);
    const double Most = Role == EPalmRole::Waiter && !bStrolls ? 220. : Role == EPalmRole::Beachgoer ? 340. : 680. + Ped.GetRosterIndex() % 5 * 73.;       // so far he goes from there: APalmPed::NextStop
    const FVector P = Ped.GetActorLocation();
    const auto IsDry = [](const FVector& From, const FVector& To)
    {
        const int32 Steps = FMath::CeilToInt32(FVector::Dist2D(From, To) / 100.) + 1;
        for (int32 I = 0; I <= Steps; ++I)
            if (const FVector At = FMath::Lerp(From, To, double(I) / Steps); PalmBeachTraffic::OnCarriageway(At.X, At.Y)) return false;
        return true;
    };
    Ped.Home = P;
    Ped.HalfWay = 0.f;
    if (bStrolls)
    {
        // A good length of the pavement nearest to him that he can get to, each of them on a line of his own.
        TArray<PalmBeachWalk::FStretch, TInlineAllocator<16>> Ways;
        PalmBeachWalk::Stretches(P, 1500., Ways);
        Ways.Sort([](const PalmBeachWalk::FStretch& A, const PalmBeachWalk::FStretch& B)
        {
            const auto Worth = [](const PalmBeachWalk::FStretch& Its) { return FMath::Min(FVector::Dist2D(Its.From, Its.To), 4400.) / 4400. - Its.Away / 900.; };
            return Worth(A) > Worth(B);
        });
        const int32 Whose = Ped.GetRosterIndex();
        for (int32 I = 0; I < FMath::Min(3, Ways.Num()); ++I)
        {
            const PalmBeachWalk::FStretch& Its = Ways[I];
            const double Length = FVector::Dist2D(Its.From, Its.To), Reach = FMath::Min(Length * .5 - 40., 2200. - Whose % 5 * 140.);
            if (Reach < 500. || FMath::Abs(Its.Near.Z + HalfBody - P.Z) > 160.) continue;
            const FVector Line = (Its.To - Its.From).GetSafeNormal2D(), Right(-Line.Y, Line.X, 0.);
            FHitResult Hit;
            const FVector Joins(Its.Near.X, Its.Near.Y, P.Z);
            if (!IsDry(P, Joins) || GetWorld()->SweepSingleByObjectType(Hit, P + FVector(0., 0., 8.), Joins + FVector(0., 0., 8.), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(26.f, 50.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmLifeWay), false, &Ped))) continue;
            FVector Middle = Its.From + Line * FMath::Clamp(FVector::DotProduct(P - Its.From, Line), Reach, Length - Reach) + Right * ((Whose * 37 % 100 / 50. - 1.) * FMath::Clamp(Its.Half - 45., 0., 70.));
            Middle.Z = P.Z;
            if (!IsDry(Middle - Line * Reach, Middle + Line * Reach)) continue;
            Ped.Home = Middle;
            Ped.Along = Line;
            Ped.HalfWay = float(Reach);
            return;
        }
        // A terrace with a railing round it, or a yard: to and fro where there is most room.
        const double Wide = 680. + Whose % 5 * 73.;
        double Best = 0.;
        const FVector First = Ped.Along;
        for (const double Turned : {0., 90., 45., -45.})
        {
            const FVector Line = First.RotateAngleAxis(Turned, FVector::UpVector);
            double Open[2] = {Wide, Wide};
            for (int32 Side = 0; Side < 2; ++Side)
            {
                const FVector From = P + FVector(0., 0., 8.), Goes = Line * (Side ? -1. : 1.);
                FHitResult Hit;
                if (GetWorld()->SweepSingleByObjectType(Hit, From, From + Goes * Wide, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(28.f, 50.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmLifeWay), false, &Ped))) Open[Side] = FMath::Max(0., Hit.Distance - 10.);
                while (Open[Side] > 0. && !IsDry(P, P + Goes * Open[Side])) Open[Side] = FMath::Max(0., Open[Side] - 100.);
            }
            if (Open[0] + Open[1] <= Best) continue;
            Best = Open[0] + Open[1];
            Ped.Home = P + Line * ((Open[0] - Open[1]) * .5);
            Ped.Along = Line;
            Ped.HalfWay = float(FMath::Max(45., Best * .5));
        }
        if (Best > 480.) return;
        Ped.Home = P;       // things all round him: as below
        Ped.Along = First;
        Ped.HalfWay = 0.f;
    }
    int32 Id = 0;
    FVector Near, End;
    if (PalmBeachWalk::WayNear(P, {}, Id, Near, End))
    {
        const double Length = FVector::Dist2D(Near, End);
        Ped.Along = (End - Near).GetSafeNormal2D();
        FVector Middle = Near + Ped.Along * (Length > Most * 2. ? FMath::Clamp(FVector::DotProduct(P - Near, Ped.Along), Most, Length - Most) : Length * .5);
        Middle.Z = P.Z;
        if (FVector::DistSquared2D(Middle, P) < FMath::Square(2500.) && IsDry(P, Middle) && IsDry(Middle - Ped.Along * Most, Middle + Ped.Along * Most)) { Ped.Home = Middle; if (bStrolls) Ped.HalfWay = float(Most); return; }
    }
    const FVector First = Ped.Along;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmLifeWay), false, &Ped);
    for (const bool bThings : {true, false})
        for (const double Turned : {0., 90., 45., -45.})
        {
            const FVector Line = First.RotateAngleAxis(Turned, FVector::UpVector), From = P - Line * Most, To = P + Line * Most;
            FHitResult Hit;
            if (!IsDry(From, To) || (bThings && GetWorld()->SweepSingleByObjectType(Hit, From, To, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(26.f), Query))) continue;
            Ped.Along = Line;
            if (bStrolls) Ped.HalfWay = float(Most);
            return;
        }
}

// His chair is free again.
void UPalmLife::Drop(const APalmPed& Ped)
{
    const FGuest* const Old = GuestOf(&Ped);
    if (!Old) return;
    if (Seats.IsValidIndex(Old->Seat)) Seats[Old->Seat].bTaken = false;
    Guests.RemoveAtSwap(int32(Old - Guests.GetData()));
}

// More guests were invited than the switches and the hour want now: with 0 all go at once, else one now and then whom nobody sees. Who rides in a cab goes after that.
void UPalmLife::Thin(int32 Want)
{
    const bool bUnseen = Want > 0;
    if (Want <= 0) Looks.Reset();
    if (Invited <= Want) return;
    if (bUnseen)
    {
        if (GetWorld()->GetTimeSeconds() < NextThin) return;
        NextThin = GetWorld()->GetTimeSeconds() + .5;
    }
    while (Invited > Want)
    {
        int32 Which = INDEX_NONE;
        for (int32 I = Men.Num() - 1; I >= 0; --I)
        {
            const APalmPed* const Ped = Men[I].Ped.Get();
            if (!Men[I].bGuest || (Ped && Ped->bAsked)) continue;
            const bool bGood = Want <= 0 || !Ped || Hidden(Ped->GetActorLocation());
            if (bGood || !bUnseen) Which = I;
            if (bGood) break;
        }
        if (Which == INDEX_NONE) return;
        Men[Which].Held.Destroy();
        if (APalmPed* const Ped = Men[Which].Ped.Get())
        {
            Drop(*Ped);
            Quit(*Ped, false);
            Ped->Destroy();
        }
        Men.RemoveAtSwap(Which);
        --Invited;
        UE_LOG(LogTemp, Display, TEXT("PALM_LIFE a guest goes, invited=%d wanted=%d"), Invited, Want);
        if (Want > 0) return;
    }
}

void UPalmLife::Sit(FGuest& Guest, double Now)
{
    const FSeat& Seat = Seats[Guest.Seat];
    const FMan* const Man = ManOf(Guest.Ped.Get());
    const uint32 Dice = HashCombineFast(Man ? Man->Hash : 0, GetTypeHash(Guest.Seat)) % 100;
    Guest.Pose = Seat.TableZ > 55.f && Seat.TableZ < 90.f ? (Dice < 58 ? EPalmPose::SitTable : Dice < 74 ? EPalmPose::SitRead : EPalmPose::Sit) : Dice < 35 && !Seat.bBench ? EPalmPose::SitTable : Dice < 62 ? EPalmPose::SitRead : EPalmPose::Sit;
    Guest.Until = Now + 90. + Dice * 2.;
}

// Into the chair at once: nobody looks.
void UPalmLife::Put(APalmPed& Ped, int32 Which, double Now)
{
    Drop(Ped);
    FSeat& Seat = Seats[Which];
    Seat.bTaken = true;
    Hold(Ped);
    Ped.SetActorLocationAndRotation(Seat.At + FVector(0., 0., HalfBody), FRotator(0., Seat.Yaw, 0.), false, nullptr, ETeleportType::TeleportPhysics);
    Ped.Goal = Ped.LastPosition = Ped.GetActorLocation();
    FGuest& Guest = Guests.AddDefaulted_GetRef();
    Guest.Ped = &Ped;
    Guest.Seat = Which;
    Guest.Stage = EStage::Sits;
    Guest.Since = Now;
    Sit(Guest, Now);
    if (FMan* const Man = ManOf(&Ped))
    {
        Man->bAtOnce = true;
        Man->Left = INDEX_NONE;
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_LIFE sits %d pose=%s seat=%.0f table=%.0f mates=%d at=(%.0f,%.0f) t=%.1f"), Ped.GetRosterIndex(), PalmPose::Name(Guest.Pose), Seat.Height, Seat.TableZ, Mates(Which), Seat.At.X, Seat.At.Y, Now);
}

// Somebody for a chair, twice a second; while the picture is still black, all of them.
void UPalmLife::Fill(const FVector& At, const FVector& Ahead, bool bCovered, double Now)
{
    const bool bNew = bCut || bNewLens;
    int32 Left = bCovered ? 4 : bNew ? (CVarOffStage.GetValueOnGameThread() != 0 ? 5 : 3) : 1, Looked = 0;
    const double Least = bCovered ? 450. : bNewLens ? 350. : 1200.;     // in a film he may stand beside a table, and it must not be empty for that
    if (bNewLens)       // six at the tables before it are enough, and the others stay where they are; who sits far down the street fills none of the near ones
    {
        int32 Sit = 0;
        for (const FGuest& Each : Guests)
            if (const APalmPed* const Ped = Each.Ped.Get(); Ped && Each.Stage == EStage::Sits && InPicture(Ped->GetActorLocation()) && FVector::DistSquared2D(Ped->GetActorLocation(), Eyes) < FMath::Square(1700. / Wide()) && !Hidden(Ped->GetActorLocation())) ++Sit;
        Left = FMath::Clamp(6 - Sit, 0, Left);
    }
    // The groups in the street want guests, too, as long as there is a place for one. In the rain the roofed chairs come first.
    const bool bGroupsFirst = !bCovered && !bNew && !bRains && Standing(true) * 100 < Invited * 45 && Scenes.ContainsByPredicate([](const FScene& Each)
    {
        for (int32 I = Each.Kind == EScene::Music ? 1 : 0; I < Each.Places.Num(); ++I) if (!Each.Places[I].Ped.IsValid()) return true;
        return false;
    });
    for (int32 N = 0; N < Men.Num() && Left > 0 && Looked < 3 + Left; ++N)
    {
        Turn = (Turn + 1) % Men.Num();
        FMan& Man = Men[Turn];
        APalmPed* const Ped = Man.Ped.Get();
        if (!Ped || Man.bServes || Man.Job != EJob::None || (!Man.bGuest && Ped->GetRole() != EPalmRole::Waiter) || Now < Man.NotBefore || !Ped->IsAvailable() || Ped->IsHidden() || Ped->bAsked || Ped->bFollowing ||
            Ped->FleeLeft > 0.f || Ped->ReplyState != APalmPed::EReplyState::None) continue;
        const FVector P = Ped->GetActorLocation();
        const FGuest* const Guest = GuestOf(Ped);
        if (Man.bGuest && !Guest && bGroupsFirst) continue;
        const double Behind = FMath::Min(FVector::Dist2D(P, At), FVector::Dist2D(P, Ahead));
        const bool bNearer = Guest && Behind < Forgotten;
        if (Guest && (Guest->Stage != EStage::Sits || (bNearer && (CVarOffStage.GetValueOnGameThread() == 0 || (!(bNew && !InPicture(P)) && (FVector::Dist2D(P, Ahead) < OffStage || FVector::Dist2D(P, Eyes) < OffStage * .6)))))) continue;
        // The film may go back to the last picture, and there he has his place.
        if (Guest && bNewLens && FVector::DistSquared2D(P, LastEyes) < FMath::Square(OffStage) && FVector::DotProduct((P - LastEyes).GetSafeNormal2D(), LastGaze) > LastEdge && FVector::DistSquared2D(LastEyes, Eyes) < FMath::Square(OffStage)) continue;
        ++Looked;
        const bool bSeen = !bCovered && !Hidden(P);
        if (bSeen && (Guest || bNew)) continue;
        const int32 Had = Left;
        TArray<int32, TInlineAllocator<16>> Not;
        for (int32 Try = 0; Try < (bCovered ? 12 : bNewLens ? 7 : 3); ++Try)
        {
            // Who is seen goes to the chair on his own feet; so may anybody who has one near him.
            const int32 Which = bSeen ? BestSeat(P, P, 0., 1100., Not) : BestSeat(At, Ahead, Least, bNearer ? OffStage : Reached, Not);
            if (Which == INDEX_NONE) break;
            Not.Add(Which);
            FSeat& Seat = Seats[Which];
            if (!Check(Seat) || (bRains && !Seat.bRoof)) continue;
            if (!bSeen)
            {
                if (!bCovered && !bNew && !MayAppear(Seat)) continue;
                if (bNewLens && InPicture(Seat.At) && Hidden(Seat.At + FVector(0., 0., HalfBody))) continue;       // behind a wall he is no use to the picture
                Put(*Ped, Which, Now);
                --Left;
                break;
            }
            FVector Spot;
            FHitResult Hit;
            if (!FreeSpot(Seat, *Ped, Spot) || FMath::Abs(Spot.Z - P.Z) > 50. ||
                GetWorld()->SweepSingleByObjectType(Hit, P, Spot, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(28.f, 50.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmLifeWay), false, Ped))) continue;
            FGuest& New = Guests.AddDefaulted_GetRef();
            New.Ped = Ped;
            New.Seat = Which;
            New.Stage = EStage::Comes;
            New.To = Spot;
            New.Since = Now;
            New.Until = Now + 4. + FVector::Dist2D(P, Spot) / 70.;
            Seat.bTaken = true;
            Ped->bTaken = true;
            Ped->Phase = 0.f;
            Ped->Goal = Spot;
            Man.Pose = EPalmPose::None;
            UE_LOG(LogTemp, Display, TEXT("PALM_LIFE goes to a chair %d t=%.1f"), Ped->GetRosterIndex(), Now);
            --Left;
            break;
        }
        if (bSeen && !GuestOf(Ped)) Man.NotBefore = Now + 6. + 6. * Man.Seed;
        if (!Guest || Left != Had || Man.bGuest || Behind < 15000.) continue;

        // He sits far behind the player, and here is no chair for him: up, so that PalmBeachWalk brings him along as it does with everybody.
        FVector Spot;
        if (!FreeSpot(Seats[Guest->Seat], *Ped, Spot, true)) continue;
        Ped->SetActorLocation(Spot, false, nullptr, ETeleportType::TeleportPhysics);
        Drop(*Ped);
        Free(*Ped, true);
        Man.NotBefore = Now + 10.;
        UE_LOG(LogTemp, Display, TEXT("PALM_LIFE left behind, gets up %d t=%.1f"), Ped->GetRosterIndex(), Now);
    }
}

// Guests on top of the people of the street, rather women: the street has too few. One at a time, and only when his looks are in memory.
bool UPalmLife::Invite(const FVector& At, const FVector& Ahead, bool bCovered, double Now)
{
    if (Invited >= Wanted() || Now < NextGuest) return false;
    if (!People.IsValid()) People = APalmPopulation::Find(GetWorld());
    if (!People.IsValid() || People->GetPedCount() < 4) return false;
    NextGuest = Now + (bCovered ? 0. : .5);

    const AGulfCharacter* const Roster = GetDefault<AGulfCharacter>();
    const int32 Total = Roster->GetPresetCount();
    if (Total < 60) return false;
    int32 Preset = INDEX_NONE, Wish = INDEX_NONE;
    for (int32 K = 0; K < 20 && Preset == INDEX_NONE; ++K)
    {
        const int32 Each = Invited % 4 == 3 || (Invited > 5 && Invited % 2 == 1) ? (Invited * 7 + K * 3 + 5) % 40 : 40 + (Invited * 7 + K * 3 + 2) % 20;
        const FGulfPreset* const Look = Roster->GetConfiguredPreset(Each);
        if (!Look || Look->Asset.IsNull()) continue;
        if (Look->Asset.IsValid()) Preset = Each;
        else if (Wish == INDEX_NONE) Wish = Each;
    }
    if (Preset == INDEX_NONE)
    {
        if (Wish != INDEX_NONE && (!Looks.IsValid() || Looks->HasLoadCompleted())) Looks = UAssetManager::GetStreamableManager().RequestAsyncLoad(Roster->GetConfiguredPreset(Wish)->Asset.ToSoftObjectPath());
        return false;
    }
    // One of the groups that stand somewhere, if there is a place left; else a chair.
    if (Standing(true) < (Invited + 1) * 6 / 10)
        if (FPlace* const Place = OpenPlace(bCovered); Place && (bCovered || Hidden(Place->At + FVector(0., 0., HalfBody))))
            if (APalmPed* const Ped = People->Invite(Preset, EPalmRole::Resident, Place->At + FVector(0., 0., HalfBody + 2.), Way(Place->Yaw)))
            {
                ++Invited;
                Looks.Reset();
                PalmCity::Did(TEXT("street guest"));
                FMan& Man = Meet(*Ped, true);
                Man.Carries = Man.Hash % 3 == 0 ? EPalmProp::Cup : EPalmProp::None;
                Enter(Man, *Place, true, Now);
                return true;
            }
    TArray<int32, TInlineAllocator<16>> Not;
    for (int32 Try = 0; Try < (bCovered ? 12 : 3); ++Try)
    {
        const int32 Which = BestSeat(At, Ahead, bCovered ? 450. : 1200., Reached, Not);
        if (Which == INDEX_NONE) return false;
        Not.Add(Which);
        FSeat& Seat = Seats[Which];
        if (!Check(Seat) || (bRains && !Seat.bRoof) || (!bCovered && !MayAppear(Seat))) continue;
        APalmPed* const Ped = People->Invite(Preset, EPalmRole::Resident, Seat.At + FVector(0., 0., HalfBody), Way(Seat.Yaw));
        if (!Ped) return false;
        ++Invited;
        Looks.Reset();
        PalmCity::Did(TEXT("cafe guest"));
        FMan& Man = Meet(*Ped, true);
        Man.Carries = EPalmProp::None;
        Put(*Ped, Which, Now);
        return true;
    }
    return false;
}

// Those who sit, come or get up; every frame, for they are few.
void UPalmLife::Keep(double Now)
{
    const bool bSteps = CVarSteps.GetValueOnGameThread() != 0;
    int32 MayRise = 2;
    for (int32 I = Guests.Num() - 1; I >= 0; --I)
    {
        FGuest& Guest = Guests[I];
        APalmPed* const Ped = Guest.Ped.Get();
        FSeat* const Seat = Seats.IsValidIndex(Guest.Seat) ? &Seats[Guest.Seat] : nullptr;
        const auto Gone = [this, I, Seat] { if (Seat) Seat->bTaken = false; Guests.RemoveAtSwap(I); };
        if (!Ped || !Seat) { Gone(); continue; }
        if (!Ped->IsAvailable())       // down: the ragdoll has him, and gives his legs back itself
        {
            Free(*Ped, false);
            Gone();
            continue;
        }
        const bool bUpset = Ped->FleeLeft > 0.f || Ped->bAsked || Ped->bFollowing || Ped->bChasing;
        FMan* const Man = ManOf(Ped);
        const FVector Before = Way(Seat->Yaw) * (Seat->TableZ > 1.f ? 14. : 32.);       // so far before the middle of the seat he stands up or sits down; a table leaves little room
        switch (Guest.Stage)
        {
        case EStage::Comes:
            if (bUpset || Ped->ReplyState != APalmPed::EReplyState::None || Now > Guest.Until || !Stands(*Seat))
            {
                Ped->bTaken = false;
                if (!bUpset && Ped->ReplyState == APalmPed::EReplyState::None) Ped->NextStop();
                if (Man) Man->NotBefore = Now + 25.;
                Gone();
                continue;
            }
            Ped->Phase = 0.f;
            Ped->Goal = Guest.To;
            if (FVector::DistSquared2D(Ped->GetActorLocation(), Guest.To) > FMath::Square(bSteps ? 68. : 80.)) break;
            Hold(*Ped);
            Guest.Stage = EStage::Sinks;
            Guest.Since = Now;
            Guest.From = Ped->GetActorLocation();
            Guest.To = Seat->At + FVector(0., 0., HalfBody);
            Guest.YawFrom = float(Ped->GetActorRotation().Yaw);
            Guest.YawTo = Guest.YawFrom + float(FMath::FindDeltaAngleDegrees(double(Guest.YawFrom), double(Seat->Yaw)));
            Guest.Steps = bSteps ? float(FMath::Clamp(FVector::Dist2D(Guest.From, Guest.To + Before) / 105., .3, 1.2)) : 0.f;
            Sit(Guest, Now);
            UE_LOG(LogTemp, Display, TEXT("PALM_LIFE sits down %d pose=%s t=%.1f"), Ped->GetRosterIndex(), PalmPose::Name(Guest.Pose), Now);
            break;

        case EStage::Sinks:
        {
            // He turns first and goes back into the chair with the last of it.
            if (bUpset)      // and up again
            {
                Guest.Stage = EStage::Rises;
                Guest.Since = Now;
                Swap(Guest.From, Guest.To);
                Guest.From = Ped->GetActorLocation();
                Guest.Steps = 0.f;
                Guest.YawFrom = Guest.YawTo = float(Ped->GetActorRotation().Yaw);
                break;
            }
            if (Guest.Steps > 0.f)       // his feet carry him to the front of it, and there he sits down
            {
                const FVector Front = Guest.To + Before;
                const double Took = Now - Guest.Since, V = FMath::Clamp(Took / Guest.Steps, 0., 1.), U = FMath::Clamp((Took - Guest.Steps) / .8, 0., 1.);
                Ped->GetCharacterMovement()->Velocity = V < 1. ? (Front - Guest.From) / Guest.Steps : FVector::ZeroVector;
                Ped->SetActorLocationAndRotation(V < 1. ? FMath::Lerp(Guest.From, Front, V) : FMath::Lerp(Front, Guest.To, Ease(U)), FRotator(0., FMath::Lerp(double(Guest.YawFrom), double(Guest.YawTo), Ease(V)), 0.), false, nullptr, ETeleportType::TeleportPhysics);
                if (U < 1.) break;
            }
            else
            {
                const double U = FMath::Clamp((Now - Guest.Since) / 1.05, 0., 1.);
                Ped->SetActorLocationAndRotation(FMath::Lerp(Guest.From, Guest.To, Ease(U)), FRotator(0., FMath::Lerp(double(Guest.YawFrom), double(Guest.YawTo), Ease(FMath::Min(1., U * 1.35))), 0.), false, nullptr, ETeleportType::TeleportPhysics);
                if (U < 1.) break;
            }
            Guest.Stage = EStage::Sits;
            Ped->Goal = Ped->LastPosition = Ped->GetActorLocation();
            break;
        }

        case EStage::Sits:
        {
            if (!bUpset && Ped->ReplyState == APalmPed::EReplyState::None) Ped->Phase = 1.e6f;
            const bool bGone = !Stands(*Seat), bWet = bRains && !Seat->bRoof;
            bool bLeaves = false;
            if (bWet) Guest.Until = FMath::Min(Guest.Until, Now + 2. + (Man ? Man->Seed : .5f) * 9.);
            if (Now > Guest.Until && !bUpset)
            {
                // It is time, but only for who has his own way and is near enough for somebody to see it.
                bLeaves = Man && (bWet || (!Man->bGuest && FVector::DistSquared(Ped->GetActorLocation(), Eyes) < FMath::Square(6000.))) && Ped->ReplyState == APalmPed::EReplyState::None;
                if (!bLeaves) Guest.Until = Now + 20.;
            }
            if ((!bUpset && !bGone && !bLeaves) || MayRise <= 0) break;
            --MayRise;
            FVector Spot;
            if (!FreeSpot(*Seat, *Ped, Spot, bUpset || bGone))
            {
                if (!bGone)      // no room to get up: he ducks where he is, rather than stand in a wall
                {
                    Guest.Until = Now + 20.;
                    if (!bUpset) break;
                    ++NoRoom;
                    Ped->FleeLeft = 0.f;
                    Ped->bFollowing = false;
                    UE_LOG(LogTemp, Display, TEXT("PALM_LIFE no room to get up for %d"), Ped->GetRosterIndex());
                    break;
                }
                Spot = Ped->GetActorLocation();
            }
            Guest.Stage = EStage::Rises;
            Guest.Since = Now;
            Guest.From = Ped->GetActorLocation();
            Guest.To = Spot;
            Guest.YawFrom = float(Ped->GetActorRotation().Yaw);
            const FVector Out = bUpset ? Ped->Goal - Guest.From : Spot - Guest.From;
            Guest.YawTo = Guest.YawFrom + (Out.IsNearlyZero(5.) ? 0.f : float(FMath::FindDeltaAngleDegrees(double(Guest.YawFrom), Out.Rotation().Yaw))) * (bUpset ? .7f : .4f);
            Guest.Steps = bSteps && !bUpset ? float(FMath::Clamp(FVector::Dist2D(Guest.From + Before, Guest.To) / 105., .3, 1.2)) : 0.f;
            UE_LOG(LogTemp, Display, TEXT("PALM_LIFE gets up %d why=%s t=%.1f"), Ped->GetRosterIndex(), Ped->FleeLeft > 0.f ? TEXT("fright") : bGone ? TEXT("the chair is gone") : bUpset ? TEXT("called") : bWet ? TEXT("rain") : TEXT("time"), Now);
            break;
        }

        case EStage::Rises:
        {
            if (Guest.Steps > 0.f && !bUpset)        // up, and then aside
            {
                const FVector Front = Guest.From + Before;
                const double Took = Now - Guest.Since, U = FMath::Clamp(Took / .7, 0., 1.), V = FMath::Clamp((Took - .6) / Guest.Steps, 0., 1.);
                Ped->GetCharacterMovement()->Velocity = V > 0. ? (Guest.To - Front) / Guest.Steps : FVector::ZeroVector;
                Ped->SetActorLocationAndRotation(V > 0. ? FMath::Lerp(Front, Guest.To, V) : FMath::Lerp(Guest.From, Front, Ease(U / .857)), FRotator(0., FMath::Lerp(double(Guest.YawFrom), double(Guest.YawTo), Ease(V)), 0.), false, nullptr, ETeleportType::TeleportPhysics);
                if (V < 1.) break;
            }
            else
            {
                if (Guest.Steps > 0.f)       // frightened on the way up
                {
                    Guest.Steps = 0.f;
                    Guest.Since = Now;
                    Guest.From = Ped->GetActorLocation();
                    Guest.YawFrom = float(Ped->GetActorRotation().Yaw);
                }
                const double Long = bUpset ? Ped->bScared ? .6 : .42 : .9, U = FMath::Clamp((Now - Guest.Since) / Long, 0., 1.);
                if (bSteps) Ped->GetCharacterMovement()->Velocity = U > .25 ? (Guest.To - Guest.From) / Long : FVector::ZeroVector;
                Ped->SetActorLocationAndRotation(FMath::Lerp(Guest.From, Guest.To, Ease(U)), FRotator(0., FMath::Lerp(double(Guest.YawFrom), double(Guest.YawTo), Ease(U)), 0.), false, nullptr, ETeleportType::TeleportPhysics);
                if (U < 1.) break;
            }
            if (Man) Man->NotBefore = Now + (bUpset ? 30. : 45.);
            if (Man && bUpset && Ped->bScared) { Man->Left = Guest.Seat; Man->LeftScene = 0; }        // when it is quiet he comes back
            Free(*Ped, true);
            Gone();
            break;
        }
        }
    }
}

// Those at one table have a word with each other.
void UPalmLife::Talk(double Now)
{
    if (Now < NextWord || Guests.Num() < 2) return;
    NextWord = Now + FMath::FRandRange(1.1f, 2.6f);
    const int32 First = FMath::RandHelper(Guests.Num());
    for (int32 N = 0; N < Guests.Num(); ++N)
    {
        const FGuest& One = Guests[(First + N) % Guests.Num()];
        APalmPed* const Ped = One.Ped.Get();
        if (!Ped || One.Stage != EStage::Sits || One.Pose == EPalmPose::SitRead || Ped->FleeLeft > 0.f || Ped->bScared || Ped->ReplyState != APalmPed::EReplyState::None || Ped->Motion.IsGesturing() ||
            FVector::DistSquared(Ped->GetActorLocation(), Eyes) > FMath::Square(4500.)) continue;
        const FVector Table = Before(Seats[One.Seat].At, Seats[One.Seat].Yaw);
        for (const FGuest& Other : Guests)
        {
            APalmPed* const Mate = Other.Ped.Get();
            if (!Mate || Mate == Ped || Other.Stage != EStage::Sits || Mate->bScared || Mate->Motion.IsGesturing() || FVector::DistSquared2D(Before(Seats[Other.Seat].At, Seats[Other.Seat].Yaw), Table) > FMath::Square(98.)) continue;
            Ped->Motion.Gesture(TEXT("Talk"));
            if (UPalmReact* const React = UPalmReact::Of(GetWorld()))
            {
                React->Notice(*Ped, Mate, FVector::ZeroVector, 4.6f);
                React->Notice(*Mate, Ped, FVector::ZeroVector, 5.2f);
            }
            return;
        }
    }
}

// What was decided goes to the bodies, and the things to their hands.
void UPalmLife::Show(double Now, bool bPoses)
{
    const UPalmFear* const Fear = bPoses && UPalmFear::IsOn() ? UPalmFear::Of(GetWorld()) : nullptr;
    const UPalmReact* const React = UPalmReact::Of(GetWorld());
    const bool bKeeps = bPoses && FPalmHeld::Keeps();
    for (FMan& Man : Men)
    {
        APalmPed* const Ped = Man.Ped.Get();
        if (!Ped) continue;
        // What he has in his hands: in use, or with him, or on the ground.
        const auto Hands = [&](EPalmPose Pose, bool bGesture, bool bAfraid)
        {
            FPalmHeld& Held = Man.Held;
            const FVector P = Ped->GetActorLocation();
            const EPalmProp Prop = Pose == EPalmPose::Push && Held.Has() == EPalmProp::Bag ? EPalmProp::Bag : PropOf(Pose, Man.Carries), Had = Held.Has();        // the door he opens with the bag in his hand
            const bool bUmbrella = Prop == EPalmProp::Umbrella || (Prop == EPalmProp::None && Had == EPalmProp::Umbrella);
            const bool bNear = FVector::DistSquared(P, Eyes) < FMath::Square(bUmbrella && FPalmHeld::HasCanopy() ? RoofsFrom / FMath::Min(1., Zoom) : PropsFrom);
            const bool bRight = Ped->IsAvailable();
            if (bKeeps && Held.IsShown() && !Held.IsDropped() && (!bRight || (Prop != Had && (bAfraid || (Ped->FleeLeft > 0.f && (!Fear || Ped->bScared))) && (!FPalmHeld::CanPutBy(Had) || !bAfraid || Fear->LetsGo(*Ped)))) && Held.Drop(*Ped))
            {
                if (Had == Man.Carries) { if (Fear && bRight && Had != EPalmProp::None) { Man.Lost = Had; Man.LostAt = Now; } Man.Carries = EPalmProp::None; }
                if (++Dropped < 60) UE_LOG(LogTemp, Display, TEXT("PALM_LIFE %d drops what he holds (%d) t=%.1f"), Ped->GetRosterIndex(), int32(Had), Now);
            }
            if (Prop != EPalmProp::None && bNear) Held.Give(Shop, *Ped, Prop, Prop == EPalmProp::Paper && Ped->bTaken ? 0 : int32((Man.Hash >> 9) & 1023));       // at a table they read the newspaper, in the street mostly a map
            const bool bUses = Prop != EPalmProp::None && Prop == Held.Has() && (Now > Man.ShownAt + (bKeeps && FPalmHeld::CanPutBy(Prop) ? .06 : .3) || (Prop == EPalmProp::Bag && Held.IsShown())) && !(bGesture && WantsBothHands(Prop));
            const bool bBy = bKeeps && !bUses && bRight && Held.IsShown() && !Held.IsDropped() && (FPalmHeld::CanPutBy(Held.Has()) || (Held.Has() == EPalmProp::Umbrella && !Held.IsRolled()));
            Held.Follow(*Ped, (bUses || bBy) && bNear && !Ped->IsHidden(), bBy);
        };
        const FGuest* const Guest = Ped->bTaken ? GuestOf(Ped) : nullptr;
        EPalmPose Pose = Guest ? (Guest->OnChair(Now) ? Guest->Pose : EPalmPose::None) : Man.Pose;
        const bool bTells = Pose == EPalmPose::Chat || Pose == EPalmPose::Point;
        if (!Guest && Pose != EPalmPose::Umbrella && Pose != EPalmPose::Push && Pose != EPalmPose::Lean && !PalmPose::Frights(Pose) && FVector::DistSquared(Ped->GetActorLocation(), Eyes) < FMath::Square(PropsFrom + 300.) && HasBag(Man)) Pose = EPalmPose::Carry;
        const bool bStepsAside = Fear && (Pose == EPalmPose::Coffee || Pose == EPalmPose::Carry) && !Ped->bScared && Ped->FleeLeft <= .71f;       // out of the way of a car, and on: the cup stays in his hand
        if (!bPoses || !Ped->IsAvailable() || (!Guest && Man.Job != EJob::Ducks && Ped->FleeLeft > 0.f && !bStepsAside)) Pose = EPalmPose::None;       // who ducks stays down at the next shot, until Mind lets him run
        EPalmPose Frightened = EPalmPose::None;
        float Rush = Fear && PalmPose::Frights(Pose) ? 1.8f : 1.f;
        const bool bAfraid = Fear && Ped->bScared && Ped->IsAvailable() && Fear->PoseOf(*Ped, Guest && (Guest->Stage == EStage::Sits || Guest->Stage == EStage::Sinks), Frightened, Rush);
        if (bAfraid) Pose = Frightened;
        // What lies on the ground he does without, until he is beside it again and it is quiet, or nobody looks.
        if (Man.Held.IsDropped() && PropOf(Pose, Man.Carries) == Man.Held.Has())
            if (const FVector P = Ped->GetActorLocation(); Now < Man.Held.DroppedAt() + 6. || (FVector::DistSquared2D(P, Man.Held.Lies()) > FMath::Square(150.) && FVector::DistSquared(P, Eyes) < FMath::Square(PropsFrom) && (InPicture(P) || FVector::DistSquared2D(P, Eyes) < FMath::Square(400.))))
                Pose = Pose == EPalmPose::SitTable || Pose == EPalmPose::SitRead ? EPalmPose::Sit : EPalmPose::None;
        if (Pose == EPalmPose::None && Man.Shown == EPalmPose::None)
        {
            if (Man.Held.IsShown()) Hands(Pose, false, bAfraid);
            continue;
        }
        UPalmMotionAnimInstance* const Its = Cast<UPalmMotionAnimInstance>(Ped->GetMesh()->GetAnimInstance());
        if (Pose != Man.Shown) { Man.Shown = Pose; Man.ShownAt = Now; }
        const bool bGesture = Ped->Motion.IsGesturing() && !bAfraid;
        if (Its)
        {
            FPalmPoseAsk& Ask = Its->Pose;
            Ask.Kind = Pose;
            Ask.Rush = Rush;
            Ask.bGesture = bGesture;
            Ask.bTells = bTells;
            Ask.Behind = Man.Behind / Man.Scale;
            Ask.Seed = Pose == EPalmPose::Photo && React && React->IsFilming(*Ped) ? 0.f : Man.Seed;       // up with it at once, for the car does not wait
            if (Guest && Seats.IsValidIndex(Guest->Seat))
            {
                Ask.SeatZ = Seats[Guest->Seat].Height / Man.Scale;
                Ask.TableZ = Seats[Guest->Seat].TableZ / Man.Scale;
            }
            if (Man.bAtOnce) { Ask.bAtOnce = true; Man.bAtOnce = false; }
        }
        Hands(Pose, bGesture, bAfraid);
    }
}

// How far he has to turn aside for something that stands in his way, a tree, a lamp post, a table that was thrown over: 0 for nothing, or for no way round it.
float UPalmLife::Around(const APalmPed& Ped, const FVector& Goes, double Ahead) const
{
    const FVector P = Ped.GetActorLocation() + FVector(0., 0., 8.), Right(-Goes.Y, Goes.X, 0.);
    FCollisionObjectQueryParams Things(ECC_WorldStatic);
    Things.AddObjectTypesToQuery(ECC_PhysicsBody);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmLifeAround), false, &Ped);
    const FCollisionShape Body = FCollisionShape::MakeCapsule(28.f, 52.f);
    FHitResult Hit;
    if (!GetWorld()->SweepSingleByObjectType(Hit, P, P + Goes * Ahead, FQuat::Identity, Things, Body, Query)) return 0.f;
    const double First = FVector::DotProduct(Hit.ImpactPoint - P, Right) > 0. ? -1. : 1.;       // on the side where there is less of it
    for (const double Side : {First, -First})
        for (const double Turned : {30., 56.})
        {
            const FVector To = P + Goes.RotateAngleAxis(Side * Turned, FVector::UpVector) * FMath::Min(Ahead, 125.);
            double Off = 1.e9;
            FHitResult Other;
            if (PalmBeachTraffic::OnCarriageway(To.X, To.Y, &Off) || Off < 25.) continue;
            if (!GetWorld()->SweepSingleByObjectType(Other, P, To, FQuat::Identity, Things, Body, Query)) return float(Side * Turned);
        }
    return 0.f;
}

// Switched off: everybody as he was.
void UPalmLife::Leave()
{
    StreetOver();
    for (FEntry& Entry : Entries)       // from now on nobody draws the doors shut
        for (FWing& Wing : Entry.Wings)
        {
            if (Wing.Open > 0.f) for (UStaticMeshComponent* const Part : {Wing.Wood.Get(), Wing.Pane.Get()}) if (Part) Part->SetWorldRotation(Wing.Shut);
            Wing.Open = 0.f;
            Wing.Until = 0.;
        }
    for (int32 I = Guests.Num() - 1; I >= 0; --I)
    {
        FGuest& Guest = Guests[I];
        APalmPed* const Ped = Guest.Ped.Get();
        const FMan* const Man = Ped ? ManOf(Ped) : nullptr;
        if (Seats.IsValidIndex(Guest.Seat))
        {
            FVector Spot;
            if (Ped && Guest.Stage != EStage::Comes && !(Man && Man->bGuest) && Ped->IsAvailable() && FreeSpot(Seats[Guest.Seat], *Ped, Spot, true)) Ped->SetActorLocation(Spot, false, nullptr, ETeleportType::TeleportPhysics);
            Seats[Guest.Seat].bTaken = false;
        }
        if (Ped) Free(*Ped, Ped->IsAvailable());
    }
    Guests.Reset();
    for (FMan& Man : Men)
    {
        Man.Held.Destroy();
        APalmPed* const Ped = Man.Ped.Get();
        if (!Ped) continue;
        if (UPalmMotionAnimInstance* const Its = Cast<UPalmMotionAnimInstance>(Ped->GetMesh()->GetAnimInstance())) Its->Pose.Kind = EPalmPose::None;
        if (Man.bGuest) { Ped->Destroy(); continue; }
        Ped->Pace = 1.f;
        if (Man.Scale == 1.f) continue;
        if (Ped->IsAvailable()) Ped->GetMesh()->SetRelativeScale3D(FVector::OneVector);
        else Down.AddUnique(Ped);       // Mend does it
    }
    Men.Reset();
    Invited = Waiters = 0;
    UE_LOG(LogTemp, Display, TEXT("PALM_LIFE off"));
}

void UPalmLife::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!PalmBeachWalk::Active()) return;
    Mend();
    if (!CVarLife.GetValueOnGameThread())
    {
        if (bAwake) Leave();
        bAwake = false;
        return;
    }
    bAwake = true;
    const uint64 Began = FPlatformTime::Cycles64();
    const bool bCovered = UPalmMapStage::Cover(World) >= 1.f;
    LookForSeats(bCovered ? .006 : .0003);
    const APlayerController* const PC = World->GetFirstPlayerController();
    const APawn* const Him = PC ? PC->GetPawn() : nullptr;
    if (!Him) return;
    const double Now = World->GetTimeSeconds();
    const FVector GazeWas = Gaze;
    const double EdgeWas = GazeEdge;
    Eyes = Him->GetActorLocation();
    FRotator Looking = PC->GetControlRotation();
    float Fov = 80.f;
    const bool bLens = PalmBeachWalk::View(*PC, Eyes, Looking, Fov);
    static const IConsoleVariable* const Night = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.Life.Night"));
    Gaze = Looking.Vector().GetSafeNormal2D();
    GazeEdge = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(double(Fov), 5., 150.) * .5));
    static const IConsoleVariable* const Before = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.Life.Front"));
    if (Watch.Jumps(*PC, DeltaSeconds) && Before && Before->GetInt() != 0)
    {
        LensFrames = 2;
        LastEyes = EyesWas;
        LastGaze = GazeWas;
        LastEdge = EdgeWas;
    }
    bNewLens = LensFrames > 0;
    if (bNewLens) --LensFrames;
    // The next camera of a film may stand 20 m from the last; a fast car goes some metres in a long frame.
    const double Jump = CVarOffStage.GetValueOnGameThread() != 0 ? 2000. + PalmBeachWalk::Going(*Him).Size() * DeltaSeconds : 3000.;
    if (FVector::DistSquared(Eyes, EyesWas) > FMath::Square(Jump) && Night && Night->GetInt() > 0)
    {
        CutFrames = 2;       // with a camera that films the first of them is before its picture, else it is one frame late
        PalmCity::Did(TEXT("street after a cut"));
    }
    if (FVector::DistSquared(Eyes, EyesWas) > FMath::Square(150. + 2. * PalmBeachWalk::Going(*Him).Size() * DeltaSeconds)) LensAt = Now;
    EyesWas = Eyes;
    if (FVector::DistSquared(Eyes, StillAt) > FMath::Square(160.) || FVector::DotProduct(Gaze, StillGaze) < .97) { StillAt = Eyes; StillGaze = Gaze; StillSince = Now; }
    bCut = CutFrames > 0;
    if (bCut) --CutFrames;
    const bool bPoses = CVarPose.GetValueOnGameThread() != 0;
    if (!bShopTried)       // without the shapes their hands stay empty, and that is all
    {
        bShopTried = true;
        if (!Shop.Open(*this, Kept)) UE_LOG(LogTemp, Warning, TEXT("PALM_LIFE the engine's plain shapes are not there: nobody holds anything"));
    }
    else if (!bShopDone) bShopDone = Shop.Finish(*this, Kept);

    if (const bool bNow = CVarHeights.GetValueOnGameThread() != 0; bNow != bHeights)
    {
        bHeights = bNow;
        for (FMan& Man : Men) Measure(Man);
    }
    const bool bSeats = bPoses && CVarSeats.GetValueOnGameThread() != 0;
    const FVector At = Him->GetActorLocation(), Speed = PalmBeachWalk::Going(*Him);
    FVector Ahead = At + (Speed.SizeSquared2D() > FMath::Square(600.) ? (Speed * 6.).GetClampedToMaxSize2D(14000.) : PC->GetControlRotation().Vector().GetSafeNormal2D() * 1500.);
    const double Beside = FVector::DistSquared2D(Eyes, At);
    if (bLens && Night && Night->GetInt() > 0 && Beside > FMath::Square(1500.) && Beside < FMath::Square(12000.))        // a camera beside him: they are wanted before it
    {
        Ahead = Eyes + Looking.Vector().GetSafeNormal2D() * 2500.;
        Ahead.Z = At.Z;
    }
    Soon = Ahead;
    if (Now >= NextRound && !bCovered)
    {
        NextRound = Now + 1.;
        ++Rounds;
        for (const FMan& Man : Men)
            if (const APalmPed* const Ped = Man.Ped.Get(); Ped && !Ped->IsHidden())
            {
                const double Off = FVector::DistSquared2D(Ped->GetActorLocation(), At);
                RoundHim[0] += Off < FMath::Square(1500.);
                RoundHim[1] += Off < FMath::Square(2500.);
                RoundHim[2] += Off < FMath::Square(4000.);
            }
    }
    Weigh(Now);
    const int32 Want = bSeats ? Wanted() : 0;
    Thin(Want);
    if (Now >= NextThought || bCovered || bCut || bNewLens)
    {
        NextThought = Now + .0625;
        if (bCovered || Quarter == 3) MeetAll();
        Alone(Now);
        if (bPoses) Street(At, Ahead, bCovered, Now);
        else StreetOver();
    }
    if (!bSeats)
    {
        for (FGuest& Each : Guests)
        {
            if (Each.Stage != EStage::Sits) continue;       // the others first finish what they do
            if (APalmPed* const Ped = Each.Ped.Get())
            {
                FVector Spot;
                if (Ped->IsAvailable() && FreeSpot(Seats[Each.Seat], *Ped, Spot, true)) Ped->SetActorLocation(Spot, false, nullptr, ETeleportType::TeleportPhysics);
                Free(*Ped, Ped->IsAvailable());
            }
            Seats[Each.Seat].bTaken = false;
            Each.Ped.Reset();
        }
        Guests.RemoveAllSwap([](const FGuest& Each) { return !Each.Ped.IsValid(); });
    }
    else if ((Now >= NextSeat || bCovered || bCut || bNewLens) && Levels.IsEmpty() && Seats.Num() && Men.Num())
    {
        NextSeat = Now + .5;
        const bool bShots = !bCovered && UPalmFear::IsOn() && PalmCity::QuietFor(this) < 12. && FVector::DistSquared2D(PalmCity::Now(this).BangWhere, Ahead) < FMath::Square(7000.);       // nobody sits down there now
        if (!bShots && (bCut || bNewLens || !Invite(At, Ahead, bCovered, Now))) Fill(At, Ahead, bCovered, Now);
    }
    Keep(Now);
    Swing(Now, DeltaSeconds);
    Talk(Now);
    Show(Now, bPoses);
    Roll(Now, DeltaSeconds);

    const uint64 Took = FPlatformTime::Cycles64() - Began;
    if (bCovered) return;
    Cycles += Took;
    MostCycles = FMath::Max(MostCycles, Took);
    ++Frames;
}

// ---- For tests and films.

void UPalmLife::Report()
{
    int32 Sitting = 0, Near = 0, Holding = 0, Poses = 0, Benches = 0, Bad = 0, Own = 0;
    for (const FGuest& Each : Guests)
    {
        if (Each.Stage == EStage::Sits) ++Sitting;
        if (Each.Ped.IsValid() && FVector::DistSquared(Each.Ped->GetActorLocation(), Eyes) < FMath::Square(4000.)) ++Near;
    }
    for (const FMan& Each : Men) { Holding += Each.Held.IsShown(); Poses += Each.Shown != EPalmPose::None; Own += Each.Scale != 1.f; }
    for (const FSeat& Each : Seats) { Benches += Each.bBench; Bad += Each.Known == 2; }
    UE_LOG(LogTemp, Display, TEXT("PALM_LIFE report seats=%d (benches %d, no use %d) people=%d guests=%d sitting=%d within_40m=%d invited=%d poses=%d hold_something=%d own_height=%d no_room=%d ms=%.3f most_ms=%.3f frames=%d"),
        Seats.Num(), Benches, Bad, Men.Num(), Guests.Num(), Sitting, Near, Invited, Poses, Holding, Own, NoRoom, Frames ? FPlatformTime::ToMilliseconds64(Cycles) / Frames : 0., FPlatformTime::ToMilliseconds64(MostCycles), Frames);
    const double Counted = FMath::Max(Rounds, 1);
    UE_LOG(LogTemp, Display, TEXT("PALM_LIFE round the player since the last report, on average: within_15m=%.1f within_25m=%.1f within_40m=%.1f looks=%d"), RoundHim[0] / Counted, RoundHim[1] / Counted, RoundHim[2] / Counted, Rounds);
    Rounds = RoundHim[0] = RoundHim[1] = RoundHim[2] = 0;
    Cycles = MostCycles = 0;
    Frames = 0;
    ReportStreet();
}

void UPalmLife::Film(const FString& What)
{
    UWorld* const World = GetWorld();
    APlayerController* const PC = World->GetFirstPlayerController();
    if (!PC || !PC->GetPawn()) return;
    if (const bool bGroup = What == TEXT("group"); bGroup || What == TEXT("cross"))       // past the camera that stands there already, whoever put it there
    {
        if (!(bGroup ? StageGroup(World->GetTimeSeconds()) : StageCross(World->GetTimeSeconds()))) UE_LOG(LogTemp, Display, TEXT("PALM_LIFE film %s: nobody"), *What);
        return;
    }
    if (What == TEXT("crowd"))      // the picture there is, as after a cut: tables, a group, some who walk
    {
        LensFrames = 2;
        LastEyes = Eyes;
        LastGaze = Gaze;
        LastEdge = GazeEdge;
        PalmBeachWalk::FillAgain();
        return;
    }
    if (Camera.IsValid()) { if (PC->GetViewTarget() == Camera.Get()) PC->SetViewTarget(PC->GetPawn()); Camera->Destroy(); }
    Camera.Reset();
    Subject.Reset();
    if (What == TEXT("off")) return;
    const double Now = World->GetTimeSeconds();
    const FVector Here = PC->GetPawn()->GetActorLocation();
    const bool bBench = What == TEXT("bench"), bTable = What == TEXT("cafe");
    TArray<const APalmPed*, TInlineAllocator<8>> Who;
    bFilmGoes = false;
    FilmFrom.Reset();
    if (FilmStreet(What, Who, Now)) {}
    else if (bTable || bBench)
    {
        const auto Table = [this, &Here, bBench]
        {
            int32 Best = INDEX_NONE;
            double Score = 1.e12;
            for (int32 I = 0; I < Guests.Num(); ++I)
            {
                if (Guests[I].Stage != EStage::Sits || Seats[Guests[I].Seat].bBench != bBench) continue;
                const double Each = FVector::Dist2D(Seats[Guests[I].Seat].At, Here) - 2500. * FMath::Min(Mates(Guests[I].Seat), 2);
                if (Each < Score && FVector::DistSquared2D(Seats[Guests[I].Seat].At, Here) < FMath::Square(12000.)) { Score = Each; Best = I; }
            }
            return Best;
        };
        int32 Best = Table();
        if (Best == INDEX_NONE || (bTable && Mates(Guests[Best].Seat) == 0))
        {
            // Nobody there: some of those who are free sit down now, whoever may see it.
            TArray<int32, TInlineAllocator<16>> Not;
            int32 Came = 0;
            FVector Near = Here;
            for (FMan& Man : Men)
            {
                APalmPed* const Ped = Man.Ped.Get();
                if (Came >= (bBench ? 2 : 3)) break;
                if (!Ped || Man.bServes || !Ped->IsAvailable() || Ped->IsOfficer() || Ped->bAsked || Ped->IsTaken() || Ped->GetRole() == EPalmRole::Musician || Ped->GetRole() == EPalmRole::Vendor) continue;
                for (int32 Try = 0; Try < 40; ++Try)
                {
                    const int32 Which = BestSeat(Near, Near, 0., Reached, Not, bBench ? 1 : 0);
                    if (Which == INDEX_NONE) break;
                    Not.Add(Which);
                    if (!Check(Seats[Which]) || (!bBench && Seats[Which].TableZ < 50.f)) continue;
                    Put(*Ped, Which, Now);
                    Near = Seats[Which].At;
                    ++Came;
                    break;
                }
            }
            Best = Table();
        }
        if (Best != INDEX_NONE)
        {
            const FVector Middle = Before(Seats[Guests[Best].Seat].At, Seats[Guests[Best].Seat].Yaw);
            for (const FGuest& Each : Guests)
                if (Each.Ped.IsValid() && Each.Stage == EStage::Sits && FVector::DistSquared2D(Before(Seats[Each.Seat].At, Seats[Each.Seat].Yaw), Middle) < FMath::Square(98.)) Who.Add(Each.Ped.Get());
        }
    }
    else
    {
        const auto Is = [&What](EPalmPose Pose)
        {
            return What == TEXT("guitar") ? Pose == EPalmPose::Guitar : What == TEXT("coffee") ? Pose == EPalmPose::Coffee : What == TEXT("tray") ? Pose == EPalmPose::Tray : What == TEXT("read") ? Pose == EPalmPose::Read || Pose == EPalmPose::SitRead :
                What == TEXT("stand") && (Pose == EPalmPose::Read || Pose == EPalmPose::Photo || Pose == EPalmPose::Crossed || Pose == EPalmPose::Hips);
        };
        const FMan* Best = nullptr;
        for (const FMan& Man : Men)
            if (Man.Ped.IsValid() && Is(Man.Shown) && (!Best || FVector::DistSquared(Man.Ped->GetActorLocation(), Here) < FVector::DistSquared(Best->Ped->GetActorLocation(), Here))) Best = &Man;
        if (!Best && (What == TEXT("stand") || What == TEXT("read") || What == TEXT("coffee")))
        {
            // Nobody just now: the nearest who walks does it.
            FMan* Near = nullptr;
            for (FMan& Man : Men)
                if (Man.Ped.IsValid() && Man.Ped->MayAsk() && !Man.bGuest && (What == TEXT("coffee") || !HasBag(Man)) && (!Near || FVector::DistSquared(Man.Ped->GetActorLocation(), Here) < FVector::DistSquared(Near->Ped->GetActorLocation(), Here))) Near = &Man;
            if (Near && What == TEXT("coffee")) Near->Carries = EPalmProp::Cup;
            else if (Near)
            {
                Near->Ped->GetCharacterMovement()->StopMovementImmediately();
                Near->Ped->Phase = 16.f;
                Near->Ped->FacesFor = 0.f;
                Near->Leg = Near->Ped->Leg;
                Near->Pose = What == TEXT("read") ? EPalmPose::Read : EPalmPose::Photo;
            }
            Best = Near;
        }
        if (Best) { Who.Add(Best->Ped.Get()); Subject = Best->Ped; }
    }
    if (Who.IsEmpty())
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_LIFE film %s: nobody"), *What);
        return;
    }

    // Round them, where most faces are seen and nothing stands between.
    FVector Middle = FVector::ZeroVector;
    for (const APalmPed* const Each : Who) Middle += Each->GetActorLocation() / Who.Num();
    const bool bSit = Who[0]->bSits;
    Middle.Z += bSit ? 8. : 38.;
    const double Far = bSit ? 400. + 40. * Who.Num() : 340. + 45. * (Who.Num() - 1);
    FVector From = Middle + FVector(Far, 0., 20.);
    double Best = -1.e6;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmLifeFilm), false);
    for (const APalmPed* const Each : Who) Query.AddIgnoredActor(Each);
    for (int32 I = 0; I < 16; ++I)
    {
        const FVector Side = Way(I * 22.5), Spot = Middle + Side * Far + FVector(0., 0., bSit ? 34. : 18.);
        double Score = 0.;
        for (const APalmPed* const Each : Who)
        {
            const FVector Face = Each->GetActorLocation() + FVector(0., 0., bSit ? 32. : 66.);
            const double Shows = FVector::DotProduct(Each->GetActorForwardVector(), Side) + (bFilmGoes && I % 2 ? .04 : 0.);
            Score += (Shows > .93 ? .75 : Shows) * (Each == Who[0] && What == TEXT("busker") ? 4. : 1.) / Who.Num();       // a little from the side rather than straight on
            if (World->LineTraceTestByChannel(Spot, Face, ECC_Visibility, Query)) Score -= 3. / Who.Num();
        }
        if (World->OverlapAnyTestByObjectType(Spot, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(30.f), Query)) Score -= 4.;
        if (Score > Best) { Best = Score; From = Spot; }
    }
    if (FilmFrom.IsSet()) From = FilmFrom.GetValue();
    ACameraActor* const Made = World->SpawnActor<ACameraActor>(From, (Middle - From).Rotation());
    if (!Made) return;
    Made->GetCameraComponent()->SetFieldOfView(bSit ? 46.f : 42.f);
    Made->GetCameraComponent()->bConstrainAspectRatio = false;
    PC->SetViewTarget(Made);
    Camera = Made;
    FilmAt = Middle;
    FilmBegan = Now;
    UE_LOG(LogTemp, Display, TEXT("PALM_LIFE film %s: %d of them, score %.2f, at=(%.0f,%.0f,%.0f) yaw=%.0f"), *What, Who.Num(), Best, From.X, From.Y, From.Z, (Middle - From).Rotation().Yaw);
}

// Slowly nearer; after somebody who walks it turns.
void UPalmLife::Roll(double Now, float DeltaSeconds)
{
    ACameraActor* const Made = Camera.Get();
    if (!Made) return;
    if (const APalmPed* const Ped = Subject.Get()) FilmAt = FMath::VInterpTo(FilmAt, Ped->GetActorLocation() + FVector(0., 0., Ped->bSits ? 8. : 38.), DeltaSeconds, 5.f);
    const FVector P = Made->GetActorLocation(), To = FilmAt - P;
    if (const APalmPed* const Ped = bFilmGoes ? Subject.Get() : nullptr)       // it goes along with him
    {
        const FVector Goes = P + Ped->GetVelocity().GetSafeNormal2D() * (FMath::Min(Ped->GetVelocity().Size2D(), 270.) * DeltaSeconds);
        Made->SetActorLocationAndRotation(Goes, (FilmAt - Goes).Rotation());
        return;
    }
    const double Pushes = 9. * FMath::SmoothStep(0., 1.5, Now - FilmBegan);
    Made->SetActorLocationAndRotation(To.Size() > 240. ? P + To.GetSafeNormal2D() * (Pushes * DeltaSeconds) : P, To.Rotation());
}

static FAutoConsoleCommandWithWorldAndArgs GPalmLifeReport(TEXT("palm.Life.Report"), TEXT("One line: chairs, who sits, who holds something, and what it has cost a frame since the last report."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) { if (UPalmLife* const Life = UPalmLife::Of(World)) Life->Report(); }));
static FAutoConsoleCommandWithWorldAndArgs GPalmLifeWall(TEXT("palm.Life.Wall"), TEXT("palm.Life.Wall <x> <y>: for a film, at the wall nearest to there two lean, others stand before them, a radio is on the ground; for three minutes."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        UPalmLife* const Life = UPalmLife::Of(World);
        const APlayerController* const PC = World ? World->GetFirstPlayerController() : nullptr;
        if (Life && PC && PC->GetPawn() && Args.Num() > 1) Life->Hang(FVector(FCString::Atod(*Args[0]), FCString::Atod(*Args[1]), PC->GetPawn()->GetActorLocation().Z - 94.));
    }));
static FAutoConsoleCommandWithWorldAndArgs GPalmLifeFilm(TEXT("palm.Life.Film"), TEXT("palm.Life.Film cafe|bench|read|guitar|coffee|stand|tray|door|talk|busker|wall|pair|jog|bag|duck|enter: a camera before the nearest who do that. group|cross: some come past the camera there is, or over the road before it. crowd: whoever is missing in its picture comes into it at once. Without a word, or off: his own camera again."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        UPalmLife* const Life = UPalmLife::Of(World);
        if (Life) Life->Film(Args.Num() ? Args[0].ToLower() : FString(TEXT("off")));
    }));
