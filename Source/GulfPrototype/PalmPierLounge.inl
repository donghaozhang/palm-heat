// A waiting area in the two metres between the sea-facing picture window
// and the beginning of the firing line. Poses are relative to the same
// ground sample and timber frame as the storefront.
namespace TideShop
{
struct FLounge
{
    static constexpr double Tea = 410., Mid = -144.;
    static constexpr double Floor = .22;
    TFuture<TSharedPtr<PalmFurniture::FKit>> Chair, Table;

    void Begin()
    {
        if (FParse::Param(FCommandLine::Get(),TEXT("NoPierLounge"))) return;
        Chair = PalmFurniture::Start(TEXT("Marina"));
        Table = PalmFurniture::Start(TEXT("Inlet"));
    }

    static void Dressing(FPalmModel& M)
    {
        M.bInside = false;
        M.Origin={686.,0.,-166.};
        M.Yaw=-90.;
        // Timber reveal. Each paper print is recessed under the brass edge.
        M.Box({0.,183.,0.},{130.,62.,1.65},Ink::Teal,.72f);
        for (double H : {122.,244.})
            M.Box({0.,H,2.1},{130.,.75,1.2},Ink::Brass);
        for (double X : {-129.,129.})
            M.Box({X,183.,2.2},{.75,60.5,1.2},Ink::Brass);
        for (int32 K=0;K<3;++K)
        {
            const double X=(K-1)*76.;
            M.Box({X,180.,3.},{29.,39.,1.8},Ink::Walnut);
            M.Box({X,180.,5.},{26.9,36.9,.48},Ink::Bone);
            M.Picture({X,180.,5.63},23.,33.,EPalmPic::Travel,K==0?2:K==1?0:3,FPalmModel::Solid);
            for (double A : {-1.,1.})
            {
                M.Box({X+28.3*A,180.,4.92},{.67,39.,.75},Ink::Brass);
                M.Box({X,180.+38.38*A,4.92},{27.7,.61,.75},Ink::Brass);
            }
        }
        // One wide, soft cone keeps the rail and both seats in the same pool of light.
        TideNeon::Sign(M,TEXT("PIER  CLUB"),{0.,231.,2.6},10.,Ink::Warm,true,.052);
        M.Box({0.,253.,3.},{121.,1.9,4.},Ink::Walnut);
        for (const double X : {-76.,0.,76.})
        {
            M.Pipe({X,253.,5.},{X,263.,28.},.85,Ink::Brass,1.f,10);
            M.Pipe({X,263.,28.},{X,255.,28.},1.,Ink::Brass,1.f,10);
            M.Pipe({X-21.,255.,28.},{X+21.,255.,28.},2.4,Ink::Brass,1.f,11);
            M.Pipe({X-19.,253.4,28.},{X+19.,253.4,28.},1.28,Ink::Warm,1.09f,9,FPalmModel::Lamp);
        }
        // The top of the real table is 54.885 cm above its feet.
        M.Origin={Tea,Floor+54.89,Mid};
        M.Yaw=0.;
        const FVector Cup(7.,0.,-46.);
        const FVector2f Saucer[]={{0.f,0.f},{6.f,0.f},{8.1f,.93f},{8.1f,1.24f},{5.f,.58f},{0.f,.58f}};
        const FVector2f Bowl[]={{0.f,0.f},{3.5f,0.f},{4.55f,7.7f},{4.36f,7.9f},{4.05f,7.7f},{3.98f,6.95f},{0.f,6.95f}};
        M.Lathe(Cup,Saucer,24,Ink::Bone);
        M.Lathe(Cup+FVector(0.,.59,0.),Bowl,24,Ink::Cream);
        M.Pipe(Cup+FVector(0.,7.59,0.),Cup+FVector(0.,7.7,0.),3.96,Ink::Brown,.7f,24);
        for (int32 K=0;K<9;++K)
        {
            auto Arc = [Cup](double Step)
            {
                const double A = Step*UE_DOUBLE_PI/9.;
                return Cup+FVector(3.76+2.98*FMath::Sin(A),4.61+2.24*FMath::Cos(A),0.);
            };
            M.Pipe(Arc(K),Arc(K+1),.56,Ink::Cream,1.f,7);
        }
        for (int32 I=0;I<3;++I)
        {
            M.Origin={Tea+3.-I*1.7,Floor+54.89+.87*I,Mid+32.+I};
            M.Yaw=-80.-I*7.;
            M.Box({0.,.41,0.},{10.5,.41,14.},Ink::Bone);
            M.Box({-10.43,.445,0.},{.14,.43,14.},I?Ink::Teal:Ink::Coral);
            const FIntRect Paper = PalmShopArt::Cell(EPalmPic::Travel,I+1);
            const float Edge=1.f/PalmShopArt::Side;
            const FVector2f A((Paper.Min.X+.5f)*Edge,(Paper.Min.Y+.5f)*Edge);
            const FVector2f B((Paper.Max.X-.5f)*Edge,(Paper.Max.Y-.5f)*Edge);
            M.Quad({-10.32,.866,-14.},{10.47,.866,-14.},{10.47,.866,14.},{-10.32,.866,14.},A,B,FPalmModel::Solid);
        }
    }

    void Install(AActor& Holder, const FTransform& Frame, TConstArrayView<UMaterialInterface*> Skins)
    {
        if (!Chair.IsValid() || !Table.IsValid()) return;
        const auto Seat = Chair.Get(), Desk = Table.Get();
        if (!Seat || !Desk)
        {
            UE_LOG(LogTemp,Display,TEXT("PALM_LOUNGE empty seat=%d table=%d"),int32(Seat.IsValid()),int32(Desk.IsValid()));
            return;
        }
        // The seat, armrests and sloping headrest get their own heights.
        // Do not create a chest-high invisible box over the sitter's knees.
        // Marina uses the shortened post and flatter seat pan from pier.py.
        TArray<FBox> SeatParts{
            FBox(FVector{-37.,-35.,0.},FVector{33.,35.,6.}), FBox(FVector{-14.,-11.,5.},FVector{7.,11.,31.}),
            FBox(FVector{-17.,-34.,29.},FVector{50.,34.,44.}), FBox(FVector{-37.,-36.,47.6},FVector{-14.,36.,75.6}),
            FBox(FVector{-52.,-34.,72.6},FVector{-28.,34.,94.6}), FBox(FVector{-62.,-30.,93.6},FVector{-42.,30.,109.6})};
        TArray<FBox> Wood{FBox(FVector{-32.,-89.,52.4},FVector{32.,89.,54.89})};
        Wood.Add(FBox::BuildAABB({0.,0.,10.5},{2.9,81.,1.6}));
        for (double Side : {-1.,1.})
        {
            // Joinery from the underside of the real wood mesh. A ray
            // through empty space below the top can still reach the wall.
            Wood.Add(FBox::BuildAABB({25.6*Side,0.,46.6},{1.6,80.,5.8}));
            Wood.Add(FBox::BuildAABB({0.,82.5*Side,46.6},{23.,1.65,5.8}));
            Wood.Add(FBox::BuildAABB({0.,82.5*Side,11.1},{23.,2.6,4.2}));
            SeatParts.Add(FBox::BuildAABB({6.,43.*Side,56.},{28.,6.1,7.9}));
            for (double End : {-1.,1.})
                Wood.Add(FBox::BuildAABB({25.*Side,82.*End,26.2},{3.45,4.,26.2}));
        }
        UStaticMesh* A=Seat->Make(&Holder,SeatParts);
        UStaticMesh* B=Desk->Make(&Holder,Wood);
        if (!A || !B) return;
        // The two seats reuse one mesh and one set of mip chains. Both look
        // towards the same table. The deep end stays short of the line at -313.
        int32 Count=0;
        auto Item=[&](UStaticMesh* Shape,double R,double D,double Angle)
        {
            const FTransform Pose(FRotator(0.,Angle,0.),Local(R,Floor,D));
            if (auto* Part=Place(Holder,Shape,Pose*Frame,true,3420.f))
            {
                Part->CanCharacterStepUpOn=ECB_No;
                Part->ComponentTags.Add(FName(TEXT("PalmLounge")));
                if (Shape==A) Part->ComponentTags.Add(FName(TEXT("PalmLoungeSeat")));
                ++Count;
            }
        };
        Item(A,600.,-103.,97.);
        Item(A,600.,-229.,83.);
        Item(B,Tea,Mid,90.);
        FPalmModel Detail;
        Dressing(Detail);
        const auto Art=FPalmCast::Of(Detail);
        const auto* Installed=Place(Holder,Art.Mesh(&Holder,Skins),Frame,false,2830.f);
        // Move the hotspot off the centre print. Let the legs and chair bases
        // shadow the floor at night, without turning on shadows for every lane.
        Lamp(Holder,Frame,Local(550.,284.,-166.),Local(600.,95.,-167.),
            FLinearColor(1.f,.73f,.51f),26.f,402.f,true);
        UE_LOG(LogTemp,Display,TEXT("PALM_LOUNGE installed=%d art=%d chair=%d table=%d details=%d maps=6 mip=11 floor=%.2f"),
            Count,int32(Installed!=nullptr),Seat->Geometry.Tris,Desk->Geometry.Tris,Art.Tris,Frame.GetLocation().Z+Floor);
    }
};
}
