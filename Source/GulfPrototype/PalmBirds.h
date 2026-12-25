#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmBirds.generated.h"

class UMaterialInterface;
class UStaticMesh;

// Gulls that circle over the beach side of the street, and pigeons that peck on the pavement and fly up when he runs at them, when a car mounts the
// kerb or when there is a bang. A few flocks go with the camera; none appears where it could be seen to. palm.Birds 0 leaves them out.
UCLASS()
class GULFPROTOTYPE_API UPalmBirds : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is put up behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmBirds, STATGROUP_Tickables); }

    /** For a look at them: a flock of that kind is in front of him at once. */
    void Try(bool bGulls);

private:
    enum class EBird : uint8 { Ground, Up, Round, Down };
    struct FBird
    {
        FVector At = FVector::ZeroVector, V = FVector::ZeroVector;
        FVector Spot = FVector::ZeroVector;     // where it stands, or is to stand
        FVector Flees = FVector::ZeroVector;    // which way, while it goes up
        EBird Is = EBird::Round;
        float Yaw = 0.f, Bank = 0.f, Pitch = 0.f, Beat = 0.f, Glide = 0.f, Fold = 0.f, Grown = 0.f, Size = 1.f;
        float Radius = 1500.f, Height = 1500.f, Nod = -1.f, Pace = 0.f;
        bool bGlides = false;
        double Next = 0., UpAt = -1.;
    };
    struct FFlock
    {
        bool bGull = false, bLands = false, bHome = false, bShown = false, bWakes = false;
        float Turn = 1.f;                       // which way round
        FVector Middle = FVector::ZeroVector;   // on the ground: the flock's place
        FVector Above = FVector::ZeroVector;    // the middle of its circles, at the height of the ground
        double HomeAt = 0., LookAt = 0., CalmAt = 0., KeepUntil = 0.;
        TArray<FBird> Birds;
    };
    struct FEye { FVector At = FVector::ZeroVector, Ahead = FVector::ForwardVector; float Cone = .5f; };

    bool Build();                               // one shape a call; true when all is there
    void Clear();
    bool Eye(FEye& Out) const;
    static bool Seen(const FEye& Eye, const FVector& At, double Size);
    bool Find(const FFlock& Flock, const FEye& Eye, FVector& Middle, FVector& Above) const;
    bool Floor(const FVector& At, double Up, double Down, FVector& Out) const;
    void Settle(FFlock& Flock, const FVector& Middle, const FVector& Above, bool bAtOnce);
    void Keep(FFlock& Flock, const FEye& Eye, double Now);
    void Watch(double Now);
    int32 Scare(FFlock& Flock, const FVector& Where, double Radius, const TCHAR* By, double Now);
    void Step(const FFlock& Flock, FBird& Bird, float Dt, double Now);
    void Put(const FFlock& Flock, const FBird& Bird, int32 Index, const FVector& From);

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Shapes;        // gull: body, left wing, right wing; the same of the pigeon
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Paints;
    FPalmBlack Black;
    FPalmSwarm Swarms[6];
    TArray<FFlock> Flocks;
    FRandomStream Dice{4127};
    double Began = -1., WatchAt = 0., SaidAt = -100., BuildSeconds = 0.;
    uint32 Heard = 0;
    int32 Turn = 0;
    bool bReady = false, bFailed = false, bAsked = false, bPlumage = true;
};
