// What lies on the shapes of the Calima: lacquer, glass, metal and rubber that differ, and the hardware of its tail.
// Included by PalmCalima.cpp inside its own unnamed namespace. The car's space: ahead +X, right +Y, up +Z, centimetres.

TAutoConsoleVariable<int32> CVarCoat(TEXT("palm.Calima.Coat"),1,
    TEXT("1: the Calima wears flakes under a clear lacquer. 0: its plain paint. Read when a car is made."));
TAutoConsoleVariable<int32> CVarGlass(TEXT("palm.Calima.Glass"),1,
    TEXT("1: one can see into the Calima and its panes mirror the street. 0: its dark glass. Read when a car is made."));
TAutoConsoleVariable<int32> CVarWheels(TEXT("palm.Calima.Wheels"),1,
    TEXT("1: lacquered spokes, bright edges, bare discs, red calipers and dull rubber. 0: as they were. Read when a car is made."));
TAutoConsoleVariable<int32> CVarTail(TEXT("palm.Calima.Tail"),1,
    TEXT("1: light blade, louvres, tail pipes, diffuser blades and name on the tail of the Calima. 0: a bare tail. Read when its files are."));

constexpr int32 Shell=11, Gloss=10, Pane=1, Pipe=22, Chrome=23, Blade=24;

UMaterialInterface* Cooked(const TCHAR* Name)
{
    return LoadObject<UMaterialInterface>(nullptr,*FString::Printf(TEXT("/Game/PalmDetail/%s.%s"),Name,Name),nullptr,LOAD_NoWarn|LOAD_Quiet);
}

/** Red the car from the left, green from above, blue front and tail beside each other, alpha from the right: 255 on a gap, 0 five centimetres beside it. */
void DrawGaps(PalmPicture::FSizes& Out)
{
    constexpr int32 W=1024, H=512;
    constexpr float Reach=5.f;
    struct FGap { int32 View; float A,B,C,D; };       // 0 flank (x,z), 1 above (x,y), 2 tail (y,z); both halves of the car
    static const FGap Gaps[]={
        {2,66.f,92.f,66.f,114.f}, {1,-222.f,66.f,-188.f,66.f},                   // the lid
        {2,62.5f,70.f,106.f,70.f}, {0,-226.f,70.f,-188.f,70.f},                   // the bumper up to the arch
    };
    TArray<FColor> Dots;
    Dots.Init(FColor(0,0,0,0),W*H);
    for (const FGap& G : Gaps)
        for (int32 Side=0; Side<2; ++Side)
        {
            const float Flip=Side ? -1.f : 1.f, StepX=(G.View==2 ? 400.f : 560.f)/W, StepY=200.f/H;
            const auto Place=[&](float A, float B)
            {
                return G.View==0 ? FVector2f(A+280.f,200.f-B) : G.View==1 ? FVector2f(A+280.f,B*Flip+100.f) : FVector2f(A*Flip+300.f,200.f-B);
            };
            const FVector2f From=Place(G.A,G.B), To=Place(G.C,G.D), Way=To-From;
            const int32 X0=FMath::Max(0,FMath::FloorToInt32((FMath::Min(From.X,To.X)-Reach)/StepX)), X1=FMath::Min(W-1,FMath::CeilToInt32((FMath::Max(From.X,To.X)+Reach)/StepX));
            const int32 Y0=FMath::Max(0,FMath::FloorToInt32((FMath::Min(From.Y,To.Y)-Reach)/StepY)), Y1=FMath::Min(H-1,FMath::CeilToInt32((FMath::Max(From.Y,To.Y)+Reach)/StepY));
            for (int32 Y=Y0; Y<=Y1; ++Y)
                for (int32 X=X0; X<=X1; ++X)
                {
                    const FVector2f At((X+.5f)*StepX,(Y+.5f)*StepY);
                    const float Off=FVector2f::Distance(At,From+Way*FMath::Clamp(((At-From)|Way)/Way.SizeSquared(),0.f,1.f));
                    if (Off>=Reach) continue;
                    FColor& Dot=Dots[Y*W+X];
                    uint8& Mine=G.View==1 ? Dot.G : G.View==2 ? Dot.B : Side ? Dot.A : Dot.R;
                    Mine=FMath::Max(Mine,uint8(255.f*(1.f-Off/Reach)+.5f));
                }
        }
    PalmPicture::Shrink(MoveTemp(Dots),W,H,PalmPicture::EUse::Data,Out);
}

/** Two kinds of clouds for dust in red and blue, specks in green. It repeats without a seam. */
void DrawDust(PalmPicture::FSizes& Out)
{
    constexpr int32 Size=256;
    const auto Speck=[](int32 X, int32 Y, uint32 Seed)
    {
        uint32 H=uint32(X)*374761393u+uint32(Y)*668265263u+Seed*2246822519u;
        H=(H^(H>>13))*1274126177u;
        return float((H^(H>>16))&0xffffffu)/16777216.f;
    };
    const auto Cloud=[&Speck](float U, float V, uint32 Seed)
    {
        float Sum=0.f, All=0.f, Share=.5f;
        for (int32 Octave=0, Cells=4; Octave<5; ++Octave, Cells*=2, Share*=.55f)
        {
            const float X=U*Cells, Y=V*Cells;
            const int32 A=FMath::FloorToInt32(X), B=FMath::FloorToInt32(Y);
            const float P=FMath::SmoothStep(0.f,1.f,X-A), Q=FMath::SmoothStep(0.f,1.f,Y-B);
            const auto At=[&](int32 I, int32 J) { return Speck(I%Cells,J%Cells,Seed+Octave); };
            Sum+=Share*FMath::Lerp(FMath::Lerp(At(A,B),At(A+1,B),P),FMath::Lerp(At(A,B+1),At(A+1,B+1),P),Q);
            All+=Share;
        }
        return FMath::Clamp((Sum/All-.5f)*1.9f+.5f,0.f,1.f);
    };
    TArray<FColor> Dots;
    Dots.Reserve(Size*Size);
    for (int32 Y=0; Y<Size; ++Y)
        for (int32 X=0; X<Size; ++X)
        {
            const float U=(X+.5f)/Size, V=(Y+.5f)/Size;
            Dots.Emplace(uint8(255.f*Cloud(U,V,1)),uint8(255.f*Speck(X,Y,77)),uint8(255.f*Cloud(U,V,31)),255);
        }
    PalmPicture::Shrink(MoveTemp(Dots),Size,Size,PalmPicture::EUse::Data,Out);
}

struct FLacquer
{
    FLinearColor Colour;
    float Metal, Clear, Flake, Low, High, Dust;
    bool bGaps;
    // With palm.CarSurface: more metal under a harder lacquer. Peel: how uneven that is. Sun: a breath of it, so that the lacquer is not equally smooth all over; more would bleach the roof.
    struct FFiner { FLinearColor Colour; float Metal, Clear, Flake, Low, High, Peel, Sun; } Finer;
};
// The orange of the plain paint, once: the material makes it deeper where the car turns away.
// The finer one has a rough metal under the lacquer on purpose. The engine lets a lacquer swallow the colour of the metal below, the more the smoother and the purer that is:
// .80 over .32 to .50 took a sixth of the light from the side in the shade at dusk and in rain, and nearly a third from the side in the low sun.
const FLacquer Copper={{.74f,.084f,.014f,0.f},.50f,.045f,.9f,.26f,.46f,.07f,true, {{.80f,.084f,.0105f,0.f},.72f,.034f,1.4f,.42f,.62f,.55f,.10f}};
const FLacquer Black={{.012f,.0125f,.015f,0.f},.45f,.06f,.5f,.24f,.42f,.07f,false, {{.0095f,.010f,.0125f,0.f},.40f,.034f,.8f,.28f,.46f,.4f,.08f}};
const FLacquer Spoke={{.155f,.16f,.175f,0.f},.92f,.09f,.25f,.24f,.36f,0.f,false, {{.150f,.155f,.172f,0.f},.95f,.07f,.5f,.27f,.42f,.3f,0.f}};
const FLacquer Caliper={{.56f,.012f,.008f,0.f},.08f,.06f,0.f,.3f,.5f,0.f,false, {{.54f,.011f,.008f,0.f},.08f,.05f,0.f,.3f,.5f,.5f,0.f}};

UMaterialInstanceDynamic* Spray(UMaterialInterface* Paint, UObject* Owner, const FLacquer& F, const FVector& At, UTexture2D* Dust, UTexture2D* Gaps)
{
    // The material goes by the place on the car. It needs neither UVs nor vertex colours, only the pivot of the piece.
    auto* Coat=UMaterialInstanceDynamic::Create(Paint,Owner);
    if (!Coat) return nullptr;
    const bool bBody=F.Dust>0.f;
    Coat->SetVectorParameterValue(TEXT("Car Paint Color"),F.Colour);
    Coat->SetScalarParameterValue(TEXT("Car Paint Metallic"),F.Metal);
    Coat->SetScalarParameterValue(TEXT("Clear Coat Top Roughness"),F.Clear);
    Coat->SetScalarParameterValue(TEXT("Bottom Roughness_01"),F.Low);
    Coat->SetScalarParameterValue(TEXT("Bottom Roughness_02"),F.High);
    Coat->SetScalarParameterValue(TEXT("Final Flake Brightness"),F.Flake);
    Coat->SetScalarParameterValue(TEXT("Orange Peel Strength"),.12f);
    Coat->SetScalarParameterValue(TEXT("Show Decal"),0.f);
    Coat->SetScalarParameterValue(TEXT("Seam Dark"),F.bGaps ? 1.f : 0.f);
    Coat->SetVectorParameterValue(TEXT("Piece"),bBody ? FLinearColor(At.X,At.Y,At.Z,.37f) : FLinearColor(0.f,0.f,0.f,.37f));
    Coat->SetVectorParameterValue(TEXT("Shape"),bBody ? FLinearColor(91.f,132.9f,-165.5f,0.f) : FLinearColor(1.e4f,1.e4f,1.e4f,0.f));
    Coat->SetVectorParameterValue(TEXT("Wear"),FLinearColor(F.Dust,0.f,0.f,0.f));
    if (F.bGaps)
    {
        // The dark sill and the thin line over it that the plain paint has in its picture.
        Coat->SetVectorParameterValue(TEXT("Band"),FLinearColor(1.f,-50.f,23.2f,0.f));
        Coat->SetVectorParameterValue(TEXT("Band Color"),FLinearColor(.011f,.0112f,.013f,0.f));
        if (Gaps) Coat->SetTextureParameterValue(TEXT("Seams"),Gaps);
    }
    if (Dust) Coat->SetTextureParameterValue(TEXT("Noise"),Dust);
    FPalmCarSurface(Coat).Colour(TEXT("Car Paint Color"),F.Finer.Colour).Number(TEXT("Car Paint Metallic"),F.Finer.Metal).Number(TEXT("Clear Coat Top Roughness"),F.Finer.Clear)
        .Number(TEXT("Bottom Roughness_01"),F.Finer.Low).Number(TEXT("Bottom Roughness_02"),F.Finer.High).Number(TEXT("Final Flake Brightness"),F.Finer.Flake)
        .Number(TEXT("Orange Peel Strength"),F.Finer.Peel).Colour(TEXT("Wear"),FLinearColor(F.Dust,F.Finer.Sun,0.f,0.f),2);
    return Coat;
}

UMaterialInstanceDynamic* Glaze(UMaterialInterface* Clear, UObject* Owner, float Door)
{
    auto* Glass=UMaterialInstanceDynamic::Create(Clear,Owner);
    if (!Glass) return nullptr;
    Glass->SetScalarParameterValue(TEXT("Clear"),Door==0.f ? .20f : .26f);
    Glass->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.010f,.014f,.014f,1.f));
    Glass->SetScalarParameterValue(TEXT("Door"),Door);
    // The windscreen stays clear, the doors are tinted: behind darker glass the mirror of the street stands out, the more the flatter one looks at it.
    // Not darker than this: one looks through two panes at once, and seats and wheel have to stay in sight after sunset.
    FPalmCarSurface(Glass).Number(TEXT("Clear"),Door==0.f ? .24f : .36f).Colour(TEXT("Tint"),FLinearColor(.0045f,.0125f,.0110f,1.f));
    return Glass;
}

/** Rain and daylight for whatever of the car is lacquered or glazed, also where only one of the two is new. Writes when something has changed. */
void Weather(UStaticMeshComponent* Body)
{
    const UWorld* World=Body->GetWorld();
    static const FName Paint(TEXT("M_PalmCarPaint")), Clear(TEXT("M_PalmGlazing")), Wear(TEXT("Wear")), Rain(TEXT("Wet"));
    if (!World) return;
    const FPalmCityState& City=PalmCity::Now(World);
    const auto Step=[](float V) { return FMath::RoundToFloat(FMath::Clamp(V,0.f,1.f)*16.f)/16.f; };
    const float Wet=Step(FMath::Max(City.Rain*1.4f,City.Wet*.8f)), Sky=1.f-Step(City.Darkness);
    PalmCabin::Soak(City.Wet);          // the same number that M_PalmWheel gets
    const int32 Slot=Body->GetMaterialIndex(Label(Shell));
    const auto* Coat=Slot==INDEX_NONE ? nullptr : Cast<UMaterialInstanceDynamic>(Body->GetMaterial(Slot));
    if (Coat && Coat->GetMaterial() && Coat->GetMaterial()->GetFName()==Paint)
    {
        FLinearColor Old(0.f,0.f,0.f,0.f);
        Coat->GetVectorParameterValue(FHashedMaterialParameterInfo(Wear),Old);
        if (Old.B==Wet && Old.A==Sky) return;          // the others were told with the shell
    }
    const auto Refresh=[&](UStaticMeshComponent* Piece)
    {
        // Wet rubber has a sheen. The floor of its mask counts only with palm.CarSurface.
        static const FName Rubber[]={Label(PalmCabin::TyreWall),Label(PalmCabin::TyreTread)}, Floor(TEXT("MaskMinimum"));
        for (const FName& Each : Rubber)
        {
            const int32 At=Piece ? Piece->GetMaterialIndex(Each) : INDEX_NONE;
            auto* Tyre=At==INDEX_NONE ? nullptr : Cast<UMaterialInstanceDynamic>(Piece->GetMaterial(At));
            FLinearColor Was(0.f,0.f,-1.f,0.f);
            if (Tyre && Tyre->GetVectorParameterValue(FHashedMaterialParameterInfo(Floor),Was) && Was.B!=.42f*Wet) Tyre->SetVectorParameterValue(Floor,FLinearColor(0.f,0.f,.42f*Wet,0.f));
        }
        for (int32 I=0; Piece && I<Piece->GetNumMaterials(); ++I)
        {
            auto* Mine=Cast<UMaterialInstanceDynamic>(Piece->GetMaterial(I));
            const FName Master=Mine && Mine->GetMaterial() ? Mine->GetMaterial()->GetFName() : NAME_None;
            if (Master==Clear)
            {
                float Was=-1.f;
                Mine->GetScalarParameterValue(FHashedMaterialParameterInfo(Rain),Was);
                if (Was!=Wet) Mine->SetScalarParameterValue(Rain,Wet);
            }
            if (Master!=Paint) continue;
            FLinearColor V(0.f,0.f,0.f,0.f);
            Mine->GetVectorParameterValue(FHashedMaterialParameterInfo(Wear),V);
            const FLinearColor New(V.R,V.G,V.R>0.f ? Wet : 0.f,Sky);          // nothing beads on a wheel that turns
            if (New!=V) Mine->SetVectorParameterValue(Wear,New);
        }
    };
    Refresh(Body);
    if (const USceneComponent* Root=Body->GetAttachParent())
        for (USceneComponent* Child : Root->GetAttachChildren())
            if (Child!=Body) Refresh(Cast<UStaticMeshComponent>(Child));
}
