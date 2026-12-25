#include "PalmYardFind.h"

namespace
{
// The walls as PalmMapBeachEdges puts them up.
struct FRun { int32 Way, Kind; double X0, Y0, X1, Y1, Z; int32 Side; };
#define PALM_EDGE_SEA(...)
#define PALM_EDGE_LID(...)
#define PALM_EDGE_POOL(...)
#define PALM_EDGE_RUN(Way, Kind, X0, Y0, X1, Y1, Z, Side) {Way, Kind, X0, Y0, X1, Y1, Z, Side},
const FRun Runs[] = {
#include "PalmMapBeach_Edges.inl"
    {0, 0, 0., 0., 0., 0., 0., 0}};
#undef PALM_EDGE_RUN
#undef PALM_EDGE_POOL
#undef PALM_EDGE_LID
#undef PALM_EDGE_SEA
constexpr int32 RunCount = UE_ARRAY_COUNT(Runs) - 1, Wall = 2;

constexpr double LongEnough = 2500., Beside = 200., Off = 120., Stride = 100., Farthest = 5000., Shallowest = 250., Shallow = 40.;     // cm
constexpr int32 LotsAtMost = 2;

double Flat(const FVector& A, const FVector& B) { return A.X * B.X + A.Y * B.Y; }
}

double FPalmYardFind::Edge(const FVector& At, const FVector& Out, FAsk Ask)
{
    double Height = 0., Low = Off;
    if (Ask(At + Out * Low, Height)) return 0.;
    while (Low < Farthest && !Ask(At + Out * (Low + Stride), Height)) Low += Stride;
    if (Low >= Farthest) return Farthest;
    double High = Low + Stride;
    for (int32 I = 0; I < 7; ++I) { const double M = (Low + High) * .5; (Ask(At + Out * M, Height) ? High : Low) = M; }
    return (Low + High) * .5;
}

bool FPalmYardFind::Feel(int32 Many, FAsk Ask)
{
    for (int32 I = 0; I < Many && Row < RunCount * 2; ++I)
    {
        // Every wall twice, once for each side of it.
        const FRun& Is = Runs[Row / 2];
        const FVector A(Is.X0, Is.Y0, Is.Z), B(Is.X1, Is.Y1, Is.Z);
        const double Long = (B - A).Size2D();
        if (Is.Kind != Wall || Long < LongEnough || Place * Beside > Long) { ++Row; Place = 0; --I; continue; }
        const FVector Way = (B - A).GetSafeNormal2D(), Out = FVector(-Way.Y, Way.X, 0.) * (Row % 2 ? -1. : 1.), At = A + Way * (Beside * Place++);
        const double Deep = Edge(At, Out, Ask);
        Probes.Add({At, Out, Deep, Row});
        if (Deep < Farthest) Empty += Deep * Beside * 1.e-4;
    }
    return Row >= RunCount * 2;
}

// Neighbours along a wall that all have something empty before them. Its front is where that ends: two lines that meet where one street crosses the other, for the wall
// goes its own way between them.
bool FPalmYardFind::Fit(TConstArrayView<FProbe> All, FAsk Ask, FLot& Is)
{
    int32 Most = 0;
    for (int32 I = 0; I < All.Num(); ++I) if (All[I].Deep > All[Most].Deep) Most = I;
    const bool bOnward = Most < All.Num() / 2;                  // its wide end comes first along the wall
    const FVector Out = All[0].Out;
    TArray<FVector> Front, Side;
    for (int32 I = 0; I < All.Num(); ++I) if (I != Most) (bOnward == (I > Most) ? Front : Side).Add(All[I].At + Out * All[I].Deep);

    // The line through the front, and again without what lies off it.
    FVector Mid = FVector::ZeroVector, Along = FVector::ZeroVector;
    const int32 First = Front.Num();
    for (int32 Pass = 0; Pass < 4; ++Pass)
    {
        if (Front.Num() < 12 || Front.Num() < First * 3 / 5) return false;
        Mid = FVector::ZeroVector;
        for (const FVector& P : Front) Mid += P / double(Front.Num());
        double Xx = 0., Xy = 0., Yy = 0.;
        for (const FVector& P : Front) { const FVector D = P - Mid; Xx += D.X * D.X; Xy += D.X * D.Y; Yy += D.Y * D.Y; }
        const double Turn = .5 * FMath::Atan2(2. * Xy, Xx - Yy);
        Along = FVector(FMath::Cos(Turn), FMath::Sin(Turn), 0.);
        const double Reach = Pass == 0 ? 200. : Pass == 1 ? 60. : 25.;
        if (Pass < 3) Front.RemoveAll([&](const FVector& P) { return FMath::Abs(-Along.Y * (P.X - Mid.X) + Along.X * (P.Y - Mid.Y)) > Reach; });
    }
    if (Flat(Along, Front.Last() - Front[0]) * (bOnward ? 1. : -1.) < 0.) Along = Along * -1.;
    FVector In(-Along.Y, Along.X, 0.);
    Is.Hand = 1.;
    if (Flat(In, Out) > 0.) { In = In * -1.; Is.Hand = -1.; }
    const auto S = [&](const FVector& P) { return Flat(P - Mid, Along); };
    const auto D = [&](const FVector& P) { return Flat(P - Mid, In); };

    // It begins where the crossing street ends. Without one it begins at its widest.
    double From = S(All[Most].At + Out * All[Most].Deep), To = From;
    TArray<double> Begins;
    for (const FVector& P : Side) if (D(P) > 60.) Begins.Add(S(P));
    if (Begins.Num())
    {
        Begins.Sort();
        const double Half = Begins[Begins.Num() / 2];
        From = Half;
        for (const double Each : Begins) if (Each - Half < 60.) From = FMath::Max(From, Each);
    }
    for (const FVector& P : Front) To = FMath::Max(To, S(P));

    const FVector W0 = All[0].At, W1 = All.Last().At;
    const double Ws = S(W1) - S(W0);
    if (FMath::Abs(Ws) < 1.) return false;
    Is.Slope = (D(W1) - D(W0)) / Ws;
    Is.Deep0 = D(W0) + (From - S(W0)) * Is.Slope - 10.;         // the wall is as thick as that on this side
    if (Is.Slope > .02 || Is.Deep0 < 1200. || To - From < LongEnough) return false;
    const auto Deep = [&](double X) { return Is.Deep0 + Is.Slope * (X - From); };
    // Into its corner, as far as it is empty there.
    double Height = 0.;
    for (To += Beside; Deep(To) > Shallow && !Ask(Mid + Along * To + In * (Deep(To) * .5 + 5.), Height);) To += 50.;
    To -= 50.;
    Is.Long = To - From;
    Is.Along = Along;

    // As high as the pavement before it, which there has to be: the back of a house is no street.
    Is.Foot = Mid + Along * From;
    TArray<double> Heights;
    for (int32 I = 1; I < 12; ++I)
        if (Ask(Is.Foot + Along * (Is.Long * I / 12.) - In * 90., Height) && FMath::Abs(Height - W0.Z) < 40.) Heights.Add(Height);
    if (Heights.Num() < 8) return false;
    Heights.Sort();
    Is.Foot.Z = Heights[Heights.Num() / 2];
    return true;
}

TArray<FPalmYardFind::FLot> FPalmYardFind::Lots(FAsk Ask, int32& Odd) const
{
    TArray<FLot> All;
    Odd = 0;
    for (int32 I = 0; I < Probes.Num();)
    {
        int32 End = I;
        while (End < Probes.Num() && Probes[End].Row == Probes[I].Row && Probes[End].Deep > Shallowest && Probes[End].Deep < Farthest) ++End;
        if (End - I >= 14)
        {
            FLot Is;
            if (Fit(TConstArrayView<FProbe>(Probes.GetData() + I, End - I), Ask, Is)) All.Add(Is); else ++Odd;
        }
        I = FMath::Max(End, I + 1);
    }
    All.Sort([](const FLot& A, const FLot& B) { return A.Long * A.Deep0 > B.Long * B.Deep0; });
    if (All.Num() > LotsAtMost) All.SetNum(LotsAtMost);
    return All;
}
