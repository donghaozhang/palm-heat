#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmFarCrowd.generated.h"

class UMaterialInterface;
class UStaticMesh;

// The people far down the street. From sixty metres on somebody is a few dots high: a body with flat sides and two legs that swing do there, all of them drawn
// together. They stroll along the free strips of the pavements, alone and in pairs, stop now and then and run from a bang; others sit at the tables of the cafes.
// Who comes nearer is replaced by one of the real people, taken from where the player does not look. palm.FarCrowd 0 and palm.FarCrowd.Seats 0 leave them out.
UCLASS()
class GULFPROTOTYPE_API UPalmFarCrowd : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is put up behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmFarCrowd, STATGROUP_Tickables); }
    void Report();

private:
    static constexpr int32 Most = 60, Looks = 6, LegKinds = 3, MostSit = 48, SitLooks = 4, SitKinds = 2, RoofKinds = 3;
    struct FWalker
    {
        FVector From = FVector::ZeroVector, Along = FVector::ForwardVector;     // his strip, on the ground
        double Long = 0., Rise = 0.;                // its length, and how much higher its end is
        double U = 0., Side = 0.;                   // where he is on it
        double Next = 0., RunsUntil = 0.;           // when he stops or goes on
        float Dir = 1.f, Pace = 130.f, Step = 0.f, Swing = 0.f, Yaw = 0.f, Size = 1.f;
        bool bOn = false, bStands = false, bWith = false, bSand = false;       // bWith: beside the one before him in the list
        float Roof = 0.f;                           // how far his umbrella is open
    };
    struct FSitter
    {
        int32 Seat = INDEX_NONE;
        FVector At = FVector::ZeroVector;       // the floor under the chair
        float Yaw = 0.f, Height = 45.f, Low = 0.f;
        double LowUntil = 0.;                   // after a bang he bends down
    };
    struct FEye { FVector At = FVector::ZeroVector, Ahead = FVector::ForwardVector; double Cone = .7, Zoom = 1.; };

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Shapes;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Paints;
    FPalmSwarm Bodies[Looks], Legs[LegKinds], Laps[SitKinds], Roofs[RoofKinds];      // Roofs: umbrellas
    FPalmBlack Black;
    TArray<FWalker> Walkers;
    TArray<FSitter> Sitters;
    TArray<int32> Near, Sand;                       // the strips round the camera, and the ways on the beach
    FVector EyeWas = FVector::ZeroVector;
    bool bAhead = false;                            // only places in the picture will do
    double NextNear = 0., NextSwap = 0., NextTurn = 0., NextWord = 0., BuildSeconds = 0.;
    uint32 SeenEvents = 0;
    int32 Swapped = 0, Vanished = 0, Turned = 0, SatDown = 0, SeatNo = 0;
    float Share = 1.f;                              // what the frames allow
    bool bReady = false, bFailed = false, bWet = false, bRoofs = false;             // it rains; umbrellas are drawn
    double WetSince = 0.;
    uint64 Cycles = 0;
    int32 Frames = 0;

    void Clear();
    bool Build();                                   // one shape a call; true when all is there
    bool Eye(FEye& Out) const;
    static FVector Ground(const FWalker& Him);
    void Sit(const FEye& Eye, int32 Want, bool bCut, double Now, float Dt, TArrayView<int32> Taken);
    bool Place(FWalker& Him, const FEye& Eye, bool bAnywhere, bool bBeach, double Now);
};
