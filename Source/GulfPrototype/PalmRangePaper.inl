// A single in-world print and a reusable torn edge mesh shared across the
// three lanes. Deliberately no decal projector: a tear belongs to one sheet.
namespace TideShop
{
constexpr double PaperFace = 3.62;
constexpr double HangerHeight = 77.;
constexpr double Dock = -805.;

UStaticMesh* PrintSheet(AActor& Holder)
{
    constexpr int32 N=1024;
    const FColor Stock(217,208,186), Charcoal(38,41,39), Orange(192,61,32);
    TArray<FColor> Fibres;
    Fibres.SetNumUninitialized(N*N);
    FRandomStream Grain(3965);
    for (int32 Y=0; Y<N; ++Y)
    {
        const double U=(.5-(Y+.5)/N)*94.;
        const double B=FMath::Abs(U);
        const int32 Roller=Grain.RandRange(-3,3);
        for (int32 X=0; X<N; ++X)
        {
            const double R=((X+.5)/N-.5)*82.;
            const double A=FMath::Abs(R);
            const double Dist=FMath::Sqrt(A*A+B*B);
            const bool Dark=Dist<22.;
            FColor Dot=Dist<8.?Orange:Dark?Charcoal:Stock;
            if (Dist<1.26) Dot=Stock;
            for (double Ring : {8.,15.,22.,29.,36.})
                if (FMath::Abs(Dist-Ring)<(Ring==36.? .37 : .215))
                    Dot=Ring<22.?Stock:Charcoal;
            if (Dist>36.65 && Dist<39. && (A<.24 || B<.24)) Dot=Charcoal;
            if (Dist<36. && FMath::Abs(A-B)<.16 && Dist>33.) Dot=Charcoal;
            // Print registration marks, two crop rules and the form footer.
            if (A>35. && B>40. && ((A<39. && FMath::Abs(B-44.)<.22)
                || (B<45. && FMath::Abs(A-38.)<.21))) Dot=Charcoal;
            if (A<29. && FMath::Abs(B-39.5)<.16) Dot=Charcoal;
            if (U>41. && U<44. && A>14. && A<28. && FMath::Frac(A*.46)<.61)
                Dot=Orange;
            if (U<-41. && U>-44. && R>9. && R<29. && ((X*71)%31)<14) Dot=Charcoal;
            if (U<-41. && U>-44. && R<-21. && R>-29.) Dot=Orange;
            const double Fold=U+.016*R+.1*FMath::Sin(.2*R);
            // The edge is worn where it sits in the clip. A narrow paper
            // fold catches the light, with small ripples towards the edges.
            const double Crease=R-.038*U+.29*FMath::Sin(.23*U);
            const double Edge=FMath::Max(0.,FMath::Max(A-36.,B-42.));
            const double Lip=FMath::Max(0.,1.-FMath::Abs(A-32.)*.21)*FMath::Max(0.,U-40.);
            const int32 V=Roller+Grain.RandRange(-9,9)-int32(Edge*2.7+Lip*6.)
                + (FMath::Abs(Fold)<.43 ? (Fold<0. ? -12 : 8) : 0)
                + (FMath::Abs(Crease)<.53 ? (Crease<0. ? 6 : -9) : 0)
                + int32(Edge*.98*FMath::Sin(.49*R+.29*U));
            auto Dye=[V](int32 Value){return uint8(FMath::Clamp(Value+V,0,255));};
            Fibres[Y*N+X]=FColor(Dye(Dot.R),Dye(Dot.G),Dye(Dot.B));
        }
    }
    // Use the very same stroke alphabet as the lettering at the door.
    auto Label=[&](const TCHAR* Text,double R,double U,double H,FColor Dye)
    {
        const double Step=H/9.;
        const double Start=R-.5*(FCString::Strlen(Text)*9.-3.)*Step;
        for (int32 I=0; Text[I]; ++I)
        {
            FVector2D A=FVector2D::ZeroVector;
            bool bInk=false;
            for (const char* Path=TideNeon::Path(Text[I]); *Path;)
            {
                if (*Path==' ') { ++Path; bInk=false; continue; }
                if (!Path[1] || Path[1]==' ') break;
                const FVector2D B(Start+(9.*I+(Path[0]-'0'))*Step,U-H*.5+(Path[1]-'0')*Step);
                if (bInk)
                {
                    const int32 Count=FMath::CeilToInt((B-A).Size()*13.)+1;
                    for (int32 J=0; J<=Count; ++J)
                    {
                        const FVector2D V=A+(B-A)*(double(J)/Count);
                        const int32 X=int32(N*(.5+V.X/82.)), Y=int32(N*(.5-V.Y/94.));
                        for (int32 K=-1; K<3; ++K)
                            for (int32 L=-1; L<3; ++L)
                                if (X+K>=0 && X+K<N && Y+L>=0 && Y+L<N)
                                    Fibres[(Y+L)*N+X+K]=Dye;
                    }
                }
                A=B;
                bInk=true;
                Path+=2;
            }
        }
    };
    Label(TEXT("PALM  PIER"),0.,42.7,2.4,Charcoal);
    Label(TEXT("SERIES  036"),-6.,-42.4,1.98,Charcoal);
    for (double Sign : {-1.,1.})
    {
        for (double Band : {5.,11.5,18.5,25.5,32.5})
        {
            const int32 Score=FPalmRangeFeed::Points(Band);
            const FString Points=FString::FromInt(Score);
            const FColor Dye=Band<22.? Stock : Charcoal;
            Label(*Points,Sign*Band,0.,2.64,Dye);
            if (Score<10) Label(*Points,0.,Sign*Band,2.64,Dye);
        }
    }
    UTexture2D* Print=PalmRangeSurface::Texture(MoveTemp(Fibres),N,N,PalmPicture::EUse::Colour);
    auto* StockMat=PalmRangeSurface::Skin(&Holder,Print);
    if (!StockMat) return nullptr;
    FPalmModel Sheet;
    Sheet.bInside=false;
    Sheet.Quad({-41.,47.,PaperFace},{41.,47.,PaperFace},{41.,-47.,PaperFace},{-41.,-47.,PaperFace},
        FVector2f(0.f,0.f),FVector2f(1.f,1.f),FPalmModel::Solid);
    TArray<UMaterialInterface*> Surface{StockMat};
    return FPalmCast::Of(Sheet).Mesh(&Holder,Surface);
}

UStaticMesh* Backing(AActor& Holder,TConstArrayView<UMaterialInterface*> Skins)
{
    FPalmModel Board;
    Board.bInside=false;
    Board.Box({0,0,1.66},{43.,49.,1.52},Ink::Walnut,.7f);
    Board.Box({0,0,3.29},{42.64,48.57,.13},Ink::Tan,.82f);
    Board.Box({0.,52.,1.},{46.,1.64,2.41},Ink::Slate,.91f);
    Board.Box({0.,52.72,3.46},{45.58,.22,.14},Ink::Steel,.89f);
    Board.Pipe({-10.,HangerHeight,0.},{10.,HangerHeight,0.},1.5,Ink::Steel,.82f,8);
    for (double Side : {-1.,1.})
    {
        const double R=Side*32.;
        Board.Pipe({Side*8.,HangerHeight,0.},{R,52.,1.},1.12,Ink::Slate,.91f,7);
        Board.Box({R,49.,1.62},{3.,3.56,2.84},Ink::Black,.97f);
        Board.Box({R,45.91,4.14},{2.76,1.74,.66},Ink::Coal);
        Board.Box({R,46.32,4.94},{2.63,.46,.21},Ink::Orange);
        Board.Blob({R,49.18,4.73},{.79,.79,.42},7,4,Ink::Steel);
        for (double H : {-45.,45.})
            Board.Box({Side*39.62,H,3.77},{.72,.11,.12},Ink::Slate);
    }
    return FPalmCast::Of(Board).Mesh(&Holder,Skins,{FBox::BuildAABB(FVector(1,0,0),FVector(2.66,43.,49.))});
}

UStaticMesh* Trolley(AActor& Holder,TConstArrayView<UMaterialInterface*> Skins)
{
    FPalmModel Bogie;
    Bogie.bInside=false;
    Bogie.Box({0.,84.,0.},{7.7,3.8,11.},Ink::Coal);
    Bogie.Box({0.,84.,11.52},{6.71,2.83,.63},Ink::Amber,.74f);
    for (double S : {-1.,1.})
    {
        Bogie.Box({S*5.5,79.4,0.},{1.4,3.,2.83},Ink::Slate);
        for (double D : {-6.,6.})
            Bogie.Pipe({S*6.,88.,D},{S*9.,88.,D},2.76,Ink::Steel,.88f,9);
    }
    return FPalmCast::Of(Bogie).Mesh(&Holder,Skins);
}

UStaticMesh* Tear(AActor& Holder,TConstArrayView<UMaterialInterface*> Skins)
{
    FPalmModel Chip;
    Chip.bInside=false;
    constexpr int32 Frays=23;
    FVector Fold[Frays],Inside[Frays],Lip[Frays];
    FRandomStream Ragged(675);
    for (int32 I=0; I<Frays; ++I)
    {
        const double Angle=-I*UE_DOUBLE_TWO_PI/Frays;
        const FVector Axis(FMath::Cos(Angle),FMath::Sin(Angle),0.);
        // A punched core, a raised fibre lip and occasional longer splits.
        // Keep a continuous light edge over the very dark printed rings.
        const float Radius=Ragged.FRandRange(.65f,.87f);
        Inside[I]=Axis*Radius+FVector(0.,0.,.08);
        Lip[I]=Axis*(Radius+Ragged.FRandRange(.23f,.42f))+FVector(0.,0.,Ragged.FRandRange(.17f,.32f));
        const double Fray=I%5==1 ? 1.94 : Ragged.FRandRange(1.29f,1.49f);
        Fold[I]=Axis*Fray+FVector(0.,0.,Ragged.FRandRange(.01f,.065f));
    }
    for (int32 I=0; I<Frays; ++I)
    {
        const int32 J=(I+1)%Frays;
        Chip.Tri(FVector::ZeroVector,Inside[I],Inside[J],Ink::Black,.4f);
        Chip.Quad(Inside[I],Lip[I],Lip[J],Inside[J],Ink::Cream,I%3?1.19f:.87f);
        Chip.Quad(Lip[I],Fold[I],Fold[J],Lip[J],I%5?Ink::Bone:Ink::Tan,I%3?.92f:.62f);
    }
    return FPalmCast::Of(Chip).Mesh(&Holder,Skins);
}

UInstancedStaticMeshComponent* Perforations(AActor& Holder,UStaticMeshComponent& Sheet,UStaticMesh* Shape)
{
    if (!Shape) return nullptr;
    auto* Parts=NewObject<UInstancedStaticMeshComponent>(&Holder,NAME_None,RF_Transient);
    Holder.AddInstanceComponent(Parts);
    Parts->SetMobility(EComponentMobility::Movable);
    Parts->SetupAttachment(&Sheet);
    Parts->SetStaticMesh(Shape);
    Parts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Parts->SetGenerateOverlapEvents(false);
    Parts->SetCanEverAffectNavigation(false);
    Parts->SetCastShadow(false);
    Parts->SetReceivesDecals(false);
    Parts->SetVisibleInRayTracing(false);
    Parts->SetCachedMaxDrawDistance(2350.f);
    Parts->RegisterComponent();
    return Parts;
}
}
