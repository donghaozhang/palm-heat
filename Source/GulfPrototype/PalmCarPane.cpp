#include "PalmCarPane.h"
#include "PalmCalima.h"
#include "PalmCarPart.h"
#include "PalmCarWreck.h"
#include "PalmCrashFx.h"
#include "PalmSound.h"
#include "PalmVehicle.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/DamageType.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "Tasks/Task.h"

#include <atomic>

namespace
{
int32 GPane = 1;
FAutoConsoleVariableRef CVarPane(TEXT("palm.CarPane"), GPane, TEXT("1: every bullet in a pane of the Calima leaves a web of thin cracks where it went in, and the pane keeps its mirror. 0: the broad rays of the material."));

constexpr int32 Lods = 3, Slots = 4, MostWebs = 26;
constexpr float Wider[Lods] = {1.f, 2.f, 3.5f};         // the strips of each level against the real ones; they get paler by as much, so nobody sees them change
constexpr int32 Long = 0, Fine = 1, Chip = 2, Dark = 3;
constexpr float Lift = .06f;                            // cm off the pane
constexpr uint32 GlassFinish = 1;

// web>
// What one blow draws on a pane that is laid out flat round the place where it struck, in centimetres.
struct FCrack { TArray<FVector2f> Way; float Root = .1f, Tip = .04f; int32 Kind = Long; };
struct FWeb
{
    TArray<FCrack> Cracks;
    TArray<FVector2f> Chips, Hole;                      // three corners each; the hole goes round
    int32 Rays = 0, Forks = 0, Arcs = 0, Cut = 0;
};

/** Old: long cracks that are there already, two ends each. A new one stops where it meets them. */
void Draw(FWeb& Web, int32 Seed, float Reach, bool bShot, const TArray<FVector2f>& Old)
{
    FRandomStream Dice(Seed);
    const auto Roll = [&Dice](float A, float B) { return Dice.FRandRange(A, B); };
    const float Step = bShot ? 1.05f : 2.3f, Heart = bShot ? .46f : .9f;
    const auto Run = [&](const FVector2f& From, float Turn, float Far, float Root, float Tip, int32 Kind)
    {
        FCrack C;
        C.Root = Root; C.Tip = Tip; C.Kind = Kind;
        C.Way.Add(From);
        float Lean = 0.f;
        for (float Gone = 0.f; Gone < Far;)
        {
            const float L = FMath::Min(Step * Roll(.7f, 1.35f), Far - Gone + .05f);
            Lean = .6f * Lean + Roll(-.12f, .12f);
            if (Dice.GetFraction() < .12f) Lean += Roll(-.3f, .3f);         // a kink
            const FVector2f A = C.Way.Last(), B = A + FVector2f(FMath::Cos(Turn + Lean), FMath::Sin(Turn + Lean)) * L, Go = B - A;
            float Stop = 2.f;
            for (int32 I = 0; I + 1 < Old.Num(); I += 2)
            {
                const FVector2f E = Old[I + 1] - Old[I], To = Old[I] - A;
                const float Det = Go.X * E.Y - Go.Y * E.X;
                if (FMath::Abs(Det) < 1.e-5f) continue;
                const float T = (To.X * E.Y - To.Y * E.X) / Det, U = (To.X * Go.Y - To.Y * Go.X) / Det;
                if (T > .02f && T <= 1.f && U >= 0.f && U <= 1.f) Stop = FMath::Min(Stop, T);
            }
            C.Way.Add(Stop <= 1.f ? A + Go * Stop : B);
            Gone += L;
            if (Stop <= 1.f) { ++Web.Cut; C.Tip = C.Root * .6f; break; }
        }
        Web.Cracks.Add(C);
        return Web.Cracks.Num() - 1;
    };

    // The long ones: thin, no two of a length, some of them fork.
    const int32 Rays = bShot ? 8 + FMath::Min(6, int32(Roll(0.f, 7.f))) : 13 + FMath::Min(5, int32(Roll(0.f, 6.f)));
    const float Off = Roll(0.f, 6.28f);
    TArray<int32> Ray;
    for (int32 I = 0; I < Rays; ++I)
    {
        const float Turn = Off + 6.28319f * (I + Roll(-.3f, .3f)) / Rays, Far = Reach * (Dice.GetFraction() < .3f ? Roll(.85f, 1.15f) : Roll(.34f, .8f)), Thick = Roll(.075f, .13f) * (bShot ? 1.f : 1.15f);
        const FVector2f Out(FMath::Cos(Turn), FMath::Sin(Turn));
        Ray.Add(Run(Out * Heart * Roll(.8f, 1.2f), Turn, Far, Thick, .04f, Long));
    }
    Web.Rays = Rays;
    for (int32 I = 0; I < Rays; ++I)
    {
        if (Dice.GetFraction() > .6f) continue;
        const TArray<FVector2f> Way = Web.Cracks[Ray[I]].Way;
        const int32 At = FMath::Clamp(int32(Way.Num() * Roll(.3f, .72f)), 1, Way.Num() - 1);
        if (Way.Num() < 4) continue;
        const FVector2f Go = Way[At] - Way[At - 1];
        const float Left = (Way.Last() - Way[At]).Size();
        Run(Way[At], FMath::Atan2(Go.Y, Go.X) + Roll(.3f, .62f) * (Dice.GetFraction() < .5f ? -1.f : 1.f), FMath::Max(1.2f, Left * Roll(.4f, .8f)), .062f, .035f, Fine);
        ++Web.Forks;
    }

    // Hairs that do not get far, all round the hole.
    for (int32 I = 0, N = bShot ? 15 : 22; I < N; ++I)
    {
        const float Turn = 6.28319f * (I + Roll(-.45f, .45f)) / N;
        Run(FVector2f(FMath::Cos(Turn), FMath::Sin(Turn)) * Heart * Roll(.9f, 1.3f), Turn + Roll(-.25f, .25f), Roll(.6f, 2.f) * (bShot ? 1.f : 1.9f), .052f, .03f, Fine);
    }

    // Arcs from ray to ray, straight as they are in glass; there are gaps in them, and more of those further out.
    const auto Meet = [&Web](int32 Crack, float R, FVector2f& Out)
    {
        const TArray<FVector2f>& Way = Web.Cracks[Crack].Way;
        for (int32 K = 1; K < Way.Num(); ++K)
        {
            const float A = Way[K - 1].Size(), B = Way[K].Size();
            if (B >= R && A <= R) { Out = FMath::Lerp(Way[K - 1], Way[K], (R - A) / FMath::Max(.001f, B - A)); return true; }
        }
        return false;
    };
    const float Rings[] = {.115f, .185f, .285f, .42f, .6f, .82f}, There[] = {.94f, .8f, .6f, .42f, .26f, .14f};
    for (int32 J = 0; J < 6; ++J)
        for (int32 I = 0; I < Rays; ++I)
        {
            const float R = Rings[J] * Reach * Roll(.86f, 1.16f);
            FVector2f A, B;
            if (Dice.GetFraction() > There[J] || !Meet(Ray[I], R * Roll(.93f, 1.07f), A) || !Meet(Ray[(I + 1) % Rays], R * Roll(.93f, 1.07f), B)) continue;
            FCrack C;
            C.Kind = Fine; C.Root = Roll(.05f, .085f); C.Tip = C.Root * Roll(.5f, 1.f);
            const FVector2f Mid = (A + B) * .5f * Roll(.94f, 1.03f);
            const float Part = Dice.GetFraction() < .28f ? Roll(.35f, .75f) : 1.f;
            C.Way.Add(A); C.Way.Add(Mid);
            if (Part > .5f) C.Way.Add(FMath::Lerp(Mid, B, Part)); else C.Way.Last() = FMath::Lerp(A, Mid, 2.f * Part);
            Web.Cracks.Add(C);
            ++Web.Arcs;
        }

    // Crushed glass: small bits that lie askew, close together at the edge of the hole.
    const float Core = bShot ? 1.25f : 2.4f;
    for (int32 I = 0, N = bShot ? 72 : 96; I < N; ++I)
    {
        const float U = Dice.GetFraction(), R = Heart * .82f + Core * U * U, Turn = Roll(0.f, 6.28319f), Size = FMath::Lerp(.25f, .1f, U) * Roll(.7f, 1.3f) * (bShot ? 1.f : 1.4f), Spin = Roll(0.f, 6.28319f);
        const FVector2f Mid(R * FMath::Cos(Turn), R * FMath::Sin(Turn));
        for (int32 K = 0; K < 3; ++K) { const float A = Spin + 2.0944f * K + Roll(-.4f, .4f); Web.Chips.Add(Mid + FVector2f(FMath::Cos(A), FMath::Sin(A)) * Size); }
    }
    for (int32 I = 0; bShot && I < 11; ++I) { const float A = 6.28319f * I / 11.f; Web.Hole.Add(FVector2f(FMath::Cos(A), FMath::Sin(A)) * Heart * Roll(.8f, 1.12f)); }
}
// <web

struct FTris
{
    TArray<FVector3f> P, N;                             // corner by corner; N for glass only
    TArray<FVector4f> Balls;
    TArray<uint8> Pane;
    void Close()
    {
        for (int32 I = 0; I + 2 < P.Num(); I += 3)
        {
            const FVector3f M = (P[I] + P[I + 1] + P[I + 2]) / 3.f;
            Balls.Add(FVector4f(M, FMath::Sqrt(FMath::Max3(FVector3f::DistSquared(P[I], M), FVector3f::DistSquared(P[I + 1], M), FVector3f::DistSquared(P[I + 2], M))) + .01f));
        }
    }
};

/** Which window it is, as UPalmDents counts them: 0 the windscreen, 1 the rear one, 2 and 3 in the doors, 4 and 5 behind them. The meshes look backwards. */
uint8 PaneOf(int32 Piece, const FVector3f& M) { return Piece > 0 ? uint8(Piece + 1) : M.X < 45.f ? 0 : FMath::Abs(M.Y) < 68.f ? 1 : M.Y > 0.f ? 4 : 5; }

/** The pane round one place, laid flat. */
struct FFlat
{
    struct FTri { FVector2f A, B, C; int32 First = 0; };
    const FTris& Of;
    FVector3f Mid, Out, East, North;
    TArray<FTri> Tris;
    FFlat(const FTris& Glass, const FVector3f& At, const FVector3f& Face, int32 Pane, float Reach) : Of(Glass), Mid(At), Out(Face)
    {
        East = FVector3f::CrossProduct(FVector3f(0.f, 0.f, 1.f), Out).GetSafeNormal();
        if (East.IsNearlyZero()) East = FVector3f(1.f, 0.f, 0.f);
        North = FVector3f::CrossProduct(Out, East);
        for (int32 T = 0; T < Of.Balls.Num(); ++T)
        {
            const FVector4f& Ball = Of.Balls[T];
            if (Of.Pane[T] != Pane || (FVector3f(Ball.X, Ball.Y, Ball.Z) - Mid).SizeSquared() > FMath::Square(Reach * 1.3f + Ball.W) || FVector3f::DotProduct(Of.N[T * 3], Out) < .25f) continue;
            Tris.Add({Lay(Of.P[T * 3]), Lay(Of.P[T * 3 + 1]), Lay(Of.P[T * 3 + 2]), T * 3});
        }
    }
    FVector2f Lay(const FVector3f& P) const { return FVector2f(FVector3f::DotProduct(P - Mid, East), FVector3f::DotProduct(P - Mid, North)); }
    bool At(const FVector2f& Q, FVector3f& P, FVector3f& N) const
    {
        for (const FTri& T : Tris)
        {
            const FVector2f U = T.B - T.A, V = T.C - T.A, W = Q - T.A;
            const float Det = U.X * V.Y - U.Y * V.X;
            if (FMath::Abs(Det) < 1.e-7f) continue;
            const float B = (W.X * V.Y - W.Y * V.X) / Det, C = (U.X * W.Y - U.Y * W.X) / Det;
            if (B < -.002f || C < -.002f || B + C > 1.004f) continue;
            P = Of.P[T.First] * (1.f - B - C) + Of.P[T.First + 1] * B + Of.P[T.First + 2] * C;
            N = (Of.N[T.First] * (1.f - B - C) + Of.N[T.First + 1] * B + Of.N[T.First + 2] * C).GetSafeNormal();
            P += N * Lift;
            return true;
        }
        return false;
    }
};

/** Strips and bits for one level, seen from both sides. */
struct FCutter
{
    FMeshDescription Model;
    FStaticMeshAttributes Data;
    FPolygonGroupID Group[Slots];
    int32 Tris = 0;
    FCutter() : Data(Model)
    {
        Data.Register();
        Data.GetVertexInstanceUVs().SetNumChannels(1);
        for (int32 I = 0; I < Slots; ++I)
        {
            Group[I] = Model.CreatePolygonGroup();
            Data.GetPolygonGroupMaterialSlotNames()[Group[I]] = FName(*FString::Printf(TEXT("Web_%d"), I));
        }
    }
    FVertexInstanceID Put(const FVector3f& P, const FVector3f& N, const FVector3f& Along)
    {
        const FVertexID V = Model.CreateVertex();
        Data.GetVertexPositions()[V] = P;
        const FVertexInstanceID I = Model.CreateVertexInstance(V);
        const FVector3f T = (Along - N * FVector3f::DotProduct(Along, N)).GetSafeNormal();
        Data.GetVertexInstanceNormals()[I] = N;
        Data.GetVertexInstanceTangents()[I] = T.IsNearlyZero() ? FVector3f::CrossProduct(N, FVector3f(.3f, .5f, .81f)).GetSafeNormal() : T;
        Data.GetVertexInstanceBinormalSigns()[I] = 1.f;
        Data.GetVertexInstanceUVs().Set(I, 0, FVector2f(P.X, P.Z) * .1f);
        Data.GetVertexInstanceColors()[I] = FVector4f(1.f, 1.f, 1.f, 1.f);
        return I;
    }
    void Face(int32 Slot, const FVector3f (&P)[3], const FVector3f (&N)[3], const FVector3f& Along, const FVector3f& Out)
    {
        if (FVector3f::CrossProduct(P[1] - P[0], P[2] - P[0]).SizeSquared() < 1.e-9f) return;
        // The engine draws a face whose corners go round clockwise.
        const bool bTurn = FVector3f::DotProduct(FVector3f::CrossProduct(P[2] - P[0], P[1] - P[0]), Out) < 0.f;
        const int32 B = bTurn ? 2 : 1, C = bTurn ? 1 : 2;
        const FVertexInstanceID Front[] = {Put(P[0], N[0], Along), Put(P[B], N[B], Along), Put(P[C], N[C], Along)}, Back[] = {Put(P[0], -N[0], Along), Put(P[C], -N[C], Along), Put(P[B], -N[B], Along)};
        Model.CreateTriangle(Group[Slot], MakeArrayView(Front));
        Model.CreateTriangle(Group[Slot], MakeArrayView(Back));
        Tris += 2;
    }
};
}

/** The panes and, coarser, the metal round them, from the file that the car itself is made of. */
struct UPalmCarPane::FSource
{
    FTris Glass[3], Metal[3];
    std::atomic<bool> bReady { false };
    bool bGood = false;
    double Ms = 0.;

    bool Load(const FString& Path)
    {
        TArray<uint8> Zip, Raw;
        if (!FFileHelper::LoadFileToArray(Zip, *Path) || Zip.Num() < 12) return false;
        FMemoryReader Head(Zip);
        uint32 Magic = 0, Size = 0, Sum = 0;
        Head << Magic << Size << Sum;
        if (Magic != 0x31564850u || Size < 400 || Size > 20u * 1024 * 1024) return false;
        Raw.SetNumUninitialized(Size);
        if (!FCompression::UncompressMemory(NAME_Zlib, Raw.GetData(), Size, Zip.GetData() + 12, Zip.Num() - 12)) return false;
        Zip.Empty();
        FMemoryReader In(Raw);
        In.Seek(384);
        uint32 Pictures = 0, Finishes = 0, Parts = 0;
        In << Pictures << Finishes << Parts;
        if (Pictures > 16 || Finishes > 64 || Parts < 3) return false;
        for (uint32 I = 0; I < Pictures; ++I)
        {
            uint32 Key = 0, W = 0, H = 0;
            In << Key << W << H;
            if (In.IsError() || W > 4096 || H > 4096 || In.Tell() + int64(W) * H * 3 > Size) return false;
            In.Seek(In.Tell() + int64(W) * H * 3);
        }
        In.Seek(In.Tell() + int64(Finishes) * 44);
        for (int32 Piece = 0; Piece < 3; ++Piece)
        {
            float Pivot[3];
            uint32 Count = 0;
            In << Pivot[0] << Pivot[1] << Pivot[2] << Count;
            if (In.IsError() || Count == 0 || Count > 64) return false;
            for (uint32 G = 0; G < Count; ++G)
            {
                uint32 Finish = 0, Points = 0, Use[3] = {};
                In << Finish << Points << Use[0] << Use[1] << Use[2];
                if (In.IsError() || Points > 65535 || Use[0] > 660000 || Use[1] > 660000 || Use[2] > 660000 || In.Tell() + int64(Points) * 48 + 2ll * (Use[0] + Use[1] + Use[2]) > Size) return false;
                const float* const Corner = reinterpret_cast<const float*>(Raw.GetData() + In.Tell());         // twelve numbers each: place, normal, tangent, its sign, picture
                In.Seek(In.Tell() + int64(Points) * 48);
                const bool bGlass = Finish == GlassFinish;
                FTris& To = bGlass ? Glass[Piece] : Metal[Piece];
                TArray<uint16> Index;
                Index.SetNumUninitialized(Use[bGlass ? 0 : 1]);
                const int64 First = In.Tell();
                FMemory::Memcpy(Index.GetData(), Raw.GetData() + First + (bGlass ? 0ll : 2ll * Use[0]), Index.Num() * sizeof(uint16));
                In.Seek(First + 2ll * (Use[0] + Use[1] + Use[2]));
                for (int32 K = 0; K + 2 < Index.Num(); K += 3)
                {
                    if (Index[K] >= Points || Index[K + 1] >= Points || Index[K + 2] >= Points) return false;
                    FVector3f M = FVector3f::ZeroVector;
                    for (int32 J = 0; J < 3; ++J)
                    {
                        float V[6];
                        FMemory::Memcpy(V, Corner + 12 * Index[K + J], sizeof(V));
                        To.P.Add(FVector3f(V[0], V[1], V[2]));
                        if (bGlass) To.N.Add(FVector3f(V[3], V[4], V[5]));
                        M += FVector3f(V[0], V[1], V[2]) / 3.f;
                    }
                    if (bGlass) To.Pane.Add(PaneOf(Piece, M));
                }
            }
            Glass[Piece].Close(); Metal[Piece].Close();
        }
        return Glass[0].P.Num() > 0 && Glass[1].P.Num() > 0 && Glass[2].P.Num() > 0;
    }
};

struct UPalmCarPane::FOne
{
    struct FSheet
    {
        TWeakObjectPtr<UStaticMeshComponent> Part;
        TWeakObjectPtr<UMaterialInstanceDynamic> Skins[Slots];
        FPlace Place;
        TArray<FVector3f> Ends;                         // of its long cracks
        float Reach = 13.f, Seen = -1.f;
        int32 Lod = -1;
        bool bShot = false;
    };
    TWeakObjectPtr<APalmVehicle> Car;
    TWeakObjectPtr<UStaticMeshComponent> Pieces[3];
    TWeakObjectPtr<UMaterialInstanceDynamic> Glass[3];
    TArray<FSheet> Webs;
    int32 Hits[6] = {};
    double Last[6] = {};
    bool bGone[3] = {};
    void Clear(int32 Piece)
    {
        for (int32 I = Webs.Num() - 1; I >= 0; --I)
            if (Piece < 0 || Webs[I].Place.Piece == Piece)
            {
                if (UStaticMeshComponent* const Part = Webs[I].Part.Get()) Part->DestroyComponent();
                Webs.RemoveAt(I);
            }
    }
};

namespace
{
const FName GlassSlot(TEXT("Calima_01")), Master(TEXT("M_PalmGlazing"));

UMaterialInstanceDynamic* GlassOf(const UStaticMeshComponent* Piece)
{
    const int32 Slot = Piece ? Piece->GetMaterialIndex(GlassSlot) : INDEX_NONE;
    UMaterialInstanceDynamic* const Skin = Slot == INDEX_NONE ? nullptr : Cast<UMaterialInstanceDynamic>(Piece->GetMaterial(Slot));
    return Skin && Skin->GetMaterial() && Skin->GetMaterial()->GetFName() == Master ? Skin : nullptr;
}
bool Glazed(const FPalmCarMetal& Metal) { return Metal.Model && !Metal.bBends && GlassOf(Metal.Pieces[0]) && GlassOf(Metal.Pieces[1]) && GlassOf(Metal.Pieces[2]); }

/** The nearest of them along the line, nearer than Best. */
int32 Meet(const FTris& Of, const FVector3f& O, const FVector3f& R, float& Best, float& U, float& V)
{
    int32 Found = INDEX_NONE;
    for (int32 T = 0; T < Of.Balls.Num(); ++T)
    {
        const FVector4f& Ball = Of.Balls[T];
        const FVector3f Off(Ball.X - O.X, Ball.Y - O.Y, Ball.Z - O.Z);
        const float Along = FVector3f::DotProduct(Off, R);
        if (Along < -Ball.W || Along > Best + Ball.W || Off.SizeSquared() - Along * Along > Ball.W * Ball.W) continue;
        const FVector3f &A = Of.P[T * 3], E1 = Of.P[T * 3 + 1] - A, E2 = Of.P[T * 3 + 2] - A, P = FVector3f::CrossProduct(R, E2), To = O - A, Q = FVector3f::CrossProduct(To, E1);
        const float Det = FVector3f::DotProduct(E1, P);
        if (FMath::Abs(Det) < 1.e-6f) continue;
        const float A1 = FVector3f::DotProduct(To, P) / Det, A2 = FVector3f::DotProduct(R, Q) / Det, Far = FVector3f::DotProduct(E2, Q) / Det;
        if (A1 < 0.f || A2 < 0.f || A1 + A2 > 1.f || Far < 0.f || Far > Best) continue;
        Best = Far; U = A1; V = A2; Found = T;
    }
    return Found;
}
}

void UPalmCarPane::Read()
{
    Source = MakeShared<FSource>();
    UE::Tasks::Launch(UE_SOURCE_LOCATION, [S = Source, Path = FPaths::ProjectDir() / TEXT("Resources/PalmDetail/Arcade/Calima.phv")]
    {
        const double From = FPlatformTime::Seconds();
        S->bGood = S->Load(Path);
        S->Ms = (FPlatformTime::Seconds() - From) * 1000.;
        UE_LOG(LogTemp, Display, TEXT("PALM_CARPANE source good=%d glass=%d,%d,%d metal=%d ms=%.0f"), S->bGood ? 1 : 0, S->Glass[0].Balls.Num(), S->Glass[1].Balls.Num(), S->Glass[2].Balls.Num(),
            S->Metal[0].Balls.Num() + S->Metal[1].Balls.Num() + S->Metal[2].Balls.Num(), S->Ms);
        S->bReady = true;
    }, UE::Tasks::ETaskPriority::BackgroundNormal);
}

bool UPalmCarPane::Strike(const FOne* One, const FPalmCarMetal& Metal, const FVector& At, const FVector& Way, FPlace& Out) const
{
    if (!Source || !Source->bReady || !Source->bGood || Way.IsNearlyZero()) return false;
    const FVector Go = Way.GetSafeNormal();
    float Best = 215.f;
    bool bGlass = false;
    for (int32 K = 0; K < 3; ++K)
    {
        const FTransform& Piece = Metal.Pieces[K]->GetComponentTransform();
        const FVector3f O(Piece.InverseTransformPosition(At - Go * 45.)), R(Piece.InverseTransformVectorNoScale(Go));
        float U = 0.f, V = 0.f;
        if (Meet(Source->Metal[K], O, R, Best, U, V) != INDEX_NONE) bGlass = false;
        if (One && One->bGone[K]) continue;
        const FTris& Glass = Source->Glass[K];
        const int32 T = Meet(Glass, O, R, Best, U, V);
        if (T == INDEX_NONE) continue;
        bGlass = true;
        Out.At = O + R * Best;
        Out.Out = (Glass.N[T * 3] * (1.f - U - V) + Glass.N[T * 3 + 1] * U + Glass.N[T * 3 + 2] * V).GetSafeNormal();
        Out.Piece = K; Out.Pane = Glass.Pane[T];
    }
    return bGlass;
}

bool UPalmCarPane::OnGlass(const APalmVehicle& Car, const FPalmCarMetal& Metal, const FVector& At, const FVector& Way)
{
    const UPalmCarPane* const S = GPane && Car.GetWorld() ? Car.GetWorld()->GetSubsystem<UPalmCarPane>() : nullptr;
    if (!S || !Glazed(Metal)) return false;
    const TSharedPtr<FOne>* const One = S->Cars.FindByPredicate([&Car](const TSharedPtr<FOne>& Each) { return Each->Car.Get() == &Car; });
    FPlace Place;
    return S->Strike(One ? One->Get() : nullptr, Metal, At, Way, Place);
}

void UPalmCarPane::Take(APalmVehicle& Car, const FPalmCarMetal& Metal, const UPalmDents::FBlow& Blow)
{
    UPalmCarPane* const S = GPane && Car.GetWorld() ? Car.GetWorld()->GetSubsystem<UPalmCarPane>() : nullptr;
    if (!S || !Glazed(Metal)) return;
    if (!S->Source) S->Read();
    const FTransform& Model = Metal.Model->GetComponentTransform();
    FWait New;
    New.Car = &Car; New.At = Model.InverseTransformPosition(Blow.At); New.Way = Model.InverseTransformVectorNoScale(Blow.In); New.Glass = Blow.Glass; New.Side = Blow.Side; New.bShot = Blow.bShot;
    if (S->Source->bReady) S->Answer(Car, Metal, New);
    else if (S->Waiting.Num() < 24) S->Waiting.Add(New);
}

bool UPalmCarPane::Fallen(const APalmVehicle& Car, int32 Door)
{
    const UPalmCarPane* const S = GPane && Car.GetWorld() ? Car.GetWorld()->GetSubsystem<UPalmCarPane>() : nullptr;
    const TSharedPtr<FOne>* const One = S ? S->Cars.FindByPredicate([&Car](const TSharedPtr<FOne>& Each) { return Each->Car.Get() == &Car; }) : nullptr;
    return One && (*One)->bGone[Door];
}

void UPalmCarPane::Mend(const APalmVehicle& Car)
{
    UPalmCarPane* const S = Car.GetWorld() ? Car.GetWorld()->GetSubsystem<UPalmCarPane>() : nullptr;
    const int32 I = S ? S->Cars.IndexOfByPredicate([&Car](const TSharedPtr<FOne>& Each) { return Each->Car.Get() == &Car; }) : INDEX_NONE;
    if (I == INDEX_NONE) return;
    S->Cars[I]->Clear(-1);
    S->Cars.RemoveAt(I);
}

void UPalmCarPane::Answer(APalmVehicle& Car, const FPalmCarMetal& Metal, const FWait& Blow)
{
    if (!Source->bGood) return;
    TSharedPtr<FOne>* Known = Cars.FindByPredicate([&Car](const TSharedPtr<FOne>& Each) { return Each->Car.Get() == &Car; });
    if (!Known)
    {
        Known = &Cars.Add_GetRef(MakeShared<FOne>());
        (*Known)->Car = &Car;
        for (int32 K = 0; K < 3; ++K) { (*Known)->Pieces[K] = Metal.Pieces[K]; (*Known)->Glass[K] = GlassOf(Metal.Pieces[K]); }
    }
    FOne& One = **Known;
    const FTransform& Model = Metal.Model->GetComponentTransform();
    const FVector At = Model.TransformPosition(Blow.At), Way = Model.TransformVectorNoScale(Blow.Way);
    const double Time = GetWorld()->GetTimeSeconds();
    FPlace Place;
    if (Blow.bShot)
    {
        if (!Strike(&One, Metal, At, Way, Place)) return;          // metal: the paint sees to it
        // As many as a pane of the pack stands.
        const int32 Most = Place.Pane < 2 ? 9 : 5;
        if (++One.Hits[Place.Pane] < Most) Add(One, Car, Metal, Place, 10.5f + float(One.Hits[Place.Pane] * 7 % 5), true);
        else if (Place.Piece > 0) Fall(One, Car, Metal, Place.Piece);
        else if (One.Hits[Place.Pane] == Most) UE_LOG(LogTemp, Display, TEXT("PALM_CARPANE full car=%s pane=%d: this one has no mesh of its own to fall out of, it stays full of cracks"), *Car.GetName(), Place.Pane);
        return;
    }
    if (Blow.Glass < .05f) return;
    // A knock: from the edge next to it, a little inwards.
    const int32 Pane = Blow.Side, K = Pane < 2 ? 0 : Pane - 1;
    if (Pane > 3 || One.bGone[K] || Time - One.Last[Pane] < .35) return;
    const bool bAgain = One.Last[Pane] > 0.;
    One.Last[Pane] = Time;
    if (K > 0 && (bAgain || Blow.Glass > .5f)) { Fall(One, Car, Metal, K); return; }
    if (bAgain && One.Hits[Pane] >= 8) return;
    const FTris& Glass = Source->Glass[K];
    const FVector3f To(Metal.Pieces[K]->GetComponentTransform().InverseTransformPosition(At));
    FVector3f Middle = FVector3f::ZeroVector;
    int32 Count = 0;
    const auto Nearest = [&Glass, Pane](const FVector3f& P)
    {
        int32 Is = INDEX_NONE;
        float Least = MAX_flt;
        for (int32 T = 0; T < Glass.Balls.Num(); ++T)
            if (Glass.Pane[T] == Pane)
                if (const float Off = (FVector3f(Glass.Balls[T].X, Glass.Balls[T].Y, Glass.Balls[T].Z) - P).SizeSquared(); Off < Least) { Least = Off; Is = T; }
        return Is;
    };
    for (int32 T = 0; T < Glass.Balls.Num(); ++T) if (Glass.Pane[T] == Pane) { Middle += FVector3f(Glass.Balls[T].X, Glass.Balls[T].Y, Glass.Balls[T].Z); ++Count; }
    const int32 Edge = Nearest(To);
    if (Edge == INDEX_NONE) return;
    const FVector3f Rim(Glass.Balls[Edge].X, Glass.Balls[Edge].Y, Glass.Balls[Edge].Z);
    const int32 T = Nearest(FMath::Lerp(Rim, Middle / float(Count), .34f));
    Place.At = FVector3f(Glass.Balls[T].X, Glass.Balls[T].Y, Glass.Balls[T].Z); Place.Out = Glass.N[T * 3]; Place.Piece = K; Place.Pane = Pane;
    One.Hits[Pane] += 2;
    Add(One, Car, Metal, Place, FMath::Clamp(22.f + 46.f * Blow.Glass, 24.f, 58.f), false);
    UPalmSound::Play(this, TEXT("impact_glass"), At, .5f + .4f * Blow.Glass, .82f);
}

void UPalmCarPane::Add(FOne& One, APalmVehicle& Car, const FPalmCarMetal& Metal, const FPlace& Place, float Reach, bool bShot)
{
    const double From = FPlatformTime::Seconds();
    UStaticMeshComponent* const Piece = One.Pieces[Place.Piece].Get();
    UMaterialInstanceDynamic* const Glass = One.Glass[Place.Piece].Get();
    if (!Piece || !Glass || !Glass->Parent || One.Webs.Num() >= MostWebs) return;
    const FFlat Flat(Source->Glass[Place.Piece], Place.At, Place.Out, Place.Pane, Reach);
    TArray<FVector2f> Old;
    for (const FOne::FSheet& Each : One.Webs)
        if (Each.Place.Pane == Place.Pane && FVector3f::Dist(Each.Place.At, Place.At) < 1.2f * (Reach + Each.Reach))
            for (const FVector3f& End : Each.Ends) Old.Add(Flat.Lay(End));
    FWeb Web;
    const int32 Seed = int32(HashCombine(Car.GetUniqueID(), uint32(One.Webs.Num() * 131 + Place.Pane * 7919 + int32(Place.At.X * 13.f) + 1)));
    Draw(Web, Seed, Reach, bShot, Old);

    FOne::FSheet New;
    New.Place = Place; New.Reach = Reach; New.bShot = bShot;
    // Each corner is looked up on the pane once, for all levels. What runs over the edge of the pane ends there.
    struct FLaid { TArray<FVector3f> P, N, Lean; float Root = 0.f, Tip = 0.f; int32 Kind = 0; };
    TArray<FLaid> Laid;
    FRandomStream Dice(Seed ^ 0x5bd1);
    for (const FCrack& C : Web.Cracks)
    {
        FLaid& L = Laid.AddDefaulted_GetRef();
        L.Root = C.Root; L.Tip = C.Tip; L.Kind = C.Kind;
        for (const FVector2f& Q : C.Way)
        {
            FVector3f P, N;
            if (!Flat.At(Q, P, N)) break;
            // The flank of a crack leans one way or the other, never twice alike: so some of it catches the sky while the rest stays dull.
            if (C.Kind == Long && L.P.Num() > 0) { New.Ends.Add(L.P.Last()); New.Ends.Add(P); }
            L.P.Add(P); L.N.Add(N); L.Lean.Add(FVector3f(Dice.FRandRange(-.75f, .75f), Dice.FRandRange(.15f, .6f), Dice.FRandRange(.15f, .6f)));
        }
    }
    TArray<FVector3f> Chips, Tilts, Rim;
    for (int32 I = 0; I + 2 < Web.Chips.Num(); I += 3)
    {
        FVector3f P[3], N[3];
        if (!Flat.At(Web.Chips[I], P[0], N[0]) || !Flat.At(Web.Chips[I + 1], P[1], N[1]) || !Flat.At(Web.Chips[I + 2], P[2], N[2])) continue;
        Chips.Append({P[0], P[1], P[2]});
        Tilts.Add((N[0] + Dice.GetUnitVector().X * .7f * Flat.East + Dice.GetUnitVector().Y * .7f * Flat.North).GetSafeNormal());
    }
    for (const FVector2f& Q : Web.Hole) { FVector3f P, N; if (Flat.At(Q, P, N)) Rim.Add(P + N * .02f); }

    FCutter Cut[Lods];
    for (int32 L = 0; L < Lods; ++L)
    {
        for (const FLaid& C : Laid)
        {
            FVector3f Was[2], WasN[2];
            for (int32 J = 0; J < C.P.Num() && C.P.Num() > 1; ++J)
            {
                const FVector3f Along = (C.P[FMath::Min(J + 1, C.P.Num() - 1)] - C.P[FMath::Max(J - 1, 0)]).GetSafeNormal(), Side = FVector3f::CrossProduct(C.N[J], Along).GetSafeNormal();
                const float Half = .5f * Wider[L] * FMath::Lerp(C.Root, C.Tip, float(J) / (C.P.Num() - 1));
                const FVector3f Is[] = {C.P[J] - Side * Half, C.P[J] + Side * Half};
                const FVector3f IsN[] = {(C.N[J] + Side * (C.Lean[J].X - C.Lean[J].Y)).GetSafeNormal(), (C.N[J] + Side * (C.Lean[J].X + C.Lean[J].Z)).GetSafeNormal()};
                if (J > 0)
                {
                    Cut[L].Face(C.Kind, {Was[0], Was[1], Is[1]}, {WasN[0], WasN[1], IsN[1]}, Along, C.N[J]);
                    Cut[L].Face(C.Kind, {Was[0], Is[1], Is[0]}, {WasN[0], IsN[1], IsN[0]}, Along, C.N[J]);
                }
                Was[0] = Is[0]; Was[1] = Is[1]; WasN[0] = IsN[0]; WasN[1] = IsN[1];
            }
        }
        for (int32 I = 0; I < Tilts.Num(); ++I) Cut[L].Face(Chip, {Chips[I * 3], Chips[I * 3 + 1], Chips[I * 3 + 2]}, {Tilts[I], Tilts[I], Tilts[I]}, Flat.East, Place.Out);
        const FVector3f Heart = Place.At + Place.Out * (Lift + .02f);
        for (int32 I = 0; I < Rim.Num() && Rim.Num() > 4; ++I) Cut[L].Face(Dark, {Heart, Rim[I], Rim[(I + 1) % Rim.Num()]}, {Place.Out, Place.Out, Place.Out}, Flat.East, Place.Out);
    }
    if (Cut[0].Tris == 0) return;

    UStaticMesh* const Mesh = NewObject<UStaticMesh>(&Car, NAME_None, RF_Transient);
    Mesh->bSupportRayTracing = false;
    for (int32 I = 0; I < Slots; ++I)
    {
        UMaterialInstanceDynamic* const Skin = UMaterialInstanceDynamic::Create(Glass->Parent, &Car);
        if (!Skin) return;
        // Dull grey glass, not paint: it is lit like the pane and has a mirror of its own, that is all.
        Skin->SetVectorParameterValue(TEXT("Tint"), I == Long ? FLinearColor(.44f, .50f, .52f) : I == Fine ? FLinearColor(.40f, .46f, .48f) : I == Chip ? FLinearColor(.58f, .65f, .67f) : FLinearColor(.003f, .003f, .004f));
        Skin->SetScalarParameterValue(TEXT("Clear"), 0.f);
        Skin->SetScalarParameterValue(TEXT("Wet"), 0.f);           // beads sit on the pane, not on each strip
        // The sign says which side is the inner one, and that has a third of the mirror: enough for a hole. Zero is for the body.
        const float Door = Place.Piece == 1 ? -1.f : Place.Piece == 2 ? 1.f : 0.f;
        Skin->SetScalarParameterValue(TEXT("Door"), I == Dark ? -Door : Door);
        New.Skins[I] = Skin;
        FStaticMaterial& Slot = Mesh->GetStaticMaterials().Add_GetRef(FStaticMaterial(Skin, FName(*FString::Printf(TEXT("Web_%d"), I))));
        Slot.UVChannelData = FMeshUVChannelInfo(120.f);
    }
    UStaticMesh::FBuildMeshDescriptionsParams Build;
    Build.bMarkPackageDirty = false; Build.bFastBuild = true; Build.bCommitMeshDescription = false; Build.bBuildSimpleCollision = false;
    TArray<const FMeshDescription*> Levels;
    for (const FCutter& Each : Cut)
    {
        auto& Is = Build.PerLODOverrides.AddDefaulted_GetRef();
        Is.bUseHighPrecisionTangentBasis = true; Is.bUseFullPrecisionUVs = true;
        Levels.Add(&Each.Model);
    }
    if (!Mesh->BuildFromMeshDescriptions(Levels, Build)) return;

    UStaticMeshComponent* const Part = NewObject<UPalmCarPart>(&Car, NAME_None, RF_Transient);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetupAttachment(Piece);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetCanEverAffectNavigation(false);
    Part->SetCastShadow(false);
    Part->SetStaticMesh(Mesh);
    Part->TranslucencySortPriority = Piece->TranslucencySortPriority + 1;           // the pane first, then what lies on it
    Part->SetLightingChannels(Piece->LightingChannels.bChannel0, Piece->LightingChannels.bChannel1, Piece->LightingChannels.bChannel2);
    Part->RegisterComponent();
    New.Part = Part;
    One.Webs.Add(MoveTemp(New));
    UE_LOG(LogTemp, Display, TEXT("PALM_CARPANE web car=%s pane=%d kind=%s at=(%.1f,%.1f,%.1f) reach=%.1f rays=%d forks=%d arcs=%d stopped=%d old_ends=%d tris=%d hits=%d webs=%d ms=%.2f"), *Car.GetName(), Place.Pane,
        bShot ? TEXT("shot") : TEXT("blow"), Place.At.X, Place.At.Y, Place.At.Z, Reach, Web.Rays, Web.Forks, Web.Arcs, Web.Cut, Old.Num() / 2, Cut[0].Tris, One.Hits[Place.Pane], One.Webs.Num(), (FPlatformTime::Seconds() - From) * 1000.);
}

void UPalmCarPane::Fall(FOne& One, APalmVehicle& Car, const FPalmCarMetal& Metal, int32 Piece)
{
    const FTris& Glass = Source->Glass[Piece];
    const FTransform& Place = Metal.Pieces[Piece]->GetComponentTransform();
    One.bGone[Piece] = true;
    One.Clear(Piece);
    TArray<FVector, TInlineAllocator<12>> Spots;
    for (int32 I = 0; I < 12; ++I) { const FVector4f& Ball = Glass.Balls[FMath::RandHelper(Glass.Balls.Num())]; Spots.Add(Place.TransformPosition(FVector(Ball.X, Ball.Y, Ball.Z))); }
    const FVector Out = Place.TransformVectorNoScale(FVector(Glass.N[0])).GetSafeNormal2D(), Goes = Car.GetActorForwardVector() * double(Car.GetSignedSpeed());
    if (UPalmCrashFx* const Fx = UPalmCrashFx::In(this)) Fx->Pane(Spots, Out, Goes, Car);
    UPalmSound::Play(this, TEXT("glass_break"), Spots[0], .8f, 1.06f);
    UE_LOG(LogTemp, Display, TEXT("PALM_CARPANE fell car=%s pane=%d crumbs_from=%d"), *Car.GetName(), Piece + 1, Spots.Num());
}

/** The damage code has just told this glass of broad rays, for want of anything better. This is run later in the same frame, so nobody sees them: a hole for the latest four, and nothing else. */
void UPalmCarPane::Keep(FOne& One) const
{
    static const FName C[] = {TEXT("CrashC0"), TEXT("CrashC1"), TEXT("CrashC2"), TEXT("CrashC3")}, D[] = {TEXT("CrashD0"), TEXT("CrashD1"), TEXT("CrashD2"), TEXT("CrashD3")};
    for (int32 K = 0; K < 3; ++K)
    {
        UMaterialInstanceDynamic* const Skin = One.Glass[K].Get();
        if (!Skin) continue;
        FLinearColor Middle[4], Push[4];
        for (int32 I = 0; I < 4; ++I) { Middle[I] = FLinearColor(0.f, 0.f, 0.f, 1.f); Push[I] = FLinearColor(0.f, 0.f, 0.f, 0.f); }
        if (One.bGone[K])
        {
            // The material lets go of a side window round its third place, as far as that reaches: here over all of it.
            Middle[2] = FLinearColor(91.f, K == 1 ? -24.f : 24.f, 44.f, 600.f); Push[2] = FLinearColor(0.f, 0.f, 0.f, .97f);
        }
        else
        {
            int32 Next = 0;
            for (int32 I = One.Webs.Num() - 1; I >= 0 && Next < 4; --I)
            {
                const FOne::FSheet& Web = One.Webs[I];
                if (Web.Place.Piece != K || !Web.bShot) continue;
                Middle[Next] = FLinearColor(Web.Place.At.X, Web.Place.At.Y, Web.Place.At.Z, 3.f);
                Push[Next++] = FLinearColor(Web.Place.Out.X, Web.Place.Out.Y, Web.Place.Out.Z, 2.03f);         // over two: a bullet; the rest is how far its own rays go, not beyond the crushed ring
            }
        }
        for (int32 I = 0; I < 4; ++I)
        {
            FLinearColor Was(0.f, 0.f, 0.f, 0.f);
            if (Skin->GetVectorParameterValue(FHashedMaterialParameterInfo(C[I]), Was); !Was.Equals(Middle[I], .001f)) Skin->SetVectorParameterValue(C[I], Middle[I]);
            if (Skin->GetVectorParameterValue(FHashedMaterialParameterInfo(D[I]), Was); !Was.Equals(Push[I], .0005f)) Skin->SetVectorParameterValue(D[I], Push[I]);
        }
    }
}

/** Dots: of the screen for one centimetre at one centimetre from the lens. */
void UPalmCarPane::Show(FOne& One, const FVector& Eye, float Dots) const
{
    static const FName Clear(TEXT("Clear"));
    for (FOne::FSheet& Web : One.Webs)
    {
        UStaticMeshComponent* const Part = Web.Part.Get();
        const UStaticMeshComponent* const Piece = One.Pieces[Web.Place.Piece].Get();
        if (!Part || !Piece) continue;
        const float Each = Dots / FMath::Max(20.f, float(FVector::Dist(Eye, Piece->GetComponentTransform().TransformPosition(FVector(Web.Place.At))))), Line = .1f * Each;
        int32 Lod = Line > .5f ? 0 : Line > .25f ? 1 : 2;
        if (Web.Lod > Lod && Line < (Lod == 0 ? .58f : .29f)) Lod = Lod == 0 && Web.Lod == 2 && Line > .29f ? 1 : Web.Lod;         // not to and fro at the border
        const float Seen = FMath::RoundToFloat(32.f * FMath::SmoothStep(7.f, 22.f, 2.f * Web.Reach * Each)) / 32.f;
        if (Lod == Web.Lod && Seen == Web.Seen) continue;
        if (Lod != Web.Lod) Part->SetForcedLodModel(Lod + 1);
        const float Is[Slots] = {.52f / Wider[Lod], .36f / Wider[Lod], .66f, .96f};
        for (int32 I = 0; I < Slots; ++I) if (UMaterialInstanceDynamic* const Skin = Web.Skins[I].Get()) Skin->SetScalarParameterValue(Clear, Is[I] * Seen);
        if ((Seen > 0.f) != (Web.Seen > 0.f) || Web.Seen < 0.f) Part->SetVisibility(Seen > 0.f);
        Web.Lod = Lod; Web.Seen = Seen;
    }
}

void UPalmCarPane::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    UWorld* const World = GetWorld();
    if (!World) return;
    if (!GPane)
    {
        for (const TSharedPtr<FOne>& One : Cars) { One->Clear(-1); if (APalmVehicle* const Car = One->Car.Get()) UPalmCarWreck::Redraw(*Car); }
        Cars.Reset(); Waiting.Reset();
        return;
    }
    if (!Source && World->GetTimeSeconds() > 12. && PalmCalima::Available()) Read();
    if (Waiting.Num() > 0 && Source && Source->bReady)
    {
        for (const FWait& Each : Waiting)
            if (APalmVehicle* const Car = Each.Car.Get())
                if (const FPalmCarMetal Metal = UPalmCarWreck::MetalOf(*Car); Glazed(Metal)) Answer(*Car, Metal, Each);
        Waiting.Reset();
    }
    if (Cars.Num() == 0) return;
    const APlayerCameraManager* const Lens = UGameplayStatics::GetPlayerCameraManager(World, 0);
    FVector2D Screen(1920., 1080.);
    if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Screen);
    for (int32 I = Cars.Num() - 1; I >= 0; --I)
    {
        FOne& One = *Cars[I];
        if (!One.Car.IsValid()) { Cars.RemoveAt(I); continue; }
        Keep(One);
        if (Lens) Show(One, Lens->GetCameraLocation(), float(FMath::Max(640., Screen.X) / (2. * FMath::Tan(FMath::DegreesToRadians(.5 * FMath::Clamp(Lens->GetFOVAngle(), 5.f, 150.f))))));
    }
}

void UPalmCarPane::Deinitialize()
{
    Cars.Reset(); Waiting.Reset(); Source.Reset();
    Super::Deinitialize();
}

void UPalmCarPane::Tell() const
{
    UE_LOG(LogTemp, Display, TEXT("PALM_CARPANE status on=%d source=%d cars=%d waiting=%d"), GPane, Source && Source->bReady ? (Source->bGood ? 1 : -1) : 0, Cars.Num(), Waiting.Num());
    for (const TSharedPtr<FOne>& One : Cars)
        UE_LOG(LogTemp, Display, TEXT("PALM_CARPANE status car=%s webs=%d hits=%d,%d,%d,%d,%d,%d gone=%d,%d first_level=%d first_seen=%.2f"), One->Car.IsValid() ? *One->Car->GetName() : TEXT("gone"), One->Webs.Num(),
            One->Hits[0], One->Hits[1], One->Hits[2], One->Hits[3], One->Hits[4], One->Hits[5], One->bGone[1] ? 1 : 0, One->bGone[2] ? 1 : 0, One->Webs.Num() ? One->Webs[0].Lod : -1, One->Webs.Num() ? One->Webs[0].Seen : 0.f);
}

void UPalmCarPane::Try(int32 Side, float Along, float Up, bool bOther)
{
    const APlayerCameraManager* const Lens = UGameplayStatics::GetPlayerCameraManager(GetWorld(), 0);
    if (!Lens) return;
    APalmVehicle* Best = nullptr;
    double Least = FMath::Square(4000.);
    for (TActorIterator<APalmVehicle> It(GetWorld()); It; ++It)
    {
        const FPalmCarMetal Metal = UPalmCarWreck::MetalOf(**It);
        if (bOther ? !Metal.bBends : !Glazed(Metal)) continue;
        if (const double Off = FVector::DistSquared(It->GetActorLocation(), Lens->GetCameraLocation()); Off < Least) { Least = Off; Best = *It; }
    }
    if (!Best) { UE_LOG(LogTemp, Display, TEXT("PALM_CARPANE try: no such car within 40 m")); return; }
    // The places on that side where a shot straight in meets glass; of those the one that was asked for.
    const FPalmCarMetal Metal = UPalmCarWreck::MetalOf(*Best);
    const FTransform& Model = Metal.Model->GetComponentTransform();
    const FVector Way = Side == 0 ? FVector(-1., 0., -.35) : Side == 1 ? FVector(1., 0., -.35) : FVector(0., Side == 2 ? 1. : -1., -.12), Size = Metal.Size;
    TArray<FVector> Good;
    FBox Room(ForceInit);
    for (int32 I = 0; I <= 24; ++I)
        for (int32 J = 0; J <= 14; ++J)
        {
            const double U = I / 24. - .5, V = .5 + .5 * J / 14.;
            const FVector At = Side < 2 ? FVector((Side == 0 ? .30 : -.30) * Size.X, U * Size.Y, V * Size.Z) : FVector(U * .8 * Size.X, (Side == 2 ? -.5 : .5) * Size.Y, V * Size.Z);
            if (!UPalmDents::OnGlass(*Best, Model.TransformPosition(At), Model.TransformVectorNoScale(Way))) continue;
            Good.Add(At); Room += At;
        }
    if (Good.Num() == 0) { UE_LOG(LogTemp, Display, TEXT("PALM_CARPANE try: car=%s has no glass to be hit on side %d (or its mesh is not read yet)"), *Best->GetName(), Side); return; }
    const FVector Want = Room.Min + (Room.Max - Room.Min) * FVector(Side < 2 ? .5 : Along, Side < 2 ? Along : .5, Up);
    FVector At = Good[0];
    for (const FVector& Each : Good) if (FVector::DistSquared(Each, Want) < FVector::DistSquared(At, Want)) At = Each;
    const FVector Go = Model.TransformVectorNoScale(Way).GetSafeNormal();
    FHitResult Hit(Best, Metal.Hull, Model.TransformPosition(At), -Go);
    Hit.TraceStart = Hit.ImpactPoint - Go * 300.; Hit.TraceEnd = Hit.ImpactPoint + Go * 300.;
    const FPointDamageEvent Event(25.f, Hit, Go, UDamageType::StaticClass());
    const float Did = Best->TakeDamage(25.f, Event, nullptr, nullptr);
    UE_LOG(LogTemp, Display, TEXT("PALM_CARPANE try car=%s side=%d at=(%.0f,%.0f,%.0f) places=%d damage=%.0f"), *Best->GetName(), Side, At.X, At.Y, At.Z, Good.Num(), Did);
    // Where a camera sees that place well: straight on, at a slant and from fifteen metres.
    const auto Stand = [&](double Far, double Turn)
    {
        const FVector Flat = FVector(-Go.X, -Go.Y, 0.).GetSafeNormal().RotateAngleAxis(Turn, FVector::UpVector), Eye = Hit.ImpactPoint + Flat * Far + FVector(0., 0., .2 * FMath::Min(Far, 170.));
        const FRotator Look = (Hit.ImpactPoint - Eye).Rotation();
        return FString::Printf(TEXT("view %.0f %.0f %.0f %.1f %.1f 50"), Eye.X, Eye.Y, Eye.Z, Look.Pitch, Look.Yaw);
    };
    UE_LOG(LogTemp, Display, TEXT("PALM_CARPANE try near=\"%s\" slant=\"%s\" far=\"%s\""), *Stand(150., 0.), *Stand(150., 55.), *Stand(1500., 0.));
}

namespace
{
FAutoConsoleCommandWithWorldAndArgs CmdTry(TEXT("palm.CarPane.Shoot"), TEXT("For testing: palm.CarPane.Shoot left|right|front|rear along up [other]. A real shot into a pane of the nearest Calima, or with other of the nearest car of the pack; along and up from 0 to 1."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        UPalmCarPane* const S = World ? World->GetSubsystem<UPalmCarPane>() : nullptr;
        if (!S) return;
        const FString Side = Args.Num() > 0 ? Args[0] : TEXT("right");
        S->Try(Side == TEXT("front") ? 0 : Side == TEXT("rear") ? 1 : Side == TEXT("left") ? 2 : 3, Args.Num() > 1 ? FCString::Atof(*Args[1]) : .5f, Args.Num() > 2 ? FCString::Atof(*Args[2]) : .5f, Args.Contains(TEXT("other")));
    }));
FAutoConsoleCommandWithWorld CmdTell(TEXT("palm.CarPane.Status"), TEXT("Writes down the webs in the panes of every Calima that was hit."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World) { if (const UPalmCarPane* const S = World ? World->GetSubsystem<UPalmCarPane>() : nullptr) S->Tell(); }));
}
