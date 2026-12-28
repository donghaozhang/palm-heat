#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmMapBeachOursSigns.generated.h"

class AActor;
class ULevel;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UTexture2D;
class UTextureRenderTarget2D;
class UWorld;

struct GULFPROTOTYPE_API FPalmBeachOursSigns
{

    static void Show(UWorld* World, bool bOn);

    static bool IsShown(const UWorld* World);

    static int32 Styles(const UWorld* World);
    static FString StyleName(const UWorld* World, int32 Style);

    static void SetStyle(UWorld* World, int32 Style);

    static void SetPalette(UWorld* World, const FString& Name);

    static FString Status(const UWorld* World);
};

UCLASS()
class GULFPROTOTYPE_API UPalmMapBeachOursSigns : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual bool IsTickable() const override { return bBegun; }
    virtual bool IsTickableWhenPaused() const override { return true; }
    virtual TStatId GetStatId() const override;

    bool Begun() const { return bBegun; }
    bool ShownNow() const { return bShown; }
    int32 StyleNow() const { return Style; }

    void Put(bool bOn, bool bPackToo, const TCHAR* Why);
    void AskStyle(int32 NewStyle, const TCHAR* Why);
    void AskRebuild(bool bReadIni, const TCHAR* Why);
    void Census(const FString& Word);
    FString StatusLine() const;

    /** One lettered face as it was laid out: what somebody needs who puts solid letters there. Middle lies on the face, and Back is how far the box of the sign goes on behind it. */
    struct FFace
    {
        FString Id, Words;
        FVector Middle = FVector::ZeroVector, Right = FVector::ZeroVector, Up = FVector::ZeroVector, Out = FVector::ZeroVector;
        double Wide = 0., High = 0., Cap = 0., Share = 0., Back = 0.;
        FLinearColor Colour = FLinearColor::White, Ground = FLinearColor::Black, Paint = FLinearColor::White;
        float Glow = 0.f, PaintGlow = 0.f;
        bool bBoard = false, bUpright = false;
        int32 Row = 0, Face = 0;
        TWeakObjectPtr<UStaticMeshComponent> Plane;
    };
    const TArray<FFace>& Faces() const { return Laid; }
    /** Nothing is about to be lettered anew. */
    bool IsSettled() const { return bBuilt && BuildAtTick < 0; }
    const AActor* Carrier() const { return Holder; }
    /** Somebody else shows that name now, or no longer: a covered face is not seen, whatever the switches say. */
    void Cover(UStaticMeshComponent* Plane, bool bCovered);

private:
    bool Seen(const UStaticMeshComponent* Plane) const { return bShown && !Covered.Contains(Plane); }
    struct FSignRow
    {
        FString Id, House, ActorName, MeshName, Words;
        TMap<FString, FString> Keys;
        TWeakObjectPtr<AActor> Anchor;
        TWeakObjectPtr<UStaticMeshComponent> AnchorPart;
        FTransform AnchorAt = FTransform::Identity;
        uint8 CollisionWas = 0;
        int32 Pick = 0;
        bool bFound = false, bHidePack = false, bPackHidden = false, bBlank = false;
        int32 FirstPlane = -1, PlaneCount = 0;
    };

    void LevelAdded(ULevel* Level, UWorld* World);
    void ReadRows();
    int32 FindAnchors();
    void BuildAll(const TCHAR* Why);
    bool BuildRow(FSignRow& Row, int32 RowIndex);
    void Clear();
    void PutPack(bool bHide);
    void Follow();
    void KeepSeen();

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> Scratch;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> Textures;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Planes;

    TArray<FSignRow> Rows;
    TArray<FFace> Laid;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Covered;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Kept;
    FDelegateHandle AddedHandle;
    bool bBegun = false, bShown = false, bPackWanted = false, bBuilt = false, bLookAgain = false;
    bool bNamesTrack = false, bNamesSynced = false, bSwitchGiven = false;
    int32 Style = 1, Ticks = 0, BuildAtTick = -1, BuildsLeft = 0, Builds = 0, Found = 0, Blank = 0, LevelsSeen = 0, RetryLeft = 0;
    double Began = 0., BuildSeconds = 0., LastBuildMs = 0.;
    int64 TextureBytes = 0;
    FString WhyNext;
};
