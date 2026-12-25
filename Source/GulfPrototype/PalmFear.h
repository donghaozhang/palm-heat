#pragma once

#include "CoreMinimal.h"
#include "PalmPose.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmFear.generated.h"

class APalmPed;

// How fear goes through the people of the street. A bang does not turn all of them round in the same frame: the nearest duck their heads first, then one after the
// other gets it, and everybody does what he is like. Some run, along the pavement and round the corner and not against a wall, and couples run together; some crouch
// with their hands over the head, or behind something that stands between them and it; some run into a house; some only stand there with a hand before the mouth, or
// with both hands up. Who sees others run is afraid as well, so it goes on through the crowd like a wave. Far off they stop and look, walk away quickly or telephone.
// When it is quiet again they get up, look round and catch their breath, see to who lies on the ground, and go back to their chairs.
// Some look round first and some are gone already; who is close throws himself down; who hides has something between him and it, whatever stands there; one after the
// other they dare to come out again, help up who still lies there, and walk back to where they were (palm.Fear.Own).
// A car that drives up on the pavement is a danger as well, for everybody who is close to it.
// palm.Fear 0: whoever is near a bang runs at once and straight away from it, as before.
UCLASS()
class GULFPROTOTYPE_API UPalmFear : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmFear, STATGROUP_Tickables); }
    static UPalmFear* Of(const UWorld* World) { return World ? World->GetSubsystem<UPalmFear>() : nullptr; }
    /** palm.Fear, on a map with pavements to run along. */
    static bool IsOn();

    /** A bang: whoever hears it minds it in his own time and in his own way. */
    void Heard(const FVector& Where);
    /** Somebody or something is after him alone, a blow, a bullet, a car: he runs. False: he is not for this, let him run as before. */
    bool Chase(APalmPed& Ped, const FVector& From);
    /** A gun points at him. */
    bool Aimed(APalmPed& Ped, const FVector& From);
    /** Somebody wants him for something else, to go and see what happened: true if he is not afraid any more, or only on his way from there. Then he is free for it. */
    bool Release(APalmPed& Ped);

    /** How he carries himself just now, and how many times quicker than usual he comes to it. False: fear has nothing to say about it. */
    bool PoseOf(const APalmPed& Ped, bool bOnChair, EPalmPose& OutPose, float& OutRush) const;
    /** So afraid that he lets fall what he holds. */
    bool LetsGo(const APalmPed& Ped) const;
    /** He looks to the danger although he is afraid; bOutRuns: over his shoulder. */
    bool Looks(const APalmPed& Ped, bool& bOutRuns) const;
    void Report() const;

private:
    enum class EDoes : uint8 { Calm, Waits, Flinches, Stares, Freezes, Cowers, Runs, Hides, Breathes, Leaves, Phones, Tends, Returns, Shelters, Count };      // Shelters: UPalmLife leads him into a house
    struct FSoul
    {
        TWeakObjectPtr<APalmPed> Ped, Mate, Hurt;       // Mate: they keep together. Hurt: who lies there
        FVector From = FVector::ZeroVector;     // the danger
        FVector Goal = FVector::ZeroVector, Last = FVector::ZeroVector, Way = FVector::ZeroVector;       // Way: his way before he stopped to look
        double Since = 0., Until = 0.;          // of what he does
        double Next = 0., Thinks = 0., Checks = 0., Aside = 0., Shows = 0., Glances = 0., LowUntil = 0., SwerveUntil = 0., Feels = 0., Seeks = 0.;       // Seeks: when he looks again for something to get behind
        double Enough = 5000.;                  // so far from it he feels safe
        uint32 Dice = 0, Rolls = 0;
        float Nerve = .5f, Side = 0.f, Speed = 400.f, Loud = 1.f;
        EDoes Does = EDoes::Calm, Then = EDoes::Runs;
        uint8 Hop = 0, Stuck = 0;               // Hop: 0 he heard it himself, 1 he saw others run, 2 he saw those
        bool bRouted = false, bProbes = false, bThere = false, bShock = false, bLight = false, bLeads = false, bChooses = false, bSecond = false;       // bLight: he only looks up from what he does
        bool bFlat = false, bRises = false;     // he lies flat on the ground while he cowers; and gets up from there
        bool bPinned = false;                   // on his chair, with others all round the table: there is no way out, so he does not try again and again
    };
    struct FCaught { TWeakObjectPtr<APalmPed> Ped; FVector From; float Loud; uint8 Hop; };

    TArray<FSoul> Souls;                        // nobody but who is afraid
    TArray<FCaught> Caught;
    TArray<TWeakObjectPtr<APalmPed>> Fell;      // hurt or thrown down: once they are up again they want to be gone
    FVector Danger = FVector::ZeroVector;
    double DangerAt = -1.e6, Began = 0., NextCare = 0., NextCry = 0., NextCars = 0., CarsSaid = -1.e6;
    bool bHunts = false, bIncident = false;     // bHunts: it was the player who fired, and it goes where he goes
    int32 Rays = 0, Bangs = 0, People = 0, Shared = 0, Sheltered = 0, SatAgain = 0, Incidents = 0, Said = 0, CarLines = 0;
    int32 Counts[int32(EDoes::Count)] = {};
    uint64 Cycles = 0, MostCycles = 0;
    int32 Frames = 0;

    static const TCHAR* Name(EDoes What);
    FSoul* SoulOf(const APalmPed& Ped);
    const FSoul* SoulOf(const APalmPed& Ped) const { return const_cast<UPalmFear*>(this)->SoulOf(Ped); }
    FSoul& Meet(APalmPed& Ped);
    void Drop(int32 Which);
    static void Stand(APalmPed& Ped);
    void Let(FSoul& Soul, bool bToOthers = false);
    double Roll(FSoul& Soul) const;
    bool MayFear(const APalmPed& Ped) const;
    bool IsAside(FSoul& Soul, double Now);
    bool IsAimedAt(const APalmPed& Ped) const;
    bool GoesBack(FSoul& Soul, double Now);
    void Begin(double Now);
    void Startle(APalmPed& Ped, const FVector& Where, double Far, float Loud, uint8 Hop, double Now);
    void Cars(double Now);
    void Do(FSoul& Soul, EDoes What, double Seconds, double Now);
    void Mind(FSoul& Soul, double Now);
    void Choose(FSoul& Soul, double Now);
    void Think(FSoul& Soul, double Now);
    void Steer(FSoul& Soul, double Now);
    void Route(FSoul& Soul, double Now);
    bool Free(const APalmPed& Ped, const FVector& To, double* OutFree = nullptr);
    bool FindCover(FSoul& Soul);
    bool Behind(FSoul& Soul);
    bool CanLie(const FSoul& Soul);
    bool WalksHome(const APalmPed& Ped) const;
    static bool Own();
    void Spread(FSoul& Soul, double Now);
    void Care(double Now);
    void Over(double Now);
};
