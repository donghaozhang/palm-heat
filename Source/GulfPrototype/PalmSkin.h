#pragma once

#include "Async/Future.h"
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmSkin.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class USkeletalMesh;
class USkeletalMeshComponent;
class UTexture;
class UTexture2D;

// What somebody wears of ours at one place of his figure, and what was there before.
USTRUCT()
struct FPalmSkinPiece
{
    GENERATED_BODY()
    int32 Slot = 0;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> Was;        // null: the figure's own. Kept here, for nobody else may hold it while ours hangs there
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Ours;
};

USTRUCT()
struct FPalmSkinBody
{
    GENERATED_BODY()
    TWeakObjectPtr<USkeletalMeshComponent> Part;
    TWeakObjectPtr<USkeletalMesh> Figure;       // the one it was done for
    UPROPERTY(Transient) TArray<FPalmSkinPiece> Pieces;
    bool bDone = false;
    double SharpUntil = 0.;     // so long its pictures were asked for in full
};

// One paint, shared by everybody who looks the same there.
USTRUCT()
struct FPalmSkinPaint
{
    GENERATED_BODY()
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Paint;
    FName Rough;                // its name in this material
    float Dry = 1.f, Soaked = 1.f;
    FLinearColor Tint = FLinearColor::White;
    float Dark = 1.f;           // how much of the colour is left when it is soaked
    int32 Shown = -1;           // the step of the wetness it was last given
};

// People as they look from near: skin that shines where skin does and is as light as skin is, eyes that lie in the shadow of their lids, hair made of hairs, cloth
// whose weave the light finds, dark glasses that throw back the sky. And all of it gets wet in the rain. The figures of the roster stay as they are; everybody gets
// other paints over their own, made of the figure's own pictures and a few of ours. Everything is done once, behind the black picture of the start or when somebody is made; later only the wetness is sent.
UCLASS()
class GULFPROTOTYPE_API UPalmSkin : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }
    virtual TStatId GetStatId() const override;

    /** Takes ours off this body. Before anybody gives it another figure or other clothes: or a head's skin would hang where the next one has his trousers. */
    static void Strip(USkeletalMeshComponent* Body);
    /** And on again, at once. */
    static void Fit(USkeletalMeshComponent* Body);

    FString Status() const;

private:
    struct FRead;
    enum class EKind : uint8 { None, Skin, Eye, Hair, Cloth, Glass, Num };

    void Ask();
    void Look();
    void Sharpen();
    void Undo(FPalmSkinBody& Body);
    void Do(FPalmSkinBody& Body);
    UMaterialInstanceDynamic* Paint(const FString& Key, UMaterialInterface* Base, bool& bNew);
    void Keep(const FString& Key, UMaterialInstanceDynamic* Made, FName Rough, float Dry, float Soaked, const FLinearColor& Tint, float Dark);
    void Send(FPalmSkinPaint& Each) const;
    bool Hang();
    int32 Step() const { return FMath::RoundToInt(Soak * 16.f); }

    UPROPERTY(Transient) TArray<FPalmSkinBody> Bodies;
    UPROPERTY(Transient) TArray<FPalmSkinPaint> Paints;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> Cover;      // by kind of hair
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> Shade;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> Eyes;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Slope;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Shirt;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> SkinBase;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> EyeBase;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> ClothBase;
    TMap<FString, int32> ByKey;
    TFuture<TSharedPtr<FRead>> Reading;
    TSharedPtr<FRead> Got;
    int32 Hung = 0;
    int32 Cursor = 0;
    float Soak = 0.f;           // 0 to 1, how wet everybody is
    double NextLook = 0.;
    double Spent = 0., Worst = 0.;
    bool bAsked = false, bReady = false, bOn = false, bSaid = false;
    int32 Done = 0;
    int32 Kinds[int32(EKind::Num)] = {};
    FVector LastEye = FVector::ZeroVector;
    double NextSharp = 0.;     // by the clock of the game, as the loading of pictures goes
    int32 Sharpened = 0;
};
