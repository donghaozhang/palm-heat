// Street-facing record bins. A booklet and disc share the same cover cell.
// Build into the existing material sections; no extra lights or components.
namespace PalmDiscs
{
static void CompactDisc(FPalmModel& M, const V& Centre, int32 Title, bool bLabel)
{
    const FIntRect Mirror = PalmShopArt::DiscFace();
    // Screen print a square inside the silver pressing. Corner titles on a
    // jewel insert must not be cut off by the edge of the circular mould.
    // A 78 mm print, its keyline and the lead-out all fit within 113.2 mm.
    constexpr double Half = 3.90, Key = .047;
    static_assert(2. * (Half+Key) * (Half+Key) < 5.66 * 5.66);
    const FIntRect Cover = bLabel ? PalmShopArt::Cell(P::Cover,Title) : FIntRect(0,0,0,0);
    const auto Print = [&](const FIntRect& Cell, double Span, V X, V Y, V Z, V W)
    {
        const auto Map = [&](const V& Offset)
        {
            const double U = .5 + Offset.X / Span, T = .5 - Offset.Y / Span;
            return FVector2f(float((Cell.Min.X + .5 + (Cell.Width()-1.)*U)/PalmShopArt::Side),
                             float((Cell.Min.Y + .5 + (Cell.Height()-1.)*T)/PalmShopArt::Side));
        };
        M.PrintQuad(Centre+X,Centre+Y,Centre+Z,Centre+W,Map(X),Map(Y),Map(Z),Map(W));
    };
    constexpr int32 N = 56;
    static_assert(N % 8 == 0); // Four exact corner samples keep the printed edges straight.
    for (int32 J=0; J<N; ++J)
    {
        const double A = UE_DOUBLE_TWO_PI*J/N, B = UE_DOUBLE_TWO_PI*(J+1)/N;
        const V R(FMath::Sin(A),FMath::Cos(A),0.), S(FMath::Sin(B),FMath::Cos(B),0.);
        const auto Band = [&](double Inner, double Outer, I Tint, float Light)
        {
            M.Quad(Centre+R*Outer,Centre+S*Outer,Centre+S*Inner,Centre+R*Inner,Tint,Light);
        };
        const double Spoke = FMath::Pow(FMath::Abs(FMath::Cos(A*2. - .6)),12.);
        const float Shine = float(.72 + Spoke*.52 + .09*FMath::Sin(A*6.));
        // Opposite fans of colour, silver substrate, and the clear moulding
        // around a 15 mm opening. The spindle underneath remains visible.
        // Fine mould marks pressed into the otherwise clear resin.
        const float Etch = (J*37+Title)%9 < 3 ? .69f : 1.08f;
        Band(.75,.91,I::Chrome,1.22f);
        Band(.91,1.24,I::Steel,Shine);
        Band(1.24,1.32,I::Ash,Etch);
        double InnerR = 2.33, InnerS = 2.33;
        if (Cover.Width() > 0)
        {
            Band(1.32,1.40,I::Chrome,Shine);
            const double U = 1. / FMath::Max(FMath::Abs(R.X),FMath::Abs(R.Y));
            const double T = 1. / FMath::Max(FMath::Abs(S.X),FMath::Abs(S.Y));
            const V X = R * (U*Half), Y = S * (T*Half);
            Print(Cover,2.*Half,X,Y,S*1.40,R*1.40);
            InnerR = U*(Half+Key);
            InnerS = T*(Half+Key);
            M.Quad(Centre+R*InnerR,Centre+S*InnerS,Centre+Y,Centre+X,I::Coal,.86f);
        }
        else
        {
            Band(1.32,1.51,I::Slate,Shine);
            Band(1.51,1.69,I::Chrome,1.12f);
            Band(1.69,1.90,I::Coal,1.f);
            Band(1.90,2.04,I::Slate,Shine);
            Band(2.04,2.23,I::Steel,Etch);
            Band(2.23,2.33,I::Chrome,1.f);
        }
        // Keep the exposed foil on the same plane, with no overlapping faces.
        if (Mirror.Width() > 0)
            Print(Mirror,11.9,R*5.66,S*5.66,S*InnerS,R*InnerR);
        else
            M.Quad(Centre+R*5.66,Centre+S*5.66,Centre+S*InnerS,Centre+R*InnerR,I::Chrome,Shine);
        Band(5.66,5.75,I::Chrome,Shine);
        Band(5.75,5.83,I::Slate,1.21f);
        Band(5.83,6.,I::Steel,1.17f);
    }
    for (int32 J=0; J<10; ++J)
    {
        const double A = UE_DOUBLE_TWO_PI*J/10.;
        M.Box(Centre+V(.54*FMath::Cos(A),.54*FMath::Sin(A),-.03),V(.1,.1,.16),I::Slate);
    }
}

static void Jewel(FPalmModel& M, const V& At, int32 Title, bool bTray, bool bLabel)
{
    M.Box(At,V(7.1,6.27,.43),I::Slate);
    M.Box(At+V(-6.39,0.,.49),V(.68,6.21,.08),I::Coal);
    for (int32 J=0;J<6;++J)
        M.Box(At+V(-6.91+J*.20,0.,.59),V(.025,6.,.025),J==0 ? I::Ash : I::Slate);
    const V Front = At+V(.58,0.,.49);
    if (bTray)
    {
        M.Box(Front,V(6.37,6.12,.08),I::Black);
        // Four retaining tabs and diagonal stiffeners on the tray.
        for (double Side : {-1.,1.})
            for (double Corner : {-1.,1.})
            {
                const V In = Front + V(Side*4.86,Corner*4.86,.115);
                const V Tip = Front + V(Side*6.02,Corner*6.,.115);
                M.Pipe(In,Tip,.048,I::Slate,1.1f,4);
                M.Box(In,V(.26,.16,.04),I::Coal);
                M.Box(In+V(0.,.1,.05),V(.18,.03,.01),I::Ash);
            }
        CompactDisc(M,Front+V(0.,0.,.23),Title,bLabel);
    }
    else
    {
        M.Picture(Front,6.04,6.04,P::Cover,Title,FPalmModel::Solid);
        for (double Side : {-1.,1.})
        {
            M.Box(Front+V(6.2*Side,0.,.02),V(.13,6.1,.045),I::Steel);
            for (double H : {-4.7,4.7})
                M.Box(Front+V(6.09*Side,H,.085),V(.19,.32,.048),I::Chrome);
        }
        M.Box(Front+V(0.,5.96,.055),V(5.94,.035,.03),I::Bone);
    }
    for (double Side : {-1.,1.})
    {
        M.Box(At+V(0.,Side*6.18,.54),V(7.06,.08,.12),I::Chrome,1.15f);
        M.Box(At+V(-6.41,Side*5.78,.68),V(.43,.23,.04),I::Steel);
    }
}

// A second pocket on the unused lower panel. Its wire lip stays
// behind the existing jewel-case rail, clear of the pavement.
static void ReadingRack(FPalmModel& M, const V& Foot, int32 Seed, int32 Bin)
{
    const V Back = Foot + V(0.,16.,18.);
    M.Box(Back + V(0.,0.,.14), V(23.8,13.4,.14), I::Brown,.73f);
    M.Box(Back + V(0.,-12.53,1.30), V(23.3,.24,1.05), I::Slate);
    // Tall concert bills or a folded local guide next to a glossy
    // music or motoring magazine. Two spare copies show their page edges.
    const double Sign = Bin ? -1. : 1.;
    for (int32 K=0; K<2; ++K)
    {
        const bool bMagazine = K == 0;
        const double W = bMagazine ? 9.15 : 7.72, H = bMagazine ? 12.2 : 11.58;
        const V Centre = Back + V(Sign*(bMagazine ? -10.1 : 10.55),H-12.27,0.);
        for (int32 J=0; J<2; ++J)
        {
            const V Pages = Centre + V((J ? -.35 : .43)*Sign,0.,.52+.45*J);
            M.Box(Pages,V(W,H,.215),J ? I::Bone : I::Cream,.90f);
            M.Box(Pages+V(-W,.0,.01),V(.07,H,.22),Bin ? I::Navy : I::Wine);
        }
        const V Front = Centre + V(0.,0.,1.51);
        const P Kind = bMagazine ? P::Paper : (Bin ? P::Travel : P::Poster);
        const int32 Title = bMagazine ? (Bin ? 2 : 1) : (Bin ? Seed%4 : (Seed%2 ? 2 : 3));
        M.Pack(Front,V(W,H,.29),Kind,Title,I::Bone,0.f,1.f,0.f,1.f,FPalmModel::Solid);
        M.Box(Front+V(-W,0.,0.),V(.08,H,.31),bMagazine ? I::Slate : I::Tan);
        M.Box(Front+V(-W+.19,0.,.31),V(.05,H,.018),I::Ash,.94f);
        for (double Y : {-5.,5.})
            M.Box(Front+V(-W-.065,Y,0.),V(.04,.48,.18),I::Steel);
    }
    for (double Side : {-1.,1.})
    {
        M.Box(Back+V(Side*22.68,-8.78,1.35),V(.26,3.69,1.08),I::Slate);
        M.Box(Back+V(Side*22.68,-9.27,2.51),V(.25,.24,.09),I::Chrome);
    }
    M.Box(Back+V(0.,-6.42,2.20),V(22.8,.19,.17),I::Brass);
    M.Box(Back+V(0.,-11.91,2.2),V(23.22,.53,.2),I::Steel);
    M.Box(Back+V(.72*Sign,-9.14,2.20),V(.14,2.73,.16),I::Brass);
}

static void Display(FPalmModel& M, const V& Foot, int32 Seed, int32 Bin)
{
    ReadingRack(M,Foot,Seed,Bin);
    // Rigid 31cm sleeves in the original crate. Keep the rear and front
    // corners inside the slats. Stagger the top edges like a used record bin.
    for (int32 N=0; N<7; ++N)
    {
        const V Centre = Foot+V(-1.+N%3,72.+N%2,-13.4+N*4.42);
        const double Lean = 3.2 + (N%3)*.53;
        const V Across(15.64,0.,0.), Up(0.,15.64,-Lean*.5), Back(0.,0.,-.37);
        M.Picture(Centre,15.64,15.64,P::Cover,N*5+Bin*3+Seed,FPalmModel::Solid,Lean);
        M.Quad(Centre-Across+Up+Back,Centre+Across+Up+Back,Centre+Across+Up,Centre-Across+Up,I::Bone);
        M.Quad(Centre+Across+Up,Centre+Across+Up+Back,Centre+Across-Up+Back,Centre+Across-Up,I::Ash);
        M.Quad(Centre-Across+Up+Back,Centre-Across+Up,Centre-Across-Up,Centre-Across-Up+Back,I::Bone);
        M.Quad(Centre+Across+Up+Back,Centre-Across+Up+Back,Centre-Across-Up+Back,Centre+Across-Up+Back,I::Tan);
    }
    // Fasten a shallow rail to the front, below the slats. It projects
    // less than 3 cm and leaves the top of the records clear.
    const V Rack = Foot+V(0.,39.,18.);
    M.Box(Rack+V(0.,0.,.26),V(24.,7.53,.26),I::Brown);
    M.Box(Rack+V(0.,-6.55,1.41),V(24.,.23,1.43),I::Steel);
    M.Box(Rack+V(0.,-6.12,2.76),V(24.,.46,.09),I::Brass);
    const int32 Album = (Seed+Bin*11+4)%24;
    Jewel(M,Rack+V(-14.62,0.,1.),Album,false,false);
    Jewel(M,Rack+V(0.,0.,1.),Album,true,Bin==0);
    Jewel(M,Rack+V(15.14,0.,1.),(Album+5)%24,false,false);
    for (double H : {-4.,4.})
        M.Box(Rack+V(-7.31,H,1.19),V(.29,.7,.31),I::Chrome);
    for (double Side : {-1.,1.})
    {
        M.Box(Rack+V(Side*23.,0.,1.12),V(.38,6.6,.85),I::Steel);
        for (double H : {-5.,5.}) M.Box(Rack+V(Side*23.,H,2.),V(.18,.18,.07),I::Ash);
    }
}
}
