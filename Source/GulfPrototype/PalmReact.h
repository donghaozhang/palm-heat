#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmReact.generated.h"

class AGulfCharacter;
class APalmPed;
class APalmVehicle;

// What people do about what goes on round them. They look at him when he comes by, and some wave; they mind being pushed; they run from a gun that points at
// them, and get out of the way of a car; two who meet stop for a chat; and when it is quiet again after a bang, some come to look. They look after a siren, a helicopter and a car that races by. Drivers stop short of a bang
// or make off, and sound the horn.
// palm.React 0 leaves them as they were.
UCLASS()
class GULFPROTOTYPE_API UPalmReact : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmReact, STATGROUP_Tickables); }
    static UPalmReact* Of(const UWorld* World) { return World ? World->GetSubsystem<UPalmReact>() : nullptr; }

    /** A bang, a crash, somebody down: heads turn, and later some people come to see. */
    void Happened(const FVector& Where, const TCHAR* What);

    /** He looks at that for so long, as far as a neck turns. At may be null: then it is the place. */
    void Notice(APalmPed& Ped, const AActor* At, const FVector& There, float Seconds);

    /** He has come to look at what happened, and stands there. */
    bool IsOnlooker(const APalmPed& Ped) const { return Onlookers.ContainsByPredicate([&Ped](const FOnlooker& Each) { return Each.bThere && Each.Ped.Get() == &Ped; }); }

    /** He holds up his telephone for a picture of the player's car. */
    bool IsFilming(const APalmPed& Ped) const { return Cheers.ContainsByPredicate([&Ped](const FCheer& Each) { return Each.bPicture && Each.Ped.Get() == &Ped; }); }

private:
    struct FMood
    {
        TWeakObjectPtr<const AActor> At;        // what he looks at
        FVector There = FVector::ZeroVector;    // or the place
        double Until = 0., Next = 0.;
        float Yaw = 0.f, Pitch = 0.f, Aimed = 0.f;
        double MindsAt = 0., WavesAt = 0., ChatsAt = 0., DodgesAt = 0., TracksAt = 0., StaresAt = 0.;
        FName Sign;                             // with his hands, once he stands
        double SignAt = 0.;
    };
    struct FChat { TWeakObjectPtr<APalmPed> One, Other; double Until = 0., Next = 0.; bool bOther = false; };
    struct FOnlooker { TWeakObjectPtr<APalmPed> Ped; FVector Spot; double Until = 0.; int32 Tries = 0; bool bThere = false; };

    struct FHonk { TWeakObjectPtr<APalmVehicle> Car; double At = 0.; };
    struct FWord { TWeakObjectPtr<APalmPed> Ped; TWeakObjectPtr<const APalmVehicle> Car; double At = 0.; };
    struct FCheer { TWeakObjectPtr<APalmPed> Ped; TWeakObjectPtr<const APalmVehicle> Car; bool bPicture = false; };

    TMap<TWeakObjectPtr<APalmPed>, FMood> Moods;
    TArray<FChat> Chats;
    TArray<FOnlooker> Onlookers;
    TArray<FHonk> Honks;
    TArray<FWord> Words;
    TArray<FCheer> Cheers;                  // who has stopped for the player's car
    double CheersAt = 0., PassedAt = -1000.;
    int32 Cheered = 0, LookedAfter = 0;
    FVector Sight = FVector::ZeroVector;
    double SightAt = -1000., StaredAt = -1000., WavedAt = -1000., HornsAt = 0., Thought = 0., Watched = 0., WordAt = 0.;
    bool bCalled = true;
    uint32 SeenShots = 0;
    double ShotsAt = 0.;                    // from then on the shots of the police frighten people again
    float HeroYaw = 0.f, HeroPitch = 0.f;

    void Think(AGulfCharacter& Hero, bool bOnFoot, double Now, float Step);
    void Dodge(AGulfCharacter& Hero, const FVector& Near, double Now);
    void Meet(const FVector& Near, double Now);
    void Call(double Now);
    void Watch(double Now);
    void Stare(const AGulfCharacter& Hero, double Now);
    void GoesBy(const APalmVehicle* Car, const AGulfCharacter& Hero, double Now);
    void Stop(APalmPed& Ped, float Seconds, const FVector& Facing, double Now, FName Sign = NAME_None);
    void LookAt(APalmPed& Ped, const AActor* At, const FVector& There, double Until);
};
