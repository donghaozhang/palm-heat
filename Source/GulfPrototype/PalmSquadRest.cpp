// They have given up. One of them says so over his radio, the guns go into their holsters, those who searched together look at each other, and then one after the other
// goes back to his beat, out of the passage by the way he can walk.
#include "PalmSquad.h"
#include "GulfCharacter.h"
#include "PalmPed.h"
#include "PalmPoliceFire.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<int32> CVarSquadRest(TEXT("palm.Squad.Rest"), 1, TEXT("0: once they have given up all of the police turn away in the same moment, the guns gone from their hands (as before). 1: they say so, put them away and go one after the other"));

constexpr double RadioFrom = 1.3, RadioUntil = 4.1, CopyAt = 3.5;       // seconds after the last star

void RestPose(const APalmPed& P, EPalmPose Kind, bool bGesture)
{
    if (UPalmMotionAnimInstance* const Its = Cast<UPalmMotionAnimInstance>(P.GetMesh()->GetAnimInstance())) { Its->Pose.Kind = Kind; Its->Pose.bGesture = bGesture; }
}
}

bool UPalmSquad::RestOn() { return IsOn() && CVarSquadRest.GetValueOnGameThread() != 0; }

void UPalmSquad::BeginRest(double Now)
{
    if (!Rests.IsEmpty()) return;
    for (const FMan& M : Men)
    {
        APalmPed* const P = M.Ped.Get();
        if (!P || !P->IsAvailable() || P->IsHidden() || P->bAsked) continue;
        FRest& R = Rests.AddDefaulted_GetRef();
        R.Ped = P;
        R.Mate = M.Mate;
        R.Since = Now;
        R.Turns = (M.LooksAt - P->GetActorLocation()).GetSafeNormal2D();
        if (R.Turns.IsNearlyZero()) R.Turns = P->GetActorForwardVector().GetSafeNormal2D();
    }
    // The one who is best seen and heard speaks for them.
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : Him;
    Rests.Sort([&Eye](const FRest& A, const FRest& B) { return FVector::DistSquared(A.Ped->GetActorLocation(), Eye) < FVector::DistSquared(B.Ped->GetActorLocation(), Eye); });
    for (int32 I = 0; I < Rests.Num(); ++I)
    {
        FRest& R = Rests[I];
        R.Rank = I;
        R.GoesAt = Now + 5.4 + 1.3 * I + FMath::FRandRange(0., .9);
        FPalmPoliceFire::PutAway(*R.Ped, float(.5 + .5 * (I % 4) + FMath::FRandRange(0., .35)));
    }
    if (!Rests.IsEmpty()) UE_LOG(LogTemp, Display, TEXT("PALM_REST begins men=%d after=%.1f t=%.2f"), Rests.Num(), Now - SearchedAt, Now);
}

void UPalmSquad::EndRest(int32 Index)
{
    if (const APalmPed* const P = Rests[Index].Ped.Get(); P && Rests[Index].bPose) RestPose(*P, EPalmPose::None, false);
    Rests.RemoveAt(Index);
}

// Every frame: whoever still stands does so, whatever his beat has just told him, and holds his hands as it suits.
void UPalmSquad::KeepRest(double Now)
{
    for (int32 I = Rests.Num() - 1; I >= 0; --I)
    {
        FRest& R = Rests[I];
        APalmPed* const P = R.Ped.Get();
        // Longer than that only if nobody has asked him for his thoughts all the while: then his beat has him back.
        if (!P || !P->IsAvailable() || P->IsHidden() || P->bAsked || !RestOn() || Now - R.Since > 75.) { EndRest(I); continue; }
        if (R.bGoes) continue;
        // A car comes at him, or somebody speaks to him: that goes first, and he needs his hands for it.
        if (P->FleeLeft > 0.f || P->ReplyState != APalmPed::EReplyState::None)
        {
            if (R.bPose) { R.bPose = false; RestPose(*P, EPalmPose::None, false); }
            continue;
        }
        P->Goal = P->GetActorLocation();
        P->Phase = .5f;
        FVector Barrel;
        if (FPalmPoliceFire::Muzzle(*P, Barrel)) continue;                      // his hand is not empty yet
        const double T = Now - R.Since, Hand = P->GetRosterIndex();
        const EPalmPose Kind = R.Rank == 0 && T > RadioFrom && T < RadioUntil ? EPalmPose::Umbrella
            : R.Rank > 0 && T > 2.2 + .3 * R.Rank && Now < R.GoesAt - .5 ? (int32(Hand) % 3 == 0 ? EPalmPose::Hips : int32(Hand) % 3 == 1 ? EPalmPose::Crossed : EPalmPose::None) : EPalmPose::None;
        if (Kind == EPalmPose::None && !R.bPose) continue;
        R.bPose = Kind != EPalmPose::None;
        RestPose(*P, Kind, P->Motion.IsGesturing());
    }
}

// One of his thoughts while nobody is wanted any more. True: his beat has to wait.
bool UPalmSquad::Resting(APalmPed& Man, double Now)
{
    const int32 Index = Rests.IndexOfByPredicate([&Man](const FRest& R) { return R.Ped.Get() == &Man; });
    if (Index == INDEX_NONE) return false;
    FRest& R = Rests[Index];
    const FVector Here = Man.GetActorLocation();
    const double T = Now - R.Since;
    if (!R.bGoes && Now >= R.GoesAt)
    {
        R.bGoes = true;
        R.WentAt = Now;
        R.WentFrom = Here;
        WayHome(Man, R.Route);
        if (R.bPose) { R.bPose = false; RestPose(Man, EPalmPose::None, false); }
        UE_LOG(LogTemp, Display, TEXT("PALM_REST man=%d goes legs=%d after=%.1f t=%.2f"), Man.GetRosterIndex(), R.Route.Num(), T, Now);
    }
    if (R.bGoes)
    {
        while (R.Route.IsValidIndex(R.Leg) && FVector::DistSquared2D(Here, R.Route[R.Leg]) < FMath::Square(100.)) ++R.Leg;
        if (FVector::DistSquared2D(Here, R.WentFrom) > FMath::Square(20.)) { R.WentFrom = Here; R.WentAt = Now; }
        if (!R.Route.IsValidIndex(R.Leg) || Now - R.WentAt > 1.6 || T > 60.)
        {
            EndRest(Index);
            Man.NextStop();
            Man.Phase = 0.f;                                                    // on to his beat without another halt
            return true;
        }
        Man.Phase = 0.f;
        Man.Goal = R.Route[R.Leg];
        Man.GetCharacterMovement()->MaxWalkSpeed = 140.f;
        return true;
    }

    // First once more round himself, then to the one who speaks or to his mate.
    const APalmPed* const Speaker = Rests[0].Ped.Get();
    const APalmPed* Other = R.Mate.Get();
    if (R.Rank > 0 && Speaker && Speaker != &Man && T < CopyAt + 1.2 && FVector::DistSquared2D(Speaker->GetActorLocation(), Here) < FMath::Square(1400.)) Other = Speaker;
    if (Other && (!Other->IsAvailable() || FVector::DistSquared2D(Other->GetActorLocation(), Here) > FMath::Square(1400.))) Other = nullptr;
    if (R.Rank == 0 && T < RadioUntil) Other = nullptr;
    const bool bRound = T < 1.4 || !Other;
    const FVector To = bRound ? Here + R.Turns.RotateAngleAxis(55. * FMath::Sin(T * 1.5 + R.Rank * 2.), FVector::UpVector) * 600. + FVector(0., 0., R.Rank == 0 && T > RadioFrom && T < RadioUntil ? -160. : 40.) : Other->GetActorLocation() + FVector(0., 0., 60.);
    Man.Phase = 1.f;
    if (!bRound) { Man.Faces = To; Man.FacesFor = .8f; }
    FPalmPoliceFire::Glance(Man, To, .7f);
    AGulfCharacter* const Hero = Man.Player.Get();
    if (!Hero || R.bSaid) return true;
    if (R.Rank == 0 && T > RadioFrom + .5) R.bSaid = Talk.Say(Man, *Hero, EPalmLine::StandDown) || T > RadioUntil;
    else if (R.Rank == 1 && T > CopyAt) R.bSaid = Talk.Say(Man, *Hero, EPalmLine::Copy) || T > CopyAt + 1.5;
    return true;
}
