// The first-person camera hides the full outfit. A small, separate pair of
// leather gloves stays in centimetres even when an imported prop is rescaled.
// Coordinates match FProp (along the barrel, up, player's right).
constexpr int32 Handgun=Edge+1, Longarm=Edge+2, KnifeHand=Edge+3, LobHand=Edge+4;
constexpr int32 SupportHand=LobHand+1, BraceHand=LobHand+2, CradleHand=LobHand+3;
constexpr int32 TernBody=CradleHand+1, PalmaBody=CradleHand+2, BreakerBody=CradleHand+3;
constexpr int32 TernBox=BreakerBody+1, PalmaBox=BreakerBody+2, BreakerBox=BreakerBody+3;
constexpr int32 ShortBox=BreakerBox+1;
const TCHAR* const Fits[]={TEXT("grip_short"),TEXT("grip_long"),TEXT("grip_edge"),TEXT("grip_lob"),
    TEXT("grip_support"),TEXT("grip_brace"),TEXT("grip_cradle"),
    TEXT("view_tern"),TEXT("view_palma"),TEXT("view_breaker"),
    TEXT("load_tern"),TEXT("load_palma"),TEXT("load_breaker"),TEXT("load_short")};
static_assert(UE_ARRAY_COUNT(Fits)==ShortBox-Edge);

void Gloves(FPalmModel& M,int32 Mode)
{
    auto Taper=[&](const V& A,const V& B,double R,double End,I Tint,float Light=1.f,int32 Steps=12)
    {
        const V Dir=(B-A).GetSafeNormal();
        const V U=(Dir^(FMath::Abs(Dir.Y)<.9?V(0.,1.,0.):V(1.,0.,0.))).GetSafeNormal();
        const V W=U^Dir;
        auto Normal=[&](int32 L)
        {
            const double T=L*UE_DOUBLE_TWO_PI/Steps;
            return U*FMath::Cos(T)+W*FMath::Sin(T);
        };
        for (int32 L=0; L<Steps; ++L)
        {
            const V N=Normal(L),K=Normal(L+1);
            const float Shade=Light*float(.92+.12*N.Y+(L%2?.02:-.02));
            M.Quad(B+N*End,B+K*End,A+K*R,A+N*R,Tint,Shade,Polymer);
        }
    };
    auto Sleeve=[&](const V& Palm,const V& Arm)
    {
        auto At=[&](double D) { return Palm+Arm*D; };
        Taper(At(0.),At(6.42),3.26,3.42,I::Coal);
        Taper(At(3.26),At(4.13),3.46,3.63,I::Black);
        Taper(At(4.13),At(4.39),3.64,3.6,I::Tan,.83f);
        Taper(At(4.39),At(6.06),3.64,3.74,I::Slate,.68f);
        Taper(At(6.06),At(6.37),3.74,3.44,I::Black);
        Taper(At(6.28),At(7.35),3.49,4.32,I::Bone,.87f);
        Taper(At(7.35),At(8.73),4.32,4.21,I::Cream);
        Taper(At(8.7),At(9.07),4.22,4.18,I::Ash,.74f);
        Taper(At(9.05),At(11.),4.18,4.49,I::Cream);
        Taper(At(11.),At(11.91),4.49,4.14,I::Bone,.89f);
        Taper(At(11.91),At(15.8),4.14,4.8,I::Cream,.93f);
        Taper(At(15.8),At(16.6),4.8,4.62,I::Bone,.9f);
        Taper(At(16.6),At(31.),4.62,6.71,I::Cream);
        Taper(At(31.),At(47.),6.71,7.2,I::Bone);
    };
    auto Digit=[&](const V& A,const V& B,const V& C,double Size,I Fabric)
    {
        Taper(A,B,Size,Size*.94,Fabric,1.f,9);
        M.Blob(A,V(Size*1.04),10,5,Fabric,.9f);
        M.Blob(B,V(Size*.98),10,5,I::Coal,.91f);
        Taper(B,C,Size*.94,Size*.82,I::Coal,.97f,9);
        M.Blob(C,V(Size*.83),9,5,I::Black,1.04f);
        Taper(FMath::Lerp(A,B,.62),FMath::Lerp(A,B,.72),Size,Size*.99,I::Black,1.f,9);
    };
    if (Mode>=SupportHand && Mode<=CradleHand)
    {
        // The contact patch is at the origin. The outer cuff has a
        // separate seam and a double row of bright leather stitches.
        const bool Close=Mode==BraceHand;
        const bool Wide=Mode==CradleHand;
        const double Width=Close?2.83:Wide?4.29:3.52;
        const V Wrist(-3.47,-2.38,-3.39);
        const V Axis=V(-.88,-.34,-.49).GetSafeNormal();
        Sleeve(Wrist,Axis);
        M.Blob(Wrist,{4.32,3.03,2.86},14,7,I::Coal,.85f);
        M.Blob({.13,-1.87,-.73},{4.61,2.14,Width+.58},15,7,I::Coal);
        M.Blob({-.14,-2.37,-3.28},{3.83,1.76,1.63},14,6,I::Slate,.82f);
        M.Blob({-2.2,-.2,-3.99},{2.88,2.24,1.57},14,6,I::Coal);
        Digit({-2.97,.32,-4.12},{-.27,2.84,-4.26},{3.42,3.48,-3.84},1.15,I::Slate);
        for (int32 K=0; K<4; ++K)
        {
            const double X=3.65-2.05*K;
            const double Tip=Close?2.65:3.89;
            Digit({X,-1.58,.12},{X,-.83,Width-.38},{X-.39,Tip-K*.21,Width-.41},
                  1.11-.045*K,I::Coal);
            M.Pipe({X,-2.76,-3.97},{X+.36,-2.34,-4.26},.074,I::Ash,.96f,5);
        }
        for (int32 K=0; K<8; ++K)
        {
            const V A=Wrist+Axis*(2.35+.48*K)+V(1.48,-.26,-3.09);
            M.Pipe(A,A+Axis*.27,.057,I::Tan,.92f,5);
        }
        return;
    }
    const bool Blade=Mode==KnifeHand;
    const bool Ball=Mode==LobHand;
    const V Root=Blade?V(-3.1,-3.46,3.23):Ball?V(-4.28,-3.35,3.1):V(-4.81,-3.45,2.17);
    Sleeve(Root,V(-.84,-.4,.37).GetSafeNormal());
    M.Blob(Root,{3.85,3.42,3.21},13,7,I::Coal,.84f);
    if (Blade)
    {
        M.Blob({-.48,-2.11,2.8},{4.72,3.62,2.11},15,8,I::Coal,.87f);
        for (int32 K=0; K<4; ++K)
        {
            const double X=3.12-2.1*K;
            Digit({X,-2.84,2.48},{X,-3.18,-.7},{X,-.35,-2.84},1.05-.031*K,I::Slate);
        }
        Digit({-1.,.04,3.25},{1.71,2.33,1.69},{4.0,2.34,-.66},1.18,I::Coal);
        return;
    }
    if (Ball)
    {
        M.Blob({-1.,-1.2,3.71},{4.02,4.08,2.11},14,8,I::Coal);
        for (int32 K=0; K<4; ++K)
        {
            const double Y=2.15-1.95*K;
            Digit({1.82,Y,3.4},{3.89,Y-.47,1.32},{3.85,Y-.84,-1.5},1.07-.042*K,I::Slate);
        }
        Digit({-4.27,.6,2.},{-3.9,2.64,-.52},{-1.57,2.7,-2.7},1.2,I::Coal);
        return;
    }
    // The heel of the hand lies behind the grip. The trigger finger sits
    // higher, separated from the other three fingers by the trigger guard.
    M.Blob({-1.9,-2.22,2.89},{4.63,4.18,1.86},14,7,I::Coal,.86f);
    M.Blob({-2.21,-2.1,4.2},{3.27,2.92,.77},14,6,I::Slate,.72f);
    M.Blob({-4.25,-.62,.24},{2.54,2.15,2.15},12,6,I::Coal);
    Digit({-4.08,.11,-.24},{-2.32,1.34,-2.29},{1.4,1.56,-2.55},1.22,I::Slate);
    Digit({1.24,.97,2.97},{4.29,.71,2.12},{4.02,.1,.46},1.01,I::Coal);
    for (int32 K=0; K<3; ++K)
    {
        const double Up=-2.18-1.82*K;
        const double C=2.86-K*.29;
        Digit({.98,Up+.22,2.62},{C,Up,1.42},{C-.34,Up-.25,-1.79},1.04-.042*K,I::Coal);
        M.Blob({.01,Up+.55,4.02},{.61,.61,.38},8,4,I::Black);
    }
    for (int32 K=0; K<6; ++K)
        M.Pipe({-3.9+.55*K,-.42,4.64},{-3.61+.55*K,-.41,4.69},.045,I::Tan,.87f,5);
    if (Mode!=Longarm) return;
    // The supporting palm faces up, under the fore-end. A short split
    // strap at the cuff is visible when the body of the gun rolls over.
    const V Palm(17.99,-.8,-4.18);
    Sleeve(Palm,V(-.91,-.23,-.34).GetSafeNormal());
    M.Blob(Palm,{4.24,3.12,2.52},13,7,I::Coal,.93f);
    M.Blob({22.,-.46,-1.71},{5.15,2.27,3.32},13,7,I::Coal);
    Digit({18.23,1.51,-4.39},{19.22,4.1,-4.14},{22.,4.65,-3.66},1.21,I::Slate);
    for (int32 K=0; K<4; ++K)
    {
        const double X=25.66-2.18*K;
        Digit({X,-.37,-1.72},{X,-.59,1.74},{X,2.45,3.15},1.12-.044*K,I::Coal);
    }
}
