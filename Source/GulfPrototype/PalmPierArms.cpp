#include "PalmPierArms.h"
#include "PalmArmoryStock.h"
#include "PalmModel.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "UObject/Package.h"

namespace PalmPierArms
{
namespace
{
using V = FVector;
using I = EPalmInk;
enum ECoat : int32 { Polymer, Alloy, Glass };

const TCHAR* const Titles[] = { TEXT("pistol"), TEXT("revolver"), TEXT("smg"), TEXT("rifle"), TEXT("shotgun"),
    TEXT("rpg"), TEXT("tern"), TEXT("palma"), TEXT("twins"), TEXT("breaker"), TEXT("dusk"), TEXT("marlin") };
constexpr int32 Edge = PalmArmory::Guns;
static_assert(UE_ARRAY_COUNT(Titles) == Edge + 1);

// The entire display is drawn in local model space with the palm at
// the origin. Long axis -Y, upright Z, as in the original carry poses.
// Material IDs split satin paint, brushed highlights and dark lenses.
struct FProp
{
    FPalmModel M;
    FProp() { M.bInside = false; M.Origin.Y = 140.; }

    // A chamfered extrusion along the silhouette. Bevels pick up moving
    // sun and street lamps at angles where a plain box disappears.
    void Rail(double L, double R, double H, double Up, double D, I Colour, double Out = 0.,
              int32 Surface = Alloy, double Rise = 0., double EndScale = 1.)
    {
        constexpr double Bevel = .67;
        const V Loop[] = {{0.,1.,Bevel},{0.,Bevel,1.},{0.,-Bevel,1.},{0.,-1.,Bevel},
            {0.,-1.,-Bevel},{0.,-Bevel,-1.},{0.,Bevel,-1.},{0.,1.,-Bevel}};
        const auto At = [&](int32 N, bool End)
        {
            const V Delta = Loop[N%8] * (End ? EndScale : 1.);
            return V(End ? R : L,H+Delta.Y*Up+(End?Rise:0.),Out+Delta.Z*D);
        };
        for (int32 N=0; N<8; ++N)
        {
            const V A=At(N,false), B=At(N,true), C=At(N+1,true), E=At(N+1,false);
            M.Quad(A,B,C,E,Colour,N%2?.98f:1.08f,Surface);
            M.Tri({L,H,Out},A,E,Colour,.92f,Surface);
            M.Tri({R,H+Rise,Out},C,B,Colour,1.03f,Surface);
        }
    }
    void Roll(double L,double R,double H,double Radius,I Paint,double Out=0.,int32 Surface=Alloy)
    {
        const V A(L,H,Out), B(R,H,Out);
        M.Pipe(A,B,Radius,Paint,1.f,16,Surface);
        for (int32 N=0;N<16;++N)
        {
            const auto Rim=[&](int32 K)
            {
                const double Angle=K*UE_DOUBLE_TWO_PI/16.;
                return V(0.,Radius*FMath::Cos(Angle),Radius*FMath::Sin(Angle));
            };
            M.Tri(A,A+Rim(N),A+Rim(N+1),Paint,.93f,Surface);
            M.Tri(B,B+Rim(N+1),B+Rim(N),Paint,1.f,Surface);
        }
    }
    void End(double R,double H,double Rad,double Out=0.)
    {
        Roll(R-.85,R,H,Rad,I::Steel,Out);
        Roll(R,R+.09,H,Rad*.69,I::Black,Out,Polymer);
    }
    void Pin(double X,double H,double D,double Rad=.30)
    {
        for (double Side : {-1.,1.})
        {
            M.Pipe({X,H,D*Side},{X,H,(D+.18)*Side},Rad,I::Chrome,.96f,8,Alloy);
            M.Box({X,H,(D+.2)*Side},{Rad*.72,Rad*.22,.036},I::Coal,.95f,Polymer);
        }
    }
    void Handle(I Shade,I Accent)
    {
        Rail(-3.,2.2,-.4,6.2,1.82,Shade,0.,Polymer,1.15,.86);
        for (int32 N=0;N<8;++N)
            for (double Side : {-1.,1.})
                M.Box({-.3,-4.24+N*.81,Side*1.79},{1.61,.17,.085},N==0?Accent:I::Coal,1.04f,Polymer);
        Rail(-3.3,1.3,-6.44,.57,2.,I::Black,0.,Polymer);
        M.Pipe({1.,-2.5,0.},{8.,-2.,0.},.38,I::Coal,1.f,8,Alloy);
        M.Pipe({8.,-2.,0.},{9.2,3.4,0.},.38,I::Coal,1.f,8,Alloy);
        M.Pipe({4.8,3.1,0.},{3.7,.16,0.},.33,Accent,1.f,8,Alloy);
        Pin(-1.,2.,1.83);
    }
    void Rib(double X,double H,double D,int32 Count,I C,double Step=1.58)
    {
        for (int32 N=0;N<Count;++N)
            M.Box({X+Step*N,H,0.},{Step*.31,.35,D},C,1.03f,Alloy);
    }
    void Stripe(double X,double H,double D,I Shade,double Size)
    {
        for (double Side : {-1.,1.})
        {
            M.Box({X,H,Side*D},{Size,.47,.061},Shade,1.11f,Polymer);
            M.Box({X-Size-1.3,H,Side*D},{.63,.47,.062},I::Cream,.96f,Polymer);
            for (int32 N=0;N<4;++N)
                M.Box({X-Size+1.+.7*N,H-1.09,Side*D},{.14,.26,.063},I::Ash,1.f,Alloy);
        }
    }
    void Ring(double X,double H,double R,I Colour)
    {
        for (int32 N=0;N<16;++N)
        {
            const auto Point=[&](int32 K)
            {
                const double A=UE_DOUBLE_TWO_PI*K/16.;
                return V(X,H+R*FMath::Sin(A),R*FMath::Cos(A));
            };
            M.Pipe(Point(N),Point(N+1),.36,Colour,1.f,7,Alloy);
        }
    }
    // Recessed panels with a short bright bevel, a pair of fasteners and
    // a broken witness mark. Only the two visible sides are tessellated.
    void Panel(double X, double Y, double Z, double W, double H, I Paint, I Mark)
    {
        for (double Sign : {-1.,1.})
        {
            const double Rise = .16;
            M.Box({X,Y,Sign*Z},{W,H,.11},I::Black,.87f,Polymer);
            M.Box({X,Y,Sign*(Z+Rise)},{W-.17,H-.16,.083},Paint,1.f,Alloy);
            M.Box({X,Y+H-.21,Sign*(Z+.25)},{W-.23,.055,.035},I::Steel,.87f,Alloy);
            M.Box({X+.13,Y+.1,Sign*(Z+.27)},{W*.42,.13,.043},Mark,.9f,Polymer);
            M.Box({X+.06,Y-.29,Sign*(Z+.27)},{W*.27,.065,.043},I::Ash,.93f,Polymer);
        }
        Pin(X-W+.72,Y,Z+.23,.22);
        Pin(X+W-.72,Y,Z+.23,.22);
    }
    void Flute(double X, double Y, double Z, int32 N, double Gap, double Height, I Trim)
    {
        for (double Sign : {-1.,1.}) for (int32 J=0; J<N; ++J)
        {
            const double C = X + J*Gap;
            M.Box({C,Y,Z*Sign},{.295*Gap,Height,.088},I::Black,.89f,Polymer);
            M.Box({C,Y-Height+.08,(Z+.08)*Sign},{.29*Gap,.078,.056},Trim,.94f,Alloy);
            M.Box({C-.25*Gap,Y+.01,(Z+.08)*Sign},{.054*Gap,Height-.04,.058},I::Coal,1.09f,Alloy);
        }
    }
    void Controls(double X, double Y, double Z)
    {
        for (double Sign : {-1.,1.})
        {
            M.Box({X-1.5,Y+.44,Sign*Z},{2.21,.14,.086},I::Steel,.91f,Alloy);
            M.Pipe({X,Y,Sign*(Z+.27)}, {X-1.5,Y-.56,Sign*(Z+.27)}, .23,I::Coal,1.08f,8,Alloy);
            M.Box({X-.76,Y+.43,Sign*(Z+.095)},{.24,.13,.04},I::Coral,1.f,Polymer);
        }
        Pin(X,Y,Z,.57);
    }
    void Shoulder(double L,I Shade)
    {
        Rail(L,-4.,5.2,4.1,2.48,Shade,0.,Polymer,1.2,.55);
        Rail(L-1.5,L,4.3,5.2,2.62,I::Coal,0.,Polymer);
        Rail(L+3.,L+15.,9.,.82,2.05,I::Black,0.,Polymer);
        for (int32 N=0;N<5;++N) M.Box({L-.76,2.+N,0.},{.86,.22,2.7},I::Slate);
        Pin(L+4.,4.,2.55);
        for (double Side : {-1.,1.})
        {
            M.Pipe({L+2.,2.54,2.46*Side},{L+9.2,3.46,2.1*Side},.28,I::Coal,.97f,8);
            M.Box({L+5.6,6.2,2.46*Side},{2.72,.18,.13},I::Steel);
            M.Box({L+5.04,5.46,2.44*Side},{1.69,.12,.13},I::Coal);
        }
    }

    void TernCarrier()
    {
        Rail(8.,14.,-.8,4.65,2.11,I::Black,0.,Polymer);
        Flute(9.,-.2,2.15,3,1.75,2.64,I::Ash);
    }
    void Tern(bool IncludeBox=true)
    {
        Handle(I::Forest,I::Brass);
        Shoulder(-29.,I::Olive);
        Rail(-8.,28.,5.5,3.78,2.67,I::Slate);
        if (IncludeBox) TernCarrier();
        Rail(17.,44.,6.4,3.08,2.94,I::Olive,0.,Polymer,0.,.78);
        for (double Sign : {-1.,1.})
            for (int32 K=0;K<8;++K)
                M.Box({22.+K*2.7,6.9,Sign*(2.86-K*.068)},{.81,.62,.087},I::Black);
        Roll(42.,64.,6.75,1.08,I::Steel);
        Roll(59.,65.,6.75,1.61,I::Coal);
        End(65.1,6.75,1.72);
        Rib(-6.,9.49,1.83,13,I::Coal);
        // One open, tapered tube for all views. No opaque end caps over
        // the lens. The interior flares away from the eye and the feet end
        // below the opening, so the world is visible through the optic.
        constexpr double Axis=14.96;
        for (double X : {0.,10.}) Rail(X-1.,X+1.,10.59,1.28,1.7,I::Black);
        struct FProfile { double Along, Rad; I Ink; int32 Face; };
        const FProfile Section[]={
            {-10.8,3.05,I::Black,Polymer},{-10.4,3.35,I::Coal,Polymer},
            {-9.7,3.35,I::Slate,Polymer},{-9.5,3.18,I::Coal,Polymer},
            {-7.6,3.18,I::Brass,Alloy},{-7.27,3.18,I::Black,Polymer},
            {-6.98,3.09,I::Slate,Alloy},{-2.6,3.09,I::Coal,Alloy},
            {-1.68,3.12,I::Black,Polymer},{-.83,3.43,I::Slate,Alloy},
            {.82,3.43,I::Coal,Alloy},{1.08,3.2,I::Coal,Alloy},
            {8.96,3.68,I::Black,Polymer},{9.27,4.02,I::Slate,Alloy},
            {10.78,4.02,I::Black,Polymer},{11.02,3.91,I::Coal,Alloy},
            {17.82,4.68,I::Brass,Alloy},{18.27,4.68,I::Slate,Alloy},
            {20.81,4.68,I::Black,Polymer},{21.14,4.48,I::Coal,Polymer},
            {21.14,4.08,I::Teal,Glass},{20.68,3.98,I::Black,Polymer},
            {10.06,3.28,I::Black,Polymer},{.19,2.69,I::Black,Polymer},
            {-6.83,2.29,I::BottleBlue,Glass},{-7.15,2.28,I::Black,Polymer},
            {-8.98,2.28,I::Teal,Glass},{-9.42,2.34,I::Slate,Alloy},
            {-9.49,2.42,I::Black,Polymer},{-10.8,2.5,I::Black,Polymer}
        };
        constexpr int32 Edges=48;
        const auto Ring=[&](int32 N, double X, double Rad)
        {
            const double Phase=UE_DOUBLE_TWO_PI*N/Edges;
            return V(X,Axis+Rad*FMath::Cos(Phase),Rad*FMath::Sin(Phase));
        };
        for (int32 K=0; K<int32(UE_ARRAY_COUNT(Section)); ++K)
        {
            const auto& A=Section[K];
            const auto& B=Section[(K+1)%UE_ARRAY_COUNT(Section)];
            for (int32 N=0; N<Edges; ++N)
            {
                M.Quad(Ring(N,A.Along,A.Rad),Ring(N,B.Along,B.Rad),
                    Ring(N+1,B.Along,B.Rad),Ring(N+1,A.Along,A.Rad),A.Ink,K>20?.62f:1.f,A.Face);
            }
        }
        for (int32 N=0; N<Edges; ++N)
        {
            const auto RibTint=N%12==0 ? I::Ash : I::Coal;
            M.Pipe(Ring(N,-9.33,3.22),Ring(N,-7.78,3.22),.107,RibTint,1.f,5,Polymer);
        }
        M.Pipe({4.4,Axis+3.1,0.},{4.4,Axis+4.57,0.},1.32,I::Slate,1.f,18,Alloy);
        M.Pipe({4.4,Axis+4.49,0.},{4.4,Axis+4.64,0.},1.37,I::Coal,1.f,18,Polymer);
        M.Pipe({4.4,Axis,3.1},{4.4,Axis,4.67},1.36,I::Coal,1.f,18,Alloy);
        M.Blob({4.4,Axis+4.63,0.},{1.36,.14,1.36},18,4,I::Coal,.87f,.22f,Polymer);
        M.Blob({4.4,Axis,4.68},{1.33,1.33,.13},16,4,I::Slate,.94f,.31f,Alloy);
        Panel(7.,6.2,2.76,6.37,1.47,I::Coal,I::Brass);
        Controls(-2.,3.85,2.73);
        Rail(17.,43.,4.09,.61,1.7,I::Slate,0.,Alloy,.24,.72);
        Rib(21.,3.66,1.82,9,I::Coal,2.13);
        for (double X : {43.1,46.7,57.8}) Roll(X,X+.68,6.75,1.24,I::Black);
        for (double Sign : {-1.,1.})
        {
            M.Pipe({9.,7.08,Sign*2.8},{6.,6.83,Sign*4.1},.37,I::Steel,.96f,8,Alloy);
            M.Blob({6.,6.83,Sign*4.1},{.79,.71,.72},10,5,I::Coal);
        }
        Pin(-5.,5.4,2.69);
    }
    void PalmaCarrier()
    {
        Rail(-17.6,-9.8,-.74,4.87,2.17,I::Black,0.,Polymer,-.12,.92);
        Rail(-18.1,-9.36,-5.2,.62,2.29,I::Slate);
        Flute(-16.43,-2.22,2.19,4,1.76,1.44,I::Steel);
    }
    void Palma(bool IncludeBox=true)
    {
        Handle(I::Coal,I::Coral);
        // The exposed front and stepped stock break up the broad side
        // silhouette. Paint remains on the cheeks, not on the whole body.
        Rail(-19.4,1.,5.05,4.05,3.18,I::Slate,0.,Polymer,.9,.82);
        Rail(-20.5,-19.,4.66,4.91,3.39,I::Black,0.,Polymer);
        Rail(-18.8,-4.5,8.14,1.31,2.65,I::Teal,0.,Polymer,.55,.85);
        if (IncludeBox) PalmaCarrier();
        Rail(-1.,13.,5.32,3.35,3.05,I::Teal,0.,Polymer,.62,.94);
        Rail(9.,19.,6.22,2.59,2.87,I::Coal,0.,Alloy,.37,.92);
        Rail(11.9,17.3,.16,4.22,2.04,I::Slate,0.,Polymer,.65,.82);
        Rail(12.1,16.42,-3.85,.57,2.07,I::Black,0.,Polymer);
        M.Pipe({1.,-4.,0.},{14.,-3.,0.},.59,I::Coal,1.f,10,Alloy);
        for (double Sign : {-1.,1.})
        {
            M.Box({14.4,-.75,Sign*1.94},{.81,2.68,.11},I::Black);
            M.Box({-10.34,6.05,Sign*3.04},{6.84,.18,.17},I::Coal);
            M.Box({-11.42,3.02,Sign*3.15},{3.84,.13,.14},I::Teal);
        }
        Controls(-3.72,4.61,3.05);
        Flute(10.9,6.27,2.98,5,1.54,1.1,I::Steel);
        Flute(-17.6,4.53,3.23,4,1.56,.71,I::Teal);
        Panel(3.89,5.81,3.15,4.36,1.4,I::Coal,I::Coral);
        Rail(-12.7,18.7,9.16,.69,2.34,I::Black);
        Rib(-10.,10.,1.75,15,I::Slate);
        Ring(4.,12.91,2.1,I::Black);
        Rail(1.,7.,10.89,.51,1.96,I::Coal);
        Roll(18.4,26.7,6.4,1.3,I::Steel);
        for (double X : {19.,20.4,21.8}) Roll(X,X+.56,6.4,1.62,I::Black);
        Roll(24.,27.5,6.4,1.93,I::Coal);
        Roll(24.06,24.45,6.4,2.04,I::Brass);
        End(27.55,6.4,2.);
        Pin(-9.,4.9,3.21,.39);
        Pin(9.53,5.82,3.04,.34);
    }
    void Twins()
    {
        Handle(I::Walnut,I::Brass);
        Rail(-18.,-1.,3.26,3.1,2.38,I::Walnut,0.,Polymer,2.1,.81);
        Rail(-19.,-18.,3.26,3.34,2.46,I::Brass);
        Rail(-4.,12.,5.45,3.4,3.37,I::Steel);
        Rail(11.,34.,3.4,2.27,3.45,I::Walnut,0.,Polymer);
        for (double Sign : {-1.,1.})
        {
            Roll(10.,41.,7.16,1.64,I::Slate,Sign*1.68);
            End(41.1,7.16,1.72,Sign*1.68);
            M.Box({22.,4.,3.46*Sign},{8.,.21,.09},I::Brass,1.1f,Alloy);
        }
        Rail(9.,40.9,8.47,.34,.46,I::Coal);
        M.Blob({40.,9.1,0.},{.43,.54,.42},8,6,I::Coral,1.12f,.3f,Alloy);
        // The centre casting and its paired inlays separate the walnut
        // stock from the twin barrels, even on a small display.
        Rail(-17.,-4.,3.21,1.5,2.43,I::Wood,0.,Polymer,1.71,.7);
        Rail(-16.,-9.,6.65,.68,1.82,I::Brown,0.,Polymer,1.2,.78);
        Rail(11.,26.,2.,1.36,2.54,I::Brown,0.,Polymer,.33,.74);
        for (double Sign : {-1.,1.})
        {
            for (int32 K=0; K<12; ++K)
                M.Pipe({15.7+K*1.29,2.07,3.44*Sign},{17.06+K*1.29,4.62,3.44*Sign},
                    .16,I::Brown,.88f,6,Polymer);
            for (int32 N=0; N<2; ++N)
            {
                const double X = -.3+10.2*N;
                M.Box({X,5.5,Sign*3.44},{.28,2.23,.087},I::Brass,.97f,Alloy);
            }
            M.Box({4.83,7.06,Sign*3.44},{3.99,.14,.093},I::Walnut);
            M.Box({4.83,3.67,Sign*3.44},{3.99,.14,.093},I::Walnut);
        }
        Panel(4.9,5.45,3.51,3.7,1.14,I::Walnut,I::Brass);
        Roll(32.,32.57,7.15,1.81,I::Steel,1.68);
        Roll(32.,32.57,7.15,1.81,I::Steel,-1.68);
        Pin(.1,4.6,3.36,.62);
        Pin(10.,4.6,3.36,.72);
    }
    void BreakerCarrier()
    {
        Rail(9.3,24.,-4.6,6.75,5.4,I::Olive,0.,Polymer,-.7,.98);
        for (double Side : {-1.,1.})
        {
            M.Box({17.,-5.,Side*5.44},{4.66,3.57,.18},I::Forest);
            for (int32 N=0;N<4;++N) M.Box({13.7+N*2.,-5.,Side*5.68},{.37,3.18,.16},I::Olive);
            M.Box({17.,-1.15,Side*5.59},{4.8,.43,.23},I::Orange);
        }
        for (double Sign : {-1.,1.})
        {
            M.Pipe({11.32,-1.,Sign*5.49},{11.32,-8.3,Sign*5.49},.23,I::Tan,1.f,7,Polymer);
            M.Pipe({22.53,-1.,Sign*5.39},{22.53,-8.3,Sign*5.39},.23,I::Tan,1.f,7,Polymer);
        }
    }
    void Breaker(bool IncludeBox=true)
    {
        Handle(I::Coal,I::Orange);
        Shoulder(-26.,I::Sand);
        Rail(-8.,26.,5.9,4.54,3.28,I::Slate);
        Rail(-5.,24.,10.,1.26,3.45,I::Sand,0.,Polymer);
        if (IncludeBox) BreakerCarrier();
        Rail(24.,49.,6.56,3.14,3.31,I::Sand,0.,Polymer);
        Rib(24.,9.84,2.95,15,I::Coal);
        Rib(26.,3.31,2.64,11,I::Slate);
        for (double Side : {-1.,1.})
            for (int32 N=0;N<7;++N)
                M.Box({27.7+N*2.79,6.95,Side*3.32},{.88,.94,.08},I::Coal);
        Roll(48.,69.,7.,1.87,I::Slate);
        for (int32 N=0;N<6;++N) Roll(49.+N*1.6,49.79+N*1.6,7.,2.17,I::Black);
        Roll(64.,70.,7.,2.22,I::Coal);
        End(70.,7.,2.29);
        Rib(-5.,11.39,2.,12,I::Coal);
        Ring(2.,14.1,2.39,I::Slate);
        Rail(-1.,5.,12.,.66,2.4,I::Black);
        Panel(5.57,6.46,3.42,5.5,1.88,I::Coal,I::Orange);
        Controls(-2.02,4.7,3.37);
        Flute(14.1,6.57,3.43,5,1.98,1.55,I::Steel);
        // Heat shield, twin stowed struts and a squared carry loop.
        for (double Sign : {-1.,1.})
        {
            M.Pipe({43.7,4.73,Sign*3.28},{28.56,2.17,Sign*3.32},.53,I::Slate,.96f,10,Alloy);
            M.Pipe({44.27,4.1,Sign*3.23},{44.02,7.66,Sign*3.37},.42,I::Steel,1.f,8,Alloy);
            M.Box({28.56,2.17,Sign*3.32},{.68,.94,.77},I::Coal,.97f,Polymer);
        }
        for (double X : {15.,24.}) M.Pipe({X,10.,0.},{X,14.61,0.},.69,I::Slate,1.f,9,Alloy);
        Rail(14.3,24.7,14.57,.79,1.11,I::Black,0.,Polymer);
        for (double X : {-5.,3.,23.}) Pin(X,4.6,3.34);
    }
    void Dusk()
    {
        Handle(I::Navy,I::Gold);
        Rail(-3.,15.,4.13,1.73,1.64,I::Coal,0.,Polymer);
        Rail(-4.,16.,6.55,1.56,1.91,I::Navy);
        Rail(-3.,-.68,8.26,.46,1.6,I::Slate);
        M.Box({15.,8.35,0.},{.61,.57,.19},I::Mint,1.15f);
        for (double Sign : {-1.,1.}) for (int32 N=0;N<5;++N)
            M.Box({-2.4+.68*N,6.67,Sign*1.93},{.16,.97,.059},I::Slate,1.f,Alloy);
        Roll(14.,17.,6.72,1.12,I::Brass);
        Roll(16.5,31.8,6.72,1.94,I::Coal);
        for (double X : {17.,19.,30.7}) Roll(X,X+.41,6.72,2.,X==19.?I::Brass:I::Slate);
        End(31.8,6.72,1.96);
        Stripe(7.1,6.49,1.93,I::Brass,2.34);
        Controls(1.8,4.46,1.73);
        Flute(11.34,6.53,1.95,4,1.04,.76,I::Slate);
        for (int32 N=0; N<5; ++N) Roll(20.73+N*1.82,21.05+N*1.82,6.72,2.05,I::Slate);
        Rail(7.,14.,2.29,.46,1.15,I::Black);
    }
    void Marlin()
    {
        Roll(-6.1,5.6,0.,1.88,I::Walnut);
        for (int32 N=0;N<9;++N) Roll(-5.+N*1.13,-4.71+N*1.13,0.,1.95,I::Coal);
        Roll(-6.6,-5.92,0.,2.05,I::Brass);
        Rail(5.25,6.61,0.,3.15,1.37,I::Brass);
        for (const double Sign : {-1.,1.})
        {
            const V Back(6.6,1.57,0.), Neck(16.4,1.43,0.), Tip(25.1,.41,0.);
            const V Heel(6.6,-1.84,0.), Mid(17.37,-1.46,0.), EdgeA(6.6,-.46,Sign*.31), EdgeB(18.,-.36,Sign*.27);
            const auto Facet=[&](V A,V B,V C,I Tone)
            {
                if (Sign>0.) M.Tri(A,B,C,Tone,1.12f,Alloy);
                else M.Tri(C,B,A,Tone,1.12f,Alloy);
            };
            Facet(Back,Neck,EdgeA,I::Slate); Facet(Neck,EdgeB,EdgeA,I::Steel);
            Facet(Neck,Tip,EdgeB,I::Steel); Facet(EdgeA,EdgeB,Heel,I::Chrome);
            Facet(Heel,EdgeB,Mid,I::Chrome); Facet(Mid,EdgeB,Tip,I::Chrome);
        }
    }
};

#include "PalmPierFinish.inl"
#include "PalmPierGrip.inl"

UMaterialInstanceDynamic* Paint(UTexture2D* Ramp, int32 Coat)
{
    auto* Base = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PalmHeat/World/Materials/M_Palm_Solid.M_Palm_Solid"));
    if (!Base || !Ramp) return nullptr;
    auto* Mat = UMaterialInstanceDynamic::Create(Base,GetTransientPackage());
    if (!Mat) return nullptr;
    Mat->SetTextureParameterValue(TEXT("Albedo"),Ramp);
    Mat->SetVectorParameterValue(TEXT("Tint"),FLinearColor::White);
    Mat->SetVectorParameterValue(TEXT("Glow"),FLinearColor::Black);
    Mat->SetVectorParameterValue(TEXT("UVScale"),FLinearColor(1.f,1.f,0.f,0.f));
    Mat->SetVectorParameterValue(TEXT("UVOffset"),FLinearColor::Black);
    Mat->SetScalarParameterValue(TEXT("Roughness"),Coat==Glass?.14f:Coat==Alloy?.34f:.65f);
    Mat->SetScalarParameterValue(TEXT("Metallic"),Coat==Alloy?.66f:Coat==Glass?.2f:.04f);
    Mat->SetScalarParameterValue(TEXT("Opacity"),1.f);
    Mat->SetScalarParameterValue(TEXT("UseSurfaceMask"),0.f);
    return Mat;
}

bool Model(FProp& Kit, int32 Which)
{
    switch (Which)
    {
        case PalmArmory::Marksman: Kit.Tern(); break;
        case PalmArmory::Triple: Kit.Palma(); break;
        case PalmArmory::Twin: Kit.Twins(); break;
        case PalmArmory::Support: Kit.Breaker(); break;
        case PalmArmory::Hush: Kit.Dusk(); break;
        case Edge: Kit.Marlin(); break;
        default: return false;
    }
    return true;
}
UStaticMesh* Build(int32 Which)
{
    FProp Kit;
    // First-person bodies and carriers use the identical coordinates
    // and paint as the solid display versions. Never draw both together.
    if (Which>Edge && Which<=CradleHand) Gloves(Kit.M,Which);
    else if (Which==TernBody) Kit.Tern(false);
    else if (Which==PalmaBody) Kit.Palma(false);
    else if (Which==BreakerBody) Kit.Breaker(false);
    else if (Which==TernBox) Kit.TernCarrier();
    else if (Which==PalmaBox) Kit.PalmaCarrier();
    else if (Which==BreakerBox) Kit.BreakerCarrier();
    else if (Which==ShortBox)
    {
        Kit.Rail(-2.81,.99,-1.68,4.7,1.15,I::Slate,0.,Alloy);
        Kit.Rail(-3.02,1.18,-6.52,.24,1.46,I::Coal,0.,Polymer);
        for (double Sign : {-1.,1.})
        {
            Kit.M.Box({-.94,.08,Sign*1.16},{1.41,.19,.059},I::Brass);
            for (int K=0;K<4;++K)
                Kit.M.Box({-.64,-1.1-K*1.11,Sign*1.18},{.22,.24,.036},I::Coal);
        }
    }
    else if (!Model(Kit,Which)) return nullptr;
    constexpr int32 W = Finish::Width, H = Finish::Height;
    for (auto& Tri : Kit.M.Faces) Finish::Unwrap(Tri);
    static TWeakObjectPtr<UTexture2D> Ink;
    static TWeakObjectPtr<UMaterialInstanceDynamic> Surface[3];
    if (!Ink.IsValid())
    {
        FPalmPicture Sheet;
        Finish::Make(Sheet);
        UTexture2D* Tex = UTexture2D::CreateTransient(W,H,PF_B8G8R8A8);
        if (!Tex || !Tex->GetPlatformData()) return nullptr;
        auto& Pixels=Tex->GetPlatformData()->Mips[0].BulkData;
        void* Dest=Pixels.Lock(LOCK_READ_WRITE);
        FMemory::Memcpy(Dest,Sheet.Px.GetData(),Sheet.Px.Num()*sizeof(FColor));
        Pixels.Unlock();
        Tex->SRGB=true;
        Tex->Filter=TF_Bilinear;
        Tex->NeverStream=true;
        Tex->UpdateResource();
        Ink=Tex;
    }
    TArray<UMaterialInterface*> Coats;
    for (int32 K=0;K<3;++K)
    {
        if (!Surface[K].IsValid()) Surface[K]=Paint(Ink.Get(),K);
        if (!Surface[K].IsValid()) return nullptr;
        Coats.Add(Surface[K].Get());
    }
    auto* Result=FPalmCast::Of(Kit.M).Mesh(GetTransientPackage(),Coats);
    UE_LOG(LogTemp,Display,TEXT("PALM_PROP id=%s triangles=%d built=%d"),
        Which<=Edge?Titles[Which]:Fits[Which-Handgun],Kit.M.Faces.Num(),int32(Result!=nullptr));
    return Result;
}
}

bool Profile(int32 Slot, TArray<FVector2f>& Outline)
{
    // Project source triangles, since a cooked render buffer may no
    // longer be CPU-readable. The same mesh goes on the wall and in hand.
    FProp Part;
    if (Slot==Edge+1)
    {
        for (int32 K=0;K<6;++K)
        {
            const double Y=(K-2.5)*3.8;
            Part.M.Pipe({-29.,Y*.36,0.},{-9.,Y*.66,0.},1.29,I::Leaf);
            Part.M.Pipe({-9.,Y*.66,0.},{16.,Y,0.},1.33,I::Leaf);
            Part.M.Pipe({16.,Y,0.},{28.+K,Y-2.6,0.},1.24,I::Leaf);
        }
        Part.M.Box({-17.,0.,0.},{2.7,8.,1.},I::Brick);
    }
    else if (!Model(Part,Slot)) return false;
    Outline.Reserve(Part.M.Faces.Num()*3);
    for (const auto& Tri : Part.M.Faces)
        for (const auto& P : Tri.P) Outline.Add(FVector2f(-P.Y,140.f-P.Z));
    return Outline.Num()>0;
}

UStaticMesh* Find(const FString& Asset)
{
    static TWeakObjectPtr<UStaticMesh> Saved[ShortBox+1];
    const int32 Skip = Asset.StartsWith(TEXT("W_")) ? 2 : Asset.StartsWith(TEXT("FP_")) ? 3 : 0;
    if (!Skip) return nullptr;
    const FString Id = Asset.Mid(Skip);
    for (int32 K=PalmArmory::Classics;K<=ShortBox;++K)
        if (Id.Equals(K<=Edge?Titles[K]:Fits[K-Handgun],ESearchCase::IgnoreCase))
        {
            if (!Saved[K].IsValid()) Saved[K]=Build(K);
            return Saved[K].Get();
        }
    return nullptr;
}
const TCHAR* Key(int32 Slot)
{
    constexpr const TCHAR* Keys[] = {TEXT("1"),TEXT("2"),TEXT("3"),TEXT("4"),TEXT("5"),TEXT("6"),
        TEXT("7"),TEXT("8"),TEXT("9"),TEXT("0"),TEXT("-")};
    return PalmArmory::IsSlot(Slot) ? Keys[Slot] : TEXT("");
}
const TCHAR* Label(int32 Slot, bool Chinese)
{
    constexpr const TCHAR* ZH[] = {TEXT("红隼 9 手枪"),TEXT("主教 .357 左轮"),TEXT("珊瑚冲锋枪"),TEXT("浩劫步枪"),TEXT("蛮力 12 霰弹枪"),
        TEXT("号角火箭筒"),TEXT("燕鸥精确步枪"),TEXT("棕榈三连发"),TEXT("双帆双管霰弹枪"),TEXT("防波堤轻机枪"),TEXT("暮色消音手枪")};
    constexpr const TCHAR* EN[] = {TEXT("KESTREL 9"),TEXT("BISHOP .357"),TEXT("CORAL SMG"),TEXT("HAVOC AR"),TEXT("BRUTE 12"),
        TEXT("BULLHORN RPG"),TEXT("TERN 8"),TEXT("PALMA B3"),TEXT("TWIN SAIL"),TEXT("BREAKER 60"),TEXT("DUSK 15")};
    static_assert(UE_ARRAY_COUNT(ZH)==PalmArmory::Guns && UE_ARRAY_COUNT(EN)==PalmArmory::Guns);
    return PalmArmory::IsSlot(Slot) ? (Chinese ? ZH[Slot] : EN[Slot]) : TEXT("");
}
const TCHAR* MeshId(int32 Slot) { return Slot>=0 && Slot<=Edge ? Titles[Slot] : TEXT(""); }
const TCHAR* ClassId(int32 Slot)
{
    return Slot==PalmArmory::Marksman || Slot==PalmArmory::Support ? TEXT("rifle") :
        Slot==PalmArmory::Triple ? TEXT("smg") : Slot==PalmArmory::Twin ? TEXT("shotgun") :
        Slot==PalmArmory::Hush ? TEXT("pistol") : MeshId(Slot);
}
double SightHeight(int32 Slot)
{
    switch (Slot)
    {
        case PalmArmory::Marksman: return 16.45;
        case PalmArmory::Triple: return 12.91;
        case PalmArmory::Twin: return 9.75;
        case PalmArmory::Support: return 14.1;
        default: return 9.65;
    }
}
}
