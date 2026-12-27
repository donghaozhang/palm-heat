// Dressing for the firing line. All items are baked into the room section.
// The three layouts leave the middle of the bench and the switch accessible.
namespace TideShop
{
struct FRangeKit
{
    FPalmModel& M;
    void Begin(double R,double D,double Degrees=0.)
    {
        M.Origin={R,95.91,D};
        M.Yaw=Degrees;
    }
    void Finish()
    {
        M.Origin=FVector::ZeroVector;
        M.Yaw=0.;
    }

    void Pad(double R,double D,double Angle,int32 Sheets)
    {
        Begin(R,D,Angle);
        M.Box({.22,.07,.3},{9.52,.07,11.79},Ink::Black,.6f);
        M.Box({0.,.21,0.},{9.38,.17,11.56},Ink::Brown,.81f);
        const double H=.41+.135*Sheets;
        for (int32 K=0; K<Sheets; ++K)
            M.Box({.16*(K%3),.41+K*.135,-.07*(K%4)},{8.96,.066,11.13},Ink::Tan,.86f);
        M.Box({0.,H,0.},{8.73,.11,10.72},Ink::Cream,.87f);
        M.Box({0.,H+.28,-10.5},{3.5,.19,1.18},Ink::Steel);
        M.Pipe({-3.68,H+.51,-9.83},{3.68,H+.51,-9.83},.19,Ink::Chrome,1.f,6);
        M.Box({-3.,H+.18,-7.46},{4.35,.046,.45},Ink::Slate,.68f);
        M.Box({5.6,H+.18,-7.46},{1.52,.045,.39},Ink::Red,.74f);
        for (int32 J=0; J<6; ++J)
        {
            const double Z=-5.37+J*2.27;
            M.Box({0.,H+.18,Z},{7.33,.038,.06},Ink::Slate);
            if (J>=Sheets) continue;
            M.Pipe({-6.7,H+.22,Z+.39},{-5.8,H+.22,Z+1.4},.073,Ink::Navy,.71f,5);
            M.Pipe({-5.8,H+.22,Z+1.4},{-4.3,H+.22,Z+.3},.073,Ink::Navy,.71f,5);
        }
        for (double X : {-3.86,-.73,3.76})
            M.Box({X,H+.16,.36},{.059,.044,5.64},Ink::Ash,.64f);
        const FVector A(-5.36,H+.55,8.58), B(6.1,H+.55,-3.81);
        const FVector Along=(B-A).GetSafeNormal();
        M.Pipe(A,B,.311,Ink::Gold,.89f,6);
        M.Pipe(A-Along*.78,A,.31,Ink::Steel,1.f,7);
        M.Pipe(A-Along*1.27,A-Along*.77,.28,Ink::Coral,.75f,7);
        M.Pipe(B,B+Along*.89,.19,Ink::Wood,.92f,7);
        M.Pipe(B+Along*.84,B+Along*1.38,.091,Ink::Coal,.75f,6);
        Finish();
    }

    void EarCups(double R,double D,double Angle,Ink Shade)
    {
        Begin(R,D,Angle);
        for (double Side : {-1.,1.})
        {
            const double X=Side*6.07;
            M.Blob({X,.22,2.3},{3.25,.24,4.68},9,4,Ink::Black,.52f);
            M.Blob({X,5.44,2.3},{3.86,5.4,6.9},13,7,Ink::Coal,.84f);
            M.Blob({X+Side*1.68,5.44,2.3},{2.59,4.87,6.37},13,6,Shade,.84f);
            M.Blob({X-Side*2.41,5.44,2.3},{1.84,5.25,6.32},12,6,Ink::Black,.95f);
            M.Blob({X-Side*4.05,5.44,2.3},{.24,3.45,4.21},10,5,Ink::Coal,.6f);
            for (double S : {-1.,1.})
            {
                const FVector Fork(X+Side*2.1,5.5+S*4.05,3.64);
                const FVector Pivot(X+Side*1.1,5.5+S*2.5,-3.78);
                M.Pipe(Fork,Pivot,.25,Ink::Steel,.89f,7);
                M.Pipe(Pivot,{X+Side*1.6,5.5,-5.5},.29,Ink::Slate,1.f,7);
                M.Blob(Fork,{.59,.61,.57},7,4,Ink::Steel,.85f);
            }
            M.Box({X+Side*4.13,5.58,2.23},{.29,1.13,2.93},Ink::Black);
            M.Box({X+Side*4.46,5.61,1.75},{.055,.21,2.17},Ink::Ash);
            M.Box({X+Side*1.41,5.38,-5.29},{.63,1.21,1.41},Ink::Black);
        }
        auto Bow=[](int32 N)
        {
            const double Phi=N*UE_DOUBLE_PI/16.;
            return FVector(7.63*FMath::Cos(Phi),5.35-.94*FMath::Sin(Phi),-5.85-8.24*FMath::Sin(Phi));
        };
        for (int32 N=0; N<16; ++N)
        {
            for (double S : {-1.,1.})
            {
                const FVector Offset(0.,S*.74,0.);
                M.Pipe(Bow(N)+Offset,Bow(N+1)+Offset,.22,Ink::Steel,.79f,6);
            }
            if (N>=2 && N<14)
            {
                M.Pipe(Bow(N),Bow(N+1),1.34,Ink::Black,.96f,9);
                M.Pipe(Bow(N)+FVector(0.,.18,-1.27),Bow(N+1)+FVector(0.,.18,-1.27),.12,Shade,.7f,6);
            }
        }
        Finish();
    }

    void Case(double R,double D)
    {
        Begin(R,D,-6.);
        M.Box({0.,.21,.19},{17.81,.24,9.25},Ink::Black,.73f);
        M.Box({0.,3.06,0.},{17.7,2.63,9.14},Ink::Coal);
        M.Box({0.,3.62,0.},{18.03,.34,9.44},Ink::Black);
        M.Box({0.,5.94,0.},{17.42,.4,8.94},Ink::Slate,.78f);
        for (double Edge : {-1.,1.})
        {
            M.Box({Edge*11.,3.72,9.39},{1.87,1.98,.69},Ink::Slate);
            M.Box({Edge*11.,4.15,10.12},{1.34,.64,.38},Ink::Steel);
            M.Box({Edge*6.,2.97,10.77},{.67,.65,1.73},Ink::Black);
            for (int32 I=0; I<3; ++I)
                M.Box({Edge*(9.1+I*3.12),6.48,0.},{.61,.29,7.81},Ink::Coal);
        }
        M.Pipe({-6.34,2.99,12.4},{6.34,2.99,12.4},.81,Ink::Black,.86f,8);
        M.Box({0.,6.38,-1.},{5.31,.06,2.54},Ink::Black);
        M.Box({-3.67,6.49,-1.},{.64,.08,1.98},Ink::Orange);
        for (int32 I=0; I<4; ++I)
            M.Box({.5,6.49,-2.2+I*.77},{2.53,.05,.14},Ink::Ash);
        Finish();
    }

    void Brass(double R,double D,double Turn,int32 Count)
    {
        Begin(R,D,Turn);
        M.Box({0.,.08,.14},{10.32,.10,6.91},Ink::Black,.64f);
        M.Box({0.,1.42,0.},{10.,1.25,6.8},Ink::Forest,.78f);
        M.Box({0.,2.72,0.},{10.17,.21,6.95},Ink::Olive,.91f);
        M.Box({0.,2.98,0.},{9.51,.11,6.21},Ink::Coal,.81f);
        M.Box({-2.,1.41,6.88},{5.76,.81,.11},Ink::Cream,.8f);
        M.Box({-6.6,1.41,7.06},{.57,.75,.08},Ink::Orange,.95f);
        M.Box({-.74,1.48,7.06},{3.89,.22,.08},Ink::Slate,.77f);
        for (int32 J=0; J<21; ++J)
        {
            const double X=-7.92+2.64*(J%7), Z=-4.+4.*(J/7);
            M.Blob({X,3.11,Z},{.91,.088,.91},7,3,Ink::Black,.56f);
            if ((J*11+3)%21>=Count) continue;
            const double H=5.04+.13*(J%4);
            M.Pipe({X,3.09,Z},{X,H,Z},.59,Ink::Brass,.76f,9);
            M.Pipe({X,3.32,Z},{X,3.53,Z},.61,Ink::Gold,.69f,9);
            M.Blob({X,H,Z},{.59,.71,.59},8,4,Ink::Brick,.97f);
        }
        Finish();
    }

    void Arrange(int32 I,double R)
    {
        if (I==0)
        {
            Case(R-26.,-698.);
            Pad(R+8.,-689.,8.,2);
            Brass(R+35.,-703.,-9.,6);
        }
        else if (I==1)
        {
            EarCups(R-33.,-690.,11.,Ink::Orange);
            Pad(R-8.,-692.,-9.,3);
            Brass(R+32.,-704.,4.,13);
        }
        else
        {
            Pad(R-29.,-695.,-13.,5);
            EarCups(R+26.,-691.,-14.,Ink::Forest);
        }
        for (int32 K=0; K<4-I; ++K)
        {
            const double A=.88+K*1.73;
            const FVector Dir(FMath::Sin(A),0.,FMath::Cos(A));
            const FVector At(R+22.-8.*I+K*4.,96.48,-679.-K*1.03);
            M.Pipe(At-Dir*1.14,At+Dir*1.13,.54,Ink::Brass,.76f,8);
            M.Pipe(At+Dir*.91,At+Dir*1.19,.59,Ink::Gold,.85f,8);
            M.Pipe(At-Dir*1.14,At-Dir*1.17,.44,Ink::Black,.69f,8);
        }
    }
};
}
