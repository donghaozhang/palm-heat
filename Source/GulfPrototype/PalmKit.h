#pragma once

#include "Async/Future.h"
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmKit.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class USkeletalMeshComponent;
class USkinnedMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;

// Who wears it, and what hangs on him.
USTRUCT()
struct FPalmKitWearer
{
    GENERATED_BODY()
    TWeakObjectPtr<USkeletalMeshComponent> Outfit;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Parts;
    TArray<int32> Hats;                                                     // the places of his figure where his own hat is
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> HatWas;     // what hung there while ours is on
    int32 Row = INDEX_NONE;
    int32 Next = 0;             // the piece to be made next
    double Ms = 0.;
    bool bSwat = false, bMade = false, bOn = false, bSeen = false;
    bool bCapped = false;       // our cap sits on his hair
};

// The uniform of the police: cap, badge, name, the arms of the city on the sleeves, the word on the back, a belt with pistol and radio; helmet and vest letters for the
// others. A shirt in blue alone makes nobody an officer. The shapes come from PalmKitShape and are made once for each figure, behind the black picture of the start; they hang
// on the bones that move the cloth under them and cost nothing else. Nobody wears them who was not dressed as police.
UCLASS()
class GULFPROTOTYPE_API UPalmKit : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    /** palm.PoliceKit. 0: no kit, and other figures for new officers, as before. */
    static bool IsOn();
    /** This figure is police. Hats: where his own hat is, which has to go under ours. */
    static void Equip(USkeletalMeshComponent* Outfit, bool bSwat, const TArray<int32>& Hats);
    /** From this height on, in the pose the figure was made in, the hair is under a cap and nobody should see it. 0: he wears none. */
    static float HairEnds(const USkinnedMeshComponent* Outfit);
    /** Badge, letters and belt hang on him: they are stiff, and the shirt under them must not swell or swing. */
    static bool Wears(const USkinnedMeshComponent* Outfit);

    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }
    virtual TStatId GetStatId() const override;
    FString Status() const;

private:
    enum class EPiece : uint8 { Head, Torso, Left, Right, Belt, Num };
    struct FDrawn;
    void Draw();
    bool Paint();
    UStaticMesh* Shape(int32 Row, EPiece Piece, bool bSwat);
    void Ahead();
    void Make(FPalmKitWearer& Who, bool bAll);
    void Show(FPalmKitWearer& Who, bool bOn);

    UPROPERTY(Transient) TArray<FPalmKitWearer> Wearers;
    UPROPERTY(Transient) TMap<int32, TObjectPtr<UStaticMesh>> Shapes;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Paints;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> Pictures;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> Hidden;
    TFuture<TSharedPtr<FDrawn>> Drawing;
    bool bDrawn = false, bPainted = false, bFailed = false, bWasOn = false, bWasWoven = false, bLooked = false, bAhead = false;
    int32 Triangles = 0;
    double MakeMs = 0., Worst = 0.;
};
