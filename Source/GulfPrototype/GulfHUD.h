#pragma once
#include "GameFramework/HUD.h"
#include "GulfHUD.generated.h"
class UTexture2D;
struct FPalmWheelArt;
struct FDetailHUD;
class SWidget;
UCLASS()
class GULFPROTOTYPE_API AGulfHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void DrawHUD() override;
    bool DrawRackIcon(int32 Sector, float X, float Y, float W, float H);
    void Label(const FString& Value,float X,float Y,float Scale,FLinearColor Color,bool Center=false);
private:
    /** The picture over the first curtain: the engine's own start shows the same one. */
    TSharedPtr<SWidget> Front;
    void DropFront();

    TSharedPtr<FDetailHUD> Detail;
    void Map(FVector2D Origin, FVector2D Size, bool bLarge);

    bool WeaponWheel(float W,float H,float S);
    bool LauncherReticle(float W,float H,float S);
    void PrepareWheelArt(float S);
    TSharedPtr<FPalmWheelArt> WheelArt;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> WheelTextures;
};
