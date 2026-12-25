#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/SoftObjectPath.h"
#include "PalmOursWardrobe.generated.h"

class AActor;
class APalmPed;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USkeletalMeshComponent;
class UTexture;
struct FStreamableHandle;

UCLASS()
class GULFPROTOTYPE_API UPalmOursWardrobe : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual bool IsTickable() const override { return bOn; }
    virtual TStatId GetStatId() const override;

    static UPalmOursWardrobe* Of(const UWorld* World);

    bool SetWardrobe(const FString& Name, const TCHAR* Why, bool bSay);

    void StepWardrobe(const TCHAR* Why);

    void SetCast(bool bWanted, const TCHAR* Why, bool bSay);

    void Reload(const TCHAR* Why);

    FString Status() const;

    void Census() const;

private:
    struct FPiece
    {
        int32 Slot = 0;
        TWeakObjectPtr<UMaterialInterface> Was;
        TWeakObjectPtr<UMaterialInstanceDynamic> Ours;
        FString Role, Hex;
    };
    struct FWalker
    {
        TWeakObjectPtr<APalmPed> Ped;
        TWeakObjectPtr<USkeletalMeshComponent> Outfit;
        FSoftObjectPath Own;
        FString Figure;
        FString Dressed;
        TArray<FPiece> Pieces;
        int32 Order = 0;
        int32 CastSlot = 0;
        int32 Twin = 0;
        bool bPolice = false, bFemale = false, bLate = false;
    };

    void OnActorSpawned(AActor* Actor);
    bool Adopt(APalmPed* Ped, bool bHidden);
    FSoftObjectPath Wanted(const FWalker& W) const;
    bool Bring(FWalker& W, bool bMayWait, bool bAgain);
    int32 BringAll(bool bMayWait, bool bAgain);
    void Twins();
    void Undress(FWalker& W);
    void Dress(FWalker& W);
    void AskCast();
    void ReadBook(const TCHAR* Why);
    void Say(const FString& Text) const;
    FString Title() const;
    uint32 Signature() const;
    FSoftObjectPath HeroFigure() const;

    UPROPERTY(Transient) TObjectPtr<UTexture> White;
    bool bWoven = true;         // as palm.Cloth was when everybody was dyed last
    bool bSpread = true;            // palm.Life.Colours, as it was when they were dressed
    TArray<FWalker> Walkers;
    TArray<TWeakObjectPtr<APalmPed>> Fresh;
    TMap<FSoftObjectPath, TSharedPtr<FStreamableHandle>> Loads;
    TArray<FSoftObjectPath> CastMen, CastWomen;
    FSoftObjectPath HeroShows;
    FDelegateHandle SpawnHandle;
    FString Set = TEXT("0");
    bool bOn = false, bCast = false, bStartSaid = false, bSettledSaid = false, bWasHeld = false;
    int32 Men = 0, Women = 0, Pending = 0, Ticks = 0, FreshTicks = 0;
    int32 MadeHidden = 0, MadeSeen = 0, Swaps = 0, Waited = 0, NoTint = 0, CastMissed = 0, LateSwaps = 0;
    double MsHidden = 0., MsSeen = 0., WorstMs = 0., AskedAt = 0., CastInMemoryMs = -1., LastMadeAt = 0.;
};
