#include "PalmHousePlan.h"

namespace
{
constexpr double Near = 45.;        // a wall may have a step that deep and is still one wall

double Dot2(const FVector& A, const FVector& B) { return A.X * B.X + A.Y * B.Y; }
}

double FPalmHouseWall::Skin(double R, double U) const
{
    double Its = -1.e9;
    for (const FFace& F : Faces)
    {
        const auto Side = [&](const FVector2D& A, const FVector2D& B) { return (B.X - A.X) * (U - A.Y) - (B.Y - A.Y) * (R - A.X); };
        const double A = Side(F.P[0], F.P[1]), B = Side(F.P[1], F.P[2]), C = Side(F.P[2], F.P[0]);
        if ((A >= 0. && B >= 0. && C >= 0.) || (A <= 0. && B <= 0. && C <= 0.)) Its = FMath::Max(Its, F.O);
    }
    return Its < -1.e8 ? 0. : Its;
}

double FPalmHouseWall::Skin(double R0, double R1, double U) const
{
    if (Faces.Num() == 0) return 0.;
    double Its = 0.;
    for (double R = R0 + 4.; R < R1; R += 25.) Its = FMath::Min(Its, Skin(R, U));
    return Its;
}

double FPalmHouseWall::Top(double R) const
{
    if (Faces.Num() == 0)
    {
        for (const FVector2D& E : Runs) if (R >= E.X && R <= E.Y) return High;
        return 0.;
    }
    double Its = 0.;
    for (const FFace& F : Faces)
        for (int32 K = 0; K < 3; ++K)
        {
            const FVector2D &A = F.P[K], &B = F.P[(K + 1) % 3];
            if (F.O < 5. && (A.X <= R) != (B.X <= R)) Its = FMath::Max(Its, A.Y + (B.Y - A.Y) * (R - A.X) / (B.X - A.X));
        }
    return FMath::Min(Its, High);
}

double FPalmHouseShape::Top(double X, double Y) const
{
    const int32 A = FMath::FloorToInt32((X - RoofX) / RoofCell), B = FMath::FloorToInt32((Y - RoofY) / RoofCell);
    return A < 0 || B < 0 || A >= RoofWide || B >= RoofHigh ? -1. : double(Roof[B * RoofWide + A]);
}

bool FPalmHouseShape::Read(TConstArrayView<FVector3f> Points, TConstArrayView<int32> Tris, TConstArrayView<FPalmHousePane> From)
{
    struct FTri { FVector P[3], N; double Area; };
    TArray<FTri> All;
    FVector Low(1.e9, 1.e9, 1.e9), Up(-1.e9, -1.e9, -1.e9);
    for (int32 I = 0; I + 2 < Tris.Num(); I += 3)
    {
        FTri T;
        for (int32 K = 0; K < 3; ++K)
        {
            T.P[K] = FVector(Points[Tris[I + K]]);
            Low = FVector(FMath::Min(Low.X, T.P[K].X), FMath::Min(Low.Y, T.P[K].Y), FMath::Min(Low.Z, T.P[K].Z));
            Up = FVector(FMath::Max(Up.X, T.P[K].X), FMath::Max(Up.Y, T.P[K].Y), FMath::Max(Up.Z, T.P[K].Z));
        }
        const FVector C = (T.P[2] - T.P[0]) ^ (T.P[1] - T.P[0]);
        T.Area = C.Size() * .5;
        T.N = C.GetSafeNormal();
        if (T.Area > 1.) All.Add(T);
    }
    if (All.Num() == 0) return false;
    Bounds = FBox(Low, Up);
    // Whoever kept them may have wound them the other way round.
    double Within = 0.;
    for (const FTri& T : All) Within += ((T.P[0] - (Low + Up) * .5) | T.N) * T.Area;
    if (Within < 0.) for (FTri& T : All) { const FVector P = T.P[1]; T.P[1] = T.P[2]; T.P[2] = P; T.N = T.N * -1.; }

    // The roof, seen from above.
    RoofX = Low.X; RoofY = Low.Y;
    RoofWide = FMath::CeilToInt32((Up.X - Low.X) / RoofCell); RoofHigh = FMath::CeilToInt32((Up.Y - Low.Y) / RoofCell);
    Roof.Init(-1.f, RoofWide * RoofHigh);
    for (const FTri& T : All)
    {
        if (FMath::Abs(T.N.Z) < .5) continue;
        const double Whole = (T.P[1].X - T.P[0].X) * (T.P[2].Y - T.P[0].Y) - (T.P[2].X - T.P[0].X) * (T.P[1].Y - T.P[0].Y);
        if (FMath::Abs(Whole) < 1.) continue;
        const int32 X0 = FMath::Max(0, FMath::FloorToInt32((FMath::Min(T.P[0].X, FMath::Min(T.P[1].X, T.P[2].X)) - RoofX) / RoofCell)), X1 = FMath::Min(RoofWide - 1, FMath::FloorToInt32((FMath::Max(T.P[0].X, FMath::Max(T.P[1].X, T.P[2].X)) - RoofX) / RoofCell));
        const int32 Y0 = FMath::Max(0, FMath::FloorToInt32((FMath::Min(T.P[0].Y, FMath::Min(T.P[1].Y, T.P[2].Y)) - RoofY) / RoofCell)), Y1 = FMath::Min(RoofHigh - 1, FMath::FloorToInt32((FMath::Max(T.P[0].Y, FMath::Max(T.P[1].Y, T.P[2].Y)) - RoofY) / RoofCell));
        for (int32 Y = Y0; Y <= Y1; ++Y)
            for (int32 X = X0; X <= X1; ++X)
            {
                const double Px = RoofX + (X + .5) * RoofCell, Py = RoofY + (Y + .5) * RoofCell;
                const double B = ((Px - T.P[0].X) * (T.P[2].Y - T.P[0].Y) - (T.P[2].X - T.P[0].X) * (Py - T.P[0].Y)) / Whole, C = ((T.P[1].X - T.P[0].X) * (Py - T.P[0].Y) - (Px - T.P[0].X) * (T.P[1].Y - T.P[0].Y)) / Whole;
                if (B < -.001 || C < -.001 || B + C > 1.001) continue;
                float& Is = Roof[Y * RoofWide + X];
                Is = FMath::Max(Is, float(T.P[0].Z + (T.P[1].Z - T.P[0].Z) * B + (T.P[2].Z - T.P[0].Z) * C));
            }
    }
    int32 Most = 0;
    for (int32 I = 0; I < Roof.Num(); I += 7)
    {
        int32 Same = 0;
        for (int32 K = 0; K < Roof.Num(); K += 5) Same += FMath::Abs(Roof[K] - Roof[I]) < 6.f ? 1 : 0;
        if (Roof[I] > 300.f && Same > Most) { Most = Same; Level = Roof[I]; }
    }

    // Windows that look the same way from about the same plane make a wall.
    struct FGroup { FVector Out; double Off, Last; TArray<int32> Panes; };
    TArray<FGroup> Groups;
    TArray<int32> Order;
    for (int32 I = 0; I < From.Num(); ++I) Order.Add(I);
    const auto OutOf = [&](int32 I) { const double A = FMath::DegreesToRadians(From[I].Yaw); return FVector(FMath::Cos(A), FMath::Sin(A), 0.); };
    Order.Sort([&](int32 A, int32 B) { return Dot2(From[A].At, OutOf(A)) < Dot2(From[B].At, OutOf(B)); });
    for (const int32 I : Order)
    {
        const FVector Out = OutOf(I);
        const double Off = Dot2(From[I].At, Out);
        FGroup* Its = nullptr;
        for (FGroup& G : Groups) if (Dot2(G.Out, Out) > .99 && Off - G.Off < Near) Its = &G;
        if (!Its) { Its = &Groups.AddDefaulted_GetRef(); Its->Out = Out; Its->Off = Off; }
        Its->Last = Off;
        Its->Panes.Add(I);
    }
    for (const FGroup& G : Groups)
    {
        const FVector Right(G.Out.Y, -G.Out.X, 0.);
        // Where the wall is: the outermost large face that is not far before the windows.
        double Off = -1.e9, R0 = 1.e9, R1 = -1.e9, High = 0.;
        for (const FTri& T : All) if (Dot2(T.N, G.Out) > .98 && T.Area > 40000.) { const double D = Dot2(T.P[0], G.Out); if (D > G.Off - 15. && D < G.Last + Near) Off = FMath::Max(Off, D); }
        if (Off < -1.e8) Off = G.Last;
        for (const FTri& T : All)
        {
            if (Dot2(T.N, G.Out) < .98 || FMath::Abs(Dot2(T.P[0], G.Out) - Off) > 4.) continue;
            for (const FVector& P : T.P) { R0 = FMath::Min(R0, Dot2(P, Right)); R1 = FMath::Max(R1, Dot2(P, Right)); High = FMath::Max(High, P.Z); }
        }
        if (R1 - R0 < 200. || High < 400.) continue;
        FPalmHouseWall& Wall = Walls.AddDefaulted_GetRef();
        Wall.Spot.Right = Right; Wall.Spot.Out = G.Out;
        Wall.Spot.Foot = Right * R0 + G.Out * Off;
        Wall.Wide = R1 - R0;
        for (const int32 I : G.Panes) Wall.Panes.Add({Dot2(From[I].At, Right) - R0, From[I].At.Z, FMath::Min(0., Dot2(From[I].At, G.Out) - Off), From[I].Wide, From[I].High, From[I].Kind});
        Wall.Panes.Sort([](const FPalmHouseWall::FPane& A, const FPalmHouseWall::FPane& B) { return A.U != B.U ? A.U < B.U : A.R < B.R; });

        if (Wall.Panes.ContainsByPredicate([](const FPalmHouseWall::FPane& P) { return P.O < -5.; }))
            for (const FTri& T : All)
            {
                const double O = Dot2(T.P[0], G.Out) - Off;
                if (Dot2(T.N, G.Out) < .98 || O < -60. || O > Near) continue;
                FPalmHouseWall::FFace& F = Wall.Faces.AddDefaulted_GetRef();
                F.O = O;
                for (int32 K = 0; K < 3; ++K) F.P[K] = FVector2D(Dot2(T.P[K], Right) - R0, T.P[K].Z);
            }

        // How high it is, foot by foot: a hut on the roof may stand flush with it, and a wing may be lower.
        TArray<double> Tops;
        for (double R = 25.; R < Wall.Wide; R += 50.)
        {
            double Its = 0.;
            for (const FTri& T : All)
            {
                if (Dot2(T.N, G.Out) < .98 || FMath::Abs(Dot2(T.P[0], G.Out) - Off) > 4.) continue;
                for (int32 K = 0; K < 3; ++K)
                {
                    const double A = Dot2(T.P[K], Right) - R0 - R, B = Dot2(T.P[(K + 1) % 3], Right) - R0 - R;
                    if ((A <= 0.) != (B <= 0.)) Its = FMath::Max(Its, T.P[K].Z + (T.P[(K + 1) % 3].Z - T.P[K].Z) * A / (A - B));
                }
            }
            Tops.Add(Its);
        }
        int32 Wide = 0;
        for (const double Each : Tops)
        {
            int32 Same = 0;
            for (const double Other : Tops) Same += FMath::Abs(Other - Each) < 20. ? 1 : 0;
            if (Each < 300.) continue;
            if (Same > Wide || (Same == Wide && Each > Wall.High)) { Wide = Same; Wall.High = Each; }
        }
        int32 Run = 0;
        for (int32 I = 0; I <= Tops.Num(); ++I)
        {
            if (I < Tops.Num() && Tops[I] > Wall.High - 40.) continue;
            double A = Run * 50., B = FMath::Min(I * 50., Wall.Wide);
            if (A < 60.) A = 0.;
            if (B > Wall.Wide - 60.) B = Wall.Wide;
            if (B - A > 150.) Wall.Runs.Add(FVector2D(A, B));
            if (B - A > Wall.To - Wall.From) { Wall.From = A; Wall.To = B; }
            Run = I + 1;
        }

        // What stands out from it already.
        for (const FTri& T : All)
        {
            if (T.N.Z < .95 || T.P[0].Z < 200. || T.P[0].Z > High - 60.) continue;
            double A0 = 1.e9, A1 = -1.e9, B0 = 1.e9, B1 = -1.e9;
            for (const FVector& P : T.P) { const double R = Dot2(P, Right) - R0, O = Dot2(P, G.Out) - Off; A0 = FMath::Min(A0, R); A1 = FMath::Max(A1, R); B0 = FMath::Min(B0, O); B1 = FMath::Max(B1, O); }
            if (B1 < 40. || B1 > 260. || A1 < -300. || A0 > Wall.Wide + 300.) continue;
            FPalmHouseWall::FLedge* Its = nullptr;
            for (FPalmHouseWall::FLedge& L : Wall.Ledges) if (FMath::Abs(L.U - T.P[0].Z) < 5. && A0 < L.R1 + 30. && A1 > L.R0 - 30.) Its = &L;
            if (!Its) { Its = &Wall.Ledges.AddDefaulted_GetRef(); Its->U = T.P[0].Z; Its->R0 = A0; Its->R1 = A1; }
            Its->R0 = FMath::Min(Its->R0, A0); Its->R1 = FMath::Max(Its->R1, A1); Its->Deep = FMath::Max(Its->Deep, B1); Its->Back = FMath::Max(Its->Back, -B0);
        }
        for (int32 I = Wall.Ledges.Num() - 1; I >= 0; --I)
        {
            // The top of a balustrade is a ledge, too, a thin one: it belongs to the one below it.
            FPalmHouseWall::FLedge& L = Wall.Ledges[I];
            for (const FTri& T : All)
                if (Dot2(T.N, G.Out) > .95 && Dot2(T.P[0], G.Out) - Off > L.Deep - 45. && FMath::Max(T.P[0].Z, FMath::Max(T.P[1].Z, T.P[2].Z)) > L.U + 60. && FMath::Min(T.P[0].Z, FMath::Min(T.P[1].Z, T.P[2].Z)) < L.U + 30.
                    && FMath::Max(Dot2(T.P[0], Right), FMath::Max(Dot2(T.P[1], Right), Dot2(T.P[2], Right))) - R0 > L.R0 + 40. && FMath::Min(Dot2(T.P[0], Right), FMath::Min(Dot2(T.P[1], Right), Dot2(T.P[2], Right))) - R0 < L.R1 - 40.) L.bFenced = true;
        }
        Wall.Ledges.Sort([](const FPalmHouseWall::FLedge& A, const FPalmHouseWall::FLedge& B) { return A.U != B.U ? A.U < B.U : A.R0 < B.R0; });

        for (int32 I = 0; I < Wall.Panes.Num(); ++I)
        {
            const FPalmHouseWall::FPane& P = Wall.Panes[I];
            if (P.Kind != 0 || P.U < 380.) continue;
            FPalmHouseWall::FRow* Its = nullptr;
            for (FPalmHouseWall::FRow& Row : Wall.Rows) if (FMath::Abs(Row.U - P.U) < 40.) Its = &Row;
            if (!Its) { Its = &Wall.Rows.AddDefaulted_GetRef(); Its->U = P.U; Its->High = P.High; Its->Floor = P.U - P.High * .5 - 78.; }
            Its->Panes.Add(I);
        }
        for (FPalmHouseWall::FRow& Row : Wall.Rows)
        {
            Row.Panes.Sort([&Wall](int32 A, int32 B) { return Wall.Panes[A].R < Wall.Panes[B].R; });
            for (int32 I = 0; I < Wall.Ledges.Num(); ++I)
                if (Wall.Ledges[I].U < Row.U - 60. && Wall.Ledges[I].U > Row.U - 340. && Wall.Ledges[I].R0 < 20. && Wall.Ledges[I].R1 > Wall.Wide - 20.) { Row.Ledge = I; Row.Floor = Wall.Ledges[I].U; }
        }
        Wall.Rows.Sort([](const FPalmHouseWall::FRow& A, const FPalmHouseWall::FRow& B) { return A.U < B.U; });
    }
    return Walls.Num() > 0;
}
