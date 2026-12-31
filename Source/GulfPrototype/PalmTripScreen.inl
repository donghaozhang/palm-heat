// A small north-up display, in the UV rectangle of the centre screen.
// Only the occupied car updates, at most six times per game second.
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PalmRoster.h"
#include "PalmMapBeach_MiniMap.inl"
#include "TextureResource.h"

struct FPalmTripScreen
{
    int32 W=0,H=0;
    TArray<FColor> Pixels;
    double Next=-1.;
    int32 LastState=INDEX_NONE;
    bool Reported=false;

    void Rect(int32 X,int32 Y,int32 Width,int32 Height,FColor Colour)
    {
        const int32 EndX=FMath::Min(W,X+Width),EndY=FMath::Min(H,Y+Height);
        const int32 First=FMath::Max(0,X);
        for (int32 J=FMath::Max(0,Y); J<EndY; ++J)
            for (int32 I=First; I<EndX; ++I) Pixels[J*W+I]=Colour;
    }
    void Stroke(FVector2D A,FVector2D B,int32 R,FColor Colour)
    {
        if (FMath::Min(A.X,B.X)>W+R || FMath::Max(A.X,B.X)<-R || FMath::Min(A.Y,B.Y)>H+R || FMath::Max(A.Y,B.Y)<-R) return;
        const int32 Steps=FMath::Clamp(FMath::CeilToInt((B-A).GetAbsMax()),1,2400);
        for (int32 I=0; I<=Steps; ++I)
        {
            const FVector2D P=FMath::Lerp(A,B,double(I)/Steps);
            Rect(FMath::RoundToInt(P.X)-R,FMath::RoundToInt(P.Y)-R,R*2+1,R*2+1,Colour);
        }
    }
    // Five columns, seven pixels tall. Only words needed on this display.
    void Text(const TCHAR* Message,int32 X,int32 Y,int32 Size,FColor Ink)
    {
        static const TCHAR Keys[]=TEXT("0123456789 ABCDEFGHIJKLMNOPQRSTUVWXYZ/-");
        static const uint8 Glyph[][5]={
            {62,65,65,65,62},{0,66,127,64,0},{98,81,73,73,70},{34,65,73,73,54},{24,20,18,127,16},
            {39,69,69,69,57},{62,73,73,73,50},{1,113,9,5,3},{54,73,73,73,54},{38,73,73,73,62},
            {},{126,9,9,9,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},{127,73,73,73,65},
            {127,9,9,9,1},{62,65,73,73,58},{127,8,8,8,127},{65,65,127,65,65},{32,64,65,63,1},
            {127,8,20,34,65},{127,64,64,64,64},{127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},
            {127,9,9,9,6},{62,65,81,33,94},{127,9,25,41,70},{38,73,73,73,50},{1,1,127,1,1},
            {63,64,64,64,63},{31,32,64,32,31},{63,64,56,64,63},{99,20,8,20,99},{3,4,120,4,3},
            {97,81,73,69,67},{32,16,8,4,2},{8,8,8,8,8}};
        static_assert(UE_ARRAY_COUNT(Keys)==UE_ARRAY_COUNT(Glyph)+1);
        for (;*Message;++Message,X+=Size*6)
        {
            const TCHAR* Index=FCString::Strchr(Keys,*Message);
            if (!Index) continue;
            for (int32 I=0; I<5; ++I)
                for (int32 J=0; J<7; ++J)
                    if (Glyph[Index-Keys][I] & (1<<J)) Rect(X+I*Size,Y+J*Size,Size,Size,Ink);
        }
    }

    static UTexture2D* Screen(UStaticMeshComponent* Body,FName SlotName)
    {
        if (!Body) return nullptr;
        const int32 Slot=Body->GetMaterialIndex(SlotName);
        if (Slot==INDEX_NONE) return nullptr;
        const auto* MID=Cast<UMaterialInstanceDynamic>(Body->GetMaterial(Slot));
        UTexture* Map=nullptr;
        if (!MID || !MID->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("Albedo")),Map)) return nullptr;
        UTexture2D* Texture=Cast<UTexture2D>(Map);
        return Texture && Texture->GetSizeX()==1024 && Texture->GetSizeY()==512 && Texture->GetResource() &&
               Texture->NeverStream && Texture->GetPixelFormat()==PF_B8G8R8A8 ? Texture : nullptr;
    }

    void Upload(UTexture2D* Texture,int32 X,int32 Y)
    {
        // The immutable game kit owns its own transient display. Let the
        // renderer free copies only after it has read them. Up to 1:16 zoom.
        const int32 Levels=FMath::Min(5,Texture->GetNumMips());
        int32 A=W,B=H;
        for (int32 M=0;M<Levels;++M)
        {
            const int32 Bytes=A*B*4;
            auto* Data=static_cast<uint8*>(FMemory::Malloc(Bytes));
            FMemory::Memcpy(Data,Pixels.GetData(),Bytes);
            Texture->UpdateTextureRegions(M,1,new FUpdateTextureRegion2D(X>>M,Y>>M,0,0,A,B),A*4,4,Data,
                [](uint8* Buffer,const FUpdateTextureRegion2D* Region) { FMemory::Free(Buffer); delete Region; });
            if (M+1>=Levels) break;
            const int32 Wide=A; A>>=1; B>>=1;
            for (int32 J=0;J<B;++J)
                for (int32 I=0;I<A;++I)
                {
                    const FColor* Src=Pixels.GetData()+2*(J*Wide+I);
                    const auto Avg=[&](uint8 FColor::*Channel)
                    {
                        return uint8((Src[0].*Channel+Src[1].*Channel+Src[Wide].*Channel+Src[Wide+1].*Channel+2)/4);
                    };
                    Pixels[J*A+I]=FColor(Avg(&FColor::R),Avg(&FColor::G),Avg(&FColor::B));
                }
        }
    }
    void Dot(int32 CX,int32 CY,int32 Radius,FColor Ink)
    {
        for (int32 J=-Radius; J<=Radius; ++J)
        {
            const int32 Half=FMath::FloorToInt32(FMath::Sqrt(float(Radius*Radius-J*J)));
            Rect(CX-Half,CY+J,2*Half+1,1,Ink);
        }
    }

    void Card(int32 X,int32 Y,int32 Wide,int32 Tall,int32 Radius,FColor Ink)
    {
        const int32 D=2*Radius;
        Rect(X+Radius,Y,Wide-D,Tall,Ink);
        Rect(X,Y+Radius,Wide,Tall-D,Ink);
        for (int32 J : {Y+Radius,Y+Tall-1-Radius})
            for (int32 I : {X+Radius,X+Wide-1-Radius}) Dot(I,J,Radius,Ink);
    }

    // The same city survey as the HUD. Snap adjoining edges to the same
    // pixel boundary to prevent seams between the narrow survey strips.
    void Streets(const FVector2D& Origin,double Scale)
    {
        namespace B=PalmMapBeach;
        const FColor Land(245,243,239),Edge(193,204,214),Asphalt(255,255,255);
        const FColor Sea(166,218,248),Beach(251,237,199);
        const auto X=[&](double E){ return FMath::RoundToInt32(Origin.X+E*Scale); };
        const auto Y=[&](double N){ return FMath::RoundToInt32(Origin.Y-N*Scale); };
        const auto Tile=[&](const B::FRect& R,FColor Ink,int32 Border)
        {
            const int32 A=X(R.E0)-Border,C=X(R.E1)+Border;
            if (C<=0 || A>=W || C<=A) return;
            const int32 T=Y(R.N1)-Border,U=Y(R.N0)+Border;
            if (U>0 && T<H && U>T) Rect(A,T,C-A,U-T,Ink);
        };
        Rect(0,0,W,H,Land);
        for (const auto& R : B::Rects)
        {
            if (!(R.Show&B::ShowBig)) continue;
            switch (R.Kind)
            {
                case B::K_Sea: Tile(R,Sea,0); break;
                case B::K_Land: Tile(R,Land,0); break;
                case B::K_Beach: Tile(R,Beach,0); break;
                case B::K_Park: Tile(R,FColor(190,230,196),0); break;
                case B::K_Path: Tile(R,FColor(243,251,234),0); break;
                case B::K_Backdrop: Tile(R,FColor(232,232,231),0); break;
                case B::K_Building: Tile(R,FColor(222,226,231),0); break;
                case B::K_Pool: Tile(R,FColor(159,213,240),0); break;
                default: break;
            }
        }
        // All casings precede all fills. Intersections stay open and road
        // lengths follow the survey, even on streets with several lanes.
        for (int32 Border : {2,0})
        {
            const FColor Ink=Border ? Edge : Asphalt;
            for (const auto& R : B::Rects)
                if ((R.Show&B::ShowBig) && (R.Kind==B::K_Road || R.Kind==B::K_Junction || R.Kind==B::K_Alley))
                    Tile(R,Ink,Border);
            for (const auto& L : B::Lines)
                if ((L.Show&B::ShowBig) && L.Kind==B::K_Road)
                    Stroke(FVector2D(X(L.E0),Y(L.N0)),FVector2D(X(L.E1),Y(L.N1)),
                           FMath::Max(1,FMath::RoundToInt32(L.Width*.45*Scale))+Border,Ink);
        }
        // Label the visible extent of a broad bay or beach. Unlike a fixed
        // point this remains readable when the original label is off-screen.
        const int32 Row=H/2;
        for (int32 Start=0; Start<W;)
        {
            const FColor Sample=Pixels[Row*W+Start];
            int32 End=Start+1;
            while (End<W && Pixels[Row*W+End]==Sample) ++End;
            if ((Sample==Beach || Sample==Sea) && End-Start>120)
            {
                const int32 Mid=(Start+End)/2;
                const TCHAR* Name=B::District(float((Mid-Origin.X)/Scale),float((Origin.Y-Row)/Scale));
                const int32 Width=FCString::Strlen(Name)*12;
                if (Width && Width+12<=End-Start)
                {
                    const FColor Shade=Sample==Sea ? FColor(34,106,157) : FColor(135,99,42);
                    Text(Name,Mid-Width/2,Row-5,2,FColor::White);
                    Text(Name,Mid-Width/2,Row-7,2,Shade);
                    break;
                }
            }
            Start=End;
        }
        for (const auto& Place : B::Places)
        {
            if (Place.Role!=1) continue;
            const int32 I=X(Place.East),J=Y(Place.North);
            if (I<9 || J<9 || I>=W-9 || J>=H-9) continue;
            Dot(I,J,9,FColor::White);
            Dot(I,J,8,FColor(149,89,185));
            Rect(I-5,J-3,2,7,FColor::White);
            Rect(I-2,J-1,7,3,FColor::White);
            Rect(I+3,J+2,2,2,FColor::White);
        }
    }

    int32 GaugeSpeed=INDEX_NONE, GaugeHeading=INDEX_NONE, GaugeState=INDEX_NONE;
    bool GaugeFirstMove=false;

    // The large figures have their own stroked outlines. Keep them the same
    // optical width as the car accelerates across a decimal boundary.
    void Number(int32 Value,int32 CX,int32 CY,int32 Unit,FColor Ink)
    {
        static const char* Paths[]={
            "20405162675849291807021120",
            "022030391959",
            "0211204051626354080969",
            "0110506163543454656758491908",
            "5950400666",
            "6000044455666758491908",
            "5140201102071829495867665544241506",
            "00606229",
            "24130211204051625344241506071829495867665544",
            "6354452514030211204051626758492918"
        };
        const int32 V=FMath::Clamp(Value,0,999);
        const int32 Count=V<10 ? 1 : V<100 ? 2 : 3;
        int32 Left=CX-((Count-1)*9+6)*Unit/2;
        for (int32 Divisor=Count==3 ? 100 : (Count==2 ? 10 : 1);Divisor;Divisor/=10,Left+=Unit*9)
        {
            const int32 D=(V/Divisor)%10;
            for (const char* P=Paths[D];P[2];P+=2)
            {
                auto Point=[&](int32 J){return FVector2D(Left+(P[J]-'0')*Unit,CY+(P[J+1]-'0')*Unit-Unit*4.5);};
                Stroke(Point(0),Point(2),FMath::Max(1,(Unit+1)/2),Ink);
            }
        }
    }

    void Instruments(const APalmVehicle& V,UStaticMeshComponent* Body,const FString& Id,int32 State,
                     const TCHAR* Status,FColor Signal,int32 Speed)
    {
        const bool Dual=Id==TEXT("SU7");
        // Older PHV1 kits have full-height static clusters. Only the revised
        // interiors carry the dedicated finish at slot 23 and a split atlas.
        if ((!Dual && Id!=TEXT("ModelS")) || !Body || Body->GetMaterialIndex(TEXT("Calima_23"))==INDEX_NONE) return;
        const FVector F=V.GetActorForwardVector();
        // Beach world north runs along -Y. Display pixels increase southward.
        const int32 Heading=(FMath::RoundToInt(FMath::RadiansToDegrees(FMath::Atan2(F.X,-F.Y)))+360)%360;
        if (GaugeSpeed==Speed && GaugeHeading==Heading && GaugeState==State) return;
        auto* Atlas=Screen(Body,TEXT("Calima_20"));
        if (!Atlas) return;
        const bool NewState=GaugeState!=State;
        const bool NewSpeed=GaugeSpeed!=Speed;
        const bool NewHeading=GaugeHeading!=Heading;
        const FColor Ink(243,247,252),Sub(167,188,204),Base(9,17,28);
        const auto Clear=[&](int32 Width,int32 Height)
        {
            W=Width; H=Height;
            Pixels.SetNumUninitialized(W*H,EAllowShrinking::No);
            Rect(0,0,W,H,Base);
        };
        if (NewState || NewSpeed)
        {
            Clear(352,256);
            const int32 Characters=FCString::Strlen(Status);
            Text(Status,W/2-Characters*9,14,3,Signal);
            Number(Speed,176,116,13,Ink);
            Text(TEXT("KM/H"),130,207,4,Sub);
            Rect(56,247,240,3,FColor(41,52,66));
            Rect(56,247,FMath::Min(240,Speed),3,Signal);
            Upload(Atlas,336,64);
        }
        if (Dual)
        {
            // The pods share a texture, not a draw call per digit. A small
            // patch is sent only when the corresponding value changes.
            const auto Rim=[&](FColor Line)
            {
                Clear(128,128);
                const auto Arc=[](double A){return FVector2D(64.-54.*FMath::Cos(A),64.-54.*FMath::Sin(A));};
                for (int32 I=0; I<40; ++I)
                    Stroke(Arc((I-5)*.1),Arc((I-4)*.1),1,Line);
            };
            if (NewState || NewSpeed)
            {
                Rim(Signal);
                Number(Speed,64,54,4,Ink);
                Text(TEXT("KM/H"),41,84,2,Sub);
                Upload(Atlas,720,384);
            }
            if (NewHeading)
            {
                Rim(FColor(66,146,223));
                static const TCHAR* Directions[]={TEXT("N"),TEXT("NE"),TEXT("E"),TEXT("SE"),
                    TEXT("S"),TEXT("SW"),TEXT("W"),TEXT("NW")};
                const TCHAR* Dir=Directions[((Heading+22)/45)%8];
                Text(Dir,65-FCString::Strlen(Dir)*15,30,5,Ink);
                Number(Heading,64,85,3,Sub);
                Upload(Atlas,864,384);
            }
        }
        if (NewState || (!GaugeFirstMove && Speed>3))
        {
            GaugeFirstMove |= Speed>3;
            UE_LOG(LogTemp,Display,TEXT("PALM_INSTRUMENT id=%s kmh=%d heading=%d mode=%s mips=%d pods=%d"),
                *Id,Speed,Heading,Status,FMath::Min(5,Atlas->GetNumMips()),Dual ? 2 : 0);
        }
        GaugeSpeed=Speed;
        GaugeHeading=Heading;
        GaugeState=State;
    }

    // Right-hand status tile under the miniature. Keep the live map and
    // gauges visible. Changing a switch uploads only this tile and its mips.
    FString LastSwitchTitle, LastSwitchValue;
    int32 LastSwitch=INDEX_NONE;
    void SwitchTile(const APalmVehicle& V,UTexture2D* Texture,const TCHAR* Status)
    {
        bool Editing=false;
        FString Title,Value;
        int32 Index=INDEX_NONE,Count=0;
        FVector Point=FVector::ZeroVector;
        float Press=0.f;
        const bool Visible=V.CabinReadout(false,Editing,Title,Value,Index,Count,Point,Press);
        if (!Visible || !Editing || Index<0)
        {
            Title=TEXT("DRIVE MODE");
            Value=Status;
            Index=INDEX_NONE;
        }
        else
        {
            Title.ToUpperInline();
            Value.ToUpperInline();
        }
        if (Title==LastSwitchTitle && Value==LastSwitchValue && Index==LastSwitch) return;
        LastSwitchTitle=Title; LastSwitchValue=Value; LastSwitch=Index;
        W=256; H=160;
        Pixels.SetNumUninitialized(W*H,EAllowShrinking::No);
        const FColor Ink(237,247,250),Dim(54,72,96),Base(22,30,49);
        const FColor Tint=Value==TEXT("AMBER") ? FColor(255,161,76)
            : Value==TEXT("ICE") ? FColor(67,192,255)
            : Value==TEXT("TAKE OVER") ? FColor(255,116,80) : FColor(76,233,206);
        Rect(0,0,W,H,Base);
        const int32 TitleSize=Title.Len()<=12 ? 3 : 2;
        Text(*Title,14,15,TitleSize,Tint);
        Rect(14,50,W-28,2,Dim);
        const int32 Unit=Value.Len()<=9 ? 4 : 3;
        Text(*Value,14,74,Unit,Ink);
        if (Index>=0 && Count>0)
        {
            const int32 Pitch=(W-24)/Count;
            for (int32 I=0; I<Count; ++I)
                Rect(14+I*Pitch,132,Pitch-5,7,I==Index ? Tint : Dim);
        }
        else Text(TEXT("SU7 / ELECTRIC"),14,126,2,FColor(149,177,194));
        Upload(Texture,736,256);
    }

    void Paint(const APalmVehicle& V,UStaticMeshComponent* Body,const FString& Id,int32 State,const TCHAR* Status,
               const TCHAR* RoadName,TConstArrayView<FVector2D> Preview,FColor Signal,const FVector* Waypoint=nullptr,int32 RoadMetres=-1)
    {
        const double Now=V.GetWorld()->GetTimeSeconds();
        if (State==LastState && Now<Next) return;
        LastState=State; Next=Now+1./6.;
        const int32 Kmh=FMath::Clamp(FMath::RoundToInt(V.GetSpeedKmh()),0,999);
        Instruments(V,Body,Id,State,Status,Signal,Kmh);
        auto* Texture=Screen(Body,TEXT("Calima_09"));
        if (!Texture) return;
        const bool Small=Id==TEXT("SU7");
        if (Small) SwitchTile(V,Texture,Status);
        const int32 X=Small ? 240 : Id==TEXT("Cybertruck") ? 400 : 368;
        W=(Small ? 720 : 1008)-X;
        H=384;
        Pixels.SetNumUninitialized(W*H,EAllowShrinking::No);
        // Pixels are stored in the sRGB albedo atlas. Keep the camera
        // north-up and reserve extra street space in front of the vehicle.
        constexpr double Scale=.84; // pixels per metre
        const FVector2D Here(V.GetActorLocation());
        const FVector2D Nose=FVector2D(V.GetActorForwardVector()).GetSafeNormal();
        const FVector2D Centre=FVector2D(W*.46,H*.51)-Nose*39.;
        const FVector2D Origin=Centre-Here*(Scale*.01);
        const auto Project=[&](const FVector2D& Where){ return Origin+Where*(Scale*.01); };
        const FColor Blue(26,115,232),Navy(22,72,170),Ink(43,62,77),Shadow(181,193,202),Red(233,66,53);
        Streets(Origin,Scale);
        for (const auto& Entry : UPalmRoster::Cars(V.GetWorld()))
        {
            const auto* Other=Entry.Get();
            if (!Other || Other==&V || Other->IsHidden() || !Other->IsInTraffic()) continue;
            const auto At=Project(FVector2D(Other->GetActorLocation()));
            if (At.X<0 || At.Y<0 || At.X>=W || At.Y>=H) continue;
            const int32 I=FMath::RoundToInt32(At.X),J=FMath::RoundToInt32(At.Y);
            Dot(I,J,4,FColor::White);
            Dot(I,J,3,FColor(227,143,46));
        }

        // Shared with the HUD, already trimmed to the planned kerb.
        const int32 Count=Preview.Num();
        const FVector2D Goal=Waypoint ? Project(FVector2D(*Waypoint)) : Centre;
        for (int32 R : {6,4})
            for (int32 I=1; I<Count; ++I)
                Stroke(Project(Preview[I-1]),Project(Preview[I]),R,R==6 ? Navy : Blue);

        const int32 CX=FMath::RoundToInt32(Centre.X),CY=FMath::RoundToInt32(Centre.Y);
        Dot(CX,CY,25,FColor(173,213,255));
        Dot(CX,CY,21,FColor::White);
        Dot(CX,CY,18,Blue);
        const FVector2D Right(-Nose.Y,Nose.X);
        for (int32 I=-10; I<=14; ++I)
        {
            const FVector2D P=Centre+Nose*I;
            const double Half=(14.-I)*.43,Gap=FMath::Max(0.,(-6.-I)*2.35);
            for (double Side : {-1.,1.}) Stroke(P+Right*(Side*Gap),P+Right*(Side*Half),1,FColor::White);
        }
        if (Waypoint)
        {
            // Clip distant pins along their bearing. At close range a smaller
            // target and a metre label leave the heading arrow readable.
            FVector2D Delta=Goal-Centre;
            double Fraction=1.;
            if (Goal.X<20.) Fraction=FMath::Min(Fraction,(20.-Centre.X)/Delta.X);
            if (Goal.X>W-21.) Fraction=FMath::Min(Fraction,(W-21.-Centre.X)/Delta.X);
            if (Goal.Y<119.) Fraction=FMath::Min(Fraction,(119.-Centre.Y)/Delta.Y);
            if (Goal.Y>H-83.) Fraction=FMath::Min(Fraction,(H-83.-Centre.Y)/Delta.Y);
            const int32 Metres=RoadMetres>=0 ? RoadMetres : FMath::RoundToInt32(Delta.Size()/Scale);
            Delta*=Fraction;
            const int32 I=FMath::RoundToInt32(Centre.X+Delta.X);
            const int32 J=FMath::RoundToInt32(Centre.Y+Delta.Y);
            if (Delta.SizeSquared()<65.*65.)
            {
                if (Delta.SizeSquared()>24.*24.)
                {
                    Dot(I,J,10,FColor::White);
                    Dot(I,J,8,Red);
                    Dot(I,J,3,FColor(166,32,29));
                }
                const int32 L=CX+(Delta.X>0. ? -154 : 50);
                Card(L,CY-18,104,36,13,FColor::White);
                Dot(L+16,CY,7,Red);
                const FString Label=FString::FromInt(Metres)+TEXT(" M");
                Text(*Label,L+29,CY-10,3,Ink);
            }
            else
            {
                for (int32 Edge : {2,0})
                {
                    const FColor Fill=Edge ? FColor::White : Red;
                    Dot(I,J-22,14+Edge,Fill);
                    for (int32 K=0; K<=16; ++K) Rect(I-K*3/4-Edge,J-K,1+2*(K*3/4+Edge),1,Fill);
                }
                Dot(I,J-22,6,FColor(166,32,29));
            }
        }
        const int32 Banner=FMath::Max(180,84+FCString::Strlen(RoadName)*18);
        const int32 Mode=State&7;
        Card(13,16,Banner,76,15,Shadow);
        Card(12,12,Banner,76,15,Mode==4 ? FColor(166,45,35) : FColor(8,127,112));
        // A route pictogram, with no implied turn when driving manually.
        Stroke(FVector2D(32,65),FVector2D(32,50),2,FColor::White);
        Stroke(FVector2D(32,50),FVector2D(53,50),2,FColor::White);
        Stroke(FVector2D(53,50),FVector2D(53,34),2,FColor::White);
        Dot(32,65,6,FColor::White); Dot(53,34,6,FColor::White);
        Text(RoadName,80,25,3,FColor::White);
        Text(Status,80,58,2,Mode==4 ? FColor::White : Signal);
        Dot(W-41,45,28,Shadow);
        Dot(W-41,42,28,FColor::White);
        Text(TEXT("N"),W-48,28,3,Ink);
        for (int32 I=0; I<7; ++I) Rect(W-41-I,52+I,2*I+1,1,Red);

        Card(13,H-77,122,68,20,Shadow);
        Card(12,H-81,122,68,20,FColor::White);
        Number(Kmh,73,H-59,4,Ink);
        Text(TEXT("KM/H"),51,H-34,2,Ink);
        if (const TCHAR* Street=PalmMapBeach::Street(float(Here.X*.01),float(-Here.Y*.01)))
        {
            const int32 Size=FCString::Strlen(Street)*18+32<=W-161 ? 3 : 2;
            const int32 Width=FCString::Strlen(Street)*6*Size+32;
            if (Width<=W-161)
            {
                Card(W-11-Width,H-59,Width,50,21,Shadow);
                Card(W-12-Width,H-63,Width,50,21,FColor::White);
                Text(Street,W+5-Width,H-38-7*Size/2,Size,Ink);
            }
        }
        Upload(Texture,X,48);
        if (!Reported)
        {
            Reported=true;
            UE_LOG(LogTemp,Display,TEXT("PALM_GUIDE id=%s display=%dx%d mips=%d lanes=%d"),*Id,W,H,
                   FMath::Min(5,Texture->GetNumMips()),int32(UE_ARRAY_COUNT(PalmMapBeach::Lanes)));
        }
    }
};
