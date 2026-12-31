// Optional print on the centre skirt of Mantis 07. The mesh stores the
// actual lip of the break, including different samples at street distance.
#pragma once

#include "PalmPicture.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace PalmMantisBadge
{
using FPanel = PalmCarShapes::FPart;

static UMaterialInterface* Load(UObject* Owner)
{
    TArray<FColor> Pixels;
    int32 W = 0, H = 0;
    if (FParse::Param(FCommandLine::Get(), TEXT("NoMantisBadge")) ||
        !PalmPicture::Read(TEXT("MantisBadge"), Pixels, W, H) ||
        W < 32 || W > 1024 || H != W) return nullptr;

    UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/PalmHeat/World/Materials/M_Palm_Solid.M_Palm_Solid"), nullptr, LOAD_NoWarn | LOAD_Quiet);
    if (!Base) return nullptr;
    PalmPicture::FSizes Chain;
    PalmPicture::Shrink(MoveTemp(Pixels), W, H, PalmPicture::EUse::Colour, Chain);
    UTexture2D* Print = PalmPicture::Make(Chain, false);
    if (!Print) return nullptr;
    UMaterialInstanceDynamic* Paint = UMaterialInstanceDynamic::Create(Base, Owner);
    if (!Paint) return nullptr;
    Paint->SetTextureParameterValue(TEXT("Albedo"), Print);
    Paint->SetVectorParameterValue(TEXT("Tint"), FLinearColor::White);
    Paint->SetVectorParameterValue(TEXT("Glow"), FLinearColor::Black);
    Paint->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(1.f,1.f,0.f,0.f));
    Paint->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor::Black);
    Paint->SetScalarParameterValue(TEXT("Opacity"), 1.f);
    Paint->SetScalarParameterValue(TEXT("Roughness"), .53f);
    Paint->SetScalarParameterValue(TEXT("Metallic"), .04f);
    Paint->SetScalarParameterValue(TEXT("UseSurfaceMask"), 0.f);
    return Paint;
}

struct FEdges
{
    TArray<FVector> Rows[2];

    bool Read(const FPanel& Panel)
    {
        for (const auto& C : Panel.Corners)
        {
            const FVector& P = C.P;
            if (FMath::Abs(P.X) < 15. && P.Z >= 79. && P.Z <= 129. &&
                FMath::IsNearlyEqual(FMath::Abs(P.Y), 166., .005) && P.Y*C.N.Y > 165.)
                Rows[P.Y > 0. ? 1 : 0].Add(P);
        }
        for (auto& Lip : Rows)
        {
            Lip.Sort([](const FVector& A, const FVector& B){ return A.Z < B.Z; });
            if (Lip.Num() < 2 || Lip.Num() > 128 || Lip[0].Z != 79. || Lip.Last().Z != 129.) return false;
            for (int32 I = 1; I < Lip.Num(); ++I)
                if (Lip[I].Z <= Lip[I-1].Z) return false;
        }
        return true;
    }

    void Stamp(FPanel& Panel, int32 End) const
    {
        // The original inspection stripes are below the wrap. Keep the
        // shallow chips above it, and the burn and curled metal above both.
        for (auto& C : Panel.Corners)
        {
            FVector& P = C.P;
            const double Y = FMath::Abs(P.Y);
            if (FMath::Abs(P.X) > 54. || P.Z < 79. || P.Z > 129. || Y < 165.99) continue;
            if (FMath::IsNearlyEqual(Y, 166.20, .005) && (P.Z == 80. || P.Z == 128.))
                P.Y = FMath::Sign(P.Y)*166.04;
            // The four inner fasteners land on the lettering. Move their
            // entire shanks and caps to the upper and lower print margins.
            if (FMath::Abs(FMath::Abs(P.X)-22.) < 2.1 && (Y > 167. || FMath::Abs(Y-166.) < .005))
            {
                if (FMath::Abs(P.Z-88.) < 2.1) P.Z -= 4.6;
                if (FMath::Abs(P.Z-121.) < 2.1) P.Z += 3.6;
            }
        }
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const double Sign = Side ? 1. : -1.;
            const FVector Normal(0., Sign, 0.);
            const int32 First = Panel.Corners.Num();
            for (const FVector& P : Rows[Side])
            {
                const double Bevel = FMath::Max(0., FMath::Abs(P.Z-104.)-21.);
                const double Outside = (End ? 1. : -1.)*(51.5-Bevel);
                // UV0 is used as a colour map only in material slot 1.
                // Both halves sample the same continuous sheet. Reverse U
                // on the other flank so the letters always read forwards.
                const auto Vertex = [&](double X)
                {
                    Panel.Corners.Add({FVector(X, Sign*166.12, P.Z), Normal, FLinearColor::White,
                        float(.5 + Sign*X/104.), float(.5 - (P.Z-104.)/100.)});
                };
                const uint32 A = uint32(Panel.Corners.Num());
                Vertex(P.X);
                Vertex(Outside);
                if (int32(A) > First)
                {
                    Panel.Tri(1, A-2, A-1, A);
                    Panel.Tri(1, A-1, A+1, A);
                }
            }
        }
    }
};

// Validate all four panels before changing any of them. Leave the ordinary
// tank untouched if this build has no print or uses another hull revision.
static UMaterialInterface* Apply(UObject* Owner, FPanel* Near, FPanel* Street)
{
    UMaterialInterface* Paint = Load(Owner);
    if (!Paint) return nullptr;
    FEdges Edge[2];
    FPanel* Levels[] = {Near, Street};
    for (int32 L = 0; L < 2; ++L)
    {
        FEdges Mate;
        if (!Edge[L].Read(Levels[L][0]) || !Mate.Read(Levels[L][1]) ||
            Edge[L].Rows[0] != Mate.Rows[0] || Edge[L].Rows[1] != Mate.Rows[1])
        {
            UE_LOG(LogTemp, Warning, TEXT("PALM_RIFT unmatched badge edges, keeping original skirts"));
            return nullptr;
        }
    }
    for (int32 L = 0; L < 2; ++L)
        for (int32 End = 0; End < 2; ++End)
            Edge[L].Stamp(Levels[L][End], End);
    UE_LOG(LogTemp, Display, TEXT("PALM_RIFT badge=1 faces=2 near_rows=%d far_rows=%d"),
        Edge[0].Rows[1].Num(), Edge[1].Rows[1].Num());
    return Paint;
}
}
