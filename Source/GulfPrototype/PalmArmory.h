#pragma once

#include "CoreMinimal.h"
#include "PalmArmoryStock.h"
#include "PalmRangeFeed.h"
#include "PalmRangeGroup.h"

class AActor;
class AGulfCharacter;
class AGulfHUD;
class UMaterialInterface;
class UAnimSequence;
class UAudioComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UWorld;
struct FMinimalViewInfo;
struct FHitResult;
struct FPalmRiftTank;

// One permanent tenant of the beach strip. It shares the shopfront atlas,
// loading curtain and lifetime of the street. All coordinates are cm.
struct FPalmArmory
{
    inline static constexpr TCHAR Brand[] = TEXT("幻想起点 自由之路");
    static FPalmArmory* Find(const UWorld* World);
    static TSharedPtr<FPalmArmory> Raise(AActor& Holder, TConstArrayView<UMaterialInterface*> Skins);
    static const TCHAR* Title(int32 Row);

    ~FPalmArmory();
    FVector Entrance() const;
    void Inspect(int32 Row, double Now, FMinimalViewInfo& View) const;
    bool AtCounter(const FVector& Location) const;
    bool InShowroom(const FVector& Location) const;
    bool BeneathRoof(const FVector& Location, double Margin = 0.) const
    {
        const FVector P = Frame.InverseTransformPosition(Location);
        return P.X < 22. + Margin && P.X > -1480. - Margin && FMath::Abs(P.Y) < 725. + Margin
            && (P.X > -785. - Margin || P.Y < -128. + Margin);
    }
    bool OnLine(const FVector& Location) const;
    bool Practice(const FVector& Location, const FVector& Direction, int32 Slot) const;
    void CallPaper(double Now);
    void TrackPaper(double Now);
    void RenewPaper(double Now, bool bAutomatic);
    int32 Mark(const FHitResult& Contact, double Now);
    void Score(const FHitResult* Contact, int32 Slot, double Now);
    void Tick(double Now);

    // The attendant uses a resident outfit and motion clips without joining
    // the pedestrian pool or acquiring unrelated street dialogue.
    void Staff(AActor& Holder);
    void Attend(double Now);
    TWeakObjectPtr<USkeletalMeshComponent> Clerk;
    TWeakObjectPtr<UAnimSequence> Stand, Greet, Talk;
    double GestureUntil = 0.;
    double WelcomeAfter = 0.;
    bool bServed = false;

    // Selling and drawing use the same live quote. Walking away never purchases.
    static bool CanTrade(const AGulfCharacter& Hero);
    static void Browse(AGulfCharacter& Hero, int32 Row);
    static void Accept(AGulfCharacter& Hero);
    static void Leave(AGulfCharacter& Hero, bool bEquip);
    static bool Draw(AGulfHUD& Hud, AGulfCharacter& Hero, float W, float H);

    // In the local frame +X points out of the door and -Y runs to the right
    // when facing the facade. No screen-space coordinates enter the hit test.
    FTransform Frame = FTransform::Identity;
    // A fresh bundle on the counter doubles as the source for the moving rig.
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Produce;
    void StandPad(AActor& Owner, TConstArrayView<UMaterialInterface*> Skins, FVector At);
    bool BumpPad(AGulfCharacter& Hero, const FHitResult& Hit, double Now);
    void EasePad(double Now);
    TSharedPtr<FPalmRiftTank> Exhibit;
    static bool RestoreExhibit(AGulfCharacter& Hero);
    TWeakObjectPtr<UStaticMeshComponent> Pad;
    FTransform PadRest = FTransform::Identity;
    FVector PadAxis = FVector::RightVector;
    double Tapped = -1.;
    int32 PadHits = 0;

    TWeakObjectPtr<UStaticMeshComponent> Target[3];
    TWeakObjectPtr<UStaticMeshComponent> Signal[PalmArmory::Rows];
    TArray<FWeakObjectPtr> TurfOwners;
    double FocusStart = 0.;
    FPalmRangeFeed Feed;
    TWeakObjectPtr<UStaticMeshComponent> Trucks[3];
    TWeakObjectPtr<UInstancedStaticMeshComponent> Punctures[3];
    int32 Holes[3] = {};
    FPalmRangeGroup Groups[3];
    FPalmRangeGroup::FSummary Patterns[3];
    TWeakObjectPtr<UStaticMeshComponent> RangeLamps[2];
    TWeakObjectPtr<UAudioComponent> FeedMotor;
    void DrivePaper(bool bReturning);
    void HaltPaper();
    double Touched[3] = {-1.,-1.,-1.};
    double LastShot = -10.;
    int32 ScoreTotal = 0;
    int32 Attempts = 0;
    int32 Hits = 0;
    int32 LastPoints = 0;
};
