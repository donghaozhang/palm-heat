#include "PalmAutoFight.h"
#include "GulfCharacter.h"
#include "PalmPed.h"
#include "PalmRoster.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmAutoFight, Log, All);

namespace
{
constexpr double Farthest = 4500.;          // nobody further off is worth a bullet
constexpr double Longest = 38.;             // seconds: by then there are more of them than he has bullets
const FVector Chest(0., 0., 22.);

// Where his bullets come from when he stands there and aims: the line of the picture beside his right shoulder (AGulfCharacter::PlaceCamera).
FVector EyeAt(const FVector& Stand, const FVector& At)
{
    const FVector Ahead = (At - Stand).GetSafeNormal2D();
    return Stand + FVector(-Ahead.Y, Ahead.X, 0.) * 42. + FVector(0., 0., 38.);
}

// The middle of him as he stands, even while he crouches.
FVector Upright(const AGulfCharacter& Hero) { return Hero.GetActorLocation() + FVector(0., 0., Hero.bIsCrouched ? 33. : 0.); }

// Room for him there. The ground is that of the street he stands on.
bool HasRoom(const AGulfCharacter& Hero, const FVector& Place)
{
    const FCollisionQueryParams Query(NAME_None, false, &Hero);
    return !Hero.GetWorld()->OverlapBlockingTestByChannel(Place + FVector(0., 0., 16.), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(33.f, 62.f), Query);
}
}

bool FPalmAutoFight::MayLob(const AGulfCharacter& Hero, const FVector& At)
{
    const double Away = FVector::Dist2D(Hero.GetActorLocation(), At);
    if (Hero.GetGrenades() <= 0 || Away < 1250. || Away > 2000. || FMath::Abs(At.Z - Hero.GetActorLocation().Z) > 120.) return false;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(Hero.GetWorld()))
        if (const APalmPed* const Ped = Cast<APalmPed>(Each.Get()); Ped && !Ped->IsOfficer() && !Ped->IsHidden() && Ped->IsAvailable() && FVector::DistSquared2D(Ped->GetActorLocation(), At) < 900. * 900.) return false;
    return true;
}

bool FPalmAutoFight::Sees(const AGulfCharacter& Hero, const FVector& From, const FFoe& Foe)
{
    FCollisionQueryParams Query(NAME_None, false, &Hero);
    if (Foe.Ped.IsValid()) Query.AddIgnoredActor(Foe.Ped.Get());
    FHitResult Hit;
    return !Hero.GetWorld()->LineTraceSingleByChannel(Hit, From, Foe.At + Chest, ECC_Visibility, Query);
}

const FPalmAutoFight::FFoe* FPalmAutoFight::Pick(const AGulfCharacter& Hero, const FVector& From) const
{
    for (int32 I = 0; I < FMath::Min(4, Foes.Num()); ++I) if (Sees(Hero, EyeAt(From, Foes[I].At + Chest), Foes[I])) return &Foes[I];
    return nullptr;
}

void FPalmAutoFight::Look(const AGulfCharacter& Hero)
{
    Foes.Reset();
    const FVector P = Hero.GetActorLocation();
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(Hero.GetWorld()))
    {
        const APalmPed* const Ped = Cast<APalmPed>(Each.Get());
        if (!Ped || !Ped->IsOfficer() || !Ped->IsAvailable() || Ped->IsHidden()) continue;
        const FVector At = Ped->GetActorLocation();
        const double Away = FVector::Dist(At, P);
        if (Away < Farthest && FMath::Abs(At.Z - P.Z) < 600.) Foes.Add({Ped, At, Away});
    }
    Foes.Sort([](const FFoe& A, const FFoe& B) { return A.Away < B.Away; });
}

bool FPalmAutoFight::Take(const AGulfCharacter& Hero, double Clock)
{
    if (Foes.IsEmpty()) return false;
    const FVector P = Upright(Hero), Him = Foes[0].At;
    Spoilt.RemoveAll([Clock](const FSpoilt& Each) { return Clock > Each.Until; });
    TArray<FPalmCover> Found;
    PalmSquadCover::Find(*Hero.GetWorld(), Him, P, P, 1600., Found);
    const FPalmCover* Best = nullptr;
    double Least = UE_BIG_NUMBER;
    for (const FPalmCover& One : Found)
    {
        if (Spoilt.ContainsByPredicate([&One](const FSpoilt& Each) { return FVector::DistSquared2D(Each.At, One.Duck) < 200. * 200.; })) continue;
        if (!HasRoom(Hero, One.Duck) || !HasRoom(Hero, One.Peek)) continue;
        // The camera looks over his right shoulder: out to that side the bullets clear the car.
        const FVector Ahead = (Him - One.Duck).GetSafeNormal2D(), Right(-Ahead.Y, Ahead.X, 0.);
        double Cost = One.Score + (FVector::DotProduct(One.Peek - One.Duck, Right) < 0. ? 350. : 0.);
        for (int32 I = 0; I < FMath::Min(4, Foes.Num()); ++I) if (Sees(Hero, One.Duck - FVector(0., 0., 13.), Foes[I])) Cost += 500.;        // as he crouches there
        if (!Pick(Hero, One.Peek)) Cost += 700.;
        if (Cost < Least) { Least = Cost; Best = &One; }
    }
    if (Best) Cover = *Best;
    else if (!bAnyhowToo) return false;
    else
    {
        // Nothing to hide behind: he goes down where he is, and comes up a step further to one side or the other.
        Cover = FPalmCover();
        Cover.Duck = Cover.Peek = P;
        const FVector Ahead = (Him - P).GetSafeNormal2D(), Right(-Ahead.Y, Ahead.X, 0.);
        const double Hand = FMath::RandBool() ? 1. : -1.;
        for (const double Step : {210. * Hand, -210. * Hand}) if (HasRoom(Hero, P + Right * Step)) { Cover.Peek = P + Right * Step; break; }
    }
    SeenFor = 0.;
    Limit = 4. + FVector::Dist2D(P, Cover.Duck) / 280.;
    Turn(EStage::Goes, Clock);
    UE_LOG(LogPalmAutoFight, Display, TEXT("PALM_AUTO cover car=%s far_m=%.1f foes=%d nearest_m=%.0f moves=%d t=%.1f"), Cover.Behind.IsValid() ? *Cover.Behind->GetName() : TEXT("-"),
        FVector::Dist2D(P, Cover.Duck) * .01, Foes.Num(), Foes[0].Away * .01, Moves, Clock);
    return true;
}

bool FPalmAutoFight::Begin(const AGulfCharacter& Hero, double Clock, bool bAnyhow)
{
    *this = FPalmAutoFight();
    BeganAt = Since = Clock;
    bAnyhowToo = bAnyhow;
    Was = Hero.GetActorLocation();
    HealthAt = Hero.GetHealth();
    Look(Hero);
    if (Foes.IsEmpty() && bAnyhow) { bDraws = true; NobodyFrom = Clock; Cover.Duck = Cover.Peek = Was; Limit = 4.; Turn(EStage::Goes, Clock); return true; }      // they are on their way
    if (!Take(Hero, Clock)) { Stage = EStage::Lost; return false; }
    bDraws = true;
    Gun = Foes.Num() > 2 ? 3 : 1;
    return true;
}

void FPalmAutoFight::End(const AGulfCharacter& Hero, EStage How, double Clock, const TCHAR* Why)
{
    Stage = How;
    bRests = false;
    UE_LOG(LogPalmAutoFight, Display, TEXT("PALM_AUTO fight over: %s after=%.0f rounds=%d shots=%d down=%d moves=%d health=%.0f stars=%d t=%.1f"), Why, Clock - BeganAt, Rounds, Shots, Fallen, Moves,
        Hero.GetHealth(), Hero.GetWantedLevel(), Clock);
}

void FPalmAutoFight::MoveOn(const AGulfCharacter& Hero, double Clock, const TCHAR* Why)
{
    bRests = false;
    Spoilt.Add({Cover.Duck, Clock + 30.});
    if (++Moves > 4 || !Take(Hero, Clock)) End(Hero, EStage::Lost, Clock, Why);
}

void FPalmAutoFight::Stuck(const AGulfCharacter& Hero, double Clock)
{
    if (Stage == EStage::Goes) MoveOn(Hero, Clock, TEXT("no way to it"));
    else if (Stage == EStage::Out) { Turn(EStage::Shoots, Clock); HealthAt = Hero.GetHealth(); }
    else if (Stage == EStage::Back) Turn(EStage::Low, Clock);
}

FPalmAutoWish FPalmAutoFight::Step(const AGulfCharacter& Hero, const APlayerController& PC, double Clock)
{
    FPalmAutoWish Wish;
    if (Stage == EStage::Done || Stage == EStage::Lost) return Wish;
    const FVector P = Hero.GetActorLocation();
    if (FVector::DistSquared2D(P, Was) > 3000. * 3000.) { End(Hero, EStage::Lost, Clock, TEXT("taken")); return Wish; }        // arrested
    Was = P;
    if (const APalmPed* const Ped = Target.Get(); Ped && !Ped->IsAvailable()) { ++Fallen; Target = nullptr; }
    if (Clock >= LooksAt)
    {
        LooksAt = Clock + .2;
        Look(Hero);
        if (Foes.Num()) NobodyFrom = -1.;
        else if (NobodyFrom < 0.) NobodyFrom = Clock;
        // Is he hidden where he sits? Whoever looks at him there has come round the car.
        if (Stage == EStage::Low && Cover.Behind.IsValid())
        {
            bool bSeen = false;
            for (int32 I = 0; I < FMath::Min(3, Foes.Num()) && !bSeen; ++I) bSeen = Sees(Hero, P + FVector(0., 0., 20.), Foes[I]);
            SeenFor = bSeen ? SeenFor + .2 : 0.;
        }
    }
    else for (FFoe& Foe : Foes) if (Foe.Ped.IsValid()) Foe.At = Foe.Ped->GetActorLocation();

    const bool bFilmed = PC.GetViewTarget() != &Hero;       // the bullets go where the picture looks: through another camera he does not shoot
    const int32 Stars = Hero.GetWantedLevel();
    if (Stars == 0 && Clock > BeganAt + 6.) { End(Hero, EStage::Done, Clock, TEXT("nobody is after him")); return Wish; }
    if (NobodyFrom > 0. && Clock > NobodyFrom + (Rounds > 0 ? 3. : 9.)) { End(Hero, EStage::Done, Clock, TEXT("nobody left here")); return Wish; }
    if (Hero.GetHealth() < 40.f) { End(Hero, EStage::Lost, Clock, TEXT("hurt")); return Wish; }
    // The first burst at an officer already brings the fifth star: while he is well he holds out for a few more.
    if ((Stars >= 5 && (Rounds >= 4 || Hero.GetHealth() < 70.f)) || (Stars == 4 && Hero.GetHealth() < 60.f)) { End(Hero, EStage::Lost, Clock, TEXT("too many of them")); return Wish; }
    if (Clock > BeganAt + Longest && (Stage == EStage::Low || Stage == EStage::Goes)) { End(Hero, EStage::Lost, Clock, TEXT("long enough")); return Wish; }

    const FVector Threat = Target.IsValid() ? Target->GetActorLocation() : Foes.Num() ? Foes[0].At : P + Hero.GetActorForwardVector() * 1000.;
    const auto Watch = [&](float Quick) { Wish.bLook = true; Wish.Quick = Quick; Wish.Look = FRotator(-4., (Threat - P).Rotation().Yaw, 0.); };
    if (bDraws)         // the pistol for two of them, the fast one for more
    {
        bDraws = false;
        Wish.bLow = Stage == EStage::Low;
        if (Gun == 0) Gun = 1;
        if (Hero.GetEquippedSlot() != Gun) Wish.Tap = Gun == 1 ? EKeys::One : Gun == 3 ? EKeys::Three : Gun == 4 ? EKeys::Four : EKeys::Five;
        return Wish;
    }
    const bool bEmpty = Hero.GetEquippedSlot() == Gun && Hero.GetAmmo() <= 0 && Hero.GetReserveAmmo() <= 0;

    switch (Stage)
    {
    case EStage::Goes:
    {
        const double Left = FVector::Dist2D(P, Cover.Duck);
        if (Left < 65.) { Turn(EStage::Low, Clock); Rest = FMath::FRandRange(.6, 1.2); bReloads = false; Watch(4.f); Wish.bLow = true; break; }
        if (Clock > Since + Limit) { MoveOn(Hero, Clock, TEXT("too far")); break; }
        Wish.bGo = true;
        Wish.bRun = Left > 350.;
        Wish.To = Cover.Duck;
        break;
    }
    case EStage::Low:
    {
        Wish.bLow = true;
        Watch(4.f);
        if (!bRested && Rounds >= 2 && Cover.Behind.IsValid() && SeenFor <= 0.) { bRests = bRested = true; Rest = 6.; }
        if (bRests && (Clock > Since + Rest || SeenFor > .5 || (Foes.Num() && Foes[0].Away < 600.))) bRests = false;
        if (bEmpty)
        {
            if (Gun == 5) { End(Hero, EStage::Lost, Clock, TEXT("no bullets left")); break; }
            Gun = Gun == 1 ? 3 : Gun + 1;
            bDraws = true;
            break;
        }
        const int32 Full = Gun == 1 ? 12 : Gun == 3 ? 24 : Gun == 4 ? 30 : 5;
        if (!bReloads && Clock > Since + .3 && Hero.GetAmmo() * 3 <= Full && Hero.GetReserveAmmo() > 0) { bReloads = true; Wish.Tap = EKeys::R; break; }
        if (Hero.IsReloading() || bFilmed) break;
        const bool bClose = Foes.Num() && Foes[0].Away < 520. && Sees(Hero, EyeAt(Upright(Hero), Foes[0].At), Foes[0]);
        if (bClose)         // he is on him already: up, and at him
        {
            Target = Foes[0].Ped;
            HealthAt = Hero.GetHealth();
            Burst = 0;
            bLobs = false;          // much too near for the grenade he had in mind
            LobbedAt = -1.;
            Turn(EStage::Shoots, Clock);
            break;
        }
        if (Cover.Behind.IsValid() && (SeenFor > .9 || (Foes.Num() && !PalmSquadCover::Holds(Cover, Foes[0].At) && Clock > Since + .6))) { MoveOn(Hero, Clock, TEXT("they have come round")); break; }
        if (!Cover.Behind.IsValid() && Foes.Num() && Clock > CoverAt)       // out in the open: is there a car by now, or at least another place to come up?
        {
            CoverAt = Clock + 5.;
            if (!Take(Hero, Clock)) End(Hero, EStage::Lost, Clock, TEXT("no cover"));
            break;
        }
        if (Clock < Since + Rest) break;
        if (Clock < NextShot) break;            // looks again in a moment
        NextShot = Clock + .25;
        if (const FFoe* const Foe = Pick(Hero, Cover.Peek))
        {
            Target = Foe->Ped;
            HealthAt = Hero.GetHealth();
            Burst = 0;
            LobbedAt = -1.;
            bLobs = !bLobbed && Rounds > 0 && MayLob(Hero, Foe->At);
            Turn(EStage::Out, Clock);
        }
        else if (Foes.Num() && Clock > Since + Rest + 5.) MoveOn(Hero, Clock, TEXT("they keep away"));
        break;
    }
    case EStage::Out:
    {
        const double Left = FVector::Dist2D(P, Cover.Peek);
        Watch(6.f);
        Wish.bAim = Left < 90.;
        if (Left < 45. || Clock > Since + 1.8) { Turn(EStage::Shoots, Clock); NextShot = Clock + .1; Rest = FMath::FRandRange(2., 3.); Phase = FMath::FRandRange(0.f, 6.f); break; }
        Wish.bGo = true;
        Wish.To = Cover.Peek;
        break;
    }
    case EStage::Shoots:
    {
        Wish.bAim = true;
        const bool bHurt = Hero.GetHealth() < HealthAt - 1.f && Clock > Since + .5;
        const APalmPed* const Ped = Target.Get();
        if (bHurt || bFilmed || bEmpty || Hero.IsReloading() || Hero.GetAmmo() <= 0 || Clock > Since + FMath::Max(1.6, Rest))
        {
            ++Rounds;
            Turn(EStage::Back, Clock);
            break;
        }
        if (!Ped || Clock > AimedAt)            // somebody else, if this one has gone out of sight
        {
            AimedAt = Clock + .3;
            const FFoe* const Foe = Pick(Hero, Upright(Hero));
            if (!Foe) { if (Clock > Since + .7) { ++Rounds; Turn(EStage::Back, Clock); } Watch(5.f); break; }
            Target = Foe->Ped;
            if (bLobs && !MayLob(Hero, Foe->At)) bLobs = false;         // another one than he had in mind, or somebody has come near him since
            break;
        }
        if (LobbedAt > 0.)          // and down before it goes off
        {
            Watch(4.f);
            if (Clock > LobbedAt + .4) { LobbedAt = -1.; ++Rounds; Turn(EStage::Back, Clock); }
            break;
        }
        if (bLobs)
        {
            // It leaves his hand at 1250 cm/s and gets 340 upwards besides (APalmArcadeProjectile): how high for so far, a little short, since it rolls on.
            const FVector To = Ped->GetActorLocation() - P;
            const double Range = To.Size2D() - 200.;
            double Up = 0.;
            for (; Up < 24.; Up += 1.)
            {
                const double Rises = 1250. * FMath::Sin(FMath::DegreesToRadians(Up)) + 340.;
                if (1250. * FMath::Cos(FMath::DegreesToRadians(Up)) * (Rises + FMath::Sqrt(Rises * Rises + 2. * 980. * 130.)) / 980. >= Range) break;
            }
            Wish.bLook = true;
            Wish.Quick = 6.f;
            Wish.Look = FRotator(Up, To.Rotation().Yaw, 0.);
            const FRotator Has = Hero.GetControlRotation();
            if (Hero.IsAiming() && FMath::Abs(FMath::FindDeltaAngleDegrees(Has.Yaw, Wish.Look.Yaw)) < 1.5 && FMath::Abs(FMath::FindDeltaAngleDegrees(Has.Pitch, Wish.Look.Pitch)) < 1.5)
            {
                Wish.Tap = EKeys::G;
                bLobs = false;
                bLobbed = true;
                LobbedAt = Clock;
                UE_LOG(LogPalmAutoFight, Display, TEXT("PALM_AUTO lobs: far_m=%.1f pitch=%.0f t=%.1f"), To.Size2D() * .01, Up, Clock);
            }
            break;
        }
        FVector Eye;
        FRotator Now;
        PC.GetPlayerViewPoint(Eye, Now);
        const FVector At = Ped->GetActorLocation() + Chest + Ped->GetVelocity() * .06;
        FRotator To = (At - Eye).Rotation();
        // A hand is never quite still, and a gun that fires less so.
        const double T = Clock * 2.1 + Phase, Shakes = FMath::Min(1., .35 + .2 * Burst);
        To.Yaw += Shakes * (.45 * FMath::Sin(T * 2.3) + .25 * FMath::Sin(T * 5.1));
        To.Pitch += Shakes * .3 * FMath::Sin(T * 3.7);
        Wish.bLook = true;
        Wish.Look = To;
        Wish.Quick = 7.f;
        const double Off = FMath::Max(.7, FMath::RadiansToDegrees(FMath::Atan(26. / FMath::Max(100., FVector::Dist(Eye, At)))));
        const bool bOnIt = Hero.IsAiming() && FMath::Abs(FMath::FindDeltaAngleDegrees(Now.Yaw, To.Yaw)) < Off && FMath::Abs(FMath::FindDeltaAngleDegrees(Now.Pitch, To.Pitch)) < Off * 1.6;
        if (Hero.bIsCrouched) NextShot = Clock + .25;           // down there the gun points at the ground: he gets up first, and brings it up
        if (Gun == 3 || Gun == 4)
        {
            if (Clock < NextShot) Wish.bFire = Burst > 0;
            else if (Burst > 0) { Burst = 0; NextShot = Clock + FMath::FRandRange(.3, .55); }
            else if (bOnIt) { Burst = 1; NextShot = Clock + FMath::FRandRange(.28, .45); ++Shots; Wish.bFire = true; }
        }
        else if (bOnIt && Clock > NextShot)
        {
            Wish.Tap = EKeys::LeftMouseButton;
            ++Shots;
            const bool bPause = ++Burst >= 3;
            NextShot = Clock + (Gun == 5 ? .95 : bPause ? FMath::FRandRange(.45, .7) : FMath::FRandRange(.27, .36));
            if (bPause) Burst = 0;
        }
        break;
    }
    case EStage::Back:
    {
        const double Left = FVector::Dist2D(P, Cover.Duck);
        Watch(4.f);
        if (Left < 60. || Clock > Since + 1.8) { Turn(EStage::Low, Clock); Rest = FMath::FRandRange(.8, 1.7); bReloads = false; NextShot = 0.; Wish.bLow = true; break; }
        Wish.bGo = true;
        Wish.To = Cover.Duck;
        break;
    }
    default: break;
    }
    return Wish;
}
