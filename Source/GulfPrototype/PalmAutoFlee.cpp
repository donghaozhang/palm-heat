#include "PalmAutoFlee.h"
#include "GulfCharacter.h"
#include "PalmPed.h"
#include "PalmRoster.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmAutoFlee, Log, All);

namespace
{
constexpr float Farthest = 14000.f;         // to a corner, as he runs
constexpr int32 RaysAFrame = 6;
}

void FPalmAutoFlee::Begin(const AGulfCharacter& Hero, FPalmAutoNet& Net, double Clock)
{
    const TArray<FSpoilt> Known = MoveTemp(Spoilt);
    const bool bWasStill = bStill, bWasCorner = bCorner;
    *this = FPalmAutoFlee();
    bStill = bWasStill;
    bCorner = bWasCorner;
    for (const FSpoilt& Each : Known) if (Each.Until > Clock) Spoilt.Add(Each);
    BeganAt = Clock;
    bWanted = Hero.GetWantedLevel() > 0;
    Was = Hero.GetActorLocation();
    Think(Hero, Net, Clock);
}

void FPalmAutoFlee::Think(const AGulfCharacter& Hero, FPalmAutoNet& Net, double Clock)
{
    Stage = ++Thoughts > 12 ? EStage::Lost : EStage::Thinks;
    Since = Clock;
    Nooks.Reset();
    Goal = INDEX_NONE;
    Which = Ray = 0;
    bSpread = false;
    ClearAt = 0.;
    const FPalmAutoLaw Law(Hero.GetWorld());
    TArray<FPalmAutoNet::FFear, TInlineAllocator<32>> Fears;
    for (const FVector& One : Law.Officers) Fears.Add({FVector2D(One), 1500.f, 6000.f});
    for (const FVector& One : Law.Cars) Fears.Add({FVector2D(One), 2000.f, 4000.f});
    Net.Spread(Hero.GetActorLocation(), Farthest + 2000.f, Clock, Fears);
}

// The likeliest corners: far from the road and from them, and not too long a way.
void FPalmAutoFlee::Rate(const AGulfCharacter& Hero, const FPalmAutoNet& Net, double Clock)
{
    const FVector P = Hero.GetActorLocation();
    FPalmAutoLaw Law(Hero.GetWorld());
    Spoilt.RemoveAll([Clock](const FSpoilt& Each) { return Clock > Each.Until; });
    const float Nearest = Thoughts > 1 ? 1500.f : 2500.f;
    for (int32 I = 0; I < Net.All().Num(); ++I)
    {
        const FPalmAutoNet::FNode& Node = Net.All()[I];
        const float Far = Net.Far(I);
        if (Far < Nearest || Far > Farthest || Node.Road < 1800.f) continue;
        if (Spoilt.ContainsByPredicate([&Node](const FSpoilt& Each) { return FVector::DistSquared2D(Each.At, Node.At) < 1200. * 1200.; })) continue;
        const double Score = FMath::Min(Node.Road, 5000.f) * .6 + FMath::Min(FPalmAutoLaw::Nearest(Law.Officers, Node.At), 8000.) * .35 - Far * .35 + FMath::FRandRange(0., 400.);
        if (Nooks.Num() == 10 && Score <= Nooks.Last().Score) continue;
        if (Nooks.Num() == 10) Nooks.Pop(EAllowShrinking::No);
        int32 Before = 0;
        while (Before < Nooks.Num() && Nooks[Before].Score >= Score) ++Before;
        Nooks.Insert(FNook{I, Score}, Before);
    }
    const auto ByFar = [&P](const FVector& A, const FVector& B) { return FVector::DistSquared2D(A, P) < FVector::DistSquared2D(B, P); };
    Law.Officers.Sort(ByFar);
    Law.Cars.Sort(ByFar);
    Eyes.Reset();
    for (int32 I = 0; I < FMath::Min(4, Law.Officers.Num()); ++I) Eyes.Add(Law.Officers[I] + FVector(0., 0., 60.));
    for (int32 I = 0; I < FMath::Min(3, Law.Cars.Num()); ++I) Eyes.Add(Law.Cars[I] + FVector(0., 0., 130.));       // over its own roof
}

bool FPalmAutoFlee::Look(const AGulfCharacter& Hero, const FPalmAutoNet& Net)
{
    const FCollisionQueryParams Query(NAME_None, false, &Hero);
    FHitResult Hit;
    for (int32 Rays = 0; Rays < RaysAFrame && Nooks.IsValidIndex(Which); ++Rays)
    {
        FNook& Nook = Nooks[Which];
        const FVector There = Net.All()[Nook.Node].At + FVector(0., 0., 80.);
        if (Ray < Eyes.Num())
        {
            // From a step before him: a ray that begins inside him might end there.
            const FVector Eye = Eyes[Ray] + (There - Eyes[Ray]).GetSafeNormal2D() * 90.;
            Nook.bSeen = !Hero.GetWorld()->LineTraceSingleByChannel(Hit, Eye, There, ECC_Visibility, Query);
            ++Ray;
        }
        else if (Hero.GetWorld()->LineTraceSingleByChannel(Hit, There, There + FRotator(0., 360. / Sides * (Ray++ - Eyes.Num()), 0.).Vector() * 600., ECC_Visibility, Query))
        {
            ++Nook.Shut;
            Nook.Score += 250.;
        }
        if (Nook.bSeen || Ray >= Eyes.Num() + Sides) { ++Which; Ray = 0; }
    }
    return !Nooks.IsValidIndex(Which);
}

void FPalmAutoFlee::Take(const AGulfCharacter& Hero, const FPalmAutoNet& Net, double Clock)
{
    const FNook* Best = nullptr;
    for (const FNook& Nook : Nooks) if (!Best || (Nook.bSeen != Best->bSeen ? !Nook.bSeen : Nook.Score > Best->Score)) Best = &Nook;
    TArray<int32> Nodes;
    if (!Best || !Net.WayTo(Best->Node, Nodes)) { Stage = EStage::Lost; return; }
    Goal = Best->Node;
    Way.Set(MoveTemp(Nodes), Net, Hero.GetActorLocation());
    Stage = EStage::Runs;
    Since = Clock;
    Limit = Way.Left(Net, Hero.GetActorLocation()) / 220. + 14.;
    UE_LOG(LogPalmAutoFlee, Display, TEXT("PALM_AUTO flees nook=%d far_m=%.0f road_m=%.0f shut=%d/%d seen=%d of=%d t=%.1f"), Goal, Net.Far(Goal) * .01, Net.All()[Goal].Road * .01,
        Best->Shut, Sides, Best->bSeen ? 1 : 0, Nooks.Num(), Clock);
}

// One of them comes the way he wants to go.
bool FPalmAutoFlee::IsMet(const AGulfCharacter& Hero, const FVector& To) const
{
    const FVector P = Hero.GetActorLocation(), Ahead = (To - P).GetSafeNormal2D();
    const FPalmAutoLaw Law(Hero.GetWorld());
    const FCollisionQueryParams Query(NAME_None, false, &Hero);
    for (const FVector& One : Law.Officers)
    {
        const double Away = FVector::Dist2D(One, P), Before = FVector::DotProduct((One - P).GetSafeNormal2D(), Ahead);
        if (Away < 500. && Before > .3) return true;
        FHitResult Hit;
        // The ray ends short of him, or it would always meet himself.
        if (Away < 2500. && Before > .7 && !Hero.GetWorld()->LineTraceSingleByChannel(Hit, P + FVector(0., 0., 40.), One + (P - One).GetSafeNormal() * 90. + FVector(0., 0., 40.), ECC_Visibility, Query)) return true;
    }
    return false;
}

// Since each of them looks for him in a place of his own (UPalmSquad), one or the other nearly always comes that close; and who gets up then is seen at once.
bool FPalmAutoFlee::IsSpied(const AGulfCharacter& Hero)
{
    const FVector P = Hero.GetActorLocation();
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(Hero.GetWorld()))
    {
        const APalmPed* const Ped = Cast<APalmPed>(Each.Get());
        if (!Ped || !Ped->IsOfficer() || !Ped->IsAvailable() || Ped->IsHidden()) continue;
        const FVector At = Ped->GetActorLocation(), To = P - At;
        const double Away = To.Size2D();
        if (Away > 600. || FMath::Abs(To.Z) > 300.) continue;
        if (Away < 120.) return true;
        if (Away > 270. && FVector::DotProduct(To.GetSafeNormal2D(), Ped->GetActorForwardVector().GetSafeNormal2D()) < .25) continue;
        FCollisionQueryParams Query(NAME_None, false, &Hero);
        Query.AddIgnoredActor(Ped);
        FHitResult Hit;
        if (!Hero.GetWorld()->LineTraceSingleByChannel(Hit, At + FVector(0., 0., 60.), P + FVector(0., 0., 20.), ECC_Visibility, Query)) return true;
    }
    return false;
}

void FPalmAutoFlee::Stuck(const AGulfCharacter& Hero, FPalmAutoNet& Net, double Clock)
{
    if (Stage != EStage::Runs && Stage != EStage::Thinks) return;
    Way.Shut(Net, Clock);
    UE_LOG(LogPalmAutoFlee, Display, TEXT("PALM_AUTO shut: leg=%d of=%d t=%.1f"), Way.Leg, Way.Nodes.Num(), Clock);
    Think(Hero, Net, Clock);
}

FPalmAutoWish FPalmAutoFlee::Step(const AGulfCharacter& Hero, FPalmAutoNet& Net, double Clock)
{
    FPalmAutoWish Wish;
    const FVector P = Hero.GetActorLocation();
    const bool bAfterHim = Hero.GetWantedLevel() > 0;
    bWanted |= bAfterHim;
    if (FVector::DistSquared2D(P, Was) > 3000. * 3000.)      // arrested, for one
    {
        bTaken = true;
        Stage = bAfterHim ? EStage::Lost : EStage::Done;
        UE_LOG(LogPalmAutoFlee, Display, TEXT("PALM_AUTO taken after=%.0f moves=%d t=%.1f"), Clock - BeganAt, Moves, Clock);
    }
    Was = P;
    if (bWanted && !bAfterHim && (Stage == EStage::Thinks || Stage == EStage::Runs))
    {
        Stage = EStage::Done;
        UE_LOG(LogPalmAutoFlee, Display, TEXT("PALM_AUTO lost them after=%.0f moves=%d wanted=1 on the run t=%.1f"), Clock - BeganAt, Moves, Clock);
    }

    if (Stage == EStage::Thinks)
    {
        if (!bSpread)
        {
            if (Net.Spreads())
            {
                bSpread = true;
                Rate(Hero, Net, Clock);
                if (Nooks.IsEmpty()) { Stage = EStage::Lost; return Wish; }
                TArray<int32> Nodes;        // he does not stand there and think: towards the likeliest already
                if (Net.WayTo(Nooks[0].Node, Nodes)) Way.Set(MoveTemp(Nodes), Net, P);
            }
        }
        else if (Look(Hero, Net)) Take(Hero, Net, Clock);
        if (bSpread && Stage == EStage::Thinks) Wish.bGo = Wish.bRun = Way.Next(Hero, Net, Clock, Wish.To);
        return Wish;
    }
    if (Stage == EStage::Runs)
    {
        Wish.bRun = true;
        Wish.bGo = Way.Next(Hero, Net, Clock, Wish.To);
        if (!Wish.bGo)
        {
            Stage = EStage::Hides;
            Since = PeeksAt = LooksAt = Clock;
            bDrew = false;
            const int32 Last = Way.Nodes.Num() - 1;
            const FVector From = Last > 0 ? Net.All()[Way.Nodes[Last - 1]].At : P - Hero.GetActorForwardVector() * 300.;
            Back = Peek = float((From - Net.All()[Goal].At).Rotation().Yaw);
            UE_LOG(LogPalmAutoFlee, Display, TEXT("PALM_AUTO hides after=%.0f nook=%d searching=%d t=%.1f"), Clock - BeganAt, Goal, Hero.IsSearching() ? 1 : 0, Clock);
            return Wish;
        }
        if (Clock > Since + Limit) { Spoil(Net.All()[Goal].At, Clock); Think(Hero, Net, Clock); }
        else if (Clock > LooksAt)
        {
            LooksAt = Clock + .3;
            if (Clock > Since + 3. && IsMet(Hero, Wish.To)) { Spoil(Net.All()[Goal].At, Clock); Think(Hero, Net, Clock); }
        }
        return Wish;
    }
    if (Stage == EStage::Hides)
    {
        Wish.bLow = true;
        Wish.bLook = true;
        if (Clock > PeeksAt)
        {
            PeeksAt = Clock + FMath::FRandRange(2.5, 5.);
            Peek = Clock < Since + 1. ? Back : Back + FMath::FRandRange(-55.f, 55.f);
        }
        Wish.Look = FRotator(-5., Peek, 0.);
        if (bCorner && bAfterHim)
        {
            // He has run in with his face to the wall, and the view alone does not turn him: a step back towards the way he came does.
            if (Clock < Since + 1.6 && FMath::Abs(FMath::FindDeltaAngleDegrees(Hero.GetActorRotation().Yaw, double(Back))) > 35.)
            {
                Wish.bGo = Wish.bSlow = true;
                Wish.To = P + FRotator(0., Back, 0.).Vector() * 220.;
            }
            else if (!bDrew)        // with empty hands he would crouch there like a wrestler
            {
                bDrew = true;
                if (Hero.GetEquippedSlot() == 0 || Hero.GetEquippedSlot() == 6) Wish.Tap = EKeys::One;
            }
        }
        if (!bAfterHim)
        {
            // The stars are gone: a moment more, then he gets up. Nobody was after him at all: he sits there for a while.
            if (ClearAt <= 0.) ClearAt = Clock + (bWanted ? 1.2 : 12.);
            if (Clock > ClearAt)
            {
                Stage = EStage::Done;
                UE_LOG(LogPalmAutoFlee, Display, TEXT("PALM_AUTO lost them after=%.0f moves=%d wanted=%d t=%.1f"), Clock - BeganAt, Moves, bWanted ? 1 : 0, Clock);
            }
            return Wish;
        }
        ClearAt = 0.;
        if (Clock > LooksAt)
        {
            LooksAt = Clock + .3;
            const bool bFound = !Hero.IsSearching() && Clock > Since + 4.5;
            const bool bNear = FPalmAutoLaw::Nearest(FPalmAutoLaw(Hero.GetWorld()).Officers, P) < 600.;
            const bool bSpied = bNear && (!bStill || IsSpied(Hero));
            if (bNear && !bSpied && !bPassed) UE_LOG(LogPalmAutoFlee, Display, TEXT("PALM_AUTO keeps still: one goes by after=%.0f searching=%d t=%.1f"), Clock - Since, Hero.IsSearching() ? 1 : 0, Clock);
            bPassed = bNear && !bSpied && !bFound;
            if (bFound || bSpied)
            {
                ++Moves;
                UE_LOG(LogPalmAutoFlee, Display, TEXT("PALM_AUTO seen moves=%d after=%.0f t=%.1f"), Moves, Clock - Since, Clock);
                Spoil(P, Clock);
                if (Moves > 4) Stage = EStage::Lost;
                else Think(Hero, Net, Clock);
            }
            else if (Clock > Since + 95.) Stage = EStage::Lost;
        }
    }
    return Wish;
}
