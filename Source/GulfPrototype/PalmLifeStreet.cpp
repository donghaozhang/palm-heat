#include "PalmLife.h"
#include "PalmAction.h"
#include "PalmCityState.h"
#include "PalmFear.h"
#include "PalmMap.h"
#include "PalmMapBeachTraffic.h"
#include "PalmMapBeachWk.h"
#include "PalmMotion.h"
#include "PalmPed.h"
#include "PalmReact.h"
#include "PalmTiny.h"

#include "Algo/Count.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

// The second half of UPalmLife: those who do not sit. Groups before the doors and on the pavement, the musician and who listens to him, couples, people who jog,
// who let each other by, who mind the rain and who duck after a bang. All of them come out of the people of the street and the guests; a place is only taken
// while nobody sees it, or by somebody who walks there.

namespace
{
TAutoConsoleVariable<int32> CVarNight(TEXT("palm.Life.Night"), 16, TEXT("How many more guests there are after dark, on top of palm.Life.Extra; half as many in the evening, and fewer while the frames come late. 0 = the same at all hours."));
TAutoConsoleVariable<int32> CVarByDay(TEXT("palm.Life.Day"), 4, TEXT("How many more guests there are by day, on top of palm.Life.Extra; they give way to those of palm.Life.Night as it gets dark. 0 = as before."));
TAutoConsoleVariable<int32> CVarDoors(TEXT("palm.Life.Doors"), 1, TEXT("1 = small groups stand and talk before the doors of the hotels and on the pavement. 0 = none."));
TAutoConsoleVariable<int32> CVarBusker(TEXT("palm.Life.Busker"), 1, TEXT("1 = one of the musicians plays where the player is, and people stop to listen. 0 = they stand at their old places."));
TAutoConsoleVariable<int32> CVarWalls(TEXT("palm.Life.Walls"), 1, TEXT("1 = while it is dry some hang about at a wall with a radio on the ground: two lean on it, one of them with a foot up, the others stand before them and move to the music. 0 = nobody does, as before."));
TAutoConsoleVariable<int32> CVarFront(TEXT("palm.Life.Front"), 1, TEXT("1 = two or three stand and talk some metres before the lens, beside what it looks at: after a cut from the first frame on, and where a picture stands still some of those who walk by stop there. Another film camera counts as a cut, be it a few steps from the last: the tables near its lens are taken first. Nobody within 40 m is fetched for something that goes on farther off. 0 = they stand anywhere about, as before."));
TAutoConsoleVariable<int32> CVarOvertake(TEXT("palm.Life.Overtake"), 1, TEXT("1 = who walks faster than those before him goes past all of them on the side where there is room, and slowly behind them while there is none; and only who is dressed for it jogs. 0 = he walks into their backs, as before."));
TAutoConsoleVariable<int32> CVarResume(TEXT("palm.Life.Resume"), 1, TEXT("1 = after a scare a group keeps its place for a while: the open case stays where it was, the musician comes back to it and plays on, and those who stood there come back, too. 0 = such a group is gone at once, as before."));
TAutoConsoleVariable<int32> CVarWalks(TEXT("palm.Life.Walks"), 1, TEXT("1 = some walk in pairs, some jog by day, and those who meet let each other by. 0 = everybody for himself, straight on."));
TAutoConsoleVariable<int32> CVarStances(TEXT("palm.Life.Stances"), 2, TEXT("1 = who stands and talks has his hands in his pockets, one on the hip or his arms crossed, and changes that now and then. 0 = most let both arms hang. 2 = as 1, and of those who listen to a musician no two beside each other stand alike."));
TAutoConsoleVariable<float> CVarLantern(TEXT("palm.Life.Lantern"), 1.f, TEXT("After dark a small lantern stands before the musician who plays: how bright, 1 is the usual. One light without a shadow for the whole city. 0 = none."));
TAutoConsoleVariable<int32> CVarMind(TEXT("palm.Life.Mind"), 1, TEXT("1 = in the rain people leave the open tables, hurry or have an umbrella; after a bang some duck first; who comes to look takes pictures. 0 = none of that."));
TAutoConsoleVariable<int32> CVarUmbrellas(TEXT("palm.Life.Umbrellas"), 7, TEXT("How many of ten people have an umbrella with them when it rains; the others hurry. 4 = as before."));
TAutoConsoleVariable<int32> CVarRound(TEXT("palm.Life.Round"), 1, TEXT("1 = who walks sees a tree, a lamp post or somebody who stands there in his way and goes round it. 0 = he walks against it and turns back after a while, as before."));
TAutoConsoleVariable<int32> CVarCheap(TEXT("palm.Life.Detail"), 1, TEXT("1 = people more than 38 m away throw no shadow and are drawn from their coarse models. 0 = all alike."));

constexpr double Waist = 94.;           // of somebody who stands, above the floor
constexpr double Leaves = 11500.;       // a group so far away breaks up once nobody sees it
constexpr int32 MostScenes = 6, MostPairs = 5;

FVector Toward(double Yaw) { return FRotator(0., Yaw, 0.).Vector(); }
FVector Aside(const FVector& Way) { return FVector(-Way.Y, Way.X, 0.); }       // to the right of it
FVector FromRoad(const FVector& P, const FVector& Way)       // the side of a pavement on which the houses are
{
    double Right = 1.e9, Left = 1.e9;
    const FVector Side = Aside(Way);
    PalmBeachTraffic::OnCarriageway(P.X + Side.X * 160., P.Y + Side.Y * 160., &Right);
    PalmBeachTraffic::OnCarriageway(P.X - Side.X * 160., P.Y - Side.Y * 160., &Left);
    return Right > Left ? Side : -Side;
}
bool IsEvening(const UObject* Of)
{
    const FPalmCityState& City = PalmCity::Now(Of);
    return City.bWeather ? City.Hour >= 17.f || City.Hour < 6.f : UPalmMapStage::NightShown(Of);
}
bool IsUpset(const APalmPed& Ped, float FleeLeft, bool bElse) { return FleeLeft > 0.f || Ped.IsAsked() || bElse; }
}

// ---- What everything here goes by.

bool UPalmLife::IsWantedHere(const FVector& Where, const FVector& For) const
{
    return CVarFront.GetValueOnGameThread() != 0 && FVector::DistSquared2D(Where, Eyes) < FMath::Square(4000.) && FVector::DistSquared2D(For, Eyes) > FMath::Square(4000.);
}

bool UPalmLife::Hidden(const FVector& Body) const
{
    return FVector::DistSquared(Body, Eyes) > FMath::Square(Blind) || !PalmBeachWalk::InSight(GetWorld(), Body);
}

int32 UPalmLife::Wanted() const
{
    static const IConsoleVariable* const Extra = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.Life.Extra"));
    const int32 Always = Extra ? FMath::Clamp(Extra->GetInt(), 0, 16) : 0, More = FMath::Clamp(CVarNight.GetValueOnGameThread(), 0, 20);
    if (Always == 0 || More == 0) return Always;
    const float Share = FMath::Max(PalmCity::Dark(this), IsEvening(this) ? .5f : 0.f), Day = float(FMath::Clamp(CVarByDay.GetValueOnGameThread(), 0, 12));
    return Always + FMath::RoundToInt(FMath::Max(More * Share, Day) * Room);
}

void UPalmLife::Weigh(double Now)
{
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const APlayerCameraManager* const Lens = PC ? PC->PlayerCameraManager.Get() : nullptr;
    const double Angle = Lens ? Lens->GetFOVAngle() : 80.;
    Zoom = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Angle, 5., 120.) * .5)) / .84;        // 1 for the usual picture of 80 degrees
    const FPalmCityState& City = PalmCity::Now(this);
    // So far off somebody is twenty dots high. Not with a sight or a long lens, and not in a film.
    Blind = CVarNight.GetValueOnGameThread() > 0 && Angle > 50. && !City.bFilmed ? FMath::Lerp(12000., 10000., double(PalmCity::Dark(this))) : 1.e9;
    if (Now < NextRoom) return;
    NextRoom = Now + .5;
    if (City.Late > .35f) Room = FMath::Max(.5f, Room - .05f);
    else if (City.Late < .1f) Room = FMath::Min(1.f, Room + .015f);
}

bool UPalmLife::Roofed(const FVector& Floor) const
{
    return GetWorld()->LineTraceTestByObjectType(Floor + FVector(0., 0., 195.), Floor + FVector(0., 0., 1500.), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PalmLifeRoof), false));
}

// Room for one who stands there, off the road; Floor: how high the ground should be.
bool UPalmLife::Standable(const FVector& At, double Floor, FVector& Out, bool bPeopleToo, double Kerb) const
{
    double Off = 1.e9;
    if (PalmBeachTraffic::OnCarriageway(At.X, At.Y, &Off) || Off < Kerb) return false;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmLifeStand), false);
    FHitResult Hit;
    if (!GetWorld()->LineTraceSingleByObjectType(Hit, FVector(At.X, At.Y, Floor + 90.), FVector(At.X, At.Y, Floor - 60.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)) return false;
    if (Hit.bStartPenetrating || FMath::Abs(Hit.ImpactPoint.Z - Floor) > 30. || Hit.ImpactNormal.Z < .94) return false;
    Out = Hit.ImpactPoint;
    const FVector Middle = Out + FVector(0., 0., Waist + 1.);
    const FCollisionShape Shape = FCollisionShape::MakeCapsule(31.f, 87.f);
    return bPeopleToo ? !GetWorld()->OverlapBlockingTestByChannel(Middle, FQuat::Identity, ECC_Pawn, Shape, Query)
                      : !GetWorld()->OverlapAnyTestByObjectType(Middle, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), Shape, Query);
}

// Nothing to do but walk to and fro.
bool UPalmLife::IsIdle(const FMan& Man, double Now) const
{
    const APalmPed* const Ped = Man.Ped.Get();
    if (!Ped || Man.Job != EJob::None || Man.bServes || Now < Man.NotBefore || !Ped->MayAsk()) return false;
    return !Guests.ContainsByPredicate([Ped](const FGuest& Each) { return Each.Ped.Get() == Ped; }) && !Pairs.ContainsByPredicate([Ped](const FPair& Each) { return Each.Leads.Get() == Ped; });
}

int32 UPalmLife::Standing(bool bGuests) const
{
    int32 Out = 0;
    for (const FMan& Each : Men) if (Each.bGuest == bGuests && (Each.Job == EJob::Comes || Each.Job == EJob::Stands) && Each.Ped.IsValid() && Each.Ped->GetRole() != EPalmRole::Musician) ++Out;
    return Out;
}

// ---- The doors.

void UPalmLife::AddDoor(UStaticMeshComponent& Part)
{
    if (Part.GetComponentTransform().GetUnitAxis(EAxis::Z).Z > .97) Doors.AddDefaulted_GetRef().Of = &Part;
}

// Once for each door, when a group wants to stand there: which side is the street, and is the way out free.
bool UPalmLife::Check(FDoor& Door) const
{
    if (Door.Known) return Door.Known == 1;
    Door.Known = 2;
    const UStaticMeshComponent* const Part = Door.Of.Get();
    if (!Part || !Part->GetStaticMesh()) return false;
    const FVector Size = Part->GetStaticMesh()->GetBoundingBox().GetSize();
    FVector Out = Part->GetComponentTransform().TransformVectorNoScale(Size.X < Size.Y ? FVector::XAxisVector : FVector::YAxisVector).GetSafeNormal2D();
    FVector Middle = Part->Bounds.Origin, Street, Way;
    Middle.Z -= Part->Bounds.BoxExtent.Z;
    if (Out.IsNearlyZero() || !PalmBeachWalk::StripNear(Middle, 2600., Street, Way)) return false;
    const FVector To = (Street - Middle).GetSafeNormal2D();
    if (FVector::DotProduct(To, Out) < 0.) Out = -Out;
    if (FVector::DotProduct(To, Out) < .5) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmLifeDoor), false);
    Query.AddIgnoredComponent(Part);
    if (GetWorld()->LineTraceTestByObjectType(Middle + Out * 70. + FVector(0., 0., 125.), Middle + Out * 340. + FVector(0., 0., 125.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)) return false;
    Door.At = Middle;
    Door.Out = Out;
    Door.Known = 1;
    return true;
}

// ---- Those who stand.

void UPalmLife::Plant(APalmPed& Ped, float Yaw)
{
    Ped.bTaken = true;
    Ped.ConsumeMovementInputVector();
    Ped.Phase = 1.e6f;
    Ped.Swerve = 0.f;
    Ped.Goal = Ped.LastPosition = Ped.GetActorLocation();
    Ped.Faces = Ped.Goal + Toward(Yaw) * 400.;
    Ped.FacesFor = 2.f;
    UCharacterMovementComponent* const Move = Ped.GetCharacterMovement();
    Move->StopMovementImmediately();
    Move->StopActiveMovement();
    Move->SetComponentTickEnabled(false);
}

void UPalmLife::Enter(FMan& Man, FPlace& Place, bool bAtOnce, double Now)
{
    APalmPed& Ped = *Man.Ped;
    Place.Ped = &Ped;
    Man.LeftScene = 0;
    Man.Pose = EPalmPose::None;
    Ped.bTaken = true;
    ++Joined;
    if (bAtOnce)
    {
        Ped.SetActorLocationAndRotation(Place.At + FVector(0., 0., Waist), FRotator(0., Place.Yaw, 0.), false, nullptr, ETeleportType::TeleportPhysics);
        Plant(Ped, Place.Yaw);
        Man.Job = EJob::Stands;
        return;
    }
    Man.Job = EJob::Comes;
    Man.Until = Now + 6. + FVector::Dist2D(Ped.GetActorLocation(), Place.At) / 80.;
    Ped.Phase = 0.f;
    Ped.Goal = Place.At + FVector(0., 0., Waist);
}

// He is his own man again.
void UPalmLife::Quit(APalmPed& Ped, bool bMoves)
{
    for (FScene& Scene : Scenes)
        for (FPlace& Place : Scene.Places) if (Place.Ped.Get() == &Ped) Place.Ped.Reset();
    Pairs.RemoveAll([&Ped](const FPair& Each) { return Each.With.Get() == &Ped; });
    if (FMan* const Man = ManOf(&Ped))
    {
        Man->Adds = EPalmPose::None;
        if (Man->Job == EJob::None) return;
        Man->Job = EJob::None;
        Man->Pose = EPalmPose::None;
    }
    Ped.Swerve = 0.f;
    Free(Ped, bMoves);
}

bool UPalmLife::Resumes() { return CVarResume.GetValueOnGameThread() != 0; }

// The place from which he ran, if it is still kept for him: there is somebody to listen to, or will be again.
const UPalmLife::FPlace* UPalmLife::LeftPlaceOf(const FMan& Man) const
{
    if (Man.LeftScene == 0 || !Resumes()) return nullptr;
    const FScene* const Scene = Scenes.FindByPredicate([&Man](const FScene& Each) { return Each.Id == Man.LeftScene; });
    if (!Scene || !Scene->Places.IsValidIndex(Man.LeftPlace) || Scene->Places[Man.LeftPlace].Ped.IsValid() || (bRains && !Scene->Places[Man.LeftPlace].bRoof)) return nullptr;
    if (Scene->Kind == EScene::Music && Man.LeftPlace > 0 && !Scene->Places[0].Ped.IsValid() &&
        !Men.ContainsByPredicate([Scene](const FMan& Each) { return Each.LeftScene == Scene->Id && Each.LeftPlace == 0 && Each.Ped.IsValid() && Each.Ped->IsAvailable(); })) return nullptr;
    return &Scene->Places[Man.LeftPlace];
}

// It is quiet again, and one of them is his own man: back to the others, one after the other.
void UPalmLife::CallBack(FScene& Scene, double Now)
{
    if (Now < Scene.NextCall || PalmCity::QuietFor(this) < 11.) return;
    Scene.NextCall = Now + 1.1;
    for (FMan& Man : Men)
    {
        APalmPed* const Ped = Man.Ped.Get();
        if (Man.LeftScene != Scene.Id || !Ped || Ped->bScared || Ped->bTaken || Man.Job != EJob::None || Ped->IsHidden() || !Ped->IsAvailable() || Ped->ReplyState != APalmPed::EReplyState::None || IsUpset(*Ped, Ped->FleeLeft, Ped->bFollowing) || !LeftPlaceOf(Man)) continue;
        FPlace& Place = Scene.Places[Man.LeftPlace];
        const FVector P = Ped->GetActorLocation(), To = Place.At + FVector(0., 0., Waist);
        const bool bUnseen = Hidden(P) && Hidden(To);
        FHitResult Hit;
        if (!bUnseen && (FVector::DistSquared2D(P, To) > FMath::Square(2600.) || FMath::Abs(P.Z - To.Z) > 45. ||
            GetWorld()->SweepSingleByObjectType(Hit, P, To, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(29.f, 50.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmLifeWay), false, Ped)))) continue;
        UE_LOG(LogTemp, Display, TEXT("PALM_LIFE %d is back at %s, %s t=%.1f"), Ped->GetRosterIndex(), Scene.Kind != EScene::Music ? TEXT("his group") : Man.LeftPlace == 0 ? TEXT("his music") : TEXT("the music"), bUnseen ? TEXT("unseen") : TEXT("on foot"), Now);
        Enter(Man, Place, bUnseen, Now);
        Scene.KeptUntil = FMath::Max3(Scene.KeptUntil, Man.Until + 5., Now + 25.);
        return;
    }
}

void UPalmLife::End(int32 Which)
{
    for (int32 I = 0; I < Scenes[Which].Places.Num(); ++I)
        if (APalmPed* const Ped = Scenes[Which].Places[I].Ped.Get()) Quit(*Ped, Ped->IsAvailable());
    Scenes[Which].Box.Destroy();
    Scenes.RemoveAt(Which);
}

// Who leans has both hands free for it.
bool UPalmLife::Suits(const FMan& Man, const FPlace& Place) const { return Place.Behind <= 0.f || (Man.Carries == EPalmProp::None && !HasBag(Man)); }

// On a pavement before the lens and beside the middle of the picture, where somebody is a quarter to an eighth as high as it.
bool UPalmLife::BeforeLens(const FVector& Him, uint32 Dice, FVector& Out, FVector& OutWay) const
{
    const double Half = FMath::Acos(FMath::Clamp(GazeEdge, -1., 1.)), Near = FMath::Clamp(700. / Wide(), 700., 2600.), Far = Near * 1.9;
    const double Turned = Half * (.16 + (Dice % 997) / 997. * .62) * ((Dice >> 10) & 1 ? 1. : -1.), Away = FMath::Lerp(Near, Far, ((Dice >> 11) % 997) / 997.);
    const FVector P = Eyes + Gaze.RotateAngleAxis(FMath::RadiansToDegrees(Turned), FVector::UpVector) * Away;
    if (!PalmBeachWalk::StripNear(FVector(P.X, P.Y, Him.Z - Waist), 420., Out, OutWay)) return false;
    const double There = FVector::Dist2D(Out, Eyes);
    return There > Near * .95 && There < Far * 1.25 && FVector::DotProduct((Out - Eyes).GetSafeNormal2D(), Gaze) > FMath::Cos(Half * .86);
}

// A picture with nobody near by looks deserted, whatever stands about beyond its edges.
bool UPalmLife::Front(const FVector& At, const FVector& Ahead, bool bCovered, double Now)
{
    const bool bAtOnce = bCut || bNewLens || bCovered;
    if (CVarFront.GetValueOnGameThread() == 0 || CVarDoors.GetValueOnGameThread() == 0 || (!bCut && !bNewLens && Now < NextFront) || (!bAtOnce && Now < StillSince + 2.5) || Eyes.Z > At.Z + 900. || (bRains && !Shares())) return false;
    NextFront = Now + 1.5;
    const double Far = FMath::Clamp(2300. / Wide(), 1600., 6000.);
    int32 Near = 0;
    for (const FMan& Man : Men)
        if (const APalmPed* const Ped = Man.Ped.Get(); Ped && !Ped->IsHidden() && InPicture(Ped->GetActorLocation()) && FVector::DistSquared2D(Ped->GetActorLocation(), Eyes) < Far * Far && !(bAtOnce && GuestOf(Ped)) && !Hidden(Ped->GetActorLocation())) ++Near;
    if (Near >= 6) return false;        // those who are put into a new picture leave two places for these, see palm.Walk.Cue; and tables full of people are no substitute for them
    for (const FScene& Each : Scenes)
        if (InPicture(Each.At) && FVector::DistSquared2D(Each.At, Eyes) < Far * Far && !Hidden(Each.At + FVector(0., 0., Waist))) return false;       // there is one
    // The last one that was made for a picture, and after a cut any other: they are wanted here. Not those round the corner, for the next cut may go back there.
    for (int32 I = Scenes.Num() - 1; I >= 0; --I)
        if (Scenes[I].Kind != EScene::Music && !Scenes[I].bSet && (Scenes[I].bFront || bCut) && FVector::DistSquared2D(Scenes[I].At, Eyes) > FMath::Square(Scenes[I].bFront ? 2500. : 4500.) && Hidden(Scenes[I].At + FVector(0., 0., Waist))) End(I);
    if (!Make(EScene::Talk, At, Ahead, false, Now, true)) return false;
    if (bAtOnce) Crowd(Scenes.Last(), Now, bCovered);
    else NextFront = Now + 20.;
    int32 There = 0;
    for (const FPlace& Each : Scenes.Last().Places) There += Each.Ped.IsValid();
    UE_LOG(LogTemp, Display, TEXT("PALM_LIFE a group before the lens at=(%.0f,%.0f) away=%.0f places=%d there=%d cut=%d t=%.1f"), Scenes.Last().At.X, Scenes.Last().At.Y, FVector::Dist2D(Scenes.Last().At, Eyes), Scenes.Last().Places.Num(), There, bAtOnce ? 1 : 0, Now);
    return true;
}

// For the picture: all of its places at once, whoever may see it; but rather with those whom nobody sees just now. Without bAnybody only with those.
void UPalmLife::Crowd(FScene& Scene, double Now, bool bAnybody)
{
    for (FPlace& Place : Scene.Places)
    {
        FVector Floor;
        if (Place.Ped.IsValid() || !Standable(Place.At, Place.At.Z, Floor)) continue;
        FMan* Best = nullptr;
        for (FMan& Man : Men)
        {
            if (!IsIdle(Man, Now) || !Suits(Man, Place) || (!bAnybody && (Man.bJogs || (bRains && !Place.bRoof && !HasUmbrella(Man))))) continue;
            const bool bUnseen = Hidden(Man.Ped->GetActorLocation());
            if (bUnseen || (!Best && bAnybody)) Best = &Man;
            if (bUnseen) break;
        }
        if (Best) Enter(*Best, Place, true, Now);
    }
}

// A piece of wall beyond the pavement, higher than a man and even as far as they need it: no door, no window, no end of it. The radio stands between the two who lean there.
bool UPalmLife::AtWall(const FVector& P, const FVector& Off, uint32 Dice, FScene& New) const
{
    const UWorld* const World = GetWorld();
    const FCollisionObjectQueryParams Still(ECC_WorldStatic);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmLifeWall), true);       // what one sees of it, not the plain body round it
    FHitResult Hit;
    const FVector From = P + FVector(0., 0., 120.);
    if (!World->LineTraceSingleByObjectType(Hit, From, From + Off * 900., Still, Query) || Hit.bStartPenetrating || Hit.Distance < 240. || FMath::Abs(Hit.ImpactNormal.Z) > .06) return false;
    const FVector Out = Hit.ImpactNormal.GetSafeNormal2D(), Along = Aside(Out), Foot(Hit.ImpactPoint.X, Hit.ImpactPoint.Y, P.Z);
    if (FVector::DotProduct(Out, -Off) < .9) return false;
    for (const FDoor& Door : Doors) if (const UStaticMeshComponent* const Part = Door.Of.Get(); Part && FVector::DistSquared2D(Part->Bounds.Origin, Foot) < FMath::Square(280.)) return false;
    for (const double Beside : {-125., -62., 0., 62., 125.})
        for (const double Up : {26., 95., 172.})
        {
            const FVector Start = Foot + Along * Beside + Out * 60. + FVector(0., 0., Up);
            if (!World->LineTraceSingleByObjectType(Hit, Start, Start - Out * 80., Still, Query) || Hit.bStartPenetrating || FMath::Abs(Hit.Distance - 60.) > 2.5) return false;
        }
    struct FSpot { double Beside, Out, Turn; bool bLeans; };
    const double Way = Dice & 1 ? 1. : -1.;
    const FSpot Spots[] = {{-60. * Way, 46., 0., true}, {66. * Way, 46., 0., true}, {24. * Way, 168., 180., false}, {-104. * Way, 132., 180. + 38. * Way, false}};
    New.Places.Reset();
    const float Faces = float(Out.Rotation().Yaw);
    for (const FSpot& Its : Spots)
    {
        FPlace Place;
        const bool bFits = Standable(Foot + Along * Its.Beside + Out * Its.Out, P.Z, Place.At) && !Roofed(Place.At);
        if (!bFits && Its.bLeans) return false;
        if (!bFits || (New.Places.Num() == 3 && Dice % 3 == 0)) continue;
        Place.Yaw = float(FRotator::NormalizeAxis(Faces + Its.Turn));
        if (Its.bLeans) Place.Behind = float(Its.Out);
        New.Places.Add(Place);
    }
    if (New.Places.Num() < 3) return false;
    New.At = Foot + Out * 80.;
    New.Radio = FVector(Foot.X, Foot.Y, New.Places[0].At.Z) + Out * 9. + Along * (2. * Way);
    New.RadioYaw = float(FRotator::NormalizeAxis(Along.Rotation().Yaw));
    return true;
}

// For a film: such a group at the wall nearest to a place, there at once and for three minutes.
void UPalmLife::Hang(const FVector& Where)
{
    const double Now = GetWorld()->GetTimeSeconds();
    FVector Near, Way;
    if (PalmBeachWalk::StripNear(Where, 1500., Near, Way))
        for (const double Along : {0., 250., -250., 500., -500., 750., -750., 1000., -1000.})
        {
            FScene New;
            New.Kind = EScene::Wall;
            New.Since = Now;
            New.Id = uint32(++SceneNo);
            New.bSet = true;
            New.KeptUntil = Now + 180.;
            if (!AtWall(Near + Way * Along, FromRoad(Near + Way * Along, Way), New.Id * 3 + 1, New)) continue;
            FScene& Scene = Scenes.Add_GetRef(MoveTemp(New));
            Crowd(Scene, Now);
            UE_LOG(LogTemp, Display, TEXT("PALM_LIFE some hang about at a wall at=(%.0f,%.0f) places=%d, wanted at=(%.0f,%.0f) t=%.1f"), Scene.At.X, Scene.At.Y, Scene.Places.Num(), Where.X, Where.Y, Now);
            return;
        }
    UE_LOG(LogTemp, Display, TEXT("PALM_LIFE no wall to lean on within ten metres of (%.0f,%.0f)"), Where.X, Where.Y);
}

// A new place for a group, where nobody sees it come together.
bool UPalmLife::Make(EScene Kind, const FVector& At, const FVector& Ahead, bool bForce, double Now, bool bFront)
{
    if (Scenes.Num() >= MostScenes) return false;
    const double Least = bForce ? 450. : 1200.;
    const uint32 Dice = HashCombineFast(GetTypeHash(++SceneNo), GetTypeHash(int64(Now * 10.)));
    const auto IsAlone = [this, bForce](const FVector& P) { return (bForce || FVector::DistSquared2D(P, Eyes) > FMath::Square(700.)) && !Scenes.ContainsByPredicate([&P](const FScene& Each) { return FVector::DistSquared2D(Each.At, P) < FMath::Square(1100.); }); };
    FScene New;
    New.Kind = Kind;
    New.Since = Now;
    New.Id = uint32(SceneNo);
    // Two or three round a point, who look at each other.
    const auto Ring = [this, &New, Dice](const FVector& Middle, double Floor, int32 Count)
    {
        New.Places.Reset();
        for (int32 I = 0; I < Count; ++I)
        {
            const double Angle = Dice % 360 + I * 360. / Count + (I == 1 ? 14. : 0.);
            FPlace Place;
            if (!Standable(Middle + Toward(Angle) * (bRains ? Count == 2 ? 62. : 72. : Count == 2 ? 47. : 60.), Floor, Place.At)) continue;       // in the rain there are umbrellas between them
            Place.Yaw = float(FRotator::NormalizeAxis(Angle + 180.));
            Place.bRoof = Roofed(Place.At);
            New.Places.Add(Place);
        }
        return New.Places.Num() >= 2;
    };

    if (Kind == EScene::Door)
    {
        TArray<int32, TInlineAllocator<12>> Not;
        for (int32 Try = 0; Try < (bForce ? 8 : bCut ? 2 : 3); ++Try)
        {
            int32 Best = INDEX_NONE;
            double Score = 9000.;
            for (int32 I = 0; I < Doors.Num(); ++I)
            {
                const UStaticMeshComponent* const Part = Doors[I].Of.Get();
                if (Doors[I].Known == 2 || !Part || !Part->IsVisible() || Not.Contains(I)) continue;
                const FVector P = Part->Bounds.Origin;
                const double Far = FVector::Dist2D(P, Ahead) + (HashCombineFast(Dice, GetTypeHash(I)) % 100) * (bForce ? 1. : 18.);
                if (Far >= Score || FMath::Abs(P.Z - At.Z) > 500. || FVector::DistSquared2D(P, At) < FMath::Square(Least) || !IsAlone(P)) continue;
                Score = Far;
                Best = I;
            }
            if (Best == INDEX_NONE) return false;
            Not.Add(Best);
            FDoor& Door = Doors[Best];
            if (!Check(Door)) continue;
            const FVector Side = Aside(Door.Out) * (Dice & 1 ? 1. : -1.);
            bool bGood = false;
            FVector Middle = Door.At;
            for (const double Out : {265., 330., 205.})
                for (const double Beside : {240., -240., 340., -340., 450., -450.})
                {
                    if (bGood) continue;
                    Middle = Door.At + Door.Out * Out + Side * Beside;
                    bGood = Ring(Middle, Door.At.Z, 3);
                }
            if (!bGood) continue;
            // The man at the door, his back to the wall.
            for (const double Beside : {150., -150., 210., -210.})
            {
                FPlace Place;
                const FVector P = Door.At + Door.Out * 75. + Side * Beside;
                if (FVector::DistSquared2D(P, Middle) < FMath::Square(150.) || !Standable(P, Door.At.Z, Place.At)) continue;
                Place.Yaw = float(Door.Out.Rotation().Yaw);
                Place.bRoof = Roofed(Place.At);
                Place.bTalks = false;
                New.Places.Add(Place);
                break;
            }
            New.At = Middle;
            if (!bForce && !bCut && !Hidden(Middle + FVector(0., 0., Waist))) continue;
            Scenes.Add(MoveTemp(New));
            return true;
        }
        return false;
    }

    FMan* Plays = nullptr;
    if (Kind == EScene::Music)
    {
        for (FMan& Man : Men)
        {
            const APalmPed* const Ped = Man.Ped.Get();
            if (!Ped || Ped->GetRole() != EPalmRole::Musician || Man.Job != EJob::None || Now < Man.NotBefore || !Ped->IsAvailable() || Ped->IsHidden() || Ped->FleeLeft > 0.f || Ped->ReplyState != APalmPed::EReplyState::None) continue;
            if (!bForce && !Hidden(Ped->GetActorLocation())) continue;
            Plays = &Man;
            break;
        }
        if (!Plays) return false;
    }
    const APlayerController* const PC = bFront ? GetWorld()->GetFirstPlayerController() : nullptr;
    const FVector Goes = PC && PC->GetPawn() ? PC->GetPawn()->GetActorForwardVector().GetSafeNormal2D() : FVector::ForwardVector;
    // Not between the lens and the player, nor on his heels, nor where he is about to go.
    const auto IsClear = [this, &At, &Goes](const FVector& P)
    {
        const FVector Flat(P.X, P.Y, 0.), Lens(Eyes.X, Eyes.Y, 0.), His(At.X, At.Y, 0.);
        return FVector::DistSquared(Flat, His) > FMath::Square(380.) && (!InPicture(At) || FMath::PointDistToSegment(Flat, Lens, His) > 200.) && FMath::PointDistToSegment(Flat, His, His + Goes * 1000.) > 170.;
    };
    for (int32 Try = 0; Try < (bFront ? bCut || bNewLens ? 36 : 12 : bForce ? Kind == EScene::Wall ? 60 : 12 : bCut ? 2 : 3); ++Try)
    {
        FVector P, Way;
        if (bFront)
        {
            if (!BeforeLens(At, HashCombineFast(Dice, GetTypeHash(Try)), P, Way) || !IsAlone(P)) continue;
        }
        else if (!PalmBeachWalk::StripPoint(Ahead, bForce ? 500. : 0., Kind == EScene::Music ? 5500. : 7000., HashCombineFast(Dice, GetTypeHash(Try)), P, Way)) return false;
        if (!bFront && (FVector::DistSquared2D(P, At) < FMath::Square(Least) || !IsAlone(P) || (!bForce && !bCut && !Hidden(P + FVector(0., 0., Waist))))) continue;
        const FVector Off = FromRoad(P, Way);
        if (Kind == EScene::Wall)
        {
            if (!AtWall(P, Off, Dice, New) || (!bForce && !bCut && !Hidden(New.At + FVector(0., 0., Waist)))) continue;
            UE_LOG(LogTemp, Display, TEXT("PALM_LIFE some hang about at a wall at=(%.0f,%.0f) places=%d t=%.1f"), New.At.X, New.At.Y, New.Places.Num(), Now);
            Scenes.Add(MoveTemp(New));
            return true;
        }
        for (const double Out : {175., 130., 85.})
        {
            const FVector Middle = P + Off * Out;
            New.At = Middle;
            if (Kind == EScene::Talk)
            {
                if (bFront && (!IsClear(Middle) || !InPicture(Middle) || Hidden(Middle + FVector(0., 0., Waist)))) continue;
                if (!Ring(Middle, P.Z, Dice % 5 < (bFront ? 1 : 2) || (bFront && bRains) ? 2 : 3)) continue;
                New.bFront = bFront;
                Scenes.Add(MoveTemp(New));
                return true;
            }
            FPlace His;
            if (!Standable(Middle, P.Z, His.At)) continue;
            for (const FVector& Facing : {-Off, Way, -Way})
            {
                New.Places.Reset();
                His.Yaw = float(Facing.Rotation().Yaw);
                New.Places.Add(His);
                int32 N = 0;
                for (const double Angle : {12., -20., 44., -50., 74., -78.})
                {
                    FPlace Place;
                    const FVector Spot = His.At + Toward(His.Yaw + Angle) * (225. + (Dice >> (N * 3)) % 8 * 9.);
                    ++N;
                    if (!Standable(Spot, P.Z, Place.At)) continue;
                    Place.Yaw = float((His.At - Place.At).Rotation().Yaw);
                    New.Places.Add(Place);
                }
                if (New.Places.Num() >= 4) break;
            }
            if (New.Places.Num() < 4) continue;
            APalmPed& Ped = *Plays->Ped;
            if (!Plays->bMoved)
            {
                Plays->bMoved = true;
                Plays->Home = Ped.Home;
                Plays->Along = Ped.Along;
            }
            New.bPlays = true;
            New.Turns = Now + 40. + Dice % 20;
            const int32 Which = Scenes.Add(MoveTemp(New));
            Enter(*Plays, Scenes[Which].Places[0], true, Now);
            UE_LOG(LogTemp, Display, TEXT("PALM_LIFE a musician plays at=(%.0f,%.0f) places=%d t=%.1f"), His.At.X, His.At.Y, Scenes[Which].Places.Num() - 1, Now);
            return true;
        }
    }
    return false;
}

UPalmLife::FPlace* UPalmLife::OpenPlace(bool bForce)
{
    int32 Looked = 0;
    for (int32 N = 0; N < Scenes.Num(); ++N)
    {
        FScene& Scene = Scenes[(SceneNo + N) % Scenes.Num()];
        if (Scene.Kind == EScene::Music && !Scene.Places[0].Ped.IsValid()) continue;       // nobody to listen to just now
        for (int32 I = Scene.Kind == EScene::Music ? 1 : 0; I < Scene.Places.Num(); ++I)
        {
            FPlace& Place = Scene.Places[I];
            if (Place.Ped.IsValid() || (bRains && !Place.bRoof && !Shares())) continue;
            if (++Looked > (bForce ? 12 : 3)) return nullptr;
            FVector Floor;
            if (!Standable(Place.At, Place.At.Z, Floor)) continue;       // somebody is in the way just now
            return &Place;
        }
    }
    return nullptr;
}

// Somebody for one of the open places: who is out of sight is there at once, else one of those near by walks up to it.
bool UPalmLife::Join(bool bForce, double Now)
{
    ++SceneNo;
    FPlace* const Place = OpenPlace(bForce);
    if (!Place) return false;
    const bool bSeen = !bForce && !bCut && !Hidden(Place->At + FVector(0., 0., Waist)), bDark = PalmCity::IsNight(this);
    const bool bGuests = Standing(true) < Invited * 6 / 10 + 1, bLocals = Standing(false) < (bDark ? 5 : 4) + (Scenes.ContainsByPredicate([](const FScene& Each) { return Each.Kind == EScene::Wall; }) ? 3 : 0) + (Scenes.ContainsByPredicate([](const FScene& Each) { return Each.bFront; }) ? 2 : 0);
    int32 Looked = 0;
    for (int32 N = 0; N < Men.Num() && Looked < (bCut ? 8 : 4); ++N)
    {
        FMan& Man = Men[(Turn + N) % Men.Num()];
        if ((Man.bGuest ? !bGuests : !bLocals) || Man.bJogs || !IsIdle(Man, Now) || !Suits(Man, *Place) || (bRains && !Place->bRoof && !HasUmbrella(Man))) continue;
        APalmPed& Ped = *Man.Ped;
        const FVector P = Ped.GetActorLocation();
        if (!bSeen)
        {
            if (!bForce && IsWantedHere(P, Place->At)) continue;
            if (!bForce && !Hidden(P)) { ++Looked; continue; }       // after a cut, too: who is in the new picture stays where he is
        }
        else
        {
            const double Far = FVector::DistSquared2D(P, Place->At);
            if (Far > FMath::Square(2600.) || FMath::Abs(P.Z - Waist - Place->At.Z) > 45.) continue;
            ++Looked;
            FHitResult Hit;
            if (GetWorld()->SweepSingleByObjectType(Hit, P, Place->At + FVector(0., 0., Waist), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(29.f, 50.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmLifeWay), false, &Ped))) continue;
        }
        Turn = (Turn + N + 1) % Men.Num();
        Enter(Man, *Place, !bSeen, Now);
        return true;
    }
    return false;
}

// Sixteen times a second: who has come, who goes, what they do.
void UPalmLife::Direct(double Now)
{
    const double Quiet = PalmCity::QuietFor(this);
    const bool bResumes = Resumes();
    for (int32 S = Scenes.Num() - 1; S >= 0; --S)
    {
        const FVector Middle = Scenes[S].At;
        const bool bMusic = Scenes[S].Kind == EScene::Music, bWall = Scenes[S].Kind == EScene::Wall;
        int32 There = 0, Cups = 0;
        for (int32 I = 0; I < Scenes[S].Places.Num(); ++I)
        {
            FPlace& Place = Scenes[S].Places[I];
            APalmPed* const Ped = Place.Ped.Get();
            FMan* const Man = Ped ? ManOf(Ped) : nullptr;
            if (!Man) { Place.Ped.Reset(); continue; }
            const bool bUpset = IsUpset(*Ped, Ped->FleeLeft, Ped->bFollowing || Ped->bChasing);
            if (!Ped->IsAvailable() || bUpset || Ped->IsHidden() || (bRains && !Place.bRoof && !HasUmbrella(*Man)))
            {
                if (bResumes && bUpset && Ped->bScared && Ped->IsAvailable())       // when it is quiet he comes back
                {
                    Man->LeftScene = Scenes[S].Id;
                    Man->LeftPlace = I;
                    Man->Left = INDEX_NONE;
                    Scenes[S].KeptUntil = Now + 85.;
                }
                Man->NotBefore = Now + 30.;
                Quit(*Ped, Ped->IsAvailable());
                continue;
            }
            if (Ped->ReplyState != APalmPed::EReplyState::None)       // the player talks with him
            {
                if (Place.Behind > 0.f) Man->Pose = EPalmPose::None;       // he turns to him, and stands up from the wall for that
                ++There;
                continue;
            }
            if (Man->Job == EJob::Comes)
            {
                const FVector Here = Ped->GetActorLocation();
                const bool bExact = (bMusic && I == 0) || Place.Behind > 0.f;       // behind his open case, not in it; or right before the wall
                if (FVector::DistSquared2D(Here, Place.At) < FMath::Square(bExact ? 26. : 80.))
                {
                    Plant(*Ped, Place.Yaw);
                    Man->Job = EJob::Stands;
                }
                else if (Now > Man->Until)
                {
                    Man->NotBefore = Now + 25.;
                    Quit(*Ped, true);
                    continue;
                }
                else { Ped->Phase = 0.f; Ped->Goal = Place.At + FVector(0., 0., Waist) + (bExact ? (Place.At - Here).GetSafeNormal2D() * 48. : FVector::ZeroVector); }
                continue;
            }
            ++There;
            Ped->Phase = 1.e6f;
            const bool bTurned = FMath::Abs(FMath::FindDeltaAngleDegrees(Ped->GetActorRotation().Yaw, double(Place.Yaw))) > 10.;
            if (bTurned && Ped->FacesFor <= 0.f) { Ped->Faces = Ped->GetActorLocation() + Toward(Place.Yaw) * 400.; Ped->FacesFor = 1.f; }

            if (FVector::DistSquared(Ped->GetActorLocation(), Eyes) > FMath::Square(2500.) && Ped->GetMesh()->GetComponentTickInterval() < .05f) Ped->GetMesh()->SetComponentTickInterval(.05f);       // he hardly moves

            const uint32 Way = (Man->Hash >> 5) % 100;
            EPalmPose Else = Man->Carries != EPalmProp::None ? EPalmPose::Coffee : EPalmPose::None;
            if (bMusic && Else != EPalmPose::None && ++Cups > 1) Else = EPalmPose::None;        // who listens has other things to do with his hands; one with a cup is enough
            if (bRains && !Place.bRoof) Man->Pose = EPalmPose::Umbrella;
            else if (Place.Behind > 0.f)
            {
                Man->Behind = Place.Behind + float(FVector::DotProduct(Ped->GetActorLocation() - Place.At, Toward(Place.Yaw)));
                Man->Pose = bTurned ? EPalmPose::None : EPalmPose::Lean;
                if (FVector::DistSquared(Middle, Eyes) < FMath::Square(5500.)) Scenes[S].Box.Stand(Shop, *Ped, Scenes[S].Radio, Scenes[S].RadioYaw);
            }
            else if (bWall && Else == EPalmPose::None)
            {
                static constexpr EPalmPose Moves[] = {EPalmPose::Sway, EPalmPose::Sway, EPalmPose::Clap, EPalmPose::OneHip, EPalmPose::Sway, EPalmPose::Pockets, EPalmPose::Sway, EPalmPose::Crossed};
                Man->Pose = Moves[(uint32((Now + I * 7.) / 17.) + I * 3) % UE_ARRAY_COUNT(Moves)];
            }
            else if (bMusic && I == 0) Man->Pose = Scenes[S].bPlays ? EPalmPose::Guitar : EPalmPose::None;
            else if (bMusic && !Scenes[S].bPlays && Now < Scenes[S].Turns - 9. + .3 * (I % 3)) Man->Pose = EPalmPose::Clap;
            else if (bMusic && Scenes[S].bPlays && Else == EPalmPose::None && CVarStances.GetValueOnGameThread() > 1)
            {
                static constexpr EPalmPose Listens[] = {EPalmPose::Sway, EPalmPose::Crossed, EPalmPose::Clap, EPalmPose::OneHip, EPalmPose::Sway, EPalmPose::Photo, EPalmPose::Pockets, EPalmPose::Hips};
                Man->Pose = Listens[(uint32((Now + I * 5.) / 31.) + I * 3) % UE_ARRAY_COUNT(Listens)];
            }
            else if (bMusic) Man->Pose = !Scenes[S].bPlays || Else != EPalmPose::None ? Else : Way < 36 ? EPalmPose::Sway : Way < 56 ? EPalmPose::Crossed : Way < 70 ? EPalmPose::Clap : Way < 84 ? EPalmPose::Photo : EPalmPose::Hips;
            else if (!Place.bTalks) Man->Pose = int32(Now / 17. + Man->Seed * 5.) % 3 == 0 ? EPalmPose::Hips : EPalmPose::Crossed;
            else if (Else == EPalmPose::None && CVarStances.GetValueOnGameThread() != 0)
            {
                static constexpr EPalmPose Stances[] = {EPalmPose::Pockets, EPalmPose::Crossed, EPalmPose::OneHip, EPalmPose::None, EPalmPose::Pockets, EPalmPose::Hips, EPalmPose::OneHip, EPalmPose::Crossed};
                Man->Pose = Stances[(uint32(Now / 19. + Man->Seed * 9.) * 3 + I * 2 + Man->Hash % 3) % UE_ARRAY_COUNT(Stances)];
            }
            else Man->Pose = Else != EPalmPose::None ? Else : int32(Now / 21. + Man->Seed * 9.) % 4 == 0 ? EPalmPose::Crossed : Way % 5 == 0 ? EPalmPose::Hips : EPalmPose::None;
            if (bMusic && I == 0)
            {
                const bool bNear = FVector::DistSquared(Middle, Eyes) < FMath::Square(4500.);
                if (bNear) Scenes[S].Box.Give(Shop, *Ped, EPalmProp::Case, 0);
                // Back from his fright he stands a hand's breadth beside where he stood: the case does not move for that.
                const bool bLies = bResumes && bNear && Scenes[S].Box.IsShown() && FVector::DistSquared2D(Scenes[S].Box.Lies(), Ped->GetActorLocation() + Toward(Place.Yaw) * 92.) < FMath::Square(60.);
                if (!bTurned && !bLies) Scenes[S].Box.Follow(*Ped, bNear);
            }
        }

        FScene& Scene = Scenes[S];
        const double Away = FVector::DistSquared2D(Middle, Eyes);
        const bool bKept = bResumes && Now < Scene.KeptUntil, bAlone = bMusic && !Scene.Places[0].Ped.IsValid();
        // The open case does not vanish before one's eyes, nor does the radio, even if nobody comes back to it.
        const bool bCase = bResumes && (bWall ? There == 0 : bAlone && !bRains) && Scene.Box.IsShown() && Away < FMath::Square(4500.);
        if (!(Scene.bSet && Now < Scene.KeptUntil) && (((There == 0 && !bKept && (Now > Scene.Since + 40. || Quiet < 10.)) || (bMusic && (bRains || (bAlone && !bKept)))) ? !bCase || Hidden(Scene.Box.Lies() + FVector(0., 0., 25.)) :
            Away > FMath::Square(Leaves) && FVector::DistSquared2D(Middle, Soon) > FMath::Square(Leaves) && Hidden(Middle + FVector(0., 0., Waist))))
        {
            End(S);
            continue;
        }
        if (bKept) CallBack(Scene, Now);
        if (bMusic && bResumes)
            if (const FMan* const Plays = bAlone ? nullptr : ManOf(Scene.Places[0].Ped.Get()); !Plays || Plays->Job != EJob::Stands)
            {
                Scene.bPlays = false;
                Scene.Turns = Now + 4.;       // so long he takes to pick up his guitar
                continue;
            }
        if (bMusic && Now > Scene.Turns)
        {
            Scene.bPlays = !Scene.bPlays;
            Scene.Turns = Now + (Scene.bPlays ? 42. + FMath::FRandRange(0.f, 16.f) : 14.);       // nine seconds of quiet after five of applause
            if (!Scene.bPlays && There > 2 && Away < FMath::Square(4500.)) PalmAction::Sound(Scene.Places[0].Ped.Get(), TEXT("crowd_cheer"), .16f);
        }
        if (bMusic || Now < Scene.NextWord || Away > FMath::Square(4500.) || (Quiet < 8. && UPalmFear::IsOn())) continue;

        // A word, and the others look at him.
        Scene.NextWord = Now + FMath::FRandRange(2.2f, 4.4f);
        const int32 First = FMath::RandHelper(Scene.Places.Num());
        for (int32 N = 0; N < Scene.Places.Num(); ++N)
        {
            const FPlace& Place = Scene.Places[(First + N) % Scene.Places.Num()];
            APalmPed* const Ped = Place.Ped.Get();
            const FMan* const Man = Ped ? ManOf(Ped) : nullptr;
            if (!Man || !Place.bTalks || Man->Job != EJob::Stands || Ped->ReplyState != APalmPed::EReplyState::None || Ped->Motion.IsGesturing()) continue;
            bool bHeard = false;
            for (const FPlace& Other : Scene.Places)
            {
                APalmPed* const Mate = Other.Ped.Get();
                if (!Mate || Mate == Ped || !Other.bTalks) continue;
                if (UPalmReact* const React = UPalmReact::Of(GetWorld())) React->Notice(*Mate, Ped, FVector::ZeroVector, 4.5f);
                bHeard = true;
            }
            if (bHeard) Ped->Motion.Gesture(TEXT("Talk"));
            break;
        }
    }
}

// A small lantern on the pavement before the musician, so that one sees his hands and the faces round him.
void UPalmLife::LightSong()
{
    const bool bStays = Resumes();        // the lantern as long as the open case
    const FScene* const Song = Scenes.FindByPredicate([bStays](const FScene& Each) { return Each.Kind == EScene::Music && Each.Places.Num() && (bStays || Each.Places[0].Ped.IsValid()); });
    const float Dark = FMath::SmoothStep(.3f, .75f, PalmCity::Dark(this)) * FMath::Clamp(CVarLantern.GetValueOnGameThread(), 0.f, 4.f);
    const bool bOn = Song && Dark > .02f && FVector::DistSquared(Song->Places[0].At, Eyes) < FMath::Square(9000.);
    if (!bOn)
    {
        if (IsValid(Lantern) && !Lantern->IsHidden()) Lantern->SetActorHiddenInGame(true);
        return;
    }
    if (!bLanternTried)
    {
        bLanternTried = true;
        Lantern = PalmTinyHolder(*GetWorld());
        if (!Lantern) return;
        FPalmTiny Shape;
        Shape.Box(FVector(0., 0., 2.), FVector(6.5, 6.5, 2.), 0);
        Shape.Box(FVector(0., 0., 11.), FVector(4.8, 4.8, 7.), 1);
        Shape.Box(FVector(0., 0., 19.), FVector(6., 6., 1.2), 0);
        for (const double X : {-5.4, 5.4}) for (const double Y : {-5.4, 5.4}) Shape.Box(FVector(X, Y, 11.), FVector(.5, .5, 7.5), 0);
        Shape.Box(FVector(0., 0., 24.), FVector(.6, 4., .5), 0);
        for (const double Y : {-3.6, 3.6}) Shape.Box(FVector(0., Y, 22.), FVector(.5, .5, 2.4), 0);
        UMaterialInstanceDynamic* const Metal = PalmTinyPaint(Lantern, FLinearColor(.02f, .022f, .025f), .45f);
        UMaterialInstanceDynamic* const Flame = PalmTinyLight(Lantern, FLinearColor(1.f, .56f, .2f) * 5.f);
        if (Metal && Flame)
        {
            UMaterialInterface* const Slots[] = {Metal, Flame};
            if (UStaticMesh* const Mesh = Shape.Make(Lantern, Slots))
            {
                UStaticMeshComponent* const Body = NewObject<UStaticMeshComponent>(Lantern, NAME_None, RF_Transient);
                Body->SetMobility(EComponentMobility::Movable);
                Body->SetStaticMesh(Mesh);
                Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Body->SetCanEverAffectNavigation(false);
                Body->SetCastShadow(false);
                Body->SetVisibleInRayTracing(false);
                Body->SetupAttachment(Lantern->GetRootComponent());
                Body->RegisterComponent();
                LanternKept = {Metal, Flame, Mesh};
            }
        }
        LanternLight = NewObject<UPointLightComponent>(Lantern, NAME_None, RF_Transient);
        LanternLight->SetMobility(EComponentMobility::Movable);
        LanternLight->bUseInverseSquaredFalloff = false;
        LanternLight->LightFalloffExponent = 3.f;
        LanternLight->AttenuationRadius = 540.f;
        LanternLight->InverseExposureBlend = 1.f;       // as bright in the picture wherever he plays
        LanternLight->Intensity = 0.f;
        LanternLight->LightColor = FColor(255, 178, 104);
        LanternLight->SpecularScale = .4f;
        LanternLight->IndirectLightingIntensity = 0.f;
        LanternLight->VolumetricScatteringIntensity = 0.f;
        LanternLight->CastShadows = false;
        LanternLight->SetupAttachment(Lantern->GetRootComponent());
        LanternLight->SetRelativeLocation(FVector(0., 0., 62.));        // above the thing itself, or everybody would be lit from below
        LanternLight->RegisterComponent();
    }
    if (!Lantern || !LanternLight) return;
    const FPlace& His = Song->Places[0];
    const FVector At = His.At + Toward(His.Yaw - 48.) * 105.;
    if (Lantern->IsHidden()) Lantern->SetActorHiddenInGame(false);
    if (!Lantern->GetActorLocation().Equals(At, 1.)) Lantern->SetActorLocationAndRotation(At, FRotator(0., His.Yaw + 20., 0.));
    // It is a flame, but a calm one.
    const double T = GetWorld()->GetTimeSeconds();
    const float Bright = 2.4f * Dark * float(1. + .035 * FMath::Sin(T * 7.3) * FMath::Sin(T * 3.1));
    if (!FMath::IsNearlyEqual(LanternLight->Intensity, Bright, .02f)) LanternLight->SetIntensity(Bright);
}

bool UPalmLife::Busker(FVector& At, bool& bPlays) const
{
    const FScene* Best = nullptr;
    for (const FScene& Each : Scenes)
        if (Each.Kind == EScene::Music && (!Best || FVector::DistSquared(Each.At, Eyes) < FVector::DistSquared(Best->At, Eyes))) Best = &Each;
    if (!Best) return false;
    At = Best->At;
    bPlays = Best->bPlays;
    return true;
}

// ---- Those who walk.

// One who walks by himself, with room beside him.
UPalmLife::FMan* UPalmLife::Walker(const FVector& At, bool bForce, double Now, FVector& OutBeside)
{
    int32 Looked = 0;
    FMan* Best = nullptr;
    double Least = FMath::Square(9500.);
    for (int32 N = 0; N < Men.Num() && Looked < (bForce ? 20 : 3); ++N)
    {
        FMan& Man = Men[(Turn + N) % Men.Num()];
        const APalmPed* const Ped = Man.Ped.Get();
        if (!Ped || (Man.bGuest && !Groups()) || Man.bJogs || Ped->GetRole() != EPalmRole::Resident || !IsIdle(Man, Now) || Ped->Phase > 0.f || (bRains && Groups() && !HasUmbrella(Man))) continue;
        const FVector P = Ped->GetActorLocation();
        if (FVector::DistSquared2D(Ped->Goal, P) < FMath::Square(700.) || FVector::DistSquared2D(P, At) > Least) continue;
        ++Looked;
        if (!bForce && !Hidden(P)) continue;
        const FVector Right = Aside((Ped->Goal - P).GetSafeNormal2D());
        for (const double Side : {74., -74.})
        {
            FVector Floor;
            if (!Standable(P + Right * Side, P.Z - Waist, Floor)) continue;
            OutBeside = Floor + FVector(0., 0., Waist);
            if (!bForce) return &Man;
            Best = &Man;        // the nearest of them
            Least = FVector::DistSquared2D(P, At);
            break;
        }
    }
    return Best;
}

bool UPalmLife::Pair(FMan& Leads, APalmPed& With, const FVector& Beside, double Now)
{
    APalmPed& Ped = *Leads.Ped;
    FMan* const Man = ManOf(&With);
    if (!Man || &Ped == &With) return false;
    FPair& New = Pairs.AddDefaulted_GetRef();
    New.Leads = &Ped;
    New.With = &With;
    New.Way = (Ped.Goal - Ped.GetActorLocation()).GetSafeNormal2D();
    New.Side = FVector::DotProduct(Beside - Ped.GetActorLocation(), Aside(New.Way)) > 0. ? 1.f : -1.f;
    New.NextWord = Now + 2.;
    Man->Job = EJob::Strolls;
    Man->Pose = EPalmPose::None;
    With.bTaken = true;
    With.SetActorLocationAndRotation(Beside, New.Way.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
    With.LastPosition = Beside;
    With.Goal = Beside + New.Way * 250.;
    With.Phase = 0.f;
    UE_LOG(LogTemp, Display, TEXT("PALM_LIFE %d and %d walk together at=(%.0f,%.0f) t=%.1f"), Ped.GetRosterIndex(), With.GetRosterIndex(), Beside.X, Beside.Y, Now);
    return true;
}

bool UPalmLife::Company(const FVector& At, bool bForce, double Now)
{
    FVector Beside;
    FMan* const Leads = Walker(At, bForce, Now, Beside);
    if (!Leads) return false;
    int32 Walking = 0, Looked = 0;
    for (const FMan& Each : Men) Walking += !Each.bGuest && IsIdle(Each, Now);
    for (int32 N = 0; N < Men.Num() && Looked < (bForce ? 20 : 4); ++N)
    {
        FMan& Man = Men[(Turn + N) % Men.Num()];
        if (&Man == Leads || Man.bJogs || !IsIdle(Man, Now) || (!Man.bGuest && Walking < 6 && !bForce)) continue;
        ++Looked;
        if (!bForce && !Hidden(Man.Ped->GetActorLocation())) continue;
        return Pair(*Leads, *Man.Ped, Beside, Now);
    }
    return false;
}

// The other one keeps beside the first, or behind him where it is narrow; when they stop they turn to each other.
void UPalmLife::Stroll(double Now)
{
    for (int32 I = Pairs.Num() - 1; I >= 0; --I)
    {
        FPair& Pair = Pairs[I];
        APalmPed* const Leads = Pair.Leads.Get();
        APalmPed* const With = Pair.With.Get();
        FMan* const Man = With ? ManOf(With) : nullptr;
        if (!Man) { Pairs.RemoveAt(I); continue; }
        const bool bOver = !Leads || !Leads->IsAvailable() || Leads->IsHidden() || Leads->IsTaken() || IsUpset(*Leads, Leads->FleeLeft, Leads->bFollowing) ||
            !With->IsAvailable() || With->IsHidden() || IsUpset(*With, With->FleeLeft, With->bFollowing) ||
            FVector::DistSquared2D(Leads->GetActorLocation(), With->GetActorLocation()) > FMath::Square(1000.) || FMath::Abs(Leads->GetActorLocation().Z - With->GetActorLocation().Z) > 160.;
        if (bOver)
        {
            Man->NotBefore = Now + 12.;
            Quit(*With, With->IsAvailable());       // takes the pair out, too
            continue;
        }
        if (With->ReplyState != APalmPed::EReplyState::None) { Leads->Phase = FMath::Max(Leads->Phase, .8f); continue; }       // the player talks with one, the other waits
        const FVector L = Leads->GetActorLocation(), P = With->GetActorLocation(), Speed = Leads->GetVelocity();
        const bool bGoes = Leads->Phase <= 0.f && Leads->ReplyState == APalmPed::EReplyState::None && Speed.SizeSquared2D() > FMath::Square(25.);
        if (bGoes) Pair.Way = FMath::Lerp(Pair.Way, Speed.GetSafeNormal2D(), .25).GetSafeNormal2D();
        if (Pair.Way.IsNearlyZero()) Pair.Way = Leads->GetActorForwardVector().GetSafeNormal2D();
        const FVector Right = Aside(Pair.Way);
        if (bGoes && Now >= Pair.NextLook)
        {
            Pair.NextLook = Now + .5;
            const auto IsClear = [this, &L, &P, &Pair, &Right, With](double Side)
            {
                const FVector To = L + Right * (74. * Side) + Pair.Way * 170.;
                double Off = 1.e9;
                if (PalmBeachTraffic::OnCarriageway(To.X, To.Y, &Off) || Off < 35.) return false;
                FHitResult Hit;
                return !GetWorld()->SweepSingleByObjectType(Hit, L + Right * (74. * Side), To, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(29.f, 50.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmLifePair), false, With));
            };
            const double Mine = FVector::DotProduct(P - L, Right) >= 0. ? 1. : -1.;       // rather the side where he is
            Pair.Side = IsClear(Mine) ? float(Mine) : IsClear(-Mine) ? float(-Mine) : 0.f;
        }
        const FVector Place = Pair.Side == 0.f ? L - Pair.Way * 105. : L + Right * (74. * Pair.Side);
        UCharacterMovementComponent* const Move = With->GetCharacterMovement();
        With->Swerve = Leads->Swerve;
        Man->Pose = bRains && HasUmbrella(*Man) ? EPalmPose::Umbrella : Man->Carries != EPalmProp::None ? EPalmPose::Coffee : EPalmPose::None;
        if (bGoes)
        {
            const double Lag = FVector::DotProduct(Place - P, Pair.Way);
            With->Phase = 0.f;
            With->Goal = Place + Pair.Way * 260.;
            Move->MaxWalkSpeed = float(FMath::Clamp(Leads->GetCharacterMovement()->MaxWalkSpeed + Lag * .9, 45., Lag > 260. ? 270. : 192.));       // from 198 on it is a jog
            Pair.bStood = Pair.bWord = false;
        }
        else if (!Pair.bStood && FVector::DistSquared2D(P, Place) > FMath::Square(65.))
        {
            With->Phase = 0.f;
            With->Goal = Place + (Place - P).GetSafeNormal2D() * 55.;
            Move->MaxWalkSpeed = 115.f;
        }
        else if (Leads->Phase > 0.f || !Pair.bStood)
        {
            With->Phase = 1.f;
            if (!Pair.bStood)
            {
                Pair.bStood = true;
                Pair.bWord = FMath::FRand() < .55f && Leads->FacesFor <= 0.f && Leads->Phase > 0.f && Leads->Phase < 5.f;        // they stop for a while
                if (Pair.bWord) Leads->Phase = Leads->FacesFor = FMath::FRandRange(7.f, 14.f);
                if (Pair.bWord) Leads->Faces = P;
                Pair.NextWord = Now + .8;
            }
            if (With->FacesFor <= 0.f)
            {
                With->Faces = Leads->FacesFor > 0.f && !Pair.bWord ? P + (Leads->Faces - L) : L;       // the same way as he, when he looks at something
                With->FacesFor = 1.5f;
            }
        }
        if (Now < Pair.NextWord || FVector::DistSquared(P, Eyes) > FMath::Square(4500.)) continue;
        APalmPed* const Says = FMath::RandBool() ? Leads : With;
        APalmPed* const Hears = Says == Leads ? With : Leads;
        Pair.NextWord = Now + (Pair.bWord ? FMath::FRandRange(2.4f, 4.f) : FMath::FRandRange(3.5f, 8.f));
        if (Pair.bWord && !Says->Motion.IsGesturing()) Says->Motion.Gesture(TEXT("Talk"));
        if (UPalmReact* const React = UPalmReact::Of(GetWorld()))
        {
            React->Notice(*Says, Hears, FVector::ZeroVector, 2.6f);
            if (Pair.bWord || FMath::RandBool()) React->Notice(*Hears, Says, FVector::ZeroVector, 3.f);
        }
    }
}

// Two who come towards each other each keep a little to the right; so do they before the player.
void UPalmLife::Pass(double Now)
{
    struct FGoes { FMan* Man; FVector P, Way; };
    TArray<FGoes, TInlineAllocator<32>> Go;
    const bool bOvertakes = CVarOvertake.GetValueOnGameThread() != 0;
    for (FMan& Man : Men)
    {
        APalmPed* const Ped = Man.Ped.Get();
        if (!Ped) continue;
        if (Ped->Swerve != 0.f && Now > Man.SwerveUntil && Man.Job != EJob::Strolls && !Ped->bScared) Ped->Swerve = 0.f;
        if (Man.SlowUntil > 0. && (Now >= Man.SlowUntil || !bOvertakes))        // on at his own pace, unless something else has changed it
        {
            Man.SlowUntil = 0.;
            if (UCharacterMovementComponent* const Move = Ped->GetCharacterMovement(); FMath::Abs(Move->MaxWalkSpeed - Man.Slow) < 1.f) Move->MaxWalkSpeed = Man.Full;
        }
        const FVector P = Ped->GetActorLocation();
        if (Man.Job == EJob::Strolls || Man.Job == EJob::Crosses || Man.Job == EJob::Shelters || Ped->IsOfficer() || !Ped->IsAvailable() || Ped->FleeLeft > 0.f || Ped->Phase > 0.f || FVector::DistSquared(P, Eyes) > FMath::Square(4500.)) continue;
        const bool bHeld = Ped->GetVelocity().SizeSquared2D() < 2500.;      // against somebody's back, perhaps
        if (bHeld && (!bOvertakes || FVector::DistSquared2D(Ped->Goal, P) < FMath::Square(150.))) continue;
        Go.Add({&Man, P, bHeld ? (Ped->Goal - P).GetSafeNormal2D() : Ped->GetVelocity().GetSafeNormal2D()});
    }
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const ACharacter* const Him = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
    if (Him && Him->GetVelocity().SizeSquared2D() > 2500.) Go.Add({nullptr, Him->GetActorLocation(), Him->GetVelocity().GetSafeNormal2D()});
    for (int32 I = 0; I < Go.Num(); ++I)
        for (int32 K = I + 1; K < Go.Num(); ++K)
        {
            const FVector To = Go[K].P - Go[I].P;
            if (FVector::DotProduct(Go[I].Way, Go[K].Way) > -.4 || To.SizeSquared2D() > FMath::Square(380.) || FMath::Abs(To.Z) > 80. || FVector::DotProduct(To, Go[I].Way) < 40. || FMath::Abs(FVector::DotProduct(To, Aside(Go[I].Way))) > 80.) continue;
            for (const int32 Which : {I, K})
            {
                FMan* const Man = Go[Which].Man;
                if (!Man) continue;
                const FVector There = Go[Which].P + Go[Which].Way * 150. + Aside(Go[Which].Way) * 60.;
                double Off = 1.e9;
                if (PalmBeachTraffic::OnCarriageway(There.X, There.Y, &Off) || Off < 30.) continue;       // the other one does it
                Man->Ped->Swerve = 19.f;
                Man->SwerveUntil = Now + .8;
            }
        }
    if (CVarRound.GetValueOnGameThread() == 0 || Men.IsEmpty()) return;
    struct FOther { const APalmPed* Ped; FVector P, V; };
    TArray<FOther, TInlineAllocator<64>> Others;
    if (bOvertakes)
    {
        for (const FMan& Man : Men)
            if (const APalmPed* const Ped = Man.Ped.Get(); Ped && !Ped->IsHidden() && Ped->IsAvailable() && FVector::DistSquared(Ped->GetActorLocation(), Eyes) < FMath::Square(4900.)) Others.Add({Ped, Ped->GetActorLocation(), Ped->GetVelocity()});
        if (Him) Others.Add({nullptr, Him->GetActorLocation(), Him->GetVelocity()});
    }
    int32 Sweeps = 0;
    // All who stand or go more slowly before him are one obstacle: along its left or its right side, whichever is nearer and free, and he keeps to that until he is past the last of them.
    const auto GoesPast = [&](const FGoes& Each)
    {
        APalmPed& Ped = *Each.Man->Ped;
        UCharacterMovementComponent* const Move = Ped.GetCharacterMovement();
        bool bLeads = false;
        if (MateOf(Ped, bLeads)) return false;
        const double Wish = Each.Man->SlowUntil > 0. ? Each.Man->Full : Move->MaxWalkSpeed;
        const FVector Right = Aside(Each.Way);
        constexpr double Clear = 84.;
        struct FSpot { double Ahead, Side; };
        TArray<FSpot, TInlineAllocator<12>> Slow, Comes;
        double Near = 1.e9, Least = Wish;
        for (const FOther& Other : Others)
        {
            const FVector To = Other.P - Each.P;
            const double Ahead = FVector::DotProduct(To, Each.Way), Side = FVector::DotProduct(To, Right), Goes = FVector::DotProduct(Other.V, Each.Way);
            if (Other.Ped == &Ped || Ahead < -20. || Ahead > 620. || FMath::Abs(Side) > 260. || FMath::Abs(To.Z) > 90.) continue;
            if (Goes < -45.) { Comes.Add({Ahead, Side}); continue; }
            if (Ahead > 340. || Goes > Wish - 18. || FVector::DistSquared2D(Ped.Goal, Other.P) < FMath::Square(170.)) continue;       // to whom he goes, he goes
            Slow.Add({Ahead, Side});
            if (FMath::Abs(Side) < 70. && Ahead < Near) { Near = Ahead; Least = FMath::Max(0., Goes); }
        }
        if (Near > 1.e8) return false;
        const double First = Now < Each.Man->PassUntil && Each.Man->PassSide != 0.f ? Each.Man->PassSide : 0.;
        double Shift[2] = {0., 0.};
        for (const int32 K : {0, 1})        // to the right, to the left
            for (bool bAgain = true; bAgain;)
            {
                bAgain = false;
                for (const FSpot& It : Slow)
                    if (FMath::Abs(Shift[K] - It.Side) < Clear - .5) { Shift[K] = It.Side + (K == 0 ? Clear : -Clear); bAgain = true; }
            }
        const int32 Better = First > 0. ? 0 : First < 0. ? 1 : Shift[0] <= -Shift[1] ? 0 : 1;
        for (const int32 K : {Better, 1 - Better})
        {
            const double To = Shift[K], Reach = FMath::Clamp(Near, 90., 220.);
            const FVector By = Each.P + Each.Way * Reach + Right * To;
            double Off = 1.e9;
            if (FMath::Abs(To) > 290. || PalmBeachTraffic::OnCarriageway(By.X, By.Y, &Off) || Off < 32. || Comes.ContainsByPredicate([To](const FSpot& It) { return FMath::Abs(It.Side - To) < 68.; })) continue;
            FHitResult Hit;
            if (++Sweeps > 6 || GetWorld()->SweepSingleByObjectType(Hit, Each.P + FVector(0., 0., 8.), By + FVector(0., 0., 8.), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(27.f, 52.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmLifePast), false, &Ped))) continue;
            Ped.Swerve = float(FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(To), FMath::Max(Near - 25., 60.))), 4., 40.)) * (K == 0 ? 1.f : -1.f);
            Each.Man->SwerveUntil = Now + .45;
            Each.Man->PassSide = K == 0 ? 1.f : -1.f;
            WentPast += Now >= Each.Man->PassUntil;
            Each.Man->PassUntil = Now + 1.4;
            return true;
        }
        if (Least <= 40.) return false;
        if (Near < 210.)        // nowhere just now: behind them, at their pace
        {
            if (Each.Man->SlowUntil <= 0.) { Each.Man->Full = Move->MaxWalkSpeed; ++HeldUp; }
            Each.Man->Slow = Move->MaxWalkSpeed = float(FMath::Max(60., Least * (Near < 130. ? .85 : 1.)));
            Each.Man->SlowUntil = Now + .6;
        }
        return true;
    };
    // Somebody who stands there, the player too: past him with an arm's length between them, on the side where he is less in the way.
    TArray<FVector, TInlineAllocator<48>> Stand;
    if (Him && Him->GetVelocity().SizeSquared2D() <= 2500.) Stand.Add(Him->GetActorLocation());
    for (const FMan& Man : Men)
        if (const APalmPed* const Ped = Man.Ped.Get(); Ped && !Ped->IsHidden() && Ped->GetVelocity().SizeSquared2D() < 900. && FVector::DistSquared(Ped->GetActorLocation(), Eyes) < FMath::Square(4700.)) Stand.Add(Ped->GetActorLocation());
    for (const FGoes& Each : Go)
    {
        if (!Each.Man || Each.Man->Job != EJob::None || Each.Man->Ped->bTaken || Each.Man->Ped->bScared || Each.Man->Ped->bChasing || (Each.Man->Ped->Swerve != 0.f && !(bOvertakes && Now < Each.Man->PassUntil))) continue;       // who goes to a chair or a door has his way already
        if (bOvertakes && GoesPast(Each)) continue;
        double Next = 270.;
        for (const FVector& There : Stand)
        {
            const FVector To = There - Each.P;
            const double Ahead = FVector::DotProduct(To, Each.Way), Side = FVector::DotProduct(To, Aside(Each.Way));
            if (Ahead < 40. || Ahead > Next || FMath::Abs(Side) > 74. || FMath::Abs(To.Z) > 90. || FVector::DistSquared2D(Each.Man->Ped->Goal, There) < FMath::Square(170.)) continue;       // to whom he goes, he goes
            const double Turned = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(86. - FMath::Abs(Side), FMath::Max(Ahead - 45., 45.))), 8., 38.);
            for (const double Way : {Side > 0. ? -1. : 1., Side > 0. ? 1. : -1.})
            {
                const FVector By = Each.P + Each.Way * Ahead + Aside(Each.Way) * (Side + Way * 86.);
                double Off = 1.e9;
                if (PalmBeachTraffic::OnCarriageway(By.X, By.Y, &Off) || Off < 25.) continue;
                Next = Ahead;
                Each.Man->Ped->Swerve = float(Turned * Way);
                Each.Man->SwerveUntil = Now + .5;
                break;
            }
        }
    }
    // A tree or a lamp post: round it, and not against it until he turns back. A few of them each time.
    int32 Looked = 0;
    for (int32 N = 0; N < Men.Num() && Looked < 4; ++N)
    {
        RoundNo = (RoundNo + 1) % Men.Num();
        FMan& Man = Men[RoundNo];
        APalmPed* const Ped = Man.Ped.Get();
        if (!Ped || Man.Job != EJob::None || !Ped->IsAvailable() || Ped->IsHidden() || Ped->bTaken || Ped->bScared || Ped->bChasing || Ped->FleeLeft > 0.f || Ped->Phase > 0.f || Ped->Swerve != 0.f) continue;
        const FVector P = Ped->GetActorLocation(), To = Ped->Goal - P;
        if (To.SizeSquared2D() < FMath::Square(150.) || FVector::DistSquared(P, Eyes) > FMath::Square(4500.)) continue;
        ++Looked;
        const float Turned = Around(*Ped, To.GetSafeNormal2D(), FMath::Min(200., To.Size2D() - 40.));
        if (Turned == 0.f) continue;
        Ped->Swerve = Turned;
        Man.SwerveUntil = Now + .7;
    }
}

// ---- What they mind.

// Measured anew, and at once: his pace is otherwise given to him when he sets out.
void UPalmLife::Repace(FMan& Man)
{
    APalmPed* const Ped = Man.Ped.Get();
    const float Had = Ped ? Ped->Pace : 0.f;
    Measure(Man);
    if (Had > 0.f && Ped->FleeLeft <= 0.f && !Ped->IsTaken() && !Ped->bChasing && !Ped->bAsked) Ped->GetCharacterMovement()->MaxWalkSpeed *= Ped->Pace / Had;
}

bool UPalmLife::Duck(FMan& Man, double Now)
{
    APalmPed* const Ped = Man.Ped.Get();
    if (!Ped || !Ped->IsAvailable() || Ped->IsOfficer() || GuestOf(Ped) || Man.Job == EJob::Ducks || Man.Job == EJob::Calls || Ped->IsHidden() || PalmBeachTraffic::OnCarriageway(Ped->GetActorLocation().X, Ped->GetActorLocation().Y)) return false;
    if (Man.Job != EJob::None) Quit(*Ped, true);
    Ped->FleeLeft = 0.f;
    Plant(*Ped, float(Ped->GetActorRotation().Yaw));
    Ped->FacesFor = 0.f;
    Man.Job = EJob::Ducks;
    Man.Pose = EPalmPose::Cower;
    Man.Until = Now + 3.5 + 4.5 * Man.Seed;
    Man.NotDuck = Now + 40.;
    ++Ducked;
    UE_LOG(LogTemp, Display, TEXT("PALM_LIFE ducks %d t=%.1f"), Ped->GetRosterIndex(), Now);
    return true;
}

// Nobody runs for his health in a jacket or in long good trousers. The cloth is told by its name, as the wardrobe does.
static bool IsDressedToRun(const USkeletalMesh& Figure)
{
    bool bLight = false;
    for (const FSkeletalMaterial& Each : Figure.GetMaterials())
    {
        const FString Its = Each.MaterialSlotName.ToString() + (Each.MaterialInterface ? Each.MaterialInterface->GetName() : FString());
        if (Its.Contains(TEXT("Hidden"))) continue;
        for (const TCHAR* const Not : {TEXT("Jacket"), TEXT("Coat"), TEXT("Pants_Classic"), TEXT("Vest"), TEXT("Puff"), TEXT("Bomber")}) if (Its.Contains(Not)) return false;
        for (const TCHAR* const Is : {TEXT("Shorts"), TEXT("Sport"), TEXT("TShirt"), TEXT("Jersey")}) bLight |= Its.Contains(Is);
    }
    return bLight;
}

void UPalmLife::Mind(double Now)
{
    const bool bMinds = CVarMind.GetValueOnGameThread() != 0;
    const FPalmCityState& City = PalmCity::Now(this);
    const bool bWas = bRains;
    bRains = bMinds && City.Rain > (bRains ? .08f : .2f);
    const int32 Had = Umbrellas;
    Umbrellas = FMath::Clamp(CVarUmbrellas.GetValueOnGameThread(), 0, 10);
    if (bWas != bRains || (bRains && Had != Umbrellas))
    {
        int32 With = 0;
        for (FMan& Man : Men)
        {
            Repace(Man);
            With += HasUmbrella(Man);
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_LIFE rain=%d umbrellas=%d of %d t=%.1f"), bRains ? 1 : 0, With, Men.Num(), Now);
    }

    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const FVector Him = PC && PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : Eyes;
    bool bBang = false;
    PalmCity::Since(this, SeenEvents, [&](const FPalmEvent& Event) { bBang |= Event.Kind == EPalmEvent::Shot || Event.Kind == EPalmEvent::Blast || Event.Kind == EPalmEvent::Collapse; });
    if (bBang && bMinds && !UPalmFear::IsOn())       // there it is part of what each of them does about it
    {
        int32 Low = 0;
        for (const FMan& Man : Men) Low += Man.Job == EJob::Ducks;
        for (FMan& Man : Men)
        {
            const APalmPed* const Ped = Man.Ped.Get();
            if (!Ped || Low >= 5 || Now < Man.NotDuck || (Man.Hash >> 11) % 100 >= 34) continue;
            const double Far = FVector::DistSquared2D(Ped->GetActorLocation(), City.BangWhere), FromHim = FVector::DistSquared2D(Ped->GetActorLocation(), Him);
            if (Ped->FleeLeft <= 0.f || Far < FMath::Square(800.) || Far > FMath::Square(4500.) || FromHim < FMath::Square(800.)) continue;       // close by they run
            Man.NotDuck = Now + 40.;
            Low += Duck(Man, Now);
        }
    }
    const double Quiet = PalmCity::QuietFor(this);
    for (FMan& Man : Men)
    {
        if (Man.Job != EJob::Ducks) continue;
        APalmPed* const Ped = Man.Ped.Get();
        if (!Ped) continue;
        const bool bNear = FVector::DistSquared2D(Ped->GetActorLocation(), Him) < FMath::Square(600.);
        if (Ped->FleeLeft > 0.f && Ped->IsAvailable() && Quiet < .7 && Now < Man.Until && !bNear) { Ped->FleeLeft = 0.f; Ped->Phase = 1.e6f; }       // one more bang does not get him up
        const bool bUpset = IsUpset(*Ped, Ped->FleeLeft, Ped->bFollowing || Ped->ReplyState != APalmPed::EReplyState::None);
        if (Ped->IsAvailable() && !bUpset && Now < Man.Until && bMinds) continue;
        Quit(*Ped, Ped->IsAvailable());
        if (Ped->IsAvailable() && Ped->FleeLeft <= 0.f && Quiet < 14.) Ped->Alarm(City.BangWhere);
    }

    if (Now < NextJog) return;
    NextJog = Now + 1.;
    const bool bJogs = CVarWalks.GetValueOnGameThread() != 0 && !bRains && !PalmCity::IsNight(this), bDressed = CVarOvertake.GetValueOnGameThread() != 0;
    int32 Looked = 0;
    for (FMan& Man : Men)
    {
        const APalmPed* const Ped = Man.Ped.Get();
        if (!Ped || Ped == Subject.Get() || Ped->GetRole() != EPalmRole::Resident || Man.Job != EJob::None) continue;
        bool bWants = bJogs && !Man.bGuest && Man.Carries == EPalmProp::None && (Man.Hash % 5 == 2 || (bDressed && Man.Hash % 5 == 3 && !HasBag(Man))) && !Pairs.ContainsByPredicate([Ped](const FPair& Each) { return Each.Leads.Get() == Ped; });
        if (const USkeletalMesh* const Figure = bWants && bDressed && Ped->Outfit ? Ped->Outfit->GetSkeletalMeshAsset() : nullptr)
        {
            if (Man.Clothes != Figure && Looked < 2)        // a score of names to read, so not all of them at once
            {
                ++Looked;
                Man.Clothes = Figure;
                Man.bLight = IsDressedToRun(*Figure);
            }
            bWants = Man.Clothes == Figure ? Man.bLight : Man.bJogs;
        }
        if (bWants == Man.bJogs) continue;
        Man.bJogs = bWants;
        Repace(Man);
    }
}

// What is far away need not be fine. A quarter of them at a time; whoever changes is given to the renderer anew, so there is a margin.
void UPalmLife::Cheap(bool bOn)
{
    for (int32 I = bOn ? Quarter : 0; I < Men.Num(); I += bOn ? 4 : 1)
    {
        FMan& Man = Men[I];
        APalmPed* const Ped = Man.Ped.Get();
        USkeletalMeshComponent* const Seen = Ped ? Ped->Outfit.Get() : nullptr;
        if (!Seen) continue;
        const double Far = FVector::Distance(Ped->GetActorLocation(), Eyes) * Zoom;
        const bool bFar = bOn && Far > (Man.bFar ? 3300. : 3800.);
        if (bFar == Man.bFar) continue;
        Man.bFar = bFar;
        if (bFar)
        {
            Man.bRays = Seen->bVisibleInRayTracing;
            if (const USkeletalMesh* const Mesh = Seen->GetSkeletalMeshAsset()) Seen->OverrideMinLOD(FMath::Min(2, Mesh->GetLODNum() - 1));
        }
        else
        {
            // The renderer holds on to the limit until it is given him anew, and a finer form than that ends the game. Giving him his shadow back does that
            // too, but not if somebody else has done so already.
            Seen->bOverrideMinLod = false;
            Seen->MarkRenderStateDirty();
        }
        Seen->SetCastShadow(!bFar);
        Seen->SetVisibleInRayTracing(!bFar && Man.bRays);
    }
}

// ---- All of it.

void UPalmLife::Street(const FVector& At, const FVector& Ahead, bool bCovered, double Now)
{
    const bool bDoors = CVarDoors.GetValueOnGameThread() != 0, bMusic = CVarBusker.GetValueOnGameThread() != 0, bWalks = CVarWalks.GetValueOnGameThread() != 0;
    Mind(Now);
    const bool bWalls = CVarWalls.GetValueOnGameThread() != 0;
    for (int32 I = Scenes.Num() - 1; I >= 0; --I) if (Scenes[I].Kind == EScene::Music ? !bMusic : Scenes[I].Kind == EScene::Wall ? !bWalls : !bDoors) End(I);
    if (!bMusic)
        for (FMan& Man : Men)
        {
            if (!Man.bMoved || Man.Job != EJob::None) continue;
            Man.bMoved = false;
            if (Man.Ped.IsValid() && Man.Ped->IsAvailable()) Man.Ped->Resettle(Man.Home, Man.Along);
        }
    if (!bWalks) while (Pairs.Num())
    {
        APalmPed* const With = Pairs.Last().With.Get();
        if (!With) { Pairs.Pop(); continue; }
        const int32 Had = Pairs.Num();
        Quit(*With, With->IsAvailable());
        if (Pairs.Num() == Had) Pairs.Pop();
    }
    Direct(Now);
    LightSong();
    if (!Groups() && Parties.Num())       // switched off: two and two, as before
    {
        Parties.Reset();
        for (int32 I = Pairs.Num() - 1; I >= 0; --I)
        {
            I = FMath::Min(I, Pairs.Num() - 1);
            APalmPed* const With = Pairs[I].With.Get();
            const auto Leads = Pairs[I].Leads;
            if (FMan* const Man = ManOf(With)) Man->Adds = EPalmPose::None;
            if (FMan* const Man = ManOf(Leads.Get())) { Man->Adds = EPalmPose::None; OwnPace(*Man); }
            int32 First = 0;
            while (Pairs[First].Leads != Leads) ++First;
            if (With && First < I) Quit(*With, With->IsAvailable());
        }
    }
    Cross(Ahead, Now);
    Rain(Now);
    if (Groups()) Together(Now); else Stroll(Now);
    Visit(At, Ahead, Now);
    if (bWalks && Now >= NextPass)
    {
        NextPass = Now + .25;
        Pass(Now);
    }
    if (!bWalks) for (const FMan& Man : Men) if (Man.Ped.IsValid() && Man.Ped->Swerve != 0.f && !Man.Ped->bScared) Man.Ped->Swerve = 0.f;       // Pass is not there to end it
    Cheap(CVarCheap.GetValueOnGameThread() != 0);
    if (!Levels.IsEmpty() || Men.Num() < 8 || (!bCovered && !bCut && !bNewLens && Now < NextScene) || PalmCity::QuietFor(this) < 12.) return;
    NextScene = Now + .5;
    if (Front(At, Ahead, bCovered, Now) && !bCovered && !bCut) return;

    const bool bDark = PalmCity::IsNight(this), bEvening = bDark || IsEvening(this);
    const auto Have = [this](EScene Kind) { int32 Out = 0; for (const FScene& Each : Scenes) Out += Each.Kind == Kind; return Out; };
    for (int32 Round = 0; Round < (bCovered ? 2 : bCut ? 4 : 1); ++Round)
    {
        bool bDid = false;
        if (!bRains && (bCut ? Round == 0 : SceneNo % 3 != 1))       // after a cut one group a frame, and who stands there
        {
            const int32 WantDoors = !bDoors ? 0 : bDark ? 2 : bEvening ? 1 : 0;
            if (bMusic && Have(EScene::Music) < 1) bDid = Make(EScene::Music, At, Ahead, bCovered, Now);
            if (!bDid && Have(EScene::Door) < WantDoors) bDid = Make(EScene::Door, At, Ahead, bCovered, Now);
            if (!bDid && bWalls && Have(EScene::Wall) < 1 && (bCovered || bCut || Now >= NextWall))
            {
                bDid = Make(EScene::Wall, At, Ahead, bCovered, Now);
                NextWall = Now + 2.;        // not everywhere is there a wall for it
            }
            if (!bDid && bDoors && Have(EScene::Talk) < 1 + (bDark && Have(EScene::Door) == 0)) bDid = Make(EScene::Talk, At, Ahead, bCovered, Now);
        }
        else if (bRains && bDoors && Shares() && (bCut ? Round == 0 : SceneNo % 3 != 1) && Have(EScene::Talk) < 2) bDid = Make(EScene::Talk, At, Ahead, bCovered, Now);
        if (!bDid) bDid = Join(bCovered, Now);
        if (!bDid && bWalks && !bCut && Groups()) { if (Parties.Num() < MostParties()) Gather(At, bCovered, Now); }
        else if (!bDid && bWalks && !bCut && Pairs.Num() < (bDark ? MostPairs : bEvening ? 4 : 3)) Company(At, bCovered, Now);
    }
}

void UPalmLife::StreetOver()
{
    const bool bWet = bRains;
    bRains = false;
    DoorsOver();
    while (Scenes.Num()) End(Scenes.Num() - 1);
    LightSong();
    for (int32 I = 0; I < Men.Num(); ++I)
    {
        FMan& Man = Men[I];
        APalmPed* const Ped = Man.Ped.Get();
        if (!Ped) continue;
        if (Man.Job != EJob::None) Quit(*Ped, Ped->IsAvailable());
        Man.Adds = EPalmPose::None;
        Ped->Swerve = 0.f;
        if (bWet || Man.bJogs)       // nobody hurries or jogs any more
        {
            Man.bJogs = false;
            Repace(Man);
        }
        if (!Man.bMoved) continue;
        Man.bMoved = false;
        if (Ped->IsAvailable()) Ped->Resettle(Man.Home, Man.Along);
    }
    Pairs.Reset();
    Parties.Reset();
    Crossers.Reset();
    Wets.Reset();
    Cheap(false);
}

void UPalmLife::ReportStreet() const
{
    int32 Kinds[int32(EScene::Count)] = {}, Jogs = 0, Far = 0, Good = 0, Close = 0, Ways = 0, Free = 0, Before = 0, Under = 0;
    for (const FScene& Each : Scenes) ++Kinds[int32(Each.Kind)];
    for (const FMan& Each : Men)
    {
        Jogs += Each.bJogs;
        Far += Each.bFar;
        if (!Each.Ped.IsValid() || FVector::DistSquared(Each.Ped->GetActorLocation(), Eyes) > FMath::Square(6000.)) continue;
        ++Close;
        const bool bBefore = InPicture(Each.Ped->GetActorLocation()) && PalmBeachWalk::InSight(GetWorld(), Each.Ped->GetActorLocation());
        Before += bBefore;
        Under += bBefore && Each.Pose == EPalmPose::Umbrella;
    }
    for (const FDoor& Each : Doors) Good += Each.Known == 1;
    for (const FEntry& Each : Entries) { Ways += Each.Known == 1; Free += Each.Known == 1 && Each.Frame.IsEmpty(); }
    int32 Three = 0, Ready = 0;
    for (const FParty& Each : Parties) Three += Algo::CountIf(Pairs, [&Each](const FPair& His) { return His.Leads == Each.Leads; }) > 1;
    for (const FCrossing& Each : Crossings) Ready += Each.Known == 1;
    UE_LOG(LogTemp, Display, TEXT("PALM_LIFE together groups=%d of three or four=%d crossings=%d good=%d crossing=%d crossed=%d hurried=%d turned_back=%d under_roofs=%d went_under=%d"), Parties.Num(), Three, Crossings.Num(), Ready, Crossers.Num(), Crossed, Hurried, TurnedBack, Wets.Num(), WentUnder);
    UE_LOG(LogTemp, Display, TEXT("PALM_LIFE houses with_wings=%d looked_at_and_good=%d open_to_the_player=%d on_the_way=%d went_in=%d came_out=%d"), Entries.Num(), Ways, Free, Calls.Num(), WentIn, CameOut);
    UE_LOG(LogTemp, Display, TEXT("PALM_LIFE street doors=%d (good so far %d) groups door=%d talk=%d music=%d wall=%d standing=%d of them guests=%d pairs=%d jog=%d ducked=%d joined=%d coarse=%d within_60m=%d in_the_picture=%d under_umbrellas=%d wanted=%d invited=%d room=%.2f dark=%.2f rain=%d went_past=%d held_up=%d"),
        Doors.Num(), Good, Kinds[0], Kinds[1], Kinds[2], Kinds[3], Standing(true) + Standing(false), Standing(true), Pairs.Num(), Jogs, Ducked, Joined, Far, Close, Before, Under, Wanted(), Invited, Room, PalmCity::Dark(this), bRains ? 1 : 0, WentPast, HeldUp);
}

bool UPalmLife::FilmStreet(const FString& What, TArray<const APalmPed*, TInlineAllocator<8>>& Who, double Now)
{
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const FVector Here = PC->GetPawn()->GetActorLocation();
    bFilmGoes = What == TEXT("pair") || What == TEXT("jog") || What == TEXT("bag");
    const bool bDoor = What == TEXT("door"), bTalk = What == TEXT("talk"), bMusic = What == TEXT("busker"), bWall = What == TEXT("wall");
    if (bDoor || bTalk || bMusic || bWall)
    {
        const EScene Kind = bDoor ? EScene::Door : bTalk ? EScene::Talk : bWall ? EScene::Wall : EScene::Music;
        const auto Nearest = [this, Kind, &Here]
        {
            int32 Best = INDEX_NONE;
            for (int32 I = 0; I < Scenes.Num(); ++I)
                if (Scenes[I].Kind == Kind && FVector::DistSquared2D(Scenes[I].At, Here) < FMath::Square(9000.) && (Best == INDEX_NONE || FVector::DistSquared2D(Scenes[I].At, Here) < FVector::DistSquared2D(Scenes[Best].At, Here))) Best = I;
            return Best;
        };
        int32 Best = Nearest();
        if (Best == INDEX_NONE)
        {
            // For the picture one is made here and now, whoever may see it.
            for (int32 I = Scenes.Num() - 1; I >= 0; --I) if (Scenes[I].Kind == Kind || Scenes.Num() >= MostScenes) End(I);
            for (int32 Try = 0; Try < 6 && Best == INDEX_NONE; ++Try) if (Make(Kind, Here, Here, true, Now)) Best = Nearest();
        }
        if (Best == INDEX_NONE) return true;
        Crowd(Scenes[Best], Now);
        for (const FPlace& Place : Scenes[Best].Places)
            if (Place.Ped.IsValid() && Who.Num() < 8) Who.Add(Place.Ped.Get());
        return true;
    }
    if (What == TEXT("enter")) return FilmDoor(Here, Who, Now);
    if (What == TEXT("pair") && Groups())        // rather three or four than two
    {
        const auto Nearest = [this, &Here](int32 Least)
        {
            APalmPed* Best = nullptr;
            for (const FParty& Each : Parties)
            {
                APalmPed* const Ped = Each.Leads.Get();
                if (!Ped || Ped->IsTaken() || Algo::CountIf(Pairs, [Ped](const FPair& His) { return His.Leads.Get() == Ped; }) < Least || FVector::DistSquared2D(Ped->GetActorLocation(), Here) > FMath::Square(9000.)) continue;
                if (!Best || FVector::DistSquared2D(Ped->GetActorLocation(), Here) < FVector::DistSquared2D(Best->GetActorLocation(), Here)) Best = Ped;
            }
            return Best;
        };
        APalmPed* Best = Nearest(2);
        if (!Best && Gather(Here, true, Now, 3)) { Together(Now); Best = Nearest(2); }
        if (!Best) Best = Nearest(1);
        FVector On, Along;
        if (!Best && PalmBeachWalk::StripNear(Here, 4000., On, Along))      // all of them are busy: some are taken from what they do
        {
            const FMan* const Leads = CastOf(3, On + FVector(0., 0., Waist) + Along * (FVector::DistSquared2D(On, Here) < FMath::Square(500.) ? 700. : 0.), Along, Now);
            Together(Now);
            if (Leads) Best = Nearest(1);
        }
        if (!Best) return true;
        Who.Add(Best);
        for (const FPair& Each : Pairs) if (Each.Leads.Get() == Best && Each.With.IsValid() && Who.Num() < 8) Who.Add(Each.With.Get());
        Subject = Best;
        return true;
    }
    if (What == TEXT("pair"))
    {
        const auto Nearest = [this, &Here]
        {
            const FPair* Best = nullptr;
            for (const FPair& Each : Pairs)
                if (Each.Leads.IsValid() && Each.With.IsValid() && (!Best || FVector::DistSquared2D(Each.Leads->GetActorLocation(), Here) < FVector::DistSquared2D(Best->Leads->GetActorLocation(), Here))) Best = &Each;
            return Best;
        };
        const FPair* Best = Nearest();
        if ((!Best || FVector::DistSquared2D(Best->Leads->GetActorLocation(), Here) > FMath::Square(9000.)) && Pairs.Num() < MostPairs + 1 && Company(Here, true, Now)) Best = Nearest();
        if (Best)
        {
            Who.Add(Best->Leads.Get());
            Who.Add(Best->With.Get());
            Subject = Best->Leads;
        }
        return true;
    }
    if (What == TEXT("bag"))        // rather one who is on his way than one who stands
    {
        const FMan* Best = nullptr;
        const auto Off = [&Here](const FMan& Man) { return FVector::DistSquared2D(Man.Ped->GetActorLocation(), Here) + (Man.Ped->Phase > 0.f ? 4.e6 : 0.); };
        for (const FMan& Man : Men)
            if (Man.Job == EJob::None && HasBag(Man) && Man.Ped->IsAvailable() && !Man.Ped->IsHidden() && (!Best || Off(Man) < Off(*Best))) Best = &Man;
        if (!Best) return true;
        Who.Add(Best->Ped.Get());
        Subject = Best->Ped;
        return true;
    }
    if (What == TEXT("jog"))
    {
        FMan* Best = nullptr;
        for (FMan& Man : Men)
            if (IsIdle(Man, Now) && !Man.bGuest && Man.Ped->GetRole() == EPalmRole::Resident && Man.Ped->Phase <= 0.f && (!Best || FVector::DistSquared2D(Man.Ped->GetActorLocation(), Here) - (Man.bJogs ? 1.e7 : 0.) < FVector::DistSquared2D(Best->Ped->GetActorLocation(), Here) - (Best->bJogs ? 1.e7 : 0.))) Best = &Man;
        if (!Best) return true;
        Best->bJogs = true;
        Best->Pose = EPalmPose::None;
        Best->Carries = EPalmProp::None;
        Measure(*Best);
        Best->Ped->GetCharacterMovement()->MaxWalkSpeed = 250.f;
        Who.Add(Best->Ped.Get());
        Subject = Best->Ped;
        return true;
    }
    if (What != TEXT("duck")) return false;
    for (int32 N = 0; N < 3; ++N)
    {
        FMan* Best = nullptr;
        for (FMan& Man : Men)
            if (IsIdle(Man, Now) && (!Best || FVector::DistSquared2D(Man.Ped->GetActorLocation(), Here) < FVector::DistSquared2D(Best->Ped->GetActorLocation(), Here))) Best = &Man;
        if (!Best || (N > 0 && FVector::DistSquared2D(Best->Ped->GetActorLocation(), Who[0]->GetActorLocation()) > FMath::Square(500.)) || !Duck(*Best, Now)) break;
        Best->Until = Now + 9.;
        Who.Add(Best->Ped.Get());
    }
    return true;
}
