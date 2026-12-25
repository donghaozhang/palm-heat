#include "PalmGaze.h"

#include "GulfCharacter.h"
#include "PalmCityState.h"
#include "PalmMapBeachWk.h"
#include "PalmMotion.h"
#include "PalmPed.h"
#include "PalmRoster.h"
#include "PalmSkin.h"
#include "PalmVehicle.h"

#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"

namespace
{
TAutoConsoleVariable<int32> CVarPalmGaze(TEXT("palm.Gaze"), 1,
    TEXT("1 = who is near the lens looks at things, blinks, and has lashes and brows. 0 = eyes that stare ahead, as before. At once."));
TAutoConsoleVariable<float> CVarPalmGazeHair(TEXT("palm.Gaze.Hair"), 1.f, TEXT("How far long hair swings when the head moves. 0 = it is as stiff as a helmet. At once."));
TAutoConsoleVariable<int32> CVarPalmGazeMouth(TEXT("palm.Gaze.Mouth"), 1, TEXT("1 = who says something near the lens moves his mouth. 0 = he speaks with his lips shut. At once."));
TAutoConsoleVariable<int32> CVarPalmGazeMost(TEXT("palm.Gaze.Most"), 4, TEXT("How many people at once, the nearest."));
TAutoConsoleVariable<int32> CVarPalmGazeHead(TEXT("palm.Gaze.Head"), 1, TEXT("1 = the head follows the eyes. 0 = the eyes alone."));
TAutoConsoleVariable<int32> CVarPalmGazeWheel(TEXT("palm.Gaze.Wheel"), 1, TEXT("1 = the player at the wheel turns his head: into the bend, to a mirror, after a car. 0 = only his eyes move, and he sits there like a doll. At once."));

// As if through the player's lens: a long one brings somebody nearer.
constexpr float PalmGazeIn = 900.f, PalmGazeOut = 1080.f;
constexpr float PalmGazeHears = 380.f;              // so far away who speaks is looked at
constexpr float PalmGazeRaces = 700.f;              // who goes past the lens faster than this, or it past him, is gone before one could see him blink
constexpr float PalmGazeAside = .34f, PalmGazeUp = .30f, PalmGazeDown = .40f;       // as far as an eye turns with ease, radians. At .5 the iris sits in the corner, and from some metres away only white is left

UPalmMotionAnimInstance* PalmGazeBody(const ACharacter& Who) { return Who.GetMesh() ? Cast<UPalmMotionAnimInstance>(Who.GetMesh()->GetAnimInstance()) : nullptr; }
FVector PalmGazeFace(const AActor& Who) { return Who.GetActorLocation() + FVector(0., 0., Cast<ACharacter>(&Who) ? 66. : 30.); }
bool PalmGazeAlive(const ACharacter& Who)
{
    if (const APalmPed* const Ped = Cast<APalmPed>(&Who)) return Ped->IsAvailable();
    const AGulfCharacter* const Hero = Cast<AGulfCharacter>(&Who);
    return !Hero || !Hero->IsDead();
}
/** The hands and the eyes have work to do: the head is not ours. */
bool PalmGazeBusy(const ACharacter& Who, const UPalmMotionAnimInstance& Its)
{
    const AGulfCharacter* const Hero = Cast<AGulfCharacter>(&Who);
    return Its.bAims || (Hero && Hero->IsAiming());
}
/** Eight numbers in the room of four, for a body has only thirty-six and its clothes need twenty-four of them. Fine keeps its 4096th part, and below that lies Coarse, a whole Reach of it 127 steps long. A float holds both to the last bit.
    M_PalmFace and its like take them apart again, with the same Reach. Naught and naught is naught. */
FVector4 PalmGazeFold(const FVector4& Fine, const FVector4& Coarse, const FVector4& Reach)
{
    const auto One = [](double Is, double Too, double Most) { return (FMath::RoundToDouble(FMath::Clamp(Is, -15.9, 15.9) * 4096.) + FMath::RoundToDouble(FMath::Clamp(Too / Most, -1., 1.) * 127.) / 256.) / 4096.; };
    return FVector4(One(Fine.X, Coarse.X, Reach.X), One(Fine.Y, Coarse.Y, Reach.Y), One(Fine.Z, Coarse.Z, Reach.Z), One(Fine.W, Coarse.W, Reach.W));
}
}

TStatId UPalmGaze::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmGaze, STATGROUP_Tickables);
}

void UPalmGaze::Deinitialize()
{
    Near.Reset();
    Talks.Reset();
    Says.Reset();
    Super::Deinitialize();
}

void UPalmGaze::Talk(ACharacter* One, ACharacter* Other, float Seconds)
{
    UWorld* const World = One && Other ? One->GetWorld() : nullptr;
    UPalmGaze* const Us = World ? World->GetSubsystem<UPalmGaze>() : nullptr;
    if (!Us) return;
    const double Now = World->GetTimeSeconds();
    Us->Talks.RemoveAllSwap([One, Other, Now](const FPair& Each) { return Now > Each.Until || Each.One == One || Each.Other == One || Each.One == Other || Each.Other == Other; });
    Us->Talks.Add({One, Other, Now + Seconds});
    for (FEyes& Each : Us->Near) if (Each.Who == One || Each.Who == Other) Each.Until = 0.;     // at once
}

void UPalmGaze::Say(ACharacter* Who, float Seconds)
{
    UWorld* const World = Who ? Who->GetWorld() : nullptr;
    UPalmGaze* const Us = World ? World->GetSubsystem<UPalmGaze>() : nullptr;
    if (!Us) return;
    const double Now = World->GetTimeSeconds();
    const bool bGoesOn = Us->Says.ContainsByPredicate([Who, Now](const FSays& Each) { return Each.Who == Who && Now < Each.Until; });
    Us->Says.RemoveAllSwap([Who, Now](const FSays& Each) { return Now > Each.Until || Each.Who == Who || !Each.Who.IsValid(); });
    Us->Says.Add({Who, Now + Seconds});
    if (bGoesOn) return;
    ++Us->Said;
    for (FEyes& Each : Us->Near)        // who stands with him looks up
        if (const ACharacter* const Other = Each.Who.Get(); Other && Other != Who && FVector::DistSquared(Other->GetActorLocation(), Who->GetActorLocation()) < FMath::Square(PalmGazeHears))
            Each.Until = FMath::Min(Each.Until, Now + FMath::FRandRange(.12f, .45f));
}

APalmPed* UPalmGaze::Meant(const AGulfCharacter& Hero, float Within)
{
    const UWorld* const World = Hero.GetWorld();
    if (!World || CVarPalmGaze.GetValueOnGameThread() == 0) return nullptr;
    const FVector Looks = Hero.GetControlRotation().Vector().GetSafeNormal2D();
    APalmPed* Best = nullptr;
    double Least = MAX_dbl, Nearest = MAX_dbl, His = 0.;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(World))
    {
        APalmPed* const Ped = Cast<APalmPed>(Each.Get());
        if (!Ped || !Ped->IsAvailable() || Ped->IsHidden()) continue;
        const FVector To = Ped->GetActorLocation() - Hero.GetActorLocation();
        const double Far = To.Size();
        if (Far > Within) continue;
        const double Seems = Far * (1. + 1.5 * (1. - FVector::DotProduct(To.GetSafeNormal2D(), Looks)));       // who is behind him seems four times as far
        if (Seems < Least) { Least = Seems; Best = Ped; His = Far; }
        Nearest = FMath::Min(Nearest, Far);
    }
    if (Best) UE_LOG(LogTemp, Display, TEXT("PALM_GAZE he means %s at %.0f cm, the nearest one is at %.0f"), *Best->GetName(), His, Nearest);
    return Best;
}

/** Takes somebody up. False when he is no figure of ours. */
bool UPalmGaze::Meet(USkinnedMeshComponent& Part)
{
    ACharacter* const Who = UPalmSkin::Whose(&Part);
    const APalmVehicle* const Car = Cast<APalmVehicle>(Part.GetOwner());
    USkinnedMeshComponent* const Leader = !Who ? nullptr : Car ? &Part : Who->GetMesh();
    const USkeletalMesh* const Mesh = Cast<USkeletalMesh>(Part.GetSkinnedAsset());
    if (!Leader || !Mesh || !Leader->GetSkinnedAsset()) return false;
    static const FName Head(TEXT("head"));
    const int32 Mine = Mesh->GetRefSkeleton().FindBoneIndex(Head), Moves = Leader->GetBoneIndex(Head);
    if (Moves == INDEX_NONE || !Mesh->GetRefBasesInvMatrix().IsValidIndex(Mine)) return false;
    FEyes Each;
    Each.Who = Who;
    Each.Part = &Part;
    Each.Leader = Leader;
    Each.Car = Car;
    Each.Figure = Mesh;
    Each.Rest = FMatrix(Mesh->GetRefBasesInvMatrix()[Mine]);
    Each.Head = Moves;
    const FVector4 At = UPalmSkin::EyeOf(Mesh->GetName().Contains(TEXT("Female_")));
    Each.Middle = FVector(0., At.Y, At.Z);
    Each.Has = UPalmSkin::Near(&Part, true);
    Each.bWoman = Mesh->GetName().Contains(TEXT("Female_"));
    if (Cast<AGulfCharacter>(Who)) Each.Puff = Puff;
    const double Now = GetWorld()->GetTimeSeconds();
    Each.NextBlink = Now + FMath::FRandRange(.3f, 3.f);
    Each.NextCar = Now + FMath::FRandRange(0.f, 1.f);
    Each.NextFolk = Now + FMath::FRandRange(.5f, 3.f);
    if (Car)
    {
        static const FName Neck[3] = {TEXT("neck_01"), TEXT("neck_02"), TEXT("head")};
        for (int32 I = 0; I < 3; ++I) Each.Neck[I] = Part.GetBoneIndex(Neck[I]);
        if (Seat == &Part) { for (int32 I = 0; I < 3; ++I) Each.Home[I] = SeatHome[I]; Each.bHome = true; }
        Each.CarYaw = float(Car->GetActorRotation().Yaw);
        Each.NextMirror = Now + FMath::FRandRange(1.5f, 4.f);
        UE_LOG(LogTemp, Display, TEXT("PALM_GAZE at the wheel of %s, neck=%d,%d,%d has=%d"), *Car->GetBodyKey(), Each.Neck[0], Each.Neck[1], Each.Neck[2], Each.Has);
    }
    else if (const UPalmMotionAnimInstance* const Its = PalmGazeBody(*Who)) { Each.Told = Its->HeadYaw; Each.ToldPitch = Its->HeadPitch; Each.HeadYaw = Its->GazeYaw; Each.HeadPitch = Its->GazePitch; }
    Near.Add(Each);
    ++Met;
    return true;
}

void UPalmGaze::Leave(FEyes& Each)
{
    Each.bLeaves = true;
    if (USkinnedMeshComponent* const Part = Each.Part.Get())
    {
        UPalmSkin::Near(Part, false);
        if (Each.Has)
        {
            Part->SetCustomPrimitiveDataVector4(UPalmSkin::Lids, FVector4(0., 0., 0., 0.));
            Part->SetCustomPrimitiveDataVector4(UPalmSkin::Lids + 4, FVector4(0., 0., 0., 0.));
            Part->SetCustomPrimitiveDataVector4(UPalmSkin::Lids + 8, FVector4(0., 0., 0., 0.));
        }
    }
    Each.Has = 0;
}

/** Who is near the lens now. */
void UPalmGaze::Choose(const FVector& Eye, const FRotator& Way, float Fov, double Now, bool bCut)
{
    struct FBid { USkinnedMeshComponent* Part; float Far; bool bHas; };
    TArray<FBid, TInlineAllocator<16>> Bids;
    TArray<USkinnedMeshComponent*> All;
    UPalmSkin::Everybody(GetWorld(), All);
    const float Half = FMath::DegreesToRadians(FMath::Clamp(Fov, 4.f, 130.f)) * .5f, Zoom = FMath::Tan(Half) / .839f, Edge = FMath::Cos(FMath::Min(Half * 1.15f + .12f, 1.5f));
    const FVector Ahead = Way.Vector();
    for (USkinnedMeshComponent* const Part : All)
    {
        const AActor* const Who = Part->GetOwner();
        if (!Who || Who->IsHidden() || !Part->IsVisible() || Part->bHiddenInGame) continue;
        const FVector To = Part->Bounds.Origin + FVector(0., 0., Part->Bounds.BoxExtent.Z * .75) - Eye;
        const float Far = float(To.Size()), Away = float(FVector::DotProduct(Who->GetActorForwardVector(), To)) > Far * .35f ? 1.45f : 1.f, Like = Far * Zoom * Away;       // who shows his back can wait
        FEyes* const Mine = Near.FindByPredicate([Part](const FEyes& Each) { return Each.Part == Part && !Each.bLeaves; });
        if (Like > (Mine ? PalmGazeOut : PalmGazeIn)) continue;
        // From a car that is on its way nobody gets a near face: it makes his picture anew on the graphics card, and once more a second later. The player at his own wheel goes with the lens, or comes towards it in a film.
        if (!Mine && !Cast<APalmVehicle>(Who) && FVector::DistSquared(Who->GetVelocity(), LensBy) > FMath::Square(PalmGazeRaces)) continue;
        const bool bSeen = Far < 120.f || FVector::DotProduct(To, Ahead) > Far * Edge;
        if (Mine) { if (bSeen) Mine->Unseen = 0.; else if (Mine->Unseen == 0.) Mine->Unseen = Now; }
        if (!bSeen && (!Mine || bCut || Now > Mine->Unseen + 1.5)) continue;
        Bids.Add({Part, Like - (Mine ? 90.f : 0.f) + (bSeen ? 0.f : 600.f), Mine != nullptr});
    }
    Bids.Sort([](const FBid& A, const FBid& B) { return A.Far < B.Far; });
    const int32 Most = FMath::Min(FMath::Clamp(CVarPalmGazeMost.GetValueOnGameThread(), 0, 12), PalmCity::Now(this).Late > .2f ? 2 : 12);        // the frames are late: two are enough
    if (Bids.Num() > Most) Bids.SetNum(Most);
    for (FEyes& Each : Near) if (!Each.bLeaves && !Bids.ContainsByPredicate([&Each](const FBid& Bid) { return Each.Part == Bid.Part; })) Leave(Each);
    // New paints make the figure's picture anew on the graphics card, so there is one a time. After a cut nobody saw him before, and all come at once.
    for (const FBid& Bid : Bids)
    {
        if (Bid.bHas) continue;
        Near.RemoveAllSwap([&Bid](const FEyes& Each) { return Each.Part == Bid.Part; });       // he was just leaving
        if (Meet(*Bid.Part) && !bCut) break;
    }
}

/** What he looks at next. */
void UPalmGaze::Think(FEyes& Each, const FVector& Face, float Heading, double Now)
{
    ACharacter* const Who = Each.Who.Get();
    const EAt Was = Each.At;
    const auto Take = [&Each, Now, this, Was](EAt At, const AActor* Target, const FVector& There, float Seconds)
    {
        Each.At = At;
        Each.Target = Target;
        Each.There = There;
        Each.Until = Now + Seconds;
        Each.Since = Now;
        Each.Jump = 0.f;
        Each.FromYaw = Each.Yaw;
        Each.FromPitch = Each.Pitch;
        if (Was != At) ++Looks[int32(At)];
    };
    const APalmVehicle* const Mine = Each.Car.Get();
    const float Goes = Mine ? 0.f : float(Who->GetVelocity().Size2D());
    const bool bDrives = Mine && Mine->GetSpeedKmh() > 9.f;         // then the road comes before whoever speaks
    const auto AsideOf = [&Face, Heading](const FVector& P) { return FMath::Abs(FMath::FindDeltaAngleDegrees(Heading, float((P - Face).Rotation().Yaw))); };

    for (const FPair& Pair : Talks)
    {
        const ACharacter* const Other = Pair.One == Who ? Pair.Other.Get() : Pair.Other == Who ? Pair.One.Get() : nullptr;
        if (!Other || bDrives || Now > Pair.Until || AsideOf(Other->GetActorLocation()) > 115.f) continue;
        // One looks at the other for some seconds, past him for one, and back.
        if (Was == EAt::Talk && FMath::FRand() < .55f) { Take(EAt::Nothing, nullptr, FVector::ZeroVector, FMath::FRandRange(.5f, 1.1f)); Each.Aside = FMath::FRandRange(-16.f, 16.f); Each.Up = FMath::FRandRange(-12.f, 7.f); return; }
        Take(EAt::Talk, Other, FVector::ZeroVector, FMath::Min(float(Pair.Until - Now), FMath::FRandRange(1.6f, 3.4f)));
        return;
    }
    // Somebody speaks beside him: he looks at him, not all the time. Who speaks himself looks at the nearest one before him.
    const ACharacter* Speaks = nullptr;
    bool bHe = false;
    for (const FSays& Line : Says)
    {
        const ACharacter* const Other = Now < Line.Until ? Line.Who.Get() : nullptr;
        if (Other == Who) bHe = true;
        else if (Other && FVector::DistSquared(Other->GetActorLocation(), Who->GetActorLocation()) < FMath::Square(PalmGazeHears) && AsideOf(Other->GetActorLocation()) < 88.f) Speaks = Other;
    }
    if (Speaks && !bHe && !bDrives && (Was != EAt::Talk || FMath::FRand() < .4f)) { Take(EAt::Talk, Speaks, FVector::ZeroVector, FMath::FRandRange(1.1f, 2.6f)); return; }
    if (bHe && Was != EAt::Somebody) Each.NextFolk = FMath::Min(Each.NextFolk, Now);
    if (Now - BangAt < 1.6 && Each.Heard != BangAt && Now > BangAt + .16 && AsideOf(Bang) < 125.f)
    {
        Each.Heard = BangAt;
        Take(EAt::Bang, nullptr, Bang, FMath::FRandRange(1.f, 2.2f));
        Each.Blink = Each.Blink < 0.f ? 0.f : Each.Blink;       // and winces
        return;
    }
    if (Now >= Each.NextCar)
    {
        Each.NextCar = Now + .3;
        const AActor* Best = nullptr;
        float Nearest = 1900.f;
        for (const TWeakObjectPtr<APalmVehicle>& Ride : UPalmRoster::Cars(GetWorld()))
        {
            const APalmVehicle* const Car = Ride.Get();
            if (!Car || Car == Mine || Car->GetSpeedKmh() < 16.f) continue;
            const float Far = float(FVector::Dist2D(Car->GetActorLocation(), Face)) * (30.f / FMath::Clamp(Car->GetSpeedKmh(), 16.f, 90.f));       // a fast one counts from further away
            if (Far < Nearest && AsideOf(Car->GetActorLocation()) < (bDrives ? 55.f : 95.f)) { Nearest = Far; Best = Car; }
        }
        if (Best)
        {
            Each.NextCar = Now + FMath::FRandRange(3.5f, 8.f);
            Take(EAt::Car, Best, FVector::ZeroVector, bDrives ? FMath::FRandRange(.4f, .9f) : FMath::FRandRange(.8f, 1.9f));
            return;
        }
    }
    if (Now >= Each.NextFolk)
    {
        Each.NextFolk = Now + .5;
        const ACharacter* Best = nullptr;
        float Nearest = 560.f;
        for (const TWeakObjectPtr<ACharacter>& One : UPalmRoster::People(GetWorld()))
        {
            const ACharacter* const Other = One.Get();
            if (!Other || Other == Who || Other->IsHidden()) continue;
            const float Far = float(FVector::Dist(Other->GetActorLocation(), Mine ? Face : Who->GetActorLocation()));
            if (Far < Nearest && AsideOf(Other->GetActorLocation()) < 72.f) { Nearest = Far; Best = Other; }
        }
        if (Best)
        {
            Each.NextFolk = Now + FMath::FRandRange(3.f, 7.f);
            Take(EAt::Somebody, Best, FVector::ZeroVector, FMath::FRandRange(.9f, 2.3f));
            return;
        }
    }
    if (bDrives)
    {
        // The road, and every few seconds a mirror: the one outside his window, or the one above him, which is to his right.
        if (Now >= Each.NextMirror)
        {
            const bool bOutside = FMath::FRand() < .45f;
            Each.NextMirror = Now + FMath::FRandRange(3.2f, 7.5f);
            Take(EAt::Nothing, nullptr, FVector::ZeroVector, FMath::FRandRange(.5f, .85f));
            Each.Aside = bOutside ? -47.f : 40.f;
            Each.Up = bOutside ? -9.f : 9.f;
            ++Mirrors;
            return;
        }
        Take(EAt::Nothing, nullptr, FVector::ZeroVector, FMath::FRandRange(.7f, 2.4f));
        Each.Aside = FMath::FRandRange(-5.f, 5.f);
        Each.Up = FMath::FRandRange(-4.f, 1.f);
        return;
    }
    // Nothing much: somewhere before him, further aside the longer he stands. Who walks looks where he goes, and now and then at his feet.
    Take(EAt::Nothing, nullptr, FVector::ZeroVector, Goes > 60.f ? FMath::FRandRange(.7f, 2.2f) : FMath::FRandRange(.8f, 3.2f));
    const float Wide = Goes > 60.f ? 9.f : FMath::FRand() < .3f ? 27.f : 13.f;
    Each.Aside = FMath::FRandRange(-Wide, Wide);
    Each.Up = Goes > 60.f && FMath::FRand() < .25f ? FMath::FRandRange(-17.f, -9.f) : FMath::FRandRange(-6.f, 3.f);
}

/** His eyes, lids and head in this frame. False: he can be forgotten. */
bool UPalmGaze::Live(FEyes& Each, double Now, float Dt)
{
    ACharacter* const Who = Each.Who.Get();
    USkinnedMeshComponent* const Part = Each.Part.Get();
    USkinnedMeshComponent* const Leader = Each.Leader.Get();
    const APalmVehicle* const Car = Each.Car.Get();
    UPalmMotionAnimInstance* const Its = Who && !Car ? PalmGazeBody(*Who) : nullptr;        // while he drives, his own is hidden and sleeps
    if (!Part || !Leader || !Who || (!Its && !Car) || Part->GetSkinnedAsset() != Each.Figure.Get())
    {
        if (Its) Its->GazeYaw = Its->GazePitch = 0.f;
        if (Part && !Each.bLeaves) Leave(Each);
        return false;
    }
    if (Each.bLeaves)       // the head goes back to where the others want it, and then we let go of him
    {
        Each.HeadYaw = FMath::FInterpTo(Each.HeadYaw, 0.f, Dt, 5.f);
        Each.HeadPitch = FMath::FInterpTo(Each.HeadPitch, 0.f, Dt, 5.f);
        const bool bStill = FMath::Abs(Each.HeadYaw) + FMath::Abs(Each.HeadPitch) > .6f;
        if (!bStill) Each.HeadYaw = Each.HeadPitch = 0.f;
        if (Car) Nod(Each, Now, Dt);
        else { Its->GazeYaw = Each.HeadYaw; Its->GazePitch = Each.HeadPitch; }
        return bStill;
    }
    const TArray<FTransform>& Bones = Leader->GetComponentSpaceTransforms();
    if (!Bones.IsValidIndex(Each.Head)) return true;
    const FMatrix Turned = Each.Rest * Bones[Each.Head].ToMatrixWithScale() * Part->GetComponentTransform().ToMatrixWithScale();
    const float Big = float(Turned.GetScaleVector().X);
    if (Big < .01f) return true;
    const FQuat Turn = FQuat(Turned.RemoveTranslation().GetMatrixWithoutScale()).GetNormalized();
    const FVector Middle = Turned.TransformPosition(Each.Middle);

    const bool bAlive = PalmGazeAlive(*Who), bBusy = Its && PalmGazeBusy(*Who, *Its);
    Each.Gone = FMath::Clamp(Each.Gone + (bAlive ? -Dt * 3.f : Dt * 1.4f), 0.f, 1.f);

    // Somebody else may be turning his head already (UPalmReact, UPalmFear, the police). It goes a part of the way in each frame, so how fast it goes tells how far it still has to: the eyes are there first.
    if (Its && Dt > .001f)
    {
        const float Keep = FMath::Exp(-Dt / .05f);
        Each.Lead = FMath::Lerp(FMath::Clamp((Its->HeadYaw - Each.Told) / Dt / 5.5f, -30.f, 30.f), Each.Lead, Keep);
        Each.LeadPitch = FMath::Lerp(FMath::Clamp((Its->HeadPitch - Each.ToldPitch) / Dt / 5.5f, -18.f, 18.f), Each.LeadPitch, Keep);
        Each.Told = Its->HeadYaw;
        Each.ToldPitch = Its->HeadPitch;
    }
    const bool bTold = Its && (FMath::Abs(Its->HeadYaw) + FMath::Abs(Its->HeadPitch) > 7.f || FMath::Abs(Each.Lead) > 5.f);

    const FRotator Body = Car ? Car->GetActorRotation() : Who->GetActorRotation();
    if (Car && Dt > .001f)
    {
        const float Turns = FMath::Clamp(FMath::FindDeltaAngleDegrees(Each.CarYaw, float(Body.Yaw)) / Dt, -70.f, 70.f);
        Each.Bend = FMath::Lerp(Turns, Each.Bend, FMath::Exp(-Dt / .16f));
        Each.CarYaw = float(Body.Yaw);
    }
    if (bAlive && Now >= Each.Until) Think(Each, Car ? Middle : PalmGazeFace(*Who), float(Body.Yaw), Now);
    const AActor* const Target = Each.Target.Get();
    if (!Target && (Each.At == EAt::Talk || Each.At == EAt::Car || Each.At == EAt::Somebody)) Each.At = EAt::Nothing;

    // Where that is, seen from his body and then from his head as it is held now: whatever the clip does with the head, the eyes stay on it.
    FVector Way;
    float Wants = 0.f, WantsUp = 0.f;       // degrees from where the body faces, to the right and up
    if (Each.At == EAt::Nothing && Car)
    {
        // Where the car will be in a second: a driver looks there and not over the bonnet.
        const float Aside = FMath::Clamp(Each.Aside + (FMath::Abs(Each.Aside) < 20.f ? Each.Bend * .95f : 0.f), -58.f, 58.f);
        Way = Car->GetActorQuat().RotateVector(FRotator(Each.Up, Aside, 0.f).Vector());
        Wants = Aside * .52f;
        WantsUp = Each.Up * .4f;
    }
    else if (Each.At == EAt::Nothing)
    {
        Way = FRotator(Each.Up + (bTold ? Its->HeadPitch + Each.LeadPitch : 0.f), Body.Yaw + Each.Aside + (bTold ? Its->HeadYaw + Each.Lead : 0.f), 0.f).Vector();
        Wants = FMath::Abs(Each.Aside) > 6.f ? Each.Aside * .5f : 0.f;
        WantsUp = Each.Up * .3f;
    }
    else
    {
        Way = ((Target ? PalmGazeFace(*Target) : Each.There) - Middle).GetSafeNormal(1.e-4, Body.Vector());
        const FRotator To = Way.Rotation();
        Wants = FMath::Clamp(float(FMath::FindDeltaAngleDegrees(Body.Yaw, To.Yaw)) * (Each.At == EAt::Somebody ? .55f : .78f), -62.f, 62.f);
        WantsUp = float(FMath::Clamp(To.Pitch, -24., 20.)) * .6f;
    }
    if (!bAlive) { Way = Turn.RotateVector(FVector::YAxisVector); Wants = WantsUp = 0.f; }

    // The head is late, and slower.
    const float Share = !CVarPalmGazeHead.GetValueOnGameThread() || bBusy || bTold ? 0.f : !Car && float(Who->GetVelocity().Size2D()) > 420.f ? .35f : 1.f;
    const bool bWaits = Now < Each.Since + (Each.At == EAt::Bang ? .06 : .17) && !(Car && Each.At == EAt::Nothing && FMath::Abs(Each.Aside) < 20.f);       // round a bend it goes along without a stop
    if (!bWaits || Share == 0.f)
    {
        FMath::CriticallyDampedSmoothing(Each.HeadYaw, Each.HeadYawBy, Wants * Share, 0.f, Dt, Each.At == EAt::Bang ? .20f : Car ? .24f : .34f);
        FMath::CriticallyDampedSmoothing(Each.HeadPitch, Each.HeadPitchBy, WantsUp * Share, 0.f, Dt, Car ? .24f : .34f);
    }
    if (Car) Nod(Each, Now, Dt);
    else { Its->GazeYaw = Each.HeadYaw; Its->GazePitch = Each.HeadPitch; }
    if (!Each.Has) return true;

    // An eye is never still: every half second it moves a little, and from one eye of who speaks to him to the other.
    if (Now >= Each.NextDart)
    {
        const float Much = Each.At == EAt::Talk ? .040f : .016f;
        Each.NextDart = Now + FMath::FRandRange(.25f, Each.At == EAt::Talk ? .8f : 1.1f);
        Each.DartYaw = FMath::FRandRange(-Much, Much);
        Each.DartPitch = FMath::FRandRange(-Much, Much) * .6f;
    }
    const FVector Local = Turn.UnrotateVector(Way);
    const float GoalYaw = FMath::Clamp(float(FMath::Atan2(Local.X, FMath::Max(Local.Y, .05))) + Each.DartYaw, -PalmGazeAside, PalmGazeAside);
    const float GoalPitch = FMath::Clamp(float(FMath::Atan2(Local.Z, FMath::Max(FVector2D(Local.X, Local.Y).Size(), .05))) + Each.DartPitch, -PalmGazeDown, PalmGazeUp);
    const float Off = FMath::Max(FMath::Abs(GoalYaw - Each.Yaw), FMath::Abs(GoalPitch - Each.Pitch));
    if (Each.Jump >= 1.f && Off > .055f) { Each.Jump = 0.f; Each.FromYaw = Each.Yaw; Each.FromPitch = Each.Pitch; }
    if (Each.Jump <= 0.f)
    {
        Each.JumpFor = .028f + .075f * FMath::Min(Off, 1.f);
        if (Off > .24f && Each.Blink < 0.f && FMath::FRand() < .6f) Each.Blink = 0.f;       // far aside the lids fall on the way
    }
    if (Each.Jump < 1.f)
    {
        Each.Jump = FMath::Min(1.f, FMath::Max(Each.Jump, 0.f) + Dt / Each.JumpFor);
        const float S = Each.Jump * Each.Jump * (3.f - 2.f * Each.Jump);
        Each.Yaw = FMath::Lerp(Each.FromYaw, GoalYaw, S);
        Each.Pitch = FMath::Lerp(Each.FromPitch, GoalPitch, S);
    }
    else { Each.Yaw = GoalYaw; Each.Pitch = GoalPitch; }

    const FSays* const Line = Says.FindByPredicate([Who, Now](const FSays& Said) { return Said.Who == Who && Now < Said.Until; });
    const bool bSays = Line && bAlive && (Each.Has & 16) && CVarPalmGazeMouth.GetValueOnGameThread() != 0;
    Show(Each, bAlive, bSays, Each.At == EAt::Nothing ? (Car ? 3000.f : 700.f) : float(FVector::Dist(Target ? PalmGazeFace(*Target) : Each.There, Middle)), Now, Dt);
    const FPalmExpression& Face = Each.Face;

    // The lids: down in seven hundredths of a second, up in thirteen.
    float Shut = 0.f;
    if (bAlive && Each.Blink < 0.f && Now >= Each.NextBlink) Each.Blink = 0.f;
    if (Each.Blink >= 0.f)
    {
        if (Each.Blink == 0.f) { ++Blinks; Each.NextBlink = Now + (FMath::FRand() < .14f ? FMath::FRandRange(.25f, .5f) : FMath::FRandRange(1.8f, 5.8f)); }
        Each.Blink += Dt;
        const float T = Each.Blink;
        Shut = T < .07f ? FMath::SmoothStep(0.f, .07f, T) : T < .10f ? 1.f : 1.f - FMath::SmoothStep(.10f, .23f, T);
        if (T >= .23f) Each.Blink = -1.f;
    }
    const float With = Each.Pitch < 0.f ? -Each.Pitch * .55f : -Each.Pitch * .30f;          // the upper lid lies on the ball and goes with it
    const float Bright = 1.f - PalmCity::Dark(this);
    const float Glare = Bright * (Each.bFace ? .35f : 1.f);         // with all of it, day after day in the sun, the whole town looked sleepy
    const float Own = Each.bWoman ? -.09f : -.25f;                  // and the lids of the men were made half shut: one saw neither white nor light in their eyes
    const float Rest = Each.bFace ? FMath::Clamp(With + Own + .05f * Glare + FMath::Min(Face.Lid, 0.f), -.42f, .5f) : FMath::Clamp(With + .05f * Bright - (Each.At == EAt::Bang ? .12f : 0.f), -.11f, .5f);
    Shut = FMath::Max(FMath::Lerp(FMath::Lerp(Rest, 1.f, FMath::Max(Face.Lid, 0.f)), 1.f, FMath::Clamp(Shut, 0.f, 1.f)), Each.Gone * .93f);
    const float Low = FMath::Clamp(.16f * Glare + (Each.At == EAt::Talk ? .14f : 0.f) + FMath::Max(0.f, -Each.Pitch) * .1f + Face.Low, 0.f, 1.f);

    // The jaw: down and up again with every syllable, never twice as far, and now and then the lips meet.
    if (bSays && Now >= Each.NextSound)
    {
        Each.NextSound = Now + FMath::FRandRange(.075f, .17f);
        Each.OpenTo = Each.OpenTo > .03f && FMath::FRand() < .55f ? FMath::FRandRange(0.f, .012f) : FMath::FRandRange(.026f, .076f);
    }
    if (bSays || Each.Open > 0.f)
    {
        FMath::CriticallyDampedSmoothing(Each.Open, Each.OpenBy, bSays ? Each.OpenTo : 0.f, 0.f, Dt, .038f);
        if (!bSays && Each.Open < .0008f) Each.Open = Each.OpenBy = Each.OpenTo = 0.f;
        Each.Open = FMath::Clamp(Each.Open, 0.f, .09f);
    }

    // The hair is a weight on a short string. In the space of the point it hangs on, every change of that point's speed is a push the other way.
    // And it hangs in the wind from the sea, which never quite rests. The gusts keep time with those that take the paper along the street (UPalmStreetAir::Drift). Wet hair is heavy, and behind a windscreen or under a roof there is hardly any wind.
    const FPalmCityState& City = PalmCity::Now(this);
    const double Gust = FMath::Clamp((FMath::Sin(Now * .41) + .6 * FMath::Sin(Now * .93 + 1.) + .5 * FMath::Sin(Now * 1.7) - .3) / 1.25, 0., 1.);
    const double Airy = (Car ? .12 : City.bRoof ? .35 : 1.) * (1. - .6 * FMath::Clamp(double(City.Wet), 0., 1.));
    const FVector Blown = FVector(-.87, .49, 0.) * (Airy * (.3 + 2.2 * Gust));
    const FVector Root = Turned.TransformPosition(Each.Middle + FVector(0., -9., -17.));
    const float Swings = FMath::Clamp(CVarPalmGazeHair.GetValueOnGameThread(), 0.f, 3.f);
    if (!Each.bRoot || Dt > .15f || Swings == 0.f || FVector::DistSquared(Root, Each.Root) > FMath::Square(Car ? 700. : 70.))        // he was put somewhere else
    {
        Each.bRoot = true;
        Each.Toss = Each.TossBy = Each.RootBy = FVector::ZeroVector;
    }
    else if (Dt > .001f)
    {
        const FVector By = (Root - Each.Root) / Dt;
        Each.TossBy -= By - Each.RootBy;
        Each.RootBy = By;
        const int32 Steps = FMath::CeilToInt32(Dt / .012f);
        for (int32 I = 0; I < Steps; ++I)
        {
            Each.TossBy += ((Blown - Each.Toss) * 121. - Each.TossBy * 9.) * (Dt / Steps);
            Each.Toss += Each.TossBy * (Dt / Steps);
        }
        Each.Toss = Each.Toss.GetClampedToMaxSize(5.);
    }
    Each.Root = Root;
    const float Blows = float(Now) + float(Who->GetUniqueID() % 97);
    const FVector Flutters(FMath::PerlinNoise1D(Blows * 1.1f), FMath::PerlinNoise1D(Blows * .9f + 31.f), 0.);
    const FVector Hair = (Each.Toss * FVector(1., 1., .35) + Flutters * (Airy * (.8 + 1.1 * Gust))) * Swings;        // up and down it has little to give
    Part->SetCustomPrimitiveDataVector4(UPalmSkin::Lids + 8, PalmGazeFold(FVector4((Each.Has & 16) ? FMath::Min(Each.Open + Face.Jaw, .19f) : Each.Open, Hair.X, Hair.Y, Hair.Z), Face.Mien, FVector4(1.25, 1.25, 1.25, 1.25)));

    const double Long = FMath::Sqrt(Big);
    Part->SetCustomPrimitiveDataVector4(UPalmSkin::Lids, PalmGazeFold(FVector4(Turn.X * Long, Turn.Y * Long, Turn.Z * Long, Turn.W * Long), Face.Flesh, FVector4(.12, 1.5, 1., .5)));
    Part->SetCustomPrimitiveDataVector4(UPalmSkin::Lids + 4, PalmGazeFold(FVector4(Each.Yaw, Each.Pitch, Shut, Low), Face.Brow, FVector4(1.5, 1.5, 1.25, 1.25)));
    return true;
}

/** What his face shows now, and the numbers for it. */
void UPalmGaze::Show(FEyes& Each, bool bAlive, bool bSays, float Far, double Now, float Dt)
{
    USkinnedMeshComponent* const Part = Each.Part.Get();
    const ACharacter* const Who = Each.Who.Get();
    if (!FPalmExpression::IsOn())
    {
        if (!Each.bFace) return;
        Each.Face = FPalmExpression();
        Each.bFace = false;
        return;
    }
    const uint64 From = FPlatformTime::Cycles64();
    const bool bHis = Who->IsPlayerControlled() || Each.Car.IsValid();
    Each.Puff = bHis ? Puff : FPalmExpression::Panting(Each.Puff, float(Who->GetVelocity().Size2D()), Dt);
    FPalmExpression::FCase Case;
    Case.Who = Who;
    Case.Car = Each.Car.Get();
    Case.bAlive = bAlive;
    Case.bSays = bSays;
    Case.bTalks = bSays || Each.At == EAt::Talk || Talks.ContainsByPredicate([Who, Now](const FPair& Pair) { return Now < Pair.Until && (Pair.One == Who || Pair.Other == Who); });
    Case.bBang = Each.At == EAt::Bang && Now < Each.Since + .4;
    Case.Far = Far;
    Case.Puff = Each.Puff;
    Case.Sound = Each.OpenTo;
    if (bHis) { Case.Jolt = Jolt.Much; Case.Since = float(FMath::Min(Now - Jolt.At, 1.e3)); }
    const EPalmMien Was = Each.Face.Is;
    Each.Face.Step(Case, Now, Dt);
    Each.bFace = true;
    FaceCycles += FPlatformTime::Cycles64() - From;
    ++FaceSteps;
    if (Each.Face.Is == Was) return;
    ++Miens[int32(Each.Face.Is)];
    if (Now < Each.Wrote + .4 && Case.Since > .5f) return;
    Each.Wrote = Now;
    UE_LOG(LogTemp, Display, TEXT("PALM_FACE who=%s mien=%s was=%s near=%d puff=%.2f far=%.0f says=%d us=%.1f jolt=%.2f since=%.2f"), *Who->GetName(), FPalmExpression::Name(Each.Face.Is), FPalmExpression::Name(Was), Near.Num(), Each.Puff, Far, bSays ? 1 : 0,
        FPlatformTime::ToMilliseconds64(FaceCycles) * 1000. / FaceSteps, Case.Jolt, Case.Since);
}

/** Turns the neck and the head of him who sits in a car. Others move him there as well, as he gets in or throws something: while they do it is theirs, and what they leave behind goes back to how he sat. */
void UPalmGaze::Nod(FEyes& Each, double Now, float Dt)
{
    UPoseableMeshComponent* const Body = Cast<UPoseableMeshComponent>(Each.Part.Get());
    const APalmVehicle* const Car = Each.Car.Get();
    const USkinnedAsset* const Figure = Body ? Body->GetSkinnedAsset() : nullptr;
    if (!Car || !Figure) return;
    static const float Shares[3] = {.22f, .26f, .52f};
    TArray<FTransform>& Local = Body->BoneSpaceTransforms;
    for (const int32 Bone : Each.Neck) if (!Local.IsValidIndex(Bone)) return;
    if (Local[Each.Neck[2]].GetScale3D().X < .01) return;       // one looks out of his eyes, and the head is put away
    bool bOthers = false;
    for (int32 I = 0; I < 3; ++I)
        if (const FQuat Is = Local[Each.Neck[I]].GetRotation(); !Is.Equals(Each.Put[I], 1.e-4)) { Each.Held[I] = Is; bOthers = true; }
    if (bOthers) Each.Shared = Now;
    const bool bOurs = CVarPalmGazeWheel.GetValueOnGameThread() != 0 && !Car->IsBoarding() && Now > Each.Shared + .25;
    if (Car->IsBoarding()) { Each.bHome = false; Seat.Reset(); }
    else if (bOurs && !Each.bHome) { for (int32 I = 0; I < 3; ++I) Each.Home[I] = SeatHome[I] = Each.Held[I]; Each.bHome = true; Seat = Body; }
    else if (bOurs) for (int32 I = 0; I < 3; ++I) Each.Held[I] = FQuat::Slerp(Each.Held[I], Each.Home[I], 1.f - FMath::Exp(-Dt / .2f));
    const float Had = Each.Own;
    Each.Own = FMath::FInterpConstantTo(Each.Own, bOurs ? 1.f : 0.f, Dt, 3.5f);
    if (Each.Own <= 0.f && Had <= 0.f) { for (int32 I = 0; I < 3; ++I) Each.Put[I] = Each.Held[I]; return; }

    const FReferenceSkeleton& Ref = Figure->GetRefSkeleton();
    for (int32 I = 0; I < 3; ++I)
    {
        const int32 Bone = Each.Neck[I];
        FQuat Base = FQuat::Identity;
        for (int32 Up = Ref.GetParentIndex(Bone); Up != INDEX_NONE; Up = Ref.GetParentIndex(Up)) Base = Local[Up].GetRotation() * Base;
        const double Much = Shares[I] * Each.Own;
        const FQuat By = FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Each.HeadYaw * Much)) * FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Each.HeadPitch * Much));
        Each.Put[I] = (Base.Inverse() * By * Base * Each.Held[I]).GetNormalized();
        Local[Bone].SetRotation(Each.Put[I]);
    }
    Body->MarkRefreshTransformDirty();      // it is worked out anew with his next tick
}

void UPalmGaze::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!World) return;
    if (!CVarPalmGaze.GetValueOnGameThread())
    {
        for (FEyes& Each : Near)
        {
            if (!Each.bLeaves) Leave(Each);
            if (Each.Car.IsValid()) { Each.HeadYaw = Each.HeadPitch = 0.f; Nod(Each, World->GetTimeSeconds(), DeltaSeconds); }
            const ACharacter* const Who = Each.Who.Get();
            if (UPalmMotionAnimInstance* const Its = Who ? PalmGazeBody(*Who) : nullptr) Its->GazeYaw = Its->GazePitch = 0.f;
        }
        Near.Reset();
        return;
    }
    const double From = FPlatformTime::Seconds(), Now = World->GetTimeSeconds();
    const APlayerController* const PC = World->GetFirstPlayerController();
    FVector Eye;
    FRotator Way;
    float Fov = 80.f;
    if (!PC || !PalmBeachWalk::View(*PC, Eye, Way, Fov)) return;
    const APalmVehicle* const Rides = Cast<APalmVehicle>(PC->GetPawn());
    bool bHeard = false;
    PalmCity::Since(this, Seen, [this, Rides, &bHeard](const FPalmEvent& Event)
    {
        if (Event.Kind == EPalmEvent::Crash && Rides && FVector::DistSquared(Event.Where, Rides->GetActorLocation()) < FMath::Square(420.)) bHeard = true;
        if (Event.Kind != EPalmEvent::Down && Event.Kind != EPalmEvent::Thrown && Event.At > BangAt + .8) { Bang = Event.Where; BangAt = Event.At; }
    });
    const bool bCut = FVector::DistSquared(Eye, LastEye) > FMath::Square(250.);
    LensBy = bCut || DeltaSeconds < .001f ? FVector::ZeroVector : FMath::Lerp((Eye - LastEye) / DeltaSeconds, LensBy, FMath::Exp(-DeltaSeconds / .12f));
    LastEye = Eye;
    Jolt.Step(Rides, bHeard, Now, DeltaSeconds);
    if (const APawn* const His = PC->GetPawn()) Puff = FPalmExpression::Panting(Puff, Cast<ACharacter>(His) ? float(His->GetVelocity().Size2D()) : 0.f, DeltaSeconds);
    if (bCut || Now >= NextChoice)
    {
        NextChoice = Now + .2;
        Choose(Eye, Way, Fov, Now, bCut);
        for (FEyes& Each : Near) if (USkinnedMeshComponent* const Part = Each.bLeaves ? nullptr : Each.Part.Get()) Each.Has = UPalmSkin::Near(Part, true);     // he may have been dressed anew, or his paints are there only now
        if (!bSaid && Near.Num() && (Near[0].Has || ++Waits > 50))
        {
            bSaid = true;
            UE_LOG(LogTemp, Display, TEXT("PALM_GAZE start %s has=%d waited=%d (1 lids, 2 eyes, 4 lashes that move, 8 brows only, 16 a mouth)"), *GetNameSafe(Near[0].Figure.Get()), Near[0].Has, Waits);
        }
    }
    for (int32 I = Near.Num() - 1; I >= 0; --I) if (!Live(Near[I], Now, DeltaSeconds)) Near.RemoveAtSwap(I);

    const double Ms = (FPlatformTime::Seconds() - From) * 1000.;
    Spent += Ms;
    Worst = FMath::Max(Worst, Ms);
    ++Frames;
}

FString UPalmGaze::Status() const
{
    FString Who, Shown;
    for (int32 I = 0; I < int32(EPalmMien::Num); ++I) if (Miens[I]) Shown += FString::Printf(TEXT(" %s=%d"), FPalmExpression::Name(EPalmMien(I)), Miens[I]);
    for (const FEyes& Each : Near) if (const USkeletalMesh* const Mesh = Each.Figure.Get()) Who += FString::Printf(TEXT(" %s:%d%s"), *Mesh->GetName().Right(10), Each.Has, Each.bLeaves ? TEXT("(leaves)") : TEXT(""));
    return FString::Printf(TEXT("near=%d met=%d blinks=%d said=%d looks: talk=%d bang=%d car=%d somebody=%d mirror=%d ms=%.3f worst=%.2f face_us=%.1f faces:%s who:%s"), Near.Num(), Met, Blinks, Said,
        Looks[int32(EAt::Talk)], Looks[int32(EAt::Bang)], Looks[int32(EAt::Car)], Looks[int32(EAt::Somebody)], Mirrors, Frames ? Spent / Frames : 0., Worst, FaceSteps ? FPlatformTime::ToMilliseconds64(FaceCycles) * 1000. / FaceSteps : 0., *Shown, *Who);
}

namespace
{
FAutoConsoleCommandWithWorldAndArgs CmdPalmGazeStatus(TEXT("palm.Gaze.Status"), TEXT("palm.Gaze.Status: one line, whose eyes are alive now, how often they blinked and what they looked at, and what it cost."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (const UPalmGaze* const Us = World ? World->GetSubsystem<UPalmGaze>() : nullptr) UE_LOG(LogTemp, Display, TEXT("PALM_GAZE status %s"), *Us->Status());
    }));
}
