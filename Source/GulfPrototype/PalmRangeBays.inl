// Included after PalmArmoryFitout.inl. The whole gallery contributes
// to the store shell plus one material section for the worn surfaces.
// Local coordinates are (across, up, towards the player), in centimetres.
namespace TideShop
{
struct FGallery
{
    FFitout& Shop;
    PalmRangeSurface::FCladding& Finish;
    FPalmModel& M;

    void Slab()
    {
        using namespace PalmRangeSurface;
        // The underlying continuous solid floor owns the collision.
        M.Box({Booth,.24,-871.},{256.,.23,568.},Ink::Coal,.63f);
        for (int32 J=0; J<7; ++J)
        {
            const double Back=-1438.+J*162.;
            for (int32 I=0; I<3; ++I)
            {
                const double L=172.+I*169.;
                Finish.Deck(L+.24,L+168.73,Back,Back+161.64,.54,Concrete,205.,3*J+I);
            }
        }
        // Broken-up utility paint, expansion strips and side gutters.
        FRandomStream Patina(12393);
        for (double R : {189.,661.})
        {
            M.Box({R,1.11,-885.},{6.,.49,552.},Ink::Coal,.74f);
            for (double Edge : {-5.8,5.8}) M.Box({R+Edge,1.58,-885.},{.65,.32,552.},Ink::Steel);
            for (int32 J=0; J<86; ++J)
                M.Box({R,1.44,-343.-J*12.68},{4.86,.43,1.52},Ink::Slate);
            M.Box({R+(R<Booth?11.:-11.),.79,-875.},{1.9,.19,543.},Ink::Gold,.82f);
        }
        for (double D : {-339.,-548.,-728.})
        {
            M.Box({Booth,.94,D},{225.,.17,2.8},Ink::Gold,.84f);
            M.Box({Booth,.88,D-5.},{225.,.12,.44},Ink::Bone,.91f);
            for (int32 N=0; N<53; ++N)
            {
                const double R = Booth+Patina.FRandRange(-221.f,221.f);
                const double Y = D+Patina.FRandRange(-1.91f,1.91f);
                M.Box({R,1.16,Y},{Patina.FRandRange(.18f,2.8f),.072,.37},Ink::Slate,.82f);
            }
        }
        for (int32 I=0; I<3; ++I)
        {
            const double R=Booth+(I-1)*149.;
            M.Box({R,1.37,-546.},{60.,.73,103.},Ink::Coal);
            Finish.Deck(R-58.,R+58.,-646.,-446.,2.19,Rubber,202.,I);
            for (double Sign : {-1.,1.})
                M.Box({R+Sign*55.,2.28,-546.},{.7,.14,97.},Ink::Slate);
            // A small, uneven handful of previously spent brass, mostly
            // along the kickboard. A few rest on each dark rubber mat.
            for (int32 N=0; N<19; ++N)
            {
                const double A=Patina.FRandRange(-3.14f,3.14f);
                const FVector Dir(FMath::Cos(A),0.,FMath::Sin(A));
                const FVector P(R+Patina.FRandRange(21.f,54.f),2.73,-627.+Patina.FRandRange(0.f,146.f));
                const double Half=Patina.FRandRange(.91f,1.69f);
                M.Pipe(P-Dir*Half,P+Dir*Half,.51,Ink::Brass,.95f,6);
                M.Pipe(P-Dir*(Half+.07),P-Dir*(Half-.20),.57,Ink::Gold,1.04f,6);
            }
        }
    }

    void Walls()
    {
        using namespace PalmRangeSurface;
        FRandomStream Gaps(17197);
        for (double Hand : {-1.,1.})
        {
            const double R=Booth+Hand*257.;
            const double Face=R-Hand*6.2;
            M.Box({R,163.,-958.},{5.,160.,482.},Ink::Coal,.42f);
            M.Box({Face,24.,-958.},{2.1,23.,482.},Ink::Slate,.75f);
            M.Box({Face-Hand*3.,49.,-958.},{1.2,1.68,482.},Ink::Steel,.77f);
            M.Box({Face-Hand*2.,238.,-958.},{1.6,2.6,482.},Ink::Gold,.83f);
            for (int32 J=0; J<12; ++J)
            {
                const double D=-1435.+80.*J;
                const double From=Hand<0.?D+79.:D;
                const double To=Hand<0.?D:D+79.;
                const auto Side = [&](double X,double Low,double High,EFace Part,int32 Code)
                {
                    Finish.Flank(X,From,To,Low,High,Part,145.,Code);
                };
                Side(Face-Hand*2.32,2.,46.,Plate,J+71);
                Side(Face,52.,142.,Rubber,J+41);
                Side(Face,143.,233.,Rubber,J+84);
                Side(Face,242.,312.,Plate,J+3);
                for (int32 I=0; I<9; ++I)
                {
                    const double Run = Gaps.FRandRange(2.4f,3.4f);
                    M.Box({Face-Hand*Run,143.,D+5.+8.6*I},{Run,88.,2.04},Ink::Coal,(I%2?.89f:1.04f));
                }
                if (J%3==0)
                {
                    M.Box({Face-Hand*4.,159.,D+1.},{4.,155.,3.1},Ink::Slate);
                    for (double Height : {15.,51.,149.,237.,297.})
                        M.Blob({Face-Hand*8.1,Height,D+1.},{.59,1.13,1.13},6,3,Ink::Steel);
                }
            }
            // Top conduit, clips, a narrow return light and an end box.
            for (double U : {259.,267.})
                M.Pipe({Face-Hand*5.,U,-1423.},{Face-Hand*5.,U,-504.},1.68,Ink::Steel,.66f,9);
            for (int32 I=0; I<8; ++I)
                M.Box({Face-Hand*5.,263.,-532.-124.*I},{2.3,7.46,.91},Ink::Coal);
            M.Box({Face-Hand*6.,264.,-519.},{6.,14.,18.},Ink::Slate);
            M.Box({Face-Hand*4.,91.,-1180.},{5.,3.,195.},Ink::Black);
            Shop.Band({Face-Hand*9.,91.,-1180.},{.38,.79,189.},Ink::Warm);
        }

        // Angled backstop leaves and distinct bays behind the carriers.
        M.Box({Booth,158.,-1439.},{253.,156.,6.},Ink::Black,.65f);
        for (int32 N=0; N<13; ++N)
        {
            const double Top=21.+N*22.31;
            const double O=-1413.;
            for (int32 J=0; J<3; ++J)
            {
                const double L=172.+J*169.;
                Finish.Panel({L,Top+19.,O+7.},{L+168.,Top+19.,O+7.},
                    {L+168.,Top,O-8.},{L,Top,O-8.},Rubber,.92,.19,61+3*N+J);
            }
            M.Box({Booth,Top+18.,O+7.},{252.,.81,1.15},Ink::Coal,.52f);
        }
        for (int32 I=0; I<4;++I)
            M.Box({Booth-223.5+I*149.,153.,-1401.},{3.5,152.,3.7},Ink::Black);
        for (int32 J=0; J<9; ++J)
        {
            const double L=181.+54.*J;
            Finish.Panel({L,56.,-1365.},{L+53.7,56.,-1365.},{L+53.7,3.,-1308.},{L,3.,-1308.},Plate,.4,.55,J);
        }
    }

    void Ceiling()
    {
        using namespace PalmRangeSurface;
        M.Box({Booth,326.,-945.},{255.,6.,491.},Ink::Black);
        for (double Hand : {-1.,1.})
        {
            const double R=Booth+Hand*195.;
            M.Pipe({R,294.,-1417.},{R,294.,-522.},15.1,Ink::Slate,.83f,14);
            for (int32 N=0; N<7; ++N)
            {
                const double D=-1360.+126.*N;
                M.Pipe({R,294.,D},{R,294.,D+2.4},15.84,Ink::Steel,.87f,14);
                for (double Edge : {-1.,1.}) M.Box({R+Edge*14.4,306.,D+1.},{1.,15.,1.2},Ink::Coal);
            }
        }
        for (int32 J=0; J<10; ++J)
        {
            const double D=-1384.+83.*J;
            M.Box({Booth,287.,D},{247.,16.,5.},Ink::Coal,.76f);
            for (int32 I=0; I<3; ++I)
            {
                const double L=180.+I*163.;
                Finish.Panel({L,308.,D-19.},{L+162.,308.,D-19.},{L+162.,268.,D+7.},{L,268.,D+7.},
                    Rubber,.85,.3,31+I+J*3);
            }
            M.Box({Booth,268.5,D+6.4},{248.,1.15,2.85},Ink::Slate,.74f);
            if (J==1 || J==4 || J==8)
            {
                for (double S : {-1.,1.})
                {
                    const double R=Booth+S*75.;
                    M.Box({R,263.,D+9.},{57.,3.,8.5},Ink::Steel,.87f);
                    M.Box({R,260.2,D+10.},{54.,1.,6.5},Ink::Coal);
                    for (double Side : {-1.,1.})
                        Shop.Band({R,259.1,D+10.+Side*2.98},{51.5,.57,1.33},J==8?Ink::Warm:Ink::Cold);
                    for (double Edge : {-38.,0.,38.})
                        M.Box({R+Edge,258.6,D+10.},{.62,.62,7.64},Ink::Slate);
                }
            }
        }
    }

    void Furniture()
    {
        using namespace PalmRangeSurface;
        // Real bodies stay in front of the feet and the shoulder camera.
        // Short dividers begin 48 cm ahead of the marked standing position.
        Shop.Solid({Booth,44.,-694.},{265.,44.,23.},Ink::Coal);
        M.Box({Booth,91.,-694.},{265.,3.,30.},Ink::Walnut);
        M.Box({Booth,85.4,-668.},{263.,1.73,3.},Ink::Steel);
        for (int32 J=0; J<=3; ++J)
        {
            const double R=Booth-223.5+149.*J;
            Shop.Solid({R,115.,-684.},{3.6,115.,68.},Ink::Coal);
            M.Box({R,116.,-615.},{5.,114.,2.},Ink::Slate);
            M.Box({R,116.,-611.7},{1.22,101.,1.56},Ink::Gold,.92f);
            M.Box({R,227.,-685.},{6.,3.6,74.},Ink::Steel);
            for (double Sign : {-1.,1.})
            {
                const double From=Sign<0.?-750.:-619.;
                const double To=Sign<0.?-619.:-750.;
                Finish.Flank(R+Sign*4.,From,To,95.,223.,Rubber,148.,J+7);
                for (double D : {-744.,-680.,-624.})
                    M.Box({R+Sign*4.4,157.,D},{.8,64.,1.38},Ink::Slate);
            }
            // End caps, fasteners, signal window and stall number.
            for (double U : {21.,91.,146.,201.,222.})
                M.Blob({R,U,-610.},{.79,.79,.37},7,4,Ink::Steel);
            M.Box({R,181.,-610.},{5.6,12.,1.53},Ink::Coal);
            // Unlit recesses, with only the active lens illuminated by the switch.
            M.Box({R,187.,-608.26},{2.64,1.62,.24},Ink::Teal,.38f);
            M.Box({R,180.,-608.26},{2.64,1.62,.24},Ink::Coral,.26f);
        }
        for (int32 I=0; I<3; ++I)
        {
            const double R=Booth+(I-1)*149.;
            const TCHAR* const Labels[]={TEXT("01"),TEXT("02"),TEXT("03")};
            const double L=R-67., RightEdge=R+67.;
            Finish.Facing(L,RightEdge,5.,81.,-670.,Plate,170.,I+11);
            Finish.Facing(L,RightEdge,88.5,94.,-663.74,Walnut,153.,I+21);
            Finish.Deck(L,RightEdge,-722.,-665.,94.31,Walnut,150.,I+4);
            M.Box({R,95.,-693.},{49.,.66,22.8},Ink::Coal);
            Finish.Deck(R-48.,R+48.,-714.,-672.,95.83,Rubber,127.,I+8);
            for (int32 K=0; K<6; ++K)
                M.Box({R-25.,18.+K*4.,-669.36},{31.,.69,.8},Ink::Coal,.72f);
            M.Box({R,6.,-663.},{68.,5.,6.},Ink::Coal);
            M.Box({R+37.,37.,-668.},{18.,21.,2.4},Ink::Slate);
            TideNeon::Sign(M,Labels[I],{R+37.,37.,-664.6},17.,Ink::Bone,false,.095);
            M.Box({R+56.,98.,-693.},{7.7,4.3,18.},Ink::Slate);
            M.Box({R+56.,102.,-696.},{6.38,1.1,11.},Ink::Black);
            for (double N : {-1.,1.})
                M.Pipe({R+56.,102.9,-696.+4.5*N},{R+56.,104.1,-696.+4.5*N},2.71,
                    N<0.?Ink::Teal:Ink::Coral,1.1f,12);
            M.Box({R+56.,103.41,-685.},{4.,.4,.54},Ink::Slate,.42f);
            // Clipped tally card, pencil, and a tray with rows of brass.
            M.Box({R-32.,96.2,-691.},{10.,.24,12.},Ink::Bone,.9f);
            M.Box({R-32.,96.57,-701.},{3.,.19,1.},Ink::Ash,.8f);
            for (int32 J=0; J<6; ++J)
                M.Box({R-32.,96.49,-698.+J*3.1},{7.11,.046,.079},Ink::Slate);
            M.Pipe({R-36.,96.95,-683.},{R-21.,96.96,-696.},.33,Ink::Gold,.89f,7);
            M.Box({R+34.,97.4,-705.},{10.,1.48,6.8},Ink::Forest,.91f);
            M.Box({R+34.,99.,-705.},{9.44,.21,6.2},Ink::Black,.66f);
            for (int32 J=0; J<11; ++J)
            {
                const double X=R+26.+2.34*(J%7);
                const double D=-708.+3.9*(J/7);
                M.Pipe({X,99.,D},{X,101.71,D},.71,Ink::Brass,.86f,7);
                M.Blob({X,101.64,D},{.69,.15,.69},7,3,Ink::Gold,.96f);
            }
            for (double D : {-657.,-1393.})
            {
                const double Height=D>-800.?242.:228.;
                M.Box({R,Height,D},{24.,11.2,3.},Ink::Black);
                M.Box({R,Height,D+3.},{21.,9.8,.5},Ink::Slate);
                M.Box({R-19.,Height,D+3.6},{1.4,9.1,.18},Ink::Coal);
                TideNeon::Sign(M,Labels[I],{R,Height,D+4.26},12.4,Ink::Warm,true,.099);
                for (double Side : {-1.,1.}) M.Box({R+Side*15.,Height+16.,D},{.83,6.54,1.},Ink::Steel);
            }
            // Overhead runner and the two return wires. A moving yoke is
            // mounted to the target; none of these extend into the aisle.
            M.Box({R,250.,-1052.},{4.4,3.38,322.},Ink::Slate);
            for (double Side : {-1.,1.})
            {
                M.Box({R+Side*5.1,247.,-1052.},{1.,3.8,322.},Ink::Steel);
                M.Pipe({R+Side*8.,244.,-1373.},{R+Side*8.,244.,-729.},.38,Ink::Gold,.75f,6);
            }
            for (double D : {-1368.,-738.})
                M.Box({R,247.,D},{13.,8.,8.},Ink::Coal);
        }
        // Shallow lintel and a shaded lamp over each bench, instead of
        // one white ceiling rectangle across all three bays.
        M.Box({Booth,302.,-470.},{262.,26.,6.},Ink::Coal);
        M.Box({Booth,275.,-469.},{263.,2.,7.},Ink::Steel);
        for (int32 K=0; K<3; ++K)
        {
            const double R=Booth+(K-1)*149.;
            Finish.Facing(R-73.,R+73.,279.,326.,-463.8,Plate,201.,K+6);
            M.Box({R,263.,-598.},{63.,4.,8.},Ink::Slate);
            Shop.Band({R,258.64,-596.},{58.,.8,3.9},Ink::Warm);
        }
        M.Box({Booth,302.,-462.},{118.,21.,1.3},Ink::Black);
        TideNeon::Sign(M,TEXT("RANGE"),{Booth,302.,-458.},26.,Ink::Warm,true,.069);
        for (double S : {-1.,1.})
            for (int32 K=0; K<3; ++K)
                M.Box({Booth+S*(136.+K*9.),302.,-462.},{2.,13.,1.34},Ink::Orange,.84f);
    }
    void Build()
    {
        Slab();
        Walls();
        Ceiling();
        Furniture();
    }
};
}
