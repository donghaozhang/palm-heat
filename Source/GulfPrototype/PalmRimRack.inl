// The motors have a second set of rims from their road kits. Keep the first
// set in the repair shed as actual stock, with the wheel axes on the pegs.
#include "Misc/PackageName.h"
namespace TideShop
{
struct FRimRack
{
    struct FSpare
    {
        UStaticMesh* Wheel;
        FTransform Fix;
    };
    TArray<FSpare> Stock;

    void Build(FFitout& Bay)
    {
        if (FParse::Param(FCommandLine::Get(),TEXT("PalmNoRimRack"))) return;
        const TCHAR* const Cars[] = {
            TEXT("Brisa"),TEXT("ThresherGT"),TEXT("Cabana"),TEXT("GladesXL"),
            TEXT("VantaGT"),TEXT("PalmCab"),TEXT("Pico"),TEXT("Drover"),
            TEXT("Ronin"),TEXT("Palmetto"),TEXT("PoliceCruiser")
        };
        static_assert(UE_ARRAY_COUNT(Cars)==11);
        FPalmModel& M=Bay.M;
        FSpare Slots[11]{};
        double HalfWidth[11]{};
        for (int32 I=0; I<11; ++I)
        {
            const FString File=FString::Printf(TEXT("/Game/PalmVehicles/%s/SM_%s_Wheel_FL"),Cars[I],Cars[I]);
            if (!FPackageName::DoesPackageExist(File)) continue;
            UStaticMesh* Wheel=LoadObject<UStaticMesh>(nullptr,*File,nullptr,LOAD_NoWarn|LOAD_Quiet);
            if (!Wheel) continue;
            const auto Bounds=Wheel->GetBounds();
            const FVector B=Bounds.BoxExtent;
            const double Radius=FMath::Max(B.X,B.Z);
            if (Radius<12. || Radius>85. || B.Y<1. || B.Y>Radius*.85) continue;
            const double Scale=FMath::Min(26.4/Radius,15.0/B.Y);
            const FRotator Spin(0., I<8 ? -90. : -180., 0.);
            HalfWidth[I]=B.Y*Scale;
            const FVector Peg = I<8 ? Local(447.+63.*(I%4),149.+60.*(I/4),20.+HalfWidth[I])
                                     : Local(652.+HalfWidth[I],155.,84.+64.*(I-8));
            Slots[I]={Wheel,FTransform(Spin,Peg-Spin.RotateVector(Bounds.Origin*Scale),FVector(Scale))};
        }
        bool bRear=false, bSide=false;
        for (int32 I=0; I<11; ++I)
            if (Slots[I].Wheel) { if (I<8) bRear=true; else bSide=true; }
        if (!bRear && !bSide) return;
        const auto Bar=[&](FVector C,FVector E,Ink Paint,bool bHard=false)
        {
            if (bHard) Bay.Solid(C,E,Paint);
            else M.Box(C,E,Paint);
            Bay.Shut(C,E,Paint);
        };
        if (bRear)
        {
            // The feet bolt to the slab behind the chair and transformer.
            for (double R : {415.,668.})
            {
                Bar({R,120.,14.},{2.3,120.,2.2},Ink::Teal,true);
                Bar({R,1.,14.},{5.,1.,6.},Ink::Steel);
            }
            Bar({541.5,179.,17.8},{128.,62.,1.2},Ink::Slate,true);
            for (double H : {118.,178.,239.})
            {
                Bar({541.5,H,21.},{129.,1.5,2.},Ink::Steel);
                Bar({541.5,H,23.25},{129.,.58,.25},Ink::Amber);
            }
        }
        if (bSide)
        {
            for (double D : {52.,244.})
            {
                Bar({648.,212.,D},{2.1,39.,2.1},Ink::Teal,true);
                Bar({648.,188.,D},{2.4,3.4,5.},Ink::Steel);
            }
            Bar({649.8,155.,148.},{1.2,34.,97.},Ink::Slate,true);
            for (double U : {122.,188.})
            {
                Bar({653.,U,148.},{2.,1.5,99.},Ink::Teal);
                Bar({655.24,U,148.},{.24,.6,99.},Ink::Amber);
            }
        }
        for (int32 I=0; I<11; ++I)
        {
            if (!Slots[I].Wheel) continue;
            const double W=HalfWidth[I];
            const bool Side=I>=8;
            const FVector Face=Side ? FVector(1.,0.,0.) : FVector(0.,0.,1.);
            const FVector Start=Side ? FVector(651.,155.,84.+64.*(I-8)) : FVector(447.+63.*(I%4),149.+60.*(I/4),19.);
            const FVector End=Start+Face*(2.*W+2.1);
            M.Pipe(Start,End,1.45,Ink::Coal,.93f,8);
            M.Pipe(End,End+Face*1.2,2.3,Ink::Steel,1.f,6);
            // Use two crossing boxes per tyre, leaving the hollow corners
            // clear. The rack and its contents always share the same pose.
            const FVector Axle=Start+Face*(1.+W);
            for (int32 J=0; J<2; ++J)
            {
                const double Across=J?18.:25., High=J?25.:18.;
                const FVector Extent=Side?FVector(Across,W,High):FVector(W,Across,High);
                Bay.Blockers.Add(FBox::BuildAABB(Local(Axle.X,Axle.Y,Axle.Z),Extent));
            }
            Stock.Add(Slots[I]);
        }
    }

    void Hang(AActor& Holder, const FTransform& Frame) const
    {
        int32 Total=0;
        for (const auto& Part : Stock)
            if (auto* Show=Place(Holder,Part.Wheel,Part.Fix*Frame,false,3650.f))
            {
                Show->SetCastShadow(true);
                Show->ComponentTags.Add(TEXT("PalmStockRim"));
                ++Total;
            }
        UE_LOG(LogTemp,Display,TEXT("PALM_SPARES loaded=%d fitted=%d slots=11"),Stock.Num(),Total);
    }
};
}
