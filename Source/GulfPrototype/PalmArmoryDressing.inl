// What makes the room behind the counter look used: cards with names and prices, cartons in groups, a few tools, heads on the lamps that light it, a pane behind the
// grilles, and the dark where one thing stands on or hangs before another. Nothing here stops a body or a bullet, sells anything, or shines for others.
// Included once by PalmArmory.cpp, after PalmRangeSurface.inl. The place of every piece is known without a world, so it can be tried off-line.
#include "HAL/IConsoleManager.h"

namespace TideShop
{
static TAutoConsoleVariable<int32> CVarArmoryDress(TEXT("palm.Armory.Dress"),1,
    TEXT("1: price cards, cartons, tools, lamp heads, panes and contact shadows in the pier shop, and its lamps keep to the room. 0: as before. Read once, when the shop is built."));
static TAutoConsoleVariable<int32> CVarArmoryLampShadows(TEXT("palm.Armory.LampShadows"),0,
    TEXT("1: the five lamps that light the wall behind the counter throw shadows. 0: they do not, which costs nothing; their light ends inside the wall either way. Only with palm.Armory.Dress; read once, when the shop is built."));

struct FDressing
{
    /** A lamp as it is given to the engine; its head is built round it. */
    struct FHead { FVector From, To; double Ceiling; Ink Glow; };

    FPalmModel M;           // wears the picture of the street
    FPalmModel Cards;       // wears ArmoryTags.png
    FPalmModel Shade;       // only darkens
    FPalmModel Glass;
    int32 Ware=0;           // so many faces of M are of things that lie, stand and hang there; the rest is of the house: window frames and lamp heads
    /** Each piece by name, with the first of its faces in M: only for whoever measures them. */
    TArray<TPair<const TCHAR*,int32>> Marks;

    // How far off each is drawn, in centimetres from the edge of the sphere round all of it. The guns go one by one at 2880, and from nowhere may cartons, cards or their dark
    // be seen where a gun is gone already: these reach as far as that allows, whichever way one comes (tried off-line for the whole street before the shop).
    static constexpr float WareFar=1850.f, CardsFar=1850.f, ShadeFar=1400.f, HouseFar=3420.f;
    static constexpr double CounterTop=105.16, UpperShelf=190.42, LowerShelf=120.42, Paper=1024.;

    static FVector2f On(double X, double Y) { return FVector2f(float(X/Paper),float(Y/Paper)); }
    void Mark(const TCHAR* Name) { Marks.Emplace(Name,M.Faces.Num()); }

    /** A box that is seen from behind as well: those of FPalmModel lean on a wall and have no back. */
    void Solid(const FVector& C, const FVector& Half, Ink Tone, double Light=1.)
    {
        M.Box(C,Half,Tone,float(Light));
        M.Quad(C+FVector(Half.X,Half.Y,-Half.Z),C+FVector(-Half.X,Half.Y,-Half.Z),C+FVector(-Half.X,-Half.Y,-Half.Z),C+FVector(Half.X,-Half.Y,-Half.Z),Tone,float(Light));
    }

    /** A piece of ArmoryTags.png on a card that hangs askew: X and Y from the middle of the card. */
    void Print(const FVector& C, double Roll, double X, double Y, double HalfW, double HalfH, double Out, double U, double V, double W, double H)
    {
        const double A=FMath::DegreesToRadians(Roll), Cs=FMath::Cos(A), Sn=FMath::Sin(A);
        const auto At=[&](double Dx, double Dy) { const double Px=X+Dx, Py=Y+Dy; return C+FVector(Px*Cs-Py*Sn,Px*Sn+Py*Cs,Out); };
        Cards.Quad(At(-HalfW,HalfH),At(HalfW,HalfH),At(HalfW,-HalfH),At(-HalfW,-HalfH),On(U+.5,V+.5),On(U+W-.5,V+H-.5),FPalmModel::Solid);
    }
    /** Figures of the till, one beside the other. Returns where the last one ends. */
    double Figures(const FVector& C, double Roll, double X, double Y, double High, const FString& Text)
    {
        for (const TCHAR Letter : Text)
        {
            const int32 Cell=Letter=='$' ? 10 : Letter=='/' ? 11 : int32(Letter)-int32('0');
            const double Wide=High*.5;
            if (Cell>=0 && Cell<12) Print(C,Roll,X+Wide*.5,Y,Wide*.5,High*.5,.42,Cell*64+12,768,40,80);
            X+=Wide;
        }
        return X;
    }
    /** A card of 30 by 12.9 cm in a wooden foot, 6.47 cm from there to its middle: the magazines above it stay 2 cm clear. What it asks is what the till asks: both read PalmArmory::Stock. */
    void Price(int32 Row, const FVector& C, double Roll)
    {
        const PalmArmory::FItem& Item=PalmArmory::Stock[Row];
        Mark(TEXT("card"));
        M.Box(C+FVector(0.,0.,-.15),{14.6,6.15,.12},Ink::Bone);
        M.Box(C+FVector(0.,-6.1,-1.3),{9.,.35,1.9},Ink::Walnut);
        Print(C,Roll,0.,0.,15.,6.45,.12,512,672,512,96);
        Print(C,Roll,0.,3.6,14.4,2.7,.30,Row%2*512,Row/2*96,512,96);
        // For a gun the first figure buys it and the second one more clip; what is only ever filled up has the price of that.
        const bool bOnce=Item.Price>0;
        Figures(C,Roll,-14.,-2.85,6.7,FString::Printf(TEXT("$%d"),bOnce ? Item.Price : Item.Refill));
        if (bOnce && Item.Refill>0)
        {
            Print(C,Roll,8.2,-.8,6.4,2.,.42,768,768,256,80);
            Figures(C,Roll,2.1,-4.1,3.4,FString::Printf(TEXT("$%d/%d"),Item.Refill,Item.Pack));
        }
    }
    /** The dark under a card that stands on a board. */
    void Stands(const FVector& C, double Front) { Cut({C.X,C.Y-6.47,C.Z-2.5},19.5,5.4,19.5,5.4,Front); }
    void Carton(const FVector& Foot, double Turn, int32 Face)
    {
        const Ink Sides[]={Ink::Navy,Ink::Olive,Ink::Brick,Ink::Bone};
        const FVector WasAt=M.Origin; const double WasYaw=M.Yaw;
        const double A=FMath::DegreesToRadians(WasYaw), Cs=FMath::Cos(A), Sn=FMath::Sin(A);
        M.Origin=Cards.Origin=WasAt+FVector(Foot.X*Cs+Foot.Z*Sn,Foot.Y,Foot.Z*Cs-Foot.X*Sn);
        M.Yaw=Cards.Yaw=WasYaw+Turn;
        M.Box({0.,3.3,0.},{6.1,3.3,4.7},Sides[Face]);
        M.Box({0.,6.62,0.},{6.16,.05,.5},Ink::Tan);
        Cards.Quad({-6.1,6.55,4.76},{6.1,6.55,4.76},{6.1,.05,4.76},{-6.1,.05,4.76},On(Face*256+.5,848.5),On(Face*256+255.5,935.5),FPalmModel::Solid);
        M.Origin=Cards.Origin=WasAt; M.Yaw=Cards.Yaw=WasYaw;
    }
    /** So many beside each other, and some on top of them; none exactly as the next. */
    void Cartons(double R, double Up, double Out, int32 Low, int32 High, int32 Face, int32 Seed)
    {
        Mark(TEXT("cartons"));
        const auto Off=[Seed](int32 K) { return FMath::Frac(FMath::Sin(Seed*12.9898+K*78.233)*43758.5453)*2.-1.; };
        const double Step=13.7, Left=R-(Low-1)*Step*.5;
        for (int32 I=0;I<Low;++I) Carton({Left+I*Step+Off(I)*.35,Up,Out+Off(I+7)*.8},Off(I+13)*4.5,Face);
        for (int32 I=0;I<High;++I) Carton({Left+(I+.5)*Step+Off(I+21)*1.4,Up+6.68,Out+Off(I+27)*.6},Off(I+33)*9.,Face);
        // On the lids of the lower ones, and no farther out than those reach.
        for (int32 I=0;I<High;++I) Cut({Left+(I+.5)*Step+Off(I+21)*1.4,Up+6.68,Out},13.,13.,11.4,4.1,4.1);
        if (Out<0.) Flat({R,Up,Out-1.4},Low*Step*.5+5.,10.,.8); else Cut({R,Up,Out+.2},Low*Step*.5+5.,9.,Low*Step*.5+5.,6.5,8.2);
    }

    // The picture of the shadows, 128 by 64: a soft patch on the left; on the right one that is dark at its upper edge only.
    void Quilt(const FVector& A, const FVector& B, const FVector& C, const FVector& D, bool bEdge)
    {
        Shade.Quad(A,B,C,D,bEdge ? FVector2f(.51f,.01f) : FVector2f(.005f,.01f),bEdge ? FVector2f(.99f,.99f) : FVector2f(.495f,.99f),FPalmModel::Solid);
    }
    /** Lying: under a thing. Lift: how far over the board. */
    void Flat(const FVector& C, double HalfW, double HalfD, double Lift=.3)
    {
        const double U=C.Y+(Lift<.5 ? Lift : .25);
        Quilt({C.X-HalfW,U,C.Z-HalfD},{C.X+HalfW,U,C.Z-HalfD},{C.X+HalfW,U,C.Z+HalfD},{C.X-HalfW,U,C.Z+HalfD},false);
    }
    /** As Flat, but no wider than Wide to either side and no nearer than Front: what carries it ends there, and the dark does not hang in the air. */
    void Cut(const FVector& C, double HalfW, double HalfD, double Wide, double Back, double Front)
    {
        const double U=C.Y+.2, A=.245*Wide/HalfW, D=.49/HalfD;
        Shade.Quad({C.X-Wide,U,C.Z-Back},{C.X+Wide,U,C.Z-Back},{C.X+Wide,U,C.Z+Front},{C.X-Wide,U,C.Z+Front},FVector2f(float(.25-A),float(.5-D*Back)),FVector2f(float(.25+A),float(.5+D*Front)),FPalmModel::Solid);
    }
    /** Upright, on a wall that faces the street: behind what hangs there. */
    void Behind(const FVector& C, double HalfW, double HalfH)
    {
        Quilt(C+FVector(-HalfW,HalfH,0.),C+FVector(HalfW,HalfH,0.),C+FVector(HalfW,-HalfH,0.),C+FVector(-HalfW,-HalfH,0.),false);
    }
    /** Upright, dark along its upper edge: under a shelf. */
    void Under(double R0, double R1, double Up, double Out, double Deep)
    {
        Quilt({R0,Up,Out},{R1,Up,Out},{R1,Up-Deep,Out},{R0,Up-Deep,Out},true);
    }
    /** On the floor, dark along the line from A to B, and lighter from there on: along the foot of a wall or a cupboard. Whoever stands where it reaches has A on the left. */
    void Foot(const FVector2D& A, const FVector2D& B, const FVector2D& Reach, double Up)
    {
        Quilt({A.X,Up,A.Y},{B.X,Up,B.Y},{B.X+Reach.X,Up,B.Y+Reach.Y},{A.X+Reach.X,Up,A.Y+Reach.Y},true);
    }

    void Disc(const FVector& C, const FVector& Normal, double R, Ink Tone, double Light, int32 Slot)
    {
        const FVector Aside=FVector(Normal.Z,0.,-Normal.X).GetSafeNormal(UE_SMALL_NUMBER,FVector(1.,0.,0.)), Over=Normal^Aside;
        const auto At=[&](int32 K) { const double T=UE_DOUBLE_TWO_PI*K/16.; return C+(Aside*FMath::Sin(T)+Over*FMath::Cos(T))*R; };
        for (int32 K=0;K<16;++K) M.Tri(C,At(K),At(K+1),Tone,Light,Slot);
    }
    /** The can hangs behind the point that the light comes from, so that it is where the light begins. */
    void Head(const FHead& Lamp)
    {
        Mark(TEXT("lamp head"));
        const FVector Way=(Lamp.To-Lamp.From).GetSafeNormal(), Rim=Lamp.From-Way*1.2, Back=Rim-Way*15.;
        M.Pipe(Back,Rim,5.2,Ink::Coal,1.f,16);
        M.Pipe(Rim-Way*1.6,Rim+Way*.3,5.55,Ink::Brass,1.f,16);
        Disc(Back,-Way,5.2,Ink::Coal,.8,FPalmModel::Solid);
        Disc(Rim-Way*.6,Way,5.,Lamp.Glow,1.25,FPalmModel::Lamp);
        const FVector Knee=Rim-Way*9.;
        Solid(Knee+FVector(0.,5.6,0.),{1.1,1.4,1.1},Ink::Steel);
        M.Pipe(Knee+FVector(0.,5.,0.),{Knee.X,Lamp.Ceiling,Knee.Z},.8,Ink::Steel,1.f,8);
        Solid({Knee.X,Lamp.Ceiling-.9,Knee.Z},{5.,.9,2.4},Ink::Coal);
    }

    void Racks()
    {
        // On the board at the foot of the thing itself: under a shelf it would hang over the head of the next one, who would seem to cost that.
        const double Askew[]={-.7,.5,-.3,.9,-.5,.4,.8,-.6,1.4,-.4,.6,.3,-.8,.5,-.2};
        static_assert(UE_ARRAY_COUNT(Askew)==PalmArmory::Rows);
        for (int32 Row=0;Row<=PalmArmory::Vest;++Row)
        {
            const FVector Item=Rack(Row);
            const bool bUpper=Item.Y>190.;
            const FVector At(Item.X,(bUpper ? UpperShelf : LowerShelf)+6.47,-721.);
            Price(Row,At,Askew[Row]*.3);
            Stands(At,5.2);
        }
        struct FPile { double R; bool bUpper; int32 Low, High, Face; };
        // Pistol rounds under the pistols, rifle rounds and shells under the long guns. Between them the board is bare, as on any day but that of the delivery.
        const FPile Piles[]={{-611.,true,3,1,0},{-525.,true,2,0,0},{-411.,true,2,1,0},{-318.,true,3,2,0},{-207.,true,1,0,0},{-84.,true,3,1,0},
            {-636.,false,2,0,1},{-503.,false,3,0,1},{-424.,false,2,1,2},{-301.,false,3,1,2},{-201.,false,1,0,1},{-75.,false,2,0,3},{22.,false,2,0,0}};
        int32 Seed=3;
        for (const FPile& Pile : Piles) Cartons(Pile.R,Pile.bUpper ? UpperShelf : LowerShelf,-737.5,Pile.Low,Pile.High,Pile.Face,Seed++);
        for (int32 Row=0;Row<=PalmArmory::Vest;++Row)
        {
            const FVector Item=Rack(Row);
            const double Long[]={32.,36.,72.,93.,108.,133.,72.,36.};
            static_assert(UE_ARRAY_COUNT(Long)==PalmArmory::Vest+1);
            Behind({Item.X+3.,Item.Y-6.,-750.6},Long[Row]*.5+7.,Row==PalmArmory::Vest ? 28. : 13.);
        }
        for (double Up : {118.,188.,262.}) Under(-683.,124.,Up-2.4,-750.7,Up>200. ? 9. : Up>150. ? 13. : 17.);

        // The second rack, in its own frame, as in FFitout.
        for (FPalmModel* Part : {&M,&Cards,&Shade}) { Part->Origin={-675.,0.,-373.}; Part->Yaw=90.; }
        for (int32 K=0;K<PalmArmory::Rows-PalmArmory::Annex;++K)
        {
            const FVector Item=Rack(K+PalmArmory::Annex);
            const double X=-Item.Z-373.;
            const FVector At(X,(Item.Y>200. ? 201.76 : 128.76)+6.47,15.2);
            Price(K+PalmArmory::Annex,At,Askew[K+PalmArmory::Annex]*.3);
            Stands(At,5.2);
            Behind({X+(X<-100. ? -3. : 3.),Item.Y-6.,3.95},PalmPegRest::Width[K]*.5+6.,12.);
        }
        for (double Up : {127.,200.,270.}) Under(-291.,291.,Up-1.74,3.85,Up>230. ? 8. : Up>150. ? 10. : 13.);
        const FPile More[]={{-262.,true,2,1,1},{-139.,true,1,0,1},{-40.,true,3,1,0},{62.,true,2,0,0},{147.,true,2,1,2},{248.,true,3,0,2},
            {-240.,false,3,1,1},{-128.,false,2,0,1},{32.,false,3,1,0},{160.,false,1,0,3},{252.,false,2,1,3}};
        for (const FPile& Pile : More) Cartons(Pile.R,(Pile.bUpper ? 201.76 : 128.76),9.4,Pile.Low,Pile.High,Pile.Face,Seed++);
        for (FPalmModel* Part : {&M,&Cards,&Shade}) { Part->Origin=FVector::ZeroVector; Part->Yaw=0.; }
    }

    void Counters()
    {
        const double Top=CounterTop;
        // The bean lies in a tray; its card leans before that, to the right of the key.
        const FVector Tray=Rack(PalmArmory::Bean);
        M.Origin=Cards.Origin={Tray.X+24.,Top,-560.5}; M.Yaw=Cards.Yaw=-3.;
        Price(PalmArmory::Bean,{0.,6.47,0.},0.);
        M.Origin=Cards.Origin=FVector::ZeroVector; M.Yaw=Cards.Yaw=0.;
        Flat({Tray.X+24.,Top,-562.5},16.,5.);
        Flat({Tray.X,Top,Tray.Z-1.},90.,43.);
        // Under the boxes and cans that the shop has had all along.
        for (const FVector2D& P : Boxes()) Flat({P.X,Top,P.Y-3.},24.,18.);
        for (double R : {-302.,-97.}) Flat({R-1.,Top,-583.},17.,13.);

        Mark(TEXT("mat"));                                              // a mat with what one cleans a gun with
        M.Origin={102.,Top,-597.}; M.Yaw=6.;
        M.Box({0.,.25,0.},{17.,.25,25.},Ink::Forest);
        for (double Side : {-1.,1.}) M.Box({Side*15.6,.52,0.},{.25,.03,23.6},Ink::Gold);
        const FVector2f Can[]={{0.f,0.f},{3.1f,0.f},{3.1f,9.4f},{2.2f,10.6f},{.9f,11.2f},{.7f,15.2f},{0.f,15.4f}};
        M.Lathe({-9.,.5,-16.},Can,14,Ink::Red,1.f,.6f);
        M.Lathe({-1.,.5,-18.5},TConstArrayView<FVector2f>(Can,4),14,Ink::Steel,1.f,.7f);
        M.Pipe({-10.,1.3,-4.},{11.,1.3,1.},.42,Ink::Brass,1.f,8);        // rod, handle and brush
        M.Pipe({11.,1.3,1.},{15.6,1.3,2.1},1.05,Ink::Wood,1.f,10);
        M.Pipe({-14.5,1.3,-5.1},{-10.,1.3,-4.},.95,Ink::Black,1.f,10);
        M.Box({5.,1.1,13.},{6.6,.6,5.2},Ink::Cream); M.Box({5.8,2.1,12.6},{5.6,.45,4.4},Ink::Bone);
        for (int32 I=0;I<4;++I) M.Lathe({-10.+I*3.1,.5,12.+(I*7)%4},TConstArrayView<FVector2f>(Can,3),8,Ink::Brass,1.f,.6f);
        M.Origin=FVector::ZeroVector; M.Yaw=0.;
        Flat({102.,Top,-596.},27.,35.);

        Mark(TEXT("clipboard"));                                        // the list of the day and a cup of pens, at the clerk's end
        M.Origin={-558.,Top,-596.}; M.Yaw=11.;
        M.Box({0.,.3,0.},{11.5,.3,16.},Ink::Wood); M.Box({0.,.68,.8},{10.4,.08,14.},Ink::Cream); M.Box({0.,1.2,-14.6},{4.6,.6,1.3},Ink::Steel);
        for (int32 I=0;I<7;++I) M.Box({-1.6+(I*5)%3*.7,.78,-9.6+I*3.1},{7.-(I*3)%4*.8,.03,.28},I ? Ink::Slate : Ink::Brick);
        M.Pipe({3.,1.2,9.},{10.6,1.2,2.},.42,Ink::Navy,1.f,7);
        M.Origin=FVector::ZeroVector; M.Yaw=0.;
        Flat({-558.,Top,-595.},20.,25.);
        Mark(TEXT("pens"));
        const FVector2f Cup[]={{0.f,0.f},{3.9f,0.f},{4.2f,10.2f},{3.8f,10.2f},{3.5f,1.f},{0.f,1.f}};
        M.Lathe({-521.,Top,-630.},Cup,16,Ink::Teal,1.f,.4f);
        const Ink Pens[]={Ink::Navy,Ink::Red,Ink::Black,Ink::Amber};
        for (int32 I=0;I<4;++I) { const double A=I*1.7+.4; M.Pipe({-521.+FMath::Sin(A)*1.1,Top+1.2,-630.+FMath::Cos(A)*1.1},{-521.+FMath::Sin(A)*4.2,Top+15.6+I%3,-630.+FMath::Cos(A)*4.2},.36,Pens[I],1.f,6); }
        Flat({-522.,Top,-630.5},7.,7.);

        // On the desk with the till: a bell, a jar for change, some leaflets.
        Mark(TEXT("bell"));
        const FVector2f Bell[]={{0.f,0.f},{5.4f,0.f},{5.4f,1.1f},{4.7f,1.6f},{4.5f,3.f},{3.4f,4.9f},{1.4f,5.9f},{0.f,6.f}};
        M.Lathe({-456.,Top,-301.},Bell,18,Ink::Brass,1.f,.9f);
        M.Pipe({-456.,Top+5.8,-301.},{-456.,Top+7.4,-301.},.55,Ink::Steel,1.f,8);
        Flat({-458.,Top,-300.},8.6,8.6);
        Mark(TEXT("jar"));
        const FVector2f Jar[]={{0.f,0.f},{5.2f,0.f},{5.6f,1.f},{5.6f,10.f},{4.6f,12.2f},{4.6f,13.4f},{4.2f,13.4f},{4.2f,12.f}};
        M.Lathe({-459.,Top,-428.},Jar,18,Ink::BottleClear,1.f,.8f);
        for (int32 I=0;I<9;++I) { const double A=I*2.4; M.Pipe({-459.+FMath::Sin(A)*2.9,Top+11.4+(I%3)*.35,-428.+FMath::Cos(A)*2.9},{-459.+FMath::Sin(A)*2.9,Top+11.7+(I%3)*.35,-428.+FMath::Cos(A)*2.9},1.25,I%3 ? Ink::Brass : Ink::Steel,1.f,8); }
        Flat({-459.5,Top,-427.},11.,10.5);
        Mark(TEXT("leaflets"));
        M.Origin=Cards.Origin={-462.,Top,-214.}; M.Yaw=Cards.Yaw=82.;
        Solid({0.,.4,0.},{11.,.4,4.4},Ink::Walnut); Solid({0.,5.,-3.},{11.,5.,.5},Ink::Walnut); Solid({0.,2.2,3.9},{11.,1.6,.4},Ink::Walnut);
        for (int32 I=0;I<3;++I) Solid({.4-I*.5,7.4+I*.15,-1.4+I*1.5},{9.8,6.6+I*.15,.5},I%2 ? Ink::Bone : Ink::Cream);
        Cards.Quad({-10.3,12.5,2.16},{8.9,12.5,2.16},{8.9,9.2,2.16},{-10.3,9.2,2.16},On(512.5,936.5),On(1023.5,1023.5),FPalmModel::Solid);
        M.Origin=Cards.Origin=FVector::ZeroVector; M.Yaw=Cards.Yaw=0.;
        Flat({-464.5,Top,-213.},9.6,15.);
        Flat({-477.,Top,-347.},31.,39.);                                // the till, and the tray for change beside it
        Flat({-477.,Top,-268.},22.,31.);

        // On the block under the window: a wooden box that came this morning, and what one wears on the ears.
        Mark(TEXT("crate"));
        M.Origin=Cards.Origin={-618.,Top,-232.}; M.Yaw=Cards.Yaw=128.;
        for (int32 I=0;I<3;++I) for (double Side : {-1.,1.}) { Solid({0.,3.4+I*6.6,Side*14.},{23.,3.,1.},Ink::Wood,.95f+.05f*((I+int32(Side))%2)); Solid({Side*22.,3.4+I*6.6,0.},{1.,3.,13.},Ink::Wood,.95f); }
        Solid({0.,.6,0.},{21.,.5,13.},Ink::Walnut); Solid({0.,13.4,0.},{20.9,.4,12.9},Ink::Tan,.55f);
        for (double X : {-1.,1.}) for (double Z : {-1.,1.}) Solid({X*20.,10.2,Z*12.2},{1.1,9.6,.9},Ink::Walnut);
        Cards.Quad({-15.,13.6,15.1},{15.,13.6,15.1},{15.,6.4,15.1},{-15.,6.4,15.1},On(256.5,856.5),On(511.5,926.5),FPalmModel::Solid);
        M.Origin=Cards.Origin=FVector::ZeroVector; M.Yaw=Cards.Yaw=0.;
        Flat({-621.,Top,-231.},34.,32.);
        Mark(TEXT("ear muffs"));
        for (int32 I=0;I<2;++I)
        {
            const FVector C(-558.+I*4.,Top,-243.+I*27.);
            M.Origin=C; M.Yaw=24.-I*51.;
            for (double Side : {-1.,1.}) { M.Blob({Side*7.6,4.2,0.},{2.5,4.2,3.6},12,6,I ? Ink::Brick : Ink::Navy); M.Blob({Side*5.7,3.71,0.},{1.3,3.7,3.1},12,5,Ink::Black); }
            for (int32 K=0;K<9;++K) { const auto Arc=[](int32 J) { const double A=UE_DOUBLE_PI*J/9.; return FVector(-7.6*FMath::Cos(A),1.4+.4*FMath::Sin(A),2.6+12.*FMath::Sin(A)); }; M.Pipe(Arc(K),Arc(K+1),.75,Ink::Black,1.f,6); }
            M.Origin=FVector::ZeroVector; M.Yaw=0.;
            Flat(C+FVector(0.,0.,5.),14.,13.);
        }
    }

    // On the floor all of it lies above the mat and the lines that are painted there, by less than a sole is thick.
    void Floor()
    {
        constexpr double Up=1.55;
        Foot({-661.,-551.},{125.,-551.},{0.,46.},Up);                       // the long counter, towards those who buy
        Foot({-444.,-188.},{-444.,-551.},{34.,0.},Up);                      // the desk with the till, on either side
        Foot({-516.,-551.},{-516.,-264.},{-26.,0.},Up);
                             // the block under the window
        Foot({-684.,-188.},{-444.,-188.},{0.,30.},Up);
        Foot({-688.,-264.},{-688.,-551.},{24.,0.},Up);                      // the wall of the second rack
        Foot({-327.,-25.3},{-689.,-25.3},{0.,-24.},Up);                 // under the window beside the door, from where its wall ends
        Foot({-516.,-264.},{-684.,-264.},{0.,-26.},Up);                     // the block under the window, towards the clerk
        // Where the pillars and bollards outside stand.
        for (double Side : {-1.,1.}) for (double D : {173.,475.}) Flat({Door+Side*138.,-5.6,D},27.,27.,.4);
    }

    // A notice in each window, on the inside of the glass, to be read from the street.
    void Notices()
    {
        const auto Notice=[this](double R, int32 Which)
        {
            Mark(TEXT("notice"));
            Solid({R,164.,-20.45},{36.6,6.8,.35},Ink::Bone);
            Print({R,164.,-20.05},0.,0.,0.,36.,6.19,.12,Which*512,936,512,88);
        };
        Notice(-596.,0);
        Notice(118.,1);
    }

    // Two panes in the open windows, behind the grilles that are there: these stop whoever climbs, the glass only shows the sky.
    void Panes()
    {
        const double Spans[][2]={{-677.,-347.},{38.,669.}};
        for (const auto& Span : Spans)
        {
            const double R=(Span[0]+Span[1])*.5, Half=(Span[1]-Span[0])*.5, Low=110.2, High=280.;          // the canopy outside begins there
            Mark(TEXT("window frame"));
            for (double Up : {Low+1.3,High-1.3}) Solid({R,Up,-19.6},{Half,1.3,1.6},Ink::Coal);
            for (double Side : {-1.,1.}) Solid({R+Side*(Half-1.3),(Low+High)*.5,-19.6},{1.3,(High-Low)*.5-2.6,1.6},Ink::Coal);
            const FVector A(Span[0]+2.,High-2.,-19.2), B(Span[1]-2.,High-2.,-19.2), C(Span[1]-2.,Low+2.,-19.2), D(Span[0]+2.,Low+2.,-19.2), In(0.,0.,-.8);
            Glass.Quad(A,B,C,D,FVector2f(0.f,0.f),FVector2f(1.f,1.f),FPalmModel::Solid);
            Glass.Quad(B+In,A+In,D+In,C+In,FVector2f(0.f,0.f),FVector2f(1.f,1.f),FPalmModel::Solid);
        }
    }

    /** Where the boxes with rounds stand on the counter; without the dressing they are in one straight row. R and out. */
    static TConstArrayView<FVector2D> Boxes()
    {
        static const FVector2D At[]={{-457.,-594.},{-404.,-584.},{-352.,-592.},{-44.,-585.},{7.,-595.},{58.,-588.}};
        return At;
    }
    static double BoxTurn(int32 I) { const double Turns[]={-8.,5.,-3.,7.,-6.,11.}; return Turns[I%UE_ARRAY_COUNT(Turns)]; }

    void Build(TConstArrayView<FHead> Heads)
    {
        for (FPalmModel* Part : {&M,&Cards,&Shade,&Glass}) Part->bInside=false;
        Racks();
        Counters();
        Floor();
        Notices();
        Ware=M.Faces.Num();
        Panes();
        for (const FHead& Lamp : Heads) Head(Lamp);
    }

    static UTexture2D* Dark()
    {
        constexpr int32 W=128, H=64;
        TArray<FColor> Dots;
        Dots.SetNumUninitialized(W*H);
        for (int32 Y=0;Y<H;++Y) for (int32 X=0;X<W;++X)
        {
            const float V=(Y+.5f)/H;
            float Is;
            if (X<W/2)
            {
                const float A=FMath::Abs((X+.5f)/(W/2)-.5f)*2.f, B=FMath::Abs(V-.5f)*2.f;
                const float Far=FMath::Pow(FMath::Pow(A,3.f)+FMath::Pow(B,3.f),1.f/3.f);
                Is=1.f-.56f*(1.f-FMath::SmoothStep(.38f,.96f,Far));
            }
            else
            {
                const float U=(X-W/2+.5f)/(W/2), Ends=FMath::SmoothStep(0.f,.03f,FMath::Min(U,1.f-U));
                Is=1.f-.62f*Ends*FMath::Square(1.f-FMath::Clamp((V-.02f)/.94f,0.f,1.f));
            }
            Dots[Y*W+X]=FLinearColor(Is,Is,Is).ToFColor(true);
        }
        PalmPicture::FSizes Sizes;
        PalmPicture::Shrink(MoveTemp(Dots),W,H,PalmPicture::EUse::Colour,Sizes);
        return PalmPicture::Make(Sizes,false);
    }

    void Install(AActor& Holder, const FTransform& Frame, TConstArrayView<UMaterialInterface*> Skins, TConstArrayView<FHead> Heads)
    {
        const double Started=FPlatformTime::Seconds();
        Build(Heads);
        const auto Paper_=FPalmCast::Of(Cards), Soft=FPalmCast::Of(Shade), Clear=FPalmCast::Of(Glass);
        FPalmModel Lying=M, House=M;
        Lying.Faces.SetNum(Ware);
        House.Faces.RemoveAt(0,Ware);
        const auto Body=FPalmCast::Of(Lying), Fixed=FPalmCast::Of(House);
        Place(Holder,Body.Mesh(&Holder,Skins),Frame,false,WareFar);
        Place(Holder,Fixed.Mesh(&Holder,Skins),Frame,false,HouseFar);

        TArray<FColor> File;
        int32 W=0, H=0, Shown=0, Darker=0, Glazed=0;
        if (PalmPicture::Read(TEXT("ArmoryTags"),File,W,H) && W==1024 && H==1024)
        {
            PalmPicture::FSizes Sizes;
            PalmPicture::Shrink(MoveTemp(File),W,H,PalmPicture::EUse::Colour,Sizes);
            if (UMaterialInterface* const Ink_=PalmRangeSurface::Skin(&Holder,PalmPicture::Make(Sizes,false)))
                Shown=int32(Place(Holder,Paper_.Mesh(&Holder,MakeArrayView(&Ink_,1)),Frame,false,CardsFar)!=nullptr);
        }
        const auto Ours=[](const TCHAR* Name) { return LoadObject<UMaterialInterface>(nullptr,*FString::Printf(TEXT("/Game/PalmDetail/%s.%s"),Name,Name),nullptr,LOAD_NoWarn|LOAD_Quiet); };
        if (UMaterialInterface* const Stain=Ours(TEXT("M_PalmStain")))
        {
            auto* Skin=UMaterialInstanceDynamic::Create(Stain,&Holder);
            Skin->SetTextureParameterValue(TEXT("Stains"),Dark());
            UMaterialInterface* const Use=Skin;
            if (auto* Part=Place(Holder,Soft.Mesh(&Holder,MakeArrayView(&Use,1)),Frame,false,ShadeFar)) { Part->SetTranslucentSortPriority(-4); Darker=1; }
        }
        if (UMaterialInterface* const Pane=Ours(TEXT("M_PalmGlazing")))
        {
            // As the clear cover of a head lamp.
            auto* Skin=UMaterialInstanceDynamic::Create(Pane,&Holder);
            Skin->SetScalarParameterValue(TEXT("Clear"),.06f);
            Skin->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.030f,.036f,.036f,1.f));
            Skin->SetScalarParameterValue(TEXT("Door"),0.f);
            UMaterialInterface* const Use=Skin;
            Glazed=int32(Place(Holder,Clear.Mesh(&Holder,MakeArrayView(&Use,1)),Frame,false,HouseFar)!=nullptr);
        }
        UE_LOG(LogTemp,Display,TEXT("PALM_ARMORY_DRESS cards=%d shade=%d glass=%d heads=%d pieces=%d tris=%d/%d/%d/%d ms=%.1f"),
            Shown,Darker,Glazed,Heads.Num(),Marks.Num(),Body.Tris+Fixed.Tris,Paper_.Tris,Soft.Tris,Clear.Tris,(FPlatformTime::Seconds()-Started)*1000.);
    }
};
}
