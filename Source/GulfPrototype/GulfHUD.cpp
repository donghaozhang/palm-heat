#include "GulfHUD.h"
#include "Misc/ScopeExit.h"
#include "GulfCharacter.h"
#include "PalmWantedNow.h"
#include "PalmController.h"
#include "PalmCover.h"
#include "PalmMotion.h"
#include "PalmGroundFinish.h"
#include "PalmMap.h"
#include "PalmAuto.h"
#include "PalmClips.h"
#include "PalmSettings.h"
#include "PalmText.h"

#include "PalmMapBeachLook.h"
#include "PalmMapBeachMM.h"

#include "PalmMapBeachEdges.h"

#include "PalmVehicle.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "CanvasItem.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "Fonts/CompositeFont.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "ImageUtils.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Widgets/SWidget.h"
#include "PalmCarGrenade.h"
#include "PalmCarWreck.h"
#include "PalmHotelNew.h"
#include "PalmHotelLobby.h"
#include "PalmMapBeach_MiniMap.inl"
#include "PalmArmory.h"
#include "PalmToss.h"
#include "PalmDetailHUD.inl"

bool PalmClipWheelOnly(){int32 V=0;static const int32 Asked=FParse::Value(FCommandLine::Get(),TEXT("-PalmClipHud="),V)?V:0;return Asked==2;}
bool PalmClipLook(){int32 V=0;static const int32 Asked=FParse::Value(FCommandLine::Get(),TEXT("-PalmClipHud="),V)?V:0;return Asked>=2;}
namespace
{
const FLinearColor Cream(.99f,.92f,.72f,1), Coral(.99f,.39f,.24f,1), Sea(.025f,.15f,.18f,1);
const FLinearColor Dark(.018f,.034f,.046f,.86f), Mint(.42f,.86f,.72f,1);

bool PalmClipHud()
{
    static int32 Asked=-1;
    if(Asked<0){
        Asked=0;FParse::Value(FCommandLine::Get(),TEXT("-PalmClipHud="),Asked);
        if(Asked==2)UE_LOG(LogTemp,Display,TEXT("PALM_CLIPHUD start value=2 from=command-line: nothing but the weapon wheel is drawn"));
        if(Asked==1)UE_LOG(LogTemp,Display,TEXT("PALM_CLIPHUD start value=1 from=command-line: the tester's rows K, H, O, B and the character's label are not drawn; the launcher's reticle only while he aims"));
    }
    return Asked>=1;
}

bool PalmClipNoMap()
{
    static int32 Asked=-1;
    if(Asked<0){
        Asked=0;FParse::Value(FCommandLine::Get(),TEXT("-PalmClipNoMap="),Asked);
        if(Asked==1)UE_LOG(LogTemp,Display,TEXT("PALM_CLIPNOMAP start value=1 from=command-line: the corner mini map and its place name are not drawn"));
    }
    return Asked==1;
}

TSharedRef<FCompositeFont> PalmFont(const TCHAR* Filename)
{
    auto Font=MakeShared<FCompositeFont>(NAME_None, FPaths::ProjectContentDir()/TEXT("PalmHeat/Fonts")/Filename,
        EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    FCompositeSubFont& Cyrillic=Font->SubTypefaces.AddDefaulted_GetRef();
    Cyrillic.CharacterRanges.Add(FInt32Range::Inclusive(0x0400,0x052F));
    Cyrillic.Typeface.AppendFont(NAME_None,FPaths::EngineContentDir()/TEXT("Slate/Fonts/Roboto-Regular.ttf"),
        EFontHinting::Default,EFontLoadingPolicy::LazyLoad);
    PalmText::AddHan(*Font);
    return Font;
}
}
void AGulfHUD::Label(const FString& Value,float X,float Y,float Scale,FLinearColor Color,bool Center)
{
    static const auto Heading=PalmFont(TEXT("Anton-Regular.ttf"));
    static const auto Body=PalmFont(TEXT("BarlowCondensed-SemiBold.ttf"));
    const FSlateFontInfo Font(Scale>=2.f?Heading:Body, FMath::Max(8.f,16.f*Scale));
    FCanvasTextItem T(FVector2D(X,Y),FText::FromString(PalmText::T(Value)),Font,Color);

    T.Font=GEngine->GetMediumFont();
    T.bCentreX=Center;
    T.EnableShadow(FLinearColor(0,0,0,.65f),FVector2D(1,1));
    Canvas->DrawItem(T);
}
void AGulfHUD::Map(FVector2D Origin,FVector2D Size,bool bLarge)
{
    auto Point=[&](float E,float N){return Origin+FVector2D((E+245)/515.f*Size.X,(265-N)/530.f*Size.Y);};
    auto Strip=[&](float E0,float N0,float E1,float N1,FLinearColor Color){
        const auto A=Point(E0,N1), B=Point(E1,N0);DrawRect(Color,A.X,A.Y,B.X-A.X,B.Y-A.Y);};
    auto Road=[&](float E0,float N0,float E1,float N1,float Width,FLinearColor C){
        auto A=Point(E0,N0),B=Point(E1,N1);DrawLine(A.X,A.Y,B.X,B.Y,C,Width);};
    DrawRect(Sea,Origin.X,Origin.Y,Size.X,Size.Y);
    for(int N=-240;N<240;N+=6){
        const float East=APalmController::Coast(N);
        Strip(-176,N,East,N+6,FLinearColor(.29f,.40f,.33f,1));
        Strip(49,N,East,N+6,FLinearColor(.77f,.66f,.43f,1));
    }
    const FLinearColor StreetColor(.80f,.84f,.75f,1);
    const float RW=FMath::Max(1.f,Size.X*.013f);
    for(float E:{-160.f,-101.f,0.f}) Road(E,-196,E,196,RW,StreetColor);
    for(float N:{-192.f,-150.f,0.f,150.f,192.f}) Road(-164,N,6,N,RW*.75f,StreetColor);
    Road(44,150,248,150,RW,Coral);Strip(205,128,250,172,Coral);
    Road(-236,214,-176,214,RW,StreetColor);
    if(bLarge){
        for(TActorIterator<APalmVehicle> It(GetWorld());It;++It) {
            const auto V=It->GetActorLocation()/100;auto Mark=Point(V.Y,V.X);
            if(Mark.X>Origin.X && Mark.X<Origin.X+Size.X && Mark.Y>Origin.Y && Mark.Y<Origin.Y+Size.Y) DrawRect(Coral,Mark.X-2,Mark.Y-2,4,4);
        }
        float S=FMath::Clamp(Size.X/600.f,.65f,1.1f);
        struct FPlace { float East, North; const TCHAR* Name; };
        const FPlace Places[]={{-110,-180,TEXT("SOUTH POINTE")},{-101,200,TEXT("MARINA")},{80,-80,TEXT("SOUTH BEACH")},{188,174,TEXT("SUNSET PIER")}};
        for(const FPlace& Place:Places){
            const auto Mark=Point(Place.East,Place.North);
            Label(Place.Name,Mark.X,Mark.Y,S,Cream,true);
        }
    }
    if(const APawn* Pawn=GetOwningPlayerController()->GetPawn()){
        const auto V=Pawn->GetActorLocation()/100;
        auto P=Point(V.Y,V.X);
        P.X=FMath::Clamp(P.X,Origin.X+4,Origin.X+Size.X-4);P.Y=FMath::Clamp(P.Y,Origin.Y+4,Origin.Y+Size.Y-4);
        const float L=bLarge?10.f:6.f;auto F=Pawn->GetActorForwardVector();
        DrawRect(Cream,P.X-2.5f,P.Y-2.5f,5,5);DrawLine(P.X,P.Y,P.X+F.Y*L,P.Y-F.X*L,Coral,3);
    }
}
void AGulfHUD::BeginPlay()
{
    Super::BeginPlay();
    // Up before the engine takes its own away at the end of its start. The later curtains, for the change of light, stay black.
    UGameViewportClient* Window = GetWorld()->GetGameViewport();
    if (!Window || UPalmMapStage::Cover(this) <= 0.f || !PalmCover::Wanted()) return;
    Front = PalmCover::Make();
    Window->AddViewportWidgetContent(Front.ToSharedRef(), 100);
}

void AGulfHUD::DropFront()
{
    if (!Front) return;
    if (UGameViewportClient* Window = GetWorld() ? GetWorld()->GetGameViewport() : nullptr) Window->RemoveViewportWidgetContent(Front.ToSharedRef());
    Front.Reset();
    PalmCover::Done();
}

void AGulfHUD::EndPlay(const EEndPlayReason::Type Reason)
{
    DropFront();
    Super::EndPlay(Reason);
}

void AGulfHUD::DrawHUD()
{
    Super::DrawHUD();
    auto* PC=Cast<APalmController>(GetOwningPlayerController());
    if(!Canvas || !PC) return;
    const float W=Canvas->ClipX,H=Canvas->ClipY,S=APalmController::MenuScale(W,H);
    const bool Detailed = DetailOverlay.GetValueOnGameThread() && !PalmClipWheelOnly() && !PalmMap::Of(GetWorld()).bIslandMaps;
    const float WheelScale = Detailed ? FMath::Clamp(FMath::Min(W/1400.f,H/850.f),.55f,3.f) : S;
    PrepareWheelArt(WheelScale);
    if (Detailed)
    {
        if (!Detail) Detail = MakeShared<FDetailHUD>();
        Detail->TakePictures();         // under the black curtain too, so that they are there when it lifts
    }

    const float MapCover=UPalmMapStage::Cover(this);
    if(MapCover>0.f) DrawRect(FLinearColor(0,0,0,MapCover),0,0,W,H);
    if(Front) Front->SetRenderOpacity(MapCover);
    if(MapCover<=0.f) DropFront();
    const EPalmScreen Page=PC->GetScreen();
    if(Page==EPalmScreen::Title){
        DrawRect(FLinearColor(.01f,.025f,.034f,.54f),0,0,W,H);
        const float X=W*.11f, Y=H*.22f, R=100*S;
        for (int32 I=0;I<100;++I) {
            const float T=(I+.5f)/50.f-1.f;
            if(T>0 && I%7==0) continue;
            const float Width=R*FMath::Sqrt(1.f-T*T);
            DrawRect(FLinearColor::LerpUsingHSV(FLinearColor(1.f,.7f,.25f),Coral,I/100.f),
                X+155*S-Width,Y+65*S+R*T,Width*2.f,R*.021f);
        }
        Label(TEXT("PALM"),X,Y,6.f*S,Cream);
        Label(TEXT("HEAT"),X+38*S,Y+96*S,6.f*S,Coral);
        DrawRect(Mint,X+38*S,Y+216*S,245*S,3*S);
        Label(TEXT("MIAMI BEACH  ·  OCEAN DRIVE"),X+38*S,Y+228*S,1.2f*S,Cream);
        Label(PC->UsesPad() ? TEXT("×   /   PLAY") : TEXT("ENTER   /   PLAY"),W*.5f,H*.85f,1.4f*S,Cream,true);
        return;
    }
    if(Page==EPalmScreen::Pause || Page==EPalmScreen::Controls || Page==EPalmScreen::Settings){
        const float X=W*.13f,Y=H*.23f;
        // The settings leave the right of the picture open, because some of them change it.
        const float Dimmed=Page==EPalmScreen::Settings?X+APalmController::MenuWidth*S:W;
        DrawRect(FLinearColor(.01f,.028f,.038f,.86f),0,0,Dimmed,H);
        Label(Page==EPalmScreen::Pause?TEXT("PAUSED"):Page==EPalmScreen::Settings?TEXT("SETTINGS"):TEXT("CONTROLS"),X,Y,3.5f*S,Cream);
        if(Page==EPalmScreen::Controls){
            struct FKeyRow { const TCHAR* Key; const TCHAR* Action; };       // a heading has no action
            static const FKeyRow OnFoot[]={{TEXT("ON FOOT"),nullptr},{TEXT("W A S D"),TEXT("Walk")},{TEXT("SHIFT / ALT"),TEXT("Sprint / walk")},
                {TEXT("SPACE / C"),TEXT("Jump / crouch")},{TEXT("F"),TEXT("Get into a car, talk, buy")},
                {TEXT("RIGHT / LEFT MOUSE"),TEXT("Aim / fire, or punch")},{TEXT("HOLD TAB"),TEXT("Choose a weapon")},
                {TEXT("1 – 6 / Q"),TEXT("Weapons 1 to 6 / put away")},{TEXT("R / G"),TEXT("Reload / grenade")},
                {TEXT("T / Y"),TEXT("Greet / taunt")},{TEXT("V"),TEXT("View")}};
            static const FKeyRow Rest[]={{TEXT("DRIVING"),nullptr},{TEXT("W / S"),TEXT("Gas / brake, reverse")},{TEXT("A / D"),TEXT("Steer")},
                {TEXT("SPACE"),TEXT("Handbrake")},{TEXT("V / C"),TEXT("View / look back")},{TEXT("K"),TEXT("Film view while driving")},{TEXT("H / G"),TEXT("Horn / grenade out of the window")},
                {TEXT("F"),TEXT("Get out")},{TEXT("ALWAYS"),nullptr},{TEXT("M / L"),TEXT("Map / time of day")},
                {TEXT("[  /  ]"),TEXT("Previous / next character")},{TEXT("ESC / F1"),TEXT("Pause / hide HUD")},
                {TEXT("F8 / F9"),TEXT("Let him play by himself / keep a film")}};
            auto Column=[&](TArrayView<const FKeyRow> Lines,float Left){
                for(int32 I=0;I<Lines.Num();++I){
                    // Leave the confirm/back strip its own row even when the
                    // controller guide has a longer column than the keyboard.
                    const float Row=Y+(98+I*(PC->UsesPad() ? 29 : 32))*S;
                    Label(Lines[I].Key,Left,Row,1.12f*S,Lines[I].Action?Mint:Coral);
                    if(Lines[I].Action)Label(Lines[I].Action,Left+185*S,Row,1.12f*S,Cream);
                }
            };
            if (PC->UsesPad())
            {
                const bool Zh=PalmText::Chinese();
                const FKeyRow Foot[]={
                    {TEXT("ON FOOT"),nullptr},
                    {Zh?TEXT("左 / 右摇杆"):TEXT("LS / RS"),Zh?TEXT("移动 / 视角"):TEXT("Move / look")},
                    {TEXT("L3 / R3"),Zh?TEXT("冲刺 / 近战"):TEXT("Sprint / melee")},
                    {TEXT("× / ○"),TEXT("Jump / crouch")},
                    {TEXT("△"),TEXT("Get into a car, talk, buy")},
                    {TEXT("L2 / R2"),TEXT("Aim / fire, or punch")},
                    {TEXT("L1 / R1"),Zh?TEXT("切换武器或商品"):TEXT("Cycle weapon or item")},
                    {TEXT("□"),Zh?TEXT("装填 / 店内选豆橛子"):TEXT("Reload / vine in shop")},
                    {Zh?TEXT("左 / 右"):TEXT("Left / Right"),Zh?TEXT("视角 / 购买"):TEXT("View / purchase")},
                    {Zh?TEXT("下"):TEXT("Down"),Zh?TEXT("收起武器"):TEXT("Holster")},
                    {TEXT("L2 + L1 / R1"),Zh?TEXT("豆橛子 / 手榴弹"):TEXT("Vine / grenade")},
                    {Zh?TEXT("L2 + 下"):TEXT("L2 + Down"),Zh?TEXT("靶场收靶 / 换纸"):TEXT("Retrieve / reset target")},
                    {TEXT("OPTIONS"),Zh?TEXT("暂停"):TEXT("Pause")}
                };
                const FKeyRow Drive[]={
                    {TEXT("DRIVING"),nullptr},
                    {TEXT("R2 / L2"),TEXT("Gas / brake, reverse")},
                    {TEXT("× / ○"),Zh?TEXT("手刹 / 喇叭"):TEXT("Handbrake / horn")},
                    {TEXT("□ / L1"),TEXT("View / look back")},
                    {TEXT("△ / R1"),Zh?TEXT("下车 / SU7 车内操作"):TEXT("Exit / SU7 console")},
                    {Zh?TEXT("下 / 右"):TEXT("Down / Right"),Zh?TEXT("辅助驾驶 / 预设路线"):TEXT("Pilot / preset route")},
                    {Zh?TEXT("导航"):TEXT("NAVIGATION"),nullptr},
                    {Zh?TEXT("触摸板 / 上"):TEXT("Touchpad / Up"),Zh?TEXT("打开地图"):TEXT("Open map")},
                    {Zh?TEXT("左摇杆"):TEXT("Left stick"),Zh?TEXT("选点  ·  □ 收藏地名"):TEXT("Cursor / □ Save")},
                    {TEXT("R1 / L1"),Zh?TEXT("常用地点 / 辅助前往"):TEXT("Places / Pilot")},
                    {TEXT("× / △ / ○"),Zh?TEXT("开始导航 / 清除 / 返回"):TEXT("Navigate / clear / back")}
                };
                Column(Foot,X);
                Column(Drive,X+500*S);
            }
            else
            {
                Column(OnFoot,X);
                Column(Rest,X+500*S);
            }
        }else{
            const UPalmAuto* const Auto=UPalmAuto::Of(GetWorld());
            const TCHAR* Main[]={TEXT("Resume"),TEXT("Controls"),TEXT("Settings"),Auto && Auto->IsOn()?TEXT("Play yourself"):TEXT("Let him play by himself"),PC->AsksToQuit()?TEXT("Press again to quit"):TEXT("Quit game")};
            const int32 Rows=Page==EPalmScreen::Pause?FMath::Min<int32>(APalmController::MenuRows(Page),UE_ARRAY_COUNT(Main)):APalmController::MenuRows(Page);
            for(int32 I=0;I<Rows;++I){
                const float Row=APalmController::MenuRowY(Page,I,H,S);
                const bool bHere=I==PC->GetMenuRow() && !PC->PointsAtBack();
                const FLinearColor Color=bHere?Mint:Cream;
                if(bHere)DrawRect(Coral,X-16*S,Row+3*S,4*S,25*S);
                Label(Page==EPalmScreen::Pause?Main[I]:PalmSettings::Name(I),X,Row,1.4f*S,Color);
                if(Page!=EPalmScreen::Settings)continue;
                const float Middle=X+APalmController::MenuValue*S;
                Label(PalmSettings::Value(I,*PC),Middle,Row,1.4f*S,Color,true);
                Label(TEXT("‹"),Middle-80*S,Row,1.4f*S,Color,true);
                Label(TEXT("›"),Middle+80*S,Row,1.4f*S,Color,true);
            }
            if(Page==EPalmScreen::Settings)Label(PalmSettings::Hint(PC->GetMenuRow()),X,H*.84f-36*S,S,FLinearColor(Cream.R,Cream.G,Cream.B,.65f));
        }
        const TCHAR* Footer=Page==EPalmScreen::Pause?TEXT("UP / DOWN    ·    ENTER TO SELECT"):TEXT("ENTER   /   BACK");
        if (PC->UsesPad()) Footer=PalmText::Chinese() ? TEXT("十字键 选择     × 确认     ○ 返回") : TEXT("D-pad  Select     ×  Confirm     ○  Back");
        Label(Footer,X,H*.84f,S,PC->PointsAtBack()?Mint:Cream);
        return;
    }
    if(PC->GetScreen()==EPalmScreen::Map){

        if(PalmMapBeachMM::On(this)){ PalmMapBeachMM::DrawBig(*this,Canvas,W,H,S,Detail?Detail->Own.Get():nullptr); return; }

        DrawRect(Dark,0,0,W,H);
        const float Y=H*.12f, D=H*.74f;
        Label(TEXT("MIAMI BEACH"),W*.5f,Y-40*S,2.f*S,Cream,true);
        Map({(W-D)*.5f,Y},{D,D},true);
        Label(TEXT("M   /   CLOSE MAP"),W*.5f,Y+D+12*S,S,Cream,true);
        return;
    }

    const auto Words=[&]{
        FString Word; int32 Step=0;
        if(MapCover<=0.f || Front || !UPalmMapBeachEdges::CoverWord(this,Word,Step))return;       // the picture has its own words

        const float WordA=FMath::Clamp((MapCover-.5f)*2.f,0.f,1.f);
        Label(Word,W*.5f,H*.455f,1.55f*S,FLinearColor(Cream.R,Cream.G,Cream.B,WordA),true);
        for(int32 I=0;I<5;++I)
            DrawRect(I==Step?FLinearColor(Coral.R,Coral.G,Coral.B,WordA):FLinearColor(Cream.R,Cream.G,Cream.B,.26f*WordA),
                W*.5f+(I-2.5f)*24*S+4*S,H*.455f+46*S,16*S,5*S);
    };

    // The panels come up with the picture. They stood there whole on the black before it, and now that the first picture waits for quick frames that was up to two seconds.
    static const auto* const Flow=IConsoleManager::Get().FindTConsoleVariableDataInt(TEXT("palm.Map.Flow"));
    const bool bVeil=MapCover>0.f && MapCover<1.f && Flow && Flow->GetValueOnGameThread();
    if(!bVeil)Words();
    ON_SCOPE_EXIT{if(bVeil){DrawRect(FLinearColor(0,0,0,MapCover),0,0,W,H);Words();}};

    auto* Hero=PC->GetHero();if(!Hero)return;
    if(MapCover>=1.f)return;
    if(Hero->IsDead()){
        DrawRect(FLinearColor(.12f,.015f,.023f,.5f),0,0,W,H);
        Label(TEXT("OUT COLD"),W*.5f,H*.42f,5*S,Coral,true);
        return;
    }
    if (FPalmArmory::Draw(*this, *Hero, W, H)) return;
    if(!PC->ShowsOverlay() || PalmClipWheelOnly()){ WeaponWheel(W,H,WheelScale); return; }
    if(const UPalmAuto* const Auto=UPalmAuto::Of(GetWorld())){
        const float Age=Auto->Since();       // a few seconds only: afterwards it would be in every film
        static const auto* const Say=IConsoleManager::Get().FindTConsoleVariableDataInt(TEXT("palm.Auto.Say"));       // 0: not a word on the screen, this one neither
        if(Age>=0.f && Age<7.f && (!Say || Say->GetValueOnGameThread()))Label(TEXT("He plays by himself  ·  any key takes over"),W*.5f,H*.13f,1.25f*S,FLinearColor(Cream.R,Cream.G,Cream.B,FMath::Clamp(7.f-Age,0.f,1.f)),true);
        float Old=0.f;
        if(const TCHAR* const Thought=Auto->GetThought(Old))       // and then what he has in mind
            Label(Thought,W*.5f,H*.13f,1.1f*S,FLinearColor(Cream.R,Cream.G,Cream.B,FMath::Clamp(FMath::Min(Old/.3f,(UPalmAuto::ThoughtLasts-Old)/.6f),0.f,1.f)),true);
    }
    if(const bool bKeeps=PalmClips::IsKeeping(); bKeeps || PalmClips::SinceLast()<2.5){          // under the stars
        const float Middle=W-81*S;
        DrawRect(Coral,Middle-50*S,69*S,9*S,9*S);
        Label(bKeeps?TEXT("Keeping it"):TEXT("Film kept"),Middle+4*S,62*S,.95f*S,Cream,true);
    }
    if (Detailed)
    {
        Detail->Draw(*this, *Canvas, *PC);
        if (!PalmClipLook()) LauncherReticle(W,H,WheelScale);
        WeaponWheel(W,H,WheelScale);
        return;
    }
    const float B=21*S,D=136*S,R=W-B-D;

    if(PalmMap::Of(GetWorld()).bIslandMaps){
        DrawRect(Dark,R-4*S,H-B-D-4*S,D+8*S,D+8*S);Map({R,H-B-D},{D,D},false);
        Label(PC->District(),R,H-B-D-29*S,1.03f*S,Cream);
    }

    if(PalmMapBeachMM::On(this) && !PalmClipNoMap()) PalmMapBeachMM::DrawMini(*this,Canvas,W,H,S);

    const float PW=272*S,Height=50*S,Top=H-Height-B;
    DrawRect(Dark,B,Top,PW,Height);DrawRect(Coral,B,Top,3*S,Height);
    const bool bClip=PalmClipHud();
    Label(Hero->GetWeaponLabel(),B+12*S,Top+7*S,.88f*S,Mint);

    Label(Hero->IsBeanInHand() ? FString::Printf(TEXT("%s     $%d"),PalmText::Chinese()?TEXT("近战"):TEXT("MELEE"),Hero->GetCash()) :
        Hero->IsGrenadeInHand() ? FString::Printf(TEXT("× %d     $%d"),Hero->GetGrenades(),Hero->GetCash()) :
        FString::Printf(TEXT("%d / %d     $%d"),Hero->GetAmmo(),Hero->GetReserveAmmo(),Hero->GetCash()),B+117*S,Top+7*S,.84f*S,Cream);
    DrawRect(FLinearColor(.12f,.16f,.14f,1),B+12*S,Top+34*S,PW-24*S,5*S);
    DrawRect(Mint,B+12*S,Top+34*S,(PW-24*S)*FMath::Clamp(Hero->GetHealth()/100.f,0.f,1.f),5*S);

    if(PalmWantedNow::Stars(Canvas,W,S,Hero->GetWantedLevel(),GetWorld()->GetTimeSeconds(),Coral,Dark)){}
    else if(Hero->GetWantedLevel()){
        for(int I=0;I<5;++I)DrawRect(I<Hero->GetWantedLevel()?Coral:Dark,W*.5f+(I-2.5f)*20*S,22*S,15*S,6*S);
    }
    FString Hint=Hero->GetInteractionHint();
    if(auto* Vehicle=Cast<APalmVehicle>(PC->GetPawn())){
        Label(FString::Printf(TEXT("%s  ·  %.0f km/h"),*Vehicle->GetDisplayName(),Vehicle->GetSpeedKmh()),W*.5f,H-80*S,1.25f*S,Cream,true);

        const FString Pilot=Vehicle->PilotHint(PalmText::Chinese());
        if(!Pilot.IsEmpty()) Label(Pilot,W*.5f,H-55*S,S,Mint,true);
        if(Hint.IsEmpty()||!(PalmMap::Of(GetWorld()).bOursPeople||PalmMap::Of(GetWorld()).bOursHero))Hint=TEXT("F  ·  Exit");

    }
    if(!Hint.IsEmpty())Label(Hint,W*.5f,H-31*S,S,Cream,true);

    if(bClip && !Hero->IsAiming() && !Hero->IsWeaponWheelOpen()){}
    else
    if(!LauncherReticle(W,H,S) && Hero->IsAiming()){ DrawLine(W*.5f-5,H*.5f,W*.5f+5,H*.5f,Cream,1);DrawLine(W*.5f,H*.5f-5,W*.5f,H*.5f+5,Cream,1); }
    if(Hero->IsWeaponWheelOpen())Label(TEXT("Tab   /   X     ·     Select gear"),W*.5f,H*.60f,1.15f*S,Cream,true);
    WeaponWheel(W,H,S);
}
