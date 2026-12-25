#pragma once

#include "Async/Future.h"
#include "Async/TaskGraphInterfaces.h"
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmSkin.generated.h"

class ACharacter;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USkeletalMesh;
class USkeletalMeshComponent;
class USkinnedMeshComponent;
class UTexture;
class UTexture2D;

// What somebody wears of ours at one place of his figure, and what was there before.
USTRUCT()
struct FPalmSkinPiece
{
    GENERATED_BODY()
    int32 Slot = 0;
    uint8 Place = 0;            // of the face: 1 its skin, 2 an eye, 3 lashes and brows, 4 the teeth. 0 anything else
    FString Key;                // of the paint for it, for those of the face
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Far;          // set while the face is near: what hangs there from further away
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> Was;        // null: the figure's own. Kept here, for nobody else may hold it while ours hangs there
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Ours;
};

USTRUCT()
struct FPalmSkinBody
{
    GENERATED_BODY()
    TWeakObjectPtr<USkinnedMeshComponent> Part;
    TWeakObjectPtr<ACharacter> Drives;          // set for the body that sits in a car: the player, who is hidden himself while he drives
    TWeakObjectPtr<USkeletalMesh> Figure;       // the one it was done for
    UPROPERTY(Transient) TArray<FPalmSkinPiece> Pieces;
    bool bDone = false;
    bool bNear = false;         // the face is close to the lens: UPalmGaze says it
    bool bWoman = false;
    int32 Eye = 1;              // which colour
    int32 Lashes = INDEX_NONE;  // the place of the lashes and brows, which nobody sees otherwise
    int32 Teeth = INDEX_NONE;   // and of what is in the mouth
    float Beard = 0.f;          // how blue the jaw is
    float Short = 1.f;          // how much the short hairs round a full beard darken the skin
    FLinearColor Brow = FLinearColor(.020f, .014f, .010f);
    int32 Arch = 0;             // and which shape of them
    int32 Cut = 0;              // which of the eight cuts of hair that show where they begin, 0: another
    float Bare = 0.f;           // so many centimetres higher than usual his hair begins in front
    FLinearColor Crop = FLinearColor(.028f, .021f, .016f, 0.f);         // the short hair on his head where the long one ends: its colour, and how much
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
    FName Glint;                // the number in this material its shine hangs on, if it is another one while everybody has a light behind him
    float High = 0.f, Low = 0.f;        // that number while the sun is high, and while it is low or gone
    int32 Shown = -1;           // the step of the wetness, and of the evening, it was last given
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

    /** A face close to the lens gets more: lids that shut, eyes that turn, lashes and brows, a mouth that opens. What they do comes from the numbers Lids and up of the body's own data, which UPalmGaze writes.
        Returns what it has of it now, added up: 1 lids, 2 eyes, 4 lashes and brows, 8 brows only, that stay where they are, 16 a mouth. */
    static int32 Near(USkinnedMeshComponent* Body, bool bNear);
    /** Everybody who wears ours, and the player's body in his car. */
    static void Everybody(const UWorld* World, TArray<USkinnedMeshComponent*>& Into);
    /** Whose body it is: its owner's, or his who drives the car it sits in. */
    static ACharacter* Whose(const USkinnedMeshComponent* Body);
    static constexpr int32 Lids = 24;       // four numbers for how the head is turned, four for the eyes and the lids, one for how far the jaw is down, three for where the hair swings. Naught: nothing moves
    /** A body has room for thirty-six numbers, and all before Lids belong to its clothes (UPalmClothFolds). So the muscles of the face lie in the last eight bits of these twelve, Flesh with the head, Brow with the eyes, Mien with the jaw
        (FPalmExpression says what they are, and UPalmGaze folds them in). A paint takes them apart where its Muscles is 1; to all others they are less than a hair's breadth. */
    /** Where the eyes of the figures are in the pose they were made in: the left one of his, and the thickness of the ball in W. All men have theirs at the same place, and all women. */
    static FVector4 EyeOf(bool bWoman);

    FString Status() const;

private:
    struct FRead;
    enum class EKind : uint8 { None, Skin, Eye, Hair, Cloth, Glass, Num };
    struct FWarm { FGraphEventArray Left; TArray<uint32> Ids; double Asked = 0.; };        // Asked: when somebody near had to wait for it first

    void Ask();
    void Look();
    void Sharpen();
    void Undo(FPalmSkinBody& Body);
    void Bare(FPalmSkinBody& Body);
    void Do(FPalmSkinBody& Body);
    int32 Face(FPalmSkinBody& Body, bool bNear);
    void Preheat(const FPalmSkinBody& Body);
    bool IsWarm(const FPalmSkinBody& Body);
    UMaterialInstanceDynamic* NearPaint(const FPalmSkinBody& Body, const FPalmSkinPiece& Piece);
    UMaterialInstanceDynamic* Paint(const FString& Key, UMaterialInterface* Base, bool& bNew);
    void Keep(const FString& Key, UMaterialInstanceDynamic* Made, FName Rough, float Dry, float Soaked, const FLinearColor& Tint, float Dark);
    void Send(FPalmSkinPaint& Each) const;
    bool Hang();
    int32 Step(const FPalmSkinPaint& Each) const { return FMath::RoundToInt(Soak * 16.f) + (Each.Glint.IsNone() ? 0 : 32 * FMath::RoundToInt(Evening * 8.f)); }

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
    // Ours, since they came with the game. Null in a game without them: then all is as it was, but for the brows.
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FineSkin;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FineFace;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FineEye;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FineLash;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FineHair;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> SoftHair;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FineCloth;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FineMouth;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FineLens;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> PlainLash;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> Irises;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> LashCover;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> BrowCover;      // the same strips with single hairs on them
    TMap<FString, int32> ByKey;
    TMap<TWeakObjectPtr<USkeletalMesh>, FWarm> Warm;        // by figure: what the graphics card still has to be told before a face of it may come near
    TFuture<TSharedPtr<FRead>> Reading;
    TSharedPtr<FRead> Got;
    int32 Hung = 0;
    int32 Cursor = 0;
    float Soak = 0.f;           // 0 to 1, how wet everybody is
    float Evening = 0.f;        // 0 while the sun is high, 1 when it is low or gone: then people have a light behind them
    double NextLook = 0.;
    double Spent = 0., Worst = 0.;
    bool bAsked = false, bReady = false, bOn = false, bSaid = false, bFine = false, bRim = false;
    int32 Done = 0, Sat = 0;
    int32 Kinds[int32(EKind::Num)] = {};
    FVector LastEye = FVector::ZeroVector;
    double NextSharp = 0.;     // by the clock of the game, as the loading of pictures goes
    int32 Sharpened = 0;
};
