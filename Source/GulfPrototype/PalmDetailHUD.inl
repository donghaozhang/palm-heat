#include "Containers/Queue.h"
#include "Modules/ModuleManager.h"
#include "Tasks/Task.h"
#include "PalmAction.h"
#include "PalmArmory.h"
#include "PalmCrowd.h"
#include "PalmFare.h"
#include "PalmPed.h"
#include "PalmPoliceDoor.h"
#include "PalmMantisPawn.h"
#include "PalmCoastMission.h"
#include "PalmRiftTank.h"
#include "PalmText.h"
#include "PalmWeaponWheel.h"
#include "PalmSpriteAtlas.inl"

bool PalmClipLook();

static TAutoConsoleVariable<int32> DetailOverlay(TEXT("palm.DetailHUD"), 1, TEXT("Palm Heat player dashboard"));
static TAutoConsoleVariable<int32> DetailCue(TEXT("palm.DetailCue"), 0, TEXT("Restart the intro dialogue"));

struct FDetailHUD
{
    AGulfHUD* Hud = nullptr;
    UCanvas* Target = nullptr;
    APalmController* PC = nullptr;
    AGulfCharacter* Hero = nullptr;
    APalmVehicle* Car = nullptr;
    TMap<FName, TStrongObjectPtr<UTexture2D>> Atlas;
    struct FCooked { FName Name; FImage Image; };
    TQueue<FCooked> Cooked;
    UE::Tasks::FTask Reading;
    std::atomic<bool> bLeaving{false};
    double Now = 0., StartAt = -1., HitAt = -1., LobbyAt = -1., DefeatAt = -1., BoardAt = -1.;
    bool bScenario = false;
    bool bEVCabin = false;
    bool bWelcome = false;      // he has never played before
    int32 Stars = 0;
    TWeakObjectPtr<APalmVehicle> Own;           // the car he drove last; until then the Ronin that waits for him
    struct FPatrol { TWeakObjectPtr<APalmVehicle> Unit; bool bTruck; };
    TArray<FPatrol> Patrols;
    TArray<TWeakObjectPtr<APalmPed>> Officers;  // on foot and near, only while he is wanted
    TArray<TWeakObjectPtr<APalmPickup>> Pickups;
    double LookAt = 0.;
    float Scale = 1.f;
    float Clear = 1.f;          // 0 while the weapon wheel is over the middle of the picture
    FVector2D Origin = FVector2D::ZeroVector;

    FDetailHUD()
    {
        int32 Clip = 0;
        FParse::Value(FCommandLine::Get(), TEXT("-PalmClipPolice="), Clip);
        bScenario = Clip == 1 && PalmClipLook();
        bool bKnown = false;
        GConfig->GetBool(TEXT("PalmHeat.Interface"), TEXT("Welcomed"), bKnown, GGameUserSettingsIni);
        bWelcome = !bKnown;
        // Reading and cutting them takes seconds, so a task does it. The module has to be there before a task can use it.
        FModuleManager::Get().LoadModule(TEXT("ImageWrapper"));
        Reading = UE::Tasks::Launch(UE_SOURCE_LOCATION, [this, Dir = FPaths::ProjectDir() / TEXT("Resources/PalmDetail")]
        {
            for (const auto& Sprite : PalmSprites::Layout)
            {
                if (bLeaving) return;
                if (Sprite.bFilm && !bScenario) continue;
                FCooked Next;
                Next.Name = Sprite.Name;
                if (PalmSprites::Cook(Dir, Sprite, Next.Image)) Cooked.Enqueue(MoveTemp(Next));
            }
        }, UE::Tasks::ETaskPriority::BackgroundNormal);
    }
    ~FDetailHUD()
    {
        bLeaving = true;
        Reading.Wait();
    }

    /** Makes textures of the pictures that are ready: a few a frame, so that no frame waits for them. */
    void TakePictures()
    {
        if (!Reading.IsValid()) return;
        const bool bLast = Reading.IsCompleted();       // asked first: what it left behind is then all there is
        FCooked Next;
        for (int32 I = 0; I < 2 && Cooked.Dequeue(Next); ++I)
            if (UTexture2D* Sheet = FImageUtils::CreateTexture2DFromImage(Next.Image))
                Atlas.Emplace(Next.Name, TStrongObjectPtr<UTexture2D>(Sheet));
        if (!bLast || !Cooked.IsEmpty()) return;
        Reading = {};
        UE_LOG(LogTemp, Display, TEXT("PALM_DETAIL icons=%d scenario=%d"), Atlas.Num(), bScenario);
    }

    static FLinearColor Ink(uint32 RGB, float Opacity)
    {
        FLinearColor Color(FColor(uint8(RGB >> 16), uint8(RGB >> 8), uint8(RGB)));
        Color.A = Opacity;
        return Color;
    }
    void Rect(float X, float Y, float W, float H, uint32 RGB, float Opacity=1.f)
    {
        Hud->DrawRect(Ink(RGB,Opacity), Origin.X+X*Scale, Origin.Y+Y*Scale, W*Scale, H*Scale);
    }
    void Line(float X, float Y, float U, float V, float Width, uint32 RGB, float Opacity=1.f)
    {
        Hud->DrawLine(Origin.X+X*Scale, Origin.Y+Y*Scale, Origin.X+U*Scale, Origin.Y+V*Scale,
                      Ink(RGB,Opacity), FMath::Max(.65f, Width*Scale));
    }
    void Tri(FVector2D A, FVector2D B, FVector2D C, uint32 RGB, float Opacity=1.f)
    {
        if (!Target->DefaultTexture) return;
        FCanvasTriangleItem Item(Origin+A*Scale, Origin+B*Scale, Origin+C*Scale, Target->DefaultTexture->GetResource());
        Item.BlendMode = SE_BLEND_Translucent;
        Item.SetColor(Ink(RGB,Opacity));
        Target->DrawItem(Item);
    }
    void Sprite(const TCHAR* Name, float X, float Y, float W, float H, float Opacity=1.f, float Angle=0.f, float Fraction=1.f)
    {
        const auto* Sheet = Atlas.Find(FName(Name));
        if (!Sheet || Opacity <= 0.f || Fraction <= 0.f) return;
        Hud->DrawTexture(Sheet->Get(), Origin.X+X*Scale, Origin.Y+Y*Scale, W*Scale*Fraction, H*Scale,
                         0.f,0.f,Fraction,1.f, FLinearColor(1.f,1.f,1.f,Opacity), BLEND_Translucent,1.f,false,Angle,FVector2D(.5,.5));
    }
    struct FLabelItem : FCanvasTextItem
    {
        using FCanvasTextItem::FCanvasTextItem;
        using FCanvasTextItem::GetTextSize;
    };
    FLabelItem Words(const FString& Label, float X, float Y, float Height, uint32 RGB, float Opacity) const
    {
        static const auto Face = []
        {
            auto Font = MakeShared<FCompositeFont>(NAME_None, FPaths::EngineContentDir()/TEXT("Slate/Fonts/Roboto-Bold.ttf"),
                                                   EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
            PalmText::AddHan(*Font);
            return Font;
        }();
        const float Pixels = Height*Scale;
        FSlateFontInfo Font(Face, FMath::Max(7.f, Pixels*1.05f));
        FLabelItem Item(Origin + FVector2D(X*Scale,Y*Scale-Pixels*.28f), FText::FromString(PalmText::T(Label)), Font, Ink(RGB,Opacity));
        Item.Font = GEngine->GetMediumFont();
        return Item;
    }
    void Text(const FString& Label, float X, float Y, float Height, uint32 RGB, float Opacity=1.f, int32 Align=0)
    {
        FLabelItem Item = Words(Label, X, Y, Height, RGB, Opacity);
        if (Align) Item.Position.X -= Item.GetTextSize(1.f).X * (Align==1 ? .5 : 1.);
        Item.EnableShadow(FLinearColor(0.f,0.f,0.f,.55f*Opacity), FVector2D(2,3)*Scale);
        Target->DrawItem(Item);
    }
    /** Words in the middle on a dark plate, to be read on sand and on a white wall as well. */
    void Notice(const FString& Label, float Y, float Height, float Opacity)
    {
        const float Half = Words(Label, 0, 0, Height, 0, 1.f).GetTextSize(1.f).X * .5f / Scale + 28;
        Rect(1920 - Half, Y - 18, 2 * Half, Height + 36, 0x0b0d16, .6f * Opacity);
        Text(Label, 1920, Y, Height, 0xffffff, Opacity, 1);
    }

    float CarIntegrity() const
    {
        float Loss = Car->GetBodyDamage();
        if (const auto* Wreck = UPalmCarWreck::In(Car); Wreck && Wreck->Is(*Car))
        {
            const float Crush[4] = {0.f, .19f, .38f, .58f};
            Loss = FMath::Max(Loss, Crush[FMath::Clamp(Wreck->GetStage(), 0, 3)]);
        }
        return FMath::Clamp(1.f-Loss, 0.f, 1.f);
    }

    /** Four short lines around the middle for a gun or a grenade in his hand: wide and faint, tight and clear while he aims. */
    void DrawCrosshair()
    {
        const int32 Gun = Hero->GetEquippedSlot();
        const bool bAim = Hero->IsAiming();
        if (PalmClipLook())     // the film has a dot, and only while he aims
        {
            if (!bAim || Car || Hero->IsWeaponWheelOpen()) return;
            Rect(1915,1075,10,10,0x171526,.48f);
            Rect(1917,1077,6,6,0xffffff,.91f);
            return;
        }
        if (Car || !Hero->InputEnabled() || Gun == 6 || (!Gun && !Hero->IsGrenadeInHand())) return;     // 6 has its own
        const float Opacity = (bAim ? 1.f : .6f) * Clear;
        if (Opacity <= 0.f) return;
        // If the camera sees over a car but the actual barrel cannot,
        // replace the cross with a slashed ring. This is a sight check,
        // never a prompt to score a hit through the obstacle.
        if (bAim && Hero->IsGrenadeInHand())
        {
            const FPalmToss Toss(*Hero);
            TArray<FVector,TInlineAllocator<48>> Dots;
            const bool Contact=Toss.Preview(*Hero,Dots);
            if (!Toss.Clear)
            {
                Notice(PalmText::Chinese()?TEXT("前方有遮挡，离开掩体再投掷"):TEXT("MOVE CLEAR TO THROW"),1480,37,Clear);
                return;
            }
            FVector Previous=FVector::ZeroVector;
            for (int32 I=0;I<Dots.Num();++I)
            {
                const FVector Screen=Hud->Project(Dots[I]);
                const FVector P((Screen.X-Origin.X)/Scale,(Screen.Y-Origin.Y)/Scale,Screen.Z);
                if (P.Z>0. && P.X>40. && P.X<3800. && P.Y>40. && P.Y<2120.)
                {
                    if (Previous.Z>0. && I%2!=0 && FVector::DistSquared2D(P,Previous)<FMath::Square(420.))
                    {
                        Line(Previous.X,Previous.Y,P.X,P.Y,9,0x141011,.58f*Opacity);
                        Line(Previous.X,Previous.Y,P.X,P.Y,4,0xffd18a,.97f*Opacity);
                    }
                    if (I==Dots.Num()-1)
                    {
                        const uint32 Tone=Contact?0xffc274:0xefefe4;
                        for (int32 K=0;K<28;++K)
                        {
                            const double A=K*UE_DOUBLE_TWO_PI/28., B=(K+1)*UE_DOUBLE_TWO_PI/28.;
                            Line(P.X+20.*FMath::Cos(A),P.Y+20.*FMath::Sin(A),
                                P.X+20.*FMath::Cos(B),P.Y+20.*FMath::Sin(B),5,Tone,Opacity);
                        }
                        const bool Zh=PalmText::Chinese();
                        Text(Contact?(Zh?TEXT("首次碰撞"):TEXT("FIRST CONTACT")):
                            (Zh?TEXT("空中"):TEXT("AIR")),P.X,P.Y+38,28,Tone,.93f,1);
                    }
                }
                Previous=P;
            }
            return;
        }
        if (bAim && Gun > 0 && Hero->BarrelCovered())
        {
            constexpr int32 Sides = 16;
            for (int32 Layer = 0; Layer < 2; ++Layer)
            {
                const float Thick = Layer ? 5.f : 10.f;
                const uint32 Tint = Layer ? 0xffbd58 : 0x180e06;
                const float Power = (Layer ? .98f : .73f) * Opacity;
                FVector2D Prev(1920. + 22., 1080.);
                for (int32 I = 1; I <= Sides; ++I)
                {
                    const double Angle = I * (2. * UE_DOUBLE_PI / Sides);
                    const FVector2D Next(1920. + 22. * FMath::Cos(Angle), 1080. + 22. * FMath::Sin(Angle));
                    Line(Prev.X, Prev.Y, Next.X, Next.Y, Thick, Tint, Power);
                    Prev = Next;
                }
                Line(1904.f,1096.f,1936.f,1064.f,Thick,Tint,Power);
            }
            return;
        }
        // In whole pixels: at other sizes one line would come out thicker than the next.
        auto Pixels = [this](float Size) { return FMath::Max(1, FMath::RoundToInt(Size * Scale)); };
        // Anchor the centre. The outer strokes respond only to a live round.
        const float Recoil = Hero->ShotBloom()+Hero->CurrentBloom()*34.f+
            (Gun==PalmArmory::Twin+1?14.f:0.f);
        if (bAim && Gun==PalmArmory::Marksman+1)
        {
            for (int32 K : {-3,-2,-1,1,2,3})
            {
                const float D=K*36.f, H=FMath::Abs(K)==3?13.f:7.f;
                Line(1920.f+D,1080.f-H,1920.f+D,1080.f+H,4,0x120f0c,.8f*Opacity);
                Line(1920.f+D,1080.f-H,1920.f+D,1080.f+H,2,0xffecd0,.92f*Opacity);
            }
        }
        const int32 Thick = Pixels(4), Long = Pixels(16), Gap = Pixels((bAim ? 12.f : 22.f) + Recoil), Rim = Pixels(2);
        const int32 X = FMath::RoundToInt(Origin.X + 1920. * Scale - Thick * .5), Y = FMath::RoundToInt(Origin.Y + 1080. * Scale - Thick * .5);
        auto Bar = [&](int32 AtX, int32 AtY, int32 W, int32 H)
        {
            Hud->DrawRect(Ink(0x0b0d16, .55f * Opacity), AtX - Rim, AtY - Rim, W + 2 * Rim, H + 2 * Rim);
            Hud->DrawRect(Ink(0xffffff, Opacity), AtX, AtY, W, H);
        };
        Bar(X, Y, Thick, Thick);
        Bar(X - Gap - Long, Y, Long, Thick);
        Bar(X + Thick + Gap, Y, Long, Thick);
        Bar(X, Y - Gap - Long, Thick, Long);
        Bar(X, Y + Thick + Gap, Thick, Long);
        const float Confirm = Hero->ContactPulse();
        if (Confirm > .01f)
        {
            const float Inner = 14.f + 6.f * (1.f - Confirm), Outer = Inner + 17.f;
            const float Power = Confirm * Clear;
            for (float Dx : {-1.f,1.f}) for (float Dy : {-1.f,1.f})
            {
                const float A = 1920.f + Dx * Inner, B = 1080.f + Dy * Inner;
                const float U = 1920.f + Dx * Outer, V = 1080.f + Dy * Outer;
                Line(A,B,U,V,9.f,0x09181f,.71f * Power);
                Line(A,B,U,V,4.6f,0xfff0bf,Power);
            }
        }
    }

    /** What just happened, else what F does here. In a car only while it stands: on the way the words would be in front of it all the time. */
    // The reticle belongs to the eye, while the ring stays attached to a
    // particular switch, even when braking or leaning into a turn.
    bool DrawSU7Controls(FString& Shortcut)
    {
        if (!Car || Clear<=0.f || Scale<=0.f) return false;
        const bool Zh=PalmText::Chinese(), Pad=PC->UsesPad();
        bool Editing=false;
        FString Label,Value;
        FVector At=FVector::ZeroVector;
        int32 Index=INDEX_NONE,Count=0;
        float Press=0.f;
        if (!Car->CabinReadout(Zh,Editing,Label,Value,Index,Count,At,Press)) return false;
        if (!Editing)
        {
            const TCHAR* Prompt=Pad ? (Zh ? TEXT("R1  车内操作") : TEXT("R1  Cabin controls"))
                : (Zh ? TEXT("E  车内操作") : TEXT("E  Cabin controls"));
            if (bEVCabin) Shortcut=Prompt;
            else Notice(Prompt,1607,34,Clear);
            return false;
        }

        constexpr uint32 Aqua=0x62efe0, White=0xf4fafc, Fog=0xc4d5e0;
        Rect(1912,1072,16,16,0x001721,.66f);
        Rect(1916,1076,8,8,White,.95f);
        FVector2D P;
        if (Index>=0 && PC->ProjectWorldLocationToScreen(At,P,false))
        {
            P=(P-Origin)/Scale;
            if (P.X>36. && P.X<3804. && P.Y>36. && P.Y<2118.)
            {
                const float Radius=30.f-10.f*Press;
                for (int32 I=0; I<32; ++I)
                {
                    const float A=I*(UE_TWO_PI/32.f),B=(I+1)*(UE_TWO_PI/32.f);
                    const float X=P.X+Radius*FMath::Cos(A), Y=P.Y+Radius*FMath::Sin(A);
                    const float U=P.X+Radius*FMath::Cos(B), V=P.Y+Radius*FMath::Sin(B);
                    Line(X,Y,U,V,10,0x001824,.69f);
                    Line(X,Y,U,V,5,Press>.08f ? White : Aqua);
                }
            }
        }
        constexpr float Left=1440.f,Top=1780.f,Width=960.f;
        Rect(Left+8,Top+10,Width,148,0x000811,.34f);
        Rect(Left,Top,Width,148,0x0b1927,.94f);
        Rect(Left,Top,8,148,Aqua);
        Rect(Left+8,Top,Width-8,148,Aqua,.22f*Press);
        Text(TEXT("SU7"),Left+38,Top+28,37,Aqua);
        Text(Index<0 ? (Zh ? TEXT("对准开关") : TEXT("Look at a switch")) : Label,
             Left+168,Top+25,41,White);
        Text(Value,Left+Width-36,Top+25,40,Aqua,1.f,2);
        const TCHAR* Guide=Pad
            ? (Zh ? TEXT("右摇杆  环视     ← →  切换     R1  操作     ○  返回") : TEXT("Look   RS      Select   ← →      Use   R1      Close   ○"))
            : (Zh ? TEXT("鼠标  环视     ← →  切换     E  操作     右键  返回") : TEXT("Look   Mouse      Select   ← →      Use   E      Close   RMB"));
        Text(Guide,1920,Top+89,32,Fog,1.f,1);
        for (int32 I=0;I<Count;++I)
            Rect(Left+8+I*(Width-8)/Count,Top+144,(Width-8)/Count-4,4,I==Index ? Aqua : 0x395269);
        return true;
    }

    // One low strip leaves the centre console and the wheel clear. Use
    // the same guidance and key names as the external view. Measure the
    // localised glyphs so that long street names stay off the minimap.
    void CabinStrip(const FString& Action, const FString& Shortcut)
    {
        if (!Car || Scale<=0.f || Clear<=0.f) return;
        const FString Route=Car->PilotHint(PalmText::Chinese());
        FString Keys=Shortcut;
        if (!Action.IsEmpty())
        {
            if (!Keys.IsEmpty()) Keys+=TEXT("     ");
            Keys+=PalmText::T(Action);
        }
        if (Keys.IsEmpty() && Route.IsEmpty()) return;
        const auto Width=[&](const FString& Value,float H) -> float
        {
            if (Value.IsEmpty()) return 0.f;
            return Words(Value,0,0,H,0,1.f).GetTextSize(1.f).X / Scale;
        };
        const bool Both=!Keys.IsEmpty() && !Route.IsEmpty();
        const float Gap=Both ? 63.f : 0.f;
        const float Base=Width(Route,34)+Width(Keys,34);
        const float H=34.f*FMath::Min(1.f,(1836.f-Gap)/FMath::Max(1.f,Base));
        const float R=Width(Route,H);
        const float W=R+Gap+Width(Keys,H);
        const float X=1920.f-W*.5f;
        constexpr float Top=2008.f;
        Rect(X-30,Top,W+60,83,0x06131d,.81f*Clear);
        Rect(X-30,Top,5,83,0x6bd3cf,.88f*Clear);
        if (!Route.IsEmpty()) Text(Route,X,Top+23,H,0xf3f8fa,Clear);
        if (Both) Rect(X+R+30,Top+21,2,40,0xaad1dd,.5f*Clear);
        if (!Keys.IsEmpty()) Text(Keys,X+R+Gap,Top+23,H,0x9fe6dd,Clear);
    }

    void DrawHint()
    {
        FString Say = Hero->GetInteractionHint();
        if (Say.IsEmpty() && !Car) Say = Hero->GetPrompt();
        if (Say.IsEmpty() && Car && !Car->IsBoarding() && Car->GetSpeedKmh() < 2.8f) Say = TEXT("F  ·  Exit");
        if (PC->UsesPad() && Say.StartsWith(TEXT("F  ·  ")))
        {
            // Localise the action before changing its input glyph.
            Say=PalmText::T(Say);
            Say.RemoveFromStart(TEXT("F  ·  "));
            Say=FString(TEXT("△  ·  "))+Say;
        }
        FString Shortcut;
        const bool Inspecting=DrawSU7Controls(Shortcut);
        if (bEVCabin) CabinStrip(Inspecting ? FString() : Say,Shortcut);
        else
        {
            if (!Inspecting && !Say.IsEmpty() && Clear > 0.f) Notice(Say, 1822, 36, Clear);
            if (Car && Clear>0.f)
            {
                const FString Pilot=Car->PilotHint(PalmText::Chinese());
                if (!Pilot.IsEmpty()) Notice(Pilot,1714,35,Clear);
            }
        }
        if (bWelcome && !PC->GetCoastRun()) Welcome();
    }

    /** How to walk, and that a car waits: once, the very first time, and no longer than it takes him to find the car. */
    void Welcome()
    {
        const double Age = Now - StartAt, Turn = Age < 10. ? Age : Age - 10.;
        if (Car || Age > 22. || Hero->InLoungeSeat())
        {
            bWelcome = false;
            GConfig->SetBool(TEXT("PalmHeat.Interface"), TEXT("Welcomed"), true, GGameUserSettingsIni);
            GConfig->Flush(false, GGameUserSettingsIni);
            UE_LOG(LogTemp, Display, TEXT("PALM_WELCOME done after %.1f s car=%d"), Age, Car ? 1 : 0);
            return;
        }
        const float Shown = Clear * FMath::Clamp(FMath::Min(Turn, (Age < 10. ? 10. : 12.) - Turn) * 2., 0., 1.);
        if (Shown <= 0.f) return;
        // Use the actual arrival, not a command-line flag or the map's
        // unrelated starter car. Keep the lower line for local F actions.
        if (PC->UsesPad())
        {
            const bool Zh=PalmText::Chinese();
            const TCHAR* PadHelp=Age<10. ?
                (Zh ? TEXT("左摇杆  移动     L3  冲刺     OPTIONS  菜单") : TEXT("LS  Move     L3  Sprint     OPTIONS  Menu")) :
                (Zh ? TEXT("△  互动或上车     触摸板  打开地图     ×  导航") : TEXT("△  Interact or enter     Touchpad  Map     ×  Navigate"));
            Notice(PadHelp,1716,36,Shown);
            return;
        }
        using EPalmFirstStop = AGulfCharacter::EPalmFirstStop;
        if (Hero->FirstStop()!=EPalmFirstStop::Beach)
        {
            const bool Zh = PalmText::Chinese();
            const bool First = Age < 10.;
            const TCHAR* Guide = nullptr;
            switch (Hero->FirstStop())
            {
            case EPalmFirstStop::Garage:
                if (FParse::Param(FCommandLine::Get(),TEXT("PalmSU7Start")))
                {
                    Guide=First ? (Zh?TEXT("小米 SU7   ·   △ / F 上车"):TEXT("SU7   ·   Triangle or F to enter"))
                               : (Zh?TEXT("地图 ↑ / M   ·   常用地点 R1 / Tab"):TEXT("Map  Up / M    Places  R1 / Tab"));
                    break;
                }
                Guide = First ? (Zh ? TEXT("赤铜超跑  ·  靠近车门按 F 上车") : TEXT("Calima R  ·  Press F at either door"))
                              : (Zh ? TEXT("W 加速   ·   A D 转向   ·   空格刹车") : TEXT("W  Accelerate    A D  Steer    SPACE  Brake"));
                break;
            case EPalmFirstStop::Window:
                Guide = First ? (Zh ? TEXT("临窗等候区  ·  按 V 切换视角") : TEXT("Window lounge  ·  V changes the view"))
                              : (Zh ? TEXT("走到皮椅正前方，按 F 坐下") : TEXT("Press F in front of a chair to sit"));
                if (FParse::Param(FCommandLine::Get(),TEXT("NoPierLounge"))) return;
                break;
            case EPalmFirstStop::Range:
                Guide = First ? (Zh ? TEXT("右键瞄准   ·   左键射击   ·   R 换弹") : TEXT("Right click  Aim    Left click  Fire    R  Reload"))
                              : (Zh ? TEXT("退格键收靶  ·  再按一次换纸") : TEXT("BACKSPACE returns the target  ·  Press again for fresh paper"));
                break;
            case EPalmFirstStop::Exhibit:
                Guide = First ? (Zh ? TEXT("坦克试驾  ·  靠近履带按 F 驾驶") : TEXT("Mantis 07  ·  Press F beside the tracks to drive"))
                              : (Zh ? TEXT("手持豆橛子时，左键挥击") : TEXT("Left click to swing the bean vine while it is equipped"));
                break;
            default: break;
            }
            if (Guide) Notice(Guide,1716,36,Shown);
            return;
        }
        if (Age < 10.) Notice(TEXT("W A S D  ·  Walk     SHIFT  ·  Run     ESC  ·  Menu"), 1716, 36, Shown);
        else if (Own.IsValid())
        {
            // In reach of the exhibit, F is reserved for resetting the two halves.
            // Keep the usual first-run timer so walking away can reveal the car tip.
            const FPalmArmory* Shop = FPalmArmory::Find(Hero->GetWorld());
            if (Shop && Shop->Exhibit && Shop->Exhibit->InReach(Hero->GetActorLocation())) return;
            Notice(TEXT("The purple car is yours: walk up and press F"), 1716, 36, Shown);
        }
    }

    /** Somebody wants a lift, or sits beside him: a mark over them or over the place, and at the top where to, the time and the money. */
    void DrawFare()
    {
        const UPalmFare* const Lift = UPalmFare::Of(Hud->GetWorld());
        FVector At;
        bool bPerson = false;
        if (!Lift || Clear <= 0.f || !Lift->Mark(At, bPerson)) return;
        const FVector On = Hud->Project(At + FVector(0., 0., bPerson ? 125. : 260.));        // Z is 0 behind him
        if (On.Z > 0. && PC->PlayerCameraManager)
        {
            const FVector2D P((On.X - Origin.X) / Scale, (On.Y - Origin.Y) / Scale - 14. * FMath::Abs(FMath::Sin(FMath::Fmod(Now, 60.) * 3.2)));
            Tri(P + FVector2D(-32, -46), P + FVector2D(32, -46), P + FVector2D(0, 6), 0x0b0d16, .6f * Clear);
            Tri(P + FVector2D(-24, -41), P + FVector2D(24, -41), P + FVector2D(0, -3), 0xffc640, Clear);
            Text(FString::Printf(TEXT("%d m"), FMath::RoundToInt32(FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), At) * .01)), P.X, P.Y - 92, 30, 0xffffff, Clear, 1);
        }
        FString Place;
        float Left = 0.f;
        int32 Pay = 0;
        if (!Lift->Riding(Place, Left, Pay)) return;
        const int32 Whole = FMath::CeilToInt(FMath::Max(0.f, Left));
        Notice(FString::Format(*PalmText::T(TEXT("To {0}  ·  {1}  ·  ${2}")), {PalmText::T(Place), FString::Printf(TEXT("%d:%02d"), Whole / 60, Whole % 60), Pay}), 112, 44, Clear);
    }

#include "MapDetail.inl"
#include "PlayerDetail.inl"
#include "DashDetail.inl"

    // Compass slivers sit clear of the reticle. Positive world yaw turns to
    // screen right. Re-project a sound's original bearing as the player turns.
    void DrawIncoming()
    {
        if (Car || Clear < .2f || Hero->IsDead() || Hero->IsWeaponWheelOpen() ||
            !Target->DefaultTexture || !PC->PlayerCameraManager) return;
        const double ViewYaw = FMath::DegreesToRadians(PC->PlayerCameraManager->GetCameraRotation().Yaw);
        const FVector2D Centre = Origin + FVector2D(1920., 1080.) * Scale;
        TArray<FCanvasUVTri> Strips;
        for (const auto& Arc : Hero->IncomingRounds().Arcs)
        {
            const float Alpha = Arc.Opacity(Now) * Clear;
            if (Alpha <= .01f) continue;
            constexpr int32 Steps = 10;
            if (Strips.IsEmpty()) Strips.Reserve(3 * Steps * 4);
            const double Delta = Arc.Bearing - ViewYaw;
            const double Radius = (236. + 19. * FMath::Max(0., 1. - (Now - Arc.At) * 7.)) * Scale;
            const double Sweep = Arc.Contact ? .276 : .196;
            const double Thickness = Arc.Contact ? 8.5 : 6.;
            const uint32 Tint = Arc.Contact ? 0xff5143 : 0xffcc62;
            FVector2D Unit[Steps + 1];
            for (int32 I = 0; I <= Steps; ++I)
            {
                const double Radians = Delta + (2. * I / Steps - 1.) * Sweep;
                Unit[I] = FVector2D(FMath::Sin(Radians), -FMath::Cos(Radians));
            }
            for (int32 Layer = 0; Layer < 2; ++Layer)
            {
                const FLinearColor Colour = Layer ? Ink(Tint, Alpha) : Ink(0x180f15, .68f * Alpha);
                auto AddFace = [&](FVector2D A, FVector2D B, FVector2D C)
                {
                    FCanvasUVTri& Face = Strips.AddDefaulted_GetRef();
                    Face.V0_Pos = A; Face.V1_Pos = B; Face.V2_Pos = C;
                    Face.V0_Color = Face.V1_Color = Face.V2_Color = Colour;
                };
                FVector2D PrevIn = Centre, PrevOut = Centre;
                for (int32 I = 0; I <= Steps; ++I)
                {
                    const double U = 2. * I / Steps - 1.;
                    const double Half = (Thickness * (1. - .86 * U * U) + (Layer ? 0. : 3.5)) * Scale;
                    const FVector2D Inside = Centre + Unit[I] * (Radius - Half);
                    const FVector2D Outside = Centre + Unit[I] * (Radius + Half);
                    if (I > 0)
                    {
                        AddFace(PrevIn, PrevOut, Outside);
                        AddFace(PrevIn, Outside, Inside);
                    }
                    PrevIn = Inside;
                    PrevOut = Outside;
                }
            }
        }
        if (Strips.IsEmpty()) return;
        FCanvasTriangleItem Item(Strips, Target->DefaultTexture->GetResource());
        Item.BlendMode = SE_BLEND_Translucent;
        Target->DrawItem(Item);
    }

    /** The rim of the picture glows red on the side a blow came from, and faintly all round while he is nearly down. */
    void DrawHurt()
    {
        FVector From;
        const float Blow = Hero->HurtShown(From);
        const float Low = Hero->GetHealth() < 25.f ? .15f + .06f * FMath::Sin(float(FMath::Fmod(Now, 60.)) * 4.4f) : 0.f;
        if ((Blow <= 0.f && Low <= 0.f) || !Target->DefaultTexture || !PC->PlayerCameraManager) return;
        const FVector Way = FRotator(0., PC->PlayerCameraManager->GetCameraRotation().Yaw, 0.).UnrotateVector(From);    // X is ahead, Y to the right
        const bool bOneSide = !From.IsNearlyZero();
        auto Side = [&](double Toward) { return Low + .6f * Blow * (bOneSide ? .25f + .75f * FMath::Max(0.f, float(Toward)) : .75f); };
        const float Top = Side(Way.X), Right = Side(Way.Y), Bottom = Side(-Way.X), Left = Side(-Way.Y);

        // Eight points round the rim, each with its own strength, and two rings inwards from them: no steps and no seams at the corners.
        const float W = Target->ClipX, H = Target->ClipY, D = H * .2f;
        const float Glow[8] = {(Left + Top) * .5f, Top, (Top + Right) * .5f, Right, (Right + Bottom) * .5f, Bottom, (Bottom + Left) * .5f, Left};
        const FVector2D Rim[8] = {{0, 0}, {W * .5f, 0}, {W, 0}, {W, H * .5f}, {W, H}, {W * .5f, H}, {0, H}, {0, H * .5f}};
        const FVector2D In[8] = {{D, D}, {0, D}, {-D, D}, {-D, 0}, {-D, -D}, {0, -D}, {D, -D}, {D, 0}};
        const float Deep[3] = {0.f, .4f, 1.f}, Fade[3] = {1.f, .36f, 0.f};
        TArray<FCanvasUVTri> Tris;
        auto Put = [&](int32 A, int32 RingA, int32 B, int32 RingB, int32 C, int32 RingC)
        {
            FCanvasUVTri& T = Tris.AddDefaulted_GetRef();
            T.V0_Pos = Rim[A] + In[A] * Deep[RingA];
            T.V1_Pos = Rim[B] + In[B] * Deep[RingB];
            T.V2_Pos = Rim[C] + In[C] * Deep[RingC];
            T.V0_Color = Ink(0xc0101c, Glow[A] * Fade[RingA]);
            T.V1_Color = Ink(0xc0101c, Glow[B] * Fade[RingB]);
            T.V2_Color = Ink(0xc0101c, Glow[C] * Fade[RingC]);
        };
        for (int32 Ring = 0; Ring < 2; ++Ring)
            for (int32 I = 0; I < 8; ++I)
            {
                Put(I, Ring, (I + 1) % 8, Ring, (I + 1) % 8, Ring + 1);
                Put(I, Ring, (I + 1) % 8, Ring + 1, I, Ring + 1);
            }
        FCanvasTriangleItem Item(Tris, Target->DefaultTexture->GetResource());
        Item.BlendMode = SE_BLEND_Translucent;
        Target->DrawItem(Item);
    }
#include "PursuitDetail.inl"
#include "MantisDetail.inl"
#include "CoastDetail.inl"

    void Draw(AGulfHUD& Owner, UCanvas& Canvas, APalmController& Controller)
    {
        Hud = &Owner;
        Target = &Canvas;
        PC = &Controller;
        Now = Hud->GetWorld()->GetTimeSeconds();
        if (Hero != PC->GetHero())
        {
            Hero = PC->GetHero();
            StartAt = Now;
            HitAt = LobbyAt = DefeatAt = BoardAt = -1.;
            Car = nullptr;
        }
        if (bScenario && DetailCue.GetValueOnGameThread())
        {
            StartAt = Now;
            DetailCue->Set(0, ECVF_SetByConsole);
        }
        APalmVehicle* Driving = Cast<APalmVehicle>(PC->GetPawn());
        if (Driving != Car)
        {
            Car = Driving;
            if (Car) Own = Car;
            BoardAt = Car ? Now : -1.;
        }
        bEVCabin = !bScenario && Car && Car->HasEVCabinView();
        Stars = Hero->GetWantedLevel();
        if (bScenario)
        {
            if (const auto* Hotel = UPalmHotelNew::Of(Hud)) HitAt = Hotel->GetLastHitTime();
            const auto* Wreck = UPalmCarWreck::In(Hud);
            if (LobbyAt < 0. && Car && Wreck && Wreck->Is(*Car) && Wreck->GetStage()>0) LobbyAt = Now;
            const auto* Toss = UPalmCarGrenade::In(Hud);
            if (DefeatAt < 0. && Toss && Toss->GetDefeatAge() >= 0.f) DefeatAt = Now - Toss->GetDefeatAge();
            if (PalmClipLook())
                Stars = DefeatAt >= 0. ? 5 : LobbyAt >= 0. ? 4 : HitAt >= 0. ? 2 : 0;
        }
        Scale = FMath::Min(Canvas.ClipX/3840.f, Canvas.ClipY/2160.f);
        Origin = FVector2D((Canvas.ClipX-3840.f*Scale)*.5, (Canvas.ClipY-2160.f*Scale)*.5);
        FPalmWheelView Wheel;
        Hero->GetWheelView(Wheel);
        Clear = 1.f - Wheel.Alpha;
        if (!PalmClipLook()) { DrawHurt(); DrawIncoming(); }
        // A clear first-person sight picture in practice. Keep ammunition,
        // reload prompts and player feedback. Any injury, pursuit, wheel or
        // turn away from the line immediately restores the street layout.
        if (!Car && !Stars && !bScenario && Hero->IsFirstPerson() && !Hero->IsWeaponWheelOpen()
            && Hero->GetHealth()>=99.99f && !Hero->IsDead())
        {
            const FPalmArmory* Gallery=FPalmArmory::Find(Hero->GetWorld());
            if (Gallery && Gallery->OnLine(Hero->GetActorLocation()) &&
                Gallery->Frame.InverseTransformVectorNoScale(Hero->GetControlRotation().Vector()).X<-.73)
            {
                DrawDash();
                if (!PalmClipLook()) DrawHint();
                if (Gallery->Feed.Live()) DrawCrosshair();
                return;
            }
        }
        DrawPlayer();
        DrawMap();
        DrawCoast();
        if (const auto* Tank = Cast<APalmMantisPawn>(Car))
        {
            DrawMantis(*Tank);
            if (!PalmClipLook()) DrawPursuit();
            return;
        }
        if (!Hero->IsWeaponWheelOpen()) DrawDash();
        if (!PalmClipLook()) { DrawFare(); DrawHint(); DrawPursuit(); }
        DrawCrosshair();
    }
};
