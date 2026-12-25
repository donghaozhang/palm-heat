#pragma once

#include "CoreMinimal.h"
#include "PalmFace.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmGaze.generated.h"

class ACharacter;
class AGulfCharacter;
class APalmPed;
class APalmVehicle;
class USkeletalMesh;
class USkinnedMeshComponent;

// Eyes that are alive. The few people who are near the lens look at something: at who speaks to them, at a bang, at a car that races by, at somebody who walks past, and
// at nothing much in between. The eyes jump there in a twentieth of a second, and the head comes after them, half a beat late and not all the way. They blink every few
// seconds, and mostly when they look far aside. The upper lid goes with the eye up and down.
// Who says something moves his lips and jaw. Long hair stays behind when the head goes, and swings past it when it stops.
// The player at the wheel looks into the bend before the car is there, and now and then into a mirror.
// And the rest of the face shows how he feels (FPalmExpression).
// The figures have no bones for any of it. Eyes, lids and jaw move in their paints (UPalmSkin::Near), by two dozen numbers a body that are written here once a frame; nobody's paint is touched for it.
//   palm.Gaze 0     nobody is near: eyes, lids and heads as before
UCLASS()
class GULFPROTOTYPE_API UPalmGaze : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override;

    /** The two look each other in the face for so long. */
    static void Talk(ACharacter* One, ACharacter* Other, float Seconds);
    /** He says something for so long: his mouth moves. */
    static void Say(ACharacter* Who, float Seconds);
    /** Whom he means when he speaks up: who stands where he looks, sooner than who is a step nearer behind his back. Nobody when nobody is near, or this is off. */
    static APalmPed* Meant(const AGulfCharacter& Hero, float Within);

    FString Status() const;

private:
    enum class EAt : uint8 { Nothing, Talk, Bang, Car, Somebody, Num };

    struct FEyes
    {
        TWeakObjectPtr<ACharacter> Who;
        TWeakObjectPtr<USkinnedMeshComponent> Part;         // the figure one sees
        TWeakObjectPtr<USkinnedMeshComponent> Leader;       // the one that moves it
        TWeakObjectPtr<const APalmVehicle> Car;             // the one he sits in: then his body has no pose to ask, and we turn its neck ourselves
        TWeakObjectPtr<const USkeletalMesh> Figure;
        FMatrix Rest = FMatrix::Identity;                   // of the head, from the pose the figure was made in
        FVector Middle = FVector::ZeroVector;               // between the eyes, in that pose
        int32 Head = INDEX_NONE;                            // the bone, of the leader
        int32 Has = 0;                                      // what UPalmSkin::Near could give him
        bool bLeaves = false;
        double Unseen = 0.;                                 // since when he is out of the picture; 0: he is in it

        EAt At = EAt::Nothing;
        TWeakObjectPtr<const AActor> Target;
        FVector There = FVector::ZeroVector;
        double Until = 0., Since = 0.;                      // of this look
        double NextCar = 0., NextFolk = 0., Heard = 0.;
        float Aside = 0.f, Up = 0.f;                        // when it is nothing much: degrees from straight ahead
        float Yaw = 0.f, Pitch = 0.f;                       // of the eyes in the head, as they are; radians, to his left and up
        float FromYaw = 0.f, FromPitch = 0.f, Jump = 1.f, JumpFor = .05f;       // 1: no jump goes on
        float DartYaw = 0.f, DartPitch = 0.f;
        double NextDart = 0.;
        float HeadYaw = 0.f, HeadPitch = 0.f, HeadYawBy = 0.f, HeadPitchBy = 0.f;       // our share of the head, degrees, and how fast it changes
        float Told = 0.f, ToldPitch = 0.f, Lead = 0.f, LeadPitch = 0.f;     // what the others do with his head, and how far it still has to go
        double NextBlink = 0.;
        float Blink = -1.f;                                 // seconds since it began, below 0 there is none
        float Gone = 0.f;                                   // 0 alive, 1 the eyes are shut for good
        float Open = 0.f, OpenBy = 0.f, OpenTo = 0.f;       // the jaw, radians
        double NextSound = 0.;
        FPalmExpression Face;
        float Puff = 0.f;                                   // 0 rested, 1 out of breath
        double Wrote = 0.;                                  // when the log heard of his face
        bool bFace = false, bWoman = false;                 // bFace: his paints have been told what he shows
        FVector Root = FVector::ZeroVector, RootBy = FVector::ZeroVector;       // where the hair hangs, and how fast that goes
        FVector Toss = FVector::ZeroVector, TossBy = FVector::ZeroVector;       // how far its ends are from there
        bool bRoot = false;

        // At the wheel.
        int32 Neck[3] = {INDEX_NONE, INDEX_NONE, INDEX_NONE};
        FQuat Held[3] = {FQuat::Identity, FQuat::Identity, FQuat::Identity};       // each bone as the others want it,
        FQuat Put[3] = {FQuat::Identity, FQuat::Identity, FQuat::Identity};        // as we left it,
        FQuat Home[3] = {FQuat::Identity, FQuat::Identity, FQuat::Identity};       // and as it is when nobody wants anything
        double Shared = 0.;                                 // when somebody else moved them last
        float Own = 0.f;                                    // how much of the turn is ours to give, 0 while others move him
        bool bHome = false;
        float CarYaw = 0.f, Bend = 0.f;                     // which way the car goes round, degrees a second to the right
        double NextMirror = 0.;
    };
    struct FPair { TWeakObjectPtr<ACharacter> One, Other; double Until = 0.; };
    struct FSays { TWeakObjectPtr<ACharacter> Who; double Until = 0.; };

    void Choose(const FVector& Eye, const FRotator& Way, float Fov, double Now, bool bCut);
    bool Meet(USkinnedMeshComponent& Part);
    void Leave(FEyes& Each);
    void Think(FEyes& Each, const FVector& Face, float Heading, double Now);
    bool Live(FEyes& Each, double Now, float Dt);
    void Nod(FEyes& Each, double Now, float Dt);
    void Show(FEyes& Each, bool bAlive, bool bSays, float Far, double Now, float Dt);

    TArray<FEyes> Near;
    TWeakObjectPtr<USkinnedMeshComponent> Seat;     // whose neck was last at rest as SeatHome says: he may get another figure while he sits there with his head turned
    FQuat SeatHome[3] = {FQuat::Identity, FQuat::Identity, FQuat::Identity};
    TArray<FPair> Talks;
    TArray<FSays> Says;
    FVector LastEye = FVector::ZeroVector, LensBy = FVector::ZeroVector;       // and how fast the lens goes
    FVector Bang = FVector::ZeroVector;
    double BangAt = -1.e6;
    double NextChoice = 0.;
    uint32 Seen = 0;
    int32 Met = 0, Blinks = 0, Said = 0, Mirrors = 0, Looks[int32(EAt::Num)] = {};
    double Spent = 0., Worst = 0.;
    uint64 Frames = 0;
    float Puff = 0.f;                               // the player's: he may have run before the lens comes near
    FPalmJolt Jolt;                                 // and he may have crashed
    uint64 FaceCycles = 0;
    int32 FaceSteps = 0, Miens[int32(EPalmMien::Num)] = {};
    bool bSaid = false;
    int32 Waits = 0;
};
