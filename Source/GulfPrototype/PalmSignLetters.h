#pragma once

#include "CoreMinimal.h"
#include "PalmMapBeachOursSigns.h"
#include "PalmTiny.h"
#include "Async/Future.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmSignLetters.generated.h"

class AActor;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UTexture2D;

// The names of the houses as things one can touch: channels of sheet metal with a glass tube in them, or raised letters on a framed board, held by rails, arms and feet that
// reach what is really there. They take the places PalmMapBeachOursSigns has laid out for its flat pictures, and the picture is covered only where solid letters stand.
// Where no wall is behind all four corners, no ledge under them and no wall beside them, or where something stands before them, the picture stays as it was.
// Off by day; after dark the tubes shine as brightly as the pictures did. No lamp is made. palm.SignLetters 0 takes it all away.
UCLASS()
class GULFPROTOTYPE_API UPalmSignLetters : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // they are put up behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmSignLetters, STATGROUP_Tickables); }

    struct FStock;                              // the outlines, read in the background
    typedef UPalmMapBeachOursSigns::FFace FFace;

private:
    enum class EStage : uint8 { Waits, Reads, Gathers, Stands, Nothing };
    /** What holds a sign, and why another is not put up. */
    enum EHold : uint8 { OnWall, OnLedge, OnSide, TooSmall, NoLetter, NoHold, Blocked, Holds };

    /** One of the program's own boxes or columns that rays do not feel. */
    struct FBlock { FTransform At; FVector Half = FVector::ZeroVector; bool bRound = false; };
    struct FTouch { double Away = -1.; FVector Out = FVector::ZeroVector; };        // Away below 0: nothing there
    struct FSpot { TCHAR Ch = 0; double X = 0., Y = 0., Wide = 0.; };               // the foot of its left edge, from the middle of the sign
    struct FArm { FVector At = FVector::ZeroVector, To = FVector::ZeroVector; };    // to the right, up, out; To: where it meets what holds it
    struct FPlan
    {
        TArray<FSpot> Spots;
        TArray<FArm> Arms, Braces;
        TArray<FTouch> Behind;                  // each letter's wall
        double Cap = 0., Deep = 0., Back = 0.;  // Back: where the letters begin, out from the face as it was laid out
        double Lift = 0., Reach = 0.;
        EHold How = NoHold;
    };
    struct FSign
    {
        TWeakObjectPtr<UStaticMeshComponent> Plane;
        TWeakObjectPtr<UStaticMeshComponent> Body, Halo;
        TWeakObjectPtr<USceneComponent> Lamp;   // seen while it shines: the wet road asks for that
        TWeakObjectPtr<UMaterialInstanceDynamic> Tube, Floor, Ground, Wash;
        FLinearColor TubeGlow = FLinearColor::Black, FloorGlow = FLinearColor::Black, GroundGlow = FLinearColor::Black;
        float Level = -1.f, Goal = 0.f, Shown = -1.f;
        double From = 0.;                       // when it follows the evening
    };

    void Clear();
    bool Gather();                              // some actors a call: what rays do not feel near the signs
    bool Ray(FTouch& Is, const FVector& A, const FVector& B, bool bWall) const;
    bool Lay(const FFace& Face, FPlan& Plan) const;
    EHold Hold(const FFace& Face, FPlan& Plan) const;
    void Put(const FFace& Face);
    void Say();
    void Shine();

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Coat;       // paint that has seen some summers
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Falloff;    // how bright an open letter is round its tube
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Steel;
    UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Kept;
    TSharedPtr<FStock, ESPMode::ThreadSafe> Stock;
    TFuture<void> Reading;
    TArray<FSign> Signs;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Done;      // faces that were looked at, with or without a sign of ours
    TArray<FBlock> Blocks;
    TArray<FBox> Things;                                    // small things near the signs that rays do not feel
    FPalmBlack Black;
    EStage Stage = EStage::Waits;
    int32 LevelNow = 0, Next = 0, Waited = 0, Ticks = 0, Count[Holds] = {}, Moved = 0, Letters = 0, Tris = 0, Asked = 0;
    bool bSaid = false;
    double Seconds = 0.;
};
