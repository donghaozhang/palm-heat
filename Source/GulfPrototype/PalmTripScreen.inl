// A small north-up display, in the UV rectangle of the centre screen.
// Only the occupied car updates, at most six times per game second.
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PalmRoster.h"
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

    void Paint(const APalmVehicle& V,UStaticMeshComponent* Body,const FString& Id,int32 State,const TCHAR* Status,
               const TCHAR* RoadName,TConstArrayView<FVector2D> Preview,FColor Signal)
    {
        const double Now=V.GetWorld()->GetTimeSeconds();
        if (State==LastState && Now<Next) return;
        LastState=State; Next=Now+1./6.;
        const int32 Kmh=FMath::Clamp(FMath::RoundToInt(V.GetSpeedKmh()),0,999);
        Instruments(V,Body,Id,State,Status,Signal,Kmh);
        auto* Texture=Screen(Body,TEXT("Calima_09"));
        if (!Texture) return;
        const bool Small=Id==TEXT("SU7");
        const int32 X=Small ? 240 : Id==TEXT("Cybertruck") ? 400 : 368;
        W=(Small ? 720 : 1008)-X;
        H=384;
        Pixels.SetNumUninitialized(W*H,EAllowShrinking::No);
        const FVector2D Here(V.GetActorLocation());
        const FVector2D Centre(W*.53,223.);
        const auto Project=[&](const FVector2D& Where)
        {
            return Centre+FVector2D(Where.X-Here.X,Where.Y-Here.Y)*.0086;
        };
        const bool Truck=Id==TEXT("Cybertruck");
        const bool Day=!Small && !Truck;
        const FColor Land=Day ? FColor(206,216,218) : Truck ? FColor(30,35,41) : FColor(19,29,56);
        const FColor Edges=Day ? FColor(167,186,190) : Truck ? FColor(48,57,65) : FColor(44,56,86);
        const FColor Road=Day ? FColor(251,250,244) : Truck ? FColor(129,145,157) : FColor(94,128,173);
        const FColor Line=Day && ((State&7)==1) ? FColor(34,107,211) : Signal;
        Rect(0,0,W,H,Land);
        if (Truck)
        {
            // The grid is anchored to the same world transform as the streets.
            const int32 GX=(FMath::RoundToInt(Centre.X-Here.X*.0086)%48+48)%48;
            const int32 GY=(FMath::RoundToInt(Centre.Y-Here.Y*.0086)%48+48)%48;
            for (int32 I=GX;I<W;I+=48) Rect(I,0,1,H,FColor(44,51,57));
            for (int32 I=GY;I<H;I+=48) Rect(0,I,W,1,FColor(44,51,57));
        }
        for (int32 I=0; I<2; ++I)
            for (const auto& Lane : PalmMapBeach::Lanes)
            {
                if (Lane.exit || Lane.entry) continue;
                const auto A=Project(FVector2D(Lane.az,Lane.ax)*100.);
                const auto B=Project(FVector2D(Lane.bz,Lane.bx)*100.);
                Stroke(A,B,I ? 2 : 5,I ? Road : Edges);
            }
        for (int32 I=1; I<Preview.Num(); ++I) Stroke(Project(Preview[I-1]),Project(Preview[I]),4,Line);
        for (const auto& Entry : UPalmRoster::Cars(V.GetWorld()))
        {
            const auto* Other=Entry.Get();
            if (!Other || Other==&V || Other->IsHidden() || !Other->IsInTraffic()) continue;
            const auto At=Project(FVector2D(Other->GetActorLocation()));
            Rect(FMath::RoundToInt(At.X)-2,FMath::RoundToInt(At.Y)-2,5,5,FColor(255,179,95));
        }
        const FVector2D Nose(V.GetActorForwardVector().X,V.GetActorForwardVector().Y);
        const FVector2D Right(-Nose.Y,Nose.X);
        for (int32 Border : {6,3})
            for (int32 Side : {-1,1})
                Stroke(Centre+Nose*15.,Centre-Nose*10.+Right*(10.*Side),Border,
                    Border==6 ? FColor(13,53,101) : FColor::White);
        const FColor Dark=Small ? FColor(15,20,39) : Truck ? FColor(17,20,24) : FColor(27,41,59);
        Rect(0,0,W,90,Dark);
        Rect(0,86,W,4,Signal);
        Rect(0,H-41,W,41,Dark);
        const FString Speed=FString::FromInt(Kmh);
        Text(*Speed,14,14,8,FColor::White);
        Text(TEXT("KM/H"),Speed.Len()*48+19,47,3,FColor(170,190,211));
        Text(Status,W-16-FCString::Strlen(Status)*24,26,4,Signal);
        Text(RoadName,18,H-30,3,FColor(206,220,232));
        Text(TEXT("N"),W-29,H-30,3,FColor::White);
        Upload(Texture,X,48);
        if (!Reported)
        {
            Reported=true;
            UE_LOG(LogTemp,Display,TEXT("PALM_GUIDE id=%s display=%dx%d mips=%d lanes=%d"),*Id,W,H,
                   FMath::Min(5,Texture->GetNumMips()),int32(UE_ARRAY_COUNT(PalmMapBeach::Lanes)));
        }
    }
};
