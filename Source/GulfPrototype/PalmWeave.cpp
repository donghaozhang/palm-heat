#include "PalmWeave.h"
#include "PalmPicture.h"

#include "Algo/Find.h"
#include "Engine/Texture2D.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RandomStream.h"
#include "Misc/Crc.h"

namespace
{
TAutoConsoleVariable<int32> CVarPalmCloth(TEXT("palm.Cloth"), 1,
    TEXT("1 = dyed clothes keep their weave, seams, buttons and prints. 0 = one flat colour over each piece, as before. Clothes already worn change at once."));

// How light the picture of each piece is where the body shows it, red green blue in ten thousandths: measured over the surface of all who wear it.
// Dyeing is dividing the wanted colour by this. By the checksum of the paint's name.
struct FPalmWeave { uint32 Name; uint16 R, G, B; };
const FPalmWeave PalmWeaves[] =
{
    { 0x02054E6B, 719, 543, 336 }, { 0x09F0A5ED, 567, 484, 388 }, { 0x0AB2EC13, 4185, 2302, 575 }, { 0x0FC73ED1, 286, 433, 710 }, { 0x0FEB73DF, 416, 339, 232 },
    { 0x10F2DE74, 712, 269, 154 }, { 0x1249B8FC, 73, 168, 428 }, { 0x13658BCF, 1415, 1473, 1426 }, { 0x17C036D7, 267, 228, 152 }, { 0x18B51D68, 2523, 1988, 1687 },
    { 0x18D73FD2, 705, 462, 287 }, { 0x18E6AAA9, 3361, 3353, 3344 }, { 0x19A756F5, 1257, 820, 497 }, { 0x1B037ED9, 3137, 1826, 1922 }, { 0x1B323526, 444, 404, 308 },
    { 0x1BF942CB, 764, 611, 473 }, { 0x1DFB05B9, 5111, 4471, 4468 }, { 0x1E31A78E, 3934, 1593, 165 }, { 0x1F71B982, 2216, 921, 72 }, { 0x20B7F461, 4270, 1712, 158 },
    { 0x22B6E420, 1348, 1239, 928 }, { 0x23333A72, 5080, 4444, 4441 }, { 0x24C69FD9, 76, 69, 64 }, { 0x26078D0A, 1377, 347, 603 }, { 0x26440804, 5089, 5029, 5089 },
    { 0x2652D4A9, 309, 308, 363 }, { 0x2952751D, 1303, 1110, 892 }, { 0x29754D18, 831, 225, 262 }, { 0x2B6F38FD, 70, 64, 59 }, { 0x2D4F07A0, 221, 331, 735 },
    { 0x2E59D7EC, 3373, 3352, 3345 }, { 0x332F620B, 157, 280, 658 }, { 0x38DB1207, 3595, 3294, 3499 }, { 0x3900E757, 1523, 1468, 1466 }, { 0x3E54EA5D, 231, 221, 222 },
    { 0x40285506, 1407, 1359, 1358 }, { 0x40A74F99, 435, 456, 187 }, { 0x42D07782, 1495, 1468, 1459 }, { 0x48398B15, 256, 252, 257 }, { 0x48CA4F97, 1519, 847, 432 },
    { 0x49895B50, 558, 305, 186 }, { 0x4A5620E1, 1028, 861, 706 }, { 0x4A8055D0, 2688, 2365, 2369 }, { 0x4E1EFFB7, 82, 104, 152 }, { 0x51B351FC, 411, 394, 247 },
    { 0x54A9E72E, 817, 390, 283 }, { 0x56A0B80E, 2789, 3504, 4857 }, { 0x5735011C, 102, 111, 145 }, { 0x5AEE1C67, 132, 181, 326 }, { 0x5D76928D, 443, 432, 441 },
    { 0x6129EC5E, 116, 244, 72 }, { 0x6161EFFD, 71, 71, 70 }, { 0x631C0884, 258, 251, 251 }, { 0x65C20C0E, 273, 406, 207 }, { 0x6925255C, 330, 285, 284 },
    { 0x6A260C0D, 415, 152, 107 }, { 0x6A625FF1, 345, 323, 245 }, { 0x6EEEDE6C, 347, 143, 63 }, { 0x6F673F2B, 2688, 2365, 2369 }, { 0x703BAD18, 1668, 1141, 626 },
    { 0x71C3C8B8, 181, 178, 295 }, { 0x71C44A97, 3197, 3169, 3149 }, { 0x721CB372, 363, 502, 695 }, { 0x756F82EE, 65, 93, 219 }, { 0x7688CD30, 417, 341, 271 },
    { 0x77A9DD21, 275, 68, 60 }, { 0x8131CFDB, 150, 135, 133 }, { 0x87E665B4, 567, 555, 410 }, { 0x89B927D7, 1523, 976, 561 }, { 0x8C66F60D, 4218, 1804, 328 },
    { 0x8D8C5D3E, 161, 156, 156 }, { 0x8E011C09, 399, 153, 70 }, { 0x90C804D2, 208, 206, 208 }, { 0x947EE235, 964, 530, 420 }, { 0x94C2DAB5, 694, 720, 816 },
    { 0x94DC4BB6, 297, 60, 42 }, { 0x9617879A, 421, 565, 757 }, { 0x9679D6E7, 3036, 2970, 2961 }, { 0x9A1B3972, 2745, 2068, 1683 }, { 0x9B6EFA71, 1115, 1141, 996 },
    { 0x9C5D2285, 4200, 1681, 153 }, { 0x9CD2DED4, 189, 262, 372 }, { 0x9E0448DB, 935, 784, 606 }, { 0x9EA1E37B, 129, 126, 130 }, { 0x9F125514, 120, 83, 77 },
    { 0xA06AC3B3, 1213, 199, 452 }, { 0xA0F5652E, 491, 269, 168 }, { 0xA1CD5176, 62, 62, 62 }, { 0xA3368FF5, 99, 89, 81 }, { 0xA422031E, 1453, 1457, 1510 },
    { 0xA627A281, 287, 257, 221 }, { 0xA63FC60D, 469, 512, 892 }, { 0xA79B4E42, 1284, 1838, 2462 }, { 0xAD539124, 2969, 2642, 2656 }, { 0xADD33C91, 3412, 3399, 3393 },
    { 0xB1680758, 2034, 1261, 802 }, { 0xB39B6617, 141, 150, 166 }, { 0xB4792EC1, 460, 328, 233 }, { 0xB64EF00D, 44, 48, 53 }, { 0xB740E9A3, 2104, 1589, 1293 },
    { 0xB7B24B17, 297, 254, 296 }, { 0xB8D6E414, 178, 175, 176 }, { 0xB8DAB375, 1848, 544, 239 }, { 0xB968DE0A, 276, 255, 87 }, { 0xBC8984B4, 127, 115, 113 },
    { 0xC0F5E974, 301, 425, 222 }, { 0xC3178F09, 3391, 3258, 2754 }, { 0xC542C310, 871, 414, 299 }, { 0xC82A09BA, 654, 567, 273 }, { 0xC843F5D0, 129, 125, 127 },
    { 0xCECFED5C, 166, 162, 174 }, { 0xD1A3E359, 110, 106, 105 }, { 0xD24960AF, 77, 76, 77 }, { 0xD2D18507, 101, 101, 104 }, { 0xD433D11C, 1751, 505, 257 },
    { 0xD69F7D5E, 409, 367, 357 }, { 0xD93A5F5D, 4677, 3208, 3330 }, { 0xDC0DB89C, 4660, 3836, 3596 }, { 0xDD71873E, 2618, 2390, 1654 }, { 0xDE0FA3C3, 127, 115, 113 },
    { 0xDE2B035D, 99, 99, 102 }, { 0xE3A14484, 395, 392, 241 }, { 0xE3FB3A5E, 1208, 213, 457 }, { 0xE4027D3E, 1832, 1752, 1757 }, { 0xE6745F80, 230, 254, 573 },
    { 0xE6C6DD09, 1213, 202, 454 }, { 0xEB4BAE67, 880, 970, 1152 }, { 0xEEBBE938, 289, 410, 728 }, { 0xEF4BFF4C, 239, 308, 82 }, { 0xEF7F43AB, 2522, 2004, 1070 },
    { 0xF42FABCB, 2718, 2482, 1716 }, { 0xF47A8AA9, 362, 307, 293 }, { 0xF5BD5A40, 2023, 1461, 985 }, { 0xF8BA247A, 555, 480, 333 }, { 0xFDD46327, 2379, 2281, 2291 },
    { 0xFE79DC58, 526, 457, 302 },
};
constexpr float PalmWeaveMost = 36.f;           // beyond this what is left of a dark picture falls into steps
constexpr float PalmWeaveLightest = .74f;       // fresh white cotton. Lighter cloth than that glares and loses its folds.
constexpr float PalmPlainLight = .92f;
int32 GPalmDyed = 0, GPalmPlain = 0;

/** Plain cloth: threads a shade lighter or darker than their neighbours, and places that were washed or sat in more than others. */
UTexture2D* PalmPlainCloth()
{
    static UTexture2D* Made = nullptr;
    if (Made) return Made;
    constexpr int32 Size = 512;
    FRandomStream Chance(1986);
    TArray<float> Light, Worn;
    Light.Init(PalmPlainLight, Size * Size);
    constexpr int32 Coarse = 9;
    Worn.SetNumUninitialized(Coarse * Coarse);
    for (float& Each : Worn) Each = Chance.FRandRange(-1.f, 1.f);
    for (int32 Thread = 0; Thread < 26000; ++Thread)
    {
        const bool bAlong = (Thread & 1) != 0;
        const int32 X = Chance.RandRange(0, Size - 1), Y = Chance.RandRange(0, Size - 1), Long = Chance.RandRange(5, 22);
        const float By = Chance.FRandRange(-.075f, .06f);
        for (int32 I = 0; I < Long; ++I) Light[((Y + (bAlong ? I : 0)) % Size) * Size + (X + (bAlong ? 0 : I)) % Size] += By;
    }
    TArray<FColor> Dots;
    Dots.SetNumUninitialized(Size * Size);
    for (int32 Y = 0; Y < Size; ++Y)
        for (int32 X = 0; X < Size; ++X)
        {
            const float U = float(X) / Size * (Coarse - 1), V = float(Y) / Size * (Coarse - 1);
            const int32 A = int32(U), B = int32(V);
            const float Fu = FMath::SmoothStep(0.f, 1.f, U - A), Fv = FMath::SmoothStep(0.f, 1.f, V - B);
            const auto At = [&Worn](int32 I, int32 J) { return Worn[(J % (Coarse - 1)) * Coarse + I % (Coarse - 1)]; };
            const float Wash = FMath::Lerp(FMath::Lerp(At(A, B), At(A + 1, B), Fu), FMath::Lerp(At(A, B + 1), At(A + 1, B + 1), Fu), Fv);
            Dots[Y * Size + X] = FLinearColor(FVector3f(FMath::Clamp(Light[Y * Size + X] + Wash * .05f, .5f, 1.f))).ToFColor(true);
        }
    PalmPicture::FSizes Sizes;
    PalmPicture::Shrink(MoveTemp(Dots), Size, Size, PalmPicture::EUse::Colour, Sizes);
    Made = PalmPicture::Make(Sizes);
    if (Made) Made->AddToRoot();        // one for all maps
    return Made;
}
}

namespace
{
// Some of the pictures show more than cloth. The sign of a maker is nothing for our town: these are plain in every colour. A print may stay as long as the dye does not
// burn it out, for what makes a dark cloth light makes its print white.
constexpr uint32 PalmSigned[] =
{
    0x3E54EA5Du, 0x0FC73ED1u, 0x29754D18u, 0xDD71873Eu, 0xC542C310u, 0x947EE235u, 0x9EA1E37Bu, 0x48398B15u,
    0x26078D0Au, 0x20B7F461u, 0x8C66F60Du
};
constexpr uint32 PalmPrinted[] =
{
    0xEEBBE938u, 0x9F125514u, 0x71C44A97u, 0xB1680758u, 0xE3FB3A5Eu, 0xC0F5E974u, 0x1E31A78Eu, 0xEF4BFF4Cu,
    0x9679D6E7u
};
constexpr float PalmPrintMost = 2.2f;
}

bool PalmWeave::IsOn()
{
    return CVarPalmCloth.GetValueOnGameThread() != 0;
}

bool PalmWeave::Dye(UMaterialInstanceDynamic& Ours, const FLinearColor& Wanted, bool bEven)
{
    if (!IsOn()) return false;
    const UMaterialInterface* Named = &Ours;
    while (const UMaterialInstanceDynamic* const Made = Cast<UMaterialInstanceDynamic>(Named))
    {
        if (!Made->Parent) break;
        Named = Made->Parent;
    }
    const uint32 Name = FCrc::StrCrc32(*Named->GetName());
    const FPalmWeave* const Found = Algo::FindBy(PalmWeaves, Name, &FPalmWeave::Name);
    const float Less = FMath::Min(1.f, PalmWeaveLightest / FMath::Max(.01f, FMath::Max3(Wanted.R, Wanted.G, Wanted.B)));       // not GetMax: that one counts the alpha
    const FLinearColor Aim(Wanted.R * Less, Wanted.G * Less, Wanted.B * Less, 1.f);
    if (Found && !bEven && !MakeArrayView(PalmSigned).Contains(Name))
    {
        const FLinearColor Dye(Aim.R * 10000.f / Found->R, Aim.G * 10000.f / Found->G, Aim.B * 10000.f / Found->B, 1.f);
        if (FMath::Max3(Dye.R, Dye.G, Dye.B) <= (MakeArrayView(PalmPrinted).Contains(Name) ? PalmPrintMost : PalmWeaveMost))
        {
            Ours.SetVectorParameterValue(TEXT("Tint"), Dye);
            ++GPalmDyed;
            return true;
        }
    }
    UTexture2D* const Plain = PalmPlainCloth();
    if (!Plain) return false;
    Ours.SetTextureParameterValue(TEXT("ColorMap"), Plain);
    Ours.SetVectorParameterValue(TEXT("Tint"), FLinearColor(Aim.R / PalmPlainLight, Aim.G / PalmPlainLight, Aim.B / PalmPlainLight, 1.f));
    ++GPalmPlain;
    return true;
}

FString PalmWeave::Tally()
{
    return FString::Printf(TEXT("cloth=%d kept_its_picture=%d plain_cloth=%d"), IsOn() ? 1 : 0, GPalmDyed, GPalmPlain);
}
