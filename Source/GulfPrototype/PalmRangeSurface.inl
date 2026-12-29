// Texture handling for the three-lane range. Included from PalmArmory.cpp.
// Keep the old atlas as a per-surface fallback on light or older installs.
#include "PalmCoastSurface.h"
namespace PalmRangeSurface
{
constexpr int32 Side = 1024;
constexpr int32 Tile = Side/2;
enum EFace : int32 { Concrete, Rubber, Plate, Walnut };

UTexture2D* Texture(TArray<FColor> Pixels,int32 W,int32 H,PalmPicture::EUse Use)
{
    PalmPicture::FSizes Sizes;
    PalmPicture::Shrink(MoveTemp(Pixels),W,H,Use,Sizes);
    return PalmPicture::Make(Sizes,false);
}

UMaterialInstanceDynamic* Skin(UObject* Owner,UTexture2D* Albedo,UTexture2D* Normal = nullptr,UTexture2D* Mask = nullptr, bool bCutLeaves = false)
{
    if (!Albedo) return nullptr;
    auto* Base=LoadObject<UMaterialInterface>(nullptr,bCutLeaves
        ? TEXT("/Game/PalmHeat/World/Materials/M_Palm_Masked.M_Palm_Masked")
        : TEXT("/Game/PalmHeat/World/Materials/M_Palm_Solid.M_Palm_Solid"));
    if (!Base) return nullptr;
    auto* Mat=UMaterialInstanceDynamic::Create(Base,Owner);
    if (!Mat) return nullptr;
    Mat->SetTextureParameterValue(TEXT("Albedo"),Albedo);
    Mat->SetVectorParameterValue(TEXT("Tint"),FLinearColor::White);
    Mat->SetVectorParameterValue(TEXT("Glow"),FLinearColor::Black);
    Mat->SetVectorParameterValue(TEXT("UVScale"),FLinearColor(1.f,1.f,0.f,0.f));
    Mat->SetVectorParameterValue(TEXT("UVOffset"),FLinearColor::Black);
    Mat->SetScalarParameterValue(TEXT("Roughness"),.81f);
    Mat->SetScalarParameterValue(TEXT("Metallic"),0.f);
    Mat->SetScalarParameterValue(TEXT("Opacity"),1.f);
    Mat->SetScalarParameterValue(TEXT("UseSurfaceMask"),Normal && Mask?1.f:0.f);
    if (Normal) Mat->SetTextureParameterValue(TEXT("Normals"),Normal);
    if (Mask) Mat->SetTextureParameterValue(TEXT("SurfaceMask"),Mask);
    return Mat;
}

// The old and new materials share the same atlas, cut lines and mip chain.
// Colour is mixed in byte space here, as in the rest of this CPU painter.
bool Scanned(EFace Face, TArray<FColor>& Ink, TArray<FColor>& Bumps, TArray<FColor>& Mask)
{
    using namespace PalmCoastSurface;
    static_assert(Tile * 2 == Input);
    const bool Wood = Face == Walnut;
    FMaps Maps;
    if (!(Wood ? Maps.Read(TEXT("fine_grained_wood"), TEXT("col")) : Maps.Read(TEXT("garage_floor"))))
        return false;

    const int32 Origin = Wood ? Tile*Side + Tile : 0;
    for (int32 V=0; V<Tile; ++V)
        for (int32 U=0; U<Tile; ++U)
        {
            // Turn the grain along the edge of the counter. A quarter turn
            // also changes the basis of the tangent-space normal.
            const int32 X = Wood ? Input-2-V*2 : U*2, Y = Wood ? U*2 : V*2;
            const FVector3f C = FMaps::Mean(Maps.Colour,X,Y);
            const FVector3f N = FMaps::Mean(Maps.Normal,X,Y);
            const FVector3f A = FMaps::Mean(Maps.Arm,X,Y);
            const int32 I = Origin + V*Side + U;
            const FColor Old = Ink[I];
            if (Wood)
            {
                // The older finish shows through the worn varnish, not
                // through the freshly cut end grain of other materials.
                Ink[I] = FColor(Byte(C.X*1.36f + .26f*Old.R), Byte(C.Y*1.22f + .24f*Old.G),
                    Byte(C.Z*1.13f + .24f*Old.B),255);
                Bumps[I] = PackNormal((N.Y-127.5f)*2.1f, (127.5f-N.X)*2.1f, N.Z-127.5f);
                Mask[I] = Response(A, 53.f, .71f);
            }
            else
            {
                // Desaturate the warm floor under the blue shop lights.
                const float Grey = (C.X + C.Y*2.f + C.Z)*.25f;
                const float Slab = (Grey-107.f)*1.22f + 86.f;
                Ink[I] = FColor(Byte(Slab + .18f*(C.X-Grey) + Old.R*.13f),
                    Byte(Slab + .18f*(C.Y-Grey) + Old.G*.13f),
                    Byte(Slab + .18f*(C.Z-Grey) + Old.B*.13f),255);
                Bumps[I] = PackNormal((N.X-127.5f)*1.63f, (N.Y-127.5f)*1.63f, N.Z-127.5f);
                Mask[I] = Response(A, -17.f, .80f);
            }
        }
    return true;
}

UMaterialInstanceDynamic* Finish(UObject* Owner)
{
    const double Start = FPlatformTime::Seconds();
    TArray<FColor> File,Base,Bumps,Mask;
    int32 W=0, H=0;
    const bool bHave=PalmPicture::Read(TEXT("PierRange"),File,W,H) && W>=256 && H>=256;
    if (!bHave) UE_LOG(LogTemp,Warning,TEXT("PALM_BAYS missing PierRange.png; using fallback colours"));
    constexpr uint8 Steel[] = {0,0,138,0}, Gloss[] = {62,18,129,85};
    constexpr float Gain[] = {.20f,.18f,.138f,.086f};
    const FColor Ground[]={FColor(103,104,108),FColor(38,40,43),FColor(68,70,73),FColor(133,89,61)};
    Base.SetNumUninitialized(Side*Side);
    Bumps.SetNumUninitialized(Side*Side);
    Mask.SetNumUninitialized(Side*Side);
    for (int32 Part=0; Part<4; ++Part)
    {
        const int32 Left=(Part%2)*Tile, Top=(Part/2)*Tile;
        for (int32 Y=0; Y<Tile; ++Y)
        {
            const int32 SourceY=(Part/2)*(H/2)+6+Y*(H/2-12)/Tile;
            for (int32 X=0; X<Tile; ++X)
            {
                const int32 SourceX=(Part%2)*(W/2)+6+X*(W/2-12)/Tile;
                const int32 Index=(Y+Top)*Side+Left+X;
                FColor Dot=bHave?File[SourceY*W+SourceX]:Ground[Part];
                // The crumb flecks in new rubber are much paler than the
                // aggregate. Tone them back under service wear, before mip
                // filtering so distant panels do not twinkle white.
                if (Part==Rubber)
                {
                    auto Press=[](int32 Channel)
                    {
                        return uint8(Channel<51 ? 4+Channel*7/8 : 48+(Channel-51)*21/100);
                    };
                    Dot=FColor(Press(Dot.R),Press(Dot.G),Press(Dot.B));
                }
                if (Part==Concrete || Part==Plate)
                {
                    // Keep the floor neutral under the cold task lights.
                    Dot.R=uint8(FMath::Min(255,int32(Dot.R)*107/100));
                    Dot.B=uint8(int32(Dot.B)*91/100);
                }
                Dot.A=255;
                Base[Index]=Dot;
            }
        }
        // Generate the maps in the channel order of M_Palm_Solid. Clamp
        // the differences at each swatch so wood cannot bleed into rubber.
        const auto Height=[](const FColor& C) {return (int32(C.R)+C.G*2+C.B)*.25f;};
        for (int32 Y=0; Y<Tile; ++Y)
            for (int32 X=0; X<Tile; ++X)
            {
                const int32 At=(Y+Top)*Side+Left+X;
                const float DX=Height(Base[X>0?At-1:At])-Height(Base[X<Tile-1?At+1:At]);
                const float DY=Height(Base[Y>0?At-Side:At])-Height(Base[Y<Tile-1?At+Side:At]);
                const float Shift=Gain[Part]/48.f;
                const FVector3f N = FVector3f(DX*Shift,DY*Shift,1.f).GetSafeNormal();
                Bumps[At]=FColor(uint8(128+N.X*127),uint8(128+N.Y*127),uint8(128+N.Z*127),255);
                const float Patina=FMath::Clamp((Height(Base[At])-85.f)*.48f,-24.f,22.f);
                Mask[At]=FColor(Steel[Part],uint8(238.f+Patina*.65f),0,uint8(FMath::Clamp(Gloss[Part]+Patina,4.f,210.f)));
            }
    }
    const double ScanStart=FPlatformTime::Seconds();
    const bool FloorReady=Scanned(Concrete,Base,Bumps,Mask);
    const bool BenchReady=Scanned(Walnut,Base,Bumps,Mask);
    UE_LOG(LogTemp,Display,TEXT("PALM_COAST_SCAN floor=%d bench=%d ms=%.1f"),
        int32(FloorReady),int32(BenchReady),(FPlatformTime::Seconds()-ScanStart)*1000.);
    UTexture2D* Ink=Texture(MoveTemp(Base),Side,Side,PalmPicture::EUse::Colour);
    UTexture2D* Relief=Texture(MoveTemp(Bumps),Side,Side,PalmPicture::EUse::Data);
    UTexture2D* Shine=Texture(MoveTemp(Mask),Side,Side,PalmPicture::EUse::Data);
    auto* Mat=Skin(Owner,Ink,Relief,Shine);
    UE_LOG(LogTemp,Display,TEXT("PALM_BAYS materials=%d source=%dx%d pbr=%d load_ms=%.1f"),
        int32(bHave),W,H,int32(Mat && Relief && Shine),(FPlatformTime::Seconds()-Start)*1000.);
    return Mat;
}

struct FCladding
{
    FPalmModel M;
    void Panel(const FVector& A,const FVector& B,const FVector& C,const FVector& D,
               EFace Part,double U=.98,double V=.98,int32 Seed=0)
    {
        const double Span = .479;
        const double X = (int32(Part)%2)*.5 + .0105;
        const double Y = (int32(Part)/2)*.5 + .0105;
        const double S = FMath::Clamp(U,.005,1.), T=FMath::Clamp(V,.005,1.);
        const double R = X + Span*(1.-S)*((Seed*17u+3u)%31u)/31.;
        const double H = Y + Span*(1.-T)*((Seed*13u+5u)%43u)/43.;
        const bool Flip = (Seed&1)!=0;
        M.Quad(A,B,C,D,FVector2f(float(R+(Flip?S*Span:0.)),float(H)),
            FVector2f(float(R+(Flip?0.:S*Span)),float(H+T*Span)),FPalmModel::Solid);
    }
    void Facing(double L,double R,double Low,double High,double O,EFace Part,double Span,int32 Seed)
    {
        Panel({L,High,O},{R,High,O},{R,Low,O},{L,Low,O},Part,(R-L)/Span,(High-Low)/Span,Seed);
    }
    void Deck(double L,double R,double Back,double Front,double Up,EFace Part,double Span,int32 Seed)
    {
        Panel({L,Up,Back},{R,Up,Back},{R,Up,Front},{L,Up,Front},Part,(R-L)/Span,(Front-Back)/Span,Seed);
    }
    void Flank(double At,double Near,double Far,double Low,double High,EFace Part,double Span,int32 Seed)
    {
        Panel({At,High,Near},{At,High,Far},{At,Low,Far},{At,Low,Near},Part,
            FMath::Abs(Near-Far)/Span,(High-Low)/Span,Seed);
    }
};
}
