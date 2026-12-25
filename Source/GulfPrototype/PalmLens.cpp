#include "PalmLens.h"
#include "PalmCityState.h"
#include "PalmController.h"
#include "PalmMap.h"
#include "PalmText.h"
#include "PalmTwin.h"
#include "PalmWeaponWheel.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Fonts/CompositeFont.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmLens, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarLens(TEXT("palm.Lens"), 1, TEXT("1 = the film camera has a lens: focus, a hand, bars, slow time, and the ground shakes after a blast. 0 = none of it."));
TAutoConsoleVariable<int32> CVarFocus(TEXT("palm.Lens.Focus"), 1, TEXT("1 = in the film pictures the background is out of focus; where the frames come late only that of the long lenses. 2 = of all of them, however late. 0 = everything is sharp."));
TAutoConsoleVariable<float> CVarSqueeze(TEXT("palm.Lens.Squeeze"), 1.5f, TEXT("How much higher than wide a lamp swims in the background of a film picture, as with the lenses of the cinema. 1 = round. It costs nothing."));
TAutoConsoleVariable<int32> CVarHand(TEXT("palm.Lens.Hand"), 1, TEXT("1 = the film camera is held by hand. 0 = it stands still."));
TAutoConsoleVariable<int32> CVarBars(TEXT("palm.Lens.Bars"), 1, TEXT("1 = the film pictures are as wide as in the cinema, with black above and below. 0 = they fill the screen."));
TAutoConsoleVariable<int32> CVarSlow(TEXT("palm.Lens.Slow"), 1, TEXT("0 = time never slows down for the picture. 1 = only in the film pictures. 2 = in the player's own view, too."));
TAutoConsoleVariable<int32> CVarRumble(TEXT("palm.Lens.Rumble"), 1, TEXT("1 = after a blast or when a house comes down the picture shakes for a while, less the further off it is. 0 = it does not."));

TAutoConsoleVariable<int32> CVarAtOnce(TEXT("palm.Lens.AtOnce"), 1, TEXT("1 = the first frame after a cut has the bars, the light and the focus of its picture already, and the first of his own view has none of them. 0 = they come and go one frame later."));

TAutoConsoleVariable<float> CVarGrade(TEXT("palm.Lens.Grade"), 1.f, TEXT("How much more colour and contrast the film pictures have than the player's own view: warm light, cool shade, darker corners. 0 = the same as his."));

constexpr float Sensor = 24.576f;       // the engine's own, in millimetres
constexpr double Far = 9000.;           // no shaking from further away
constexpr float SlowIn = .12f;

float Smooth(double T) { const double X = FMath::Clamp(T, 0., 1.); return float(X * X * (3. - 2. * X)); }

TSharedRef<FCompositeFont> LensFont()
{
    static const TSharedRef<FCompositeFont> Its = []
    {
        TSharedRef<FCompositeFont> Font = MakeShared<FCompositeFont>(NAME_None, FPaths::ProjectContentDir() / TEXT("PalmHeat/Fonts/BarlowCondensed-SemiBold.ttf"),
            EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
        PalmText::AddHan(*Font);
        return Font;
    }();
    return Its;
}
}

// ---- what is drawn over the picture

class SPalmLensVeil : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SPalmLensVeil) {}
    SLATE_END_ARGS()
    void Construct(const FArguments&) { SetVisibility(EVisibility::HitTestInvisible); SetCanTick(false); }

    /** InFrom: the film has the window from here on to the right, as a share of its width. */
    void Set(float InBars, float InBlack, const FString& InBig, const FString& InSmall, float InInk, float InFrom)
    {
        if (Bars == InBars && Black == InBlack && Ink == InInk && Big == InBig && Small == InSmall && From == InFrom) return;
        Bars = InBars; Black = InBlack; Big = InBig; Small = InSmall; Ink = InInk; From = InFrom;
        Invalidate(EInvalidateWidgetReason::Paint);
    }

    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(16., 16.); }

    virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Its, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
    {
        const FVector2D All = FVector2D(Its.GetLocalSize()), Size(All.X * (1. - From), All.Y);
        const double Left = All.X * From;
        const FSlateBrush* const Plain = FCoreStyle::Get().GetBrush("WhiteBrush");
        const auto Box = [&](double X, double Wide, double Top, double High, const FLinearColor& Colour)
        {
            FSlateDrawElement::MakeBox(Out, Layer, Its.ToPaintGeometry(FVector2f(float(Wide), float(High)), FSlateLayoutTransform(FVector2f(float(X), float(Top)))), Plain, ESlateDrawEffect::None, Colour);
        };
        const double High = FMath::Max(0., (Size.Y - Size.X / 2.39) * .5), Shown = High * Bars;
        if (Shown > .5) { Box(Left, Size.X, 0., Shown, FLinearColor::Black); Box(Left, Size.X, Size.Y - Shown, Shown + 1., FLinearColor::Black); }
        if (Black > .001f) Box(0., All.X, 0., Size.Y, FLinearColor(0.f, 0.f, 0.f, Black));
        if (Ink > .001f)
        {
            const auto Words = [&](const FString& Text, double Tall, double Top)
            {
                if (Text.IsEmpty()) return;
                const FSlateFontInfo Font(LensFont(), FMath::Max(8.f, float(Size.Y * Tall)));
                for (int32 Pass = 0; Pass < 2; ++Pass)      // its shadow first
                {
                    const float Off = Pass ? 0.f : float(Size.Y * .0022);
                    const FLinearColor Colour = Pass ? FLinearColor(.98f, .89f, .67f, Ink) : FLinearColor(0.f, 0.f, 0.f, Ink * .6f);
                    FSlateDrawElement::MakeText(Out, Layer + 1 + Pass, Its.ToPaintGeometry(FVector2f(float(Size.X), float(Size.Y * Tall * 2.)),
                        FSlateLayoutTransform(FVector2f(float(Left + Size.X * .06) + Off, float(Size.Y * Top) + Off))), Text, Font, ESlateDrawEffect::None, Colour);
                }
            };
            Words(Big, .058, .69);
            Words(Small, .024, .79);
        }
        return Layer + 2;
    }

private:
    float Bars = 0.f, Black = 0.f, Ink = 0.f, From = 0.f;
    FString Big, Small;
};

// ---- the modifier

bool UPalmLensModifier::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
    if (UPalmLens* const Lens = UPalmLens::Of(GetWorld())) Lens->Move(InOutPOV, bPlain);
    Fov = InOutPOV.FOV;
    return Super::ModifyCamera(DeltaTime, InOutPOV);        // which asks for the rest of the look
}

void UPalmLensModifier::ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings)
{
    const UPalmLens* const Lens = UPalmLens::Of(GetWorld());
    PostProcessBlendWeight = 0.f;
    if (!Lens) return;
    const bool bLook = !bPlain && Lens->HasLook();
    FPostProcessSettings& S = PostProcessSettings;
    if (bLook && Lens->Focus > 60.f && Lens->Look.Blur >= .0015f && !Lens->bSharp && CVarFocus.GetValueOnGameThread() != 0)
    {
        // The f-stop that makes a far point as wide as asked, from this lens at this distance.
        const float Mm = Sensor * .5f / FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Fov, 4.f, 150.f)) * .5f), Away = FMath::Max(Lens->Focus * 10.f, Mm * 1.5f);
        S.bOverride_DepthOfFieldEnabled = S.bOverride_DepthOfFieldFocalDistance = S.bOverride_DepthOfFieldFstop = S.bOverride_DepthOfFieldSensorWidth = true;
        S.DepthOfFieldEnabled = true;
        S.DepthOfFieldFocalDistance = Lens->Focus;
        S.DepthOfFieldFstop = FMath::Clamp(Mm * Mm / ((Away - Mm) * Lens->Look.Blur * Sensor), .7f, 22.f);
        S.DepthOfFieldSensorWidth = Sensor;
        if (const float Squeeze = FMath::Clamp(CVarSqueeze.GetValueOnGameThread(), 1.f, 2.f); Squeeze > 1.f)       // as wide as before, and higher: only what is bright shows it
        {
            S.bOverride_DepthOfFieldSqueezeFactor = true;
            S.DepthOfFieldSqueezeFactor = Squeeze;
        }
        PostProcessBlendWeight = 1.f;
    }
    // What is set here takes the place of the same number in the look of the city, so only numbers which that leaves alone are used: the engine puts them on top of its own.
    const float Grade = bLook ? FMath::Clamp(CVarGrade.GetValueOnGameThread(), 0.f, 3.f) : 0.f;
    if (Grade > 0.f)
    {
        S.bOverride_ColorSaturationMidtones = S.bOverride_ColorContrastMidtones = S.bOverride_ColorContrastShadows = true;
        S.bOverride_ColorGammaHighlights = S.bOverride_ColorGammaShadows = S.bOverride_VignetteIntensity = true;
        S.bOverride_ColorOffset = S.bOverride_ColorOffsetMidtones = S.bOverride_ColorOffsetHighlights = true;
        // By day the haze lies over the blacks, and they are put back where they belong; at night there is nothing to take away.
        const double Day = 1. - FMath::Clamp(double(PalmCity::Dark(Lens)), 0., 1.);
        // The evenings of the weather have half the haze and deep blacks already: there a little is enough, or whoever stands in the shade is a black shape.
        const bool bClear = PalmCity::Now(Lens).bWeather;
        S.ColorSaturationMidtones = FVector4(1., 1., 1., 1. + FMath::Lerp(.1, bClear ? .12 : .18, Day) * Grade);
        S.ColorContrastMidtones = FVector4(1., 1., 1., 1. + FMath::Lerp(.07, bClear ? .1 : .2, Day) * Grade);
        S.ColorContrastShadows = FVector4(1., 1., 1., 1. + FMath::Lerp(bClear ? .02 : .05, bClear ? .05 : .28, Day) * Grade);
        // The city has an offset of its own in the shadows. The engine adds the one for everything to it, so that one goes down, and the rest is lifted back by as much.
        const double Down = (bClear ? .003 : .016) * Day * FMath::Min(Grade, 1.5f);
        S.ColorOffset = FVector4(0., 0., 0., -Down);
        S.ColorOffsetMidtones = S.ColorOffsetHighlights = FVector4(0., 0., 0., Down);
        S.ColorGammaHighlights = FVector4(1. + .035 * Grade, 1., 1. - .045 * Grade, 1.);
        S.ColorGammaShadows = FVector4(1. - .03 * Grade, 1., 1. + .035 * Grade, 1.);
        S.VignetteIntensity = FMath::Lerp(.29f, .4f, FMath::Min(1.f, Grade));
        PostProcessBlendWeight = 1.f;
    }
    if (bLook && Lens->Look.Vignette >= 0.f)
    {
        S.bOverride_VignetteIntensity = true;
        S.VignetteIntensity = Lens->Look.Vignette;
        PostProcessBlendWeight = 1.f;
    }
    const bool bIris = Lens->Clock < Lens->IrisAt + Lens->IrisLasts;
    if ((bIris || (bLook && FMath::Abs(Lens->Gain - 1.f) > .004f)) && !FPalmWeaponWheel::Holds())        // the wheel has the light while it is open
    {
        const float Gain = (bLook ? Lens->Gain : 1.f) * (bIris ? FMath::Lerp(Lens->IrisFrom, 1.f, Smooth((Lens->Clock - Lens->IrisAt) / Lens->IrisLasts)) : 1.f);
        S.bOverride_ColorGain = true;
        S.ColorGain = FVector4(Gain, Gain, Gain, 1.);
        PostProcessBlendWeight = 1.f;
    }
}

void UPalmLens::Move(FMinimalViewInfo& View, bool bPlain)
{
    const bool bLook = !bPlain && HasLook();
    const float Narrow = FMath::Clamp(View.FOV / 50.f, .1f, 1.4f);      // a long lens shows every tremble larger
    if (bLook && Look.Hand > 0.f && CVarHand.GetValueOnGameThread() != 0)
    {
        const auto Sway = [this](float Shift)
        {
            const float T = float(FMath::Fmod(Clock, 4096.));
            return FMath::PerlinNoise1D(T * .35f + Shift) * .62f + FMath::PerlinNoise1D(T * .9f + Shift * 1.7f) * .28f + FMath::PerlinNoise1D(T * 2.3f + Shift * 2.3f) * .1f;
        };
        const float Much = Look.Hand * Narrow;
        View.Rotation.Pitch += Sway(11.3f) * .44f * Much;
        View.Rotation.Yaw += Sway(47.9f) * .44f * Much;
        View.Rotation.Roll += Sway(83.1f) * .24f * Much;
        View.Location += FVector(0., Sway(131.7f), Sway(171.3f)) * 1.6 * Look.Hand;
    }
    float Shake = 0.f;
    for (const FQuake& Each : Quakes)
    {
        const double Away = FVector::Dist(Each.Where, View.Location), Since = Clock - Each.At - Away / 34000.;
        if (Since < 0. || Since > Each.Lasts * 5. || Away > Far) continue;
        Shake += Each.Power * float(FMath::Square(1. - Away / Far) * FMath::Exp(-Since / Each.Lasts) * FMath::Min(1., Since / .04));
    }
    if (Shake > .004f)
    {
        const float T = float(FMath::Fmod(Clock, 4096.)), Most = (bLook ? .8f : .45f) * FMath::Min(1.f, Shake) * FMath::Min(1.f, Narrow);
        View.Rotation.Pitch += FMath::Sin(T * UE_TWO_PI * 11.7f) * FMath::PerlinNoise1D(T * 6.f + 5.f) * 1.8f * Most;
        View.Rotation.Yaw += FMath::PerlinNoise1D(T * 12.3f + 61.f) * .9f * Most;
        View.Rotation.Roll += FMath::PerlinNoise1D(T * 9.7f + 97.f) * 1.1f * Most;
    }
}

// ---- the lens

bool UPalmLens::HasLook() const { return LookFrame != 0 && GFrameCounter <= LookFrame + 2; }

void UPalmLens::Wish(const FPalmLensLook& To)
{
    if (CVarLens.GetValueOnGameThread() == 0) return;
    const bool bNew = To.bCut || !HasLook();
    if (bNew)
    {
        Focus = To.FocusCm;
        Gain = To.Gain;
        bSnap = true;
        bSharp = To.Blur < .0045f && CVarFocus.GetValueOnGameThread() == 1 && PalmCity::Now(this).Late > .35f;      // settled at the cut, so nothing changes while one looks
        const float Mm = To.FocusCm * .01f;
        if (To.FocusCm > 0.f && To.Blur > 0.f && !bSharp) UE_LOG(LogPalmLens, Display, TEXT("PALM_LENS focus on m=%.1f blur=%.4f hand=%.2f squeeze=%.2f"), Mm, To.Blur, To.Hand, FMath::Clamp(CVarSqueeze.GetValueOnGameThread(), 1.f, 2.f));
    }
    Look = To;
    LookFrame = GFrameCounter;
    if (bNew) AtOnce();
}

void UPalmLens::Cut()
{
    LookFrame = 0;
    bSnap = true;
    AtOnce();
}

bool UPalmLens::IsAway(const APlayerController* PC) const
{
    const APalmController* const Palm = Cast<APalmController>(PC);
    return CVarLens.GetValueOnGameThread() == 0 || !PC || GetWorld()->IsPaused() || (Palm && Palm->GetScreen() != EPalmScreen::Playing) || UPalmMapStage::Cover(GetWorld()) > 0.f;
}

void UPalmLens::Works(const APlayerController* PC)
{
    const bool bOn = CVarLens.GetValueOnGameThread() != 0;
    bool bWork = bOn && Clock < IrisAt + IrisLasts;
    for (const FQuake& Each : Quakes) bWork |= bOn && Clock < Each.At + Each.Lasts * 5. + .3;
    const bool bLook = bOn && HasLook();
    const APlayerController* const Twin = UPalmTwin::Eye(GetWorld());
    Put(PC, Modifier, Twin != nullptr, bWork || (bLook && !Twin));
    if (Twin) Put(Twin, TwinModifier, false, bWork || bLook);
}

void UPalmLens::Put(const APlayerController* PC, TWeakObjectPtr<UPalmLensModifier>& Kept, bool bPlain, bool bWork)
{
    APlayerCameraManager* const Manager = PC ? PC->PlayerCameraManager.Get() : nullptr;
    if (!Manager) return;
    if (Kept.IsValid() && Kept->GetOuter() != Manager) Kept = nullptr;
    if (bWork && !Kept.IsValid()) Kept = Cast<UPalmLensModifier>(Manager->AddNewCameraModifier(UPalmLensModifier::StaticClass()));
    UPalmLensModifier* const Its = Kept.Get();
    if (!Its) return;
    Its->bPlain = bPlain;
    if (Its->IsDisabled() == bWork)
    {
        if (bWork) Its->EnableModifier(); else Its->DisableModifier(true);
    }
}

// Whoever cuts does it after this has had its turn in the frame, and before the engine asks for the camera. Without this the first frame of every picture was
// as high and as pale as his own view.
void UPalmLens::AtOnce()
{
    if (CVarAtOnce.GetValueOnGameThread() == 0) return;
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    TGuardValue<float> Still(Step, 0.f);            // a fade has had its step in this frame
    Works(PC);
    Draw(IsAway(PC));
}

void UPalmLens::Rumble(const FVector& Where, float Power, float Lasts)
{
    if (CVarLens.GetValueOnGameThread() == 0 || CVarRumble.GetValueOnGameThread() == 0) return;
    Quakes[NextQuake] = {Where, Power, FMath::Max(.1f, Lasts), Clock};
    NextQuake = (NextQuake + 1) % UE_ARRAY_COUNT(Quakes);
}

bool UPalmLens::Slow(float Rate, float Seconds, const TCHAR* Why, float Back)
{
    const int32 May = CVarSlow.GetValueOnGameThread();
    UWorld* const World = GetWorld();
    if (CVarLens.GetValueOnGameThread() == 0 || May == 0 || (May == 1 && (!HasLook() || UPalmTwin::Eye(World))) || bSlows || bOwes || FPalmWeaponWheel::Holds() || World->IsPaused()) return false;
    SlowRate = FMath::Clamp(Rate, .1f, 1.f);
    SlowAt = Clock;
    SlowFor = FMath::Clamp(Seconds, .1f, 8.f);
    SlowBack = FMath::Max(.05f, Back);
    bSlows = true;
    PalmCity::Write(World).bSlow = true;
    UGameplayStatics::SetGlobalPitchModulation(World, FMath::Lerp(1.f, .6f, 1.f - SlowRate), .15f);
    UE_LOG(LogPalmLens, Display, TEXT("PALM_LENS slow rate=%.2f s=%.1f why=%s"), SlowRate, Seconds, Why);
    return true;
}

void UPalmLens::Iris(float From, float Seconds)
{
    if (CVarLens.GetValueOnGameThread() == 0) return;
    IrisFrom = FMath::Clamp(From, 0.f, 4.f);
    IrisAt = Clock;
    IrisLasts = FMath::Max(.05f, Seconds);
}

void UPalmLens::Fade(float To, float Seconds)
{
    if (CVarLens.GetValueOnGameThread() == 0) return;
    BlackTo = FMath::Clamp(To, 0.f, 1.f);
    BlackPace = 1.f / FMath::Max(.01f, Seconds);
}

void UPalmLens::Title(const FString& InBig, const FString& InSmall, float Seconds)
{
    if (CVarLens.GetValueOnGameThread() == 0) return;
    Big = InBig;
    Small = InSmall;
    TitleAt = Clock;
    TitleLasts = FMath::Max(1.f, Seconds);
}

void UPalmLens::Give(const TCHAR* Why)
{
    if (!bSlows && !bOwes) return;
    bSlows = bOwes = false;
    UWorld* const World = GetWorld();
    if (!World) return;
    UGameplayStatics::SetGlobalTimeDilation(World, 1.f);
    UGameplayStatics::SetGlobalPitchModulation(World, 1.f, .25f);
    PalmCity::Write(World).bSlow = false;
    UE_LOG(LogPalmLens, Display, TEXT("PALM_LENS time back why=%s"), Why);
}

void UPalmLens::Time(bool bGiveBack)
{
    if (!bSlows && !bOwes) return;
    if (FPalmWeaponWheel::Holds()) { bSlows = false; bOwes = true; return; }        // it has noted the slow speed and will put that back
    if (bOwes) return Give(TEXT("wheel"));
    const double Past = Clock - SlowAt;
    if (bGiveBack) return Give(TEXT("view"));
    if (Past >= SlowFor + SlowBack) return Give(TEXT("over"));
    const float Part = FMath::Min(Smooth(Past / SlowIn), 1.f - Smooth((Past - SlowFor) / SlowBack));
    UGameplayStatics::SetGlobalTimeDilation(GetWorld(), FMath::Lerp(1.f, SlowRate, Part));
}

void UPalmLens::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    UWorld* const World = GetWorld();
    APlayerController* const PC = World->GetFirstPlayerController();
    Step = float(FMath::Min(FApp::GetDeltaTime(), .1));
    if (!World->IsPaused()) Clock += Step;
    const bool bAway = IsAway(PC);

    PalmCity::Since(World, Seen, [this](const FPalmEvent& E)
    {
        if (E.Kind == EPalmEvent::Blast) Rumble(E.Where, E.Power);
        else if (E.Kind == EPalmEvent::Collapse) Rumble(E.Where, 1.3f * E.Power, 1.6f);
    });
    Time(bAway || (CVarSlow.GetValueOnGameThread() == 1 && !HasLook()) || CVarSlow.GetValueOnGameThread() == 0);

    if (HasLook() && Look.FocusCm > 0.f && Focus > 0.f)
    {
        const float Most = FMath::Pow(8.f, Step), Glide = FMath::Lerp(Focus, Look.FocusCm, 1.f - FMath::Exp(-9.f * Step));       // a hand on the ring, and not a machine
        Focus = FMath::Clamp(Glide, Focus / Most, Focus * Most);
    }
    else Focus = HasLook() ? Look.FocusCm : 0.f;
    Gain += ((HasLook() ? FMath::Clamp(Look.Gain, .5f, 2.f) : 1.f) - Gain) * (1.f - FMath::Exp(-1.6f * Step));     // as an eye gets used to it

    Works(PC);
    Draw(bAway);
}

void UPalmLens::Draw(bool bAway)
{
    const float Wanted = !bAway && HasLook() && CVarBars.GetValueOnGameThread() != 0 ? Look.Bars : 0.f;
    Bars = bAway || bSnap ? Wanted : FMath::FInterpConstantTo(Bars, Wanted, Step, 2.2f);
    bSnap = false;
    if (bAway) { Black = BlackTo = 0.f; TitleLasts = 0.; }
    else Black = FMath::FInterpConstantTo(Black, BlackTo, Step, BlackPace);
    const double Past = Clock - TitleAt;
    const float Ink = Past < TitleLasts ? Smooth(Past / .7) * Smooth((TitleLasts - Past) / .7) : 0.f;

    UGameViewportClient* const Window = GetWorld()->GetGameViewport();
    const bool bShows = Bars > .001f || Black > .001f || BlackTo > .001f || Past < TitleLasts;
    if (!Window || !FApp::CanEverRender()) return;
    if (bShows && !Veil.IsValid())
    {
        Veil = SNew(SPalmLensVeil);
        Window->AddViewportWidgetContent(Veil.ToSharedRef(), 40);
    }
    if (!Veil.IsValid()) return;
    if (bShows) return Veil->Set(Bars, Black, Big, Small, Ink, UPalmTwin::Eye(GetWorld()) ? .5f : 0.f);
    Window->RemoveViewportWidgetContent(Veil.ToSharedRef());
    Veil.Reset();
}

void UPalmLens::Deinitialize()
{
    if (UWorld* const World = GetWorld())
    {
        if (bSlows || bOwes) Give(TEXT("end"));
        if (UGameViewportClient* const Window = World->GetGameViewport(); Window && Veil.IsValid()) Window->RemoveViewportWidgetContent(Veil.ToSharedRef());
    }
    Veil.Reset();
    Super::Deinitialize();
}

// ---- to look at one thing by itself

static FAutoConsoleCommandWithWorldAndArgs GPalmLensTry(TEXT("palm.Lens.Try"),
    TEXT("palm.Lens.Try slow [rate] [seconds] | rumble [power] | fade [to] [seconds] | iris [from] [seconds] | title words: one thing of the lens by itself"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
    {
        UPalmLens* const Lens = UPalmLens::Of(World);
        const APawn* const Pawn = World && World->GetFirstPlayerController() ? World->GetFirstPlayerController()->GetPawn() : nullptr;
        if (!Lens || !A.Num()) return;
        const auto Number = [&A](int32 I, float Else) { return A.IsValidIndex(I) ? FCString::Atof(*A[I]) : Else; };
        if (A[0] == TEXT("slow")) Lens->Slow(Number(1, .3f), Number(2, 1.8f), TEXT("asked"));
        else if (A[0] == TEXT("rumble") && Pawn) Lens->Rumble(Pawn->GetActorLocation() + FVector(1500., 0., 0.), Number(1, 1.f));
        else if (A[0] == TEXT("fade")) Lens->Fade(Number(1, 1.f), Number(2, 1.f));
        else if (A[0] == TEXT("iris")) Lens->Iris(Number(1, .2f), Number(2, 1.f));
        else if (A[0] == TEXT("title"))
        {
            FString Words, Under;
            for (int32 I = 1; I < A.Num(); ++I) Words += (I > 1 ? TEXT(" ") : TEXT("")) + A[I];
            if (!Words.Split(TEXT("|"), &Words, &Under)) Under.Reset();
            Lens->Title(Words.TrimStartAndEnd(), Under.TrimStartAndEnd(), 4.f);
        }
    }));
