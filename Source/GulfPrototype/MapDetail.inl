/** Finds what the map has to show. Not for every picture: this goes through all the cars and people of the city. */
void LookAround(const APawn& Pawn)
{
    Patrols.Reset();
    Officers.Reset();
    Pickups.Reset();
    for (TActorIterator<APalmPickup> It(Pawn.GetWorld()); It; ++It)
        if (!It->IsHidden()) Pickups.Add(*It);
    APalmVehicle* Ronin = nullptr;
    for (TActorIterator<APalmVehicle> It(Pawn.GetWorld()); It; ++It)
    {
        if (It->IsHidden()) continue;
        if (It->IsBoarding() && It->GetDriverCharacter() == Hero) Own = *It;
        const FString Name = It->GetDisplayName();
        if (!Ronin && Name == TEXT("Ronin")) Ronin = *It;
        if (*It != &Pawn && *It != Own.Get() && It->GetVehicleKind() == EPalmVehicleKind::Car && Name.Contains(TEXT("Police")))
            Patrols.Add({*It, Name.Contains(TEXT("SWAT"))});
    }
    if (!Own.IsValid()) Own = Ronin;
    if (!Stars || bScenario) return;
    for (TActorIterator<APalmPed> It(Pawn.GetWorld()); It; ++It)
        if (It->IsOfficer() && It->IsAvailable() && !FPalmCrowd::IsAway(*It) && It->GetSquaredDistanceTo(&Pawn) < FMath::Square(6000.)) Officers.Add(*It);
}

void DrawMap()
{
    APawn* Pawn = PC->GetPawn();
    if (!Pawn) return;
    const FVector WorldPoint = Pawn->GetActorLocation();
    FVector2D Focus(WorldPoint.X * .01, WorldPoint.Y * .01);
    if (Now >= LookAt)
    {
        LookAt = Now + .25;
        LookAround(*Pawn);
    }
    APalmVehicle* Parked = Own.IsValid() && !Own->IsHidden() ? Own.Get() : nullptr;
    double Heading = Car ? Car->GetActorRotation().Yaw : PC->GetControlRotation().Yaw;
    if (!Car && Parked && Parked->IsBoarding())
    {
        const double Progress = Parked->GetBoardingProgress();
        const FVector At = Parked->GetActorLocation();
        Focus = FMath::Lerp(Focus, FVector2D(At.X * .01, At.Y * .01), Progress);
        Heading = Parked->GetActorRotation().Yaw;
    }
    const bool StoryMap = bScenario && Focus.X > -35. && Focus.X < 110. && Focus.Y > 32. && Focus.Y < 162.;
    const double Angle = FMath::DegreesToRadians(Heading);
    const double Dx = FMath::Cos(Angle), Dy = FMath::Sin(Angle);
    const double Zoom = (StoryMap ? 1. : .29) * (18.5 - (Car ? FMath::Min(6.8, double(Car->GetSpeedKmh()) * .16) : 0.));
    const double Radius = 720. / Zoom;
    auto Project = [&](double X, double Y)
    {
        const double East = X - Focus.X, North = Y - Focus.Y;
        const double Forward = Zoom * (East * Dx + North * Dy);
        const double Scale = 1. / FMath::Max(.35, 1. + Forward * .00043);
        return FVector2D(496. + Zoom * (North * Dx - East * Dy) * Scale, 1894. - Forward * .85 * Scale);
    };
    namespace Nav = PalmMapBeachMM::Style;
    const bool bChinese = PalmText::Chinese();
    const auto Trip = PalmMapBeachMM::Guidance(Pawn,bChinese);
    const auto Disc = [&](FVector2D Centre, double R, uint32 Color, float Alpha=1.f)
    {
        FVector2D Prev(R,0.);
        for (int I=1; I<=20; ++I)
        {
            const double T = I * (2. * UE_PI / 20.);
            const FVector2D Next(R*FMath::Cos(T),R*FMath::Sin(T));
            Tri(Centre,Centre+Prev,Centre+Next,Color,Alpha);
            Prev=Next;
        }
    };
    const auto Capsule = [&](float X,float Y,float W,float H,uint32 Color,float Alpha=1.f)
    {
        const float R=H*.5f;
        Rect(X+R,Y,W-H,H,Color,Alpha);
        Disc({X+R,Y+R},R,Color,Alpha);
        Disc({X+W-R,Y+R},R,Color,Alpha);
    };
    const FVector2D Clip[] = {{124,1585}, {868,1585}, {891,1608}, {891,2036}, {868,2059}, {124,2059}, {101,2036}, {101,1608}};
    auto Fill = [&](FVector2D A, FVector2D B, FVector2D C, FVector2D D, uint32 RGB, float Alpha)
    {
        FVector2D P[16] = {A, B, C, D}, Q[16];
        int Count = 4;
        for (int Side = 0; Side < 8; ++Side)
        {
            const FVector2D From = Clip[Side], Edge = Clip[(Side+1)%8] - From;
            auto Distance = [&](FVector2D Point)
            {
                return Edge.X * (Point.Y - From.Y) - Edge.Y * (Point.X - From.X);
            };
            int N = 0;
            FVector2D Previous = P[Count-1];
            double Before = Distance(Previous);
            for (int i = 0; i < Count; ++i)
            {
                const double After = Distance(P[i]);
                if ((Before < 0.) != (After < 0.))
                    Q[N++] = Previous + (P[i] - Previous) * (Before / (Before - After));
                if (After >= 0.) Q[N++] = P[i];
                Before = After;
                Previous = P[i];
            }
            if (N < 3) return;
            Count = N;
            for (int i = 0; i < Count; ++i) P[i] = Q[i];
        }
        for (int i = 2; i < Count; ++i) Tri(P[0], P[i-1], P[i], RGB, Alpha);
    };
    Fill({99,1583},{894,1583},{894,2062},{99,2062},Nav::Land,1.f);
    auto Area = [&](double X, double Y, double U, double V, uint32 RGB, float Alpha)
    {
        X = FMath::Max(X, Focus.X - Radius);
        Y = FMath::Max(Y, Focus.Y - Radius);
        U = FMath::Min(U, Focus.X + Radius);
        V = FMath::Min(V, Focus.Y + Radius);
        if (X < U && Y < V) Fill(Project(X,Y), Project(U,Y), Project(U,V), Project(X,V), RGB, Alpha);
    };
    struct FMapPlot { double X, Y, U, V; };
    const FMapPlot Roads[] = {{-6.5,-60,-1.5,220}, {-38,-60,-34,220}, {-45,43,36,48}, {-55,69,-4,74},
                              {-45,110,-4,115}, {40,133.5,111,139.5}, {106,60,112,220},
                              {7,155,130,161}, {-4,145,18,150}};
    auto Lot = [&](double X, double Y, double U, double V, int Lido = 0)
    {
        const double W = StoryMap ? (Lido ? .29 : .185) : .44;
        const uint32 RGB = Lido == 2 ? Nav::Pin : Lido ? 0x9882c3 : 0xcdd3db;
        const float Alpha = Lido ? .93f : .84f;
        Area(X,Y,U,V,Lido ? RGB : Nav::Block,Lido ? .47f : 1.f);
        Area(X,Y,U,Y+W,RGB,Alpha);
        Area(X,V-W,U,V,RGB,Alpha);
        Area(X,Y+W,X+W,V-W,RGB,Alpha);
        Area(U-W,Y+W,U,V-W,RGB,Alpha);
    };
    const FMapPlot Blocks[] = {
        {-24,32,-11,41}, {-24,49,-10,54}, {-23,55,-11,61}, {-23,62,-11,68},
        {-22,75,-11,80}, {-23,81,-11,86}, {-23,87,-11,93}, {-22,94,-11,101}, {-23,102,-11,109},
        {-25,117,-10,126}, {-25,127,-10,138}, {-23,139,-11,150},
        {5,30,17,42}, {5,49,17,57}, {5,65,18,76}, {6,88,19,102},
        {20,141,35,150}, {44,141,61,152}, {43,125,60,132}, {62,125,81,132}, {82,125,103,132},
        {68,142,89,152}, {90,142,103,152}, {115,126,128,140}, {115,142,124,152},
        {24,164,42,176}, {44,164,53,174}, {54,164,63,175}, {66,164,79,177}, {82,164,103,178}
    };
    auto Ribbon = [&](FVector2D A, FVector2D B, double Width, uint32 RGB, float Alpha)
    {
        const FVector2D Dir = (B-A).GetSafeNormal();
        const FVector2D Pad(-Dir.Y*Width, Dir.X*Width);
        Fill(A-Pad, B-Pad, B+Pad, A+Pad, RGB, Alpha);
    };
    if (StoryMap)
    {
        for (const auto& P : Roads) Area(P.X-.32,P.Y-.32,P.U+.32,P.V+.32,Nav::Casing,1.f);
        for (const auto& P : Roads) Area(P.X,P.Y,P.U,P.V,Nav::Road,1.f);
        for (const auto& P : Blocks) Lot(P.X,P.Y,P.U,P.V);
    }
    else
    {
        // Use the same transform for the road casings, carriageways and route.
        // Draw casings together first so a crossing has no seams through it.
        for (int Pass=0; Pass<3; ++Pass)
        {
            for (const auto& P : PalmMapBeach::Rects)
            {
                if (!(P.Show & PalmMapBeach::ShowMini) || P.E0 > Focus.X + Radius || P.E1 < Focus.X - Radius ||
                    -P.N1 > Focus.Y + Radius || -P.N0 < Focus.Y - Radius) continue;
                const bool Road = P.Kind==PalmMapBeach::K_Road || P.Kind==PalmMapBeach::K_Junction || P.Kind==PalmMapBeach::K_Alley;
                if (Road)
                {
                    if (Pass==0) continue;
                    const double Edge = Pass==1 ? 3./Zoom : 0.;
                    Area(P.E0-Edge,-P.N1-Edge,P.E1+Edge,-P.N0+Edge,
                         Pass==1 ? Nav::Casing : P.Kind==PalmMapBeach::K_Alley ? Nav::Alley : Nav::Road,1.f);
                    continue;
                }
                if (Pass) continue;
                uint32 Shade = Nav::Land;
                switch (P.Kind)
                {
                    case PalmMapBeach::K_Sea:
                    case PalmMapBeach::K_Pool: Shade=Nav::Water; break;
                    case PalmMapBeach::K_Beach: Shade=Nav::Sand; break;
                    case PalmMapBeach::K_Park: Shade=Nav::Park; break;
                    case PalmMapBeach::K_Path: Shade=0xfffbeb; break;
                    case PalmMapBeach::K_Building: Lot(P.E0,-P.N1,P.E1,-P.N0); continue;
                    case PalmMapBeach::K_Land: break;
                    default: continue;
                }
                Area(P.E0,-P.N1,P.E1,-P.N0,Shade,1.f);
            }
            if (!Pass) continue;
            for (const auto& P : PalmMapBeach::Lines)
                if ((P.Show & PalmMapBeach::ShowMini) && P.Kind==PalmMapBeach::K_Road)
                    Ribbon(Project(P.E0,-P.N0),Project(P.E1,-P.N1),.5*P.Width*Zoom+(Pass==1 ? 3. : 0.),Pass==1 ? Nav::Casing : Nav::Road,1.f);
        }
    }
    const bool Breached = StoryMap && Car && Focus.Y > 111. && Focus.X > 17.;
    if (UPalmHotelLobby::Asked()) Lot(17.5,112,39.5,127,Breached ? 2 : 1);
    if (StoryMap && Car && (!Breached || Focus.Y > 127.))
    {
        for (int Pass = 0; Pass < 2; ++Pass)
        {
            FVector2D Last(496,1873);
            auto Step = [&](double X, double Y)
            {
                const FVector2D Next = Project(X,Y);
                Ribbon(Last, Next, Pass ? 8. : 13., Pass ? Nav::Route : Nav::Outline, 1.f);
                Last = Next;
            };
            if (Breached && Focus.X < 106.)
            {
                Step(105.,136.5); Step(109.,140.5); Step(109.,187.);
            }
            else if (Focus.Y < 117.)
            {
                Step(-4.,Focus.Y+13.); Step(-4.,Focus.Y+63.);
            }
        }
    }
    if (!StoryMap && !Trip.Line.IsEmpty())
    {
        for (int Pass=0; Pass<2; ++Pass)
        {
            FVector2D Last(496.,1894.);
            for (const auto& Sample : Trip.Line)
            {
                const FVector2D Next = Project(Sample.X*.01,Sample.Y*.01);
                if ((Next-Last).SizeSquared() < 2.) continue;
                const FVector2D Cap=(Next-Last).GetSafeNormal()*1.75;
                Ribbon(Last-Cap,Next+Cap,Pass ? 9. : 13.,Pass ? Nav::Route : Nav::Outline,1.f);
                Last=Next;
            }
        }
    }
    auto Pin = [&](double X, double Y, const TCHAR* Name)
    {
        FVector2D At = Project(X,Y);
        double Fade = FMath::Min(FMath::Min(At.X - 123., 869. - At.X), FMath::Min(At.Y - 1607., 2037. - At.Y));
        if (Fade > 0.) Sprite(Name, At.X - 23., At.Y - 23., 46, 46, FMath::Min(1., Fade * .04));
    };
    if (StoryMap)
    {
        Pin(-17,65,TEXT("mapbar"));
        Pin(-17,84,TEXT("mapshop"));
        Pin(52,146,TEXT("mapbasket"));
        Pin(72,128,TEXT("mapcafe"));
        Pin(48,169,TEXT("mapgas"));
    }
    /** Where a place is on the map. Past its edge it is pulled back along its line from him: to clamp each side by itself would put it
        into a corner for nearly every direction. */
    auto Held = [&](const FVector& At, bool& bOnMap)
    {
        const FVector2D Him(496., 1894.), Off = Project(At.X*.01, At.Y*.01) - Him;
        const double Reach = FMath::Min(360. / FMath::Max(1., FMath::Abs(Off.X)), (Off.Y < 0. ? 274. : 130.) / FMath::Max(1., FMath::Abs(Off.Y)));
        bOnMap = Reach >= 1.;
        return Him + Off * FMath::Min(1., Reach);
    };
    if (!bScenario)
    {
        // What lies about to be picked up. When he is hurt, the way to the nearest medkit stays at the edge.
        const APalmPickup* Cure = nullptr;
        if (Hero && Hero->GetHealth() < 50.f)
            for (const auto& It : Pickups)
                if (It.IsValid() && It->GetItem() == TEXT("medkit") && (!Cure || It->GetSquaredDistanceTo(Pawn) < Cure->GetSquaredDistanceTo(Pawn))) Cure = It.Get();
        for (const auto& It : Pickups)
        {
            const APalmPickup* const Item = It.Get();
            if (!Item || Item->IsHidden()) continue;
            bool bOnMap = false;
            const FVector2D Q = Held(Item->GetActorLocation(), bOnMap);
            if (!bOnMap && Item != Cure) continue;
            const FName Kind = Item->GetItem();
            const uint32 RGB = Kind == TEXT("medkit") ? 0xff4b5c : Kind == TEXT("vest") ? 0xffd23c : Kind == TEXT("cash") ? 0x57d98b : 0xf4f1e6;
            for (const bool bRim : {true, false})
            {
                const double Half = bRim ? 18. : 13.;
                Fill(Q - FVector2D(0,Half), Q + FVector2D(Half,0), Q + FVector2D(0,Half), Q - FVector2D(Half,0), bRim ? 0x10131b : RGB, bRim ? .9f : 1.f);
            }
        }
        // A shopping bag for the store, kept distinct from the red route stop.
        if (const auto* Store = FPalmArmory::Find(Pawn->GetWorld()))
        {
            bool bVisible = false;
            const FVector2D Bag = Held(Store->Entrance(), bVisible);
            if (bVisible)
            {
                Disc(Bag,29.,0xffffff);
                Disc(Bag,24.,0x7757bd);
                Rect(Bag.X-12,Bag.Y-7,24,18,0xffffff);
                Line(Bag.X-6,Bag.Y-7,Bag.X-6,Bag.Y-13,4,0xffffff);
                Line(Bag.X+6,Bag.Y-7,Bag.X+6,Bag.Y-13,4,0xffffff);
                Line(Bag.X-6,Bag.Y-13,Bag.X+6,Bag.Y-13,4,0xffffff);
            }
        }
        if (Trip.bStop)
        {
            bool bOn=false;
            const FVector2D Tip=Held(Trip.Stop,bOn);
            if (bOn && Tip.Y > 1664.)
            {
                const auto PinCentre=Tip-FVector2D(0,33);
                Tri(Tip,PinCentre+FVector2D(21,7),PinCentre+FVector2D(-21,7),Nav::Pin);
                Disc(PinCentre,22.,Nav::Pin);
                Disc(PinCentre,8.,0xffffff);
            }
        }
        // Who waves for a lift, or where somebody wants to go.
        FVector Asked;
        bool bPerson = false, bOnMap = false;
        const UPalmFare* const Lift = UPalmFare::Of(Pawn->GetWorld());
        if (Lift && Lift->Mark(Asked, bPerson))
        {
            const FVector2D Q = Held(Asked, bOnMap);
            for (const bool bRim : {true, false})
            {
                const double Half = bRim ? 27. : 20.;
                Fill(Q - FVector2D(0,Half), Q + FVector2D(Half,0), Q + FVector2D(0,Half), Q - FVector2D(Half,0), bRim ? 0x10131b : 0xffc640, bRim ? .9f : 1.f);
            }
        }
    }
    if (!Car && Parked)
    {
        const FVector At = Parked->GetActorLocation();
        bool bOnMap = false;
        const FVector2D Edge = Held(At, bOnMap);
        const float Size = bOnMap ? 46.f : 40.f;
        if (bScenario) Pin(At.X*.01,At.Y*.01,TEXT("mapcar"));
        else Sprite(TEXT("mapcar"),Edge.X-Size*.5f,Edge.Y-Size*.5f,Size,Size,bOnMap ? 1.f : .75f);      // off the map: at its edge, the way to it
    }
    if (Stars && !bScenario) PalmWantedNow::Sweeps(*Target, Pawn->GetWorld(), Clip, Project, Origin, Scale);      // where they look for him, and which way
    for (int I=0; I<8; ++I)
    {
        const auto& A=Clip[I];
        const auto& B=Clip[(I+1)%8];
        Line(A.X,A.Y,B.X,B.Y,8,0xffffff);
    }
    if (Stars && (Breached || !StoryMap))
    {
        const double Pulse = FMath::Sin(Now * 5.25);
        const bool Alert = Pulse > 0.;
        Sprite(Alert ? TEXT("maprimred") : TEXT("maprimblue"),99,1583,794,478,.82 * FMath::Abs(Pulse));
        auto Mark = [&](const AActor& Unit, bool Red, float Size, bool Always)
        {
            const FVector At = Unit.GetActorLocation();
            const FVector2D Spot = Project(At.X*.01, At.Y*.01);
            const FVector2D Q(FMath::Clamp(Spot.X, 136., 856.), FMath::Clamp(Spot.Y, 1620., 2024.));
            if (Always || Q == Spot) Sprite(Red ? TEXT("mapred") : TEXT("mapblue"),Q.X-Size*.5f,Q.Y-Size*.5f,Size,Size);
        };
        APalmVehicle* Nearest[2] = {nullptr, nullptr};
        for (const FPatrol& It : Patrols)
            if (APalmVehicle* Unit = It.Unit.Get(); Unit && !Unit->IsHidden() &&
                (!Nearest[It.bTruck] || Unit->GetSquaredDistanceTo(Pawn) < Nearest[It.bTruck]->GetSquaredDistanceTo(Pawn))) Nearest[It.bTruck] = Unit;
        if (!bScenario)
        {
            for (const auto& Officer : Officers)
                if (Officer.IsValid() && Officer->IsAvailable()) Mark(*Officer, false, 32.f, false);
            for (const FPatrol& It : Patrols)
                if (APalmVehicle* Unit = It.Unit.Get(); Unit && !Unit->IsHidden() && Unit != Nearest[It.bTruck]) Mark(*Unit, Alert, 50.f, false);
        }
        if (Nearest[0]) Mark(*Nearest[0], !Alert, 68.f, true);
        if (Nearest[1]) Mark(*Nearest[1], Alert, 68.f, true);
    }
    // Compass rotates with the projected north vector. The vehicle points up.
    const FVector2D Compass(835,1640), North(-Dx,Dy), East(-Dy,-Dx);
    Disc(Compass+FVector2D(0,4),37,0x263e59,.18f);
    Disc(Compass,36,0xffffff);
    Tri(Compass-North*26.,Compass+East*12.,Compass-East*12.,0x8996a5);
    Tri(Compass+North*26.,Compass-East*12.,Compass+East*12.,Nav::Pin);
    if (Trip.Road && !StoryMap)
    {
        // The kerb can be across the street from the destination. Keep
        // the last walking instruction visible until the player steps out.
        const FString Title=Trip.Instruction && *Trip.Instruction ? Trip.Instruction :
            Trip.bArrived ? (bChinese ? TEXT("已抵达") : TEXT("Arrived")) : Trip.Road;
        const float TextWidth=Words(Title,0,0,32,0,1.f).GetTextSize(1.f).X/Scale;
        const float CaptionHeight=32.f*FMath::Min(1.f,462.f/FMath::Max(1.f,TextWidth));
        Capsule(120,1605,FMath::Min(562.f,TextWidth+94.f),68,Nav::Sign);
        if (Trip.bArrived)
        {
            Line(141,1638,153,1650,7,0xffffff);
            Line(153,1650,176,1625,7,0xffffff);
        }
        else if (Trip.Turn)
        {
            const int D=Trip.Turn==1 ? 1 : -1;
            Line(158-D*10,1654,158-D*10,1628,6,0xffffff);
            Line(158-D*10,1628,158+D*14,1628,6,0xffffff);
            if (Trip.Turn==2)
            {
                Line(144,1628,144,1652,6,0xffffff);
                Line(144,1652,135,1643,5,0xffffff);
                Line(144,1652,153,1643,5,0xffffff);
            }
            else
            {
                Line(158+D*14,1628,158+D*3,1617,6,0xffffff);
                Line(158+D*14,1628,158+D*3,1639,6,0xffffff);
            }
        }
        else
        {
            Line(158,1653,158,1624,6,0xffffff);
            Line(158,1624,144,1639,6,0xffffff);
            Line(158,1624,172,1639,6,0xffffff);
        }
        Text(Title,194,1638-CaptionHeight*.5f,CaptionHeight,0xffffff);
    }
    // True transverse ground scale at the location of the vehicle.
    const int ScaleMetres=Zoom>9. ? 5 : 20;
    const float BarWidth=ScaleMetres*Zoom;
    Capsule(123,1985,BarWidth+125,52,0xffffff);
    Rect(146,2009,BarWidth,5,Nav::Type);
    Rect(146,2001,4,13,Nav::Type);
    Rect(142+BarWidth,2001,4,13,Nav::Type);
    FLabelItem Unit=Words(FString::Printf(TEXT("%d m"),ScaleMetres),159+BarWidth,1997,26,Nav::Type,1.f);
    Target->DrawItem(Unit);
    const FVector2D Dot(496,1894);
    Disc(Dot,82,Nav::Route,.14f);
    Disc(Dot,54,Nav::Route,.20f);
    for (const bool Rim : {true,false})
    {
        const double R=Rim ? 1.22 : 1.;
        const auto Nose=Dot+FVector2D(0,-49)*R, Tail=Dot+FVector2D(0,15)*R;
        Tri(Nose,Tail,Dot+FVector2D(-37,35)*R,Rim ? 0xffffff : Nav::Route);
        Tri(Nose,Dot+FVector2D(37,35)*R,Tail,Rim ? 0xffffff : Nav::Outline);
    }
    if (bScenario) Sprite(TEXT("maptools"),911,1583,82,478);
}
