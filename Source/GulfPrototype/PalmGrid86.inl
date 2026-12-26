// Local UV0 of each side rises towards the sill, on different islands on each shell.
// Print into the existing lacquer layer. The opening doors and the crushed shell
// retain these UVs, so no extra movable planes, collision or translucent passes.
#include "PalmPicture.h"

namespace PalmGrid86
{
constexpr int32 Count = 3, Size = 2048;
struct FPrint
{
    const TCHAR* Model;
    FLinearColor Enamel;
    float Left, Right, LeftV, RightV, Half, Height, Slope;
    float HoodU, HoodV, HoodHalf, HoodHeight;
};
// In the same order as the three rows of Grid86.png.
const FPrint Series[] = {
    { TEXT("ThresherGT"), {.014f,.013f,.056f,0.f}, .471f,.529f, .829f,.571f,.224f,.150f, .001f, .571f,.147f,.144f,.195f },
    { TEXT("Brisa"), {.53f,.023f,.009f,0.f}, .406f,.585f, .544f,.836f,.220f,.144f, .004f, .173f,.115f,.139f,.139f },
    { TEXT("Pico"), {.043f,.014f,.139f,0.f}, .560f,.555f, .803f,.481f,.224f,.154f, .007f, .187f,.061f,.139f,.149f }
};
static_assert(UE_ARRAY_COUNT(Series) == Count);
int32 Index(const APalmVehicle& Car, const TCHAR* Model)
{
    if (Car.ActorHasTag(TEXT("Grid86")))
        for (int32 I = 0; I < Count; ++I) if (!FCString::Strcmp(Model, Series[I].Model)) return I;
    return INDEX_NONE;
}

void Print(PalmPicture::FSizes* Out)
{
    TArray<FColor> Ink;
    int32 W = 0, H = 0;
    if (!PalmPicture::Read(TEXT("Grid86"), Ink, W, H) || W < 48 || H < 48) return;
    for (int32 I = 0; I < Count; ++I)
    {
        const FPrint& F = Series[I];
        TArray<FColor> Sheet;
        Sheet.SetNumZeroed(Size * Size);
        // Crop to the portrait on the bonnet. Reserve the entire design including
        // team number for the flanks. Keep both sides readable from the street.
        auto Panel = [&](float Mid, float Top, float Half, float Height, float Tilt, bool Hood)
        {
            const int32 L = FMath::Max(0, FMath::FloorToInt((Mid - Half) * Size));
            const int32 R = FMath::Min(Size, FMath::CeilToInt((Mid + Half) * Size));
            for (int32 X = L; X < R; ++X)
            {
                const float U = ((X + .5f) / Size - Mid) / Half;
                const float T = Top + Tilt * U;
                const int32 End = FMath::Min(Size, FMath::CeilToInt((T + Height) * Size));
                for (int32 Y = FMath::Max(0, FMath::FloorToInt(T * Size)); Y < End; ++Y)
                {
                    const float V = ((Y + .5f) / Size - T) / Height;
                    // Enamel chevrons breaking through the vinyl, and a thin key line.
                    const float Edge = Hood ? FMath::Abs(U) + .154f * V : FMath::Abs(U + (V - .5f) * .16f);
                    if (Edge > .996f || V < 0.f || V > 1.f) continue;
                    // The Brisa has a factory rub rail at 59% of the door.
                    // Give the upper panel its own portrait and the sill a racing stripe.
                    const bool Split = I == 1 && !Hood;
                    const float PrintV = Split ? V / .70f : V;
                    // Keep the Brisa face proportional within the shallow upper panel.
                    // Bias the Pico print away from the pull handle on the driver side.
                    const float Face = Split ? U * (1.f + .29f * (1.f - U * U))
                        : I == 2 && Mid == F.Left ? U + .093f * (1.f - U * U) : U;
                    const float A = Hood ? .521f + .235f * U : .5f + .496f * Face;
                    const int32 SX = FMath::Clamp(int32(A * W), 0, W - 1);
                    const int32 SY = FMath::Clamp(int32((I + .012f + FMath::Min(PrintV,1.f) * .976f) * H / Count), 0, H - 1);
                    FColor Dot = Ink[SY * W + SX];
                    if (Edge > .949f && Edge < .962f) Dot = FColor(247,240,211);
                    Dot.A = (Edge > .968f && Edge < .982f) || (V > .952f && V < .972f) ? 0 : 249;
                    const FColor Accent = I == 0 ? FColor(31,213,202) : I == 1 ? FColor(254,192,84) : FColor(240,211,58);
                    if (Split && PrintV > 1.f)
                    {
                        if (V < .758f || V > .961f) continue;
                        Dot = V > .923f ? Accent : V < .78f ? FColor(238,222,181) : FColor(27,17,28);
                        if (V > .79f && V < .91f && FMath::Abs(U) > .49f && FMath::Frac((U + 2.f + V * .21f) * 16.f) < .48f)
                            Dot = FColor(199,32,22);
                    }
                    if (Hood)
                    {
                        // Twin swept pinlines. Round the nose of the central print
                        // away from the headlamp shoulders and the hood louvres.
                        const float Border = FMath::Max(Edge, V + .19f * Edge * Edge);
                        if (Border > .985f || (Border > .83f && Border < .865f) || (Border > .90f && Border < .969f)) continue;
                        if (Border > .969f || (Border > .81f && Border < .83f)) Dot = FColor(238,232,208);
                        else if (Border >= .865f) Dot = Accent;
                    }
                    Sheet[Y * Size + X] = Dot;
                }
            }
        };
        Panel(F.Left, F.LeftV, F.Half, F.Height, F.Slope, false);
        Panel(F.Right, F.RightV, F.Half, F.Height, -F.Slope, false);
        Panel(F.HoodU, F.HoodV, F.HoodHalf, F.HoodHeight, 0.f, true);
        PalmPicture::Shrink(MoveTemp(Sheet), Size, Size, PalmPicture::EUse::Colour, Out[I]);
    }
}
}
