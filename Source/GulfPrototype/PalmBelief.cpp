// What the police know of him, and how those in the cars come to know it.
#include "PalmBelief.h"
#include "GulfCharacter.h"
#include "PalmCityState.h"
#include "PalmController.h"
#include "PalmPoliceCrew.h"
#include "PalmPoliceNear.h"
#include "PalmSquad.h"
#include "PalmVehicle.h"

#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<int32> CVarBelief(TEXT("palm.Police.Belief"), 1, TEXT("0: police cars know where he is for three seconds after everybody has lost him, and see him through other cars (as before). 1: they know what one of them has seen, reckon on from it for a moment, and then only remember the place"));
TAutoConsoleVariable<float> CVarBeliefFar(TEXT("palm.Police.Belief.Far"), 12000.f, TEXT("From how far off the two in a police car know a car he drives, ahead of them, in centimetres"));

constexpr double BeliefSeen = .7;                       // from one look to the next it counts as seen
constexpr double BeliefOnFoot = 1.4, BeliefDrives = 2.; // so long they reckon on
constexpr double BeliefFoot = 6200., BeliefBeside = 3000.;      // as far as they know a man; and whatever is beside or behind them, in the mirrors
constexpr double BeliefLook = .3, BeliefLost = .45;     // seconds between two looks of the same car: at him, and for him

struct FBeliefMind
{
    TWeakObjectPtr<const UWorld> Of;
    uint64 Frame = 0;
    FPalmBelief Is;
    FVector Told = FVector::ZeroVector;                 // what his own record of it said the last time
    double SeenAt = -100., Free = -1.;                  // Free: so far he could have gone since
    FPalmBelief::EHow Said = FPalmBelief::EHow::Nobody;
    struct FLook { TWeakObjectPtr<const APalmVehicle> Car; double At = 0.; bool bAside = false, bSaw = false; };
    TArray<FLook, TInlineAllocator<8>> Looks;
    double NoteAt = 0., MovedAt = -100.;                // MovedAt: when they last saw him walk
    int32 Notes = 0, Kept = 0, Rays = 0;
} BeliefMind;

const TCHAR* BeliefName(FPalmBelief::EHow How)
{
    return How == FPalmBelief::EHow::Sees ? TEXT("sees") : How == FPalmBelief::EHow::Reckons ? TEXT("reckons") : How == FPalmBelief::EHow::Remembers ? TEXT("remembers") : TEXT("nobody");
}

const APawn* BeliefPawn(const UWorld& World, const AGulfCharacter*& Hero)
{
    const APalmController* const PC = Cast<APalmController>(World.GetFirstPlayerController());
    Hero = PC ? PC->GetHero() : nullptr;
    return PC ? PC->GetPawn() : nullptr;
}

// How fast he goes, or the car he sits in, and how that one turns.
FVector BeliefGoes(const APawn& Pawn, double& Turns)
{
    Turns = 0.;
    const APalmVehicle* const His = Cast<APalmVehicle>(&Pawn);
    const FVector Goes = His ? FPalmPoliceNear::Moves(*His, Turns) : Pawn.GetVelocity();
    return FVector(Goes.X, Goes.Y, 0.);
}

// Nothing in between that hides him: a second look goes past his other side, so that a post or a trunk does not, and people never do.
bool BeliefClear(const UWorld& World, const FVector& Eye, const FVector& At, double Up, double Aside, const FCollisionQueryParams& Query)
{
    const FVector To = At - Eye, Side = FVector(-To.Y, To.X, 0.).GetSafeNormal() * Aside;
    for (const double S : { 0., 1. })
    {
        FHitResult Hit;
        ++BeliefMind.Rays;
        if (!World.LineTraceSingleByChannel(Hit, Eye + Side * S, At + Side * S + FVector(0., 0., Up), ECC_Visibility, Query) || Cast<ACharacter>(Hit.GetActor())) return true;
    }
    return false;
}
}

FVector FPalmPoliceNear::Moves(const APalmVehicle& V, double& Turns)
{
    Turns = V.IsRoadVehicle() ? V.Road.YawRate : 0.;
    return V.IsRoadVehicle() ? V.Road.Velocity : V.GetActorForwardVector() * double(V.Speed);
}

bool FPalmBelief::On() { return CVarBelief.GetValueOnGameThread() != 0; }

const FPalmBelief& FPalmBelief::Of(const UWorld& World)
{
    FBeliefMind& M = BeliefMind;
    if (M.Of.Get() != &World) { M = FBeliefMind(); M.Of = &World; }
    if (M.Frame == GFrameCounter) return M.Is;
    M.Frame = GFrameCounter;

    const AGulfCharacter* Hero = nullptr;
    const APawn* const Pawn = BeliefPawn(World, Hero);
    const double Now = World.GetTimeSeconds();
    FPalmBelief& B = M.Is;
    const FVector Here = Pawn ? Pawn->GetActorLocation() : B.At;
    if (!Hero || !Pawn || Hero->GetWantedLevel() <= 0 || Hero->IsDead())
    {
        B = FPalmBelief();
        B.At = B.Last = Here;
        M.Said = EHow::Nobody;
        return B;
    }
    const APalmVehicle* const His = Cast<APalmVehicle>(Pawn);
    // Each of them who sees him writes down where. While he stands still that says nothing new, and nothing wrong either.
    const FVector Told = Hero->GetLastKnownPosition();
    if (B.How == EHow::Nobody || Now < M.SeenAt || !Told.Equals(M.Told, .01) || (Told.Equals(Here, 2.) && !Hero->IsSearching()))
    {
        if (B.How == EHow::Nobody) M.MovedAt = Now;         // how long he stood there before does not matter to them
        M.Told = Told;
        M.SeenAt = Now;
        M.Free = -1.;
        B.Last = B.How == EHow::Nobody ? Here : Told;
        B.bDrives = His && His->GetDriverCharacter() && (His->GetVehicleKind() == EPalmVehicleKind::Car || His->GetVehicleKind() == EPalmVehicleKind::Bike);
        const FVector Fwd = Pawn->GetActorForwardVector().GetSafeNormal2D();
        if (!Fwd.IsNearlyZero()) B.Way = Fwd;
        B.Went = BeliefGoes(*Pawn, B.Turns);
    }
    B.Since = Now - M.SeenAt;
    if (B.Since <= BeliefSeen)
    {
        B.How = EHow::Sees;
        B.At = Here;
        if (const FVector Fwd = Pawn->GetActorForwardVector().GetSafeNormal2D(); !Fwd.IsNearlyZero()) B.Way = Fwd;
        B.Goes = BeliefGoes(*Pawn, B.Turns);
    }
    else
    {
        const double Pace = B.Went.Size(), Keeps = B.bDrives ? BeliefDrives : BeliefOnFoot;
        const FVector Dir = Pace > 60. ? B.Went / Pace : FVector::ZeroVector;
        if (M.Free < 0.)
        {
            // As far as the first wall, and there they stop thinking.
            M.Free = Pace * Keeps;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmBeliefOn), false, Pawn);
            Query.AddIgnoredActor(Hero);
            FHitResult Hit;
            if (Pace > 60. && World.LineTraceSingleByObjectType(Hit, B.Last + FVector(0., 0., 30.), B.Last + Dir * (M.Free + 60.) + FVector(0., 0., 30.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)) M.Free = FMath::Max(0., double(Hit.Distance) - 60.);
        }
        const double Gone = FMath::Min(Pace * FMath::Min(B.Since, Keeps), M.Free);
        const bool bGoes = B.Since < Keeps && Gone < M.Free && !Hero->IsSearching();
        B.How = bGoes || (B.Since < Keeps && !Hero->IsSearching()) ? EHow::Reckons : EHow::Remembers;
        B.At = B.Last + Dir * Gone;
        B.Goes = bGoes ? B.Went : FVector::ZeroVector;
        B.Turns = 0.;
    }
    if (B.Goes.SizeSquared() > FMath::Square(150.) || Now < M.MovedAt) M.MovedAt = Now;
    B.Stands = Now - M.MovedAt;
    if (B.How != M.Said)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_BELIEF how=%s was=%s drives=%d off=%.1f since=%.2f at=(%.0f,%.0f) him=(%.0f,%.0f) rays=%d t=%.2f"), BeliefName(B.How), BeliefName(M.Said), B.bDrives ? 1 : 0,
            FVector::Dist2D(B.At, Here) * .01, B.Since, B.At.X, B.At.Y, Here.X, Here.Y, M.Rays, Now);
        M.Said = B.How;
    }
    return B;
}

void FPalmBelief::Eyes(UWorld& World, TConstArrayView<APalmVehicle*> Cars)
{
    const APalmController* const PC = Cast<APalmController>(World.GetFirstPlayerController());
    AGulfCharacter* const Hero = PC ? PC->GetHero() : nullptr;
    const APawn* const Pawn = PC ? PC->GetPawn() : nullptr;
    if (!Hero || !Pawn || Cars.IsEmpty() || Hero->IsDead() || Hero->GetWantedLevel() < 2) return;
    if (const UPalmSquad* const Squad = UPalmSquad::Of(&World); Squad && Squad->IsBlind()) return;
    Of(World);
    FBeliefMind& M = BeliefMind;
    const double Now = World.GetTimeSeconds();
    M.Looks.RemoveAllSwap([](const FBeliefMind::FLook& L) { return !L.Car.IsValid(); });
    FBeliefMind::FLook* Next = nullptr;
    const APalmVehicle* Who = nullptr;
    // A car from which both have got out sees nothing.
    const auto IsBlind = [Pawn](const APalmVehicle& V) { return &V == Pawn || V.IsHidden() || !V.IsResponding() || V.GetDriverCharacter() || FPalmPoliceCrew::Left(V) > 1; };
    for (const APalmVehicle* const V : Cars)
    {
        if (!V || IsBlind(*V)) continue;
        int32 I = M.Looks.IndexOfByPredicate([V](const FBeliefMind::FLook& L) { return L.Car.Get() == V; });
        if (I == INDEX_NONE) { I = M.Looks.AddDefaulted(); M.Looks[I].Car = V; }
    }
    for (FBeliefMind::FLook& L : M.Looks)
    {
        const APalmVehicle* const V = L.Car.Get();
        if (IsBlind(*V)) continue;
        if (L.At > Now + 2.) L.At = Now;
        if (Now >= L.At && (!Next || L.At < Next->At)) { Next = &L; Who = V; }
    }
    if (!Next) return;

    const bool bSearching = Hero->IsSearching(), bSaw = Next->bSaw;
    Next->At = Now + (bSaw ? BeliefLook : BeliefLost);
    Next->bAside = !Next->bAside;
    Next->bSaw = false;
    const FVector From = Who->GetActorLocation(), At = Pawn->GetActorLocation(), Fwd = Who->GetActorForwardVector().GetSafeNormal2D();
    const APalmVehicle* const His = Cast<APalmVehicle>(Pawn);
    const double Away = FVector::Dist(From, At), Ahead = (At - From).GetSafeNormal2D() | Fwd;
    const FPalmCityState& City = PalmCity::Now(&World);
    const bool bLow = !His && Hero->IsCrouched();
    if (bSearching)
    {
        // Whoever looks for him has to know him again: as before.
        if (Away > BeliefFoot || (UPalmSquad::SearchOn() && !UPalmSquad::InView(From, Fwd, *Hero, At, 70.))) return;
    }
    else
    {
        const double Far = His ? FMath::Max(double(CVarBeliefFar.GetValueOnGameThread()), BeliefFoot) * (1. - .25 * City.Rain) * FMath::Lerp(1., .85, double(PalmCity::Dark(&World)))
            : (bLow ? .6 : 1.) * BeliefFoot * (1. - .2 * City.Rain) * FMath::Lerp(1., .8, double(PalmCity::Dark(&World)));
        if (Away > (Ahead > .2 ? Far : FMath::Min(BeliefBeside, Far))) return;
    }
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmBeliefEyes), false, Who);
    Query.AddIgnoredActor(Hero);
    Query.AddIgnoredActor(Pawn);
    // His roof, his window; or his chest and past his shoulder.
    if (!BeliefClear(World, From + FVector(0., 0., 85.), At, His ? 90. : bLow ? 20. : 45., (Next->bAside ? 1. : -1.) * (His ? 90. : 55.), Query)) return;
    Next->bSaw = true;
    Hero->WitnessedByPolice();
}

void FPalmBelief::Note(const UWorld& World, const TCHAR* What, int32 Who)
{
    if (!On()) return;
    const FPalmBelief& B = Of(World);
    if (B.How == EHow::Nobody) return;
    FBeliefMind& M = BeliefMind;
    const double Now = World.GetTimeSeconds();
    if (Now >= M.NoteAt || Now < M.NoteAt - 2.) { M.NoteAt = Now + 1.; M.Notes = 0; }
    if (++M.Notes > 4) { ++M.Kept; return; }           // four in a second are enough to read
    const AGulfCharacter* Hero = nullptr;
    const APawn* const Pawn = BeliefPawn(World, Hero);
    UE_LOG(LogTemp, Display, TEXT("PALM_BELIEF act=%s who=%d how=%s off=%.1f since=%.2f more=%d t=%.2f"), What, Who, BeliefName(B.How), Pawn ? FVector::Dist2D(B.At, Pawn->GetActorLocation()) * .01 : 0., B.Since, M.Kept, Now);
    M.Kept = 0;
}
