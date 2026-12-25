#pragma once

#include "CoreMinimal.h"
#include "PalmGetUp.h"
#include "PalmStaggerPose.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmStagger.generated.h"

class AActor;
class ACharacter;
class AController;
class UDamageType;
class UPrimitiveComponent;
class USkeletalMeshComponent;
struct FDamageEvent;

enum class EPalmHurt : uint8 { Punch, Shot, Car, Blast, Dazed };

/** What a blow does to somebody who stands: he gives where it lands and the way it goes, throws his arms out, takes a step or two, stands again. Too hard a one, or one too many, and he falls that way,
    hands first, and gets up. palm.Stagger 0: nothing of it, as before. palm.Stagger.Falls 0: nobody falls who lives. */
namespace PalmStagger
{
    bool IsOn();
    /** Whoever lives gets up where he fell, also while one looks. */
    bool Falls();
    /** One blow. Point: where it lands, in the world. Impulse: which way and how hard, cm/s for the whole of him: 60 a shove, 120 a good punch, 260 and more takes him off his feet.
        For anybody and at any time: who is dead, limp, in a car or in the water does not answer. True: he staggers. */
    bool Hit(AActor* Who, const FVector& Point, const FVector& Impulse, AActor* By = nullptr, EPalmHurt Kind = EPalmHurt::Punch);
    /** The same out of a damage event, for one who has outlived it. Event may be null: then the last one that touched him is asked. */
    bool Hurt(ACharacter& Who, float Applied, const FDamageEvent* Event, AActor* Causer);
    /** He has enough to do with his feet: he walks nowhere now. */
    bool Holds(const ACharacter& Who);
    /** He lies there or is on his way down or up, alive. */
    bool IsDown(const ACharacter& Who);
    /** Out of a limp body he gets up from: the way he lies there, on to his feet. Lay: where each of his bones is, in the world. */
    bool GetUp(ACharacter& Who, TArray<FTransform>&& Lay, bool bFaceUp, float Hurry);
    /** So badly he stands: 0 firmly, at 1 he goes down. */
    float Unsteady(const ACharacter& Who);
    /** He falls, or gets into a car: at once. */
    void Rest(const ACharacter& Who);
}

UCLASS()
class UPalmStaggerWorld : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    struct FOne;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual void Deinitialize() override;
    static UPalmStaggerWorld* Of(const UObject* Any);

    bool Hit(ACharacter& Who, const FVector& Point, const FVector& Impulse, AActor* By, EPalmHurt Kind);
    bool Hurt(ACharacter& Who, float Applied, const FDamageEvent* Event, AActor* Causer);
    const FOne* Have(const ACharacter& Who) const;
    bool GetUp(ACharacter& Who, TArray<FTransform>&& Lay, bool bFaceUp, float Hurry);
    void Drop(const ACharacter& Who);
    /** For palm.Stagger.Try. */
    void Try(const TArray<FString>& Args);

    UFUNCTION() void OnPoint(AActor* Damaged, float Damage, AController* Source, FVector At, UPrimitiveComponent* Part, FName Bone, FVector From, const UDamageType* Type, AActor* Causer);
    UFUNCTION() void OnRadial(AActor* Damaged, float Damage, const UDamageType* Type, FVector Origin, const FHitResult& Hit, AController* Source, AActor* Causer);

private:
    TArray<TSharedPtr<FOne>> All;
    TMap<TWeakObjectPtr<const UObject>, TSharedPtr<const FPalmLimbs>> Limbs;
    // What the last event said of a blow at the player: his own answer to it hears only how much and from whom.
    struct { uint64 Frame = 0; FVector At = FVector::ZeroVector, Way = FVector::ZeroVector; bool bBlast = false; } Last;
    TWeakObjectPtr<ACharacter> Watched;
    EPalmHurt Says = EPalmHurt::Shot;
    bool bSays = false;
    int32 Punches = 0;
    // The crash he sat through, as his car felt it: the side it came from, and how often he still reels from it.
    struct { FVector Way = FVector::ZeroVector; TWeakObjectPtr<const AActor> Car; double At = -100., Next = 0.; int32 Left = 0; } Shock;
    uint32 Heard = 0;
    double Rose = -100.;        // the player stood on his feet again then, after his last fall

    TSharedPtr<const FPalmLimbs> LimbsOf(const USkeletalMeshComponent& Mesh);
    FOne* Find(const ACharacter& Who) const;
    FOne* Take(ACharacter& Who);
    bool Down(ACharacter& Who, FOne& One, const FVector& Way, float Speed, EPalmHurt Kind);
    /** One frame of a fall. False: he is on his feet again. */
    bool Lie(ACharacter& Who, FOne& One, float Dt);
    void Let(FOne& One);
    void Shaken(APawn* Pawn, double Now);
    static void Posed(FOne& One);
};
