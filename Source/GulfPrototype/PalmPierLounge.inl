// A waiting area in the two metres between the sea-facing picture window
// and the beginning of the firing line. Poses are relative to the same
// ground sample and timber frame as the storefront.
#include "Components/DecalComponent.h"
#include "HAL/IConsoleManager.h"

namespace TideShop
{
static TAutoConsoleVariable<int32> CVarPierDress(TEXT("palm.PierDress"),1,
    TEXT("0: flat paint around the two seats of the pier shop (as before). 1: slatted timber, boards, plaster, a glossy floor, a rug, curtains and plants. Read once, when the shop is built. The switch -NoPierDress does the same as 0"));
static TAutoConsoleVariable<int32> CVarPierLampIn(TEXT("palm.PierDress.LampIn"),1,
    TEXT("1: the light of the standing lamp beside the seats leans into the room and ends inside the wall. 0: it goes through the wall (as before). Only with palm.PierDress; read once, when the shop is built."));

// What Tools/Interiors/lounge.py lays around the seats. All of it stands
// against a wall or lies flat, and none of it stops a body or a bullet.
struct FPierDress
{
    enum EPiece : int32 { Wood, Panel, Plaster, Floor, Rug, Linen, Leaves, Fern, Extinguisher, Camera, Pieces };
    TFuture<TSharedPtr<PalmFurniture::FKit>> Kits[Pieces];
    TSharedPtr<PalmFurniture::FKit> Ready[Pieces];
    double Begun = 0.;

    void Begin()
    {
        if (CVarPierDress.GetValueOnGameThread()==0 || FParse::Param(FCommandLine::Get(),TEXT("NoPierDress"))) return;
        Begun=FPlatformTime::Seconds();
        const TCHAR* const Names[]={TEXT("LoungeWood"),TEXT("LoungePanel"),TEXT("LoungePlaster"),TEXT("LoungeFloor"),TEXT("LoungeRug"),
            TEXT("LoungeLinen"),TEXT("LoungeLeaves"),TEXT("LoungeFern"),TEXT("LoungeExtinguisher"),TEXT("LoungeCamera")};
        static_assert(UE_ARRAY_COUNT(Names)==Pieces);
        for (int32 I=0;I<Pieces;++I) Kits[I]=PalmFurniture::Start(Names[I]);
    }
    void Wait()
    {
        for (int32 I=0;I<Pieces;++I) if (Kits[I].IsValid()) Ready[I]=Kits[I].Get();
    }
    bool Has(EPiece Piece) const { return Ready[Piece].IsValid(); }

    // Books and the standing lamp. Same frame as the shop fittings.
    static void Small(FPalmModel& M,bool bShelf)
    {
        M.bInside=false;
        const Ink Cloth[]={Ink::Wine,Ink::Navy,Ink::Bone,Ink::Forest,Ink::Tan,Ink::Navy,Ink::Brick,Ink::Slate,Ink::Bone,Ink::Wine,Ink::Olive,Ink::Navy};
        double R=454.;
        for (int32 I=0;bShelf && I<UE_ARRAY_COUNT(Cloth);++I)
        {
            const double W=1.35+.27*((I*5)%4), H=9.6+.7*((I*7)%5), D=7.3+.45*((I*3)%4);
            R+=W;
            M.Box({R,25.1+H,-39.6},{W,H,D},Cloth[I]);
            M.Box({R,25.1+H*1.68,-39.6-D},{W*.86,.5,.12},Ink::Gold);
            R+=W+.1;
        }
        M.Origin={497.,0.,-39.8};
        const Ink Cover[]={Ink::Navy,Ink::Coral,Ink::Bone};
        for (int32 I=0;bShelf && I<3;++I)
        {
            M.Yaw=-7.+I*9.;
            M.Box({0.,65.9+I*1.9,0.},{11.-I*.8,.93,7.8-I*.4},Cover[I]);
            M.Box({.25,65.9+I*1.9,-.3},{10.9-I*.8,.68,7.75-I*.4},Ink::Cream);
        }
        M.Origin=FVector::ZeroVector; M.Yaw=0.;
        const FVector Foot(669.,.45,-290.);
        const FVector2f Base[]={{0.f,0.f},{11.5f,0.f},{11.9f,.7f},{11.5f,1.5f},{4.f,2.2f},{1.4f,4.2f},{0.f,4.2f}};
        M.Lathe(Foot,Base,32,Ink::Brass,1.f,.7f);
        M.Pipe(Foot+FVector(0.,3.,0.),Foot+FVector(0.,150.,0.),.85,Ink::Brass,1.f,12);
        M.Pipe(Foot+FVector(0.,137.,0.),Foot+FVector(0.,141.,0.),2.1,Ink::Brass,1.f,14);
        const FVector2f Shade[]={{16.8f,133.f},{15.4f,143.f},{13.9f,154.f}};
        M.Lathe(Foot,Shade,36,Ink::Warm,.74f,0.f,FPalmModel::Lamp);
        const FVector2f Low[]={{16.7f,132.3f},{17.1f,132.4f},{17.1f,133.6f},{16.7f,133.7f}};
        const FVector2f High[]={{13.8f,153.4f},{14.2f,153.5f},{14.2f,154.7f},{13.7f,154.8f}};
        M.Lathe(Foot,Low,36,Ink::Brass);
        M.Lathe(Foot,High,36,Ink::Brass);
        // Curtain rails with turned ends, in front of the window band.
        for (const double C : {324.,657.5})
        {
            M.Pipe({C-33.,321.5,-34.4},{C+(C>400.?30.:33.),321.5,-34.4},1.1,Ink::Brass,1.f,12);
            M.Blob({C-34.,321.5,-34.4},{2.,2.,2.},12,7,Ink::Brass,1.f,.6f);
        }
    }

    void Install(AActor& Holder,const FTransform& Frame,TConstArrayView<UMaterialInterface*> Skins,TConstArrayView<FTransform> Stands)
    {
        if (Begun<=0.) return;
        int32 Count=0, Tris=0;
        auto Put=[&](EPiece Piece,const FTransform& Pose,bool bShadow,float Range)->UStaticMeshComponent*
        {
            if (!Has(Piece)) return nullptr;
            static_assert(Pieces<=32);
            UStaticMesh*& Shape=Shapes[Piece];
            if (!Shape) Shape=Ready[Piece]->Make(&Holder,{});
            auto* Part=Place(Holder,Shape,Pose*Frame,false,Range);
            if (!Part) return nullptr;
            Part->SetCastShadow(bShadow);
            Part->ComponentTags.Add(FName(TEXT("PalmPierDress")));
            ++Count;
            Tris+=Ready[Piece]->Geometry.Tris;
            return Part;
        };
        Put(Wood,FTransform::Identity,true,3420.f);
        Put(Panel,FTransform::Identity,false,3420.f);
        Put(Plaster,FTransform::Identity,false,3420.f);
        auto* const Slab=Put(Floor,FTransform::Identity,false,4400.f);
        auto* const Pile=Put(Rug,FTransform::Identity,false,3420.f);
        Put(Linen,FTransform::Identity,true,3420.f);
        if (Has(Plaster)) Put(Leaves,FTransform::Identity,true,2830.f);          // it grows out of the pot, which is with the plaster
        // One small plant twice, turned, fills the pot on the console.
        for (int32 I=0;I<2 && Has(Wood) && Has(Plaster);++I)
            Put(Fern,FTransform(FRotator(0.,I*128.+20.,0.),Local(527.,76.6-I*.7,-39.6),FVector(I?1.02:1.26)),false,1500.f);
        Put(Extinguisher,FTransform(FRotator(0.,180.,0.),Local(62.,.45,-46.)),false,1900.f);
        // Hung from the ceiling by its own bracket, upside down.
        Put(Camera,FTransform(FRotator(0.,135.,180.),Local(652.,327.2,-84.)),false,1900.f);
        FPalmModel Detail;
        Small(Detail,Has(Wood));
        const auto Cast=FPalmCast::Of(Detail);
        if (Place(Holder,Cast.Mesh(&Holder,Skins),Frame,false,2830.f)) { ++Count; Tris+=Cast.Tris; }
        // The standing lamp only warms the corner. No shadow of its own, and the wall is a hand's breadth away, so it leans away from that.
        if (CVarPierLampIn.GetValueOnGameThread()!=0)
            Lamp(Holder,Frame,Local(669.,132.,-290.),Local(579.,0.,-281.),FLinearColor(1.f,.70f,.44f),12.4f,231.f,false,45.f,60.f);
        else
            Lamp(Holder,Frame,Local(669.,132.,-290.),Local(640.,0.,-272.),FLinearColor(1.f,.70f,.44f),13.f,236.f);

        // Soft darkness where things meet the floor, with the patch of the cars.
        int32 Soft=0;
        UMaterialInterface* const Paint=(Slab || Pile) && FPackageName::DoesPackageExist(TEXT("/Game/PalmDetail/M_PalmContact"))
            ? LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PalmDetail/M_PalmContact.M_PalmContact")) : nullptr;
        if (Paint)
        {
            if (Slab) Slab->SetReceivesDecals(true);
            if (Pile) Pile->SetReceivesDecals(true);
            auto Under=[&](const FTransform& Stand,double Long,double Wide,double Along,double Across,double Deep)
            {
                auto* Skin=UMaterialInstanceDynamic::Create(Paint,&Holder);
                auto* Patch=NewObject<UDecalComponent>(&Holder,NAME_None,RF_Transient);
                if (!Skin || !Patch) return;
                const auto Say=[Skin](const TCHAR* Name,double Value) { Skin->SetScalarParameterValue(Name,float(Value)); };
                Say(TEXT("Car"),1.); Say(TEXT("Deep"),Deep);
                Say(TEXT("EdgeAlong"),Along); Say(TEXT("EdgeAcross"),Across);
                Say(TEXT("TyreAlong"),0.); Say(TEXT("TyreAcross"),0.);
                Say(TEXT("TyreLong"),.3); Say(TEXT("TyreWide"),.3);
                Holder.AddInstanceComponent(Patch);
                Patch->SetMobility(EComponentMobility::Movable);
                Patch->SetupAttachment(Holder.GetRootComponent());
                Patch->DecalSize=FVector(5.,100.,100.);
                Patch->SortOrder=2;
                Patch->SetDecalMaterial(Skin);
                const FTransform Flat(FRotationMatrix::MakeFromXY(-FVector::UpVector,FVector::ForwardVector).ToQuat(),FVector::ZeroVector,FVector(1.,Long/100.,Wide/100.));
                Patch->SetRelativeTransform((Flat*Stand*Frame).GetRelativeTransform(Holder.GetActorTransform()));
                Patch->RegisterComponent();
                ++Soft;
            };
            for (int32 I=0;I<Stands.Num();++I)
                if (I<2) Under(Stands[I],62.,58.,.42,.42,.62);
                else Under(Stands[I],46.,102.,.5,.7,.42);
            if (Has(Wood)) Under(FTransform(Local(496.,.5,-38.)),22.,60.,.4,.74,.6);
            if (Has(Plaster)) Under(FTransform(Local(669.5,.5,-53.)),24.,24.,.42,.42,.72);
            Under(FTransform(Local(669.,.5,-290.)),19.,19.,.4,.4,.55);
            Under(FTransform(Local(687.,.5,-165.)),140.,17.,.93,.1,.5);
            Under(FTransform(Local(349.,.5,-26.)),17.,325.,.1,.96,.5);
        }
        UE_LOG(LogTemp,Display,TEXT("PALM_PIER_DRESS pieces=%d of 12 tris=%d contacts=%d wood=%d floor=%d rug=%d ms=%.0f"),
            Count,Tris,Soft,int32(Has(Wood)),int32(Has(Floor)),int32(Has(Rug)),(FPlatformTime::Seconds()-Begun)*1000.);
    }

private:
    UStaticMesh* Shapes[Pieces]{};     // held by the parts that show them
};

struct FLounge
{
    static constexpr double Tea = 410., Mid = -144.;
    static constexpr double Floor = .22;
    TFuture<TSharedPtr<PalmFurniture::FKit>> Chair, Table;
    FPierDress Dress;

    void Begin()
    {
        if (FParse::Param(FCommandLine::Get(),TEXT("NoPierLounge"))) return;
        Chair = PalmFurniture::Start(TEXT("Marina"));
        Table = PalmFurniture::Start(TEXT("Inlet"));
        Dress.Begin();
    }

    static void Dressing(FPalmModel& M, bool bSlats)
    {
        M.bInside = false;
        M.Origin={686.,0.,-166.};
        M.Yaw=-90.;
        // Timber reveal. Each paper print is recessed under the brass edge.
        // With the slats before it, the board is only the dark between them.
        if (bSlats) M.Box({0.,175.,-1.},{130.,71.,1.6},Ink::Coal,.6f);
        else M.Box({0.,183.,0.},{130.,62.,1.65},Ink::Teal,.72f);
        if (!bSlats)
        for (double H : {122.,244.})
            M.Box({0.,H,2.1},{130.,.75,1.2},Ink::Brass);
        for (double X : {-129.,129.})
            if (!bSlats) M.Box({X,183.,2.2},{.75,60.5,1.2},Ink::Brass);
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
        // Open the window end of the aisle. Angle the outer seat toward
        // the centre of the table. The narrow upholstery variant is 6%
        // slimmer across the arms, with unchanged pan height and depth.
        // Apply the same transform to the mesh, collision and contact shadow.
        int32 Count=0;
        TArray<FTransform> Stands;
        auto Item=[&](UStaticMesh* Shape,double R,double D,double Angle)
        {
            const FVector Scale = Shape==A ? FVector(1.,.94,1.) : FVector::OneVector;
            const FTransform Pose(FRotator(0.,Angle,0.),Local(R,Floor,D),Scale);
            Stands.Add(Pose);
            if (auto* Part=Place(Holder,Shape,Pose*Frame,true,3420.f))
            {
                Part->CanCharacterStepUpOn=ECB_No;
                Part->ComponentTags.Add(FName(TEXT("PalmLounge")));
                if (Shape==A) Part->ComponentTags.Add(FName(TEXT("PalmLoungeSeat")));
                ++Count;
            }
        };
        Item(A,582.,-159.,64.);
        Item(A,589.,-261.,87.);
        Item(B,Tea,Mid,90.);
        FPalmModel Detail;
        Dress.Wait();
        Dressing(Detail,Dress.Has(FPierDress::Wood));
        const auto Art=FPalmCast::Of(Detail);
        const auto* Installed=Place(Holder,Art.Mesh(&Holder,Skins),Frame,false,2830.f);
        // Move the hotspot off the centre print. Let the legs and chair bases
        // shadow the floor at night, without turning on shadows for every lane.
        Lamp(Holder,Frame,Local(550.,284.,-166.),Local(600.,95.,-167.),
            FLinearColor(1.f,.73f,.51f),26.f,402.f,true);
        Dress.Install(Holder,Frame,Skins,Stands);
        UE_LOG(LogTemp,Display,TEXT("PALM_LOUNGE installed=%d art=%d chair=%d table=%d details=%d maps=6 mip=11 floor=%.2f"),
            Count,int32(Installed!=nullptr),Seat->Geometry.Tris,Desk->Geometry.Tris,Art.Tris,Frame.GetLocation().Z+Floor);
    }
};
}
