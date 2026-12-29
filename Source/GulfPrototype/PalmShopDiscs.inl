// Street-facing record bins. A booklet and disc share the same cover cell.
// Build into the existing material sections; no extra lights or components.
namespace PalmDiscs
{
static void CompactDisc(FPalmModel& M, const V& Centre, int32 Title, bool bLabel)
{
    const FIntRect Mirror = PalmShopArt::DiscFace();
    const FIntRect Cell = bLabel ? PalmShopArt::Cell(P::Cover,Title) : Mirror;
    const auto Map = [&](const V& Offset)
    {
        // Keep the title near the top of the disc and stay inside the gutter.
        const double U = .5 + Offset.X / 11.9, T = .5 - Offset.Y / 11.9;
        return FVector2f(float((Cell.Min.X + .5 + (Cell.Width()-1.)*U)/PalmShopArt::Side),
                         float((Cell.Min.Y + .5 + (Cell.Height()-1.)*T)/PalmShopArt::Side));
    };
    constexpr int32 N = 56;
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
        Band(1.32,1.51,I::Slate,Shine);
        Band(1.51,1.69,I::Chrome,1.12f);
        Band(1.69,1.90,I::Coal,1.f);
        const double Inner = bLabel ? 1.90 : 2.33;
        if (!bLabel)
        {
            Band(1.90,2.04,I::Slate,Shine);
            Band(2.04,2.23,I::Steel,Etch);
            Band(2.23,2.33,I::Chrome,1.f);
        }
        if (Cell.Width() > 0)
        {
            const V X = R*5.66, Y = S*5.66, Z = S*Inner, W = R*Inner;
            M.PrintQuad(Centre+X,Centre+Y,Centre+Z,Centre+W,Map(X),Map(Y),Map(Z),Map(W));
        }
        else Band(Inner,5.66,I::Chrome,Shine);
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

static void Display(FPalmModel& M, const V& Foot, int32 Seed, int32 Bin)
{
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
