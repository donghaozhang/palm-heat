#include "PalmDriverFit.h"

#include "Components/PoseableMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "HAL/IConsoleManager.h"
#include "ReferenceSkeleton.h"

// By how much the hips go forward and up from the place in the table of seats, how far the trunk leans back, how far the knees go apart, and the steering wheel: its middle and its size, in the space
// of the car.
struct FPalmDriverPlace
{
    const TCHAR* Body;
    float Fore, Up, Lean, Knees;
    FVector Wheel;
    float Size;
    // The three stitched rims have different horn pads and thumb ledges.
    float GripBack = 0.f;
};

namespace
{
#if !UE_BUILD_SHIPPING
TAutoConsoleVariable<int32> CVarTraceGrip(TEXT("palm.DriverFit.Trace"), 0,
    TEXT("Log the solved electric steering pose for inspection in car coordinates. Off by default."));
#endif
TAutoConsoleVariable<int32> CVarDriverFit(TEXT("palm.DriverFit"), 1,
    TEXT("1: whoever drives sits against the back of the seat, under the roof and with his hands round the wheel, as each body needs it. 0: straight arms and flat hands, as before."));

// Measured with him in the cars: his back lies on the seat, his cap is clear of the roof, his elbows and knees are clear of the door and his thighs of the rim, and his arms reach the top of it.
const FPalmDriverPlace DriverPlaces[] = {
    {TEXT("old:Cybertruck"), 0.f, 0.f, 12.0f, .24f, FVector(60, -43, 115), 0.90909f, 5.49f},
    {TEXT("old:SU7"), 0.f, 0.f, 19.0f, .24f, FVector(47, -40, 89.5), 0.86124f, 5.49f},
    {TEXT("old:ModelS"), 0.f, 0.f, 20.0f, .24f, FVector(46, -39, 88), 0.87560f, 5.67f},
    {TEXT("old:Calima"), 0.f, 0.f, 25.f, .205f, FVector(76.76, -.04, 67.58), .74f},
    {TEXT("pack:Sedan"), 0.f, -3.5f, 16.f, .28f, FVector(40.15, -35.64, 94.24), 1.f},
    {TEXT("pack:Muscle"), 7.f, -5.f, 26.f, .18f, FVector(21.29, -34.6, 83.4), .9259f},
    {TEXT("pack:Pickup"), -3.f, -2.5f, 10.f, .2f, FVector(56.59, -40.33, 127.08), 1.0135f},
    {TEXT("pack:SUV"), -3.f, -2.5f, 10.f, .2f, FVector(34.79, -40.33, 127.08), 1.0135f},
    {TEXT("pack:Hatchback"), 1.f, -5.f, 14.f, .28f, FVector(29.58, -35.64, 90.2), 1.f},
};

// The lean is shared out along the spine, and the neck takes some of it back.
struct FPalmSpineShare { const TCHAR* Bone; float Share; };
const FPalmSpineShare SpineShares[] = {{TEXT("spine_01"), .55f}, {TEXT("spine_02"), .25f}, {TEXT("spine_03"), .2f}, {TEXT("spine_05"), -.1f}, {TEXT("neck_01"), -.3f}};

const FVector WheelFaces(-.9072, 0., .4208), WheelUp(.4208, 0., .9072);        // towards him, and to its own top
constexpr double RimOut = 20.9, HandsAt = 78., HandsGo = 55.;       // cm from the middle to the rim; degrees from the top to a hand; degrees a hand goes along before the rim slips through it

const FPalmDriverPlace* PlaceIn(const FString& Body)
{
    for (const FPalmDriverPlace& Each : DriverPlaces) if (Body == Each.Body) return &Each;
    return nullptr;
}

/** A bone in the space of the body. The functions of the component copy the whole pose for each question. */
FTransform BoneIn(const FReferenceSkeleton& Ref, const TArray<FTransform>& Local, int32 Bone)
{
    FTransform At = Local[Bone];
    for (int32 I = Ref.GetParentIndex(Bone); I != INDEX_NONE; I = Ref.GetParentIndex(I)) At = At * Local[I];
    return At;
}

FQuat HandFrame(const FVector& Along, const FVector& Palm) { return FRotationMatrix::MakeFromXZ(Along, Palm).ToQuat(); }
}

bool FPalmDriverFit::On() { return CVarDriverFit.GetValueOnGameThread() != 0; }

bool FPalmDriverFit::Seat(UPoseableMeshComponent& Rider, const FString& Body, double& Knees)
{
    const FPalmDriverPlace* const Place = On() ? PlaceIn(Body) : nullptr;
    const USkinnedAsset* const Asset = Rider.GetSkinnedAsset();
    if (!Place || !Asset) return false;
    const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
    const TArray<FTransform>& Rest = Ref.GetRefBonePose();
    TArray<FTransform>& Local = Rider.BoneSpaceTransforms;
    const int32 Head = Ref.FindBoneIndex(TEXT("head"));
    if (Head == INDEX_NONE || Ref.FindBoneIndex(TEXT("spine_01")) == INDEX_NONE || Local.Num() != Rest.Num()) return false;

    // So far he is bent in the waist alone, like a hinge.
    float Taken = 0.f;
    Local[Head] = Rest[Head];
    for (const FPalmSpineShare& Each : SpineShares)
        if (const int32 Bone = Ref.FindBoneIndex(Each.Bone); Bone != INDEX_NONE) Local[Bone] = Rest[Bone];
    const auto Tilt = [&](int32 Bone, float Degrees)
    {
        const int32 Parent = Ref.GetParentIndex(Bone);
        const FQuat Under = Parent == INDEX_NONE ? FQuat::Identity : BoneIn(Ref, Local, Parent).GetRotation();
        Local[Bone].SetRotation((Under.Inverse() * FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Degrees)) * Under * Local[Bone].GetRotation()).GetNormalized());
    };
    for (const FPalmSpineShare& Each : SpineShares)
        if (const int32 Bone = Ref.FindBoneIndex(Each.Bone); Bone != INDEX_NONE)
        {
            Tilt(Bone, Place->Lean * Each.Share);
            Taken += Place->Lean * Each.Share;
        }
    Tilt(Head, -Taken);
    Rider.SetRelativeLocation(Rider.GetRelativeLocation() + FVector(Place->Fore, 0., Place->Up));
    Knees = Place->Knees;
    Rider.MarkRefreshTransformDirty();
    static uint32 Told = 0;         // one line for each body
    if (const uint32 Bit = 1u << (Place - DriverPlaces); !(Told & Bit))
    {
        Told |= Bit;
        UE_LOG(LogTemp, Display, TEXT("PALM_DRIVERFIT body=%s fore=%.1f up=%.1f lean=%.1f knees=%.2f"), Place->Body, Place->Fore, Place->Up, Place->Lean, Place->Knees);
    }
    return true;
}

void FPalmDriverFit::Steer(UPoseableMeshComponent& Rider, const FString& Body, float Angle)
{
    const FPalmDriverPlace* const Place = PlaceIn(Body);
    const USkinnedAsset* const Asset = Rider.GetSkinnedAsset();
    if (!Place || !Asset) return;
    const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
    const TArray<FTransform>& Rest = Ref.GetRefBonePose();
    TArray<FTransform>& Local = Rider.BoneSpaceTransforms;
    if (Local.Num() != Rest.Num()) return;

    struct FArm { FName Upper, Lower, Hand, Index, Middle, Pinky, Twists[2], Fingers[4][3]; };
    static const FArm Arms[2] = {
        {TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("index_01_l"), TEXT("middle_01_l"), TEXT("pinky_01_l"), {TEXT("lowerarm_twist_01_l"), TEXT("lowerarm_twist_02_l")},
            {{TEXT("index_01_l"), TEXT("index_02_l"), TEXT("index_03_l")}, {TEXT("middle_01_l"), TEXT("middle_02_l"), TEXT("middle_03_l")}, {TEXT("ring_01_l"), TEXT("ring_02_l"), TEXT("ring_03_l")},
             {TEXT("pinky_01_l"), TEXT("pinky_02_l"), TEXT("pinky_03_l")}}},
        {TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("index_01_r"), TEXT("middle_01_r"), TEXT("pinky_01_r"), {TEXT("lowerarm_twist_01_r"), TEXT("lowerarm_twist_02_r")},
            {{TEXT("index_01_r"), TEXT("index_02_r"), TEXT("index_03_r")}, {TEXT("middle_01_r"), TEXT("middle_02_r"), TEXT("middle_03_r")}, {TEXT("ring_01_r"), TEXT("ring_02_r"), TEXT("ring_03_r")},
             {TEXT("pinky_01_r"), TEXT("pinky_02_r"), TEXT("pinky_03_r")}}}};
    const FTransform Root = Rider.GetRelativeTransform();
    // Electric cars have a short steering rack. Hold the very same point
    // on the rotating, non-circular rim, including its offset from the shaft.
    const bool bCoupled = Place->GripBack > 0.f;
    const FVector Shaft = bCoupled ? FVector(.9238795325, 0., -.3826834324) : -WheelFaces;
    const FVector Top = bCoupled ? FVector(.3826834324, 0., .9238795325) : WheelUp;
    const double Go = FMath::DegreesToRadians(HandsGo);
    const double Along = bCoupled ? double(Angle) : Go * FMath::Tanh(Angle / Go);
    const FVector Padding = bCoupled ? FQuat(Shaft, -Along).RotateVector(FVector(Place->GripBack, 0., 0.)) : FVector::ZeroVector;
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FArm& N = Arms[Side];
        const int32 Upper = Ref.FindBoneIndex(N.Upper), Lower = Ref.FindBoneIndex(N.Lower), Hand = Ref.FindBoneIndex(N.Hand), Index = Ref.FindBoneIndex(N.Index), Middle = Ref.FindBoneIndex(N.Middle), Pinky = Ref.FindBoneIndex(N.Pinky);
        if (Upper == INDEX_NONE || Lower == INDEX_NONE || Hand == INDEX_NONE || Index == INDEX_NONE || Middle == INDEX_NONE || Pinky == INDEX_NONE || Ref.GetParentIndex(Lower) != Upper || Ref.GetParentIndex(Hand) != Lower) continue;
        const double Out = Side ? 1. : -1., At = Out * FMath::DegreesToRadians(HandsAt) + Along;
        // The rim where he holds it: away from the middle, and along it towards the top.
        const FVector Away = Top * FMath::Cos(At) + FVector::YAxisVector * FMath::Sin(At), Upward = (Top * FMath::Sin(At) - FVector::YAxisVector * FMath::Cos(At)) * Out;
        const FVector Fingers = (Shaft * .88 + Upward * .4 - Away * .06).GetSafeNormal(), Palm = FVector::VectorPlaneProject(-Away, Fingers).GetSafeNormal();

        // His hand as it is at rest: which way it is long, and which way the palm looks.
        const FTransform RestHand = BoneIn(Ref, Rest, Hand);
        const FVector Wrist = RestHand.GetLocation(), First = BoneIn(Ref, Rest, Index).GetLocation(), Last = BoneIn(Ref, Rest, Pinky).GetLocation();
        const FVector Long = ((First + Last) * .5 - Wrist).GetSafeNormal();
        FVector Inner = FVector::CrossProduct(First - Wrist, Last - Wrist).GetSafeNormal();
        if (Inner.Z > 0.) Inner = -Inner;
        const double Reach = FVector::Distance(BoneIn(Ref, Rest, Middle).GetLocation(), Wrist);

        const FVector Goal = Root.InverseTransformPosition(Place->Wheel - Padding + Away * RimOut * Place->Size - Fingers * Reach * .9 - Palm * 3.2);
        const FVector Pole = Root.InverseTransformVectorNoScale(FVector(-.25, .55 * Out, -1.));
        const int32 Shoulder = Ref.GetParentIndex(Upper);
        FTransform Under = Shoulder == INDEX_NONE ? FTransform::Identity : BoneIn(Ref, Local, Shoulder);
        if (bCoupled && Shoulder != INDEX_NONE &&
            Ref.GetBoneName(Shoulder) == (Side ? TEXT("clavicle_r") : TEXT("clavicle_l")))
        {
            const int32 Chest = Ref.GetParentIndex(Shoulder);
            if (Chest != INDEX_NONE)
            {
                // Reset the clavicle against the animated torso every frame.
                // Swing it only as far as needed to keep a bend at the elbow.
                // The two circles share the joint at the shoulder socket.
                const FTransform Torso = BoneIn(Ref, Local, Chest);
                Under = Rest[Shoulder] * Torso;
                const FVector Stem = Under.GetLocation();
                const FVector Arm = (Rest[Upper] * Under).GetLocation() - Stem, Aim = Goal - Stem;
                const double R = Arm.Size(), D = Aim.Size();
                const double Span = Rest[Lower].GetLocation().Size() + Rest[Hand].GetLocation().Size() - 2.;
                const FVector Axis = FVector::CrossProduct(Arm, Aim).GetSafeNormal();
                if (R > .1 && D > .1 && Span > 1. && !Axis.IsNearlyZero())
                {
                    const double Start = FMath::Acos(FMath::Clamp(FVector::DotProduct(Arm, Aim) / (R * D), -1., 1.));
                    const double End = FMath::Acos(FMath::Clamp((R * R + D * D - Span * Span) / (2. * R * D), -1., 1.));
                    const double Arc = FMath::Clamp(Start - End, 0., FMath::DegreesToRadians(36.));
                    Under.SetRotation((FQuat(Axis, Arc) * Under.GetRotation()).GetNormalized());
                }
                Local[Shoulder] = Under.GetRelativeTransform(Torso);
            }
        }
        FTransform A = Rest[Upper] * Under, B = Rest[Lower] * A;
        const FVector Joint = A.GetLocation(), Elbow = B.GetLocation(), Tip = (Rest[Hand] * B).GetLocation();
        const double Femur = FVector::Distance(Joint, Elbow), Shin = FVector::Distance(Elbow, Tip);
        if (Femur < 1. || Shin < 1.) continue;
        const FVector To = (Goal - Joint).GetSafeNormal();
        const double Length = FMath::Clamp(FVector::Distance(Goal, Joint), FMath::Abs(Femur - Shin) + .01, Femur + Shin - .01), Part = (Femur * Femur + Length * Length - Shin * Shin) / (2. * Length);
        const FVector Bend = Joint + To * Part + FVector::VectorPlaneProject(Pole, To).GetSafeNormal() * FMath::Sqrt(FMath::Max(0., Femur * Femur - Part * Part));
        A.SetRotation((FQuat::FindBetweenNormals((Elbow - Joint).GetSafeNormal(), (Bend - Joint).GetSafeNormal()) * A.GetRotation()).GetNormalized());
        B = Rest[Lower] * A;
        const FVector Knee = B.GetLocation();
        B.SetRotation((FQuat::FindBetweenNormals(((Rest[Hand] * B).GetLocation() - Knee).GetSafeNormal(), (Joint + To * Length - Knee).GetSafeNormal()) * B.GetRotation()).GetNormalized());
        FTransform C = Rest[Hand] * B;
        C.SetRotation((HandFrame(Root.InverseTransformVectorNoScale(Fingers), Root.InverseTransformVectorNoScale(Palm)) * HandFrame(Long, Inner).Inverse() * RestHand.GetRotation()).GetNormalized());
        Local[Upper] = A.GetRelativeTransform(Under);
        Local[Lower] = B.GetRelativeTransform(A);
        Local[Hand] = C.GetRelativeTransform(B);

#if !UE_BUILD_SHIPPING
        if (bCoupled && CVarTraceGrip.GetValueOnGameThread() > 0)
        {
            // The solved wrist may miss the desired point when a limb
            // runs out of travel. Report the real pose in the rim's frame.
            const FVector Arm = (B.GetLocation() - Joint).GetSafeNormal();
            const FVector Forearm = (C.GetLocation() - B.GetLocation()).GetSafeNormal();
            const double Flex = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Arm | Forearm, -1., 1.)));
            const FQuat ToRim(Shaft, Along);
            const FVector Point = ToRim.RotateVector(Root.TransformPosition(C.GetLocation()) - Place->Wheel);
            const FQuat Q = (ToRim * Root.GetRotation() * C.GetRotation()).GetNormalized();
            UE_LOG(LogTemp, Display, TEXT("PALM_GRIP body=%s side=%d turn=%.6f error=%.6f bend=%.3f wrist=%.5f,%.5f,%.5f rot=%.6f,%.6f,%.6f,%.6f"),
                *Body, Side, Along, FVector::Distance(C.GetLocation(), Goal), Flex,
                Point.X, Point.Y, Point.Z, Q.X, Q.Y, Q.Z, Q.W);
        }
#endif

        // The sleeve goes along with the hand, most of it near the wrist.
        const FQuat Rolled = Local[Hand].GetRotation() * Rest[Hand].GetRotation().Inverse();
        const FVector Bone = Rest[Hand].GetLocation().GetSafeNormal();
        const double Roll = FMath::UnwindRadians(Rolled.GetTwistAngle(Bone));
        for (int32 T = 0; T < 2; ++T)
            if (const int32 Twist = Ref.FindBoneIndex(N.Twists[T]); Twist != INDEX_NONE && Ref.GetParentIndex(Twist) == Lower)
            {
                const double Share = FMath::Clamp(FVector::DotProduct(Rest[Twist].GetLocation(), Bone) / Shin, 0., 1.);
                Local[Twist].SetRotation((FQuat(Bone, Roll * Share) * Rest[Twist].GetRotation()).GetNormalized());
            }

        // The fingers go round the rim once and stay there.
        if (!Local[Index].GetRotation().Equals(Rest[Index].GetRotation(), 1.e-3)) continue;
        const FVector Hinge = FVector::CrossProduct(Long, Inner).GetSafeNormal();
        static const double Curls[3] = {46., 74., 48.};
        for (int32 F = 0; F < 4; ++F)
            for (int32 K = 0; K < 3; ++K)
            {
                const int32 Finger = Ref.FindBoneIndex(N.Fingers[F][K]);
                if (Finger == INDEX_NONE) break;
                const FVector Axis = BoneIn(Ref, Rest, Finger).GetRotation().UnrotateVector(Hinge);
                Local[Finger].SetRotation((Rest[Finger].GetRotation() * FQuat(Axis, FMath::DegreesToRadians(Curls[K] + (F > 1 && K == 0 ? 6. : 0.)))).GetNormalized());
            }
    }
    Rider.RefreshBoneTransforms();
}
