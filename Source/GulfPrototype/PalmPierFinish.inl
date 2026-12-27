// Included in PalmPierArms.cpp. The exhibit, third person prop and first
// person prop share one small sheet. It uses the city's pigment colours
// but projects grain and worn edges in the model's local centimetres.
namespace Finish
{
constexpr I Tones[] = { I::Black,I::Coal,I::Slate,I::Steel,I::Ash,I::Chrome,I::Brass,I::Gold,
    I::Teal,I::Navy,I::Forest,I::Olive,I::Sand,I::Coral,I::Orange,I::BottleBlue,
    I::Mint,I::Walnut,I::Wood,I::Tan,I::Brown,I::Cream,I::Bone,I::Wine };
constexpr int32 Count = int32(UE_ARRAY_COUNT(Tones));
constexpr int32 TileX = 216, TileY = 76, Lights = 5;
constexpr int32 Width = Lights * TileX, Height = Count * TileY;
constexpr float Stops[] = {.68f,.86f,.96f,1.045f,1.17f};
static_assert(UE_ARRAY_COUNT(Stops)==Lights);

struct FSample
{
    int32 Colour[int32(I::Inks)]{};
    FVector2f Origin, Step;
    FSample()
    {
        for (int32 K = 0; K < Count; ++K) Colour[int32(Tones[K])] = K;
        Origin = PalmShopArt::Ink(I::White, 0.f);
        Step = PalmShopArt::Ink(I::Cream, 1.f) - Origin;
    }
};

void Unwrap(FPalmFace& Face)
{
    static const FSample Index;
    const FVector2f Value = (Face.Uv[0] + Face.Uv[1] + Face.Uv[2]) / 3.f - Index.Origin;
    const int32 K = Index.Colour[FMath::Clamp(FMath::RoundToInt(Value.Y/Index.Step.Y),0,int32(I::Inks)-1)];
    const float L = Value.X/Index.Step.X;
    int32 Level = 0;
    while (Level+1<Lights && L>.5f*(Stops[Level]+Stops[Level+1])) ++Level;
    const FVector3f Normal = FVector3f::CrossProduct(Face.P[1]-Face.P[0],Face.P[2]-Face.P[0]).GetAbs();
    // Closely aligned faces share their projection. Leave a two-pixel
    // gutter to stop clamping or bilinear filtering into adjacent hues.
    for (int32 Corner = 0; Corner < 3; ++Corner)
    {
        FVector3f& P = Face.P[Corner];
        P.Z -= 140.f;
        const float U = Normal.Y>Normal.X && Normal.Y>Normal.Z ? P.X+9.f : -P.Y;
        const float V0 = Normal.Z>Normal.X && Normal.Z>Normal.Y ? P.X : P.Z;
        const float S = FMath::Clamp((U+31.f)/102.f,0.f,1.f);
        const float T = FMath::Clamp((18.f-V0)/35.f,0.f,1.f);
        Face.Uv[Corner] = FVector2f((Level*TileX+2.f+S*(TileX-4.f))/Width,
            (K*TileY+2.f+T*(TileY-4.f))/Height);
    }
}

void Make(FPalmPicture& Sheet)
{
    Sheet.Start(Width, Height);
    for (int32 K=0; K<Count; ++K)
    {
        const I Hue = Tones[K];
        const bool Timber = Hue==I::Walnut || Hue==I::Wood || Hue==I::Brown;
        const bool Metal = Hue==I::Slate || Hue==I::Steel || Hue==I::Ash || Hue==I::Chrome || Hue==I::Brass;
        const bool Rubber = Hue==I::Coal || Hue==I::Black;
        FRandomStream Dice(441735+K*137);
        const FLinearColor Base = PalmShopArt::Colour(Hue);
        const float Grey = .30f*Base.R+.59f*Base.G+.11f*Base.B;
        const FLinearColor Tint = FMath::Lerp(Base,FLinearColor(Grey,Grey,Grey),Timber?.08f:Metal?.16f:.28f);
        for (int32 Y=0; Y<TileY; ++Y)
        {
            const float Brushed = Dice.FRandRange(-.076f,.064f);
            const float Band = Dice.FRandRange(-.74f,.74f);
            for (int32 X=0; X<TileX; ++X)
            {
                const float Grain = Dice.FRandRange(-1.f,1.f);
                const float River = FMath::Sin(.047f*X+.29f*K+Y*.054f);
                const float Knot = FMath::Sin(Y*1.21f+River*2.4f+.021f*X+Band*.25f);
                float Signal = 1.f + .033f*River + .049f*Grain;
                if (Timber) Signal += .155f*Knot + .074f*Band + .013f*River;
                else if (Metal) Signal += Brushed + .026f*Knot;
                else Signal += .040f*Grain + .02f*Band;
                const float Scuff = !Timber && !Rubber && Grain>.977f && River>.29f ? .097f : 0.f;
                for (int32 J=0; J<Lights; ++J)
                {
                    const auto Channel = [J,Signal,Scuff](float C)
                    {
                        const float Shade = Stops[J];
                        const float Exposed = C*FMath::Min(Shade,1.f) + FMath::Max(Shade-1.f,0.f)*.58f;
                        return uint8(FMath::Clamp(255.f*(Exposed*Signal+Scuff),0.f,255.f));
                    };
                    Sheet.Px[(K*TileY+Y)*Width+J*TileX+X] =
                        FColor(Channel(Tint.R), Channel(Tint.G), Channel(Tint.B),255);
                }
            }
        }
        // Short broken rubs, never across an entire stock or every body.
        if (Timber || Hue==I::BottleBlue) continue;
        for (int32 N=0; N<(Metal?54:27); ++N)
        {
            const int32 X=Dice.RandRange(4,TileX-16), Y=Dice.RandRange(4,TileY-5);
            const int32 Run=Dice.RandRange(2,11);
            for (int32 D=0; D<Run; ++D)
            {
                const int32 Lift = Dice.RandRange(3,Rubber ? 13 : Metal ? 38 : 23);
                for (int32 J=0; J<Lights; ++J)
                {
                    FColor& C=Sheet.Px[(K*TileY+Y+D/7)*Width + J*TileX+X+D];
                    C.R=uint8(FMath::Min(255,int32(C.R)+Lift));
                    C.G=uint8(FMath::Min(255,int32(C.G)+Lift));
                    C.B=uint8(FMath::Min(255,int32(C.B)+Lift));
                }
            }
        }
    }
}
}
