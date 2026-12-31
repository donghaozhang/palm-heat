#include "PalmPortHud.h"
#include "GulfCharacter.h"
#include "GulfHUD.h"
#include "PalmController.h"
#include "PalmText.h"
#include "PalmWeaponWheel.h"
#include "Application/SlateApplicationBase.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Fonts/SlateFontInfo.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Rendering/SlateRenderer.h"
#include "UObject/UnrealType.h"

namespace
{
const FLinearColor PortCream(.99f,.92f,.72f,1), PortMint(.42f,.86f,.72f,1);
const FLinearColor PortCoral(.99f,.39f,.24f,1), PortDark(.018f,.034f,.046f,.86f);
const FLinearColor PortVeil(.006f,.014f,.022f,1);

struct FPortRow { FName Id; FString Text; };
TArray<FPortRow> GPortRows;
FString GPortFlash;
double GPortFlashFrom = 0., GPortFlashUntil = 0.;
TWeakObjectPtr<UWorld> GPortFlashWorld;

TAutoConsoleVariable<float> CVarPortHudFirstRow(TEXT("palm.Port.HudFirstRow"), 25.f,
    TEXT("Port base: where the first row of the port tracks stands, in HUD units above the top of the status box (rows are 22 apart)."));

TAutoConsoleVariable<float> CVarPortHudFlashY(TEXT("palm.Port.HudFlashY"), .14f,
    TEXT("Port base: how far down the picture the plate of the port's short notice begins, as a share of the picture's height (0 = top, 1 = bottom; at 0.14 its lower edge stays above the weapon wheel's ring)."));

const UCanvas* HudCanvas(const AHUD& HUD)
{
    static const FObjectProperty* Property = FindFProperty<FObjectProperty>(AHUD::StaticClass(), TEXT("Canvas"));
    return Property ? Cast<UCanvas>(Property->GetObjectPropertyValue_InContainer(&HUD)) : nullptr;
}

TSharedRef<FCompositeFont> PortFont()
{
    auto Font=MakeShared<FCompositeFont>(NAME_None, FPaths::ProjectContentDir()/TEXT("PalmHeat/Fonts")/TEXT("BarlowCondensed-SemiBold.ttf"),
        EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    FCompositeSubFont& Cyrillic=Font->SubTypefaces.AddDefaulted_GetRef();
    Cyrillic.CharacterRanges.Add(FInt32Range::Inclusive(0x0400,0x052F));
    Cyrillic.Typeface.AppendFont(NAME_None,FPaths::EngineContentDir()/TEXT("Slate/Fonts/Roboto-Regular.ttf"),
        EFontHinting::Default,EFontLoadingPolicy::LazyLoad);
    PalmText::AddHan(*Font);
    return Font;
}
FVector2D PortTextSize(const FString& English, float Scale)
{
    const FString Value = PalmText::T(English);
    const float Points = FMath::Max(8.f, 16.f * Scale);
    FVector2D Size(Value.Len() * Points * .6f, Points * 1.6f);
    if (FSlateApplicationBase::IsInitialized() && FSlateApplicationBase::Get().GetRenderer())
    {
        static const auto Body = PortFont();
        const TSharedRef<FSlateFontMeasure> Measure = FSlateApplicationBase::Get().GetRenderer()->GetFontMeasureService();
        Size = Measure->Measure(Value, FSlateFontInfo(Body, Points));
    }
    return Size;
}

void PortHudDraw(AHUD* HUD, UCanvas*  )
{
    if (GPortRows.IsEmpty() && GPortFlash.IsEmpty()) return;
    static const bool bWheelOnly = [] { int32 V = 0; return FParse::Value(FCommandLine::Get(), TEXT("-PalmClipHud="), V) && V >= 2; }();
    if (bWheelOnly) return;
    auto* Hud = Cast<AGulfHUD>(HUD);
    if (!Hud || !Hud->bShowHUD || !FApp::CanEverRender()) return;
    const auto* PC = Cast<APalmController>(Hud->GetOwningPlayerController());
    if (!PC || PC->GetScreen() != EPalmScreen::Playing || !PC->ShowsOverlay()) return;
    const AGulfCharacter* Hero = PC->GetHero();
    if (!Hero || Hero->IsDead()) return;
    const UCanvas* Canvas = HudCanvas(*Hud);
    if (!Canvas) return;

    const float W=Canvas->ClipX,H=Canvas->ClipY,S=FMath::Clamp(FMath::Min(W/1400.f,H/850.f),.55f,1.55f);
    const float B=21*S,Height=50*S,Top=H-Height-B;

    float Veil = 0.f;
    if (FPalmWeaponWheel::Enabled())
    {
        FPalmWheelView View;
        Hero->GetWheelView(View);
        Veil = FMath::Clamp(GetDefault<UPalmWeaponSettings>()->Veil * View.Alpha, 0.f, 1.f);
    }
    auto Under = [Veil](const FLinearColor& Color, float Alpha = 1.f)
    {
        FLinearColor Out = FMath::Lerp(Color, PortVeil, Veil);
        Out.A = Color.A * Alpha;
        return Out;
    };
    const float First=CVarPortHudFirstRow.GetValueOnGameThread();

    static const FName Testers[] = { TEXT("DriveCam"), TEXT("HeliFlight") };
    int32 At=0;
    for (const FPortRow& Row : GPortRows) if (Row.Id!=Testers[0] && Row.Id!=Testers[1]) Hud->Label(Row.Text,B,Top-(First+22.f*At++)*S,.86f*S,Under(PortMint));
    if (!GPortFlash.IsEmpty())
    {
        const UWorld* World = Hud->GetWorld();
        const double Now = World ? World->GetRealTimeSeconds() : 0.;
        if (!World || World != GPortFlashWorld.Get() || Now >= GPortFlashUntil) { GPortFlash.Reset(); return; }

        const float Alpha = FMath::Clamp(.4f + .6f * float((Now - GPortFlashFrom) / .12), 0.f, 1.f) * FMath::Clamp(float((GPortFlashUntil - Now) / .3), 0.f, 1.f);
        const float PadX = 16.f * S, PadY = 6.f * S, Widest = W * .94f - 2.f * PadX;
        float Scale = 1.25f * S;
        FString Flash=GPortFlash;
        if (PC->UsesPad() && (Flash.StartsWith(TEXT("V  ·  ")) || Flash.StartsWith(TEXT("C  ·  "))))
        {
            Flash=PalmText::T(Flash);
            Flash.ReplaceInline(TEXT("V  ·  "),TEXT("□  ·  "),ESearchCase::CaseSensitive);
            Flash.ReplaceInline(TEXT("C  ·  "),TEXT("L1  ·  "),ESearchCase::CaseSensitive);
        }
        FVector2D Size = PortTextSize(Flash, Scale);
        if (Size.X > Widest && Size.X > 1.)
        {
            Scale *= Widest / float(Size.X);
            Size = PortTextSize(Flash, Scale);
        }
        const float Wide = FMath::RoundToFloat(float(Size.X) + 2.f * PadX), High = FMath::RoundToFloat(float(Size.Y) + 2.f * PadY);
        const float X0 = FMath::RoundToFloat((W - Wide) * .5f), Y0 = FMath::RoundToFloat(H * FMath::Clamp(CVarPortHudFlashY.GetValueOnGameThread(), 0.f, .9f));
        Hud->DrawRect(Under(PortDark, Alpha), X0, Y0, Wide, High);
        Hud->DrawRect(Under(PortCoral, Alpha), X0, Y0, 3.f * S, High);
        Hud->Label(Flash, W * .5f, Y0 + PadY, Scale, Under(PortCream, Alpha), true);
    }
}

void PortHudWorldGone(UWorld* World, bool, bool)
{

    if (World && World->IsGameWorld()) { GPortRows.Reset(); GPortFlash.Reset(); GPortFlashWorld.Reset(); }
}

struct FPalmPortHudHook
{
    FPalmPortHudHook()
    {
        AHUD::OnHUDPostRender.AddStatic(&PortHudDraw);
        FWorldDelegates::OnWorldCleanup.AddStatic(&PortHudWorldGone);
    }
};
FPalmPortHudHook GPalmPortHudHook;

FAutoConsoleCommandWithWorldAndArgs GPalmPortHudTest(TEXT("palm.Port.HudTest"),
    TEXT("Port base: shows two test rows above the game's rows and a notice for 4 s; a second call takes the two rows away. With a number (0 to 8): so many test rows and a long notice for 6 s; 0 takes rows and notice away."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
    {
        static const FName Ids[] = { FName(TEXT("PortHudTest1")), FName(TEXT("PortHudTest2")), FName(TEXT("PortHudTest3")), FName(TEXT("PortHudTest4")),
            FName(TEXT("PortHudTest5")), FName(TEXT("PortHudTest6")), FName(TEXT("PortHudTest7")), FName(TEXT("PortHudTest8")) };
        static const TCHAR* Keys[] = { TEXT("U"), TEXT("J"), TEXT("T"), TEXT("Y"), TEXT("G"), TEXT("X"), TEXT("Z"), TEXT("I") };
        const bool bCount = Args.Num() > 0;
        const bool bShown = GPortRows.ContainsByPredicate([](const FPortRow& R) { return R.Id == Ids[0]; });
        const int32 Rows = bCount ? FMath::Clamp(FCString::Atoi(*Args[0]), 0, 8) : bShown ? 0 : 2;
        for (int32 I = 0; I < 8; ++I)
            FPalmPortHud::Row(Ids[I], I < Rows ? FString::Printf(TEXT("%s  ·  Port: test row %d"), Keys[I], I + 1) : FString());
        if (bCount && Rows > 0) FPalmPortHud::Flash(TEXT("Port: long test notice  ·  W S pitch  ·  A D pedals  ·  Q E roll  ·  Space up  ·  Ctrl down"), 6.f);
        else if (bCount) FPalmPortHud::Flash(FString(), 0.f);
        else if (Rows > 0) FPalmPortHud::Flash(TEXT("Port: test notice"), 4.f);
        UE_LOG(LogTemp, Display, TEXT("PALM_PORT hud test=%s rows=%d first_row=%.0f flash=%s"), Rows > 0 ? TEXT("on") : TEXT("off"), GPortRows.Num(),
            CVarPortHudFirstRow.GetValueOnGameThread(), GPortFlash.IsEmpty() ? TEXT("none") : bCount ? TEXT("6s") : TEXT("4s"));
    }));
}

void FPalmPortHud::Row(FName Id, const FString& Text)
{
    check(IsInGameThread());
    const int32 At = GPortRows.IndexOfByPredicate([Id](const FPortRow& R) { return R.Id == Id; });
    if (Text.IsEmpty()) { if (At != INDEX_NONE) GPortRows.RemoveAt(At); return; }
    if (At != INDEX_NONE) GPortRows[At].Text = Text; else GPortRows.Add({Id, Text});
}

void FPalmPortHud::Flash(const FString& Text, float Seconds)
{
    check(IsInGameThread());
    UWorld* World = nullptr;
    if (GEngine) for (const FWorldContext& Context : GEngine->GetWorldContexts())
        if (Context.World() && Context.World()->IsGameWorld()) { World = Context.World(); break; }
    if (Text.IsEmpty() || Seconds <= 0.f || !World) { GPortFlash.Reset(); return; }
    const double Now = World->GetRealTimeSeconds();

    if (GPortFlash.IsEmpty() || GPortFlashWorld.Get() != World || Now >= GPortFlashUntil) GPortFlashFrom = Now;
    GPortFlash = Text; GPortFlashWorld = World; GPortFlashUntil = Now + double(Seconds);
}
