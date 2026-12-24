#include "PalmLife.h"
#include "PalmCityState.h"
#include "PalmMapBeachTraffic.h"
#include "PalmMapBeachWk.h"
#include "PalmPed.h"
#include "PalmReact.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

// The third part of UPalmLife: the houses whose doors have two wings and a room behind them. People go in, stay for a while where the street does not see them, and
// come out again there or at another house near the player. The wing on their right swings away from them and falls shut behind them. The same doors give way
// before the player on foot, and before officers who are after him. The wings are the map's own: nothing is added, they only turn about their hinges.

namespace
{
TAutoConsoleVariable<int32> CVarInOut(TEXT("palm.Life.InOut"), 1, TEXT("1 = people go into the houses and come out again. 0 = nobody does; who is inside comes out."));
TAutoConsoleVariable<int32> CVarSwing(TEXT("palm.Life.Swing"), 1, TEXT("1 = the doors with wings open before the player. 0 = they are shut for him, as before."));

constexpr double DoorStand = 94.;          // the middle of somebody who stands, above the floor
constexpr double InLane = 55.;          // from the middle of the door to the middle of one wing
constexpr int32 MostCalls = 4;

FVector RightOf(const FVector& Goes) { return FVector(-Goes.Y, Goes.X, 0.); }

// A wing hangs on one of its edges, and that is where the mesh has its origin.
bool IsWing(const UStaticMeshComponent& Part, FVector& OutReach)
{
    const UStaticMesh* const Mesh = Part.GetStaticMesh();
    if (!Mesh) return false;
    const FBox Box = Mesh->GetBoundingBox();
    const FVector Size = Box.GetSize(), Middle = Box.GetCenter();
    const bool bAlongY = Size.Y > Size.X;
    const double Wide = bAlongY ? Size.Y : Size.X, Off = bAlongY ? Middle.Y : Middle.X;
    if (Wide < 85. || Wide > 140. || Size.Z < 200. || Size.Z > 320. || FMath::Abs(FMath::Abs(Off) - Wide * .5) > 12.) return false;
    OutReach = Part.GetComponentTransform().TransformVectorNoScale((bAlongY ? FVector::YAxisVector : FVector::XAxisVector) * FMath::Sign(Off)).GetSafeNormal2D();
    return true;
}
}

// Two wings that meet in the middle are a door. Once for all, when every chair and door is known; again when a level has brought more.
void UPalmLife::FindEntries()
{
    if (!Levels.IsEmpty() || DoorsSeen == Doors.Num()) return;
    DoorsSeen = Doors.Num();
    TArray<UStaticMeshComponent*, TInlineAllocator<128>> Wings;
    TArray<FVector, TInlineAllocator<128>> Reach;
    for (const FDoor& Each : Doors)
    {
        UStaticMeshComponent* const Part = Each.Of.Get();
        FVector Way;
        if (!Part || !Part->IsVisible() || !IsWing(*Part, Way) || Entries.ContainsByPredicate([Part](const FEntry& Has) { return Has.Wings[0].Wood.Get() == Part || Has.Wings[1].Wood.Get() == Part; })) continue;
        Wings.Add(Part);
        Reach.Add(Way);
    }
    for (int32 I = 0; I < Wings.Num(); ++I)
        for (int32 K = I + 1; K < Wings.Num(); ++K)
        {
            if (!Wings[I] || !Wings[K]) continue;
            const FVector A = Wings[I]->GetComponentLocation(), B = Wings[K]->GetComponentLocation();
            const double Apart = FVector::Dist2D(A, B);
            if (Apart < 190. || Apart > 250. || FMath::Abs(A.Z - B.Z) > 5. || FVector::DotProduct(Reach[I], Reach[K]) > -.97 || FVector::DotProduct((B - A).GetSafeNormal2D(), Reach[I]) < .97) continue;       // one that stands open stays so
            FEntry& New = Entries.AddDefaulted_GetRef();
            New.At = (A + B) * .5;
            New.Out = RightOf(Reach[I]);
            for (const int32 Which : {I, K})
            {
                FWing& Wing = New.Wings[Which == I ? 0 : 1];
                Wing.Wood = Wings[Which];
                Wing.Shut = Wings[Which]->GetComponentRotation();
                Wing.Reach = Reach[Which];
                for (const TWeakObjectPtr<UStaticMeshComponent>& Pane : Panes)
                    if (Pane.IsValid() && FVector::DistSquared(Pane->GetComponentLocation(), Wings[Which]->GetComponentLocation()) < 4. && Pane->GetComponentRotation().Equals(Wing.Shut, 1.)) { Wing.Pane = Pane; break; }
                Wings[Which] = nullptr;
            }
            break;
        }
    if (Entries.Num()) UE_LOG(LogTemp, Display, TEXT("PALM_LIFE doors with wings=%d t=%.1f"), Entries.Num(), GetWorld()->GetTimeSeconds());
}

// Once for each, when somebody wants to go there: which side is the street, how deep is the room, and does a body fit through when the wing is out of the way.
bool UPalmLife::Check(FEntry& Entry) const
{
    if (Entry.Known) return Entry.Known == 1;
    Entry.Known = 2;
    FVector Street, Way;
    if (!PalmBeachWalk::StripNear(Entry.At, 2600., Street, Way)) return false;
    const double Shows = FVector::DotProduct((Street - Entry.At).GetSafeNormal2D(), Entry.Out);
    if (Shows < 0.) Entry.Out = -Entry.Out;
    if (FMath::Abs(Shows) < .3) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmLifeEntry), false);
    for (const FWing& Wing : Entry.Wings)
    {
        if (!Wing.Wood.IsValid() || !Wing.Pane.IsValid()) return false;        // glass that stayed in the air would be worse than a door that stays shut
        Query.AddIgnoredComponent(Wing.Wood.Get());
        Query.AddIgnoredComponent(Wing.Pane.Get());
    }
    const UWorld* const World = GetWorld();
    const FCollisionObjectQueryParams Things(ECC_WorldStatic);
    for (const double Lane : {InLane, -InLane})
    {
        const FVector Beside = RightOf(Entry.Out) * Lane;
        FVector Floor;
        if (!Standable(Entry.At + Entry.Out * 165. + Beside, Entry.At.Z, Floor, false)) return false;
        for (int32 Try = 0; ; ++Try)
        {
            FHitResult Hit;
            if (!World->SweepSingleByObjectType(Hit, Entry.At + Entry.Out * 125. + Beside + FVector(0., 0., 105.), Entry.At - Entry.Out * 125. + Beside + FVector(0., 0., 105.), FQuat::Identity, Things, FCollisionShape::MakeCapsule(30.f, 68.f), Query)) break;
            UPrimitiveComponent* const What = Hit.GetComponent();
            // The frame round the door may be one solid block for the physics. Anything else is really in the way.
            const FBox Box = What ? What->Bounds.GetBox() : FBox(ForceInit);
            if (!What || Try >= 4 || Box.GetSize().Z < 230. || Box.GetSize().Z > 700. || !Box.ExpandBy(35.).IsInsideOrOn(Entry.At + FVector(0., 0., 100.))) return false;
            Entry.Frame.Add(What);
            Query.AddIgnoredComponent(What);
        }
    }
    FHitResult Hit;
    const FVector Eye = Entry.At + FVector(0., 0., 105.);
    Entry.Deep = 360.;
    for (const double Lane : {InLane, -InLane})
    {
        const FVector Beside = RightOf(Entry.Out) * Lane;
        if (World->SweepSingleByObjectType(Hit, Eye - Entry.Out * 40. + Beside, Eye - Entry.Out * 420. + Beside, FQuat::Identity, Things, FCollisionShape::MakeSphere(28.f), Query)) Entry.Deep = FMath::Min(Entry.Deep, Hit.Distance + 25.);
    }
    if (Entry.Deep < 180.) return false;
    for (const double Lane : {InLane, -InLane})
        for (const double In : {90., Entry.Deep})
        {
            const FVector Spot = Entry.At - Entry.Out * In + RightOf(Entry.Out) * Lane;
            if (!World->LineTraceSingleByObjectType(Hit, Spot + FVector(0., 0., 60.), Spot - FVector(0., 0., 60.), Things, Query) || FMath::Abs(Hit.ImpactPoint.Z - Entry.At.Z) > 32.) return false;       // a step is no matter, a cellar is
        }
    Entry.Known = 1;
    return true;
}

int32 UPalmLife::EntryNear(const FVector& At, double Least, double Most, uint32 Dice, const TArray<int32, TInlineAllocator<8>>& Not) const
{
    int32 Best = INDEX_NONE;
    double Score = 1.e12;
    for (int32 I = 0; I < Entries.Num(); ++I)
    {
        const double Far = FVector::Dist2D(Entries[I].At, At);
        if (Entries[I].Known == 2 || Far > Most || Far < Least || FMath::Abs(Entries[I].At.Z - At.Z) > 300. || Not.Contains(I)) continue;
        const double Each = Far + HashCombineFast(Dice, GetTypeHash(I)) % 1000 * 3.;
        if (Each < Score) { Score = Each; Best = I; }
    }
    return Best;
}

// ---- The wings.

// The wing before that point of the door is pushed open, or held open a little longer. It turns away from who comes.
void UPalmLife::Hold(FEntry& Entry, const FVector& Lane, const FVector& Goes, double Seconds)
{
    if (!Entry.bMoves)
    {
        Entry.bMoves = true;
        PalmCity::Did(TEXT("a door"));
        for (const FWing& Wing : Entry.Wings)
            for (UStaticMeshComponent* const Part : {Wing.Wood.Get(), Wing.Pane.Get()}) if (Part && Part->Mobility != EComponentMobility::Movable) Part->SetMobility(EComponentMobility::Movable);
    }
    for (FWing& Wing : Entry.Wings)
    {
        // It reaches from its hinge to the middle, so the one on that side reaches against the way to there.
        if (FVector::DotProduct(Lane - Entry.At, Wing.Reach) > 0.) continue;
        if (Wing.Open <= .02f) Wing.Side = FVector::DotProduct(RightOf(Wing.Reach), Goes) > 0. ? 1.f : -1.f;
        Wing.Until = FMath::Max(Wing.Until, GetWorld()->GetTimeSeconds() + Seconds);
    }
}

// The player, or an officer who runs after him, is at one of them.
void UPalmLife::HandsOn(const ACharacter& Who, double Now)
{
    const FVector P = Who.GetActorLocation();
    for (FEntry& Entry : Entries)
    {
        if (Entry.Known == 2 || FVector::DistSquared2D(P, Entry.At) > FMath::Square(230.) || FMath::Abs(P.Z - DoorStand - Entry.At.Z) > 90. || !Check(Entry) || !Entry.Frame.IsEmpty()) continue;
        const double Along = FVector::DotProduct(P - Entry.At, Entry.Out), Beside = FMath::Abs(FVector::DotProduct(P - Entry.At, RightOf(Entry.Out)));
        if (Beside > 125.) continue;
        const FVector Goes = Along > 0. ? -Entry.Out : Entry.Out;
        const bool bIsOpen = Entry.Wings[0].Open > .02f || Entry.Wings[1].Open > .02f;
        if (!(bIsOpen && FMath::Abs(Along) < 150.) && (FMath::Abs(Along) > 185. || FVector::DotProduct(Who.GetVelocity(), Goes) < 40.)) continue;        // who only stands before it does not open it
        for (const double Lane : {InLane, -InLane}) Hold(Entry, Entry.At + RightOf(Entry.Out) * Lane, Goes, .45);
    }
}

void UPalmLife::Swing(double Now, float DeltaSeconds)
{
    FindEntries();
    if (Entries.IsEmpty()) return;
    if (Now >= NextHand)
    {
        NextHand = Now + .1;
        if (CVarSwing.GetValueOnGameThread() != 0)
        {
            const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
            if (const ACharacter* const Him = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr) HandsOn(*Him, Now);
            for (const FMan& Man : Men) if (const APalmPed* const Ped = Man.Ped.Get(); Ped && Ped->bChasing && Ped->IsAvailable()) HandsOn(*Ped, Now);
        }
    }
    for (FEntry& Entry : Entries)
    {
        if (!Entry.bMoves) continue;
        for (FWing& Wing : Entry.Wings)
        {
            const bool bHeld = Now < Wing.Until;
            const float Was = Wing.Open;
            Wing.Open = FMath::Clamp(Was + DeltaSeconds * (bHeld ? 1.9f : -.75f), 0.f, 1.f);       // pushed open, and slowly drawn shut again
            if (Wing.Open == Was) continue;
            const FRotator To = Wing.Shut + FRotator(0., 84. * Wing.Side * FMath::SmoothStep(0.f, 1.f, Wing.Open), 0.);
            for (UStaticMeshComponent* const Part : {Wing.Wood.Get(), Wing.Pane.Get()}) if (Part) Part->SetWorldRotation(Wing.Open <= 0.f ? Wing.Shut : To);
        }
    }
}

// ---- Those who go in and come out.

// He goes through the door without touching it; for everybody else it is as solid as before.
void UPalmLife::Loosen(FCall& Call, bool bLoose)
{
    APalmPed* const Ped = Call.Ped.Get();
    if (Call.bLoose == bLoose || !Entries.IsValidIndex(Call.Entry)) return;
    Call.bLoose = bLoose;
    if (!Ped) return;
    const FEntry& Entry = Entries[Call.Entry];
    UCapsuleComponent* const Body = Ped->GetCapsuleComponent();
    for (const FWing& Wing : Entry.Wings)
        for (UStaticMeshComponent* const Part : {Wing.Wood.Get(), Wing.Pane.Get()}) if (Part) Body->IgnoreComponentWhenMoving(Part, bLoose);
    for (const TWeakObjectPtr<UPrimitiveComponent>& Part : Entry.Frame) if (Part.IsValid()) Body->IgnoreComponentWhenMoving(Part.Get(), bLoose);
}

// bAtOnce: he is put to the beginning of it, for nobody sees him.
UPalmLife::FCall& UPalmLife::Send(FMan& Man, int32 Which, bool bOut, bool bAtOnce, double Now)
{
    APalmPed& Ped = *Man.Ped;
    const FEntry& Entry = Entries[Which];
    const FVector Goes = bOut ? Entry.Out : -Entry.Out, Lane = Entry.At + RightOf(Goes) * InLane;
    Man.Job = EJob::Calls;
    Man.Pose = EPalmPose::None;
    Ped.bTaken = true;
    Ped.Swerve = 0.f;
    Ped.FacesFor = 0.f;
    if (bAtOnce)
    {
        const FVector Place = Lane - Goes * (bOut ? Entry.Deep : 300.) + FVector(0., 0., DoorStand + 6.);
        Ped.SetActorLocationAndRotation(Place, Goes.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
        Ped.LastPosition = Place;
    }
    Ped.Phase = 0.f;
    Ped.GetCharacterMovement()->MaxWalkSpeed = FMath::Clamp(Ped.GetCharacterMovement()->MaxWalkSpeed, 105.f, 165.f);
    FCall& Call = Calls.AddDefaulted_GetRef();
    Call.Ped = &Ped;
    Call.Entry = Which;
    Call.bOut = bOut;
    Call.Until = Now + 6. + FVector::Dist2D(Ped.GetActorLocation(), Lane) / 75.;
    UE_LOG(LogTemp, Display, TEXT("PALM_LIFE %d %s a house at=(%.0f,%.0f) t=%.1f"), Ped.GetRosterIndex(), bOut ? TEXT("comes out of") : TEXT("goes into"), Entry.At.X, Entry.At.Y, Now);
    return Call;
}

// One more: somebody who walks by turns in, or one from out of sight comes out of a house.
bool UPalmLife::NewCall(const FVector& At, const FVector& Ahead, double Now)
{
    const bool bOut = ++CallNo % 2 == 0;
    TArray<int32, TInlineAllocator<8>> Not;
    for (const FCall& Each : Calls) Not.Add(Each.Entry);
    for (int32 Try = 0; Try < 2; ++Try)
    {
        const int32 Which = EntryNear(Ahead, 0., bOut ? 6500. : 8000., GetTypeHash(CallNo * 13 + Try), Not);
        if (Which == INDEX_NONE) return false;
        Not.Add(Which);
        FEntry& Entry = Entries[Which];
        if (FVector::DistSquared2D(Entry.At, At) < FMath::Square(500.) || !Check(Entry)) continue;
        const FVector Goes = bOut ? Entry.Out : -Entry.Out, Lane = Entry.At + RightOf(Goes) * InLane, Before = Lane + Entry.Out * 165. + FVector(0., 0., DoorStand);
        if (bOut && !Hidden(Lane - Goes * Entry.Deep + FVector(0., 0., DoorStand)) && FVector::DistSquared(Entry.At, Eyes) < FMath::Square(2500.)) continue;       // so far off the room behind the glass is dark enough
        int32 Looked = 0;
        for (int32 N = 0; N < Men.Num() && Looked < 5; ++N)
        {
            FMan& Man = Men[(Turn + N) % Men.Num()];
            if (Man.bJogs || !IsIdle(Man, Now)) continue;
            const APalmPed& Ped = *Man.Ped;
            const FVector P = Ped.GetActorLocation();
            if (bOut)
            {
                ++Looked;
                if (!Hidden(P)) continue;
            }
            else
            {
                if (FVector::DistSquared2D(P, Before) > FMath::Square(2300.) || FMath::Abs(P.Z - Before.Z) > 45.) continue;
                ++Looked;
                FHitResult Hit;
                if (GetWorld()->SweepSingleByObjectType(Hit, P, Before, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(29.f, 50.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmLifeEntry), false, &Ped))) continue;
            }
            Turn = (Turn + N + 1) % Men.Num();
            Send(Man, Which, bOut, bOut, Now);
            return true;
        }
    }
    return false;
}

// Sixteen times a second.
void UPalmLife::Visit(const FVector& At, const FVector& Ahead, double Now)
{
    const bool bOn = CVarInOut.GetValueOnGameThread() != 0;
    for (int32 I = Calls.Num() - 1; I >= 0; --I)
    {
        FCall& Call = Calls[I];
        APalmPed* const Ped = Call.Ped.Get();
        FMan* const Man = Ped ? ManOf(Ped) : nullptr;
        const auto Over = [this, I] { Loosen(Calls[I], false); Calls.RemoveAt(I); };
        if (!Man || Man->Job != EJob::Calls || !Entries.IsValidIndex(Call.Entry)) { Over(); continue; }       // something else has him
        FEntry& Entry = Entries[Call.Entry];
        const FVector Goes = Call.bOut ? Entry.Out : -Entry.Out, Lane = Entry.At + RightOf(Goes) * InLane, P = Ped->GetActorLocation();
        const double Along = FVector::DotProduct(P - Entry.At, Goes);        // below 0 he is before it, on his way
        const bool bInside = Call.bOut ? Along < -20. : Along > 20.;
        const bool bUpset = Ped->FleeLeft > 0.f || Ped->bAsked || Ped->bFollowing || Ped->bChasing;
        if (!Ped->IsAvailable() || (bUpset && !bInside))
        {
            Man->NotBefore = Now + 30.;
            Quit(*Ped, Ped->IsAvailable());
            Over();
            continue;
        }
        if (bUpset)      // in there he is safe
        {
            Ped->FleeLeft = 0.f;
            Ped->bFollowing = false;
            if (Call.Step == 3) Call.Until = FMath::Max(Call.Until, Now + 15.);
        }
        if (Ped->ReplyState != APalmPed::EReplyState::None) { Call.Until += .0625; continue; }       // the player talks with him

        const auto GoTo = [Ped](const FVector& Where) { Ped->Phase = 0.f; Ped->Goal = Where; };
        const FVector Up(0., 0., DoorStand);
        if (Call.Step <= 2 && Now > Call.Until)
        {
            // He is stuck. Outside he goes on with his walk; inside he waits until he can be put right.
            if (!bInside || Hidden(P))
            {
                const bool bWas = bInside;
                if (bWas) Ped->SetActorLocation(Entry.At + Entry.Out * 165. + RightOf(Goes) * InLane + Up, false, nullptr, ETeleportType::TeleportPhysics);
                Man->NotBefore = Now + 25.;
                Quit(*Ped, true);
                Over();
                UE_LOG(LogTemp, Display, TEXT("PALM_LIFE %d gives up at a door t=%.1f"), Ped->GetRosterIndex(), Now);
                continue;
            }
            Call.Until = Now + 2.;
        }
        // The wing, for as long as he is near it; and his hand on it.
        const bool bAtIt = Call.Step == 1 && Along > -132. && Along < 105.;
        if (bAtIt) Hold(Entry, Lane, Goes, .12);
        Man->Pose = Call.Step == 1 && Along > -128. && Along < -30. ? EPalmPose::Push : bRains && !bInside && Man->Hash % 10 < 4 ? EPalmPose::Umbrella : Man->Carries != EPalmProp::None && Call.Step != 1 ? EPalmPose::Coffee : EPalmPose::None;

        if (Call.Step == 0)
        {
            const double Starts = Call.bOut ? FMath::Min(Entry.Deep, 200.) : 165.;
            const FVector Before = Lane - Goes * Starts + Up;
            GoTo(Before);
            if (FVector::DistSquared2D(P, Before) > FMath::Square(82.)) continue;
            Loosen(Call, true);
            Call.Step = 1;
            Call.Until = Now + 7.;
        }
        if (Call.Step == 1)
        {
            const double Ends = Call.bOut ? 235. : FMath::Min(Entry.Deep, 200.) + 45.;
            GoTo(Lane + Goes * Ends + Up);
            if (Along < (Call.bOut ? 165. : FMath::Min(Entry.Deep, 200.) - 45.)) continue;
            Loosen(Call, false);
            if (Call.bOut)
            {
                ++CameOut;
                Man->NotBefore = Now + 20.;
                Quit(*Ped, true);
                Ped->Phase = 0.f;       // he does not stop on the doorstep
                Over();
                continue;
            }
            ++WentIn;
            Call.Step = 2;
            Call.Until = Now + 5.;
        }
        if (Call.Step == 2)
        {
            const FVector Deep = Lane + Goes * Entry.Deep + Up;
            GoTo(Deep);
            if (FVector::DistSquared2D(P, Deep) > FMath::Square(85.)) continue;
            Call.Step = 3;
            Call.Until = Now + 5. + 14. * Man->Seed;
        }

        // In the room. After a while he comes out: here, or where the player is now.
        Ped->Phase = 1.e6f;
        if (Now < Call.Until && bOn) continue;
        Call.Until = Now + 1.5;
        if (PalmCity::QuietFor(this) < 14.) continue;
        int32 Which = INDEX_NONE;
        if (bOn && Hidden(P))
        {
            TArray<int32, TInlineAllocator<8>> Not;
            for (const FCall& Each : Calls) if (&Each != &Call) Not.Add(Each.Entry);
            Which = EntryNear(Ahead, 0., 6500., GetTypeHash(++CallNo), Not);
            if (Which != INDEX_NONE && Which != Call.Entry)
            {
                FEntry& Other = Entries[Which];
                const FVector There = Check(Other) ? Other.At + RightOf(Other.Out) * InLane - Other.Out * Other.Deep + Up : FVector::ZeroVector;
                if (Other.Known != 1 || FVector::DistSquared2D(Other.At, At) < FMath::Square(500.) || (!Hidden(There) && FVector::DistSquared(There, Eyes) < FMath::Square(2500.))) continue;       // next time another one
            }
        }
        const bool bElsewhere = Which != INDEX_NONE && Which != Call.Entry;
        if (!bElsewhere && Calls.ContainsByPredicate([&Call](const FCall& Each) { return &Each != &Call && Each.Entry == Call.Entry && Each.bOut; })) continue;
        const int32 To = bElsewhere ? Which : Call.Entry;
        Over();        // Call is gone
        Send(*Man, To, true, bElsewhere, Now);
    }

    if (!bOn || Entries.IsEmpty() || !Levels.IsEmpty() || Now < NextCall || Men.Num() < 8 || PalmCity::QuietFor(this) < 14.) return;
    const bool bDark = PalmCity::IsNight(this);
    NextCall = Now + (bDark ? 2.5 : 4.);
    if (Calls.Num() < (bDark ? MostCalls : MostCalls - 1) && !bCut) NewCall(At, Ahead, Now);
}

// Switched off: those in the rooms stand before the doors. The wings fall shut by themselves, or Leave does it.
void UPalmLife::DoorsOver()
{
    while (Calls.Num())
    {
        FCall Call = Calls.Last();
        Loosen(Call, false);
        Calls.Pop();
        APalmPed* const Ped = Call.Ped.Get();
        const FMan* const Man = Ped ? ManOf(Ped) : nullptr;
        if (!Man || Man->Job != EJob::Calls) continue;
        const FEntry& Entry = Entries[Call.Entry];
        if (FVector::DotProduct(Ped->GetActorLocation() - Entry.At, Entry.Out) < 60. && Ped->IsAvailable())
            Ped->SetActorLocation(Entry.At + Entry.Out * 165. + RightOf(Entry.Out) * InLane + FVector(0., 0., DoorStand + 4.), false, nullptr, ETeleportType::TeleportPhysics);
        Quit(*Ped, Ped->IsAvailable());
    }
}

// For a film: the nearest house, one who goes in and one who comes out.
bool UPalmLife::FilmDoor(const FVector& Here, TArray<const APalmPed*, TInlineAllocator<8>>& Who, double Now)
{
    TArray<int32, TInlineAllocator<8>> Not;
    int32 Which = INDEX_NONE;
    for (int32 Try = 0; Try < 7 && Which == INDEX_NONE; ++Try)
    {
        const int32 Each = EntryNear(Here, 0., 9000., 0, Not);
        if (Each == INDEX_NONE) break;
        Not.Add(Each);
        if (Check(Entries[Each])) Which = Each;
    }
    if (Which == INDEX_NONE) return true;
    const FEntry& Entry = Entries[Which];
    for (const bool bOut : {false, true})
        for (FMan& Man : Men)
        {
            if (Man.bJogs || !IsIdle(Man, Now)) continue;
            Send(Man, Which, bOut, true, Now);
            Who.Add(Man.Ped.Get());
            break;
        }
    const FVector Middle = Entry.At + FVector(0., 0., 115.);
    double Best = 0.;
    for (const double Beside : {250., -250., 380., -380., 120.})
        for (const double Away : {620., 500., 400.})
        {
            const FVector Spot = Middle + Entry.Out * Away + RightOf(Entry.Out) * Beside + FVector(0., 0., 25.);
            FHitResult Hit;
            const double Free = GetWorld()->SweepSingleByObjectType(Hit, Middle + Entry.Out * 70., Spot, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(20.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmLifeFilm), false)) ? Hit.Time * .5 : 1. + Away * .0001;
            if (Free <= Best) continue;
            Best = Free;
            FilmFrom = Free >= 1. ? Spot : FMath::Lerp(Middle + Entry.Out * 70., Spot, Hit.Time * .9);
        }
    return true;
}
