// Street guidance belongs to the player, not a seat or an autopilot.
// Units are world centimetres until a distance is shown to the player.
#include "PalmAutoDrive.h"

struct FPalmNavigation
{
    FVector Stop = FVector::ZeroVector;
    TWeakObjectPtr<const APawn> Source;
    TArray<FVector2D> Line;
    TArray<double> Remaining;
    int32 Here=0, Metres=0, Turn=0;
    double Retry=0., Arrival=-1.;
    FString English, Chinese;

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

    bool Build(const APawn& Pawn, FVector2D Point, bool Snap)
    {
        TArray<FVector2D> Planned;
        FVector Kerb;
        if (!FPalmAutoDrive::NavigationRoute(Pawn,Point,Snap,Planned,Kerb) || Planned.Num()<2) return false;
        Source=&Pawn;
        Stop=Kerb;
        Here=0;
        Line=MoveTemp(Planned);
        Remaining.SetNumUninitialized(Line.Num());
        Remaining.Last()=0.;
        for (int32 I=Line.Num()-2; I>=0; --I)
            Remaining[I]=Remaining[I+1]+FVector2D::Distance(Line[I],Line[I+1]);
        Metres=FMath::RoundToInt32(Remaining[0]*.01);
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
        if ((Changed || Best>1050.) && Now>=Retry)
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
        const auto* Vehicle=Cast<APalmVehicle>(&Pawn);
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
    Out.Metres=Trip->Metres;
    Out.bArrived=Trip->Arrival>=0.;
    Out.Turn=Trip->Turn;
    Out.Road=Chinese ? TEXT("地图选点") : TEXT("MAP PIN");
    Out.Instruction=Chinese ? *Trip->Chinese : *Trip->English;
    if (!Out.bArrived && Out.Metres>=0) Out.Line=MakeConstArrayView(Trip->Line).RightChop(Trip->Here);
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

void APalmController::ConfirmDestination()
{
    if (!GetPawn()) return;
    int32 W=0,H=0;
    GetViewportSize(W,H);
    auto NewTrip=MakeShared<FPalmNavigation>();
    const auto At=PalmMapBeachMM::CursorToWorld(W,H,CursorUV);
    if (!NewTrip->Build(*GetPawn(),At,true))
    {
        RejectUntil=FPlatformTime::Seconds()+2.;
        UE_LOG(LogTemp,Display,TEXT("PALM_GPS unavailable"));
        return;
    }
    // Selection is guidance only. It must never start driving or leave a
    // previous pilot in charge of a different destination.
    if (auto* Car=Cast<APalmVehicle>(GetPawn())) PalmMapBeachMM::CancelPilot(*Car);
    if (auto* Bot=UPalmAuto::Of(GetWorld()); Bot && Bot->IsOn()) Bot->Set(false,TEXT("selected destination"));
    Trip=NewTrip;
    ToggleMap();
}

void APalmController::TickNavigation(float Dt)
{
    if (Screen==EPalmScreen::Map)
    {
        if (!PalmMapBeachMM::On(this)) return;
        // The map reticle belongs to the stick or arrow keys. Never poll a
        // desktop pointer over it while waiting for the player to confirm.
        const double Speed=FMath::Clamp((MapStick.Size()-.19)/.81,0.,1.);
        if (Speed>0.)
        {
            CursorUV=(CursorUV+MapStick.GetSafeNormal()*(Speed*Speed*.48*Dt)).ClampAxes(0.,1.);
            bMapPoint=Pad.bActive=true;
        }
        return;
    }
    const double Now=GetWorld()->GetTimeSeconds();
    if (!PalmMapBeachMM::On(this) || (Trip->Arrival>=0. && Now-Trip->Arrival>6.)) ForgetTrip();
    else if (GetPawn()) Trip->Follow(*GetPawn(),Now);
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
    if (Params.Event==IE_Axis)
    {
        if (K==EKeys::Gamepad_LeftX) MapStick.X=Params.AmountDepressed;
        if (K==EKeys::Gamepad_LeftY) MapStick.Y=-Params.AmountDepressed;
        return false;
    }
    if (K==EKeys::LeftMouseButton)
    {
        if (Down && PointWithMouse(true)) ConfirmDestination();
        return true;
    }
    if (K==EKeys::RightMouseButton || K==EKeys::Gamepad_FaceButton_Top || K==EKeys::BackSpace)
    {
        if (Down)
        {
            Pad.bActive=K.IsGamepadKey();
            if (auto* Car=Cast<APalmVehicle>(GetPawn())) PalmMapBeachMM::CancelPilot(*Car);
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
