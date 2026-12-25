#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmGaze.generated.h"

class ACharacter;
class USkeletalMesh;
class USkeletalMeshComponent;

// Eyes that are alive. The few people who are near the lens look at something: at who speaks to them, at a bang, at a car that races by, at somebody who walks past, and
// at nothing much in between. The eyes jump there in a twentieth of a second, and the head comes after them, half a beat late and not all the way. They blink every few
// seconds, and mostly when they look far aside. The upper lid goes with the eye up and down.
// Who says something moves his lips and jaw. Long hair stays behind when the head goes, and swings past it when it stops.
// The figures have no bones for any of it. Eyes, lids and jaw move in their paints (UPalmSkin::Near), by a dozen numbers a body that are written here once a frame; nobody's paint is touched for it.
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

    FString Status() const;

private:
    enum class EAt : uint8 { Nothing, Talk, Bang, Car, Somebody, Num };

    struct FEyes
    {
        TWeakObjectPtr<ACharacter> Who;
        TWeakObjectPtr<USkeletalMeshComponent> Part;        // the figure one sees
        TWeakObjectPtr<USkeletalMeshComponent> Leader;      // the one that moves it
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
        FVector Root = FVector::ZeroVector, RootBy = FVector::ZeroVector;       // where the hair hangs, and how fast that goes
        FVector Toss = FVector::ZeroVector, TossBy = FVector::ZeroVector;       // how far its ends are from there
        bool bRoot = false;
    };
    struct FPair { TWeakObjectPtr<ACharacter> One, Other; double Until = 0.; };
    struct FSays { TWeakObjectPtr<ACharacter> Who; double Until = 0.; };

    void Choose(const FVector& Eye, const FRotator& Way, float Fov, double Now, bool bCut);
    bool Meet(USkeletalMeshComponent& Part);
    void Leave(FEyes& Each);
    void Think(FEyes& Each, double Now);
    bool Live(FEyes& Each, double Now, float Dt);

    TArray<FEyes> Near;
    TArray<FPair> Talks;
    TArray<FSays> Says;
    FVector LastEye = FVector::ZeroVector;
    FVector Bang = FVector::ZeroVector;
    double BangAt = -1.e6;
    double NextChoice = 0.;
    uint32 Seen = 0;
    int32 Met = 0, Blinks = 0, Said = 0, Looks[int32(EAt::Num)] = {};
    double Spent = 0., Worst = 0.;
    uint64 Frames = 0;
    bool bSaid = false;
    int32 Waits = 0;
};
