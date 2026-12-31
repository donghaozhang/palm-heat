// Included by PalmVehicle.cpp after the pilot. Coordinates in centimetres in
// ModelRoot space, not screen rectangles. Only the SU7 has this switch rail.
#include "Components/PointLightComponent.h"
#include "Camera/CameraTypes.h"

struct FPalmSU7Console
{
    enum EKey : int32 { Display, Mood, Vents, Sound, Horn, Pilot, Map, KeyCount };
    struct FSwitch
    {
        FVector Centre;
        const TCHAR* English;
        const TCHAR* Chinese;
        double Angle;
    };
    static const FSwitch& Key(int32 Index)
    {
        // The tablet is canted toward the driver. The three physical keys
        // sit on the rail below it. The steering hub is at 47,-40,89.5.
        static const FSwitch Keys[] = {
            { {58.8, -1.5, 92.9}, TEXT("Display"), TEXT("中控屏"), 7.2 },
            { {55.5, 10.2, 80.0}, TEXT("Cabin light"), TEXT("氛围灯"), 4.4 },
            { {55.5, -7.3, 80.0}, TEXT("Vent fan"), TEXT("空调风量"), 4.4 },
            { {53.8,  0.0, 80.0}, TEXT("Soundscape"), TEXT("车载音景"), 3.4 },
            { {43.5,-40.0, 90.0}, TEXT("Horn"), TEXT("喇叭"), 7.5 },
            { {44.8,-51.0, 90.1}, TEXT("Pilot"), TEXT("辅助驾驶"), 5.8 },
            { {57.6, 12.0, 93.3}, TEXT("Navigation"), TEXT("目的地"), 5.5 }
        };
        static_assert(UE_ARRAY_COUNT(Keys)==KeyCount);
        return Keys[Index];
    }

    bool bVisible=false, bInspect=false, bTrack=false, bMagnify=false;
    int32 Choice=Display, Light=0, Fan=0, Audio=0;
    float Lens=0.f;
    double Pressed=-10.;
    TWeakObjectPtr<UPointLightComponent> Footwell, Reading;
    TWeakObjectPtr<UAudioComponent> Blower, Waves;

    void Leave()
    {
        bInspect=bTrack=bMagnify=false;
        Choice=Display;
    }
    static void Illuminate(USceneComponent& Root, TWeakObjectPtr<UPointLightComponent>& Ref,
                           FVector Position, float Radius, FLinearColor Colour, float Intensity)
    {
        UPointLightComponent* Lamp=Ref.Get();
        if (!Lamp)
        {
            Lamp=NewObject<UPointLightComponent>(Root.GetOwner(),NAME_None,RF_Transient);
            Lamp->SetMobility(EComponentMobility::Movable);
            Lamp->SetupAttachment(&Root);
            Lamp->SetRelativeLocation(Position);
            Lamp->bUseInverseSquaredFalloff=false;
            Lamp->InverseExposureBlend=1.f;
            Lamp->SetCastShadows(false);
            Lamp->SetAttenuationRadius(Radius);
            Lamp->SetSourceRadius(5.f);
            Lamp->SetSpecularScale(.25f);
            Lamp->IndirectLightingIntensity=0.f;
            Lamp->VolumetricScatteringIntensity=0.f;
            Lamp->bAffectTranslucentLighting=false;
            Lamp->SetIntensity(0.f);
            Lamp->RegisterComponent();
            Ref=Lamp;
        }
        Lamp->SetLightColor(Colour);
        Lamp->SetIntensity(Intensity);
        Lamp->SetVisibility(Intensity>0.f);
    }
    void ChangeLight(USceneComponent& Root)
    {
        Light=(Light+1)%4;
        const FLinearColor Tint=Light==1 ? FLinearColor(.025f,.54f,1.f)
            : Light==2 ? FLinearColor(1.f,.22f,.035f) : FLinearColor(1.f,.85f,.65f);
        Illuminate(Root,Footwell,FVector(32.,-8.,74.),62.f,Tint,Light==0 ? 0.f : Light==3 ? 2.f : 6.f);
        Illuminate(Root,Reading,FVector(16.,-30.,121.),86.f,Tint,Light==0 ? 0.f : Light==3 ? 7.f : 2.6f);
    }
    static void Volume(USceneComponent& Root, TWeakObjectPtr<UAudioComponent>& Ref,
                       const TCHAR* Sample, int32& Level, float Gain, float Step)
    {
        UAudioComponent* Voice=Ref.Get();
        if (!Voice)
        {
            Voice=UPalmSound::Loop(&Root,FName(Sample));
            if (!Voice) { Level=0; return; }
            Voice->bAllowSpatialization=false;
            Voice->SoundClassOverride=UPalmSound::Inside();
            Ref=Voice;
        }
        Level=(Level+1)%4;
        if (Level==0) { Voice->FadeOut(.15f,0.f); return; }
        Voice->SetPitchMultiplier(1.f+Step*(Level-2));
        Voice->SetVolumeMultiplier(Level*Gain);
        if (!Voice->IsPlaying() || Level==1) Voice->FadeIn(.12f);
    }
};

void APalmVehicle::ResetConsole()
{
    if (!CabinPanel) return;
    if (auto* Part=CabinPanel->Footwell.Get()) Part->DestroyComponent();
    if (auto* Part=CabinPanel->Reading.Get()) Part->DestroyComponent();
    if (auto* Part=CabinPanel->Blower.Get()) Part->DestroyComponent();
    if (auto* Part=CabinPanel->Waves.Get()) Part->DestroyComponent();
    CabinPanel.Reset();
}

bool APalmVehicle::UsingConsole() const
{
    return CabinPanel && CabinPanel->bInspect;
}

void APalmVehicle::AimConsole(const FVector& Eye, FVector2D Stick, float Dt, float Down, float& Yaw, float& Pitch)
{
    FPalmSU7Console& Panel=*CabinPanel;
    if (Stick.SizeSquared()>.0025) Panel.bTrack=false;
    if (!Panel.bTrack || Panel.Choice<0) return;
    const FRotator Direction=(Panel.Key(Panel.Choice).Centre-Eye).Rotation();
    const float Alpha=1.f-FMath::Exp(-12.f*FMath::Max(Dt,0.f));
    Yaw=FMath::Lerp(Yaw,float(Direction.Yaw),Alpha);
    Pitch=FMath::Lerp(Pitch,float(Direction.Pitch)+Down,Alpha);
}

void APalmVehicle::ReadConsoleView(bool Inside, float Dt, FMinimalViewInfo& View)
{
    if (!CabinPanel && !Inside) return;
    if (!CabinPanel) CabinPanel=MakeShared<FPalmSU7Console>();
    FPalmSU7Console& Panel=*CabinPanel;
    Panel.bVisible=Inside;
    if (!Inside)
    {
        Panel.Leave();
        Panel.Lens=0.f;
        return;
    }
    if (Panel.bInspect && !Panel.bTrack)
    {
        // Test the actual view ray, including the lean and pitch of the
        // suspension. Whichever icon is nearest to the sight wins.
        const FTransform Frame=ModelRoot->GetComponentTransform();
        const FVector Origin=Frame.InverseTransformPosition(View.Location);
        const FVector Axis=Frame.InverseTransformVectorNoScale(View.Rotation.Vector());
        int32 Best=INDEX_NONE;
        double BestDot=-1.;
        for (int32 I=0; I<FPalmSU7Console::KeyCount; ++I)
        {
            const auto& K=Panel.Key(I);
            const double Dot=FVector::DotProduct((K.Centre-Origin).GetSafeNormal(),Axis);
            if (Dot>BestDot && Dot>FMath::Cos(FMath::DegreesToRadians(K.Angle)))
            {
                BestDot=Dot;
                Best=I;
            }
        }
        Panel.Choice=Best;
        if (Best!=FPalmSU7Console::Display) Panel.bMagnify=false;
    }
    Panel.Lens=FMath::FInterpTo(Panel.Lens,Panel.bMagnify ? 1.f : 0.f,Dt,9.f);
    View.FOV=FMath::Lerp(View.FOV,FMath::Min(39.f,View.FOV),Panel.Lens);
}

bool APalmVehicle::HandleCabinKey(FKey Key, bool& bOpenMap)
{
    bOpenMap=false;
    if (!Driver || IsBoarding() || !CabinPanel || !CabinPanel->bVisible || !ModelRoot) return false;
    using C=FPalmSU7Console;
    C& Panel=*CabinPanel;
    const bool Action=Key==EKeys::Gamepad_RightShoulder || Key==EKeys::E;
    if (!Panel.bInspect)
    {
        if (!Action) return false;
        Panel.bInspect=Panel.bTrack=true;
        Panel.Choice=C::Display;
        UE_LOG(LogTemp,Display,TEXT("PALM_CABIN open id=SU7"));
        return true;
    }
    if (Key==EKeys::Gamepad_FaceButton_Right || Key==EKeys::RightMouseButton || Key==EKeys::BackSpace ||
        Key==EKeys::Home || Key==EKeys::Gamepad_RightThumbstick)
    {
        Panel.Leave();
        FPalmDriveCamPort::Center(*this);
        UE_LOG(LogTemp,Display,TEXT("PALM_CABIN close"));
        return true;
    }
    const int32 Step=(Key==EKeys::Right || Key==EKeys::Gamepad_DPad_Right)-
                     (Key==EKeys::Left || Key==EKeys::Gamepad_DPad_Left);
    if (Step)
    {
        Panel.Choice=Panel.Choice<0 ? C::Display : (Panel.Choice+Step+C::KeyCount)%C::KeyCount;
        Panel.bTrack=true;
        Panel.bMagnify=false;
        Panel.Pressed=-10.;
        UE_LOG(LogTemp,Display,TEXT("PALM_CABIN select %s"),C::Key(Panel.Choice).English);
        return true;
    }
    if (!Action && Key!=EKeys::LeftMouseButton) return false;
    if (Panel.Choice<0) return true;
    Panel.Pressed=GetWorld()->GetTimeSeconds();
    const int32 Selected=Panel.Choice;
    switch (Selected)
    {
    case C::Display: Panel.bMagnify=!Panel.bMagnify; break;
    case C::Mood: Panel.ChangeLight(*ModelRoot); break;
    case C::Vents: C::Volume(*ModelRoot,Panel.Blower,TEXT("wind_speed_loop"),Panel.Fan,.12f,.26f); break;
    case C::Sound: C::Volume(*ModelRoot,Panel.Waves,TEXT("amb_ocean_waves"),Panel.Audio,.18f,0.f); break;
    case C::Horn: Horn(); break;
    case C::Pilot: TogglePilot(); break;
    case C::Map: bOpenMap=true; Panel.Leave(); FPalmDriveCamPort::Center(*this); break;
    }
    UE_LOG(LogTemp,Display,TEXT("PALM_CABIN press=%s zoom=%d light=%d fan=%d sea=%d pilot=%d kmh=%.1f"),
        C::Key(Selected).English,int32(Panel.bMagnify),Panel.Light,Panel.Fan,Panel.Audio,int32(Pilot && Pilot->Active()),GetSpeedKmh());
    return true;
}

bool APalmVehicle::CabinReadout(bool Chinese, bool& Editing, FString& Label, FString& Value,
                              int32& Index, int32& Count, FVector& WorldPoint, float& Press) const
{
    if (!CabinPanel || !CabinPanel->bVisible || !Driver || IsBoarding() || !ModelRoot) return false;
    using C=FPalmSU7Console;
    const C& Panel=*CabinPanel;
    Editing=Panel.bInspect;
    Count=C::KeyCount;
    Index=Panel.Choice;
    Press=FMath::Clamp(1.f-4.f*float(GetWorld()->GetTimeSeconds()-Panel.Pressed),0.f,1.f);
    if (!Editing || Index<0) return true;
    const auto& Button=C::Key(Index);
    Label=Chinese ? Button.Chinese : Button.English;
    WorldPoint=ModelRoot->GetComponentTransform().TransformPosition(Button.Centre);
    const TCHAR* Off=Chinese ? TEXT("关闭") : TEXT("Off");
    switch (Index)
    {
    case C::Display: Value=Panel.bMagnify ? (Chinese ? TEXT("还原") : TEXT("Zoom out")) : (Chinese ? TEXT("放大") : TEXT("Zoom in")); break;
    case C::Mood:
        Value=Panel.Light==1 ? (Chinese ? TEXT("冰蓝") : TEXT("Ice"))
            : Panel.Light==2 ? (Chinese ? TEXT("琥珀") : TEXT("Amber"))
            : Panel.Light==3 ? (Chinese ? TEXT("阅读") : TEXT("Reading")) : Off;
        break;
    case C::Vents: Value=Panel.Fan ? FString::Printf(TEXT("%d / 3"),Panel.Fan) : FString(Off); break;
    case C::Sound: Value=Panel.Audio ? FString::Printf(TEXT("%s %d / 3"),Chinese ? TEXT("海浪") : TEXT("Surf"),Panel.Audio) : FString(Off); break;
    case C::Horn: Value=Press>0.f ? (Chinese ? TEXT("已鸣笛") : TEXT("Sounding")) : (Chinese ? TEXT("鸣笛") : TEXT("Press")); break;
    case C::Pilot: Value=Pilot && Pilot->Active() ? (Chinese ? TEXT("已开启") : TEXT("On")) : Off; break;
    case C::Map: Value=Chinese ? TEXT("打开地图") : TEXT("Open map"); break;
    }
    return true;
}
