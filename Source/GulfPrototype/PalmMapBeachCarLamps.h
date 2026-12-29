#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmMapBeachCarLamps.generated.h"

class APalmVehicle;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class USpotLightComponent;
class UStaticMeshComponent;
struct FPalmLampSpot;
struct FPalmLitCar;
class ACharacter;
class ULevel;
class UPrimitiveComponent;

UCLASS()
class GULFPROTOTYPE_API UPalmCarLamps : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
    virtual void PostInitialize() override;
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Tick(float DeltaTime) override;
    virtual bool IsTickable() const override { return bOn; }
    virtual TStatId GetStatId() const override;

    virtual bool IsTickableWhenPaused() const override;
    virtual void Deinitialize() override;

    UFUNCTION(BlueprintCallable, Category = "Palm Heat|Map", meta = (WorldContext = "WorldContext"))
    static FString Status(const UObject* WorldContext);

    UFUNCTION(BlueprintCallable, Category = "Palm Heat|Map", meta = (WorldContext = "WorldContext"))
    static FString BeamStatus(const UObject* WorldContext);

    UFUNCTION(BlueprintCallable, Category = "Palm Heat|Map", meta = (WorldContext = "WorldContext"))
    static FString BeamCarriers(const UObject* WorldContext);

    // For the weather. How dark it is for the drivers, 0 to 1: the lamps come up with it. Below 0 nobody says, and the look decides between day and night.
    static void SetDark(UWorld& World, float Dark);
    // Whether a dipped beam that shines on people, too, lies on this one: when it is told to forget their lights now, one sees it change its colour.
    static bool OnFolk(const UWorld& World, const AActor& Whom);
    // Gives the map's pieces the channel the dipped beams shine on. Under the black of the start nobody sees what that costs; at dusk it was a jolt.
    static void Prepare(UWorld& World);
    // The lamps that burn on the cars nearest to From, two or four of a car, those that face it.
    static void Shown(const UWorld& World, const FVector& From, int32 MaxCars, TArray<FPalmLampSpot>& Out);
    // The cars within Reach of From whose lamps burn, the nearest first, whichever side of them one sees.
    static void Lit(const UWorld& World, const FVector& From, double Reach, int32 MaxCars, TArray<FPalmLitCar>& Out);

private:
    float Told = -1.f, LensShare = 1.f;
    float DipPart = 1.f;            // of the dipped beams' strength; kept while they go out, or their last moment would be at full strength
    float Share() const;            // of their night strength
    TArray<int32, TInlineAllocator<64>> Nearest(const FVector& From, double Reach, int32 MaxCars) const;     // those that burn
    int32 ModeNow() const;
    bool bFolk = false;             // the beams shine on people and on his car: at night only. In the rain by day they lay on his car alone of all cars, and a green tank was golden
    struct FCar
    {
        TWeakObjectPtr<APalmVehicle> Vehicle;
        TWeakObjectPtr<USpotLightComponent> Beam;
        TWeakObjectPtr<UStaticMeshComponent> Card[4];
        TWeakObjectPtr<UMaterialInstanceDynamic> Glow[4];
        TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> Lenses;
        TArray<float> LensesWas;
        double MovedAt = -1.e9;
        float BeamGain = 0.f, BeamShown = -1.f;
        float Front = 230.f, Rear = -230.f, Side = 62.f, Height = 62.f;
        bool bMade = false, bLit = false, bWantBeam = false;
        FVector AtBox[4], AtLens[4];        // where the four cards hang, in the space of the model: on the box round the body, or in its lenses (PalmLampPlaces.h)
        bool bMeasured = false, bInLens = false;

        TWeakObjectPtr<USpotLightComponent> Dip;
        float DipGain = 0.f, DipShown = -1.f, DipUnits = 0.f;
        uint8 Broken = 0, BrokenWas = 0;    // bit 0 front left, 1 front right, 2 rear left, 3 rear right
        int32 DipMode = 0;
        bool bDipMade = false, bWantDip = false, bDipFolk = false;

    };
    void Make(APalmVehicle& V, FCar& Car);
    void Light(FCar& Car, bool bLit);

    void MakeDip(APalmVehicle& V, FCar& Car);
    void DipNumbers(FCar& Car, int32 Mode);
    void MarkWorld(UWorld& World);
    bool MarkOne(UPrimitiveComponent& Piece);
    int32 MarkPeople(UWorld& World);
    int32 MarkSome(UWorld& World);          // a tenth of them, the next one every time
    int32 MarkNext = 0;
    void OnLevelAdded(ULevel* Level, UWorld* World);

    int32 MarkPerson(ACharacter& Who);
    void OnActorSpawned(AActor* Actor);
    FDelegateHandle ActorSpawned;
    int32 PeopleAtSpawn = 0;

    TSet<TWeakObjectPtr<ACharacter>> PeopleKnown;
    TWeakObjectPtr<APalmVehicle> LastHis;
    TArray<FString> WorldSkip;
    FDelegateHandle LevelAdded;
    int32 ModeShown = 0, DipNow = 0, WorldMarked = 0, PeopleMarked = 0;
    bool bPauseWork = false, bWorldDone = false;

    UPROPERTY(Transient) TObjectPtr<UStaticMesh> Plane;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> GlowMaterial;
    TArray<FCar> Cars;
    TSet<TWeakObjectPtr<APalmVehicle>> Known;
    bool bOn = false, bNight = false;
    int32 Ticks = 0, LitNow = 0, BeamsNow = 0, Serial = -1;
    bool bReferenceDay = false;
    float GlowOwn = 1.f;
};

// One burning lamp of a car, for the light it leaves on a wet road.
struct FPalmLampSpot
{
    FVector At = FVector::ZeroVector;
    float GroundZ = 0.f;
    bool bHead = false;             // white in front, red behind
    int32 Which = 0;                // of the car's four, to know it again
    TWeakObjectPtr<APalmVehicle> Car;
};

struct FPalmLitCar
{
    FVector At[4];                  // its lamps: two in front, two behind
    FVector Ahead = FVector::ForwardVector;
    TWeakObjectPtr<APalmVehicle> Car;
    uint8 Broken = 0;               // a bit for each lamp that a crash has put out
};
