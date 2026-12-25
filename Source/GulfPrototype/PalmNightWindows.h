#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmNightWindows.generated.h"

class ULevel;
class AActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

// In the evening every window of the map shines alike. Here some rooms are dark, some dim, some bright, some have a coloured curtain or a television on, and now and
// then somebody switches a lamp. The neon tubes of the houses light up floor by floor, take turns or breathe, a few are worn out, and a sign flickers at times.
// The paints are laid while the picture is still black, as a level arrives; after that only their numbers change, so nothing is built anew while he plays.
// palm.NightWindows 0 and palm.NightNeon 0 lay the map's own paints again.
UCLASS()
class GULFPROTOTYPE_API UPalmNightWindows : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // the title page is a pause, and the paints are laid before it
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmNightWindows, STATGROUP_Tickables); }

private:
    enum class EKind : uint8 { None, Homes, Shops, Neon };
    // One paint of the map and the paints made from it.
    struct FSource
    {
        EKind Kind = EKind::None;
        int32 First = 0, Many = 0;      // in Made
        float Base = 1.f;               // its brightness
        FLinearColor Colour = FLinearColor::White;          // of neon: as the map has it, and as our paints have it now
        FLinearColor Shown = FLinearColor::White;
        int32 Way = 0;                  // of neon: how it goes on and off
        int32 Worn = 0;
    };
    struct FGroup { float Level = 1.f, Shown = -1.f; double Next = 0.; };       // by Made
    struct FPlace { TWeakObjectPtr<UStaticMeshComponent> Part; int32 Slot = 0, Was = INDEX_NONE, Now = INDEX_NONE; bool bNeon = false; };     // Was in Kept, Now in Made
    struct FSearch { TWeakObjectPtr<ULevel> Level; int32 Next = 0; };
    struct FSign { TWeakObjectPtr<UStaticMeshComponent> Part; TWeakObjectPtr<UMaterialInstanceDynamic> Paint; FLinearColor Own = FLinearColor::White; float Wrote = -1.f; double From = 0.; int32 Seed = 0; };

    // A round pane in the front of a house, put up by the program as a plain shining disc: at night there is a room of the map behind it.
    struct FPane { TWeakObjectPtr<UStaticMeshComponent> Part; TWeakObjectPtr<UMaterialInterface> Was; int32 Room = 0; };

    // What the tubes of one of our paints throw on the wall behind them: cards that shine, all in one mesh.
    struct FTube { TWeakObjectPtr<UStaticMeshComponent> Part; FVector At = FVector::ZeroVector; };
    struct FHalo { int32 Source = 0, Group = 0; TWeakObjectPtr<UStaticMeshComponent> Card; TArray<FTube> Tubes; FLinearColor Tint = FLinearColor::Black; float Shown = -1.f; };

    void LevelAdded(ULevel* Level, UWorld* World);
    void Look(int32 Actors);
    void Take(UStaticMeshComponent& Part);
    int32 SourceOf(UMaterialInterface* Paint);
    int32 Pick(const FSource& From, const UStaticMeshComponent& Part) const;
    void Lay(bool bNeon, bool bOurs);
    void Follow(FSource& From);         // the map's paint may have got another colour
    void Rest(bool bNeon);              // our paints of that sort look like those they were made from
    void Homes(double Now, float Show);
    void Tubes(double Now, float Show);
    void PlanHalos();
    void ShapeHalo(int32 Index);        // its mesh, from the tubes that still hang there
    void ShineHalos(float Dark);
    void FindSigns();
    void FindPanes();
    void RoundRooms();                  // the rooms behind those panes, or their own paint again
    void Buzz(double Now, float Show);
    void Steady();                      // the signs have their own brightness

    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Kept;           // the map's own, and what lay on a place before
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Made;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> RoundPaints;
    UPROPERTY(Transient) TObjectPtr<AActor> HaloHolder;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> HaloPaints;      // as Halos
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> HaloMeshes;                   // as Halos
    TArray<FHalo> Halos;
    TArray<FSource> Sources;                    // the first is no source
    TArray<FGroup> Groups;                      // as Made
    TArray<int32> Curtains;                     // in Made
    TMap<TObjectKey<UMaterialInterface>, int32> Known;
    TArray<FPlace> Places;
    TArray<FSearch> Searches;
    TArray<FSign> Signs;
    TArray<FPane> Panes;
    FDelegateHandle Added;
    FRandomStream Dice{41};
    double ThinkAt = 0., PanesAt = 0., SignsAt = -1., CheckAt = 0., Seconds = 0.;
    float Sun = 0.f, RoundSun = -1.f;           // 1: he looks in from a sunny street; and what the rooms behind the round panes were painted for
    int32 SignActor = 0, PaneActor = 0, Looked = 0, HaloNext = 0, HaloWatch = 0;
    bool bOn = false, bSay = false, bWindows = true, bNeonOn = true, bCurtainAsked = false, bSignsSaid = false, bHalosPlanned = false, bHalosShown = true;
};
