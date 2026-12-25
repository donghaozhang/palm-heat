#include "PalmLife.h"
#include "PalmCityState.h"
#include "PalmLightPlan.h"
#include "PalmMapBeachTraffic.h"
#include "PalmMapBeachWk.h"
#include "PalmMotion.h"
#include "PalmPed.h"
#include "PalmReact.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"

#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

// The part of UPalmLife for those who have to do with the road and the rain. Over the road: beside a junction with lights, from kerb to kerb. He comes to the kerb,
// looks left and right, waits for the cars to have red and to stop, and goes; a car that comes all the same he lets by, or he runs out of its lane. Out of the
// rain: who has no umbrella runs under a roof and stands there until it is over.

namespace
{
TAutoConsoleVariable<int32> CVarOverRoad(TEXT("palm.Life.Cross"), 1, TEXT("1 = beside a junction with lights some stop at the kerb, look left and right and go over the road when its cars have red; before a car that comes all the same they stop, or run out of its lane. 0 = nobody goes over a road, as before."));
TAutoConsoleVariable<int32> CVarBothWays(TEXT("palm.Life.Cross.Both"), 1, TEXT("1 = over a road one looks at more of them go, from both kerbs at the same green, each side keeping to its right, and they come to the kerb from beside the picture. 0 = two at once in the whole town, as before."));
TAutoConsoleVariable<int32> CVarUnderRoof(TEXT("palm.Life.Roofs"), 1, TEXT("1 = in the rain, who has no umbrella runs under a roof near by and stands there until it is over. 0 = he only walks faster, as before."));

constexpr double UpFromFloor = 94.;         // the middle of somebody who stands
constexpr double OffKerb = 60.;             // so far from the edge he waits
constexpr int32 MostOver = 2, MostBefore = 3, MostUnder = 14;       // MostBefore: so many more over the roads one looks at
constexpr double KeepsRight = 78.;          // from the middle of the way over: there is room for those who come the other way

FVector CrossRight(const FVector& Way) { return FVector(-Way.Y, Way.X, 0.); }
FVector HalfHull(const APalmVehicle& Car)
{
    const UBoxComponent* const Box = Cast<UBoxComponent>(Car.GetRootComponent());
    return Box ? Box->GetScaledBoxExtent() : Car.GetHullExtentOld();
}
bool IsOffRoad(const FVector& From, const FVector& To)
{
    const int32 Steps = FMath::CeilToInt32(FVector::Dist2D(From, To) / 100.) + 1;
    for (int32 I = 0; I <= Steps; ++I)
        if (const FVector At = FMath::Lerp(From, To, double(I) / Steps); PalmBeachTraffic::OnCarriageway(At.X, At.Y)) return false;
    return true;
}
bool IsFreeWay(const UWorld* World, const FVector& From, const FVector& To, const AActor* Of, double* OutFar = nullptr)
{
    FHitResult Hit;
    const bool bHit = World->SweepSingleByObjectType(Hit, From + FVector(0., 0., 8.), To + FVector(0., 0., 8.), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(28.f, 52.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmLifeOver), false, Of));
    if (OutFar) *OutFar = bHit ? Hit.Distance : FVector::Dist2D(From, To);
    return !bHit;
}
}

// ---- The crossings.

// Beside every junction with lights, over each of its roads: as far from its middle as the pavement of the other road.
void UPalmLife::FindCrossings()
{
    if (bCrossingsFound) return;
    bCrossingsFound = true;
    const auto IsRoad = [](const FVector& At) { return PalmBeachTraffic::OnCarriageway(At.X, At.Y); };
    const FVector Arms[4] = {FVector::XAxisVector, -FVector::XAxisVector, FVector::YAxisVector, -FVector::YAxisVector};
    for (int32 J = 0; J < 64; ++J)
    {
        const FVector Middle = PalmBeachTraffic::JunctionCentre(J);
        if (Middle.X > 1.e8) break;
        if (!PalmBeachTraffic::HasLights(J)) continue;
        bool bArm[4];
        for (int32 A = 0; A < 4; ++A) bArm[A] = IsRoad(Middle + Arms[A] * 1750.);
        for (int32 A = 0; A < 4; ++A)
        {
            const int32 Other = bArm[A ^ 2] ? A ^ 2 : A ^ 3;       // an arm of the road that runs across this one
            if (!bArm[A] || !bArm[Other]) continue;
            double Half = 100.;
            while (Half < 1600. && IsRoad(Middle + Arms[Other] * 1750. + Arms[A] * Half)) Half += 20.;
            FCrossing& New = Crossings.AddDefaulted_GetRef();
            New.Junction = J;
            New.Road = Arms[A];
            New.Way = Arms[A ^ 2];
            New.Middle = FVector((Middle + Arms[A] * (Half + 105.)).X, (Middle + Arms[A] * (Half + 105.)).Y, PalmBeachTraffic::RoadZ());
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_LIFE crossings=%d"), Crossings.Num());
}

// Once for each: the height of the ground tells where its two kerbs are. Can one stand there, come to them, and go from one to the other?
bool UPalmLife::Check(FCrossing& Its) const
{
    if (Its.Known) return Its.Known == 1;
    const UWorld* const World = GetWorld();
    const FCollisionObjectQueryParams Static(ECC_WorldStatic);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmLifeKerb), false);
    const double Road = PalmBeachTraffic::RoadZ();
    const auto Up = [&](const FVector& At)
    {
        FHitResult Hit;
        return World->LineTraceSingleByObjectType(Hit, FVector(At.X, At.Y, Road + 120.), FVector(At.X, At.Y, Road - 60.), Static, Query) && !Hit.bStartPenetrating ? Hit.ImpactPoint.Z - Road : -1.e3;
    };
    if (Up(Its.Middle) < -100.) return false;       // that part of the city is not there yet: another time
    Its.Known = 2;
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FVector Goes = Its.Way * (Side ? 1. : -1.);
        bool bGood = false;
        for (const double Along : {0., 80., -80., 160., -160.})
        {
            const FVector Line = Its.Middle + Its.Road * Along;
            double Edge = 240.;
            while (Edge < 1300. && Up(Line + Goes * Edge) < 7.) Edge += 40.;
            if (Edge >= 1300.) continue;
            for (int32 I = 0; I < 3 && Up(Line + Goes * (Edge - 10.)) >= 7.; ++I) Edge -= 10.;
            const FVector Waits = Line + Goes * (Edge + OffKerb);
            const double High = Up(Waits);
            if (High < 7. || High > 45.) continue;
            const FVector Kerb(Waits.X, Waits.Y, Road + High + UpFromFloor);
            if (World->OverlapAnyTestByObjectType(Kerb + FVector(0., 0., 1.), FQuat::Identity, Static, FCollisionShape::MakeCapsule(31.f, 87.f), Query)) continue;
            for (const double Deep : {330., 250., 180.})
                for (const double Aside : {0., 90., -90., 190., -190.})
                {
                    FVector Floor;
                    if (bGood || !Standable(Kerb + Goes * Deep + Its.Road * Aside, Kerb.Z - UpFromFloor, Floor, false) || !IsFreeWay(World, Floor + FVector(0., 0., UpFromFloor), Kerb, nullptr)) continue;
                    bGood = true;
                    Its.Kerb[Side] = Kerb;
                    Its.Before[Side] = Floor + FVector(0., 0., UpFromFloor);
                }
            if (bGood) break;
        }
        if (!bGood) return false;
    }
    if (!IsFreeWay(World, Its.Kerb[0], Its.Kerb[1], nullptr)) return false;
    Its.Known = 1;
    UE_LOG(LogTemp, Display, TEXT("PALM_LIFE a crossing at junction %d from=(%.0f,%.0f) to=(%.0f,%.0f)"), Its.Junction, Its.Kerb[0].X, Its.Kerb[0].Y, Its.Kerb[1].X, Its.Kerb[1].Y);
    return true;
}

// The cars of that road have red, and will have it until he is over.
bool UPalmLife::MayGo(const FCrossing& Its, double Needs) const
{
    return PalmLights::MayWalk(PalmLights::FPlan(), PalmCity::Clock(GetWorld()), 0., FVector2D(Its.Road), Needs);
}

// Seconds until a car is where he is then, if both go on like this; OutAhead: so many centimetres before him its lane begins, 0: he is in it. 1e9: none comes.
double UPalmLife::CarBefore(const FCrossing& Its, const FVector& At, const FVector& Goes, double Speed, double& OutAhead, const APalmVehicle** OutCar) const
{
    const bool bRed = PalmLights::LightAt(PalmLights::FPlan(), PalmCity::Clock(GetWorld()), 0., FVector2D(Its.Road)) == PalmLights::ELight::Red;
    double First = 1.e9;
    OutAhead = 0.;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        const APalmVehicle* const Car = Each.Get();
        if (!Car || Car->IsHidden() || Car->GetVehicleKind() == EPalmVehicleKind::Boat || Car->GetVehicleKind() == EPalmVehicleKind::Helicopter) continue;
        const FVector To = At - Car->GetActorLocation();
        const double Signed = Car->GetSignedSpeed(), V = FMath::Abs(Signed);
        if (V < 80. || To.SizeSquared2D() > FMath::Square(7000.) || FMath::Abs(To.Z) > 300.) continue;
        const FVector Nose = Car->GetActorForwardVector().GetSafeNormal2D() * (Signed < 0. ? -1. : 1.), Half = HalfHull(*Car);
        const double On = FVector::DotProduct(To, Nose), Off = FVector::DotProduct(To, CrossRight(Nose)), Closes = V - Speed * FVector::DotProduct(Goes, Nose), Leaves = Speed * FVector::DotProduct(Goes, CrossRight(Nose)), Wide = Half.Y + 55.;
        if (Closes < 40.) continue;
        // From when to when he is in the strip it drives over, and from when to when it is beside him.
        double In = 0., Out = 1.e9;
        if (FMath::Abs(Leaves) < 8.) { if (FMath::Abs(Off) > Wide) continue; }
        else
        {
            In = FMath::Max(0., (-FMath::Sign(Leaves) * Wide - Off) / Leaves);
            Out = (FMath::Sign(Leaves) * Wide - Off) / Leaves;
            if (Out <= 0.) continue;
        }
        const double Comes = FMath::Max(0., (On - Half.X - 110.) / Closes), Gone = (On + Half.X + 25.) / Closes;
        if (Gone <= 0. || FMath::Max(In, Comes) >= FMath::Min(Out, Gone)) continue;
        if (bRed && Car->IsInTraffic() && FMath::Abs(FVector::DotProduct(Nose, Its.Road)) > .7 && On - Half.X > V * V / 840. + 130.) continue;        // that one will stop for its red light
        if (FMath::Max(In, Comes) >= First) continue;
        First = FMath::Max(In, Comes);
        OutAhead = In * Speed;
        if (OutCar) *OutCar = Car;
    }
    return First;
}

bool UPalmLife::IsCrossing(const APalmPed& Ped) const
{
    for (const FCross& Each : Crossers)
    {
        if (Each.Step != 3) continue;
        const APalmPed* const Leads = Each.Ped.Get();
        if (Leads == &Ped || Pairs.ContainsByPredicate([Leads, &Ped](const FPair& His) { return His.Leads.Get() == Leads && His.With.Get() == &Ped; })) return true;
    }
    return false;
}

// ---- Who goes over.

bool UPalmLife::SendOver(FMan& Man, int32 Which, int32 From, double Now)
{
    APalmPed* const Ped = Man.Ped.Get();
    if (!Ped) return false;
    FCross& New = Crossers.AddDefaulted_GetRef();
    New.Ped = Ped;
    New.Which = Which;
    New.From = From;
    New.Since = Now;
    New.Until = Now + 8. + FVector::Dist2D(Ped->GetActorLocation(), Crossings[Which].Before[From]) / 85.;
    New.Waits = 2.6 + 2. * Man.Seed;
    New.Speed = 150.f + 20.f * Man.Seed;
    if (CVarBothWays.GetValueOnGameThread() != 0)
    {
        const FCrossing& Its = Crossings[Which];
        const FVector Near = Its.Kerb[From], Far = Its.Kerb[1 - From], Right = CrossRight((Far - Near).GetSafeNormal2D());
        double Beside = 0.;         // so far to his left goes another of his group: that one, too, stays on this side of the middle
        for (const FPair& Each : Pairs) if (Each.Leads.Get() == Ped) Beside = FMath::Max(Beside, -double(Each.Out));
        FVector Floor;
        for (const double Out : {KeepsRight + FMath::Min(Beside, 80.), KeepsRight})
        {
            const FVector Aside = Right * Out;
            if (New.Keeps > 0.f || !Standable(Near + Aside, Near.Z - UpFromFloor, Floor, false) || !Standable(Far + Aside, Far.Z - UpFromFloor, Floor, false) || !IsFreeWay(GetWorld(), Near + Aside, Far + Aside, nullptr) || !IsFreeWay(GetWorld(), Its.Before[From], Near + Aside, nullptr)) continue;
            New.Keeps = float(Out);
        }
    }
    Man.Job = EJob::Crosses;
    Man.NotOver = Now + 110.;
    Ped->bTaken = true;
    Ped->Phase = Ped->FacesFor = Ped->Swerve = 0.f;
    return true;
}

// He and those who walk with him are there from one frame to the next: only for a place that nobody sees.
void UPalmLife::Bring(FMan& Leads, const FVector& Place, const FVector& Way)
{
    const auto Put = [&Way](APalmPed& Ped, const FVector& There)
    {
        Ped.SetActorLocationAndRotation(There, Way.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
        Ped.GetCharacterMovement()->StopMovementImmediately();
        Ped.LastPosition = There;
        Ped.GetMesh()->SetComponentTickIntervalAndCooldown(0.f);
    };
    Put(*Leads.Ped, Place);
    int32 Files = 0;
    for (const FPair& Each : Pairs)
    {
        if (Each.Leads != Leads.Ped || !Each.With.IsValid()) continue;
        FVector Floor;
        const bool bRoom = Standable(Place + CrossRight(Way) * Each.Out - Way * FMath::Max(0.f, Each.Back), Place.Z - UpFromFloor, Floor, false);
        Put(*Each.With, bRoom ? Floor + FVector(0., 0., UpFromFloor) : Place - Way * (90. * ++Files));
    }
}

// A place some way behind the kerb that nobody sees, with a free way to it: beside the picture, or round the corner of the house.
bool UPalmLife::ComeFrom(const FCrossing& Its, int32 From, FVector& Out) const
{
    const FVector Before = Its.Before[From], Back = (Its.Kerb[From] - Its.Kerb[1 - From]).GetSafeNormal2D();
    const uint32 Dice = HashCombineFast(GetTypeHash(CrossNo), GetTypeHash(From));
    for (int32 I = 0, Looked = 0; I < 15 && Looked < 5; ++I)
    {
        static constexpr double Turned[5] = {0., 90., -90., 45., -45.}, Far[3] = {850., 1350., 2000.};
        const uint32 Which = (Dice + I * 7) % 15;
        const FVector There = Before + Back.RotateAngleAxis(Turned[Which % 5], FVector::UpVector) * Far[Which / 5];
        if (FVector::DistSquared2D(There, Eyes) < FMath::Square(600.) || !IsOffRoad(Before, There)) continue;
        ++Looked;
        FVector Floor;
        if (!Hidden(There) || !Standable(There, Before.Z - UpFromFloor, Floor, true) || !IsFreeWay(GetWorld(), Floor + FVector(0., 0., UpFromFloor), Before, nullptr)) continue;
        Out = Floor + FVector(0., 0., UpFromFloor);
        return true;
    }
    return false;
}

void UPalmLife::Cross(const FVector& At, double Now)
{
    for (int32 I = Crossers.Num() - 1; I >= 0; --I)
    {
        if (Over(Crossers[I], Now)) continue;
        APalmPed* const Ped = Crossers[I].Ped.Get();
        const bool bDone = Crossers[I].Step == 4;
        Crossers.RemoveAtSwap(I);
        if (!Ped) continue;
        const FVector Was = Ped->Home;
        Quit(*Ped, Ped->IsAvailable());
        if (!bDone || !Ped->MayAsk()) continue;
        if (Ped->Home.Equals(Was)) { Settle(*Ped); Ped->NextStop(); }       // a narrow road: his old walk is so near that he still has it, and he would go straight back over the road to it. He walks on this side from now on
        Ped->Phase = 0.f;        // and on he goes
    }
    if (Now < NextCross || CVarOverRoad.GetValueOnGameThread() == 0) return;
    NextCross = Now + .6;
    const bool bBoth = CVarBothWays.GetValueOnGameThread() != 0;
    int32 Elsewhere = 0;
    for (const FCross& Each : Crossers) Elsewhere += !bBoth || !Crossings.IsValidIndex(Each.Which) || !InPicture(Crossings[Each.Which].Middle);
    if (Crossers.Num() >= MostOver + (bBoth ? MostBefore : 0) || !Levels.IsEmpty() || PalmCity::QuietFor(this) < 20. || PalmCity::Now(this).Late > .25f) return;
    FindCrossings();
    int32 Best = INDEX_NONE, From = FMath::RandHelper(2);
    double Score = 8000.;
    bool bBefore = false;
    for (int32 I = 0; I < Crossings.Num(); ++I)
    {
        if (Crossings[I].Known == 2) continue;
        const bool bSeen = InPicture(Crossings[I].Middle) && FVector::DistSquared2D(Crossings[I].Middle, Eyes) < FMath::Square(6500.);
        // Who is over already is in nobody's way.
        const FCross* His = nullptr;
        int32 On = 0;
        for (const FCross& Each : Crossers) if (Each.Which == I && Each.Step < 4) { ++On; His = &Each; }
        if (On > (bBoth && bSeen && His && His->Keeps > 0.f ? 1 : 0) || (!(bBoth && bSeen) && Elsewhere >= MostOver)) continue;
        const double Far = FMath::Min(FVector::Dist2D(Crossings[I].Middle, Eyes), FVector::Dist2D(Crossings[I].Middle, At)) + FMath::FRandRange(0.f, 2600.f) - (bSeen ? bBoth ? 3600. : 1600. : 0.);
        if (Far >= Score) continue;
        Score = Far;
        Best = I;
        bBefore = bBoth && bSeen;
        if (On) From = 1 - His->From;
    }
    if (Best == INDEX_NONE || !Check(Crossings[Best])) return;
    const FCrossing& Its = Crossings[Best];
    const FVector& There = Its.Before[From];
    const FVector Goes = (Its.Kerb[1 - From] - Its.Kerb[From]).GetSafeNormal2D();
    ++CrossNo;
    FVector Place = There;
    const bool bUnseen = Hidden(There) || (bBefore && ComeFrom(Its, From, Place));
    int32 Looked = 0;
    for (int32 N = 0; N < Men.Num() && Looked < 3; ++N)
    {
        FMan& Man = Men[(CrossNo * 7 + N) % Men.Num()];
        APalmPed* const Ped = Man.Ped.Get();
        if (!Ped || Man.Job != EJob::None || Man.bServes || Man.bJogs || Now < Man.NotOver || Now < Man.NotBefore || !Ped->MayAsk() || Ped->GetRole() == EPalmRole::Beachgoer || (bRains && !HasUmbrella(Man)) || GuestOf(Ped)) continue;
        const FVector P = Ped->GetActorLocation();
        const bool bWalks = Ped->Phase <= 0.f && FVector::DistSquared2D(P, There) < FMath::Square(2400.) && FMath::Abs(P.Z - There.Z) < 60.;
        if (!bWalks && (!bUnseen || IsWantedHere(P, There))) continue;
        ++Looked;
        if (bWalks) { if (!IsOffRoad(P, There) || !IsFreeWay(GetWorld(), P, There, Ped)) continue; }
        else
        {
            if (!Hidden(P) || Pairs.ContainsByPredicate([&](const FPair& Each) { return Each.Leads.Get() == Ped && Each.With.IsValid() && !Hidden(Each.With->GetActorLocation()); })) continue;
            Bring(Man, Place, Place == There ? Goes : (There - Place).GetSafeNormal2D());
        }
        SendOver(Man, Best, From, Now);
        NextCross = Now + (bBefore ? FMath::FRandRange(1.f, 4.f) : FMath::FRandRange(3.f, 9.f));
        return;
    }
}

// One who crosses, sixteen times a second. False: he is through with it, or something else is on his mind.
bool UPalmLife::Over(FCross& One, double Now)
{
    APalmPed* const Ped = One.Ped.Get();
    FMan* const Man = Ped ? ManOf(Ped) : nullptr;
    if (!Man || Man->Job != EJob::Crosses || !Crossings.IsValidIndex(One.Which) || CVarOverRoad.GetValueOnGameThread() == 0) return false;
    if (!Ped->IsAvailable() || Ped->IsHidden() || Ped->IsAsked() || Ped->bFollowing || Ped->FleeLeft > .71f) return false;
    if (Ped->FleeLeft > 0.f) return true;       // out of the way of a car, and then he goes on
    const FCrossing& Its = Crossings[One.Which];
    const FVector P = Ped->GetActorLocation(), Goes = (Its.Kerb[1 - One.From] - Its.Kerb[One.From]).GetSafeNormal2D(), Right = CrossRight(Goes), Near = Its.Kerb[One.From] + Right * One.Keeps, Far = Its.Kerb[1 - One.From] + Right * One.Keeps;
    if (FVector::DistSquared2D(P, Eyes) > FMath::Square(14000.) && Hidden(P))        // left behind: he is over, for all that anybody saw
    {
        if (One.Step == 3) { Bring(*Man, Its.Before[1 - One.From], Goes); One.Step = 4; }
        return false;
    }
    if (Ped->ReplyState != APalmPed::EReplyState::None && One.Step != 3) { One.Until += .0625; return true; }       // the player talks with him
    UCharacterMovementComponent* const Move = Ped->GetCharacterMovement();
    UPalmReact* const React = FVector::DistSquared(P, Eyes) < FMath::Square(5000.) ? UPalmReact::Of(GetWorld()) : nullptr;
    const float Own = (135.f + Ped->GetRosterIndex() % 6 * 5.f) * UPalmMotionLibrary::ActivePlan().PedestrianPace * Ped->Pace * .95f;
    Man->Pose = bRains && HasUmbrella(*Man) ? EPalmPose::Umbrella : Man->Carries != EPalmProp::None ? EPalmPose::Coffee : Man->Adds;
    const auto GoTo = [&](const FVector& To, float Speed) { Ped->Phase = 0.f; Ped->Goal = To + (To - P).GetSafeNormal2D() * 75.; Move->MaxWalkSpeed = Speed; };
    const auto Stand = [&](const FVector& Way) { Ped->Phase = 1.e6f; Ped->Swerve = 0.f; Ped->Goal = P; Ped->Faces = P + Way * 400.; Ped->FacesFor = .5f; };

    if (One.Step == 0 || One.Step == 1 || One.Step == 4)       // along the pavement
    {
        const FVector To = One.Step == 0 ? Its.Before[One.From] : One.Step == 1 ? Near : Its.Before[1 - One.From];
        if (Now < One.GoesAt) { Stand((To - P).GetSafeNormal2D()); return true; }
        const double Left = FVector::Dist2D(P, To);
        if (Left < (One.Step == 1 ? 34. : 90.))
        {
            if (One.Step == 4) { ++Crossed; return false; }
            One.Until = Now + 9.;
            if (++One.Step < 2) return true;
            One.Since = Now;
            One.Until = Now + 60.;
            One.GoesAt = 0.;
            One.NextTurn = Now + .3;
            One.Side = -1.f;        // to the left first: from there comes the nearest car
            for (FPair& Each : Pairs) if (Each.Leads.Get() == Ped) Each.NextTurn = Now + .5 + 1.3 * Each.Seed;
            Stand(Goes);
            return true;
        }
        if (Now > One.Until) return false;
        if (Now >= One.NextTurn)
        {
            One.NextTurn = Now + .35;
            Ped->Swerve = One.Step == 0 ? Around(*Ped, (To - P).GetSafeNormal2D(), FMath::Min(190., Left - 40.)) : 0.f;
            Man->SwerveUntil = Now + .5;
        }
        GoTo(To, Own);
        return true;
    }

    if (One.Step == 2)      // at the kerb
    {
        Stand(Goes);
        if (Now > One.Until) return false;
        if (One.GoesAt > 0.)
        {
            if (Now < One.GoesAt) return true;
            One.Step = 3;
            One.Moved = Now;
            One.Halted = 0.;
            One.bHurries = false;
            One.NextTurn = Now + .5;
            FPair* Last = nullptr;
            int32 With = 0;
            for (FPair& Each : Pairs)
            {
                if (Each.Leads.Get() != Ped) continue;
                ++With;
                Each.Holds = Now + .12 + .45 * Each.Seed;       // each of them sees it in his own time
                if (!Last || Each.Seed > Last->Seed) Last = &Each;
            }
            if (With > 1) Last->Holds += .9;        // and one was elsewhere with his thoughts: he runs after them
            UE_LOG(LogTemp, Display, TEXT("PALM_LIFE %d goes over the road with %d, waited %.1f s, at=(%.0f,%.0f) t=%.1f"), Ped->GetRosterIndex(), With, Now - One.Since, P.X, P.Y, Now);
            One.Until = Now + 45.;
            return true;
        }
        const auto LooksTo = [&](APalmPed& Who, float Side, float Seconds) { React->Notice(Who, nullptr, Who.GetActorLocation() + Right * (Side * 900.) + Goes * FMath::FRandRange(190.f, 420.f) + FVector(0., 0., 30.), Seconds); };
        if (React && Now >= One.NextTurn)
        {
            const float Glance = FMath::FRandRange(1.f, 1.5f);
            One.NextTurn = Now + Glance + FMath::FRandRange(.05f, .4f);
            LooksTo(*Ped, One.Side, Glance);
            One.Side = -One.Side;
        }
        if (React) for (FPair& Each : Pairs)
        {
            if (Each.Leads.Get() != Ped || !Each.With.IsValid() || Now < Each.NextTurn) continue;
            const float Glance = FMath::FRandRange(.9f, 1.7f);
            Each.NextTurn = Now + Glance + FMath::FRandRange(.2f, 1.3f);
            if (FMath::FRand() < .3f) React->Notice(*Each.With, Ped, FVector::ZeroVector, Glance); else LooksTo(*Each.With, FMath::RandBool() ? 1.f : -1.f, Glance);
        }
        const double Stood = Now - One.Since, Needs = FVector::Dist2D(P, Far) / One.Speed + .3;
        if (Stood < One.Waits) return true;
        bool bGoes = MayGo(Its, Needs);
        if (!bGoes && Stood > 5.)       // or there is no car at all, near or far, that could come
            bGoes = !UPalmRoster::Cars(GetWorld()).ContainsByPredicate([&](const TWeakObjectPtr<APalmVehicle>& Each)
            {
                const FVector To = Each.IsValid() && !Each->IsHidden() ? Its.Middle - Each->GetActorLocation() : FVector(1.e6, 0., 0.);
                return To.SizeSquared2D() < FMath::Square(6500.) && FMath::Abs(To.Z) < 400. && (To.SizeSquared2D() < FMath::Square(1500.) || FVector::DotProduct(To.GetSafeNormal2D(), Each->GetActorForwardVector()) > .3);
            });
        double Ahead = 0.;
        if (bGoes && CarBefore(Its, P, Goes, One.Speed, Ahead) > Needs) One.GoesAt = Now + .1 + .35 * Man->Seed;
        return true;
    }

    // On the road.
    const FVector To = One.bBack ? Near : Far, Way = One.bBack ? -Goes : Goes;
    const double Left = FVector::DotProduct(To - P, Way);
    if (Left < 30.)
    {
        One.NextTurn = Now;
        One.GoesAt = 0.;
        One.Until = Now + (One.bBack ? 40. : 10.);
        One.Step = One.bBack ? 2 : 4;
        One.Since = Now - .5 * One.Waits;
        One.bBack = false;
        return true;
    }
    if (Now > One.Until && Hidden(P)) { Bring(*Man, Its.Before[1 - One.From], Goes); One.Step = 4; return false; }
    double Ahead = 0.;
    const APalmVehicle* Car = nullptr;
    const double Comes = CarBefore(Its, P, Way, FMath::Max(One.Speed, 150.f), Ahead, &Car);
    if (One.Halted > 0.)        // he lets it by; when it has stopped for him, or is gone, he goes on
    {
        const bool bFree = Comes > FMath::Max(2.6, (Ahead + 380.) / 255. + .5);        // time enough to be past that lane at a run
        if (!bFree && Now > One.Halted + 3.5 && !One.bBack && FVector::DotProduct(P - Near, Goes) < FVector::Dist2D(Near, Far) * .3) { One.bBack = true; One.Halted = 0.; ++TurnedBack; return true; }
        if (!bFree && Now < One.Halted + 9.) { Stand(Way); return true; }
        One.Halted = 0.;
        One.Moved = Now;
        One.Sure = Now + 2.8;
        One.bHurries |= Comes < 5.;
    }
    else if (Comes < (Now < One.Sure ? .9 : 2.4) && Ahead > 50.)       // he does not stop again at every step because the next car is now a little nearer
    {
        One.Halted = Now;
        Stand(Way);
        if (React && Car) React->Notice(*Ped, Car, FVector::ZeroVector, 2.f);
        UE_LOG(LogTemp, Display, TEXT("PALM_LIFE %d lets a car by on the road, %.1f s off t=%.1f"), Ped->GetRosterIndex(), Comes, Now);
        return true;
    }
    const bool bBehind = Comes < 2.4 || !MayGo(Its, FMath::Max(0., Left / One.Speed - 1.));       // it is upon him, or its light will be green before he is over
    if (bBehind && !One.bHurries) ++Hurried;
    One.bHurries |= bBehind;
    if (React && Now >= One.NextTurn)
    {
        const float Glance = FMath::FRandRange(.8f, 1.3f);
        One.NextTurn = Now + Glance + FMath::FRandRange(.5f, 1.4f);
        const bool bHalf = FVector::DotProduct(P - Near, Goes) > FVector::Dist2D(Near, Far) * .42;      // the cars of the other half come from the right
        React->Notice(*Ped, Car, P + Right * (bHalf ? 900. : -900.) + Goes * 420. + FVector(0., 0., 20.), Glance);
    }
    if (Ped->GetVelocity().SizeSquared2D() > 900.) One.Moved = Now;
    else if (Now > One.Moved + 1.3)         // a car stands on the way: round it, on one side or the other
    {
        One.Moved = Now - .1;
        One.Side = -One.Side;
        Ped->Swerve = 62.f * One.Side;
        Man->SwerveUntil = Now + 1.1;
    }
    GoTo(To, One.bHurries ? 255.f : One.Speed);
    return true;
}

// ---- Out of the rain.

// A roof he can reach, off the road, with nobody there yet.
bool UPalmLife::Under(FMan& Man, double Now)
{
    APalmPed& Ped = *Man.Ped;
    const FVector P = Ped.GetActorLocation();
    const double Floor = P.Z - UpFromFloor;
    FVector Best = FVector::ZeroVector, Out = FVector::ZeroVector;
    const auto IsGood = [&](const FVector& At)
    {
        FVector Ground;
        if (Wets.ContainsByPredicate([&At](const FWet& Each) { return FVector::DistSquared2D(Each.At, At) < FMath::Square(92.); })) return false;
        if (!Roofed(FVector(At.X, At.Y, Floor)) || !Standable(At, Floor, Ground, false) || !IsOffRoad(P, At) || !IsFreeWay(GetWorld(), P, FVector(At.X, At.Y, P.Z), &Ped)) return false;
        Best = Ground + FVector(0., 0., UpFromFloor);
        return true;
    };
    bool bFound = IsGood(P);
    // Beside the doors of the houses there is a roof more often than not.
    TArray<TPair<double, int32>, TInlineAllocator<16>> Near;
    for (int32 I = 0; I < Doors.Num() && !bFound; ++I)
    {
        const UStaticMeshComponent* const Part = Doors[I].Of.Get();
        if (Doors[I].Known == 2 || !Part || !Part->IsVisible() || FMath::Abs(Part->Bounds.Origin.Z - P.Z) > 130.) continue;
        const double Far = FVector::DistSquared2D(Part->Bounds.Origin, P);
        if (Far < FMath::Square(2600.)) Near.Add({Far, I});
    }
    Near.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
    for (int32 I = 0; I < FMath::Min(3, Near.Num()) && !bFound; ++I)
    {
        FDoor& Door = Doors[Near[I].Value];
        if (!Check(Door)) continue;
        const double Side = (Man.Hash & 1 ? 1. : -1.) * (125. + 90. * Man.Seed);
        for (const double Along : {Side, -Side})
            if (!bFound && IsGood(Door.At + Door.Out * (75. + 40. * Man.Seed) + CrossRight(Door.Out) * Along)) { bFound = true; Out = Door.Out; }
    }
    for (int32 I = 0; I < 7 && !bFound; ++I)        // or anywhere round him: an awning, a gallery, a balcony
        bFound = IsGood(P + FRotator(0., 360. * Man.Seed + 137.5 * I, 0.).Vector() * (280. + 250. * I));
    if (!bFound) return false;
    FVector Street, Along;
    if (Out.IsZero()) Out = PalmBeachWalk::StripNear(Best, 2600., Street, Along) && FVector::DistSquared2D(Street, Best) > FMath::Square(120.) ? (Street - Best).GetSafeNormal2D() : (P - Best).GetSafeNormal2D();
    if (Out.IsNearlyZero()) Out = Ped.GetActorForwardVector().GetSafeNormal2D();
    FWet& New = Wets.AddDefaulted_GetRef();
    New.Ped = &Ped;
    New.At = Best;
    New.Yaw = float(Out.Rotation().Yaw + 44. * (Man.Seed - .5));
    New.Until = Now + 6. + FVector::Dist2D(P, Best) / 150.;
    Man.Job = EJob::Shelters;
    Man.Pose = EPalmPose::None;
    Ped.bTaken = true;
    Ped.Phase = Ped.FacesFor = Ped.Swerve = 0.f;
    Ped.Goal = Best;
    ++WentUnder;
    UE_LOG(LogTemp, Display, TEXT("PALM_LIFE %d runs out of the rain to (%.0f,%.0f), %.0f cm t=%.1f"), Ped.GetRosterIndex(), Best.X, Best.Y, FVector::Dist2D(P, Best), Now);
    return true;
}

void UPalmLife::Rain(double Now)
{
    const bool bOn = bRains && CVarUnderRoof.GetValueOnGameThread() != 0;
    for (int32 I = Wets.Num() - 1; I >= 0; --I)
    {
        FWet& Wet = Wets[I];
        APalmPed* const Ped = Wet.Ped.Get();
        FMan* const Man = Ped ? ManOf(Ped) : nullptr;
        const bool bGood = Man && Man->Job == EJob::Shelters && Ped->IsAvailable() && !Ped->IsHidden() && Ped->FleeLeft <= 0.f && !Ped->IsAsked() && !Ped->bFollowing;
        if (bGood && bOn && Wet.Step == 1 && Now > Wet.Until - 6.) Wet.Until = Now + 6. + 9. * Man->Seed;      // and once it is over each has his own moment to step out
        if (!bGood || Now > Wet.Until || CVarUnderRoof.GetValueOnGameThread() == 0)
        {
            Wets.RemoveAt(I);
            if (Man) { Man->NotWet = Now + 12.; if (Man->Job == EJob::Shelters) Quit(*Ped, Ped->IsAvailable()); }
            continue;
        }
        if (Ped->ReplyState != APalmPed::EReplyState::None) continue;
        const FVector P = Ped->GetActorLocation(), Out = FRotator(0., Wet.Yaw, 0.).Vector();
        if (Wet.Step == 0)
        {
            const double Left = FVector::Dist2D(P, Wet.At);
            if (Left < 62.)
            {
                Wet.Step = 1;
                Wet.Until = Now + 12.;
                Wet.NextTurn = Now + 1.5 + Man->Seed;
                Plant(*Ped, Wet.Yaw);
                continue;
            }
            Ped->Phase = 0.f;
            Ped->Goal = Wet.At + (Wet.At - P).GetSafeNormal2D() * 40.;
            Ped->GetCharacterMovement()->MaxWalkSpeed = Left > 260. ? 250.f + 70.f * Man->Seed : 150.f;
            if (Now < Wet.NextTurn) continue;
            Wet.NextTurn = Now + .35;
            Ped->Swerve = Around(*Ped, (Wet.At - P).GetSafeNormal2D(), FMath::Min(200., Left - 40.));
            Man->SwerveUntil = Now + .5;
            continue;
        }
        // He stands and waits: arms folded or hands in the pockets, a look at the sky now and then, or at the telephone.
        Ped->Phase = 1.e6f;
        if (FMath::Abs(FMath::FindDeltaAngleDegrees(Ped->GetActorRotation().Yaw, double(Wet.Yaw))) > 12. && Ped->FacesFor <= 0.f) { Ped->Faces = P + Out * 400.; Ped->FacesFor = 1.f; }
        static constexpr EPalmPose Ways[] = {EPalmPose::Crossed, EPalmPose::Pockets, EPalmPose::Read, EPalmPose::Crossed, EPalmPose::OneHip, EPalmPose::Pockets, EPalmPose::Hips};
        const EPalmPose Else = Ways[(Man->Hash / 11 + int32(Now / 17. + Man->Seed * 5.)) % UE_ARRAY_COUNT(Ways)];
        Man->Pose = Man->Carries != EPalmProp::None ? EPalmPose::Coffee : Else;
        if (Now < Wet.NextTurn || FVector::DistSquared(P, Eyes) > FMath::Square(4500.)) continue;
        const float Glance = FMath::FRandRange(1.4f, 3.2f);
        Wet.NextTurn = Now + Glance + FMath::FRandRange(1.5f, 6.f);
        if (UPalmReact* const React = UPalmReact::Of(GetWorld())) React->Notice(*Ped, nullptr, P + Out.RotateAngleAxis(FMath::FRandRange(-55.f, 55.f), FVector::UpVector) * 600. + FVector(0., 0., FMath::RandBool() ? 420. : 40.), Glance);
    }
    if (!bOn || Now < NextWet || Men.IsEmpty() || PalmCity::QuietFor(this) < 12.) return;
    NextWet = Now + .2;
    if (Wets.Num() >= MostUnder) return;
    for (int32 N = 0; N < Men.Num(); ++N)
    {
        WetNo = (WetNo + 1) % Men.Num();
        FMan& Man = Men[WetNo];
        const APalmPed* const Ped = Man.Ped.Get();
        if (!Ped || HasUmbrella(Man) || Now < Man.NotWet || Man.Job != EJob::None || Man.bServes || !Ped->MayAsk() || GuestOf(Ped) || FVector::DistSquared2D(Ped->GetActorLocation(), Eyes) > FMath::Square(6500.)) continue;
        if (Pairs.ContainsByPredicate([Ped](const FPair& Each) { return Each.Leads.Get() == Ped; })) continue;
        Man.NotWet = Now + 4. + 3. * Man.Seed;
        Under(Man, Now);
        return;         // one at a time: each of them looks round with some twenty rays
    }
}

// ---- For films.

// Some come to the kerb that is farther from the camera, in time for the next red light of the cars, and over the road towards it.
bool UPalmLife::StageCross(double Now)
{
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    FVector At;
    FRotator Lens;
    float Wide = 0.f;
    if (CVarOverRoad.GetValueOnGameThread() == 0 || !PC || !PalmBeachWalk::View(*PC, At, Lens, Wide)) return false;
    FindCrossings();
    const FVector Ahead = Lens.Vector().GetSafeNormal2D();
    const double Edge = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(double(Wide), 5., 150.) * .5));
    int32 Best = INDEX_NONE, From = 0;
    double Most = 0.;
    for (int32 I = 0; I < Crossings.Num(); ++I)
    {
        if (FVector::DistSquared2D(Crossings[I].Middle, At) > FMath::Square(5000.) || !Check(Crossings[I])) continue;
        const int32 Far = FVector::DistSquared2D(Crossings[I].Kerb[0], At) > FVector::DistSquared2D(Crossings[I].Kerb[1], At) ? 0 : 1;
        double Sees = -FVector::Dist2D(Crossings[I].Middle, At) / 1000.;
        for (int32 K = 0; K < 8; ++K)
            if (FVector::DotProduct((FMath::Lerp(Crossings[I].Kerb[Far], Crossings[I].Kerb[1 - Far], K / 7.) - At).GetSafeNormal2D(), Ahead) > Edge) Sees += K == 0 ? 3. : 1.;
        if (Sees <= Most) continue;
        Most = Sees;
        Best = I;
        From = Far;
    }
    if (Best == INDEX_NONE) return false;
    const FCrossing& Its = Crossings[Best];
    const FVector Before = Its.Before[From], Out = (Its.Kerb[From] - Its.Kerb[1 - From]).GetSafeNormal2D();
    const double Clock = PalmCity::Clock(GetWorld()), Needs = FVector::Dist2D(Its.Kerb[0], Its.Kerb[1]) / 155. + .8;
    double Green = 6.5;
    while (Green < 32. && !PalmLights::MayWalk(PalmLights::FPlan(), Clock + Green, 0., FVector2D(Its.Road), Needs)) Green += .25;
    // So long a walk that they stand at the kerb some four seconds before that, along the freest line, rather one in the picture.
    const double Walks = FMath::Max(0., (Green - 4.4) * 125. - FVector::Dist2D(Before, Its.Kerb[From]));
    FVector Start = Before;
    double Worth = 0.;
    for (const double Turned : {0., 45., -45., 90., -90.})
    {
        const FVector Line = Out.RotateAngleAxis(Turned, FVector::UpVector);
        double Free = 0.;
        IsFreeWay(GetWorld(), Before, Before + Line * FMath::Min(Walks, 1500.), nullptr, &Free);
        FVector Floor;
        for (Free -= 40.; Free > 120.; Free -= 150.) if (IsOffRoad(Before, Before + Line * Free) && Standable(Before + Line * Free, Before.Z - UpFromFloor, Floor, false)) break;
        if (Free <= 120. || Free * (InPicture(Before + Line * Free * .5) ? 1.7 : 1.) <= Worth) continue;
        Worth = Free * (InPicture(Before + Line * Free * .5) ? 1.7 : 1.);
        Start = Floor + FVector(0., 0., UpFromFloor);
    }
    const FVector Way = Start == Before ? -Out : (Before - Start).GetSafeNormal2D();
    FMan* const Leads = CastOf(4, Start, Way, Now);
    const bool bTaken = Crossers.ContainsByPredicate([Best, From](const FCross& His) { return His.Which == Best && His.From == From && His.Step < 3; });       // others wait there already
    if (!Leads || !SendOver(*Leads, Best, From, Now)) return false;
    if (bTaken) Crossers.Last().Keeps *= -1.f;
    Crossers.Last().Waits = 3.4;
    Crossers.Last().GoesAt = Now + FMath::Max(0., (Walks - FVector::Dist2D(Start, Before)) / 125.);
    Crossers.Last().Until = Now + 45.;
    UE_LOG(LogTemp, Display, TEXT("PALM_LIFE film cross: junction %d from=(%.0f,%.0f), red for the cars in %.1f s t=%.1f"), Its.Junction, Start.X, Start.Y, Green, Now);
    return true;
}
