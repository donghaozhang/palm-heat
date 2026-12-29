#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmCrashFx.generated.h"

class APalmVehicle;
class UAudioComponent;
class UDecalComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UPrimitiveComponent;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;
struct FHitResult;

/** One blow a car has taken, as its damage model has seen it. */
struct FPalmBlow
{
    FVector At = FVector::ZeroVector;
    FVector Normal = FVector::ForwardVector;        // away from what was struck
    FVector Motion = FVector::ZeroVector;           // how the car came along, cm/s
    float Closing = 0.f, Slide = 0.f;               // cm/s across the face, and along it
    int32 Zone = 0;                                 // 0 nose, 1 tail, 2 left, 3 right
    float Fresh = 0.f;                              // by how much the dent has grown
    float Glass = 0.f;                              // by how much the glass there has given way
    float Wall = 0.f;                               // how far to each side it reaches what was struck: see Reach
    FLinearColor Paint = FLinearColor(.2f, .2f, .2f);
    const UPrimitiveComponent* Struck = nullptr;    // a palm sheds dry leaves and bark
};

/**
 * What a crash throws about and leaves behind: sparks, crumbs of glass, flakes of the car's own paint, pieces of bumper and lamp that bounce and stay
 * on the road, the steam of a broken radiator and the puddle under it, and the fire of a car that a blast has caught.
 * palm.CrashFx 0: none of it, as before. palm.CarDents 0: the dents are smooth dishes, as before, and not folds.
 */
UCLASS()
class UPalmCrashFx : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    /** nullptr when it is switched off. */
    static UPalmCrashFx* In(const UObject* World);
    /** palm.CarDents */
    static bool Folds();

    void Blow(const FPalmBlow& Hit);
    /** How far to each side something reaches that was run into there, cm: 28 a post, 95 and more a wall. 0 when the camera is too far away to ask. */
    float Reach(const FVector& At, const FVector& Normal, const AActor* Car) const;
    /** What has made the dent on this side of the car, 0 nose, 1 tail, 2 left, 3 right. Narrow: 0 a wall, 1 a post. Shot: 1 bullets. Share: how much of the dent is new.
        Scuff: how badly something has slid along there, 0 to 1. */
    void Face(APalmVehicle& Car, int32 Zone, float Narrow, float Shot, float Share, float Scuff = 0.f);
    /** The same for all four sides, as X narrow, Y shot and Z scuffed. */
    void Faces(const APalmVehicle& Car, FVector3f (&Out)[4]) const;
    /** The hull that carries a car stops where its bumper was, so the body goes on by as much as the metal has given way. Way: where to, in the space of the model. */
    void Press(APalmVehicle& Car, USceneComponent* Model, const FVector& Size, const FVector& Way, float Deep);
    /** A flank slides along something: sparks for as long as it goes on. Called again with every step of it. */
    void Scrape(USceneComponent* Model, const FVector& At, const FVector& Normal, const FVector& Along, const FLinearColor& Paint);
    /** The loose end of a bumper goes along the road: a thin scrape and some sparks for as long as one says so. */
    void Drag(USceneComponent* Model, const FVector& At, const FVector& Along);
    /** A window falls out: crumbs from all over it. Out: away from the car; Motion: how the car goes. What comes down on the car lies there until it drives off. */
    void Pane(TConstArrayView<FVector> Spots, const FVector& Out, const FVector& Motion, const APalmVehicle& Car);
    /** What is broken in this car by now, 0 to 1. Its nose steams, its engine smokes. */
    void Hurt(APalmVehicle& Car, USceneComponent* Model, const FVector& Size, float Nose, float Engine, bool bEngineBehind);
    /** A blast has caught the car: pieces fly, and with enough of it a car that nobody sits in burns. */
    void Blasted(AActor* Car, USceneComponent* Model, const FVector& Size, const FVector& From, float Share, const FLinearColor& Paint, bool bEmpty);
    /** Soot on the paint of a piece of the car, 0 to 1. */
    void Char(APalmVehicle& Car, UStaticMeshComponent& Piece, float Burnt);
    /** How much of it is on this paint. Paint, Metal: what was there before; left alone when there is none. For whoever puts another paint in its place. */
    float Soot(const UMaterialInterface* Skin, FLinearColor& Paint, float& Metal) const;
    /** A car has run into this. true: it was a hydrant, it has sheared off its pipe, flies and leaves the way free, and the water shoots up. */
    bool Shear(const FHitResult& Hit, const FVector& Velocity, float Closing);
    static bool IsHydrant(const UPrimitiveComponent* Part);
    /** Before a car moves its body by itself: takes the hop of a blast out of it again, or the hop would be added to itself. */
    static void PutBack(const AActor& Car);
    /** And the other way round: the body goes back at once to where the picture has it. For whoever gets in or out, who stands beside the car one sees. */
    static void LayNow(const AActor& Car);
    /** A blast has thrown its body up and it has not come to rest: that takes a second at most, and nobody gets in or out meanwhile. */
    static bool InAir(const AActor& Car);
    /** From where the body of a car is just now to where the next picture has it, in the world. Nothing at all unless it has been put back. */
    static FTransform Owed(const AActor& Car);
    /** What a blast throws out in place of the sparks of the pack, which are white and violet nearly until they die: hot metal, yellow at first and red at
        the end. Size as for UPalmPuffs::Blast. Drop: how high it is above the ground, less than 0 when that is not known. */
    void Embers(const FVector& At, float Size, float Drop);
    /** Short, depth-tested marks along confirmed lines. No damage or aim changes. */
    void Round(const class ACharacter& Shooter, const FVector& From, const FVector& Stop, int32 Gun, bool bTrace);
    /** A directional shower from a short tear, sharing the crash pool and its global limit. */
    void Sparks(const FVector& At, const FVector& Way, float Pace, float Spread, int32 Count, float Floor);

    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmCrashFx, STATGROUP_Tickables); }
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

private:
    enum EPool : uint8 { Glass, Plastic, Steel, Red, Amber, Leaf, Paint0, Paint1, Paint2, Paint3, Crumb, Brass, PoolCount };
    struct FChip
    {
        FVector X = FVector::ZeroVector, V = FVector::ZeroVector, Axis = FVector::UpVector, Scale = FVector::OneVector;
        FQuat Q = FQuat::Identity;
        FVector Face = FVector::ZeroVector, Out = FVector::ForwardVector;       // what was struck: a point of it, and away from it
        float Spin = 0.f, Floor = 0.f, Drag = .3f, Wall = 0.f;                  // Wall: how far to each side it reaches
        double Born = -1.e6;
        uint8 State = 0;                            // 0 free, 1 flying, 2 lying, 3 lying on a car
        uint8 Bounced = 0;
        TWeakObjectPtr<const APalmVehicle> On;      // the car that it can come down on
        FTransform Lain;                            // where on that
        float Hold = 0.f;                           // cm/s^2 that it bears there
    };
    struct FPool
    {
        TWeakObjectPtr<UInstancedStaticMeshComponent> Part;
        TWeakObjectPtr<UMaterialInstanceDynamic> Skin;
        TArray<FChip> Chips;
        TArray<FTransform> Places;
        FLinearColor Tint = FLinearColor::Black;
        int32 Next = 0, Flying = 0, Riding = 0;
        bool bStale = false;                        // something was taken away: draw it once more
        double Used = -1.e6;
        FVector Thin = FVector::UpVector;           // the axis on which such a piece lies flat
        float HalfThick = .6f;                      // of the mesh, along that axis
        float Bounce = .3f, Grip = .5f;
    };
    struct FSpark { FVector X, V; float Life, Full, Floor; bool bBounced; float Wide = 1.f; };
    struct FSlide { TWeakObjectPtr<USceneComponent> Model; FVector Local, Normal, Along; FLinearColor Paint; float Due = 0.f, Flakes = 0.f; double Until = 0.; bool bDrag = false; TWeakObjectPtr<UAudioComponent> Voices[2]; void Hush();
        FVector Was = FVector::ZeroVector, Marked = FVector(1.e9); TArray<FVector, TInlineAllocator<8>> Rubs; float Away = 0.f; int32 Frames = 0; };         // where along its flank it touches at the moment
    struct FHurt
    {
        TWeakObjectPtr<AActor> Car;
        TWeakObjectPtr<USceneComponent> Model;
        FVector Size = FVector(450., 180., 140.), Was = FVector::ZeroVector, V = FVector::ZeroVector;
        float Nose = 0.f, Engine = 0.f, Age = 0.f, SteamDue = 0.f, SmokeDue = 0.f, Burn = 0.f, FireDue = 0.f, Hop = 0.f, HopV = 0.f, Tip = 0.f, TipV = 0.f;
        FVector TipAbout = FVector::ForwardVector;
        bool bEngineBehind = false, bLaid = false;
        FVector PressWay = FVector::ZeroVector, PressAt = FVector::ZeroVector;
        float Deep = 0.f, Pressed = 0.f;
        // Struck while somebody gets in or out: how far the body is drawn into its dent stays as it was until he is done. Then it eases over to where it belongs by now.
        FVector Kept = FVector::ZeroVector;
        float KeptFor = 0.f, KeptEase = 0.f;
        bool bKept = false;
        FTransform Base = FTransform::Identity, Laid = FTransform::Identity;
        int32 Steam = 0, Smoke = 0;
        TWeakObjectPtr<UDecalComponent> Puddle;
        FVector PuddleAt = FVector::ZeroVector;
        float Wide = 0.f, Drawn = 0.f, StillFor = 0.f;
    };
    // What was damaged, and how its paint looked before it burnt. A car that the traffic puts somewhere else is another car, and gets it back.
    // Band: the stripes or the second colour, on a paint that knows them.
    struct FCoat { TWeakObjectPtr<UMaterialInstanceDynamic> Skin; FLinearColor Paint; float Dull[5] = {}; float Burnt = 0.f; FLinearColor Band = FLinearColor(0.f, 0.f, 0.f, 0.f); bool bBand = false; };
    struct FMarked
    {
        TWeakObjectPtr<APalmVehicle> Car;
        FVector At = FVector::ZeroVector;
        TArray<FCoat> Coats;
        FVector3f Faces[4] = { { .35f, 0.f, 0.f }, { .35f, 0.f, 0.f }, { .35f, 0.f, 0.f }, { .35f, 0.f, 0.f } };
        void Clean() const;
    };
    struct FJet
    {
        TWeakObjectPtr<UStaticMeshComponent> Stood, Loose;      // the one of the street, out of sight for now, and the one that flies and lies there
        int32 Item = INDEX_NONE;
        FTransform Home = FTransform::Identity;
        uint8 Collision = 0, Bounced = 0;
        bool bLies = false;
        FVector X = FVector::ZeroVector, V = FVector::ZeroVector, Axis = FVector::RightVector, Middle = FVector::ZeroVector, Half = FVector::OneVector, Pipe = FVector::ZeroVector;
        FQuat Q = FQuat::Identity, Rests = FQuat::Identity;
        float Spin = 0.f, Floor = 0.f, Age = 0.f, Due = 0.f, Wide = 0.f, Drawn = 0.f;
        int32 Cloud = 0;
        TWeakObjectPtr<UDecalComponent> Puddle;
    };
    using FGround = TArray<FVector, TInlineAllocator<8>>;
    struct FThrow
    {
        FVector At, Normal, Motion;                 // a point of what was struck, away from it, and how the car came along
        FVector Off = FVector::ZeroVector;          // from there to where the pieces come from
        float Closing = 0.f, Wall = 0.f;
        float High = 0.f;                           // the pace at which nearly half of them go up: whoever drives sees nothing that stays lower than his own roof
        float Carry = 0.f;                          // the share of the car's own pace that all of them keep, and not only those that pass beside a post
        FGround Ground;
    };

    FPool* PaintPool(const FLinearColor& Tint);
    void Throw(FPool& Pool, const FThrow& From, int32 Count, float SizeLow, float SizeHigh, float Spread, float Lift, const FVector& Shape);
    void Shed(const UPrimitiveComponent& Palm, const FThrow& Hit, int32 Count);
    void Glint(const FVector& At, float Bright);
    void Flicker(float Dt);
    void MoveChips(float Dt);
    void MoveSparks(float Dt);
    void Slides(float Dt);
    /** What rubs is a flank and not a point of it, and it goes on after the box of the car has bounced off, for as long as less than a hand is between the two. false: it is over, or it is no flank. */
    bool Flank(FSlide& S, float Dt);
    /** What it leaves on the wall. */
    void Scuff(const FHitResult& On, const FVector& Along, const FLinearColor& Paint);
    void Cars(float Dt);
    void Leak(FHurt& H, float Dt);
    float Near(const FVector& At) const;
    void GroundRound(const FVector& At, FGround& Out, const FVector& Ahead = FVector::ZeroVector) const;
    FHurt* Of(AActor* Car, USceneComponent* Model, const FVector& Size);
    void Hop(FHurt& H, USceneComponent& Model, float Dt);
    static bool Leans(const FHurt& H);
    static bool Boards(const FHurt& H);
    static FVector Shift(const FHurt& H);
    static void Keep(FHurt& H);
    static void Turn(FHurt& H, const FVector& Way, float Deep);
    static FTransform Leant(const FHurt& H, const FTransform& From);
    static void Lean(FHurt& H, USceneComponent& Model);
    /** Bodies are laid into their dents right after the cars have moved, before the systems that put wheels and lamps to where the car is drawn. */
    friend struct FPalmCrashLay;
    TSharedPtr<struct FPalmCrashLay> Lays;
    void Lay(float Dt);
    void Fire(const FVector& At, FName Rows, float Seconds);
    void Drop(int32 Index);
    FMarked& Mark(APalmVehicle& Car);
    void Watch();
    void Water(float Dt);
    void Fly(FJet& J, float Dt);
    void StandUp(int32 Index);
    UDecalComponent* Pool(const FVector& From, float Depth, float Thick, const FLinearColor* Tint);

    FPool Pools[PoolCount];
    TArray<FSpark> Fires;
    struct FStreak { FVector From, Way; float Distance; float Age = 0.f; };
    TArray<FStreak, TInlineAllocator<16>> Streaks;
    FRandomStream Ejection{30431};
    TArray<FSlide> SlideList;
    TArray<FHurt> HurtList;
    TArray<FMarked> MarkedList;
    TArray<FJet> Jets;
    TWeakObjectPtr<UInstancedStaticMeshComponent> Hot, Cool, Dying;
    int32 HotShown = 0, CoolShown = 0, DyingShown = 0;
    TWeakObjectPtr<UPointLightComponent> Lamp;      // what the sparks throw on the paint and the road, for as long as they fly
    float Lit = 0.f;
    UPROPERTY() TArray<TObjectPtr<UObject>> Kept;
    UPROPERTY() TObjectPtr<UMaterialInterface> Wet;
    UPROPERTY() TObjectPtr<UMaterialInterface> Smear;
    UPROPERTY() TObjectPtr<UStaticMesh> Sheet;
    TArray<TWeakObjectPtr<UDecalComponent>> Puddles;
    struct FScuffInk { FLinearColor Paint; TWeakObjectPtr<UMaterialInstanceDynamic> Skin; };
    TArray<FScuffInk> ScuffInks;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Scuffs;
    int32 ScuffNext = 0;
    FRandomStream Rng = FRandomStream(9907);
    static int32 Lifted;                            // cars that a blast holds up at the moment
    double Swept = 0., Watched = 0.;
    int32 FoldsWere = -1;
    float GlowOf = -1.f;
    bool bReady = false;
};
