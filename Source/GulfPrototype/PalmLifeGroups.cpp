#include "PalmLife.h"
#include "PalmCityState.h"
#include "PalmMapBeachTraffic.h"
#include "PalmMapBeachWk.h"
#include "PalmMotion.h"
#include "PalmPed.h"
#include "PalmReact.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

// The part of UPalmLife for those who go together, two to four of them. Each has a place of his own beside or behind the one who leads, never quite the same
// step, and drifts a little; they talk while they walk, one at a time, with their hands; who is ahead waits for who is behind; where it is narrow they go one
// behind the other; at a shop window all of them stop. When they stop to talk they stand in a ring.

namespace
{
TAutoConsoleVariable<int32> CVarGroups(TEXT("palm.Life.Groups"), 1, TEXT("1 = two to four go together: half a step before or behind each other, they talk with their hands while they walk, wait for the slow one, go one behind the other where it is narrow and stop at a window. 0 = two side by side, as before."));

TAutoConsoleVariable<int32> CVarShare(TEXT("palm.Life.Share"), 1, TEXT("1 = in the rain two go under one umbrella, those with their own keep a canopy's width apart, and some stand and talk under theirs. 0 = who has no umbrella goes with nobody, and nobody stops to talk, as before."));

constexpr double GroupHeard = 4500.;        // from farther off nobody sees them talk
constexpr float GroupGait = .93f;           // who talks does not hurry

FVector GroupRight(const FVector& Way) { return FVector(-Way.Y, Way.X, 0.); }
}

bool UPalmLife::Groups() { return CVarGroups.GetValueOnGameThread() != 0; }
bool UPalmLife::Shares() { return CVarShare.GetValueOnGameThread() != 0; }

int32 UPalmLife::MostParties() const { return PalmCity::IsNight(this) ? 6 : 5; }

// Some of those who walk alone where nobody looks go together from now on.
bool UPalmLife::Gather(const FVector& At, bool bForce, double Now, int32 Count)
{
    FVector Beside;
    FMan* const Leads = Walker(At, bForce, Now, Beside);
    if (!Leads) return false;
    const uint32 Dice = HashCombineFast(GetTypeHash(++GroupNo * 131), GetTypeHash(int64(Now * 7.)));
    if (Count <= 0) Count = Dice % 100 < 36 ? 1 : Dice % 100 < 76 ? 2 : 3;
    APalmPed& First = *Leads->Ped;
    const FVector L = First.GetActorLocation(), Way = (First.Goal - L).GetSafeNormal2D(), Right = GroupRight(Way);
    const double Hand = (bRains && Shares()) || FVector::DotProduct(Beside - L, Right) > 0. ? 1. : -1.;       // the umbrella is in his right hand
    const bool bAbreast = Count == 2 && (Dice >> 8) % 2 == 0;
    int32 Alone = 0, Looked = 0, Came = 0;
    for (const FMan& Each : Men) Alone += !Each.bGuest && IsIdle(Each, Now);
    for (int32 N = 0; N < Men.Num() && Came < Count && Looked < (bForce ? 30 : 9); ++N)
    {
        FMan& Man = Men[(Turn + N * 3 + 1) % Men.Num()];
        if (&Man == Leads || Man.bJogs || !IsIdle(Man, Now) || (!Man.bGuest && Alone <= 5 && !bForce) || (bRains && !HasUmbrella(Man) && (Came > 0 || !Shares()))) continue;
        if (!bForce && IsWantedHere(Man.Ped->GetActorLocation(), L)) continue;
        ++Looked;
        if (!bForce && !Hidden(Man.Ped->GetActorLocation())) continue;
        // Beside him, then behind the two, then beside that one; or one on each side.
        const float Own = ((Dice >> (3 * Came)) & 7) / 7.f, Out = Came == 0 ? 74.f : bAbreast ? -75.f : Came == 1 ? 4.f : 78.f, Back = Came == 0 ? (Own < .5f ? -22.f : 17.f) + 10.f * Own : bAbreast ? 12.f + 24.f * Own : Came == 1 ? 108.f + 18.f * Own : 122.f + 22.f * Own;
        FVector Floor, Place = L + Right * (Hand * Out) - Way * Back;
        if (!Standable(Place, L.Z - 94., Floor, false)) continue;
        Place = Floor + FVector(0., 0., 94.);
        if ((!bForce && !Hidden(Place)) || !Pair(*Leads, *Man.Ped, Place, Now)) continue;
        FPair& New = Pairs.Last();
        New.Out = float(Hand * Out);
        New.Back = Back;
        New.Seed = Man.Seed;
        New.NextLook = Now + .3 + .15 * Came;
        if (!Man.bGuest) --Alone;
        ++Came;
    }
    if (Came > 1) UE_LOG(LogTemp, Display, TEXT("PALM_LIFE %d leads a group of %d at=(%.0f,%.0f) t=%.1f"), First.GetRosterIndex(), Came + 1, L.X, L.Y, Now);
    return Came > 0;
}

// The nearest door they pass, not yet behind them: there is a window beside it.
const UPalmLife::FDoor* UPalmLife::WindowBeside(const FVector& At, const FVector& Way)
{
    FDoor* Best = nullptr;
    double Near = FMath::Square(640.);
    for (FDoor& Each : Doors)
    {
        const UStaticMeshComponent* const Part = Each.Of.Get();
        if (Each.Known == 2 || !Part || !Part->IsVisible()) continue;
        const FVector To = Part->Bounds.Origin - At;
        const double Far = To.SizeSquared2D(), Along = FVector::DotProduct(To, Way);
        if (Far >= Near || Far < FMath::Square(180.) || Along < 60. || Along > 420. || FMath::Abs(To.Z) > 130.) continue;
        Near = Far;
        Best = &Each;
    }
    return Best && Check(*Best) ? Best : nullptr;
}

void UPalmLife::Together(double Now)
{
    for (int32 I = Pairs.Num() - 1; I >= 0; --I)        // whose companion has gone out of the world
    {
        if (Pairs[I].Leads.IsValid() && Pairs[I].With.IsValid()) continue;
        APalmPed* const Left = Pairs[I].With.Get();
        if (!Left) { Pairs.RemoveAt(I); continue; }
        Quit(*Left, Left->IsAvailable());
        I = FMath::Min(I, Pairs.Num());
    }
    for (const FPair& Each : Pairs)
    {
        const APalmPed* const Leads = Each.Leads.Get();
        if (Parties.ContainsByPredicate([Leads](const FParty& Its) { return Its.Leads.Get() == Leads; })) continue;
        FParty& New = Parties.AddDefaulted_GetRef();
        New.Leads = Each.Leads;
        New.Way = Each.Way;
        New.NextWord = Now + 1. + 2. * Each.Seed;
        New.NextSight = Now + FMath::FRandRange(6.f, 40.f);
    }
    for (int32 I = Parties.Num() - 1; I >= 0; --I) if (!Walk(Parties[I], Now)) Parties.RemoveAtSwap(I);
}

// He has been put down in another street, where nobody looks, and those who go with him come along.
void UPalmLife::Along(const APalmPed& Leads, double Now)
{
    const FVector L = Leads.GetActorLocation(), Way = (Leads.Goal - L).GetSafeNormal2D(), Right = GroupRight(Way);
    if (Way.IsNearlyZero()) return;
    int32 Came = 0;
    for (FPair& Each : Pairs)
    {
        APalmPed* const With = Each.Leads.Get() == &Leads ? Each.With.Get() : nullptr;
        if (!With || !With->IsAvailable() || With->IsHidden() || With->bScared || With->IsAsked() || With->FleeLeft > 0.f || !Hidden(With->GetActorLocation())) continue;       // who is seen stays, and walks alone from now on
        for (const FVector& Place : {L + Right * Each.Out - Way * Each.Back, L - Way * (105. + 95. * Came), L - Way * (200. + 95. * Came)})
        {
            FVector Floor;
            if (!Standable(Place, L.Z - 94., Floor, false) || (!bNewLens && !Hidden(Floor + FVector(0., 0., 94.)))) continue;       // in the first picture of another film camera nobody has seen where he was
            With->SetActorLocationAndRotation(Floor + FVector(0., 0., 94.), Way.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
            With->LastPosition = With->GetActorLocation();
            With->Goal = With->LastPosition + Way * 260.;
            With->Phase = 0.f;
            With->GetCharacterMovement()->StopMovementImmediately();
            With->GetMesh()->SetComponentTickIntervalAndCooldown(0.f);      // he may come from afar, where a few poses a second do
            Each.Way = Way;
            Each.bFile = Each.bStood = Each.bSpot = false;
            Each.NextLook = Now + .3 + .1 * Came;
            Each.Holds = 0.;
            ++Came;
            break;
        }
    }
    if (Came) UE_LOG(LogTemp, Display, TEXT("PALM_LIFE %d is taken along with %d at=(%.0f,%.0f) t=%.1f"), Leads.GetRosterIndex(), Came, L.X, L.Y, Now);
}

// He went with shorter steps for the sake of the others. Alone he goes at his own pace again, which is otherwise given to him only when he turns round at the end of his way.
void UPalmLife::OwnPace(FMan& Leads) const
{
    APalmPed* const Ped = Leads.Ped.Get();
    if (!Ped || Leads.Job != EJob::None || !Ped->MayAsk()) return;
    float& Most = Leads.SlowUntil > 0. ? Leads.Full : Ped->GetCharacterMovement()->MaxWalkSpeed;        // behind somebody slower: once he is past
    Most = FMath::Max(Most, (135.f + Ped->GetRosterIndex() % 6 * 5.f) * UPalmMotionLibrary::ActivePlan().PedestrianPace * Ped->Pace);
}

// One group, sixteen times a second. False: it is no group any more.
bool UPalmLife::Walk(FParty& Party, double Now)
{
    APalmPed* const Leads = Party.Leads.Get();
    FMan* const First = Leads ? ManOf(Leads) : nullptr;
    const bool bBusy = First && (First->Job == EJob::Crosses || First->Job == EJob::Shelters);
    const bool bWet = bRains && First && !HasUmbrella(*First);         // each of them for himself under a roof
    const bool bOver = !First || bWet || !Leads->IsAvailable() || Leads->IsHidden() || (Leads->IsTaken() && !bBusy) || Leads->bScared || Leads->IsAsked() || Leads->bFollowing || (Leads->FleeLeft > 0.f && !bBusy);
    if (!bOver && !bBusy && !Party.Was.IsZero() && FVector::DistSquared2D(Leads->GetActorLocation(), Party.Was) > FMath::Square(900.))
    {
        Along(*Leads, Now);
        Party.Way = (Leads->Goal - Leads->GetActorLocation()).GetSafeNormal2D();
        Party.bStood = Party.bWord = false;
        Party.SightUntil = 0.;
    }
    if (Leads) Party.Was = Leads->GetActorLocation();
    TArray<APalmPed*, TInlineAllocator<4>> Gone, Who;       // Who: he first
    if (Leads) Who.Add(Leads);
    for (const FPair& Each : Pairs)
    {
        APalmPed* const With = Each.With.Get();
        if (Each.Leads.Get() != Leads || !With) continue;
        const FMan* const Man = ManOf(With);
        const bool bLost = bOver || !Man || (bRains && !HasUmbrella(*Man) && !IsUnder(Each)) || !With->IsAvailable() || With->IsHidden() || With->bScared || With->IsAsked() || With->bFollowing || (With->FleeLeft > 0.f && !bBusy) ||
            FVector::DistSquared2D(Leads->GetActorLocation(), With->GetActorLocation()) > FMath::Square(1300.) || FMath::Abs(Leads->GetActorLocation().Z - With->GetActorLocation().Z) > 160.;
        if (bLost) Gone.Add(With); else Who.Add(With);
    }
    for (APalmPed* const With : Gone)
    {
        if (FMan* const Man = ManOf(With)) { Man->NotBefore = Now + 12.; Man->Adds = EPalmPose::None; }
        Quit(*With, With->IsAvailable());       // takes him out of Pairs, too
    }
    if (bOver || Who.Num() < 2)
    {
        if (First) { First->Adds = EPalmPose::None; OwnPace(*First); }
        return false;
    }

    const FVector L = Leads->GetActorLocation(), Speed = Leads->GetVelocity();
    for (int32 I = 1; I < Who.Num(); ++I) if (Who[I]->ReplyState != APalmPed::EReplyState::None && !bBusy) Leads->Phase = FMath::Max(Leads->Phase, .8f);       // the player talks with one of them, the others wait
    const bool bGoes = Leads->Phase <= 0.f && Leads->ReplyState == APalmPed::EReplyState::None && Speed.SizeSquared2D() > FMath::Square(25.);
    if (bGoes) Party.Way = FMath::Lerp(Party.Way, Speed.GetSafeNormal2D(), .22).GetSafeNormal2D();
    if (Party.Way.IsNearlyZero()) Party.Way = Leads->GetActorForwardVector().GetSafeNormal2D();
    const FVector Way = Party.Way, Right = GroupRight(Way);
    const bool bNear = FVector::DistSquared(L, Eyes) < FMath::Square(GroupHeard);
    UPalmReact* const React = bNear ? UPalmReact::Of(GetWorld()) : nullptr;

    // A window: all of them stop and one points at something in it.
    const bool bClose = FVector::DistSquared2D(L, Eyes) < FMath::Square(700.);        // nobody stops right before the eye that watches him
    if (bGoes && !bBusy && !bRains && !bClose && Now >= Party.NextSight)
    {
        Party.NextSight = Now + .5;
        if (const FDoor* const Front = WindowBeside(L, Way))
        {
            const FVector Along = GroupRight(Front->Out);
            Party.Sight = Front->At + Along * (FVector::DotProduct(L + Way * 160. - Front->At, Along) * .75) + FVector(0., 0., 130.);
            const float Stays = FMath::FRandRange(6.5f, 11.f);
            Party.SightUntil = Now + Stays;
            Party.PointsAt = Now + FMath::FRandRange(1.8f, 3.4f);
            Party.NextSight = Now + FMath::FRandRange(55.f, 120.f);
            Leads->Phase = Leads->FacesFor = Stays;
            Leads->Faces = FVector(Party.Sight.X, Party.Sight.Y, L.Z);
            UE_LOG(LogTemp, Display, TEXT("PALM_LIFE a group of %d looks at a window at=(%.0f,%.0f) t=%.1f"), Who.Num(), L.X, L.Y, Now);
        }
    }
    const bool bWindow = !bGoes && Now < Party.SightUntil;
    if (bGoes)
    {
        if (Party.bStood && !bBusy) for (FPair& Each : Pairs) if (Each.Leads.Get() == Leads) Each.Holds = Now + .1 + .7 * Each.Seed;       // they do not all set off with the same foot
        Party.bStood = Party.bWord = false;
    }
    else if (!Party.bStood && Leads->Phase > 0.f)
    {
        // They have stopped. For a word? Then in a ring, he on his side of it.
        Party.bStood = true;
        Party.bWord = !bWindow && !bBusy && !bClose && Leads->FacesFor <= 0.f && Leads->Phase < 5.f && FMath::FRand() < .6f;
        if (Party.bWord) Leads->Phase = Leads->FacesFor = FMath::FRandRange(8.f, 16.f);
        const FVector Middle = L + Way * (Who.Num() > 2 ? 62. : 56.);
        if (Party.bWord) Leads->Faces = Middle;
        int32 N = 0;
        for (FPair& Each : Pairs)
        {
            if (Each.Leads.Get() != Leads) continue;
            Each.Stops = Now;
            const double Angle = 360. * ++N / Who.Num() + 16. * (Each.Seed - .5);
            FVector Floor;
            Each.bSpot = Party.bWord && !IsUnder(Each) && Standable(Middle + (-Way).RotateAngleAxis(Angle, FVector::UpVector) * (Who.Num() > 2 ? 64. : 58.) * (bRains && Shares() ? 1.3 : 1.), L.Z - 94., Floor, false);
            if (Each.bSpot) Each.Spot = Floor + FVector(0., 0., 94.);
        }
    }

    double Late = 0., Hand = 0.;
    int32 Files = 0, Rank = 0;
    const bool bNarrow = bGoes && Pairs.ContainsByPredicate([Leads](const FPair& Each) { return Each.bFile && Each.Leads.Get() == Leads; });
    for (FPair& Pair : Pairs)
    {
        if (Pair.Leads.Get() != Leads) continue;
        if (++Rank == 1) Hand = Pair.Out < 0.f ? -1. : 1.;
        APalmPed& With = *Pair.With;
        FMan& Man = *ManOf(&With);
        const FVector P = With.GetActorLocation();
        UCharacterMovementComponent* const Move = With.GetCharacterMovement();
        const bool bUnder = IsUnder(Pair);
        const double Wide = bRains && !bUnder && Shares() && FMath::Abs(Pair.Out) > 30.f ? 1.42 : 1.;       // two umbrellas side by side
        Man.Pose = bRains && HasUmbrella(Man) && (!bUnder || Pair.bFile) ? EPalmPose::Umbrella : Man.Carries != EPalmProp::None ? EPalmPose::Coffee : Man.Adds;
        if (With.ReplyState != APalmPed::EReplyState::None || With.FleeLeft > 0.f) continue;       // he answers the player, or jumps out of the way of a car
        if (bGoes && Now >= Pair.NextLook)
        {
            Pair.NextLook = Now + .5;
            const auto IsClear = [&](double Out)
            {
                const FVector From = L + Right * Out - Way * FMath::Max(0.f, Pair.Back), To = From + Way * 190.;
                double Off = 1.e9;
                if (!bBusy && (PalmBeachTraffic::OnCarriageway(To.X, To.Y, &Off) || Off < 35.)) return false;
                FHitResult Hit;
                return !GetWorld()->SweepSingleByObjectType(Hit, From, To, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(29.f, 50.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmLifeGroup), false, &With));
            };
            const bool bTaken = Pairs.ContainsByPredicate([&](const FPair& Other) { return &Other != &Pair && Other.Leads.Get() == Leads && !Other.bFile && FMath::Abs(Other.Out + Pair.Out) < 60.f && FMath::Abs(Other.Back - Pair.Back) < 60.f; });
            const bool bWas = Pair.bFile;
            if (IsClear(Pair.Out * Wide)) Pair.bFile = false;
            else if (!bTaken && !bUnder && FMath::Abs(Pair.Out) > 30.f && IsClear(-Pair.Out * Wide)) { Pair.Out = -Pair.Out; Pair.bFile = false; }
            else Pair.bFile = true;
            if (bWas != Pair.bFile) Pair.NextLook = Now + 1.2;       // not to and fro at every post
        }
        // His place drifts: nobody walks on rails beside somebody.
        const double Drift = 11. * FMath::Sin(Now * .61 + Pair.Seed * 6.3) + 7. * FMath::Sin(Now * .23 + Pair.Seed * 17.), Sways = 5. * FMath::Sin(Now * .41 + Pair.Seed * 11.);
        const bool bFile = Pair.bFile || (bNarrow && FMath::Abs(Pair.Out) < 30.f);
        const double Back = bFile ? 96. * ++Files : bUnder ? .3 * Drift - 5. : bGoes ? Pair.Back + Drift : FMath::Min(double(Pair.Back), 30.);
        const double Out = bFile ? Sways * 2. : bUnder ? 67. + .4 * Sways : !bGoes ? Hand * Wide * (Rank == 1 ? 76. : Rank == 2 ? -79. : 153.) : Pair.Out * Wide + Sways;      // when they stop, all in a row
        const FVector Place = !bGoes && Pair.bSpot && Party.bWord ? Pair.Spot : L + Right * Out - Way * Back;
        With.Swerve = Leads->Swerve;
        if (Now < Pair.Holds) { With.Phase = 1.f; continue; }
        if (bGoes)
        {
            const double Lag = FVector::DotProduct(Place - P, Way);
            Late = FMath::Max(Late, Lag);
            With.Phase = 0.f;
            With.Goal = Place + Way * 260.;
            Move->MaxWalkSpeed = float(FMath::Clamp(Leads->GetCharacterMovement()->MaxWalkSpeed + Lag * .85, 45., Lag > 260. || (bBusy && Lag > 115.) || Leads->GetCharacterMovement()->MaxWalkSpeed > 198.f ? 300. : 192.));       // from 198 on it is a jog
            Pair.bStood = false;
            continue;
        }
        With.Swerve = 0.f;
        if (!Pair.bStood && Now < Pair.Stops + 4. && FVector::DistSquared2D(P, Place) > FMath::Square(Pair.bSpot ? 42. : 60.))        // or something is in his way there
        {
            With.Phase = 0.f;
            With.Goal = Place + (Place - P).GetSafeNormal2D() * 62.;
            Move->MaxWalkSpeed = 95.f + 40.f * Pair.Seed;
            continue;
        }
        Pair.bStood = true;
        With.Phase = 1.f;
        if (bBusy) With.Faces = P + (Leads->Faces - L);                     // over the road, or out of the porch
        else if (bWindow) With.Faces = FVector(Party.Sight.X, Party.Sight.Y, P.Z);
        else With.Faces = Party.bWord ? L + Way * 60. : Leads->FacesFor > 0.f ? P + (Leads->Faces - L) : L;
        With.FacesFor = .4f;
    }

    // Who is behind is waited for.
    if (bGoes && !bBusy)
    {
        const float Own = (135.f + Leads->GetRosterIndex() % 6 * 5.f) * UPalmMotionLibrary::ActivePlan().PedestrianPace * Leads->Pace * GroupGait, Wants = Own * (Late > 180. ? .55f : Late > 100. ? .8f : 1.f);
        float& Most = Leads->GetCharacterMovement()->MaxWalkSpeed;
        Most = FMath::FInterpConstantTo(Most, Wants, .0625f, 110.f);
    }

    // The words go round, with a silence now and then.
    if (!React)
    {
        for (APalmPed* const Each : Who) if (FMan* const Man = ManOf(Each)) Man->Adds = EPalmPose::None;
        return true;
    }
    APalmPed* Tells = Party.Tells.Get();
    if (!Who.Contains(Tells)) Tells = nullptr;
    const bool bTalks = !bBusy || bGoes;        // at the kerb they mind the cars
    if (Now >= Party.NextWord)
    {
        const bool bQuiet = Tells && FMath::FRand() < (bGoes ? .25f : .12f);
        int32 Next = FMath::RandHelper(Who.Num());
        if (Who[Next] == Tells) Next = (Next + 1) % Who.Num();
        Tells = bQuiet || !bTalks ? nullptr : Who[Next];
        Party.Tells = Tells;
        Party.NextWord = Now + (Tells ? FMath::FRandRange(2.8f, 6.8f) : FMath::FRandRange(1.2f, 3.2f));
        Party.NextTurn = Now + FMath::FRandRange(0.f, .4f);
        for (FPair& Each : Pairs) if (Each.Leads.Get() == Leads) Each.NextTurn = Now + FMath::FRandRange(.1f, .9f);
        if (Tells && !bGoes && !bWindow && Party.bWord && !Tells->Motion.IsGesturing()) Tells->Motion.Gesture(TEXT("Talk"));
    }
    const bool bPoints = bWindow && Now >= Party.PointsAt && Now < Party.PointsAt + 1.9;
    static constexpr EPalmPose Rests[] = {EPalmPose::Pockets, EPalmPose::Crossed, EPalmPose::None, EPalmPose::OneHip, EPalmPose::Pockets, EPalmPose::Hips, EPalmPose::Crossed};
    for (int32 I = 0; I < Who.Num(); ++I)
    {
        APalmPed* const Each = Who[I];
        FMan* const Man = ManOf(Each);
        const FPair* const His = Pairs.FindByPredicate([&](const FPair& Pair) { return I == 0 ? Pair.Leads.Get() == Leads : Pair.With.Get() == Each; });
        const bool bSays = Each == Tells && bGoes && bTalks && !Man->bJogs, bRests = (bWindow || Party.bWord) && Each != Tells && His && (I == 0 || His->bStood) && Now > His->Stops + .6 + 2. * Man->Seed;       // who listens has his hands somewhere, each his own way
        Man->Adds = bPoints && I == Who.Num() - 1 ? EPalmPose::Point : bSays ? EPalmPose::Chat : bRests ? Rests[(Man->Hash / 7 + I) % UE_ARRAY_COUNT(Rests)] : EPalmPose::None;
    }
    // Eyes go to who talks, and he looks from one to the other; in between everybody sees where he goes.
    const auto Turns = [&](APalmPed& Ped, double& Next)
    {
        if (Now < Next || (bBusy && !bGoes)) return;
        const float Seconds = FMath::FRandRange(1.3f, 2.7f);
        Next = Now + Seconds + FMath::FRandRange(.5f, 1.6f);
        if (bWindow) { React->Notice(Ped, nullptr, Party.Sight + FVector(0., 0., FMath::FRandRange(-50.f, 40.f)) + GroupRight(Party.Sight - L).GetSafeNormal() * FMath::FRandRange(-90.f, 90.f), Seconds); return; }
        APalmPed* To = &Ped == Tells ? Who[FMath::RandHelper(Who.Num())] : Tells;
        if (!To && FMath::FRand() < .35f) To = Who[FMath::RandHelper(Who.Num())];
        if (To && To != &Ped) React->Notice(Ped, To, FVector::ZeroVector, Seconds);
    };
    if (!bBusy) Turns(*Leads, Party.NextTurn);
    for (FPair& Each : Pairs) if (Each.Leads.Get() == Leads) Turns(*Each.With, Each.NextTurn);
    return true;
}

// ---- For films.

// So many who have nothing to do, first those who are not in the picture: they stand there as a group, and the first leads. Nobody: there are not enough of them.
UPalmLife::FMan* UPalmLife::CastOf(int32 Count, const FVector& Place, const FVector& Way, double Now)
{
    TArray<FMan*, TInlineAllocator<4>> Cast;
    for (const bool bUnseen : {true, false})
        for (int32 N = 0; N < Men.Num() && Cast.Num() < Count; ++N)
        {
            FMan& Man = Men[(GroupNo * 5 + N) % Men.Num()];
            if (Man.bJogs || Cast.Contains(&Man) || !IsIdle(Man, Now) || Man.Ped->GetRole() != EPalmRole::Resident || (bRains && !HasUmbrella(Man) && (Cast.Num() != 1 || !Shares())) || (bUnseen && InPicture(Man.Ped->GetActorLocation()))) continue;
            Cast.Add(&Man);
        }
    // Everybody has company: then some whom one does not see leave theirs.
    for (int32 N = 0; N < Men.Num() && Cast.Num() < FMath::Min(Count, 3); ++N)
    {
        FMan& Man = Men[(GroupNo * 5 + N) % Men.Num()];
        APalmPed* const Ped = Man.Ped.Get();
        if (!Ped || Man.bJogs || Man.bServes || Cast.Contains(&Man) || (Man.Job != EJob::None && Man.Job != EJob::Strolls) || Ped->GetRole() != EPalmRole::Resident || !Ped->IsAvailable() || Ped->IsHidden() || Ped->bScared || Ped->IsAsked() || Ped->bFollowing ||
            Ped->FleeLeft > 0.f || GuestOf(Ped) || InPicture(Ped->GetActorLocation()) || (bRains && !HasUmbrella(Man))) continue;
        TArray<APalmPed*, TInlineAllocator<4>> His;
        for (const FPair& Each : Pairs) if (Each.Leads.Get() == Ped && Each.With.IsValid()) His.Add(Each.With.Get());
        for (APalmPed* const With : His) Quit(*With, With->IsAvailable());
        Parties.RemoveAll([Ped](const FParty& Each) { return Each.Leads.Get() == Ped; });
        Quit(*Ped, true);
        Cast.Add(&Man);
    }
    if (Cast.Num() < 2) return nullptr;
    ++GroupNo;
    APalmPed& First = *Cast[0]->Ped;
    First.Resettle(Place, Way);
    First.Goal = Place + Way * 2000.;
    const FVector Right = GroupRight(Way);
    static constexpr float Outs[3] = {76.f, 6.f, 82.f}, Backs[3] = {-20.f, 112.f, 134.f};
    for (int32 I = 0; I < Cast.Num(); ++I)
    {
        Cast[I]->Carries = EPalmProp::None;         // to have the hands free
        if (I == 0) continue;
        FVector Floor;
        if (!Standable(Place + Right * Outs[I - 1] - Way * Backs[I - 1], Place.Z - 94., Floor, false)) Floor = Place - Way * (90. * I) - FVector(0., 0., 94.);
        if (!Pair(*Cast[0], *Cast[I]->Ped, Floor + FVector(0., 0., 95.), Now)) continue;
        Pairs.Last().Out = Outs[I - 1];
        Pairs.Last().Back = Backs[I - 1];
        Pairs.Last().Seed = Cast[I]->Seed;
    }
    return Cast[0];
}

// A group comes along the pavement towards the camera and past it.
bool UPalmLife::StageGroup(double Now)
{
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    FVector At, Point, Way;
    FRotator Lens;
    float Wide = 0.f;
    if (!Groups() || !PC || !PalmBeachWalk::View(*PC, At, Lens, Wide)) return false;
    const FVector Ahead = Lens.Vector().GetSafeNormal2D();
    if (!PalmBeachWalk::StripNear(At + Ahead * 1650., 800., Point, Way)) return false;
    if (FVector::DotProduct(Way, Ahead) > 0.) Way = -Way;
    FMan* const Leads = CastOf(3 + GroupNo % 2, Point + FVector(0., 0., 95.), Way, Now);
    if (!Leads) return false;
    Leads->Ped->HalfWay = 3600.f;
    Leads->Ped->Goal = Leads->Ped->Home + Way * 3600.;
    UE_LOG(LogTemp, Display, TEXT("PALM_LIFE film group at=(%.0f,%.0f) t=%.1f"), Point.X, Point.Y, Now);
    return true;
}
