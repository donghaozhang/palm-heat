#include "PalmAutoDay.h"
#include "GulfCharacter.h"
#include "PalmAction.h"
#include "PalmCityState.h"
#include "PalmMapBeachEdges.h"
#include "PalmMapBeachTraffic.h"
#include "PalmPed.h"
#include "PalmRoster.h"
#include "CollisionQueryParams.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"

static_assert(int32(EPalmErrand::Num) == 12, "The names, the lines and the times below go by the order of the errands.");

DEFINE_LOG_CATEGORY_STATIC(LogPalmAutoDay, Log, All);

namespace
{
constexpr double Farthest = 45000.;         // on foot, for anything

const APalmPed* NearestOne(const AGulfCharacter& Hero, double Within, TFunctionRef<bool(const APalmPed&)> Is)
{
    const APalmPed* Best = nullptr;
    double Least = Within * Within;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(Hero.GetWorld()))
    {
        const APalmPed* const Ped = Cast<APalmPed>(Each.Get());
        if (!Ped || !Ped->IsAvailable() || Ped->IsHidden() || !Is(*Ped)) continue;
        const double Away = FVector::DistSquared(Ped->GetActorLocation(), Hero.GetActorLocation());
        if (Away < Least) { Least = Away; Best = Ped; }
    }
    return Best;
}

const APalmPed* Seller(const AGulfCharacter& Hero) { return NearestOne(Hero, 15000., [](const APalmPed& Ped) { return Ped.GetRole() == EPalmRole::Vendor; }); }

const APalmPed* Player(const AGulfCharacter& Hero) { return NearestOne(Hero, 20000., [](const APalmPed& Ped) { return Ped.GetRole() == EPalmRole::Musician; }); }

// Every fifth resident comes along when he is asked (APalmPed::Speak).
const APalmPed* Companion(const AGulfCharacter& Hero)
{
    return NearestOne(Hero, 6000., [](const APalmPed& Ped) { return Ped.GetRole() == EPalmRole::Resident && Ped.GetRosterIndex() % 5 == 0 && Ped.MayAsk(); });
}

const APalmPickup* Lying(const AGulfCharacter& Hero)
{
    const APalmPickup* Best = nullptr;
    double Least = 4000. * 4000.;
    for (TActorIterator<APalmPickup> It(Hero.GetWorld()); It; ++It)
    {
        if (It->IsHidden() || (It->GetItem() != TEXT("cash") && !(It->GetItem() == TEXT("medkit") && Hero.GetHealth() < 80.f))) continue;
        const FVector To = It->GetActorLocation() - Hero.GetActorLocation();
        if (FMath::Abs(To.Z) < 250. && To.SizeSquared2D() < Least) { Least = To.SizeSquared2D(); Best = *It; }
    }
    return Best;
}

double ToShore(const AGulfCharacter& Hero, const FPalmAutoNet& Net)
{
    double Least = UE_BIG_NUMBER;
    for (const FPalmAutoNet::FSpot& Spot : Net.Spots()) if (Spot.Node != INDEX_NONE) Least = FMath::Min(Least, FVector::Dist2D(Spot.At, Hero.GetActorLocation()));
    return Least;
}

// Where the sun stands; at night, and without one, out over the sea.
FRotator Sunwards(const UWorld* World)
{
    for (TActorIterator<ADirectionalLight> It(World); It; ++It)
    {
        if (It->IsHidden()) continue;
        const FRotator To = (-It->GetActorForwardVector()).Rotation();
        if (To.Pitch > -3. && To.Pitch < 60.) return FRotator(0., To.Yaw, 0.);
    }
    return FRotator::ZeroRotator;
}

float Wet(const AGulfCharacter& Hero)
{
    FPalmBeachSea Water;
    return UPalmMapBeachEdges::Sea(Hero, false, Water) ? Water.Depth : 0.f;
}
}

const TCHAR* FPalmAutoDay::Name(EPalmErrand What)
{
    static const TCHAR* const Names[] = {TEXT("beach"), TEXT("sunset"), TEXT("cone"), TEXT("friend"), TEXT("sights"), TEXT("coins"), TEXT("music"), TEXT("fares"), TEXT("cruise"), TEXT("race"), TEXT("robbing"), TEXT("mischief"), TEXT("nothing")};
    return Names[int32(What)];
}

bool FPalmAutoDay::Named(const FString& Text, EPalmErrand& Out)
{
    for (int32 I = 0; I < int32(EPalmErrand::Num); ++I) if (Text == Name(EPalmErrand(I))) { Out = EPalmErrand(I); return true; }
    return false;
}

const TCHAR* FPalmAutoDay::Line(EPalmErrand What)
{
    static const TCHAR* const Lines[] = {TEXT("A walk on the beach"), TEXT("Down to the water for the sunset"), TEXT("Ice cream first"), TEXT("Nobody likes to walk alone"), TEXT("What a town"),
        TEXT("There is some money lying about"), TEXT("Somebody plays over there"), TEXT("Low on cash  ·  time to give some lifts"), TEXT("A drive round town"), TEXT("Something fast today"), TEXT("That car will do"), TEXT("It is too quiet here"), TEXT("")};
    return Lines[int32(What)];
}

// ---- what next

EPalmErrand FPalmAutoDay::Next(const AGulfCharacter& Hero, const FPalmAutoNet& Net, double Clock, bool bTrouble, double& OutScore) const
{
    const bool bNight = PalmCity::IsNight(&Hero);
    const auto City = PalmCity::Now(&Hero);
    const float Hour = City.Hour, Rain = bClock ? City.Rain : 0.f;
    const bool bEvening = !bNight && Hour > 16.5f && Hour < 20.5f;
    const FVector P = Hero.GetActorLocation();
    EPalmErrand Best = EPalmErrand::Cruise;
    OutScore = -UE_BIG_NUMBER;
    for (int32 I = 0; I < int32(EPalmErrand::Num); ++I)
    {
        const EPalmErrand It = EPalmErrand(I);
        if (It == Before) continue;                         // not twice running
        double Base = 0., Away = 0.;
        switch (It)
        {
        case EPalmErrand::Beach: Away = ToShore(Hero, Net); Base = 30. + (bNight ? 0. : 15.); break;
        case EPalmErrand::Sunset:
            // It is down at about a quarter past seven, and he has some way to go first. Behind the rain there is none.
            if (bNight || (bClock && City.bWeather && (Hour < 17.1f || Hour > 19.1f)) || Rain > .3f) continue;
            Away = ToShore(Hero, Net); Base = 20. + (bEvening ? 40. : 0.); break;
        case EPalmErrand::Cone:
        {
            if (Hero.GetHealth() >= 95.f || Hero.GetCash() < 5) continue;       // nobody sells him one while he is not hurt
            const APalmPed* const Ped = Seller(Hero);
            if (!Ped) continue;
            Away = FVector::Dist2D(P, Ped->GetActorLocation());
            Base = 60.;
            break;
        }
        case EPalmErrand::Friend:
        {
            const APalmPed* const Ped = Companion(Hero);
            if (!Ped) continue;
            Away = FVector::Dist2D(P, Ped->GetActorLocation());
            Base = 22.;
            break;
        }
        case EPalmErrand::Sights: Base = 18.; break;
        case EPalmErrand::Coins:
        {
            const APalmPickup* const Pickup = Lying(Hero);
            if (!Pickup) continue;
            Away = FVector::Dist2D(P, Pickup->GetActorLocation());
            Base = 15. + (Hero.GetCash() < 60 ? 25. : 0.);
            break;
        }
        case EPalmErrand::Fares: Base = (bLively ? 20. : 25.) + (Hero.GetCash() < 80 ? bLively ? 21. : 30. : 0.); break;
        case EPalmErrand::Music:
        {
            const APalmPed* const Ped = bStreet ? Player(Hero) : nullptr;
            if (!Ped) continue;
            Away = FVector::Dist2D(P, Ped->GetActorLocation());
            Base = 26. + (bNight ? 8. : 0.);
            break;
        }
        case EPalmErrand::Cruise: Base = 20.; break;
        case EPalmErrand::Race: if (!bRaces) continue; Base = 18. + (Calm > (bLively ? 1 : 0) ? 10. : 0.) - (bLively && bNight ? 12. : 0.) - (Rain > .3f ? 15. : 0.); break;     // the streets are full at night
        case EPalmErrand::Trouble: if (Hero.GetRockets() <= 0) continue; [[fallthrough]];
        case EPalmErrand::Rob:
            if (!bTrouble || Calm < 2 || Hero.GetHealth() < 70.f) continue;     // two quiet things at least between them
            Base = 12. + (Calm >= 3 ? 30. : 0.);
            break;
        default: continue;
        }
        if (Away > 35000.) continue;
        if (IsInCar(It) && IsInCar(Before)) Base -= 30.;
        else if (bLively && IsInCar(It)) Base += IsInCar(Earlier) ? -12. : Before != EPalmErrand::Num && Earlier != EPalmErrand::Num ? 8. : 0.;      // two things on foot between two drives, and then a drive
        const auto IsShore = [](EPalmErrand Which) { return Which == EPalmErrand::Beach || Which == EPalmErrand::Sunset; };
        if (bLively && IsShore(It)) Base -= IsShore(Before) ? 40. : IsShore(Earlier) ? 15. : 0.;       // the same water, the same sand
        if (WantsWalk() && IsOnFoot(It) && Away < 25000.) Base += 100.;
        if (Rain > .3f) Base += IsInCar(It) ? 8. : It == EPalmErrand::Beach || It == EPalmErrand::Cone ? -30. : It < EPalmErrand::Fares ? -10. : 0.;
        const double Score = Base + FMath::Min((Clock - Last[I]) / 60., 6.) * 8. - Away * (bLively && It != EPalmErrand::Sunset ? .002 : .0012) + FMath::FRandRange(0., 15.);
        if (Score > OutScore) { OutScore = Score; Best = It; }
    }
    return Best;
}

void FPalmAutoDay::Did(EPalmErrand Which, double Clock)
{
    Last[int32(Which)] = Clock;
    Earlier = Before;
    Before = Which;
    Calm = Which == EPalmErrand::Rob || Which == EPalmErrand::Trouble ? 0 : Calm + 1;
}

// ---- how

void FPalmAutoDay::Begin(EPalmErrand Which, const AGulfCharacter& Hero, double Clock)
{
    What = Which;
    Stage = EStage::Thinks;
    Acts.Reset();
    Now = Tries = 0;
    bReady = bAsked = bTapped = false;
    BeganAt = ActAt = Clock;
    PauseAt = Clock + FMath::FRandRange(14., 22.);
    PauseEnds = 0.;
    Start = Hero.GetActorLocation();
    Whom = What == EPalmErrand::Cone ? Seller(Hero) : What == EPalmErrand::Friend ? Companion(Hero) : What == EPalmErrand::Music ? Player(Hero) : nullptr;
    if (const APalmPickup* const Pickup = What == EPalmErrand::Coins ? Lying(Hero) : nullptr) Mark = Pickup->GetActorLocation();
    else if (What == EPalmErrand::Coins || ((What == EPalmErrand::Cone || What == EPalmErrand::Friend || What == EPalmErrand::Music) && !Whom.IsValid())) Give(Clock, TEXT("there is none"));
}

// Over the net as near as it goes, if that is not where he stands already.
void FPalmAutoDay::GoTo(const AGulfCharacter& Hero, const FPalmAutoNet& Net, const FVector& Place)
{
    if (FVector::Dist2D(Hero.GetActorLocation(), Place) < 1800.) return;
    int32 Best = INDEX_NONE;
    double Least = 3000.;
    for (int32 I = 0; I < Net.All().Num(); ++I)
        if (const double Away = FVector::Dist2D(Net.All()[I].At, Place); Away < Least && Net.Far(I) >= 0.f && FMath::Abs(Net.All()[I].At.Z - Place.Z) < 400.) { Least = Away; Best = I; }
    if (Best != INDEX_NONE) Acts.Add({EAct::Follows, Best});
}

bool FPalmAutoDay::Seaside(const AGulfCharacter& Hero, const FPalmAutoNet& Net)
{
    const FVector P = Hero.GetActorLocation();
    const FPalmAutoNet::FSpot* Best = nullptr;
    double Least = Farthest;
    bool bStraight = false;
    for (const FPalmAutoNet::FSpot& Spot : Net.Spots())
    {
        const double Straight = FVector::Dist2D(P, Spot.At) * 1.3;
        const float Far = Net.Far(Spot.Node);
        const double Over = Far >= 0.f ? Far + Spot.Off * 1.3 : UE_BIG_NUMBER;
        const bool bThis = Straight < 5000. && Straight < Over && !Net.Walled(P, Spot.At + FVector(0., 0., 92.));
        if (const double Long = bThis ? Straight : Over; Long < Least) { Least = Long; Best = &Spot; bStraight = bThis; }
    }
    if (!Best) return false;
    if (!bStraight) Acts.Add({EAct::Follows, Best->Node});
    Acts.Add({EAct::Direct, INDEX_NONE, Best->At});
    FAct Shore{EAct::Shore};
    Shore.bSoft = true;
    Acts.Add(Shore);
    Mark = Best->At;
    return true;
}

bool FPalmAutoDay::Plan(const AGulfCharacter& Hero, const FPalmAutoNet& Net)
{
    const auto Stands = [this](const FRotator& From, const FRotator& To, float Seconds)
    {
        FAct Act{EAct::Stands};
        Act.From = From;
        Act.To = To;
        Act.Seconds = Seconds;
        Acts.Add(Act);
    };
    switch (What)
    {
    case EPalmErrand::Beach:
    {
        if (!Seaside(Hero, Net)) return false;
        // Along the water, twice if he has the time, from one free place of the table to the next that is as near to the sea.
        FVector From = Mark, Was = Mark;
        for (int32 Leg = 0; Leg < (bLively ? 1 : 2); ++Leg)
        {
            const FPalmAutoNet::FSpot* Best = nullptr;
            double Least = UE_BIG_NUMBER;
            for (const FPalmAutoNet::FSpot& Spot : Net.Spots())
            {
                const double Long = FVector::Dist2D(Spot.At, From);
                if (Long < 1500. || Long > 4000. || FVector::Dist2D(Spot.At, Was) < 1000.) continue;
                const double Cost = FMath::Abs(Spot.At.X - From.X) + FMath::FRandRange(0., 600.);
                if (Cost < Least) { Least = Cost; Best = &Spot; }
            }
            if (!Best) break;
            FAct Act{EAct::Direct, INDEX_NONE, Best->At};
            Act.bSlow = Act.bSoft = true;
            Acts.Add(Act);
            Was = From;
            From = Best->At;
        }
        const FRotator Sea = Sunwards(Hero.GetWorld());
        Stands(Sea + FRotator(-4., 0., 0.), Sea + FRotator(0., 12., 0.), 4.f);
        return true;
    }
    case EPalmErrand::Sunset:
    {
        if (!Seaside(Hero, Net)) return false;
        const FRotator Sun = Sunwards(Hero.GetWorld());
        Stands(Sun + FRotator(-4., -8., 0.), Sun + FRotator(6., 2., 0.), bStreet ? FMath::FRandRange(6.f, 9.f) : FMath::FRandRange(9.f, 14.f));
        if (bStreet)            // one picture to keep
        {
            Stands(Sun, Sun, 6.4f);
            Acts.Last().Pose = EPalmPose::Photo;
        }
        return true;
    }
    case EPalmErrand::Cone:
        if (!Whom.IsValid()) return false;
        GoTo(Hero, Net, Whom->GetActorLocation());
        Acts.Add({EAct::Buys});
        return true;
    case EPalmErrand::Music:
    {
        if (!Whom.IsValid()) return false;
        GoTo(Hero, Net, Whom->GetActorLocation());
        // Before him, where he looks, and not so near that he has to stop.
        FAct Near{EAct::Direct, INDEX_NONE, Whom->GetActorLocation() + Whom->GetActorForwardVector().GetSafeNormal2D() * 330.};
        Near.bSlow = Near.bSoft = true;
        Acts.Add(Near);
        Acts.Add({EAct::Listens});
        return true;
    }
    case EPalmErrand::Friend:
        if (!Whom.IsValid()) return false;
        GoTo(Hero, Net, Whom->GetActorLocation());
        Acts.Add({EAct::Meets});
        Acts.Add({EAct::Together});
        Acts.Add({EAct::Bye});
        return true;
    case EPalmErrand::Sights:
    {
        TArray<int32, TInlineAllocator<64>> Some;
        for (int32 I = 0; I < Net.All().Num(); ++I) if (const float Far = Net.Far(I); Far > 1500.f && Far < 5000.f && Net.All()[I].Road > 500.f && Net.All()[I].Road < 1600.f) Some.Add(I);
        if (Some.IsEmpty()) return false;
        Acts.Add({EAct::Follows, Some[FMath::RandHelper(Some.Num())]});
        Acts.Add({EAct::Towers});
        return true;
    }
    case EPalmErrand::Coins:
        GoTo(Hero, Net, Mark);
        Acts.Add({EAct::Direct, INDEX_NONE, Mark});
        return true;
    default: return false;
    }
}

void FPalmAutoDay::Give(double Clock, const TCHAR* Why)
{
    Stage = EStage::Failed;
    ++Missed;
    UE_LOG(LogPalmAutoDay, Display, TEXT("PALM_AUTO errand %s gave up after=%.0f: %s, act=%d of=%d t=%.1f"), Name(What), Clock - BeganAt, Why, Now, Acts.Num(), Clock);
}

void FPalmAutoDay::Turn(double Clock)
{
    ++Now;
    ActAt = Clock;
    Tries = 0;
    bReady = bAsked = bTapped = bStaysTurned = false;
    if (Acts.IsValidIndex(Now)) return;
    Stage = EStage::Done;
    ++Walked;
    UE_LOG(LogPalmAutoDay, Display, TEXT("PALM_AUTO errand %s done after=%.0f t=%.1f"), Name(What), Clock - BeganAt, Clock);
}

const AActor* FPalmAutoDay::Talks(const FVector& From) const
{
    const APalmPed* const Ped = Whom.Get();
    if (Stage != EStage::Acts || !Acts.IsValidIndex(Now) || !Ped || Ped->IsHidden()) return nullptr;
    const EAct Do = Acts[Now].Do;
    const double Away = FVector::Dist2D(From, Ped->GetActorLocation());
    if (Do == EAct::Listens) return Away < 900. ? Ped : nullptr;
    return (Do == EAct::Meets || Do == EAct::Buys || (Do == EAct::Bye && (bTapped || !Ped->MayAsk()))) && Away < 380. ? Ped : nullptr;
}

double FPalmAutoDay::Rest(const FVector& From, const FPalmAutoNet& Net) const
{
    if (Stage != EStage::Acts || !Acts.IsValidIndex(Now)) return UE_BIG_NUMBER;
    const FAct& Act = Acts[Now];
    const EAct Next = Acts.IsValidIndex(Now + 1) ? Acts[Now + 1].Do : EAct::Stands;
    const bool bOn = Next == EAct::Follows || Next == EAct::Direct || Next == EAct::Shore || Next == EAct::Together || Next == EAct::Meets || Next == EAct::Buys;
    if (Act.Do == EAct::Follows) return bReady && !bOn ? Way.Left(Net, From) : UE_BIG_NUMBER;
    if (Act.Do == EAct::Direct) return bOn ? UE_BIG_NUMBER : FVector::Dist2D(From, Act.At) - 160.;
    if ((Act.Do == EAct::Meets || Act.Do == EAct::Buys) && Whom.IsValid()) return FVector::Dist2D(From, Whom->GetActorLocation()) - (Act.Do == EAct::Meets ? 230. : 180.);
    return UE_BIG_NUMBER;
}

void FPalmAutoDay::Stuck(const AGulfCharacter& Hero, FPalmAutoNet& Net, double Clock)
{
    if (Stage != EStage::Acts || !Acts.IsValidIndex(Now)) return;
    const FAct& Act = Acts[Now];
    if (Act.Do == EAct::Follows && bReady && ++Tries < 4)       // another way round
    {
        Way.Shut(Net, Clock);
        bReady = bAsked = false;
        ActAt = Clock;
    }
    else if (Act.bSoft) Turn(Clock);
    else if (Act.Do == EAct::Follows || ++Tries > 2) Give(Clock, TEXT("no way through"));
}

// On a long way, off the road: a picture of what is there beside him, or his hands on his hips and a look round. Not with somebody at his side.
bool FPalmAutoDay::Pause(const AGulfCharacter& Hero, double Left, double Clock)
{
    if (Clock < PauseEnds) return true;
    if (!bLively || !bStreet || What == EPalmErrand::Friend || Clock < PauseAt) return false;
    const FVector P = Hero.GetActorLocation();
    if (Left < 2200. || PalmBeachTraffic::OnCarriageway(P.X, P.Y)) { PauseAt = Clock + .5; return false; }
    ++Pauses;
    PauseYaw = Hero.GetActorRotation().Yaw + (FMath::RandBool() ? 1. : -1.) * FMath::FRandRange(45., 80.);
    PauseEnds = Clock + (Pauses % 2 ? 6. : 4.2);
    PauseAt = PauseEnds + FMath::FRandRange(22., 34.);
    ActAt += PauseEnds - Clock;             // the way does not run out meanwhile
    UE_LOG(LogPalmAutoDay, Display, TEXT("PALM_AUTO stops on the way: %s errand=%s left_m=%.0f t=%.1f"), Pauses % 2 ? TEXT("a picture") : TEXT("a look round"), Name(What), Left * .01, Clock);
    return true;
}

FPalmAutoWish FPalmAutoDay::Step(const AGulfCharacter& Hero, FPalmAutoNet& Net, double Clock)
{
    FPalmAutoWish Wish;
    const FVector P = Hero.GetActorLocation();
    if (Stage == EStage::Thinks)
    {
        if (!bAsked) { bAsked = true; Net.Spread(P, float(Farthest), Clock); }
        if (!Net.Spreads()) return Wish;
        bAsked = false;
        ActAt = Clock;
        if (Plan(Hero, Net) && Acts.Num()) Stage = EStage::Acts;
        else Give(Clock, TEXT("not from here"));
        return Wish;
    }
    if (Stage != EStage::Acts || !Acts.IsValidIndex(Now)) return Wish;
    FAct& Act = Acts[Now];
    const double Spent = Clock - ActAt;
    const auto Late = [&] { if (Act.bSoft) Turn(Clock); else Give(Clock, TEXT("it takes too long")); };
    const auto Face = [&](const FVector& At) { Wish.bLook = true; Wish.Look = FRotator(-7., (At - P).Rotation().Yaw, 0.); };
    // The view alone does not turn him: he makes a step that way. True: he stands as he should.
    const auto Turned = [&](double Yaw)
    {
        if (FMath::Abs(FMath::FindDeltaAngleDegrees(Hero.GetActorRotation().Yaw, Yaw)) < (bEase && bStaysTurned ? 50. : 28.)) return bStaysTurned = true;
        bStaysTurned = false;
        Wish.bGo = Wish.bSlow = true;
        Wish.To = P + FRotator(0., Yaw, 0.).Vector() * 220.;
        return false;
    };
    switch (Act.Do)
    {
    case EAct::Together:
    case EAct::Follows:
        if (!bReady)
        {
            if (!bAsked) { bAsked = true; Net.Spread(P, Act.Do == EAct::Together ? 8000.f : float(Farthest), Clock); }
            if (!Net.Spreads()) return Wish;
            if (Act.Do == EAct::Together)
            {
                TArray<int32, TInlineAllocator<64>> Some;
                for (int32 I = 0; I < Net.All().Num(); ++I) if (const float Far = Net.Far(I); Far > 3500.f && Far < 6000.f && Net.All()[I].Road > 500.f) Some.Add(I);
                if (Some.IsEmpty()) return Turn(Clock), Wish;
                Act.Node = Some[FMath::RandHelper(Some.Num())];
                Act.bSlow = Act.bSoft = true;
                Act.Do = EAct::Follows;
            }
            TArray<int32> Nodes;
            if (!Net.WayTo(Act.Node, Nodes)) { if (Act.bSoft) Turn(Clock); else Give(Clock, TEXT("no way there")); return Wish; }
            Way.Set(MoveTemp(Nodes), Net, P);
            Limit = Way.Left(Net, P) / (Act.bSlow ? 80. : 200.) + 20.;
            bReady = true;
            ActAt = Clock;
        }
        if (!Act.bSlow && Pause(Hero, Way.Left(Net, P), Clock))
        {
            Wish.bLook = true;
            Wish.Look = FRotator(Pauses % 2 ? 6. : -2., PauseYaw + (Pauses % 2 ? 0. : 25. * FMath::Sin((PauseEnds - Clock) * 1.5)), 0.);
            if (!Turned(PauseYaw)) break;
            Wish.Pose = Pauses % 2 ? EPalmPose::Photo : EPalmPose::Hips;
            if (Pauses % 2) Wish.Prop = EPalmProp::Camera;
            break;
        }
        Wish.bGo = Way.Next(Hero, Net, Clock, Wish.To);
        if (!Wish.bGo) { Turn(Clock); break; }
        Wish.bSlow = Act.bSlow || (Now + 1 < Acts.Num() && Acts[Now + 1].Do != EAct::Direct && Way.Left(Net, P) < 1200.);      // he does not run up to people
        Wish.bRun = bLively && !Act.bSlow && What != EPalmErrand::Friend && Way.Left(Net, P) > 5000.;         // the far part of a long way
        Wish.bGreets = !Wish.bRun && What != EPalmErrand::Friend && What != EPalmErrand::Cone && What != EPalmErrand::Music;
        if (Clock - ActAt > Limit) Late();
        break;
    case EAct::Direct:
        if (!bReady) { bReady = true; Limit = FVector::Dist2D(P, Act.At) / (Act.bSlow ? 80. : 200.) + 12.; }
        if (FVector::Dist2D(P, Act.At) < (What == EPalmErrand::Coins ? 70. : 160.) || Wet(Hero) > 30.f) { Turn(Clock); break; }
        Wish.bGo = true;
        Wish.To = Act.At;
        Wish.bSlow = Act.bSlow;
        if (Spent > Limit) Late();
        break;
    case EAct::Shore:
        if (!bReady) { bReady = true; Act.At = P; }
        if (Wet(Hero) > 8.f || Spent > 20. || FVector::Dist2D(P, Act.At) > 3000.) { Turn(Clock); break; }
        Wish.bGo = true;
        Wish.bSlow = Spent > 6.;
        Wish.To = P + FVector(700., 0., 0.);            // the sea is in the east
        break;
    case EAct::Stands:
    {
        const double U = FMath::SmoothStep(0., 1., Spent / FMath::Max(1.f, Act.Seconds));
        Wish.bLook = true;
        Wish.Look = FRotator(FMath::Lerp(Act.From.Pitch, Act.To.Pitch, U), Act.From.Yaw + FMath::FindDeltaAngleDegrees(Act.From.Yaw, Act.To.Yaw) * U, 0.);
        if (Act.Pose != EPalmPose::None && Turned(Wish.Look.Yaw))
        {
            Wish.Pose = Act.Pose;
            if (Act.Pose == EPalmPose::Photo) Wish.Prop = EPalmProp::Camera;
        }
        if (Spent > Act.Seconds + 1.) Turn(Clock);
        break;
    }
    case EAct::Towers:
    {
        double Most = 0.;
        FRotator Up(14., Hero.GetActorRotation().Yaw, 0.);
        const FCollisionQueryParams Query(NAME_None, false, &Hero);
        for (int32 I = 0; I < 12; ++I)
        {
            const FRotator To(24., 30. * I, 0.);
            FHitResult Hit;
            if (Hero.GetWorld()->LineTraceSingleByChannel(Hit, P + FVector(0., 0., 60.), P + To.Vector() * 14000., ECC_Visibility, Query) && Hit.Distance > 2500.f && Hit.Distance > Most) { Most = Hit.Distance; Up = To; }
        }
        // Up at the house, and then along the street at its foot.
        Act.Do = EAct::Stands;
        Act.From = FRotator(-2., Up.Yaw - 10., 0.);
        Act.To = FRotator(FMath::Min(Up.Pitch, 20.), Up.Yaw, 0.);
        Act.Seconds = 4.f;
        FAct Street{EAct::Stands};
        Street.From = FRotator(8., Up.Yaw + 40., 0.);
        Street.To = FRotator(-4., Up.Yaw + 100., 0.);
        Street.Seconds = 3.5f;
        if (bStreet)
        {
            FAct Picture{EAct::Stands};
            Picture.From = Picture.To = FRotator(FMath::Min(Up.Pitch, 20.), Up.Yaw, 0.);
            Picture.Seconds = 6.4f;
            Picture.Pose = EPalmPose::Photo;
            Acts.Add(Picture);      // Act is no longer good after this
        }
        Acts.Add(Street);           // nor after this
        break;
    }
    case EAct::Listens:
    {
        const APalmPed* const Ped = Whom.Get();
        if (!Ped || Ped->IsHidden() || !Ped->IsAvailable() || FVector::Dist2D(P, Ped->GetActorLocation()) > 1100.) { Give(Clock, TEXT("nobody plays")); break; }
        Face(Ped->GetActorLocation());
        const bool bFaces = Turned(Wish.Look.Yaw);
        if (!bTapped && Spent > 1.6) { Wish.Tap = EKeys::T; bTapped = true; }
        if (bFaces && Spent > 5.) Wish.Pose = Spent > 12. ? EPalmPose::Clap : Spent > 7.5 ? EPalmPose::Sway : EPalmPose::Crossed;
        if (Spent > 16.) Turn(Clock);
        break;
    }
    case EAct::Meets:
    {
        const APalmPed* const Ped = Whom.Get();
        if (!Ped || Ped->IsHidden() || Spent > 40.) { Give(Clock, TEXT("he is gone")); break; }
        const FVector At = Ped->GetActorLocation();
        if (bTapped)
        {
            Face(At);
            if (Spent > 1.2 && Ped->MayAsk()) Give(Clock, TEXT("he does not come along"));
            else if (Spent > 3.5) Turn(Clock);
            break;
        }
        if (!Ped->MayAsk()) { Give(Clock, TEXT("he has no time")); break; }
        if (FVector::Dist2D(P, At) > 230.) { Wish.bGo = true; Wish.To = At; Wish.bSlow = FVector::Dist2D(P, At) < 700.; break; }
        Face(At);
        if (FMath::Abs(FMath::FindDeltaAngleDegrees(Hero.GetControlRotation().Yaw, Wish.Look.Yaw)) < 25.) { Wish.Tap = EKeys::T; bTapped = true; ActAt = Clock; }
        break;
    }
    case EAct::Buys:
    {
        const APalmPed* const Ped = Whom.Get();
        if (!Ped || Ped->IsHidden() || Spent > 35.) { Give(Clock, TEXT("nobody sells any")); break; }
        const FVector At = Ped->GetActorLocation();
        const double Away = FVector::Dist2D(P, At);
        // The words on the screen say what F would do: with a car close by it would open that.
        const bool bSells = FCString::Strstr(Hero.GetPrompt(), TEXT("Ice cream")) != nullptr;
        if (bTapped) { Face(At); if (Spent > 2.) Turn(Clock); break; }
        if (Away > 180. && !(bSells && Away < 290.)) { Wish.bGo = true; Wish.To = At; Wish.bSlow = Away < 900.; break; }
        Face(At);
        if (!bReady) { bReady = true; Limit = Clock + .7; }
        if (Clock > Limit && bSells) { Wish.Tap = EKeys::F; bTapped = true; ActAt = Clock; }
        else if (Clock > Limit + 4.) Give(Clock, TEXT("not to him"));
        break;
    }
    case EAct::Bye:
        if (const APalmPed* const Ped = Whom.Get(); Ped && !bTapped && !Ped->MayAsk() && Ped->IsAvailable() && FVector::Dist2D(P, Ped->GetActorLocation()) < 450.)
        {
            Face(Ped->GetActorLocation());
            if (Spent > .8) { Wish.Tap = EKeys::T; bTapped = true; ActAt = Clock; }
        }
        else if (!bTapped || Spent > 2.) Turn(Clock);
        break;
    default: Turn(Clock); break;
    }
    return Wish;
}
