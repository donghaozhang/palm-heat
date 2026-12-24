#pragma once

#include "CoreMinimal.h"
#include "PalmPose.h"
#include "PalmProp.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "PalmLife.generated.h"

class ACameraActor;
class APalmPed;
class APalmPopulation;
class ULevel;
class UStaticMeshComponent;
struct FStreamableHandle;

// What people do with their evening: they sit at the tables of the cafes and on the benches, talk, drink and read; two waiters carry trays; the musicians play;
// who stops on his way reads the paper, takes a picture or folds his arms; some walk with a cup or an ice cream. A bang, and they are up and away.
// It finds the chairs of the map by itself. Nobody appears or disappears before the player's eyes: who is seen walks to his chair.
// palm.Life 0 leaves the street as it was without it.
UCLASS()
class GULFPROTOTYPE_API UPalmLife : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmLife, STATGROUP_Tickables); }
    static UPalmLife* Of(const UWorld* World) { return World ? World->GetSubsystem<UPalmLife>() : nullptr; }

    void Report();
    /** For films: a camera before the nearest who do that (cafe, bench, read, guitar, coffee, stand, tray); makes some sit down when nobody does. Else it goes away. */
    void Film(const FString& What);

private:
    enum class EStage : uint8 { Comes, Sinks, Sits, Rises };
    struct FSeat
    {
        TWeakObjectPtr<UStaticMeshComponent> Of;
        FVector At = FVector::ZeroVector;       // the middle of the seat; once looked at, the floor under it
        float Yaw = 0.f;                        // where he looks who sits there
        float Height = 0.f, TableZ = 0.f;       // above that floor
        uint8 Known = 0;                        // 0 not looked at, 1 good, 2 no use
        bool bBench = false, bTaken = false;
    };
    struct FMan
    {
        TWeakObjectPtr<APalmPed> Ped;
        FPalmHeld Held;
        EPalmPose Pose = EPalmPose::None;       // while he does not sit
        EPalmProp Carries = EPalmProp::None;    // on his way
        EPalmPose Shown = EPalmPose::None;
        double ShownAt = 0., NotBefore = 0.;    // no chair before that
        uint32 Hash = 0;
        float Seed = 0.f, Scale = 1.f;
        int32 Leg = -1;
        bool bServes = false, bGuest = false, bAtOnce = false;
    };
    struct FGuest
    {
        TWeakObjectPtr<APalmPed> Ped;
        int32 Seat = INDEX_NONE;
        EStage Stage = EStage::Sits;
        EPalmPose Pose = EPalmPose::Sit;
        FVector From = FVector::ZeroVector, To = FVector::ZeroVector;
        float YawFrom = 0.f, YawTo = 0.f;
        double Since = 0., Until = 0.;
    };

    UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Kept;     // the shapes and paints of the shop
    FPalmPropShop Shop;
    TArray<TWeakObjectPtr<ULevel>> Levels;                      // not looked through yet
    TSet<TObjectKey<UStaticMeshComponent>> Knows;               // a level that goes and comes again brings the same chairs
    TArray<FSeat> Seats;
    TArray<FMan> Men;
    TArray<FGuest> Guests;
    TSharedPtr<FStreamableHandle> Looks;                        // of the next one to be invited
    TWeakObjectPtr<APalmPopulation> People;
    TWeakObjectPtr<ACameraActor> Camera;
    TWeakObjectPtr<APalmPed> Subject;
    TArray<TWeakObjectPtr<APalmPed>> Down;                      // on the ground when their measure was to change: once they are up
    FVector FilmAt = FVector::ZeroVector;
    FDelegateHandle LevelAdded;
    FVector Eyes = FVector::ZeroVector;
    double NextThought = 0., NextSeat = 0., NextWord = 0., NextGuest = 0., FilmBegan = 0.;
    int32 ActorAt = 0, Quarter = 0, Turn = 0, Invited = 0, Waiters = 0, NoRoom = 0;
    bool bAwake = false, bSeatsSaid = false, bShopTried = false, bHeights = false;
    uint64 Cycles = 0, MostCycles = 0;
    int32 Frames = 0;

    void LookForSeats(double Seconds);
    void AddSeat(UStaticMeshComponent& Part, const FTransform& Where, int32 Kind);
    bool Check(FSeat& Seat) const;
    bool Stands(const FSeat& Seat) const;
    int32 Mates(int32 Seat) const;
    int32 BestSeat(const FVector& At, const FVector& Ahead, double Least, double Most, const TArray<int32, TInlineAllocator<16>>& Not, int32 Bench = INDEX_NONE) const;     // Least from At, Most from Ahead. Bench: 1 only benches, 0 only chairs
    bool FreeSpot(const FSeat& Seat, const APalmPed& For, FVector& Out) const;

    FMan* ManOf(const APalmPed* Ped);
    FGuest* GuestOf(const APalmPed* Ped);
    FMan& Meet(APalmPed& Ped, bool bGuest);
    void MeetAll();
    void Measure(FMan& Man);
    void Mend();
    void Alone(double Now);
    void Fill(const FVector& At, const FVector& Ahead, bool bCovered, double Now);
    bool Invite(const FVector& At, const FVector& Ahead, bool bCovered, double Now);
    void Put(APalmPed& Ped, int32 Seat, double Now);
    void Sit(FGuest& Guest, double Now);
    void Hold(APalmPed& Ped);
    void Free(APalmPed& Ped, bool bMoves);
    void Settle(APalmPed& Ped) const;
    void Drop(const APalmPed& Ped);
    void Thin(int32 Want);
    void Keep(double Now);
    void Talk(double Now);
    void Show(double Now, bool bPoses);
    void Leave();
    void Roll(double Now, float DeltaSeconds);
};
