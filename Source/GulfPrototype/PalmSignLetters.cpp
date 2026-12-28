#include "PalmSignLetters.h"

#include "PalmCityState.h"
#include "PalmFrontage.h"
#include "PalmMap.h"
#include "PalmModel.h"
#include "PalmPicture.h"
#include "PalmWetGlow.h"
#include "Async/Async.h"
#include "CollisionQueryParams.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/HitResult.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "StaticMeshAttributes.h"

namespace
{
TAutoConsoleVariable<int32> CVarLetters(TEXT("palm.SignLetters"), 1, TEXT("1 = the names of the houses are solid letters that rails, arms and feet hold. 0 = the flat pictures, as before."));
TAutoConsoleVariable<float> CVarLettersNight(TEXT("palm.SignLetters.Night"), 1.f, TEXT("How brightly those letters shine after dark, times what the flat pictures did. 0 = they stay off."));
TAutoConsoleVariable<int32> CVarLettersHold(TEXT("palm.SignLetters.Hold"), 1, TEXT("1 = solid letters stand only where rays find what holds them and nothing is before them; elsewhere the flat picture stays. 0 = everywhere, and nothing is asked. Read when they are put up."));

// The paints a sign is made of: sheet metal; the floor of an open letter or the face of a solid one; glass; the board; bare steel.
enum EPart : int32 { Skin, Face, Glass, Board, Steel, Parts };
constexpr int32 Across = 8, Down = 4;           // of the picture of how the floors shine, see Tools/Signs/letters.py
constexpr double Pad = .06, Span = 1. + 2. * Pad;
constexpr double Farthest = 75.;                // the longest arm or foot
constexpr double Before = 45., Beside = 8.;     // so much has to be free in front of open letters, and of the raised ones of a board, over which lamps may bend
const TCHAR* const HoldNames[] = {TEXT("wall"), TEXT("ledge"), TEXT("side"), TEXT("small"), TEXT("no_letter"), TEXT("no_hold"), TEXT("blocked")};

float Dice(uint32 Seed, uint32 Salt) { return ((HashCombine(Seed, Salt * 7919u + 13u) * 2654435761u) >> 8) / float(1 << 24); }

/** Everything below is measured as one sees it who stands before the sign: to his right, up, and out towards him. In the mesh that is -Y, +Z and +X. */
struct FShape
{
    struct FCorner { FVector3f P, N; FVector2f Uv; bool operator==(const FCorner& O) const { return P == O.P && N == O.N && Uv == O.Uv; } };
    TArray<FCorner> Points[Parts];
    TArray<int32> Index[Parts];
    TMap<uint32, int32> Known[Parts];
    int32 Tris = 0;

    static FVector2f Lies(const FVector3f& P, const FVector3f& N)
    {
        const FVector2f At = FMath::Abs(N.Y) > .7f ? FVector2f(P.X, P.Z) : FMath::Abs(N.Z) > .7f ? FVector2f(P.X, -P.Y) : FVector2f(P.Z + P.X * .37f, -P.Y);
        return At / 140.f;
    }
    static FCorner Of(const FVector3f& P, const FVector3f& N) { return {P, N, Lies(P, N)}; }
    int32 Add(int32 Part, const FCorner& C)
    {
        const uint32 Key = FCrc::MemCrc32(&C, sizeof(FCorner));
        if (const int32* const Is = Known[Part].Find(Key); Is && Points[Part][*Is] == C) return *Is;
        return Known[Part].Add(Key, Points[Part].Add(C));
    }
    void Tri(int32 Part, const FCorner& A, const FCorner& B, const FCorner& C)
    {
        const FVector3f Looks = FVector3f::CrossProduct(B.P - A.P, C.P - A.P);
        if (Looks.SizeSquared() < 1.e-9f) return;
        const bool bTurned = (Looks | (A.N + B.N + C.N)) < 0.f;
        Index[Part].Add(Add(Part, A)); Index[Part].Add(Add(Part, bTurned ? C : B)); Index[Part].Add(Add(Part, bTurned ? B : C));
        ++Tris;
    }
    void Quad(int32 Part, const FVector3f& A, const FVector3f& B, const FVector3f& C, const FVector3f& D, const FVector3f& N)
    {
        Tri(Part, Of(A, N), Of(B, N), Of(C, N));
        Tri(Part, Of(A, N), Of(C, N), Of(D, N));
    }
    /** A straight piece of square tube, W and H from its middle. */
    void Bar(int32 Part, const FVector& From, const FVector& To, double W, double H)
    {
        const FVector Way = (To - From).GetSafeNormal();
        if (Way.IsNearlyZero()) return;
        const FVector S = FVector::CrossProduct(Way, FMath::Abs(Way.Z) < .9 ? FVector(0., 0., 1.) : FVector(0., 1., 0.)).GetSafeNormal(), T = FVector::CrossProduct(S, Way);
        const auto At = [&](const FVector& P, double A, double B) { return FVector3f(P + S * (A * W) + T * (B * H)); };
        const FVector3f Ns(S), Nt(T), Nw(Way);
        Quad(Part, At(From, 1, -1), At(To, 1, -1), At(To, 1, 1), At(From, 1, 1), Ns);
        Quad(Part, At(From, -1, -1), At(To, -1, -1), At(To, -1, 1), At(From, -1, 1), -Ns);
        Quad(Part, At(From, -1, 1), At(To, -1, 1), At(To, 1, 1), At(From, 1, 1), Nt);
        Quad(Part, At(From, -1, -1), At(To, -1, -1), At(To, 1, -1), At(From, 1, -1), -Nt);
        Quad(Part, At(From, -1, -1), At(From, 1, -1), At(From, 1, 1), At(From, -1, 1), -Nw);
        Quad(Part, At(To, -1, -1), At(To, 1, -1), At(To, 1, 1), At(To, -1, 1), Nw);
    }
    /** A round tube along a way; its corners are bent, not broken. */
    void Pipe(int32 Part, TConstArrayView<FVector3f> Way, float R, int32 Sides)
    {
        TArray<FVector3f> P;
        for (int32 I = 0; I < Way.Num(); ++I)
        {
            if (P.Num() && FVector3f::DistSquared(P.Last(), Way[I]) < 1.e-4f) continue;
            if (I == 0 || I == Way.Num() - 1) { P.Add(Way[I]); continue; }
            FVector3f In = Way[I] - Way[I - 1], On = Way[I + 1] - Way[I];
            const float A = In.Size(), B = On.Size();
            if (A < 1.e-3f || B < 1.e-3f) continue;
            In /= A; On /= B;
            if ((In | On) > .94f) { P.Add(Way[I]); continue; }
            const float D = FMath::Min3(R * 2.4f, A * .45f, B * .45f);
            for (const float T : {0.f, .33f, .67f, 1.f}) P.Add(Way[I] - In * (D * FMath::Square(1.f - T)) + On * (D * FMath::Square(T)));
        }
        if (P.Num() < 2) return;
        FVector3f Side = FVector3f::ZeroVector;
        TArray<FCorner> Last, Ring;
        for (int32 I = 0; I < P.Num(); ++I)
        {
            const FVector3f In = (P[I] - P[FMath::Max(I - 1, 0)]).GetSafeNormal(), On = (P[FMath::Min(I + 1, P.Num() - 1)] - P[I]).GetSafeNormal(), Way3 = (In + On).GetSafeNormal();
            if (Way3.IsNearlyZero()) continue;
            if (Side.IsNearlyZero()) Side = FVector3f::CrossProduct(Way3, FMath::Abs(Way3.Z) < .9f ? FVector3f(0.f, 0.f, 1.f) : FVector3f(0.f, 1.f, 0.f));
            Side = (Side - Way3 * (Side | Way3)).GetSafeNormal();
            const FVector3f Top = FVector3f::CrossProduct(Way3, Side);
            Ring.Reset();
            for (int32 K = 0; K <= Sides; ++K)
            {
                float S, C;
                FMath::SinCos(&S, &C, 2.f * PI * (K % Sides) / Sides);
                const FVector3f N = Side * C + Top * S;
                Ring.Add(Of(P[I] + N * R, N));
            }
            for (int32 K = 0; K < Sides && Last.Num(); ++K) { Tri(Part, Last[K], Ring[K], Ring[K + 1]); Tri(Part, Last[K], Ring[K + 1], Last[K + 1]); }
            Last = Ring;
        }
    }
    UStaticMesh* Make(UObject* Outer, TConstArrayView<UMaterialInterface*> By) const
    {
        FPalmCast Cast;
        FMeshDescription& Mesh = *(Cast.Shape = MakeShared<FMeshDescription>());
        FStaticMeshAttributes Has(Mesh);
        Has.Register();
        auto Uvs = Has.GetVertexInstanceUVs();
        Uvs.SetNumChannels(1);
        auto Where = Has.GetVertexPositions();
        auto Normals = Has.GetVertexInstanceNormals(); auto Tangents = Has.GetVertexInstanceTangents(); auto Hands = Has.GetVertexInstanceBinormalSigns(); auto Colours = Has.GetVertexInstanceColors();
        for (int32 Part = 0; Part < Parts; ++Part)
        {
            if (Index[Part].Num() == 0) continue;
            const FPolygonGroupID Group = Mesh.CreatePolygonGroup();
            Has.GetPolygonGroupMaterialSlotNames()[Group] = FName(*FString::Printf(TEXT("S%d"), Part));
            Cast.Slots.Add(Part);
            TArray<FVertexInstanceID> Of;
            Of.Reserve(Points[Part].Num());
            for (const FCorner& C : Points[Part])
            {
                const FVertexID Id = Mesh.CreateVertex();
                Where[Id] = FVector3f(C.P.Z, -C.P.X, C.P.Y);
                const FVertexInstanceID V = Mesh.CreateVertexInstance(Id);
                Of.Add(V);
                const FVector3f N = FVector3f(C.N.Z, -C.N.X, C.N.Y).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::ForwardVector);
                Normals[V] = N;
                Tangents[V] = FVector3f::CrossProduct(FMath::Abs(N.Z) < .9f ? FVector3f::UpVector : FVector3f::RightVector, N).GetSafeNormal();
                Hands[V] = 1.f;
                Uvs.Set(V, 0, C.Uv);
                Colours[V] = FVector4f(1.f, 1.f, 1.f, 1.f);
            }
            for (int32 I = 0; I + 2 < Index[Part].Num(); I += 3)
            {
                const int32 A = Index[Part][I], B = Index[Part][I + 1], C = Index[Part][I + 2];
                if (A == B || B == C || C == A) continue;
                const FVertexInstanceID Three[] = {Of[A], Of[B], Of[C]};
                Mesh.CreateTriangle(Group, MakeArrayView(Three));
                ++Cast.Tris;
            }
        }
        return Cast.Tris ? Cast.Mesh(Outer, By) : nullptr;
    }
};

/** Which way an outline looks, away from what it goes round, beside each of its edges. */
TArray<FVector2f> Ways(const TArray<FVector2f>& Loop)
{
    TArray<FVector2f> Is;
    for (int32 I = 0; I < Loop.Num(); ++I) { const FVector2f D = Loop[(I + 1) % Loop.Num()] - Loop[I]; Is.Add(FVector2f(D.Y, -D.X).GetSafeNormal()); }
    return Is;
}

UMaterialInstanceDynamic* Paint(UObject* Owner, UTexture2D* Coat, UTexture2D* Shines, const FLinearColor& Tint, float Rough, float Metal)
{
    UMaterialInterface* const Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/World/Materials/M_Palm_Solid.M_Palm_Solid"), nullptr, LOAD_NoWarn | LOAD_Quiet);
    UMaterialInstanceDynamic* const Made = Base && Coat ? UMaterialInstanceDynamic::Create(Base, Owner) : nullptr;
    if (!Made) return nullptr;
    Made->SetTextureParameterValue(TEXT("Albedo"), Coat);
    Made->SetTextureParameterValue(TEXT("EmissiveMap"), Shines ? Shines : Coat);
    Made->SetVectorParameterValue(TEXT("Tint"), Tint);
    Made->SetVectorParameterValue(TEXT("Glow"), FLinearColor::Black);
    Made->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(1.f, 1.f, 0.f, 0.f));
    Made->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor(0.f, 0.f, 0.f, 0.f));
    Made->SetScalarParameterValue(TEXT("Roughness"), Rough);
    Made->SetScalarParameterValue(TEXT("Metallic"), Metal);
    Made->SetScalarParameterValue(TEXT("Opacity"), 1.f);
    Made->SetScalarParameterValue(TEXT("UseSurfaceMask"), 0.f);
    return Made;
}

FLinearColor Mix(const FLinearColor& A, const FLinearColor& B, float T) { FLinearColor C = FMath::Lerp(A, B, T); C.A = 1.f; return C; }
FLinearColor Pure(const FLinearColor& C) { FLinearColor Is = C / FMath::Max(C.GetMax(), .02f); Is.A = 1.f; return Is; }
FLinearColor Times(const FLinearColor& C, float By) { FLinearColor Is = C * By; Is.A = 1.f; return Is; }
}

struct UPalmSignLetters::FStock
{
    struct FLetter
    {
        float Wide = 0.f, Left = 0.f, Right = 0.f;              // the last two: how much closer a neighbour may come
        TArray<TArray<FVector2f>> Outer, Inner, Tubes;
        TArray<uint16> Fill, Back, Ring;                        // in the points of Inner, of Outer, of both
        int32 Place = 0;                                        // in the picture
    };
    TArray<FLetter> Open, Solid;                                // A to Z
    PalmPicture::FSizes Coat, Falloff;
    bool bLetters = false, bPicture = false;
    uint32 Square = 0;                                          // one letter in the picture that was drawn with these outlines

    const FLetter* Of(TCHAR Ch, bool bSolid) const
    {
        const TArray<FLetter>& From = bSolid ? Solid : Open;
        return Ch >= TEXT('A') && Ch <= TEXT('Z') && From.IsValidIndex(Ch - TEXT('A')) ? &From[Ch - TEXT('A')] : nullptr;
    }

    bool Read()
    {
        TArray<uint8> Bytes;
        if (!FFileHelper::LoadFileToArray(Bytes, *(FPaths::ProjectDir() / TEXT("Resources/PalmDetail/Signs/Letters.phl")), FILEREAD_Silent) || Bytes.Num() < 24) return false;
        FMemoryReader In(Bytes);
        uint32 Magic = 0, Sum = 0, Many = 0, Cell = 0;
        float Half = 0.f, Lip = 0.f;
        In << Magic << Sum << Many << Half << Lip << Cell;
        if (Magic != 0x314C4850u || Sum != FCrc::MemCrc32(Bytes.GetData() + 8, Bytes.Num() - 8) || Many != 52) return false;
        Square = Cell;
        for (uint32 K = 0; K < Many; ++K)
        {
            uint32 Ch = 0, Weight = 0, Loops[3] = {}, Corners[3] = {};
            FLetter L;
            In << Ch << Weight << L.Wide << L.Left << L.Right << Loops[0] << Loops[1] << Loops[2] << Corners[0] << Corners[1] << Corners[2];
            if (Ch != uint32('A') + K % 26 || Weight != K / 26 || Loops[0] > 8 || Loops[1] > 8 || Loops[2] > 8) return false;
            L.Place = int32(K % 26);
            TArray<TArray<FVector2f>>* const Into[] = {&L.Outer, &L.Inner, &L.Tubes};
            for (int32 G = 0; G < 3; ++G) for (uint32 J = 0; J < Loops[G]; ++J)
            {
                uint32 Points = 0;
                In << Points;
                if (Points < 2 || Points > 4000 || In.Tell() + int64(Points) * 8 > Bytes.Num()) return false;
                TArray<FVector2f>& Loop = Into[G]->AddDefaulted_GetRef();
                Loop.SetNumUninitialized(Points);
                In.Serialize(Loop.GetData(), Points * 8);
            }
            int32 Outer = 0, Inner = 0;
            for (const auto& Each : L.Outer) Outer += Each.Num();
            for (const auto& Each : L.Inner) Inner += Each.Num();
            TArray<uint16>* const Tris3[] = {&L.Fill, &L.Back, &L.Ring};
            const int32 Most[] = {Inner, Outer, Outer + Inner};
            for (int32 G = 0; G < 3; ++G)
            {
                if (Corners[G] % 3 || Corners[G] > 60000 || In.Tell() + int64(Corners[G]) * 2 > Bytes.Num()) return false;
                Tris3[G]->SetNumUninitialized(Corners[G]);
                In.Serialize(Tris3[G]->GetData(), Corners[G] * 2);
                for (const uint16 I : *Tris3[G]) if (I >= Most[G]) return false;
            }
            (Weight ? Solid : Open).Add(MoveTemp(L));
        }
        return !In.IsError();
    }

    void Paint()
    {
        // Enamel that has seen some summers: nearly white, a little cloudy, with runs from above.
        constexpr int32 Side = 256;
        TArray<FColor> Dots;
        Dots.SetNumUninitialized(Side * Side);
        const auto Wave = [](float X, float Y, int32 Cells, uint32 Salt)
        {
            const float U = X * Cells, V = Y * Cells;
            const int32 I = FMath::FloorToInt32(U), J = FMath::FloorToInt32(V);
            const auto At = [&](int32 A, int32 B) { return Dice(uint32((B % Cells + Cells) % Cells * 4096 + (A % Cells + Cells) % Cells), Salt); };
            const float S = FMath::SmoothStep(0.f, 1.f, U - I), T = FMath::SmoothStep(0.f, 1.f, V - J);
            return FMath::Lerp(FMath::Lerp(At(I, J), At(I + 1, J), S), FMath::Lerp(At(I, J + 1), At(I + 1, J + 1), S), T);
        };
        for (int32 Y = 0; Y < Side; ++Y) for (int32 X = 0; X < Side; ++X)
        {
            const float U = (X + .5f) / Side, V = (Y + .5f) / Side;
            float Is = .93f - .07f * Wave(U, V, 6, 1) - .05f * Wave(U, V, 23, 2) - .10f * FMath::Square(Wave(U, V * .08f, 48, 3)) * Wave(U, V, 5, 4);
            if (Wave(U, V, 90, 5) > .965f) Is -= .16f;
            const uint8 C = uint8(FMath::Clamp(Is, .3f, 1.f) * 255.f);
            Dots[Y * Side + X] = FColor(uint8(C * .965f), C, C);
        }
        for (FColor& C : Dots) C = FColor(C.R, C.G, uint8(C.B * .97f));
        PalmPicture::Shrink(MoveTemp(Dots), Side, Side, PalmPicture::EUse::Colour, Coat);

        FImage Image;
        if (!FImageUtils::LoadImage(*(FPaths::ProjectDir() / TEXT("Resources/PalmDetail/Signs/Letters_glow.png")), Image) || Square < 16 || Square > 256 || Image.SizeX != int32(Square) * Across || Image.SizeY != int32(Square) * Down || Image.NumSlices != 1) return;
        if (Image.Format != ERawImageFormat::BGRA8) Image.ChangeFormat(ERawImageFormat::BGRA8, Image.GammaSpace);
        TArray<FColor> Lit;
        Lit.Append(Image.AsBGRA8().GetData(), int64(Image.SizeX) * Image.SizeY);
        // It says how much light there is; the picture is read as a colour.
        for (FColor& C : Lit) { const uint8 V = uint8(FMath::Pow(C.R / 255.f, 1.f / 2.2f) * 255.f); C = FColor(V, V, V); }
        PalmPicture::Shrink(MoveTemp(Lit), Image.SizeX, Image.SizeY, PalmPicture::EUse::Colour, Falloff);
        bPicture = Falloff.Mips.Num() > 0;
    }
};

namespace
{
typedef UPalmSignLetters::FStock FStock;

/** One letter. X, Y: the foot of its left edge; it goes from Back out to Front. */
void Mould(FShape& On, const FStock::FLetter& L, bool bSolid, double X, double Y, double Cap, double Back, double Front)
{
    const auto At = [&](const FVector2f& P, double O) { return FVector3f(float(X + P.X * Cap), float(Y + P.Y * Cap), float(O)); };
    const double Bevel = bSolid ? FMath::Min(.012 * Cap * 1.3, (Front - Back) * .4) : 0.;
    const double Floor = Back + 1.2;
    const auto Fence = [&](const TArray<FVector2f>& Loop, double From, double To, float Way, int32 Part, bool bLit)
    {
        const TArray<FVector2f> N = Ways(Loop);
        const int32 Many = Loop.Num();
        for (int32 I = 0; I < Many; ++I)
        {
            const int32 J = (I + 1) % Many;
            const FVector2f& Was = N[(I + Many - 1) % Many], &Then = N[J];
            const FVector2f A = (Was | N[I]) > .82f ? (Was + N[I]).GetSafeNormal() : N[I], B = (Then | N[I]) > .82f ? (Then + N[I]).GetSafeNormal() : N[I];
            const FVector3f Na(A.X * Way, A.Y * Way, 0.f), Nb(B.X * Way, B.Y * Way, 0.f);
            // One way of lying for the whole piece, or the picture tears at a round corner.
            const FVector3f Flat(N[I].X * Way, N[I].Y * Way, 0.f);
            const auto Of = [&](const FVector2f& P, double O, const FVector3f& Looks)
            {
                FShape::FCorner C{At(P, O), Looks, FVector2f::ZeroVector};
                C.Uv = bLit ? FVector2f(float((L.Place % Across + ((L.Wide <= 1.f ? P.X + (1.f - L.Wide) * .5f : P.X / L.Wide) + Pad) / Span) / Across), float((L.Place / Across + (1. - P.Y + Pad) / Span) / Down)) : FShape::Lies(C.P, Flat);
                return C;
            };
            const FShape::FCorner P = Of(Loop[I], From, Na), Q = Of(Loop[J], From, Nb), R = Of(Loop[J], To, Nb), S = Of(Loop[I], To, Na);
            On.Tri(Part, P, Q, R);
            On.Tri(Part, P, R, S);
        }
    };
    for (const auto& Loop : L.Outer) Fence(Loop, Back, Front - Bevel, 1.f, Skin, false);

    TArray<FVector2f> Outer, Inner, Leans;
    for (const auto& Loop : L.Outer) Outer.Append(Loop);
    for (const auto& Loop : L.Inner) Inner.Append(Loop);
    for (const auto* const Set : {&L.Outer, &L.Inner}) for (const auto& Loop : *Set)
    {
        const TArray<FVector2f> N = Ways(Loop);
        for (int32 I = 0; I < Loop.Num(); ++I) Leans.Add((N[I] + N[(I + Loop.Num() - 1) % Loop.Num()]).GetSafeNormal());
    }
    const FVector3f Ahead(0.f, 0.f, 1.f), Behind(0.f, 0.f, -1.f);
    for (int32 I = 0; I + 2 < L.Back.Num(); I += 3)
        On.Tri(Skin, FShape::Of(At(Outer[L.Back[I]], Back), Behind), FShape::Of(At(Outer[L.Back[I + 1]], Back), Behind), FShape::Of(At(Outer[L.Back[I + 2]], Back), Behind));
    for (int32 I = 0; I + 2 < L.Ring.Num(); I += 3)
    {
        FShape::FCorner C[3];
        for (int32 K = 0; K < 3; ++K)
        {
            const int32 Is = L.Ring[I + K];
            const bool bIn = Is >= Outer.Num();
            const FVector2f& P = bIn ? Inner[Is - Outer.Num()] : Outer[Is];
            C[K] = FShape::Of(At(P, bIn ? Front : Front - Bevel), bSolid ? FVector3f(Leans[Is].X * .72f, Leans[Is].Y * .72f, .69f) : Ahead);
            C[K].Uv = FShape::Lies(C[K].P, Ahead);
        }
        On.Tri(bSolid ? Face : Skin, C[0], C[1], C[2]);
    }
    const double Bed = bSolid ? Front : Floor;
    const auto Inside = [&](const FVector2f& P)
    {
        FShape::FCorner C = FShape::Of(At(P, Bed), Ahead);
        if (!bSolid) C.Uv = FVector2f(float((L.Place % Across + ((L.Wide <= 1.f ? P.X + (1.f - L.Wide) * .5f : P.X / L.Wide) + Pad) / Span) / Across), float((L.Place / Across + (1. - P.Y + Pad) / Span) / Down));
        return C;
    };
    for (int32 I = 0; I + 2 < L.Fill.Num(); I += 3) On.Tri(Face, Inside(Inner[L.Fill[I]]), Inside(Inner[L.Fill[I + 1]]), Inside(Inner[L.Fill[I + 2]]));
    if (bSolid) return;

    for (const auto& Loop : L.Inner) Fence(Loop, Floor, Front, -1.f, Face, true);
    const float R = float(FMath::Clamp(.021 * Cap, .6, 2.4));
    const double Axis = Floor + (Front - Floor) * .62;
    for (const auto& Way : L.Tubes)
    {
        TArray<FVector3f> Path;
        Path.Add(At(Way[0], Floor));
        for (const FVector2f& P : Way) Path.Add(At(P, Axis));
        Path.Add(At(Way.Last(), Floor));
        On.Pipe(Glass, Path, R, Cap > 40. ? 8 : 6);
        // The boots over the ends, where the wire comes in.
        for (const FVector2f& P : {Way[0], Way.Last()})
        {
            const FVector3f Boot[] = {At(P, Floor), At(P, Floor + (Axis - Floor) * .5)};
            On.Pipe(Steel, Boot, R * 1.45f, 6);
        }
    }
}
}

void UPalmSignLetters::Clear()
{
    if (Reading.IsValid()) Reading.Wait();
    Reading = {};
    UPalmMapBeachOursSigns* const Names = GetWorld() ? GetWorld()->GetSubsystem<UPalmMapBeachOursSigns>() : nullptr;
    for (const FSign& Each : Signs) if (Names && Each.Plane.IsValid()) Names->Cover(Each.Plane.Get(), false);
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr; Coat = nullptr; Falloff = nullptr; Steel = nullptr;
    Kept.Reset(); Stock.Reset(); Signs.Reset(); Done.Reset(); Blocks.Reset(); Things.Reset();
    Stage = EStage::Waits;
    LevelNow = Next = Waited = Ticks = Moved = Letters = Tris = Asked = 0;
    FMemory::Memzero(Count);
    bSaid = false;
    Seconds = 0.;
}

void UPalmSignLetters::Deinitialize()
{
    if (Reading.IsValid()) Reading.Wait();
    Super::Deinitialize();
}

// Our own shapes higher up on the houses, and all sorts of small things, stop no ray. They are looked for once, near the signs only.
bool UPalmSignLetters::Gather()
{
    UWorld* const World = GetWorld();
    const UPalmMapBeachOursSigns* const Names = World->GetSubsystem<UPalmMapBeachOursSigns>();
    if (!Names || LevelNow >= World->GetNumLevels()) return true;
    const ULevel* const Level = World->GetLevel(LevelNow);
    if (!Level || Next >= Level->Actors.Num()) { ++LevelNow; Next = 0; return false; }
    TArray<FBox> Near;
    for (const FFace& Face : Names->Faces())
    {
        FBox Box(ForceInit);
        for (int32 C = 0; C < 8; ++C) Box += Face.Middle + Face.Right * ((C & 1 ? .5 : -.5) * Face.Wide + (C & 1 ? 60. : -60.)) + Face.Up * ((C & 2 ? .5 : -.5) * Face.High + (C & 2 ? 60. : -110.)) + Face.Out * (C & 4 ? 70. : -Face.Back - 110.);
        Near.Add(Box);
    }
    TInlineComponentArray<UStaticMeshComponent*> Found;
    for (int32 Left = 2500; Left > 0 && Next < Level->Actors.Num(); --Left)
    {
        const AActor* const Actor = Level->Actors[Next++];
        if (!IsValid(Actor) || Actor == Holder || Actor == Names->Carrier() || Actor->IsHidden()) continue;
        Found.Reset();
        Actor->GetComponents(Found);
        for (const UStaticMeshComponent* const Part : Found)
        {
            if (!Part || !Part->IsRegistered() || !Part->IsVisible() || !Part->GetStaticMesh() || CollisionEnabledHasQuery(Part->GetCollisionEnabled())) continue;
            const FBox Around = Part->Bounds.GetBox();
            if (!Near.ContainsByPredicate([&](const FBox& Box) { return Box.Intersect(Around); })) continue;
            const FName Name = Part->GetStaticMesh()->GetFName();
            const bool bRound = Name == TEXT("Cylinder");
            if (bRound || Name == TEXT("Cube"))
            {
                const UInstancedStaticMeshComponent* const Many = ::Cast<UInstancedStaticMeshComponent>(Part);
                for (int32 I = 0; I < (Many ? Many->GetInstanceCount() : 1); ++I)
                {
                    FTransform At = Part->GetComponentTransform();
                    if (Many && !Many->GetInstanceTransform(I, At, true)) continue;
                    const FBoxSphereBounds Own = Part->GetStaticMesh()->GetBounds();
                    if (!Near.ContainsByPredicate([&](const FBox& Box) { return Box.Intersect(Own.TransformBy(At).GetBox()); })) continue;
                    FBlock& Is = Blocks.AddDefaulted_GetRef();
                    Is.Half = Own.BoxExtent * At.GetScale3D().GetAbs();
                    Is.At = FTransform(At.GetRotation(), At.TransformPosition(Own.Origin));
                    Is.bRound = bRound;
                }
                continue;
            }
            // Cards that only shine are not in the way.
            UMaterialInterface* const Wears = Part->GetMaterial(0);
            if (Part->Bounds.SphereRadius < 6. || Part->Bounds.SphereRadius > 420. || (Wears && Wears->GetBaseMaterial() && Wears->GetBaseMaterial()->GetName().Contains(TEXT("Glow"))) || Part->IsA<UInstancedStaticMeshComponent>()) continue;
            Things.Add(Around);
        }
    }
    return false;
}

// bWall: chairs, lamps and other knick-knacks are looked through.
bool UPalmSignLetters::Ray(FTouch& Is, const FVector& A, const FVector& B, bool bWall) const
{
    Is = {};
    const FVector Way = (B - A).GetSafeNormal();
    const double Long = FVector::Dist(A, B);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmSignLetters), true);
    FHitResult Hit;
    for (int32 K = 0; K < 10 && GetWorld()->LineTraceSingleByObjectType(Hit, A, B, FCollisionObjectQueryParams(ECC_WorldStatic), Query); ++K)
    {
        const UStaticMeshComponent* const Part = ::Cast<UStaticMeshComponent>(Hit.GetComponent());
        if (Part && Part->IsVisible() && Part->GetStaticMesh())
        {
            FVector Scale = Part->GetComponentScale();
            if (const UInstancedStaticMeshComponent* const Many = ::Cast<UInstancedStaticMeshComponent>(Part)) { FTransform At; if (Many->GetInstanceTransform(Hit.Item, At, true)) Scale = At.GetScale3D(); }
            if (!bWall || (Part->GetStaticMesh()->GetBounds().BoxExtent * Scale.GetAbs()).GetMax() >= 45.) { Is.Away = FMath::Max(Hit.Distance, 0.f); Is.Out = Hit.ImpactNormal; break; }
        }
        if (!Hit.GetComponent()) break;
        Query.AddIgnoredComponent(Hit.GetComponent());
    }
    for (const FBlock& Block : Blocks)
    {
        if (bWall && Block.Half.GetMax() < 45.) continue;
        const FVector P = Block.At.InverseTransformPositionNoScale(A), D = Block.At.InverseTransformVectorNoScale(Way);
        double From = 0., To = Is.Away < 0. ? Long : Is.Away;
        FVector N = -D;
        bool bMiss = false;
        for (int32 X = Block.bRound ? 2 : 0; X < 3 && !bMiss; ++X)
        {
            if (FMath::Abs(D[X]) < 1.e-6) { bMiss = FMath::Abs(P[X]) > Block.Half[X]; continue; }
            const double S = D[X] > 0. ? -1. : 1., In = (S * Block.Half[X] - P[X]) / D[X], On = (-S * Block.Half[X] - P[X]) / D[X];
            if (In > From) { From = In; N = FVector::ZeroVector; N[X] = S; }
            To = FMath::Min(To, On);
        }
        if (!bMiss && Block.bRound)
        {
            const FVector2D Size(1. / FMath::Max(Block.Half.X, .01), 1. / FMath::Max(Block.Half.Y, .01)), O(P.X * Size.X, P.Y * Size.Y), G(D.X * Size.X, D.Y * Size.Y);
            const double Qa = G | G, Qb = O | G, Qc = (O | O) - 1., Root = Qb * Qb - Qa * Qc;
            if (Qa < 1.e-10) bMiss = Qc > 0.;
            else if (Root <= 0.) bMiss = true;
            else
            {
                const double In = (-Qb - FMath::Sqrt(Root)) / Qa, On = (-Qb + FMath::Sqrt(Root)) / Qa;
                if (In > From) { From = In; const FVector2D E = (O + G * In) * Size; N = FVector(E.X, E.Y, 0.).GetSafeNormal(); }
                To = FMath::Min(To, On);
            }
        }
        if (bMiss || From >= To) continue;
        Is.Away = From;
        Is.Out = Block.At.TransformVectorNoScale(N);
    }
    return Is.Away >= 0.;
}

bool UPalmSignLetters::Lay(const FFace& F, FPlan& Plan) const
{
    const TCHAR Space = TEXT(' ');
    double Sum = 0., Widest = 0.;
    const int32 Many = F.Words.Len();
    TArray<const FStock::FLetter*> Of;
    for (int32 I = 0; I < Many; ++I)
    {
        Of.Add(Stock->Of(F.Words[I], F.bBoard));
        if (!Of[I] && F.Words[I] != Space) return false;
        Sum += Of[I] ? Of[I]->Wide : .30;
        Widest = FMath::Max(Widest, Of[I] ? double(Of[I]->Wide) : 0.);
        if (I && Of[I] && Of[I - 1]) Sum -= Of[I - 1]->Right + Of[I]->Left;
    }
    if (Many == 0 || Widest <= 0.) return false;
    Plan.Cap = F.Cap;
    if (F.bUpright)
    {
        const double Pitch = F.High * .96 / Many;
        Plan.Cap = FMath::Min3(F.Cap * 1.1, Pitch * .78, F.Wide * .88 / Widest);
        for (int32 I = 0; I < Many; ++I) if (Of[I]) Plan.Spots.Add({F.Words[I], -.5 * Of[I]->Wide * Plan.Cap, F.High * .48 - Pitch * (I + .5) - Plan.Cap * .5, Of[I]->Wide * Plan.Cap});
    }
    else
    {
        const double Target = F.Wide * F.Share, Least = .13, Most = F.bBoard ? .32 : .62;
        const int32 Gaps = Many - 1;
        Plan.Cap = FMath::Min(Plan.Cap, Target / (Sum + Gaps * Least));
        const double Gap = Gaps ? FMath::Clamp((Target / Plan.Cap - Sum) / Gaps, Least, Most) : 0.;
        double X = -.5 * (Sum + Gap * Gaps) * Plan.Cap;
        for (int32 I = 0; I < Many; ++I)
        {
            if (I) X += (Gap - (Of[I] && Of[I - 1] ? Of[I - 1]->Right + Of[I]->Left : 0.)) * Plan.Cap;
            const double Wide = (Of[I] ? Of[I]->Wide : .30) * Plan.Cap;
            if (Of[I]) Plan.Spots.Add({F.Words[I], X, -.5 * Plan.Cap, Wide});
            X += Wide;
        }
    }
    Plan.Deep = F.bBoard ? FMath::Clamp(.10 * Plan.Cap, 2.5, 6.) : FMath::Clamp(.17 * Plan.Cap, 5., 24.);
    Plan.Back = F.bBoard ? 1.1 : -.45 * Plan.Deep;
    return true;
}

UPalmSignLetters::EHold UPalmSignLetters::Hold(const FFace& F, FPlan& Plan) const
{
    double Left = -.5 * F.Wide, Right = .5 * F.Wide, Low = -.5 * F.High, Top = .5 * F.High;
    if (!F.bBoard)
    {
        Left = Plan.Spots[0].X; Right = Left; Low = Plan.Spots[0].Y; Top = Low;
        for (const FSpot& Each : Plan.Spots) { Left = FMath::Min(Left, Each.X); Right = FMath::Max(Right, Each.X + Each.Wide); Low = FMath::Min(Low, Each.Y); Top = FMath::Max(Top, Each.Y + Plan.Cap); }
    }
    const auto At = [&](double X, double Y, double O) { return F.Middle + F.Right * X + F.Up * (Y + Plan.Lift) + F.Out * O; };
    const double Front = Plan.Back + Plan.Deep, Rear = F.bBoard ? -F.Back : Plan.Back;
    FTouch Is;

    // Nothing may stand before them: a canopy, a string of lamps, a box that cools a room, a post.
    FBox Room(ForceInit);
    for (int32 C = 0; C < 8; ++C) Room += At(C & 1 ? Right : Left, C & 2 ? Top - 2. : Low + 2., C & 4 ? Front + (F.bBoard ? 3. : 25.) : F.bBoard ? .5 : Rear + 1.);
    if (Things.ContainsByPredicate([&](const FBox& Box) { return Box.Intersect(Room); })) return Blocked;
    for (const FSpot& Each : Plan.Spots) for (const double Y : {.12, .5, .88})
        if (Ray(Is, At(Each.X + Each.Wide * .5, Each.Y + Plan.Cap * Y, Front + (F.bBoard ? Beside : Before)), At(Each.X + Each.Wide * .5, Each.Y + Plan.Cap * Y, Front + .5), false)) return Blocked;

    // What is behind each letter, and behind the four corners.
    double Nearest = -1.e9;
    int32 Felt = 0;
    const auto Feel = [&](double X, double Y)
    {
        if (!Ray(Is, At(X, Y, Front), At(X, Y, Rear - Farthest), true) || (Is.Out | F.Out) < .55) return FTouch();
        Nearest = FMath::Max(Nearest, Front - Is.Away);
        return Is;
    };
    for (const FSpot& Each : Plan.Spots) { Plan.Behind.Add(Feel(Each.X + Each.Wide * .5, Each.Y + Plan.Cap * .5)); Felt += Plan.Behind.Last().Away >= 0.; }
    int32 Corners = 0;
    const double In = FMath::Min(6., .1 * (Right - Left));
    for (int32 C = 0; C < 4; ++C) Corners += Feel(C & 1 ? Right - In : Left + In, C & 2 ? Top - 4. : Low + 4.).Away >= 0.;
    const double Rail = 3.6, Clear = F.bBoard ? 0. : 5.;
    if (Corners == 4 && Felt * 4 >= Plan.Spots.Num() * 3)
    {
        // Out from what the wall wears: frames and sills stand out some centimetres.
        if (!F.bBoard && Nearest > Rear - Rail - Clear)
        {
            const double Out = Nearest + Rail + Clear - Rear;
            if (Out > 40.) return Blocked;
            Plan.Back += Out;
            for (FTouch& Each : Plan.Behind) if (Each.Away >= 0.) Each.Away += Out;
        }
        const double From = F.bBoard ? Rear : Plan.Back - Rail;
        const bool bTall = Top - Low > Right - Left;
        const int32 Many = FMath::Clamp(FMath::RoundToInt32((bTall ? Top - Low : Right - Left) / 150.), 1, 8);
        for (int32 K = 0; K <= Many; ++K) for (const double S : {.24, .76})
        {
            const double Along = FMath::Lerp(.03, .97, double(K) / Many), X = FMath::Lerp(Left, Right, bTall ? S : Along), Y = FMath::Lerp(Low, Top, bTall ? Along : S);
            if (!Ray(Is, At(X, Y, From), At(X, Y, From - Farthest - 20.), true)) continue;
            Plan.Reach = FMath::Max(Plan.Reach, Is.Away);
            if (Is.Away > 1.5) Plan.Arms.Add({FVector(X, Y, From), FVector(X, Y, From - Is.Away)});
        }
        return OnWall;
    }

    // A name that stands on the edge of a canopy or of a roof.
    if (!F.bUpright)
    {
        const double Foot = Low - (F.bBoard ? 0. : 4.);
        const int32 Many = FMath::Clamp(FMath::RoundToInt32((Right - Left) / 120.), 1, 10);
        for (const double O : {.5 * (Front + Rear), Rear - 5., Rear - 14., Rear - 26., Rear - 40.})
        {
            TArray<FArm> Feet;
            double Highest = -1.e9;
            for (int32 K = 0; K <= Many; ++K)
            {
                const double X = FMath::Lerp(Left + 5., Right - 5., double(K) / Many);
                if (!Ray(Is, At(X, Foot + 16., O), At(X, Foot - Farthest, O), true) || (Is.Out | F.Up) < .7) break;
                const double Y = Foot + 16. - Is.Away;
                Highest = FMath::Max(Highest, Y);
                Feet.Add({FVector(X, Foot, O), FVector(X, Y, O)});
            }
            if (Feet.Num() <= Many) continue;
            // The rail does not lie in the slab.
            const double Up = FMath::Max(0., Highest + 1.5 - Foot);
            if (Up > 0. && F.bBoard) continue;
            Plan.Lift += Up;
            for (FArm& Each : Feet) { Each.To.Y -= Up; Plan.Reach = FMath::Max(Plan.Reach, Each.At.Y - Each.To.Y); }
            Plan.Arms = MoveTemp(Feet);
            for (const FArm& Each : Plan.Arms)
            {
                // Tied to the wall where that is near, else a brace that goes down behind.
                const double Back = Rear - FMath::Clamp(.55 * (Top - Low), 18., 90.), Y = Low + (Top - Low) * .76, X = Each.At.X;
                if (Ray(Is, At(X, Y, Rear - Rail), At(X, Y, Rear - Farthest), true)) { Plan.Braces.Add({FVector(X, Y, Rear - Rail), FVector(X, Y, Rear - Rail - Is.Away)}); continue; }
                if (Ray(Is, At(X, Low + 12., Rear), At(X, Low + 12., Back - 8.), false)) continue;
                if (Ray(Is, At(Each.At.X, Low + 12., Back), At(Each.At.X, Each.To.Y - 25., Back), true) && (Is.Out | F.Up) > .7)
                    Plan.Braces.Add({FVector(Each.At.X, Y, Rear - Rail), FVector(Each.At.X, Low + 12. - Is.Away, Back)});
            }
            return OnLedge;
        }
    }

    // One that juts out from the house, and is read from both sides.
    if (F.bBoard) for (const double S : {-1., 1.})
    {
        TArray<FArm> Two;
        for (const double Y : {.32 * F.High, -.32 * F.High})
        {
            const double X = S * .5 * F.Wide, O = -.5 * F.Back;
            if (!Ray(Is, At(X - S * 3., Y, O), At(X + S * Farthest, Y, O), true) || (Is.Out | F.Right) * S > -.6) break;
            Plan.Reach = FMath::Max(Plan.Reach, Is.Away - 3.);
            if (Is.Away > 4.) Two.Add({FVector(X, Y, O), FVector(X + S * (Is.Away - 3.), Y, O)}); else Two.Add({FVector(X, Y, O), FVector(X, Y, O)});
        }
        if (Two.Num() == 2) { if (F.Face == 0) Plan.Arms = MoveTemp(Two); return OnSide; }       // both faces share one box
    }
    return NoHold;
}

void UPalmSignLetters::Put(const FFace& F)
{
    UPalmMapBeachOursSigns* const Names = GetWorld()->GetSubsystem<UPalmMapBeachOursSigns>();
    Done.Add(F.Plane);
    ++Asked;
    FPlan Plan;
    if (F.Cap < 12.) Plan.How = TooSmall;
    else if (!Lay(F, Plan)) Plan.How = NoLetter;
    else if (!CVarLettersHold.GetValueOnGameThread()) Plan.How = OnWall;
    else
    {
        const FPlan Plain = Plan;
        EHold First = Holds;
        for (const double Lift : {0., .22, .45, -.22})
        {
            if (Lift != 0. && F.bBoard) break;          // its box stays where it is
            Plan = Plain;
            Plan.Lift = Lift * Plan.Cap;
            Plan.How = Hold(F, Plan);
            if (First == Holds) First = Plan.How;
            if (Plan.How <= OnSide) break;
        }
        if (Plan.How > OnSide) Plan.How = First;
        else Moved += Plan.Lift != 0.;
    }
    ++Count[Plan.How];
    const bool bPut = Plan.How <= OnSide;
    int32 Made3 = 0;
    if (bPut)
    {
        FShape Shape;
        const double Front = Plan.Back + Plan.Deep, Rail = 1.8, RailAt = Plan.Back - Rail;
        double Left = 1.e9, Right = -1.e9, Low = 1.e9, Top = -1.e9;
        for (const FSpot& Each : Plan.Spots)
        {
            Mould(Shape, *Stock->Of(Each.Ch, F.bBoard), F.bBoard, Each.X, Each.Y, Plan.Cap, Plan.Back, Front);
            Left = FMath::Min(Left, Each.X); Right = FMath::Max(Right, Each.X + Each.Wide); Low = FMath::Min(Low, Each.Y); Top = FMath::Max(Top, Each.Y + Plan.Cap);
        }
        const auto Plate = [&](const FVector& At, const FVector& Way, double Half) { Shape.Bar(::Steel, At, At - Way * 1.2, Half, Half); };
        if (F.bBoard)
        {
            const double W = .5 * F.Wide, H = .5 * F.High, Rim = FMath::Clamp(.035 * FMath::Min(F.Wide, F.High), 1.2, 4.), Out = 3.2;
            const auto P = [&](double X, double Y, double O) { return FVector3f(float(X), float(Y), float(O)); };
            Shape.Quad(::Board, P(-W, H, 1.2), P(W, H, 1.2), P(W, -H, 1.2), P(-W, -H, 1.2), FVector3f(0.f, 0.f, 1.f));
            Shape.Bar(Skin, FVector(-W - .6, H - Rim + .6, .5 * Out), FVector(W + .6, H - Rim + .6, .5 * Out), .5 * Out, Rim);
            Shape.Bar(Skin, FVector(-W - .6, Rim - H - .6, .5 * Out), FVector(W + .6, Rim - H - .6, .5 * Out), .5 * Out, Rim);
            Shape.Bar(Skin, FVector(Rim - W - .6, 2. * Rim - H, .5 * Out), FVector(Rim - W - .6, H - 2. * Rim, .5 * Out), Rim, .5 * Out);
            Shape.Bar(Skin, FVector(W - Rim + .6, 2. * Rim - H, .5 * Out), FVector(W - Rim + .6, H - 2. * Rim, .5 * Out), Rim, .5 * Out);
        }
        else if (F.bUpright)
            for (const double S : {.24, .76}) Shape.Bar(::Steel, FVector(FMath::Lerp(Left, Right, S), Low + .1 * Plan.Cap, RailAt), FVector(FMath::Lerp(Left, Right, S), Top - .1 * Plan.Cap, RailAt), Rail, Rail);
        else
            for (const double S : {.24, .76}) Shape.Bar(::Steel, FVector(Left + .03 * Plan.Cap, FMath::Lerp(Low, Top, S), RailAt), FVector(Right - .03 * Plan.Cap, FMath::Lerp(Low, Top, S), RailAt), Rail, Rail);
        if (Plan.How == OnLedge)
        {
            const double O = Plan.Arms[0].At.Z;
            if (!F.bBoard) Shape.Bar(::Steel, FVector(Left + 2., Low - 2., O), FVector(Right - 2., Low - 2., O), 2., 2.);
            for (const FArm& Each : Plan.Arms)
            {
                Shape.Bar(::Steel, Each.At + FVector(0., 2., 0.), Each.To, 1.8, 1.8);
                Plate(Each.To + FVector(0., 1.2, 0.), FVector(0., 1., 0.), 6.);
                // From the foot rail up to the others, behind the letters.
                if (!F.bBoard) { Shape.Bar(::Steel, FVector(Each.At.X, Low - 2., RailAt), FVector(Each.At.X, FMath::Lerp(Low, Top, .78), RailAt), 1.5, 1.5); if (FMath::Abs(O - RailAt) > 4.) Shape.Bar(::Steel, FVector(Each.At.X, Low - 2., RailAt), FVector(Each.At.X, Low - 2., O), 1.5, 1.5); }
            }
            for (const FArm& Each : Plan.Braces)
            {
                const bool bTie = FMath::Abs(Each.At.Y - Each.To.Y) < .1;
                const FVector Way = bTie ? FVector(0., 0., 1.) : FVector(0., 1., 0.);
                Shape.Bar(::Steel, Each.At, Each.To, 1.2, 1.2);
                Plate(Each.To + Way * 1.2, Way, 5.);
            }
        }
        else for (const FArm& Each : Plan.Arms)
        {
            const FVector Way = (Each.At - Each.To).GetSafeNormal();
            if (Way.IsNearlyZero()) continue;
            Shape.Bar(::Steel, Each.At, Each.To, 1.5, 1.5);
            Plate(Each.To + Way * 1.2, Way, 6.);
        }

        // A white floor that throws the light of the tube back, in a dark coat of its colour; by day the glass is milk.
        FSign& Sign = Signs.AddDefaulted_GetRef();
        const FLinearColor Hue = Pure(F.bBoard ? F.Paint : F.Colour);
        UMaterialInstanceDynamic* By[Parts] = {};
        By[Skin] = Paint(this, Coat, nullptr, F.bBoard ? Mix(Times(F.Paint, .62f), FLinearColor(.05f, .05f, .05f), .25f) : Mix(Times(Hue, .17f), FLinearColor(.02f, .022f, .026f), .35f), .36f, .15f);
        By[::Face] = Paint(this, Coat, F.bBoard ? nullptr : Falloff.Get(), F.bBoard ? F.Paint : Mix(FLinearColor(.74f, .72f, .66f), Hue, .10f), F.bBoard ? .30f : .48f, 0.f);
        By[Glass] = F.bBoard ? nullptr : Paint(this, Coat, nullptr, Mix(FLinearColor(.84f, .85f, .84f), Hue, .20f), .10f, 0.f);
        By[::Board] = F.bBoard ? Paint(this, Coat, nullptr, F.Ground, .42f, 0.f) : nullptr;
        By[::Steel] = Steel;
        for (int32 K = 0; K < ::Steel; ++K) if (By[K]) Kept.Add(By[K]);
        UStaticMesh* const Mesh = Shape.Make(this, TArray<UMaterialInterface*>{By[0], By[1], By[2], By[3], By[4]});
        if (!Mesh) { Signs.Pop(); return; }
        Kept.Add(Mesh);
        Made3 = Shape.Tris;
        Tris += Made3;
        Letters += Plan.Spots.Num();
        const auto Part = [&](UStaticMesh* Of, const FTransform& At)
        {
            UStaticMeshComponent* const Is = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
            Holder->AddInstanceComponent(Is);
            Is->SetMobility(EComponentMobility::Movable);
            Is->SetStaticMesh(Of);
            Is->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Is->SetGenerateOverlapEvents(false);
            Is->SetCanEverAffectNavigation(false);
            Is->SetReceivesDecals(false);
            Is->SetVisibleInRayTracing(false);
            Is->bAffectDistanceFieldLighting = false;
            Is->SetupAttachment(Holder->GetRootComponent());
            Is->SetRelativeTransform(At);
            return Is;
        };
        const FVector Middle = F.Middle + F.Up * Plan.Lift;
        UStaticMeshComponent* const Body = Part(Mesh, FTransform(FRotationMatrix::MakeFromXZ(F.Out, F.Up).ToQuat(), Middle));
        Body->SetCastShadow(true);
        Body->RegisterComponent();
        Sign.Plane = F.Plane; Sign.Body = Body;
        Sign.Tube = By[Glass]; Sign.Floor = By[::Face]; Sign.Ground = By[::Board];
        if (F.bBoard) { Sign.FloorGlow = Times(F.Paint, F.PaintGlow); Sign.GroundGlow = Times(F.Ground, .45f * F.Glow); }
        else { Sign.TubeGlow = Times(Mix(F.Colour, FLinearColor(1.f, 1.f, 1.f), .06f), F.Glow); Sign.FloorGlow = Times(F.Colour, .17f * F.Glow); }

        // What they throw on the wall: cards that shine, as behind the other tubes of the street.
        UMaterialInterface* const Wash = F.bBoard ? nullptr : LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/BlastFx/Materials/M_PalmGlow.M_PalmGlow"), nullptr, LOAD_NoWarn | LOAD_Quiet);
        FPalmTiny Cards;
        for (int32 I = 0; Wash && I < Plan.Behind.Num(); ++I)
        {
            const FTouch& Wall = Plan.Behind[I];
            if (Wall.Away < 0.) continue;
            const FSpot& Each = Plan.Spots[I];
            const FVector At = F.Right * (Each.X + Each.Wide * .5) + F.Up * (Each.Y + Plan.Cap * .5) + F.Out * (Front - Wall.Away) + Wall.Out * 1.6;
            const FVector X = FVector::CrossProduct(Wall.Out, F.Up).GetSafeNormal() * (.5 * Each.Wide + 48.), Y = FVector::CrossProduct(X, Wall.Out).GetSafeNormal() * (.5 * Plan.Cap + 48.);
            Cards.Quad(At - X + Y, At + X + Y, At + X - Y, At - X - Y, 0);
        }
        if (Cards.Tris.Num())
        {
            UMaterialInstanceDynamic* const Shines = UMaterialInstanceDynamic::Create(Wash, this);
            Shines->SetVectorParameterValue(TEXT("Tint"), Times(Hue, 8.f));
            Shines->SetScalarParameterValue(TEXT("Glow"), 0.f);
            Kept.Add(Shines);
            if (UStaticMesh* const Sheet = Cards.Make(this, {Shines}))
            {
                Kept.Add(Sheet);
                UStaticMeshComponent* const Halo = Part(Sheet, FTransform(Middle));
                Halo->SetCastShadow(false);
                Halo->bAffectDynamicIndirectLighting = false;
                Halo->SetVisibility(false);
                Halo->SetCullDistance(30000.f);
                Halo->RegisterComponent();
                Sign.Halo = Halo; Sign.Wash = Shines;
            }
        }
        if (!F.bBoard)
        {
            USceneComponent* const Lamp = NewObject<USceneComponent>(Holder, NAME_None, RF_Transient);
            Holder->AddInstanceComponent(Lamp);
            Lamp->SetupAttachment(Holder->GetRootComponent());
            Lamp->SetRelativeLocation(Middle);
            Lamp->SetVisibility(false);
            Lamp->RegisterComponent();
            Sign.Lamp = Lamp;
            UPalmWetGlow::Sign(Lamp, Middle, F.Out, F.bUpright ? F.Up : F.Right, .5 * (F.bUpright ? F.High : F.Wide), F.Colour);      // the wet road draws its colour
        }
        if (Names) Names->Cover(F.Plane.Get(), true);
        PalmCity::Did(TEXT("sign letters"));
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_SIGN_LETTERS_ROW id=%s face=%d words=\"%s\" how=%s form=%s cap=%.0f deep=%.0f lift=%.0f out=%.0f arms=%d braces=%d longest=%.0f behind=%d/%d tris=%d"), *F.Id, F.Face, *F.Words, HoldNames[Plan.How],
        F.bBoard ? TEXT("board") : TEXT("open"), Plan.Cap, Plan.Deep, Plan.Lift, Plan.Back, Plan.Arms.Num(), Plan.Braces.Num(), Plan.Reach, Plan.Behind.FilterByPredicate([](const FTouch& Each) { return Each.Away >= 0.; }).Num(), Plan.Spots.Num(), Made3);
}

void UPalmSignLetters::Say()
{
    bSaid = true;
    UE_LOG(LogTemp, Display, TEXT("PALM_SIGN_LETTERS files=%d/%d faces=%d put=%d (wall=%d ledge=%d side=%d moved=%d) left_flat=%d (small=%d no_letter=%d no_hold=%d blocked=%d) letters=%d tris=%d blocks=%d things=%d lamps=0 ms=%.0f"),
        Stock->bLetters ? 1 : 0, Stock->bPicture ? 1 : 0, Asked, Signs.Num(), Count[OnWall], Count[OnLedge], Count[OnSide], Moved, Asked - Signs.Num(), Count[TooSmall], Count[NoLetter], Count[NoHold], Count[Blocked], Letters, Tris, Blocks.Num(), Things.Num(), Seconds * 1000.);
}

// The same evening the other neon of the street goes by: off in the raised light of the day, and up to its full brightness as it gets dark.
void UPalmSignLetters::Shine()
{
    const UWorld* const World = GetWorld();
    const float Night = FMath::Clamp(CVarLettersNight.GetValueOnGameThread(), 0.f, 4.f);
    const float Goal = UPalmMapStage::DayRaised(World) ? 0.f : Night * FMath::Lerp(.45f, 1.f, FMath::Clamp(PalmCity::Dark(World), 0.f, 1.f));
    const double Now = World->GetRealTimeSeconds();
    for (int32 I = 0; I < Signs.Num(); ++I)
    {
        FSign& Each = Signs[I];
        // One after the other, and a tube that has just been switched on is not sure of itself.
        if (Goal > 0.f && Each.Goal <= 0.f) Each.From = Each.Level < 0.f ? -10. : Now + 2.4 * Dice(I + 1, 7);
        Each.Goal = Goal;
        const double Age = Now - Each.From;
        Each.Level = Goal <= 0.f || Age < 0. ? 0.f : Age < .9 && Dice(uint32(Now * 16.), I) < .55f ? Goal * .12f : Goal;
        if (FMath::Abs(Each.Level - Each.Shown) < .008f && (Each.Level > 0.f || Each.Shown == 0.f)) continue;
        Each.Shown = Each.Level;
        if (UMaterialInstanceDynamic* const Is = Each.Tube.Get()) Is->SetVectorParameterValue(TEXT("Glow"), Times(Each.TubeGlow, Each.Level));
        if (UMaterialInstanceDynamic* const Is = Each.Floor.Get()) Is->SetVectorParameterValue(TEXT("Glow"), Times(Each.FloorGlow, Each.Level));
        if (UMaterialInstanceDynamic* const Is = Each.Ground.Get()) Is->SetVectorParameterValue(TEXT("Glow"), Times(Each.GroundGlow, Each.Level));
        if (UMaterialInstanceDynamic* const Is = Each.Wash.Get()) Is->SetScalarParameterValue(TEXT("Glow"), .24f * Each.Level / 8.f);
        const bool bLit = Each.Level > .02f && Each.Body.IsValid() && Each.Body->GetVisibleFlag();
        if (Each.Halo.IsValid()) Each.Halo->SetVisibility(bLit);
        if (Each.Lamp.IsValid()) Each.Lamp->SetVisibility(bLit);
    }
}

void UPalmSignLetters::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!World || !PalmMap::Of(World).bOursSigns) return;
    if (!CVarLetters.GetValueOnGameThread()) { if (Stage != EStage::Waits) Clear(); return; }
    UPalmMapBeachOursSigns* const Names = World->GetSubsystem<UPalmMapBeachOursSigns>();
    if (Stage == EStage::Nothing || !Names || !Names->Begun()) return;
    ++Ticks;
    if (Stage == EStage::Stands && Ticks % 3 == 0) Shine();
    if (!Black.Look(World)) return;
    const double Began = FPlatformTime::Seconds();
    switch (Stage)
    {
    case EStage::Waits:
        Stock = MakeShared<FStock, ESPMode::ThreadSafe>();
        Reading = Async(EAsyncExecution::ThreadPool, [Into = Stock]() { Into->bLetters = Into->Read(); if (Into->bLetters) Into->Paint(); });
        Stage = EStage::Reads;
        return;
    case EStage::Reads:
    {
        // The houses, their shapes and the flat names come first.
        const UPalmFrontage* const Front = World->GetSubsystem<UPalmFrontage>();
        if (!Reading.IsReady() || !Black.bGround || !Names->IsSettled() || (Front && !Front->IsSettled() && ++Waited < 3600)) return;
        Holder = Stock->bLetters ? PalmTinyHolder(*World) : nullptr;
        if (IsValid(Holder))
        {
            Coat = PalmPicture::Make(Stock->Coat, true);
            Falloff = Stock->bPicture ? PalmPicture::Make(Stock->Falloff, false) : nullptr;
            Steel = Paint(this, Coat, nullptr, FLinearColor(.105f, .11f, .118f), .46f, .6f);
        }
        if (!IsValid(Holder) || !Coat || !Steel)
        {
            Stage = EStage::Nothing;
            UE_LOG(LogTemp, Display, TEXT("PALM_SIGN_LETTERS files=%d/%d put=0: the flat pictures stay"), Stock->bLetters ? 1 : 0, Stock->bPicture ? 1 : 0);
            return;
        }
        LevelNow = Next = 0;
        Stage = EStage::Gathers;
        return;
    }
    case EStage::Gathers:
        if (Black.Build([this]() { return Gather(); })) Stage = EStage::Stands;
        break;
    default:
    {
        if (bSaid && Ticks % 20) return;
        if (!Names->IsSettled()) return;
        // A picture that was lettered anew takes its solid letters along.
        for (int32 I = Signs.Num() - 1; I >= 0; --I)
        {
            FSign& Each = Signs[I];
            if (Each.Plane.IsValid()) { if (Each.Body.IsValid() && Each.Body->GetVisibleFlag() != Names->ShownNow()) { Each.Body->SetVisibility(Names->ShownNow()); Each.Shown = -1.f; } continue; }
            for (USceneComponent* const Part : {static_cast<USceneComponent*>(Each.Body.Get()), static_cast<USceneComponent*>(Each.Halo.Get()), Each.Lamp.Get()}) if (Part) Part->DestroyComponent();
            Signs.RemoveAt(I);
        }
        Done.RemoveAll([](const TWeakObjectPtr<UStaticMeshComponent>& Each) { return !Each.IsValid(); });
        const auto Open = [&]() { return Names->Faces().FindByPredicate([this](const FFace& Each) { return Each.Plane.IsValid() && !Done.Contains(Each.Plane); }); };
        if (bSaid && Open())
        {
            // The carrier stands somewhere else now: what is near it has to be looked for again.
            Blocks.Reset(); Things.Reset();
            LevelNow = Next = 0;
            bSaid = false;
            Stage = EStage::Gathers;
            return;
        }
        if (bSaid) return;
        if (Black.Build([&]() { const FFace* const Is = Open(); if (!Is) return true; const FFace One = *Is; Put(One); return false; })) { Seconds += FPlatformTime::Seconds() - Began; Say(); Blocks.Empty(); Things.Empty(); return; }
        break;
    }
    }
    Seconds += FPlatformTime::Seconds() - Began;
}
