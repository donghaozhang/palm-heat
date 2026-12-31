// Street guidance belongs to the player, not a seat or an autopilot.
// Units are world centimetres until a distance is shown to the player.
#include "PalmAutoDrive.h"
#include "PalmText.h"
#include "Misc/ConfigCacheIni.h"

struct FPalmNavigation
{
    FVector Stop = FVector::ZeroVector;
    TWeakObjectPtr<const APawn> Source;
    TArray<FVector2D> Line;
    TArray<double> Remaining;
    int32 Here=0, Metres=0, Turn=0;
    double Retry=0., Arrival=-1.;
    FString English, Chinese, PlaceId, Name;
    bool bWalking=false, bChooseOnBoard=false, bBacking=false;
    FVector2D Address=FVector2D::ZeroVector;

    // For a walking choice the pin stays on the user's actual click.
    // Never route a vehicle to that point or draw a line through buildings.
    bool bWalkOnly=false;
    FVector2D WalkOrigin=FVector2D::ZeroVector;
    bool TrackWalk(const APawn& Pawn,double Now)
    {
        const FVector2D At(Pawn.GetActorLocation());
        const bool InCar=Pawn.IsA<APalmVehicle>();
        if (InCar && (Source.Get()!=&Pawn || FVector2D::Distance(At,WalkOrigin)>400.)) return false;
        if (Arrival>=0.) return Now-Arrival<=6.;
        const double Gap=FVector2D::Distance(At,Address);
        const int32 M=FMath::RoundToInt32(Gap*.01);
        if (!InCar && Gap<250.)
        {
            Arrival=Now;
            Metres=0;
            Chinese=TEXT("已步行到达");
            English=TEXT("ARRIVED ON FOOT");
            UE_LOG(LogTemp,Display,TEXT("PALM_PLACES arrived on foot"));
            return true;
        }
        const bool OnFoot=!InCar;
        if (M==Metres && bWalking==OnFoot && !Chinese.IsEmpty()) return true;
        if (!InCar && !bWalking) UE_LOG(LogTemp,Display,TEXT("PALM_PLACES walk marker gap_m=%.1f"),Gap*.01);
        bWalking=OnFoot;
        Metres=M;
        Chinese=InCar ? FString::Printf(TEXT("下车步行约 %d 米"),M) : FString::Printf(TEXT("距选点约 %d 米"),M);
        English=InCar ? FString::Printf(TEXT("WALK ABOUT %d M"),M) : FString::Printf(TEXT("PIN  ~%d M"),M);
        return true;
    }

    // At the kerb switch to the real shop entrance, without inventing a
    // walkable path through parked cars. The waypoint ends at the counter.
    bool WalkToShop(const APawn& Pawn, double Now)
    {
        if (PlaceId!=TEXT("armory") || !Pawn.IsA<AGulfCharacter>()) return false;
        const auto* Shop=FPalmArmory::Find(Pawn.GetWorld());
        if (!Shop) return false;
        const FVector HereNow=Pawn.GetActorLocation();
        const double Gap=FVector::Dist2D(HereNow,Shop->Entrance());
        if (Gap>7800.) return false;
        if (!bWalking) UE_LOG(LogTemp,Display,TEXT("PALM_PLACES walk shop gap_m=%.1f"),Gap*.01);
        bWalking=true;
        Turn=0;
        Metres=FMath::RoundToInt32(Gap*.01);
        if (Shop->AtCounter(HereNow))
        {
            Arrival=Now;
            Metres=0;
            English=TEXT("AT COUNTER");
            Chinese=TEXT("已到武器店柜台");
        }
        else if (Gap<250. || Shop->InShowroom(HereNow))
        {
            English=TEXT("GO TO COUNTER");
            Chinese=TEXT("请到柜台选购");
        }
        else
        {
            English=FString::Printf(TEXT("SHOP  %d M"),Metres);
            Chinese=FString::Printf(TEXT("步行至店门  %d 米"),Metres);
        }
        return true;
    }

    void Guide()
    {
        // Average the direction across either side of a junction. Lane changes
        // and kerb pull-outs must not be announced as street turns.
        int32 Depart=Here, Exit=Here;
        double Ahead=Remaining[Here];
        Turn=0;
        for (int32 I=Here+1; I+1<Line.Num() && Ahead-Remaining[I]<24000.; ++I)
        {
            while (Depart+1<I && Remaining[Depart+1]-Remaining[I]>=740.) ++Depart;
            Exit=FMath::Max(I+1,Exit);
            while (Exit+1<Line.Num() && Remaining[I]-Remaining[Exit]<740.) ++Exit;
            const auto In=Line[I]-Line[Depart], Out=Line[Exit]-Line[I];
            if (In.Size()<240. || Out.Size()<320.) continue;
            const double Bend=FMath::Atan2(FVector2D::CrossProduct(In,Out),FVector2D::DotProduct(In,Out));
            if (FMath::Abs(Bend)<.78) continue;
            Turn=FMath::Abs(Bend)>2.4 ? 2 : Bend>0. ? 1 : -1;
            Ahead-=Remaining[I];
            break;
        }
        const int32 M=FMath::Max(1,FMath::RoundToInt32(Ahead*.01));
        if (Arrival>=0.) { English=TEXT("ARRIVED"); Chinese=TEXT("已抵达目的地"); }
        else if (Turn)
        {
            English=FString::Printf(TEXT("%s %d M"),Turn==2 ? TEXT("U-TURN") : Turn<0 ? TEXT("LEFT") : TEXT("RIGHT"),M);
            Chinese=FString::Printf(TEXT("%d 米后%s"),M,Turn==2 ? TEXT("掉头") : Turn<0 ? TEXT("左转") : TEXT("右转"));
        }
        else if (Metres<60)
        {
            English=FString::Printf(TEXT("END %d M"),FMath::Max(1,Metres));
            Chinese=FString::Printf(TEXT("距终点 %d 米"),FMath::Max(1,Metres));
        }
        else
        {
            English=FString::Printf(TEXT("AHEAD %d M"),FMath::Min(M,240));
            Chinese=FString::Printf(TEXT("沿路前行 %d 米"),FMath::Min(M,240));
        }
    }

    bool Build(const APawn& Pawn, FVector2D Point, bool Snap, const PalmPlaces::FPlace* Preview=nullptr,
               bool AllowWalk=false)
    {
        TArray<FVector2D> Planned;
        FVector Kerb;
        if (Snap && Preview && Preview->DriveMetres>=0 && Preview->DriveLine.Num()>=2)
        {
            Planned=Preview->DriveLine;
            Kerb=Preview->Parking;
        }
        else if (!FPalmAutoDrive::NavigationRoute(Pawn,Point,Snap,Planned,Kerb) || Planned.Num()<2) return false;
        if (Snap)
        {
            // A place selected on foot has no vehicle heading yet. Pick its
            // driving approach once on boarding, never move a road pin.
            bChooseOnBoard=!PlaceId.IsEmpty() && !Pawn.IsA<APalmVehicle>();
            Address=Point;
        }
        bBacking=false;
        Source=&Pawn;
        Stop=Kerb;
        Here=0;
        Line=MoveTemp(Planned);
        Remaining.SetNumUninitialized(Line.Num());
        Remaining.Last()=0.;
        for (int32 I=Line.Num()-2; I>=0; --I)
            Remaining[I]=Remaining[I+1]+FVector2D::Distance(Line[I],Line[I+1]);
        Metres=FMath::RoundToInt32(Remaining[0]*.01);
        // Offer this only on a fresh confirmation from a parked car.
        // Explicit driving, recalculation and boarding keep the road target.
        const auto* Car=Cast<APalmVehicle>(&Pawn);
        if (Snap && AllowWalk && Car && (Preview ? Preview->bOfferWalk :
            FPalmAutoDrive::PreferWalk(*Car,Point,Kerb,Metres)))
        {
            UE_LOG(LogTemp,Display,TEXT("PALM_PLACES walk here drive_m=%d direct_m=%.1f"),Metres,
                   FVector2D::Distance(FVector2D(Pawn.GetActorLocation()),Point)*.01);
            bWalkOnly=true;
            WalkOrigin=FVector2D(Pawn.GetActorLocation());
            Stop=FVector(Point,0.);
            Line.Reset();
            Remaining.Reset();
            return TrackWalk(Pawn,Pawn.GetWorld()->GetTimeSeconds());
        }
        Guide();
        UE_LOG(LogTemp,Display,TEXT("PALM_GPS %s car=%d length=%d samples=%d stop=%.0f,%.0f cue=%s"),
               Snap ? TEXT("set") : TEXT("replan"),Pawn.IsA<APalmVehicle>(),Metres,Line.Num(),Stop.X,Stop.Y,*English);
        return true;
    }

    void Follow(const APawn& Pawn,double Now)
    {
        if (Arrival>=0.) return;
        const FVector2D At(Pawn.GetActorLocation());
        const bool Changed=Source.Get()!=&Pawn;
        const auto* Vehicle=Cast<APalmVehicle>(&Pawn);
        if (Changed && Vehicle && bChooseOnBoard && Build(Pawn,Address,true)) return;
        // Forward-only progress is intentional at intersections. After a
        // reverse, update the missing first metres once the car stops.
        if (Vehicle && Vehicle->GetSignedSpeed()<-40.f) bBacking=true;
        const bool Backed=bBacking && Vehicle && Vehicle->GetSignedSpeed()>-6.f;
        if (Backed) bBacking=false;
        double Best=UE_BIG_NUMBER;
        int32 Next=Here;
        FVector2D Foot=Line[Here];
        // Local progress prevents a U-turn from snapping to its return lane.
        for (int32 I=Here; I+1<Line.Num() && I<Here+15; ++I)
        {
            const auto D=Line[I+1]-Line[I];
            const auto P=Line[I]+D*FMath::Clamp(FVector2D::DotProduct(At-Line[I],D)/FMath::Max(1.,D.SizeSquared()),0.,1.);
            const double Range=(At-P).Size();
            if (Range<Best) { Best=Range; Next=I; Foot=P; }
        }
        if ((Changed || Best>1050. || (Backed && Best>150.)) && Now>=Retry)
        {
            Retry=Now+1.1;
            if (Build(Pawn,FVector2D(Stop),false)) return;
            // Keep the pin while off the network. Do not draw an invented
            // shortcut across water, buildings or the wrong carriageway.
            Metres=-1;
            Turn=0;
            Chinese=TEXT("请返回道路");
            English=TEXT("REJOIN ROAD");
            return;
        }
        if (Changed || Best>1050.) return;
        Here=Next;
        Line[Here]=Foot;
        Remaining[Here]=Remaining[Here+1]+(Line[Here+1]-Foot).Size();
        Metres=FMath::RoundToInt32(Remaining[Here]*.01);
        // A fast drive-by is not an arrival. Leave guidance active if
        // the driver misses the stop and heads on through the junction.
        if (Metres<=7 && (At-FVector2D(Stop)).Size()<640. && (!Vehicle || Vehicle->GetSpeedKmh()<5.f))
        {
            Metres=0;
            Arrival=Now;
            UE_LOG(LogTemp,Display,TEXT("PALM_GPS arrived"));
        }
        Guide();
    }
};

bool APalmController::ReadTrip(PalmMapBeachMM::FGuidance& Out, bool Chinese) const
{
    if (!Trip) return false;
    Out.bStop=true;
    Out.Stop=Trip->Stop;
    Out.bWalkOnly=Trip->bWalkOnly;
    if (Trip->bWalking && !Trip->bWalkOnly)
        if (const auto* Shop=FPalmArmory::Find(GetWorld())) Out.Stop=Shop->Entrance();
    Out.Metres=Trip->Metres;
    Out.bArrived=Trip->Arrival>=0.;
    Out.Turn=Trip->Turn;
    Out.Road=Chinese ? TEXT("地图选点") : TEXT("MAP PIN");
    if (!Trip->Name.IsEmpty()) Out.Road=*Trip->Name;
    Out.Instruction=Chinese ? *Trip->Chinese : *Trip->English;
    if (!Trip->bWalkOnly && !Trip->bWalking && !Out.bArrived && Out.Metres>=0) Out.Line=MakeConstArrayView(Trip->Line).RightChop(Trip->Here);
    return true;
}

void APalmController::ForgetTrip()
{
    if (Trip) UE_LOG(LogTemp,Display,TEXT("PALM_GPS cleared"));
    Trip.Reset();
}

void APalmController::OpenNavigator()
{
    int32 W=0,H=0;
    GetViewportSize(W,H);
    const FVector Focus=Trip ? Trip->Stop : GetPawn() ? GetPawn()->GetActorLocation() : FVector::ZeroVector;
    CursorUV=PalmMapBeachMM::WorldToCursor(W,H,FVector2D(Focus));
    PlaceIndex=INDEX_NONE;
    Places.Reset();
    if (GetPawn()) PalmPlaces::Read(*GetPawn(),Places);
    // Route each listed address once while the map is paused. Listing and
    // browsing the stops must not advance the pilot or replace a live pin.
    if (const auto* Car=Cast<APalmVehicle>(GetPawn()); Car && IsPaused())
    {
        for (auto& P : Places)
        {
            if (!FPalmAutoDrive::NavigationRoute(*Car,P.Approach(),true,P.DriveLine,P.Parking) || P.DriveLine.Num()<2) continue;
            double Length=0.;
            for (int32 I=P.DriveLine.Num()-1; I>0; --I) Length+=FVector2D::Distance(P.DriveLine[I],P.DriveLine[I-1]);
            P.DriveMetres=FMath::RoundToInt32(Length*.01);
            P.bOfferWalk=P.Id!=TEXT("armory") && FPalmAutoDrive::PreferWalk(*Car,P.Approach(),P.Parking,P.DriveMetres);
        }
    }
    if (!bReadFavourites)
    {
        if (!PlaysUnattended() && GConfig)
            GConfig->GetArray(TEXT("PalmPlaces"),TEXT("Saved"),Favourites,GGameUserSettingsIni);
        bReadFavourites=true;
    }
    for (auto& P : Places) P.Saved=Favourites.Contains(P.Id);
    Places.StableSort([](const PalmPlaces::FPlace& A,const PalmPlaces::FPlace& B){return A.Saved && !B.Saved;});
    bMapPoint=Pad.bActive;
    RejectUntil=0.;
    MapStick=FVector2D::ZeroVector;
}

bool APalmController::PointWithMouse(bool Click)
{
    float X,Y;
    if (!GetMousePosition(X,Y)) return false;
    if (!Click && (Pad.bActive || bMapPoint || !FApp::HasFocus())) return false;
    int32 W=0,H=0;
    GetViewportSize(W,H);
    if (!PalmMapBeachMM::PointerToCursor(W,H,FVector2D(X,Y),CursorUV)) return false;
    Pad.bActive=false;
    bMapPoint=true;
    return true;
}

void APalmController::FocusPlace(int32 Index)
{
    PlaceIndex=Index;
    RejectUntil=0.;
    MapStick=FVector2D::ZeroVector;
    bMapPoint=true;
    if (!Places.IsValidIndex(Index)) return;
    int32 W=0,H=0;
    GetViewportSize(W,H);
    CursorUV=PalmMapBeachMM::WorldToCursor(W,H,FVector2D(Places[Index].At));
    const auto& P=Places[Index];
    UE_LOG(LogTemp,Display,TEXT("PALM_PLACES focus=%s row=%d"),*P.Id,Index);
    if (P.DriveMetres>=0)
        UE_LOG(LogTemp,Display,TEXT("PALM_PREVIEW id=%s drive_m=%d walk_m=%.1f stop=%.0f,%.0f"),
               *P.Id,P.DriveMetres,FVector::Dist2D(P.At,P.Parking)*.01,P.Parking.X,P.Parking.Y);
}

void APalmController::SavePlace()
{
    if (!Places.IsValidIndex(PlaceIndex)) return;
    auto& P=Places[PlaceIndex];
    P.Saved=!P.Saved;
    if (P.Saved) Favourites.AddUnique(P.Id);
    else Favourites.Remove(P.Id);
    if (!PlaysUnattended() && GConfig)
    {
        GConfig->SetArray(TEXT("PalmPlaces"),TEXT("Saved"),Favourites,GGameUserSettingsIni);
        GConfig->Flush(false,GGameUserSettingsIni);
    }
    UE_LOG(LogTemp,Display,TEXT("PALM_PLACES saved=%d id=%s"),int32(P.Saved),*P.Id);
}

void APalmController::ConfirmDestination(bool bAssist)
{
    if (!GetPawn()) return;
    int32 W=0,H=0;
    GetViewportSize(W,H);
    auto NewTrip=MakeShared<FPalmNavigation>();
    auto At=PalmMapBeachMM::CursorToWorld(W,H,CursorUV);
    const auto* Choice=Places.IsValidIndex(PlaceIndex) ? &Places[PlaceIndex] : nullptr;
    if (Choice)
    {
        NewTrip->PlaceId=Choice->Id;
        NewTrip->Name=Choice->Label;
        At=Choice->Approach();
    }
    if (!NewTrip->Build(*GetPawn(),At,true,IsPaused() ? Choice : nullptr,!bAssist && (!Choice || Choice->bOfferWalk)))
    {
        RejectUntil=FPlatformTime::Seconds()+2.;
        UE_LOG(LogTemp,Display,TEXT("PALM_GPS unavailable"));
        return;
    }
    // A normal pin never engages the pilot. A dedicated shortcut can
    // engage it after the new legal stop has replaced the old one.
    if (auto* Car=Cast<APalmVehicle>(GetPawn())) PalmMapBeachMM::CancelPilot(*Car);
    if (auto* Bot=UPalmAuto::Of(GetWorld()); Bot && Bot->IsOn()) Bot->Set(false,TEXT("selected destination"));
    Trip=NewTrip;
    UE_LOG(LogTemp,Display,TEXT("PALM_PLACES navigate=%s assist=%d"),*Trip->PlaceId,int32(bAssist));
    ToggleMap();
    if (bAssist)
        if (auto* Car=Cast<APalmVehicle>(GetPawn())) Car->StartNavigationPilot();
}

void APalmController::TickNavigation(float Dt)
{
    if (Screen==EPalmScreen::Map)
    {
        if (!PalmMapBeachMM::On(this)) return;
        // The map reticle belongs to the stick or arrow keys. Never poll a
        // desktop pointer over it while waiting for the player to confirm.
        const double Speed=FMath::Clamp((MapStick.Size()-.19)/.81,0.,1.);
        if (Speed>0. && PlaceIndex==INDEX_NONE)
        {
            CursorUV=(CursorUV+MapStick.GetSafeNormal()*(Speed*Speed*.48*Dt)).ClampAxes(0.,1.);
            bMapPoint=Pad.bActive=true;
        }
        return;
    }
    const double Now=GetWorld()->GetTimeSeconds();
    if (!Trip || !GetPawn()) return;
    if (!PalmMapBeachMM::On(this)) { ForgetTrip(); return; }
    if (Trip->bWalkOnly)
    {
        if (!Trip->TrackWalk(*GetPawn(),Now)) ForgetTrip();
        return;
    }
    const bool Shop=Trip->PlaceId==TEXT("armory");
    if (Trip->Arrival>=0.)
    {
        if (Shop && !Trip->bWalking && GetPawn()->IsA<AGulfCharacter>()) Trip->Arrival=-1.;
        else
        {
            const double Grace=Shop && !Trip->bWalking ? 120. : 6.;
            if (Now-Trip->Arrival>Grace || FVector::Dist2D(GetPawn()->GetActorLocation(),Trip->Stop)>7800.) ForgetTrip();
            return;
        }
    }
    if (Trip->WalkToShop(*GetPawn(),Now)) return;
    if (Trip->bWalking) { Trip->bWalking=false; Trip->Source.Reset(); Trip->Retry=0.; }
    Trip->Follow(*GetPawn(),Now);
    if (Trip->Arrival>=0. && Shop)
    {
        Trip->Chinese=TEXT("已到店附近  ·  下车步行");
        Trip->English=TEXT("PARKED  /  WALK TO SHOP");
        // A shorter approach can end on the opposite kerb. Announce the
        // remaining walk from the real parking spot, not the shifted pin.
        if (const auto* Store=FPalmArmory::Find(GetWorld()))
        {
            const FVector ToDoor=Store->Entrance()-GetPawn()->GetActorLocation();
            if (FVector::DotProduct(ToDoor,GetPawn()->GetActorRightVector()) < -550.)
            {
                const int32 Walk=FMath::RoundToInt32(ToDoor.Size2D()*.01);
                Trip->Chinese=FString::Printf(TEXT("店在对街 · 步行约%d米"),Walk);
                Trip->English=FString::Printf(TEXT("ACROSS ROAD / WALK %d M"),Walk);
            }
        }
    }
}

bool APalmController::HandleNavigation(const FInputKeyEventArgs& Params)
{
    const FKey K=Params.Key;
    const bool Down=Params.Event==IE_Pressed;
    if ((K==EKeys::MouseX || K==EKeys::MouseY) && !Params.IsSimulatedInput())
    {
        // Mac recapture can generate a large relative motion on the first
        // gameplay frame. It is not a request to rotate the camera.
        if (Screen==EPalmScreen::Map || !FApp::HasFocus() || (PlaysUnattended() && Pad.bActive) ||
            (Screen==EPalmScreen::Playing && FPlatformTime::Seconds()-ScreenAt<.18)) return true;
    }
    if (Screen==EPalmScreen::Playing && Down)
    {
        bool Open=false;
        if (auto* Car=Cast<APalmVehicle>(GetPawn()); Car && Car->HandleCabinKey(K,Open))
        {
            Pad.bActive=K.IsGamepadKey();
            if (Open) ToggleMap();
            return true;
        }
    }
    if (K==EKeys::M && Down) Pad.bActive=false;
    const bool Touch=K==EKeys::Gamepad_Special_Left;
    if (Screen==EPalmScreen::Playing && (Touch || K==EKeys::Gamepad_DPad_Up))
    {
        if (Down) { Pad.bActive=true; ToggleMap(); }
        return true;
    }
    if (Screen!=EPalmScreen::Map) return false;
    if (Touch || K==EKeys::Gamepad_FaceButton_Right || K==EKeys::Gamepad_Special_Right)
    {
        if (Down) { Pad.bActive=true; ToggleMap(); }
        return true;
    }
    if (!PalmMapBeachMM::On(this)) return false;
    if (Down && !Places.IsEmpty())
    {
        const bool HasPlace=Places.IsValidIndex(PlaceIndex);
        if (K==EKeys::Tab || K==EKeys::Gamepad_RightShoulder)
        {
            Pad.bActive=K.IsGamepadKey();
            FocusPlace(HasPlace ? INDEX_NONE : 0);
            return true;
        }
        if (K==EKeys::LeftMouseButton)
        {
            float X,Y;
            int32 W=0,H=0;
            GetViewportSize(W,H);
            bool Save=false,Assist=false;
            const int32 Hit=GetMousePosition(X,Y) ? PalmPlaces::FLayout(W,H,Places.Num()).Hit(X,Y,Save,Assist) : INDEX_NONE;
            if (Hit!=INDEX_NONE)
            {
                Pad.bActive=false;
                if (Hit==Places.Num() && !HasPlace) { FocusPlace(0); return true; }
                if (Places.IsValidIndex(Hit)) FocusPlace(Hit);
                if (Save) SavePlace();
                else if (!Assist || (GetPawn() && GetPawn()->ActorHasTag(TEXT("PalmEV")))) ConfirmDestination(Assist);
                return true;
            }
        }
        if (HasPlace)
        {
            const int Step=(K==EKeys::Down || K==EKeys::Gamepad_DPad_Down || K==EKeys::Gamepad_LeftStick_Down)
                          -(K==EKeys::Up || K==EKeys::Gamepad_DPad_Up || K==EKeys::Gamepad_LeftStick_Up);
            if (Step)
            {
                Pad.bActive=K.IsGamepadKey();
                FocusPlace((PlaceIndex+Step+Places.Num())%Places.Num());
                return true;
            }
            if (K==EKeys::F || K==EKeys::Gamepad_FaceButton_Left)
            {
                Pad.bActive=K.IsGamepadKey();
                SavePlace();
                return true;
            }
        }
        // The driver can still explicitly request the road route for a
        // nearby address or a free pin instead of accepting a walking cue.
        if (K==EKeys::Y || K==EKeys::Gamepad_LeftShoulder)
        {
            if (!HasPlace && K==EKeys::Y && !bMapPoint && !PointWithMouse(false)) return true;
            Pad.bActive=K.IsGamepadKey();
            if (GetPawn() && GetPawn()->ActorHasTag(TEXT("PalmEV"))) ConfirmDestination(true);
            return true;
        }
    }
    if (Params.Event==IE_Axis)
    {
        if (K==EKeys::Gamepad_LeftX) MapStick.X=Params.AmountDepressed;
        if (K==EKeys::Gamepad_LeftY) MapStick.Y=-Params.AmountDepressed;
        return false;
    }
    if (K==EKeys::LeftMouseButton)
    {
        if (Down && PointWithMouse(true)) { PlaceIndex=INDEX_NONE; ConfirmDestination(); }
        return true;
    }
    if (K==EKeys::RightMouseButton || K==EKeys::Gamepad_FaceButton_Top || K==EKeys::BackSpace)
    {
        if (Down)
        {
            Pad.bActive=K.IsGamepadKey();
            if (auto* Car=Cast<APalmVehicle>(GetPawn())) PalmMapBeachMM::CancelPilot(*Car);
            PlaceIndex=INDEX_NONE;
            ForgetTrip();
            RejectUntil=0.;
        }
        return true;
    }
    if (K==EKeys::Enter || K==EKeys::Gamepad_FaceButton_Bottom)
    {
        if (Down)
        {
            // Enter also accepts the pointer if no virtual cursor was moved.
            if (K==EKeys::Enter && !bMapPoint && !PointWithMouse(false)) return true;
            Pad.bActive=K.IsGamepadKey();
            ConfirmDestination();
        }
        return true;
    }
    const int DX=(K==EKeys::Right || K==EKeys::Gamepad_DPad_Right)-(K==EKeys::Left || K==EKeys::Gamepad_DPad_Left);
    const int DY=(K==EKeys::Down || K==EKeys::Gamepad_DPad_Down)-(K==EKeys::Up || K==EKeys::Gamepad_DPad_Up);
    if (DX || DY)
    {
        if (PlaceIndex!=INDEX_NONE) return true;
        if (Down || Params.Event==IE_Repeat)
        {
            CursorUV=(CursorUV+FVector2D(DX,DY)*.018).ClampAxes(0.,1.);
            Pad.bActive=K.IsGamepadKey();
            bMapPoint=true;
        }
        return true;
    }
    return false;
}
