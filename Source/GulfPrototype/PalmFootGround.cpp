#include "PalmFootGround.h"
#include "Animation/AnimNodeBase.h"
#include "BoneContainer.h"
#include "BonePose.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "PalmCityState.h"
#include "PalmFootPlan.h"
#include "PalmGait.h"
#include "PalmRun2Game.h"
#include "TwoBoneIK.h"

namespace
{
TAutoConsoleVariable<int32> CVarPalmFootGround(TEXT("palm.FootGround"), 2,
    TEXT("Every shoe has the height and the tilt of the ground under it, and the hip goes down as far as the lower leg needs. 0: both shoes on the one plane under the capsule, two centimetres above the road, as before. ")
    TEXT("1: the player. 2 (default): and who walks or stands within twelve metres of the camera."));
TAutoConsoleVariable<int32> CVarPalmFootRests(TEXT("palm.FootGround.Rests"), 1,
    TEXT("1 = a shoe of the player that stands touches the ground with its heel, its ball or its tip, whichever is first, and a sole has the slope already when it comes down. 2: and those of the people near him. ")
    TEXT("0 = they go by the ground under the ball alone, as before."));
TAutoConsoleVariable<int32> CVarPalmFootGroundLog(TEXT("palm.FootGround.Log"), 1,
    TEXT("1: a line PALM_FEET for every four seconds the player is on his feet, with how far the shoes that stand were off the ground or in it and how fast they slid. 2: also with palm.FootGround 0, to compare."));

TAutoConsoleVariable<int32> CVarPalmStepView(TEXT("palm.StepView"), 1,
    TEXT("The camera takes a fifth of a second over a kerb, a stair or a crouch. 0: it jumps up and down with the capsule in one frame, as before."));

constexpr float FootUp = 40.f, FootDown = 58.f;        // the lines start and end so far above and under the capsule: a step it can climb (38) and a little more, and down a stair the second tread before it
constexpr float FootDrops = .5f;                        // seconds his capsule has to come down to where he was put
constexpr float FootEases = 96.f;                       // cm/s the picture comes down beside the car that put him there: what a kerb of 17 cm makes of it
constexpr float FootFresh = .55f, FootTold = .2f;       // seconds the pose he is handed over in may still be in what comes in here, and of those the last in which nothing is made of it any more
constexpr float FootSole = .4f;                        // the soles of the outfits reach that far under the plane of the clips
constexpr int32 FootCrowdLines = 8, FootCrowdLinesLate = 2, FootCrowdTurn = 3; // a frame for all the people together, and each of them has his turn every third one
constexpr float FootWallBase = 24.f;                   // while he pushes against a wall: so high its foot may be, and it is still no step
constexpr float LitterHigh = 16.f, LitterWide = 150.f, LitterSmall = 32.f;      // cm: a heap of leaves or a newspaper, and what is smaller than a shoe

/** Leaves, a newspaper, a can. They lie on the ground, and nobody walks up on them. */
bool FootLitter(const FHitResult& Hit)
{
    const UStaticMeshComponent* const Thing = Cast<UStaticMeshComponent>(Hit.GetComponent());
    const UStaticMesh* const Shape = Thing ? Thing->GetStaticMesh() : nullptr;
    if (!Shape) return false;
    FTransform At = Thing->GetComponentTransform();
    if (const UInstancedStaticMeshComponent* const Many = Cast<UInstancedStaticMeshComponent>(Thing); Many && !Many->GetInstanceTransform(Hit.Item, At, true)) return false;
    const FVector Size = Shape->GetBounds().TransformBy(At).BoxExtent * 2.;
    const double Wide = FMath::Max(Size.X, Size.Y);
    return Wide < LitterSmall || (Size.Z < LitterHigh && Wide < LitterWide);
}

constexpr double FootEdge = 2.5;                       // cm off the slope the ball stands on: more is an edge, less is paving
constexpr double FootStep = 5.;                        // cm: from here an edge is a step, and no sole leans over it
constexpr double FootLeans = .53;                      // a sole lies on nothing steeper: 28 degrees
constexpr double FootRolls = 3., FootGone = 6.;        // cm the heel is up in the clip: from here a shoe that stands over an edge goes over it, and then it carries nobody any more
constexpr double FootSure = 1.6, FootDoubt = 3.;         // cm from a line: that near it holds, and so much further off one that found higher ground still counts for more
constexpr double FootBarely = 2.5;                     // cm of a heel on a kerb that do not count: it stands before it
constexpr float FootRises = 520.f, FootFalls = 460.f;  // cm/s by which the ground may take a shoe up or let it down, besides what the clip does
constexpr float FootLifts = 200.f, FootSettles = 150.f; // the same for one that hardly moves: it does not hop up an edge or drop off it
constexpr double FootHeavy = 3200.;                    // cm/s2 by which the hip starts and stops on its way up or down, besides what the clip does
constexpr double FootSlack = .6;                       // cm a shoe that stands may be off the ground while the hip brakes
constexpr float FootLies = .3f;                         // seconds in which a sole goes flat once he stands, and is given back when he goes
constexpr float FootFreed = .35f;                       // seconds: a shoe that is let go is off the ground for as long, unless it comes down before
uint64 GFootFrame = 0;
int32 GFootLeft = 0;
// The player as something put him down, and where.
TWeakObjectPtr<const ACharacter> GFootPut;
FVector GFootPutAt = FVector::ZeroVector;

float FootEase(float Dt, float Seconds) { return 1.f - FMath::Exp(-Dt / Seconds); }

FVector FootFront(const FBoneContainer& Bones, FCompactPoseBoneIndex Thigh)
{
    FQuat Rotation = Bones.GetRefPoseTransform(Thigh).GetRotation();
    for (FCompactPoseBoneIndex Up = Bones.GetParentBoneIndex(Thigh); Up.IsValid(); Up = Bones.GetParentBoneIndex(Up)) Rotation = Bones.GetRefPoseTransform(Up).GetRotation() * Rotation;
    return Rotation.UnrotateVector(FVector::YAxisVector);
}
}

bool FPalmFootGround::FShoe::Knows(const FVector& At, double Within, float& OutZ) const
{
    double Best = Within * Within;
    bool bFound = false;
    for (int32 I = 0; I < FMath::Min(KnownNum, KnownMost); ++I)
        if (const double Far = FVector::DistSquared2D(Known[I], At); Far < Best && (KnownNum - 1 - I) % KnownMost < 8)
        {
            Best = Far;
            OutZ = float(Known[I].Z);
            bFound = true;
        }
    return bFound;
}

/** The ground under a place of the sole: what the nearest line found, or the slope the ball stands on. The lines went to where the shoe was expected, and one that comes down stops short of that: with an edge in between it is still on the higher side, until a line says otherwise. */
float FPalmFootGround::FShoe::GroundAt(const FVector& At, int32 Place) const
{
    const float Slope = Under + float(Climbs(At - Asked));
    const bool bOwn = Place != Tread && bFelt[Place];
    double Best = Place == Middle ? 5. : FMath::Min(FVector::Dist2D(Asked, At), 14.);
    float Z = Slope;
    const auto Take = [&](const FVector& Was)
    {
        const float On = float(Was.Z + Climbs(At - Was));
        const double Far = FVector::Dist2D(Was, At) + (On > Slope + FootEdge ? -FootDoubt : On < Slope - FootEdge ? FootDoubt : 0.);
        if (Far >= Best - .01) return;
        Best = Far;
        Z = On;
    };
    if (bOwn) Take(Felt[Place]);
    double Near = FVector::Dist2D(bOwn ? Felt[Place] : Asked, At);
    if (Place == Middle || Near < FootSure) return Z;
    const auto Old = [this](int32 I) { return (KnownNum - 1 - I) % KnownMost >= 8; };
    const int32 Num = FMath::Min(KnownNum, KnownMost);
    for (int32 I = 0; I < Num; ++I)
        if (!Old(I))
        {
            Take(Known[I]);
            Near = FMath::Min(Near, FVector::Dist2D(Known[I], At));
        }
    if (Near > FootDoubt)        // it stopped where only the lines of the picture before the last had been
        for (int32 I = 0; I < Num; ++I)
            if (Old(I)) Take(Known[I]);
    return Z;
}

void FPalmFootGround::TakeInputs(const USkeletalMeshComponent* Mesh, const ACharacter* Owner, float Dt)
{
    const UCharacterMovementComponent* Move = Owner ? Owner->GetCharacterMovement() : nullptr;
    const UWorld* Scene = Owner ? Owner->GetWorld() : nullptr;
    if (!Mesh || !Move || !Scene) { bOn = bHas = false; Blend = 0.f; return; }
    const int32 Mode = CVarPalmFootGround.GetValueOnGameThread();
    bPlayer = Owner->IsPlayerControlled();
    if (!bPlayer && Mode > 1 && (LookIn -= Dt) <= 0.f)
    {
        const APlayerController* Viewer = Scene->GetFirstPlayerController();
        bNear = Viewer && Viewer->PlayerCameraManager && FVector::DistSquared(Viewer->PlayerCameraManager->GetCameraLocation(), Owner->GetActorLocation()) < FMath::Square(1200.);
        LookIn = .3f;
    }
    bShow = Mode > 0 && (bPlayer || (Mode > 1 && bNear));
    bRests = CVarPalmFootRests.GetValueOnGameThread() > (bPlayer ? 0 : 1);
    const bool bMeasure = bPlayer && CVarPalmFootGroundLog.GetValueOnGameThread() > (Mode > 0 ? 0 : 1);
    if (!bShow && !bMeasure && Blend <= 0.f)
    {
        bOn = bHas = false;
        Step = 0.f;
        if (Shoes[0].bAsked) Shoes[0] = Shoes[1] = FShoe();        // whoever comes back into view starts anew
        return;
    }

    FindWorn(*Mesh);
    const FVector Was = World.GetLocation();
    World = Mesh->GetComponentTransform();
    Velocity = Owner->GetVelocity();
    Step += Dt;
    if (FVector::DistSquared(Was, World.GetLocation()) > FMath::Square(120. + 1500. * FMath::Min(Dt, .2f)))        // put somewhere else
    {
        bHas = false;
        for (FShoe& Shoe : Shoes) Shoe = FShoe();
    }
    const bool bNav = Move->MovementMode == MOVE_NavWalking;
    const bool bFloor = !bNav && Move->CurrentFloor.IsWalkableFloor();
    // Whoever puts him down, a car say, has his shoes on the ground and his capsule maybe a hand higher, beside a car that stands on a slope: it comes down after them, he does not go up to it.
    const bool bWalks = Move->IsMovingOnGround();
    bPutDown &= bRests && bWalks;
    Fresh = bPutDown ? FootFresh : FMath::Max(0.f, Fresh - Dt);
    if (bPutDown)
    {
        Drops = FootDrops;
        if (bPlayer) { GFootPut = Owner; GFootPutAt = Owner->GetActorLocation(); }
    }
    else if (!bRests || Velocity.Z > 30. || (bWalks && (bNav || bFloor) && Dt > 0.f)) Drops = 0.f;
    else Drops = FMath::Max(0.f, Drops - Dt);
    bOn = bWalks ? bNav || bFloor || bPutDown || Drops > 0.f : Drops > 0.f && Move->IsFalling();        // the first picture after a car may come before he knows his floor
    if (!bOn) return;
    FloorZ = float(bFloor ? Move->CurrentFloor.HitResult.ImpactPoint.Z : World.GetLocation().Z - 2.);
    if (GFootFrame != GFrameCounter) { GFootFrame = GFrameCounter; GFootLeft = PalmCity::Now(Scene).Late > .2f ? FootCrowdLinesLate : FootCrowdLines; }

    static const FName Balls[] = {TEXT("ball_l"), TEXT("ball_r")}, Ankles[] = {TEXT("foot_l"), TEXT("foot_r")};
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmFootGround), false, Owner);
    Query.IgnoreMask = Owner->GetCapsuleComponent()->GetMoveIgnoreMask();
    const FCollisionResponseParams Answer(Owner->GetCapsuleComponent()->GetCollisionResponseToChannels());
    const bool bPickSteps = PalmGait::On(), bWallBase = bPickSteps && bPlayer && PalmRun2Game::AtThing(*Owner) != 0;
    const UPrimitiveComponent* const FloorThing = Move->CurrentFloor.HitResult.GetComponent();
    const bool bTurn = bPlayer || (GFrameCounter + Owner->GetUniqueID()) % FootCrowdTurn == 0;
    const auto Line = [&](FShoe& S, const FVector& At, float& OutZ, FVector* OutNormal, bool bLearns = true)
    {
        FHitResult Hit;
        const double Z = World.GetLocation().Z;
        ++Sums.Lines;
        if (!bPlayer) --GFootLeft;
        // Against a wall, a car or somebody else it starts inside of it, and the answer is the place where it starts: what counts there is the floor he stands on.
        bool bHit = Scene->LineTraceSingleByChannel(Hit, FVector(At.X, At.Y, Z + FootUp), FVector(At.X, At.Y, Z - FootDown), ECC_Pawn, Query, Answer) && !Hit.bStartPenetrating && Hit.ImpactNormal.Z > .64;
        const float Up = bHit ? float(Hit.ImpactPoint.Z) - FloorZ : 0.f;
        if (bPickSteps && Up > 1.f && Hit.GetComponent() != FloorThing && ((bWallBase && Up < FootWallBase) || (Up < LitterHigh && FootLitter(Hit)))) bHit = false;
        OutZ = bHit ? float(Hit.ImpactPoint.Z) : FloorZ;
        if (OutNormal) *OutNormal = bHit ? Hit.ImpactNormal : FVector::UpVector;
        if (bLearns) S.Learn(At, OutZ);
    };
    for (int32 I = 0; I < 2; ++I)
    {
        FShoe& S = Shoes[I];
        if (const int32 Most = bRests ? 16 : 8; S.KnownMost != Most)
        {
            S.KnownMost = Most;
            S.KnownNum = 0;
        }
        if (!S.bSeen)
        {
            S.Ball = Mesh->GetSocketLocation(Balls[I]);
            S.Ankle = Mesh->GetSocketLocation(Ankles[I]);
            if (bRests)
            {
                S.Goes = FVector::ZeroVector;
                S.EdgeEnd = INDEX_NONE;
            }
        }
        const FVector At = S.Ball + S.Goes * Dt;
        S.Age += Dt;
        if (!bPlayer && (!bTurn || GFootLeft <= 0))
        {
            if (S.bAsked && FVector::DistSquared2D(At, S.Asked) > FMath::Square(40.)) { S.Under = FloorZ; S.Normal = FVector::UpVector; S.bNext = false; }
            continue;
        }
        if (!S.bAsked || S.Age > .25f || FVector::DistSquared2D(At, S.Asked) > FMath::Square(1.5))
        {
            Line(S, At, S.Under, &S.Normal);
            S.Asked = At;
            S.Age = 0.f;
            S.bAsked = true;
            for (bool& bFelt : S.bFelt) bFelt = false;
        }
        // Under both ends of a shoe that is down or nearly so, and under its middle if there is an edge between heel and ball.
        if (bPlayer && (bRests || bMeasure) && S.bSeen && (S.Load > .3f || S.bLands || S.High < 9.f))
            for (const int32 Place : {int32(Heel), int32(Tip), int32(Middle)})
            {
                const FVector There = S.Flat[Place] + S.Goes * Dt;
                if (S.bFelt[Place] && FVector::DistSquared2D(There, S.Felt[Place]) < FMath::Square(1.5)) continue;
                if (Place == Middle && (!S.bFelt[Heel] || FMath::Abs(S.Felt[Heel].Z - S.Under - S.Climbs(S.Felt[Heel] - S.Asked)) < FootEdge)) { S.bFelt[Middle] = false; continue; }
                float Z = 0.f;
                Line(S, There, Z, nullptr, bRests);
                S.Felt[Place] = FVector(There.X, There.Y, Z);
                S.bFelt[Place] = true;
            }
        // One end of it is on the higher side of an edge: where that is under the sole, by halves, a line a picture until it is known to a centimetre.
        if (bPlayer && bRests && S.bSeen && (S.Rests > .2f || S.bLands))
        {
            const auto Off = [&S](int32 Place) { return S.bFelt[Place] ? S.Felt[Place].Z - S.Under - S.Climbs(S.Felt[Place] - S.Asked) : 0.; };
            const int32 End = Off(Middle) > FootEdge ? int32(Middle) : Off(Heel) > FootEdge ? int32(Heel) : Off(Tip) > FootEdge ? int32(Tip) : int32(INDEX_NONE);
            if (End != S.EdgeEnd || FVector::DistSquared2D(S.Flat[Heel], S.EdgeFor) > FMath::Square(1.5))
            {
                S.EdgeEnd = End;
                S.EdgeFor = S.Flat[Heel];
                S.EdgeIn = 0.f;
                S.EdgeOut = 1.f;
            }
            const FVector From = End == INDEX_NONE ? FVector::ZeroVector : S.Flat[End], To = End == Heel ? S.Flat[Middle] : S.Flat[Tread];
            if (End != INDEX_NONE && (S.EdgeOut - S.EdgeIn) * FVector::Dist2D(From, To) > 1.2)
            {
                const float Half = (S.EdgeIn + S.EdgeOut) * .5f;
                const FVector There = FMath::Lerp(From, To, double(Half));
                float Z = 0.f;
                Line(S, There, Z, nullptr, false);
                (Z - S.Under - S.Climbs(There - S.Asked) > Off(End) * .5 ? S.EdgeIn : S.EdgeOut) = Half;
            }
        }
        // The other end of the shoe if it stands, where it is going if it swings. Every other frame.
        if (bPlayer && ((GFrameCounter + I) & 1) == 0 && S.bNext) continue;
        const bool bAhead = S.Load < .5f && !S.bLands;
        if (bRests && bPlayer && !bAhead) { S.bNext = false; continue; }
        FVector Way = bAhead ? S.Goes : S.Ankle - S.Ball;
        Way.Z = 0.;
        const double Far = bAhead ? FMath::Clamp(Way.Size() * .085, 9., 34.) : 4.;
        const bool bHeelFirst = bRests && bPlayer && S.bSeen && FVector::DotProduct(Way, S.Ankle - S.Ball) > 0. && S.Goes.SizeSquared2D() < FMath::Square(150.);        // a small step back
        const FVector There = (bHeelFirst ? S.Flat[Heel] : bAhead ? At : S.Ankle) + Way.GetSafeNormal() * Far;
        if (S.bNext && S.bAhead == bAhead && FVector::DistSquared2D(There, S.AskedNext) < FMath::Square(2.5)) continue;
        Line(S, There, S.Next, nullptr);
        S.AskedNext = There;
        S.bAhead = bAhead;
        S.bNext = true;
    }
    if (bMeasure && Sums.Seconds >= 4.f) Report(*Owner, bShow);
}

void FPalmFootGround::Report(const ACharacter& Owner, bool bShown)
{
    const float N = FMath::Max(1, Sums.Count);
    // rest_: of the shoes that did not move, by heel, ball and tip, the same whatever the switches say. off: pictures in which one was more than a centimetre over the ground or half of one in it.
    UE_LOG(LogTemp, Display, TEXT("PALM_FEET on=%d s=%.1f speed=%.0f gap_mean=%.2f gap_most=%.2f dig_most=%.2f slide=%.1f hip=%.1f/%.1f lines=%.2f short=%d rest_gap=%.2f rest_dig=%.2f rest_off=%d/%d rests=%d"), bShown ? 1 : 0, Sums.Seconds, Owner.GetVelocity().Size2D(),
        Sums.Hover / N, Sums.HoverMost, Sums.DigMost, Sums.SlideSeconds > 0.f ? Sums.Slide / Sums.SlideSeconds : 0.f, Sums.Low, Sums.High, float(Sums.Lines) / N * 2.f, Sums.Short,
        Sums.RestGap, Sums.RestDig, Sums.RestOff, Sums.Rest, bRests ? 1 : 0);
    Sums = FSums();
}

void FPalmFootGround::FindBones(const FBoneContainer& Bones)
{
    Serial = Bones.GetSerialNumber();
    static const FName HipName(TEXT("pelvis")), Names[4][2] = {{TEXT("thigh_l"), TEXT("thigh_r")}, {TEXT("calf_l"), TEXT("calf_r")}, {TEXT("foot_l"), TEXT("foot_r")}, {TEXT("ball_l"), TEXT("ball_r")}};
    const auto Find = [&Bones](FName Name)
    {
        const int32 Index = Bones.GetPoseBoneIndexForBoneName(Name);
        return Index == INDEX_NONE ? INDEX_NONE : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index)).GetInt();
    };
    Pelvis = Find(HipName);
    bBones = Pelvis != INDEX_NONE;
    for (int32 I = 0; I < 2; ++I)
    {
        Thigh[I] = Find(Names[0][I]);
        Calf[I] = Find(Names[1][I]);
        Foot[I] = Find(Names[2][I]);
        Ball[I] = Find(Names[3][I]);
        bBones &= Thigh[I] != INDEX_NONE && Calf[I] != INDEX_NONE && Foot[I] != INDEX_NONE && Ball[I] != INDEX_NONE;
        if (bBones) ThighFront[I] = FootFront(Bones, FCompactPoseBoneIndex(Thigh[I]));
    }
    if (!bBones) return;
    const auto Rest = [&Bones](int32 Bone)
    {
        FTransform T = Bones.GetRefPoseTransform(FCompactPoseBoneIndex(Bone));
        for (FCompactPoseBoneIndex Up = Bones.GetParentBoneIndex(FCompactPoseBoneIndex(Bone)); Up.IsValid(); Up = Bones.GetParentBoneIndex(Up)) T *= Bones.GetRefPoseTransform(Up);
        return T;
    };
    for (int32 I = 0; I < 2; ++I)
    {
        if (bWorn) Soles[I] = Worn[I];
        else Soles[I].Find(Rest(Foot[I]), Rest(Ball[I]));
    }
}

void FPalmFootGround::FSole::Find(const FTransform& InFoot, const FTransform& InToes)
{
    const FVector A = InFoot.GetLocation(), B = InToes.GetLocation(), Way = (B - A).GetSafeNormal2D();
    Heel = InFoot.InverseTransformPosition(FVector(A.X, A.Y, 0.) - Way * 5.5);
    Tread = InFoot.InverseTransformPosition(FVector(B.X, B.Y, 0.));
    Tip = InToes.InverseTransformPosition(FVector(B.X, B.Y, 0.) + Way * 7.);
    Up = InFoot.InverseTransformVectorNoScale(FVector::UpVector);
    TipUp = InToes.InverseTransformVectorNoScale(FVector::UpVector);
}

/** The mesh that moves is never drawn. What is seen hangs on its bones and has feet of its own, a finger's breadth longer: a sole is where that one has it. */
void FPalmFootGround::FindWorn(const USkeletalMeshComponent& Mesh)
{
    static const FName Names[2][2] = {{TEXT("foot_l"), TEXT("foot_r")}, {TEXT("ball_l"), TEXT("ball_r")}};
    const USkinnedAsset* Now = nullptr;
    if (bRests)
        for (const TWeakObjectPtr<USkinnedMeshComponent>& Other : Mesh.GetFollowerPoseComponents())
            if (const USkinnedMeshComponent* const Body = Other.Get(); Body && Body->IsVisible() && Body->GetSkinnedAsset() && Body->GetBoneIndex(Names[1][0]) != INDEX_NONE)
            {
                Now = Body->GetSkinnedAsset();
                break;
            }
    if (Now == Wears.Get() && bWorn == (Now != nullptr)) return;
    Wears = Now;
    bWorn = Now != nullptr;
    bBones = false;
    if (!Now) return;
    const FReferenceSkeleton& Ref = Now->GetRefSkeleton();
    const auto Rest = [&Ref](FName Name)
    {
        const int32 Bone = Ref.FindBoneIndex(Name);
        FTransform T = Bone == INDEX_NONE ? FTransform::Identity : Ref.GetRefBonePose()[Bone];
        for (int32 Up = Bone == INDEX_NONE ? INDEX_NONE : Ref.GetParentIndex(Bone); Up != INDEX_NONE; Up = Ref.GetParentIndex(Up)) T *= Ref.GetRefBonePose()[Up];
        return T;
    };
    for (int32 I = 0; I < 2; ++I) Worn[I].Find(Rest(Names[0][I]), Rest(Names[1][I]));
}

/** palm.FootGround.Rests: where the floor of the clip goes for this shoe, and how the sole lies on it. */
void FPalmFootGround::Settle(int32 Side, const FVector* Sole, const FTransform& InFoot, const FTransform& InToes, double Plane, double Scale, float Dt, FQuat& Turn, FQuat& Curl)
{
    FShoe& S = Shoes[Side];
    const FVector Toe = InToes.GetLocation();
    FVector At[Places];
    double Floor[Places];
    for (int32 I = 0; I < Places; ++I)
    {
        At[I] = World.TransformPosition(Sole[I]);
        Floor[I] = S.GroundAt(At[I], I);
    }
    const auto Off = [&](int32 I) { return Floor[I] - Floor[Tread] - S.Climbs(At[I] - At[Tread]); };        // an end that is off the slope under the ball is across an edge
    const double Behind = Off(Heel), Before = Off(Tip);
    if (!S.bFelt[Middle] && Behind > FootEdge) Floor[Middle] = Floor[Tread] + S.Climbs(At[Middle] - At[Tread]);

    // How the sole lies. Over a kerb or a stair it is level on the higher side, and what does not fit there is in the air: nobody lets his toes hang down, or his heel. Only over the edge of a plate or so it leans.
    const FVector Fore = (At[Tip] - At[Heel]).GetSafeNormal2D();
    const double Leans = (Floor[Tip] - Floor[Heel]) / FMath::Max(8., FVector::Dist2D(At[Tip], At[Heel]));
    double Climbs = S.Climbs(Fore);
    if (Behind > FootEdge && Off(Middle) < FootEdge) Climbs = FMath::Lerp(Leans, Climbs, FMath::SmoothStep(FootEdge, FootStep, Behind));
    else if (Before > FootEdge && Behind > -FootEdge) Climbs = FMath::Lerp(Leans, Climbs, FMath::SmoothStep(FootEdge, FootStep, Before));
    Climbs = FMath::Clamp(Climbs, -FootLeans, FootLeans);
    // When the clip takes the heel up it goes over the edge as it goes over the ball on a road, and leaves from there. It does not come down on the lower ground first.
    const double Rolls = (Sole[Heel].Z - Sole[Tread].Z) * Scale;
    if (Behind > FootStep && Rolls > FootRolls) S.bLeaves = true;
    else if ((!S.bHeld && S.High > 1.f) || Rolls < FootRolls * .7) S.bLeaves = false;
    S.Leaves = S.bLeaves ? float(FMath::SmoothStep(FootRolls * .8, FootGone, Rolls)) : 0.f;
    const FVector Left(-Fore.Y, Fore.X, 0.);
    const double Across = FMath::Clamp(S.Climbs(Left), -FootLeans, FootLeans), Near = 1. - FMath::SmoothStep(8., 24., double(S.High));
    const FVector Way = Fore.IsZero() ? S.Normal : (FVector::UpVector - (Fore * Climbs + Left * Across) * Near).GetSafeNormal();
    const float Wants = S.bHeld ? 1.f : bTold || S.Freed > 0.f ? 0.f : (1.f - FMath::SmoothStep(1.4f, 3.4f, S.High)) * (1.f - FMath::SmoothStep(45.f, 110.f, float(S.Goes.Size2D())));        // on its toes it stands as well
    if (!bHas) { S.Tilt = Way; S.Rests = Wants; }
    else if (Dt > 0.f)
    {
        S.Tilt = FMath::Lerp(S.Tilt, Way, double(FootEase(Dt, .045f))).GetSafeNormal();
        S.Rests += (Wants - S.Rests) * FootEase(Dt, Wants > S.Rests ? .030f : .045f);
    }
    Turn = Curl = FQuat::FindBetweenNormals(FVector::UpVector, World.InverseTransformVectorNoScale(S.Tilt).GetSafeNormal());

    // Who stands about has his soles flat on the ground: the clips hold a heel a centimetre or two over it for minutes, and the tip of the shoe carries him. What they really lift stays up.
    const bool bAbout = Velocity.SizeSquared2D() < 144. && (Fresh > 0.f || (S.Rests > .9f && !S.bLands && S.Freed <= 0.f && S.Goes.SizeSquared2D() < 144.));
    if (!bHas) S.Lies = Fresh > 0.f && bAbout ? 1.f : 0.f;
    else S.Lies = FMath::Clamp(S.Lies + (bAbout ? Dt : -Dt) / FootLies, 0.f, 1.f);
    if (S.Lies > 0.f)
    {
        const double Flat = FMath::SmoothStep(0.f, 1.f, S.Lies), Any = 75. * Fresh;        // Any: degrees more, while the pose he was handed over in is about
        const FVector Up = InFoot.GetRotation().RotateVector(Soles[Side].Up), TipUp = InToes.GetRotation().RotateVector(Soles[Side].TipUp);
        const auto Little = [](const FVector& Is, double From, double To) { return 1. - FMath::SmoothStep(From, To, FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Is.Z, -1., 1.)))); };
        const FQuat Lay = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Up, FVector::UpVector), Flat * Little(Up, 4.5 + Any, 11. + Any));
        FQuat Toes = FQuat::FindBetweenNormals(TipUp, FVector::UpVector);
        const FVector Ahead = Toes.RotateVector(Sole[Tip] - Toe), Line = Ahead.GetSafeNormal2D();
        const double Long = FMath::Max(1., Ahead.Size2D()), Drop = FMath::Clamp((Ahead.Z - Lay.RotateVector(Sole[Tread] - Toe).Z) / Long, 0., .16);        // his toes sit a little higher on these bones than on his own: the tip goes down to the ground
        Toes = FQuat::FindBetweenNormals(Line, (Line - FVector::UpVector * Drop).GetSafeNormal()) * Toes;
        Curl = Turn * FQuat::Slerp(Lay, Toes, Flat * Little(TipUp, 10. + Any, 18. + Any));
        Turn = Turn * Lay;
    }

    // The floor of the clip at least so high that no place of the sole is in the ground: with it there the shoe touches.
    double Touches = -1.e9, Lowest = 1.e9;
    const auto Touch = [&](const FVector& Place, double On)
    {
        const double High = (Toe + Place).Z * Scale;
        Touches = FMath::Max(Touches, On - High);
        Lowest = FMath::Min(Lowest, High);
    };
    FVector Lying[Places];
    for (int32 I = 0; I < Places; ++I)
    {
        Lying[I] = (I == Tip ? Curl : Turn).RotateVector(Sole[I] - Toe);
        Touch(Lying[I], Floor[I]);
    }
    if (S.EdgeEnd != INDEX_NONE && Off(S.EdgeEnd) > FootEdge)
    {
        const int32 End = S.EdgeEnd, Next = End == Heel ? int32(Middle) : int32(Tread);
        const FVector On = FMath::Lerp(At[End], At[Next], double(S.EdgeIn));
        Touch(FMath::Lerp(Lying[End], Lying[Next], double(S.EdgeIn)), Floor[End] + S.Climbs(On - At[End]));
    }

    // The ball is over the lower ground and the heel is not yet: unless the shoe goes on far enough, it comes down on the edge.
    const double On = Touches + FMath::Max(0., Lowest);
    S.Comes = float(On - Floor[Tread] > FootEdge ? FMath::Lerp(On, Floor[Tread], FMath::SmoothStep(10., 18., S.Goes.Size2D() * .055)) : Floor[Tread]);

    float Goal = S.bLands ? S.Comes : float(Floor[Tread]);
    if (S.bNext && S.bAhead && S.Load < .5f && S.Next - S.Under - S.Climbs(S.AskedNext - S.Asked) > 3.) Goal = S.Next;        // it must be over the kerb before it gets there
    Goal = FMath::Lerp(Goal, float(On), S.Rests);
    const float Slides = float(S.Climbs(S.Goes)) * Dt;        // up a slope it climbs as it goes
    if (!bHas) S.Soft = Goal;
    else if (Dt > 0.f)
    {
        S.Soft += Slides;
        S.Soft += (Goal - S.Soft) * FootEase(Dt, Goal > S.Soft ? .040f : FMath::Lerp(.065f, .035f, S.Load));
    }
    double Put = FMath::Lerp(double(S.Soft), Touches, double(S.Rests));
    if (S.bLands) Put = FMath::Min(Put, Touches + 1.6 * S.High + .3);        // it is there when the clip is, however far down that may be
    Put = FMath::Max(Put, Touches);
    if (bHas && Dt > 0.f)
    {
        const float Moves = float(S.Goes.Size2D()), Falls = FMath::Lerp(FootFalls, FootSettles, S.Rests * (1.f - FMath::SmoothStep(20.f, 90.f, Moves))), Rises = FMath::Lerp(FootLifts, FootRises, FMath::SmoothStep(60.f, 200.f, Moves));
        Put = FMath::Clamp(Put, double(S.Put + Slides - Falls * Dt), double(S.Put + Slides + Rises * Dt));
    }
    S.Put = float(Put);
}

void FPalmFootGround::Evaluate(FPoseContext& Output, const FPalmFootPlan* Plan)
{
    const float Dt = Step;
    Step = 0.f;
    Moved[0] = Moved[1] = FVector::ZeroVector;
    if (!bOn && Blend <= 0.f) { bHas = false; Shoes[0].bSeen = Shoes[1].bSeen = false; return; }
    const bool bKnown = Shoes[0].bAsked && Shoes[1].bAsked;        // the people in the street wait for their turn: until then there is nothing to go by
    Blend = FMath::Clamp(Blend + (bOn && bShow && bKnown ? Dt / .12f : -Dt / .10f), 0.f, 1.f);
    const bool bAnew = bPutDown && bOn && bShow && bKnown;
    bPutDown &= !bKnown;
    if (bAnew)
    {
        Blend = 1.f;
        bHas = Shoes[0].bSeen = Shoes[1].bSeen = false;
    }
    if (!bShow && !bOn) return;
    const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
    if (!bBones || Serial != Bones.GetSerialNumber()) FindBones(Bones);
    if (!bBones || !bKnown) return;

    FCSPose<FCompactPose> Space;
    Space.InitPose(Output.Pose);
    const FCompactPoseBoneIndex HipBone(Pelvis);
    // Who was put down stands, whatever the pose he is handed over in says. If both shoes of that are over its own floor, all of it comes down: they would be shown in the air as soon as time passes.
    double Floats = 0.;
    if (Fresh > 0.f && bShow)
    {
        Floats = 1.e9;
        for (int32 I = 0; I < 2; ++I)
        {
            const FTransform Shoe = Space.GetComponentSpaceTransform(FCompactPoseBoneIndex(Foot[I])), Toes = Space.GetComponentSpaceTransform(FCompactPoseBoneIndex(Ball[I]));
            Floats = FMath::Min(Floats, FMath::Min3(Shoe.TransformPosition(Soles[I].Heel).Z, Shoe.TransformPosition(Soles[I].Tread).Z, Toes.TransformPosition(Soles[I].Tip).Z));
        }
        Floats = FMath::Max(0., Floats) * FMath::SmoothStep(0.f, FootTold, Fresh) * (1. - FMath::SmoothStep(60., 160., Velocity.Size2D()));        // at a run both are in the air by right
        if (Floats > 0.)
        {
            FTransform Hip = Space.GetComponentSpaceTransform(HipBone);
            Hip.AddToTranslation(FVector(0., 0., -Floats));
            const FCompactPoseBoneIndex Root = Bones.GetParentBoneIndex(HipBone);
            Output.Pose[HipBone] = Hip.GetRelativeTransform(Root.IsValid() ? Space.GetComponentSpaceTransform(Root) : FTransform::Identity);
            Space.InitPose(Output.Pose);
        }
    }
    const double Plane = World.GetLocation().Z, Scale = FMath::Max(.2, World.GetScale3D().Z);
    const bool bMoves = Dt > UE_SMALL_NUMBER;
    if (!bOn && bHas)        // off the ground: what was put on fades where it is, it does not hold him down
    {
        const float Rise = float(Plane) - LastPlane;
        HipZ += Rise; HipAt += Rise; HipTop += Rise;
        for (FShoe& S : Shoes)
        {
            S.Soft += Rise; S.Under += Rise; S.Next += Rise; S.Put += Rise; S.KnownNum = 0;
            for (bool& bFelt : S.bFelt) bFelt = false;
        }
    }
    LastPlane = float(Plane);

    FTransform Upper[2], Knee[2], Ankle[2];
    FVector Toe[2], Sole[2][Places], Flat[2][Places];        // Flat: from the ball, as the clip has it, without the tilt. The lines go by that, so that no tilt changes what it comes from
    FQuat Turn[2], Curl[2], Toes[2];        // Curl: that of the toes
    float Low[2];
    for (int32 I = 0; I < 2; ++I)
    {
        FShoe& S = Shoes[I];
        Upper[I] = Space.GetComponentSpaceTransform(FCompactPoseBoneIndex(Thigh[I]));
        Knee[I] = Space.GetComponentSpaceTransform(FCompactPoseBoneIndex(Calf[I]));
        Ankle[I] = Space.GetComponentSpaceTransform(FCompactPoseBoneIndex(Foot[I]));
        const FTransform InToes = Space.GetComponentSpaceTransform(FCompactPoseBoneIndex(Ball[I]));
        Toe[I] = InToes.GetLocation();
        Toes[I] = InToes.GetRotation();
        // How high the clip holds the sole over its own floor, by its lowest place. A heel that lifts off a planted ball is still a shoe that stands.
        Low[I] = float(FMath::Min3(Ankle[I].TransformPosition(Soles[I].Heel).Z, Ankle[I].TransformPosition(Soles[I].Tread).Z, InToes.TransformPosition(Soles[I].Tip).Z));
        const float High = FMath::Max(0.f, Low[I]) * float(Scale);
        if (bMoves)
        {
            S.bLands = High < 7.f && High < S.High - .02f && FVector::DotProduct(S.Ball - World.GetLocation(), Velocity.GetSafeNormal2D()) > 14.;
            S.High = High;
        }
        else if (bAnew)
        {
            S.bLands = false;
            S.High = High;
        }
        S.Load = (1.f - FMath::SmoothStep(3.f, 11.f, High)) * (1.f - FMath::SmoothStep(70.f, 150.f, float(S.Goes.Size2D())));
        Sole[I][Heel] = Ankle[I].TransformPosition(Soles[I].Heel);
        Sole[I][Tread] = Ankle[I].TransformPosition(Soles[I].Tread);
        Sole[I][Middle] = (Sole[I][Heel] + Sole[I][Tread]) * .5;
        Sole[I][Tip] = InToes.TransformPosition(Soles[I].Tip);
        for (int32 Place = 0; Place < Places; ++Place) Flat[I][Place] = Sole[I][Place] - Toe[I];
        if (bRests)
        {
            const float Holds = Plan && Plan->bOn ? Plan->Shoes[I].Holds : 0.f;
            if (bMoves)
            {
                const bool bWas = S.bHeld;
                S.bHeld = Holds >= .999f || Holds > S.HeldWas + .001f;        // on its way to nought it leaves the ground already, slowly at first
                S.Freed = S.bHeld || S.bLands || !Plan || !Plan->bOn ? 0.f : bWas || Holds > 0.f ? FootFreed : FMath::Max(0.f, S.Freed - Dt);
                S.HeldWas = Holds;
            }
            else if (bAnew)
            {
                S.bHeld = Holds >= .999f;
                S.Freed = 0.f;
                S.HeldWas = Holds;
            }
            bTold = Plan && Plan->bOn && Fresh <= 0.f;        // who was only just put down stands
            Settle(I, Sole[I], Ankle[I], InToes, Plane, Scale, bMoves ? Dt : 0.f, Turn[I], Curl[I]);
            continue;
        }

        // By how much a place is above the slope the ball stands on: more than a few centimetres is an edge.
        const auto Above = [&S](const FVector& At, float Z)
        {
            return Z - S.Under + ((At.X - S.Asked.X) * S.Normal.X + (At.Y - S.Asked.Y) * S.Normal.Y) / FMath::Max(.3, S.Normal.Z);
        };
        float Goal = S.Under, Least = S.Under, Heel = 0.f;
        const FVector Back = S.Ankle + (S.Ankle - S.Ball).GetSafeNormal2D() * 3.;
        if (S.Knows(Back, 6., Heel) && Above(Back, Heel) > 3.) Least = FMath::Max(Least, Heel);
        const FVector Tip = S.Ball + S.Goes * Dt + (S.Ball - S.Ankle).GetSafeNormal2D() * 7.;
        if (S.Load < .5f && S.Knows(Tip, 6., Heel) && Above(Tip, Heel) > 3.) Least = FMath::Max(Least, Heel);
        FVector Way = S.Normal;
        if (S.bNext && S.bAhead)
        {
            if (S.Load < .5f && Above(S.AskedNext, S.Next) > 3.) Goal = S.Next;        // it must be over the kerb before it gets there
        }
        else if (S.bNext && FVector::DistSquared2D(S.AskedNext, Back) < 64. && FMath::Abs(Above(S.AskedNext, S.Next)) > 4.)        // across an edge: level, on the higher side
        {
            Goal = FMath::Max(S.Under, S.Next);
            Least = FMath::Max(Least, S.Next);
            Way = FVector::UpVector;
        }
        if (S.Load < .5f) Way = FMath::Lerp(FVector::UpVector, Way, double(S.Load) * 2.).GetSafeNormal();
        if (!bHas) { S.Soft = Goal; S.Tilt = Way; }
        else if (bMoves)
        {
            S.Soft -= float((S.Goes.X * S.Normal.X + S.Goes.Y * S.Normal.Y) / FMath::Max(.3, S.Normal.Z)) * Dt;        // up a slope it climbs as it goes
            S.Soft += (Goal - S.Soft) * FootEase(Dt, Goal > S.Soft ? .040f : FMath::Lerp(.065f, .035f, S.Load));
            S.Tilt = FMath::Lerp(S.Tilt, Way, double(FootEase(Dt, .06f))).GetSafeNormal();
        }
        S.Soft = FMath::Max(S.Soft, Least - High);        // whatever it is on its way to, neither end of it goes through the road
        S.Put = S.Soft;
        S.Rests = S.Load;
    }

    // The hip goes by the lower shoe as long as that one carries, and by the higher one once it swings.
    const bool bAfresh = !bHas || bAnew;
    float Sinks = 0.f, Steady = 0.f;        // cm the ground of the clip went down with him in this picture, and cm/s the slope takes him up or down
    {
        const int32 Lower = Shoes[0].Soft <= Shoes[1].Soft ? 0 : 1;
        const FShoe &Under = Shoes[Lower], &Over = Shoes[1 - Lower];
        // Down a kerb the knee he stands on gives way before the other shoe is there: from when that one is over the lower ground and in front of him.
        const FVector Go = Velocity.GetSafeNormal2D();
        const double Before = FVector::DotProduct(Under.Ball - World.GetLocation(), Go);
        const float Carries = FMath::Max(Under.Load, Go.IsZero() ? 0.f : float(FMath::SmoothStep(4., 34., Before)));
        const float Want = FMath::Lerp(Over.Soft, Under.Soft, Over.Soft - Under.Soft < .5f ? 1.f : Carries);
        FVector Slope = Under.Tilt * double(Under.Load) + Over.Tilt * double(Over.Load) + FVector(0., 0., .001);
        Slope = Slope.GetSafeNormal();
        const float Climb = float(-(Velocity.X * Slope.X + Velocity.Y * Slope.Y) / FMath::Max(.3, Slope.Z));
        const float Was = HipZ;
        Steady = Climb;
        if (!bHas) { HipZ = Want; HipRate = Climb; Reach = ReachRate = 0.f; }
        else if (bMoves) FMath::CriticallyDampedSmoothing(HipZ, HipRate, Want, Climb, FMath::Min(Dt, .1f), FMath::GetMappedRangeValueClamped(FVector2f(150.f, 520.f), FVector2f(.12f, .075f), float(Velocity.Size2D())));
        HipZ = FMath::Clamp(HipZ, float(Plane) - 54.f, float(Plane) + 26.f);
        if (bHas && bMoves) Sinks = FMath::Max(0.f, Was - HipZ) / float(Scale);
        bHas = true;
    }

    FVector Goals[2];
    for (int32 I = 0; I < 2; ++I)
    {
        // The clips themselves leave a planted sole a little in the floor or over it: that goes too, as long as it stands.
        const double Own = bRests ? 0. : Low[I] < 0.f ? -Low[I] : -FMath::Min(Low[I], 2.5f) * (1.f - FMath::SmoothStep(1.5f, 5.f, Low[I])) * Shoes[I].Load;
        Goals[I] = Toe[I] + FVector(0., 0., (((bRests ? Shoes[I].Put : Shoes[I].Soft) - Plane) / Scale + FootSole + Own) * Blend);
    }
    double Down = ((HipZ - Plane) / Scale + FootSole) * Blend;
    FVector Target[2];
    double Most[2], Full[2], Extra = 0., Needs = 0., Free = 1.e9, Room = 1.e9;        // Room: cm the hip may go up before a leg that stands is straight. Free: the same, before he is known to stand
    const float Rooted = 1.f - FMath::SmoothStep(40.f, 120.f, float(Velocity.Size2D()));        // he stands: a shoe that is let go comes down beside its place, and the hip waits for it
    const float Jogs = bRests ? FMath::SmoothStep(130.f, 200.f, float(Velocity.Size2D())) : 0.f, Close = FMath::Lerp(6.f, .2f, Jogs), Far = FMath::Lerp(14.f, 2.5f, Jogs);        // who walks reaches down with his leg, at a jog he comes down on it
    for (int32 I = 0; I < 2; ++I)
    {
        const FShoe& S = Shoes[I];
        if (bRests)
        {
            Turn[I] = FQuat::Slerp(FQuat::Identity, Turn[I], double(Blend));
            Curl[I] = FQuat::Slerp(FQuat::Identity, Curl[I], double(Blend));
        }
        else
        {
            FQuat Tilt = FQuat::FindBetweenNormals(FVector::UpVector, World.InverseTransformVectorNoScale(S.Tilt).GetSafeNormal());
            const double Angle = Tilt.GetAngle(), May = FMath::Min(Angle, FMath::DegreesToRadians(28.)) * S.Load * Blend;
            Turn[I] = Curl[I] = Angle > 1.e-4 ? FQuat::Slerp(FQuat::Identity, Tilt, May / Angle) : FQuat::Identity;
        }
        Target[I] = Goals[I] - Turn[I].RotateVector(Toe[I] - Ankle[I].GetLocation());        // the ball stays where it is, the ankle goes round it
        const FVector Joint = Upper[I].GetLocation();
        const double Whole = FVector::Dist(Joint, Knee[I].GetLocation()) + FVector::Dist(Knee[I].GetLocation(), Ankle[I].GetLocation());
        Most[I] = FMath::Max(FVector::Dist(Joint, Ankle[I].GetLocation()), .985 * Whole);
        const double Wide = FVector::DistSquared2D(Joint, Target[I]), Stands = FMath::Sqrt(FMath::Max(0., Most[I] * Most[I] - Wide));
        Extra = FMath::Max(Extra, (Joint.Z + Down - Target[I].Z - Stands) * S.Load);
        // The hip is on its way down before the shoe is there, and does not come up for a small step.
        const double Goes = S.bSeen && bMoves ? FVector::Dist2D(World.TransformPosition(Toe[I]), S.Ball) / Dt : 0.;
        const float Stays = S.bHeld ? 1.f : (1.f - float(FMath::SmoothStep(110., 240., Goes))) * (S.Freed > 0.f ? Rooted : 1.f);        // one that is off in this picture pulls nobody down any more
        const float Takes = FMath::Max((1.f - FMath::SmoothStep(Close, Far, S.High)) * Stays, S.bLands ? 1.f - FMath::SmoothStep(FMath::Min(Close, 5.f), Far, S.High) : 0.f) * (1.f - S.Leaves);
        Needs = FMath::Max(Needs, (Joint.Z + Down - Target[I].Z - Stands) * Takes);
        Full[I] = .998 * Whole;
        if (!bRests) continue;
        if (S.Rests > .5f) Free = FMath::Min(Free, FMath::Sqrt(FMath::Max(0., Full[I] * Full[I] - Wide)) - (Joint.Z + Down - Target[I].Z));
        if (S.bSeen && !S.bHeld)        // over lower ground and before him: the hip starts before the shoe is on its way down
        {
            const double Before = FVector::DotProduct(World.TransformPosition(Toe[I]) - World.GetLocation(), Velocity.GetSafeNormal2D());
            Needs = FMath::Max(Needs, (Joint.Z + Down - Target[I].Z + FMath::Max(0., double(S.Put - S.Comes)) / Scale - Stands) * FMath::SmoothStep(4., 26., Before) * (1. - FMath::SmoothStep(Close, Far, S.High)));
        }
        if (S.bTouches && S.Rests > .5f && Stays > .5f && S.Leaves < .5f && (S.Freed <= 0.f || S.High < 1.f)) Room = FMath::Min(Room, FMath::Sqrt(FMath::Max(0., Full[I] * Full[I] - Wide)) - (Joint.Z + Down - Target[I].Z));
    }
    Extra = FMath::Min(Extra, 14.) * Blend;
    if (bRests)
    {
        Needs = FMath::Min(Needs, 16.);
        if (Reach > Needs) Reach = FMath::Max(Reach - Sinks, float(Needs));        // what the ground does his knees need not do as well
        if (bAnew) Reach = float(Needs);
        else if (bMoves) FMath::CriticallyDampedSmoothing(Reach, ReachRate, float(Needs), 0.f, FMath::Min(Dt, .1f), Needs > Reach ? .035f : .10f);
        Reach = FMath::Clamp(Reach, 0.f, 20.f);
        // He has weight: the hip takes a few pictures to get going and to stop, and is slow already when the leg he stands on is nearly straight. Once a shoe is down it stays down.
        const double Aim = HipZ - Reach * Scale, Top = HipZ + Room * Scale;
        const bool bTop = Room < 1.e8;
        const auto Brakes = [](double Far) { return FMath::Sqrt(FootHeavy * FMath::Max(0., Far)); };
        if (bAfresh) { HipAt = Aim; HipGoes = HipRate; }
        else if (bMoves)
        {
            const double Off = Aim - HipAt;
            double Goes = Steady + FMath::Sign(Off) * FMath::Min(Brakes(FMath::Abs(Off)), FMath::Abs(Off) / Dt);
            if (bTop) Goes = FMath::Min(Goes, (bHipTop ? FMath::Clamp((Top - HipTop) / Dt, -60., 400.) : 0.) + Brakes(Top - HipAt));
            HipGoes += FMath::Clamp(Goes - HipGoes, -FootHeavy * Dt, FootHeavy * Dt);
            HipAt += HipGoes * Dt;
        }
        HipAt = FMath::Clamp(bTop ? FMath::Min(HipAt, Top + FootSlack) : HipAt, Plane - 74., Plane + 26.);
        HipTop = Top;
        bHipTop = bTop;
        Down = ((HipAt - Plane) / Scale + FootSole) * Blend;
        if (bAnew) Stood = float(FMath::Clamp(FMath::Min(Floats, Free), 0., 8.));        // he was put down with his hip that much higher than he stands: as far as his legs let it, it stays and comes down slowly
        if (Fresh > 0.f) Down += FMath::Min(double(Stood), FMath::Max(0., Free)) * FMath::SmoothStep(0.f, FootFresh, Fresh);
    }
    else
    {
        if (bMoves) Reach += FMath::Min((float(Extra) - Reach) * FootEase(Dt, Extra > Reach ? .035f : .11f), Dt * (110.f + .3f * float(Velocity.Size2D())));
        Down -= Reach;
        HipAt = HipZ - Reach * Scale;
        HipGoes = HipRate;
        bHipTop = false;
    }

    if (Blend > 0.f)
    {
        const FVector Shift(0., 0., Down);
        FTransform Hip = Space.GetComponentSpaceTransform(HipBone);
        const FCompactPoseBoneIndex Root = Bones.GetParentBoneIndex(HipBone);
        const FTransform Base = Root.IsValid() ? Space.GetComponentSpaceTransform(Root) : FTransform::Identity;
        Hip.AddToTranslation(Shift);
        for (int32 I = 0; I < 2; ++I)
        {
            const FVector Was = Ankle[I].GetLocation();
            Upper[I].AddToTranslation(Shift);
            Knee[I].AddToTranslation(Shift);
            Ankle[I].AddToTranslation(Shift);
            const FVector Joint = Upper[I].GetLocation(), Now = Ankle[I].GetLocation();
            FVector Way = Target[I] - Joint;
            const double Long = Way.Size();
            bool bThere = true;
            if (Long > Most[I])
            {
                ++Sums.Short;
                const double Wide = Way.SizeSquared2D(), Can = bRests ? FMath::Lerp(Most[I], FMath::Max(Most[I], Full[I]), double(Shoes[I].Rests)) : Most[I];
                bThere = Long < Can + .3;
                if (!bRests || Wide > Can * Can * .8) Way *= FMath::Min(1., Can / Long);
                else Way.Z = FMath::Max(Way.Z, -FMath::Sqrt(Can * Can - Wide));        // it hangs over its place, and goes nowhere else
            }
            Shoes[I].bTouches = Shoes[I].Rests > .5f && Shoes[I].Freed <= 0.f && (bThere || Shoes[I].bTouches);
            // The knee keeps its side. Nearly straight, it has none of its own, and goes where the thigh faces.
            const FVector Limb = (Now - Joint).GetSafeNormal();
            FVector Bend = Knee[I].GetLocation() - (Joint + Now) * .5;
            Bend -= Limb * FVector::DotProduct(Bend, Limb);
            FVector Front = Upper[I].GetRotation().RotateVector(ThighFront[I]);
            Front = (Front - Limb * FVector::DotProduct(Front, Limb)).GetSafeNormal();
            const double Size = Bend.Size();
            double Trust = FMath::SmoothStep(1.5, 5., Size);
            if (Size < 5. && FVector::DotProduct(Bend, Front) < 0.) Trust = 0.;
            FVector Side = (Bend.GetSafeNormal() * Trust + Front * (1. - Trust)).GetSafeNormal();
            if (Side.IsNearlyZero()) Side = FVector::YAxisVector;
            AnimationCore::SolveTwoBoneIK(Upper[I], Knee[I], Ankle[I], Joint + Side * 1000., Joint + Way, false, 1., 1.);
            Ankle[I].SetRotation((Turn[I] * Ankle[I].GetRotation()).GetNormalized());
            Output.Pose[FCompactPoseBoneIndex(Thigh[I])] = Upper[I].GetRelativeTransform(Hip);
            Output.Pose[FCompactPoseBoneIndex(Calf[I])] = Knee[I].GetRelativeTransform(Upper[I]);
            Output.Pose[FCompactPoseBoneIndex(Foot[I])] = Ankle[I].GetRelativeTransform(Knee[I]);
            if (bRests && Shoes[I].Lies > 0.f) Output.Pose[FCompactPoseBoneIndex(Ball[I])].SetRotation((Ankle[I].GetRotation().Inverse() * Curl[I] * Toes[I]).GetNormalized());
            Moved[I] = Ankle[I].GetLocation() - Was - Shift;
            Low[I] += float(Ankle[I].GetLocation().Z - Was.Z);
            const FVector Bent = Toe[I];
            Toe[I] = Ankle[I].GetLocation() + Turn[I].RotateVector(Bent - Was);
            for (int32 Place = 0; Place < Places; ++Place) Sole[I][Place] = Place == Tip && bRests && Shoes[I].Lies > 0.f ? Toe[I] + Curl[I].RotateVector(Sole[I][Place] - Bent) : Ankle[I].GetLocation() + Turn[I].RotateVector(Sole[I][Place] - Was);
        }
        Output.Pose[HipBone] = Hip.GetRelativeTransform(Base);
    }

    // What was shown: from here the lines of the next frame go down, and this is what the log says.
    for (int32 I = 0; I < 2; ++I)
    {
        FShoe& S = Shoes[I];
        const FVector Now = World.TransformPosition(Toe[I]);
        Clear[I] = 1000.f;
        Lies[I] = World.InverseTransformVectorNoScale(S.Normal).GetSafeNormal();
        for (int32 Place = 0; Place < Places; ++Place)
        {
            const FVector There = World.TransformPosition(Sole[I][Place]);
            Clear[I] = FMath::Min(Clear[I], float(There.Z) - S.GroundAt(There, Place) - (Blend > .5f ? FootSole * float(Scale) : 0.f));
            S.Flat[Place] = World.TransformPosition(Toe[I] + Flat[I][Place]);
        }
        S.Flat[Heel] += (S.Flat[Tread] - S.Flat[Heel]).GetSafeNormal2D() * FootBarely;
        if (bMoves) S.Goes = S.bSeen && Dt < .1f ? ((Now - S.Ball) / Dt).GetClampedToMaxSize(1600.) : FVector::ZeroVector;
        if (bPlayer && bMoves && S.Load > .95f)
        {
            const float Gap = float(Plane + (Low[I] - (Blend > .5f ? FootSole : 0.f)) * Scale) - S.Under;
            if (!S.bNext || S.bAhead || FMath::Abs(S.Next - S.Under) < 4.f)
            {
                Sums.Hover += FMath::Abs(Gap);
                Sums.HoverMost = FMath::Max(Sums.HoverMost, Gap);
                Sums.DigMost = FMath::Max(Sums.DigMost, -Gap);
                ++Sums.Count;
            }
            if (S.bSeen && Gap < 3.f) { Sums.Slide += float(S.Goes.Size2D()) * Dt; Sums.SlideSeconds += Dt; }
        }
        S.Still = S.bSeen && bMoves && S.Load > .5f && S.Goes.SizeSquared() < FMath::Square(35.) ? S.Still + Dt : bMoves ? 0.f : S.Still;
        if (bPlayer && bMoves && S.Still > .05f)
        {
            Sums.RestGap = FMath::Max(Sums.RestGap, Clear[I]);
            Sums.RestDig = FMath::Max(Sums.RestDig, -Clear[I]);
            Sums.RestOff += Clear[I] > 1.f || Clear[I] < -.5f ? 1 : 0;
            ++Sums.Rest;
        }
        S.Ball = Now;
        S.Ankle = World.TransformPosition(Ankle[I].GetLocation());
        S.bSeen = true;
    }
    if (bPlayer)
    {
        Sums.Seconds += Dt;
        Sums.Low = FMath::Min(Sums.Low, float(Down));
        Sums.High = FMath::Max(Sums.High, float(Down));
    }
}

void FPalmStepView::Apply(const ACharacter& Hero, float Dt, FVector& Eye)
{
    static TWeakObjectPtr<const ACharacter> Whose;
    static double LastZ = 0.;
    static float Left = 0.f, Rate = 0.f;
    static uint64 Frame = 0;
    static bool bGround = false;
    const UCharacterMovementComponent* Move = Hero.GetCharacterMovement();
    if (CVarPalmStepView.GetValueOnGameThread() == 0 || !Move) { Left = Rate = 0.f; Whose.Reset(); return; }
    if (Frame != GFrameCounter)
    {
        const bool bNext = Frame + 1 == GFrameCounter;        // or the view was elsewhere, in a car or with another camera
        Frame = GFrameCounter;
        const double Z = Hero.GetActorLocation().Z;
        const bool bNow = Move->IsMovingOnGround() && Move->CurrentFloor.IsWalkableFloor(), bSame = bNext && Whose.Get() == &Hero;
        // Beside a car there may be a post under his capsule, higher than any kerb. Off that the picture goes no faster than it does off a kerb.
        const float Was = bSame ? Left : 0.f;
        double Sinks = 0.;
        const bool bEases = bSame && bGround && bNow && GFootPut.Get() == &Hero;
        if (!bSame) Left = Rate = 0.f;
        else if (bGround && bNow && Dt < .2f)
        {
            const FVector V = Hero.GetVelocity(), N = Move->CurrentFloor.HitResult.ImpactNormal;
            const double Climb = N.Z > .3 ? -(V.X * N.X + V.Y * N.Y) / N.Z * Dt : 0., Jump = Z - LastZ;        // what a slope does is no step
            if (FMath::Abs(Jump) < 45.) Sinks = Jump - Climb;
            if (FMath::Abs(Jump - Climb) > 2.5 && FMath::Abs(Jump) < 45.) Left = FMath::Clamp(Left - float(Jump), -45.f, 45.f);
        }
        FMath::CriticallyDampedSmoothing(Left, Rate, 0.f, 0.f, FMath::Clamp(Dt, 0.f, .1f), .13f);
        if (bEases && Sinks + Left - Was < -FootEases * Dt)
        {
            Left = Was - float(Sinks) - FootEases * Dt;
            Rate = FMath::Max(Rate, -FootEases);
        }
        if (FMath::Abs(Left) < .02f && FMath::Abs(Rate) < .5f) Left = Rate = 0.f;
        if (bEases && Left == 0.f && FVector::DistSquared2D(Hero.GetActorLocation(), GFootPutAt) > FMath::Square(200.)) GFootPut.Reset();
        Whose = &Hero;
        LastZ = Z;
        bGround = bNow;
    }
    Eye.Z += Left;
}
