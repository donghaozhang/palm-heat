#include "PalmHotelLobby.h"
#include "PalmCarWreck.h"
#include "PalmMapBeachLot.h"
#include "PalmPackPaintTest.h"
#include "PalmVehicle.h"
#include "Components/BoxComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DecalActor.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "LandscapeProxy.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/UObjectIterator.h"

using namespace PalmHN;

namespace PalmLobby
{

enum ESlot : uint8 { Wall, Trim, Accent, White, RoomA, RoomB, RoomC, Frame, Cloth, Wood, Crack, Brick, Concrete, Cut, Debris, Rubble, Bar, FloorTile, Glass, Lamp, Brass, Green, Leaf, Rug, Coral, Pave, Block, Panel, Count };
const TCHAR* Names[Count] = { TEXT("MI_LB_Wall"), TEXT("MI_LB_Trim"), TEXT("MI_LB_Accent"), TEXT("MI_LB_White"), TEXT("MI_LB_RoomA"), TEXT("MI_LB_RoomB"), TEXT("MI_LB_RoomC"), TEXT("MI_LB_Frame"), TEXT("MI_LB_Cloth"),
    TEXT("MI_LB_Wood"), TEXT("MI_LB_Crack"), TEXT("MI_LB_Brick"), TEXT("MI_LB_Concrete"), TEXT("MI_LB_Cut"), TEXT("MI_LB_Debris"), TEXT("MI_LB_Rubble"), TEXT("MI_LB_Bar"), TEXT("MI_LB_Floor"), TEXT("MI_LB_Glass"),
    TEXT("M_LB_Lamp"), TEXT("MI_LB_Brass"), TEXT("MI_LB_Green"), TEXT("MI_LB_Leaf"), TEXT("MI_LB_Rug"), TEXT("MI_LB_Coral"), TEXT("MI_LB_Pave"), TEXT("MI_LB_Block"), TEXT("M_LB_Panel") };

constexpr double X0 = 1750., Y0 = 11200., W = 2200., L = 1500., Sl = 24., Deep = 135.;
const double Lv[4] = { 0., 480., 810., 1140. };
const FBox2D Zone(FVector2D(900., 9900.), FVector2D(6500., 14200.));
const FBox2D Away(FVector2D(950., 10330.), FVector2D(4150., 13250.));

struct FSide { FVector2D O, U, N; double From, To, Step; int32 Bays; };
TArray<FVector2D> On(const FSide& R, double U0, double U1, double D0, double D1) { return { R.O + R.U * U0 - R.N * D0, R.O + R.U * U0 - R.N * D1, R.O + R.U * U1 - R.N * D1, R.O + R.U * U1 - R.N * D0 }; }
TArray<FVector2D> Round(double X, double Y, double R, int32 N = 12)
{
    TArray<FVector2D> P;
    for (int32 I = 0; I < N; ++I) { const double A = 2. * UE_PI * (I + .5) / N; P.Add(FVector2D(X + R * FMath::Cos(A), Y + R * FMath::Sin(A))); }
    return P;
}
double Noise(const FVector& P) { return double(FMath::PerlinNoise3D(P)); }
}
namespace LB = PalmLobby;
static bool GLobbyHold = false;
static double GLobbyHoldSeen = 0.;

bool UPalmHotelLobby::Asked()
{
    static const bool bAsked = [] { int32 V = 0; return FParse::Value(FCommandLine::Get(), TEXT("-PalmHotelLobby="), V) && V != 0; }();
    return bAsked;
}
UPalmHotelLobby* UPalmHotelLobby::In(const UObject* C) { const UWorld* World = C ? C->GetWorld() : nullptr; return World ? World->GetSubsystem<UPalmHotelLobby>() : nullptr; }
bool UPalmHotelLobby::Around(const FVector& P) { return Asked() && LB::Zone.IsInside(FVector2D(P.X, P.Y)); }
bool UPalmHotelLobby::Holds(const APalmVehicle& V)
{
    if (!GLobbyHold) return false;
    const FVector P = V.GetActorLocation();
    return P.X > 120. && P.X < 700. && P.Y > 11450. && P.Y < 15500. && V.GetActorForwardVector().Y < -.5;
}
static FAutoConsoleCommandWithWorldAndArgs CmdLobbyDrive(TEXT("palm.Lobby.Drive"), TEXT("palm.Lobby.Drive X0 Y0 X1 Y1 kmh [second]: a car's box without a car goes that way (for stills)"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
    {
        if (UPalmHotelLobby* S = UPalmHotelLobby::In(World); S && A.Num() >= 5) S->Ghost(FVector2D(FCString::Atod(*A[0]), FCString::Atod(*A[1])), FVector2D(FCString::Atod(*A[2]), FCString::Atod(*A[3])), FCString::Atod(*A[4]), A.Num() > 5 ? FCString::Atod(*A[5]) : 0.);
    }));
FString UPalmHotelLobby::SlotPath(int32 S) const { return S < LB::Count ? FString::Printf(TEXT("/Game/PalmHeat/HotelNew/%s.%s"), LB::Names[S], LB::Names[S]) : FString(); }
void UPalmHotelLobby::Clear() { Rammers.Reset(); bPending = bLose = bLost = GLobbyHold = false; LoseAt = 1.e9; Super::Clear(); }
void UPalmHotelLobby::Deinitialize()
{
    if (bGrass) ALandscapeProxy::RemoveExclusionBox(FWeakObjectPtr(this));
    bGrass = false;
    Super::Deinitialize();
}

int32 UPalmHotelLobby::HideThings()
{
    UWorld* World = GetWorld();
    int32 Count = 0;
    auto Stays = [](const FString& Name) { return Name.StartsWith(TEXT("SM_Floor")) || Name.StartsWith(TEXT("SM_Street_")) || Name.StartsWith(TEXT("SM_StreetCorner")) || Name.StartsWith(TEXT("SM_Curb")) || Name.StartsWith(TEXT("SM_Road")) || Name.Contains(TEXT("Junction")); };
    for (ULevel* Level : World->GetLevels())
        for (AActor* Actor : Level ? Level->Actors : TArray<TObjectPtr<AActor>>())
        {
            if (!Actor || !Actor->HasAnyFlags(RF_WasLoaded) || Hidden.Contains(Actor) || Actor->IsA<ADirectionalLight>() || !Actor->GetRootComponent()) continue;
            const AStaticMeshActor* M = Cast<AStaticMeshActor>(Actor);
            const FString Class = Actor->GetClass()->GetPathName();
            const bool bPack = Class.StartsWith(TEXT("/Game/")) && !Class.StartsWith(TEXT("/Game/PalmHeat/"));
            if (!M && !Actor->IsA<ALight>() && !Actor->IsA<ADecalActor>() && !bPack) continue;
            FVector Mid = Actor->GetRootComponent()->GetComponentLocation();
            if (FMath::Abs(Mid.X - 2500.) > 4500. || FMath::Abs(Mid.Y - 11900.) > 4500.) continue;
            if (M || bPack)
            {
                FVector O, E;
                Actor->GetActorBounds(false, O, E, false);
                if (E.X > 1500. || E.Y > 1500.) continue;
                if (!E.IsNearlyZero()) Mid = O;
                const UStaticMesh* Mesh = M && M->GetStaticMeshComponent() ? M->GetStaticMeshComponent()->GetStaticMesh() : nullptr;
                if (Mesh && Stays(Mesh->GetName())) continue;
            }
            if (!LB::Away.IsInside(FVector2D(Mid.X, Mid.Y))) continue;
            Actor->SetActorHiddenInGame(true);
            Actor->SetActorEnableCollision(false);
            TInlineComponentArray<USceneComponent*> Parts(Actor);
            for (USceneComponent* Part : Parts) if (Part) Part->SetVisibility(false, false);
            Hidden.Add(Actor);
            ++Count;
        }
    for (TObjectIterator<UInstancedStaticMeshComponent> It; It; ++It)
    {
        UInstancedStaticMeshComponent* Group = *It;
        if (!IsValid(Group) || Group->GetWorld() != World || !Group->IsRegistered() || !Group->GetOwner() || !Group->GetOwner()->HasAnyFlags(RF_WasLoaded) || Group->GetOwner()->GetClass()->GetName().Contains(TEXT("Landscape"))) continue;
        const FBox B = Group->Bounds.GetBox();
        if (B.Max.X < LB::Away.Min.X || B.Min.X > LB::Away.Max.X || B.Max.Y < LB::Away.Min.Y || B.Min.Y > LB::Away.Max.Y) continue;
        if (Group->GetStaticMesh() && Stays(Group->GetStaticMesh()->GetName())) continue;
        TArray<int32> There;
        FTransform T;
        for (int32 I = 0; I < Group->GetInstanceCount(); ++I) if (Group->GetInstanceTransform(I, T, true) && LB::Away.IsInside(FVector2D(T.GetLocation().X, T.GetLocation().Y))) There.Add(I);
        if (There.IsEmpty()) continue;
        UHierarchicalInstancedStaticMeshComponent* Tree = Cast<UHierarchicalInstancedStaticMeshComponent>(Group);
        const bool bWas = Tree && Tree->bAutoRebuildTreeOnInstanceChanges;
        if (Tree) Tree->bAutoRebuildTreeOnInstanceChanges = false;
        for (int32 K = There.Num() - 1; K >= 0; --K) if (Group->RemoveInstance(There[K])) ++Count;
        if (Tree) { Tree->bAutoRebuildTreeOnInstanceChanges = bWas; Tree->BuildTreeIfOutdated(false, false); }
    }
    return Count;
}
void UPalmHotelLobby::Place()
{
    UWorld* World = GetWorld();
    const int32 Gone = HideThings();
    if (!bGrass) { ALandscapeProxy::AddExclusionBox(FWeakObjectPtr(this), FBox(FVector(LB::X0 - 800., LB::Y0 - 540., -5000.), FVector(LB::X0 + LB::W + 120., LB::Y0 + LB::L + 520., 5000.))); bGrass = true; }
    double High = 0.;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmLobbyGround), true);
    FString What;
    for (double X = LB::X0 - 140.; X <= LB::X0 + LB::W + 80.; X += 60.)
        for (double Y = LB::Y0 - (X < LB::X0 + 350. ? 500. : 100.); Y <= LB::Y0 + LB::L + 60.; Y += 60.)
        {
            FHitResult Hit;
            if (World->LineTraceSingleByObjectType(Hit, FVector(X, Y, 420.), FVector(X, Y, -400.), FCollisionObjectQueryParams(ECC_WorldStatic), Query) && Hit.ImpactPoint.Z > High) { High = Hit.ImpactPoint.Z; What = FString::Printf(TEXT("%s@(%.0f,%.0f)"), *GetNameSafe(Cast<UStaticMeshComponent>(Hit.GetComponent()) ? (UObject*)Cast<UStaticMeshComponent>(Hit.GetComponent())->GetStaticMesh() : (UObject*)Hit.GetComponent()), X, Y); }
        }
    Floor = FMath::Clamp(High + 5., 40., 130.);
    HouseW = LB::W; HouseL = LB::L; HouseH = 1700.;
    const FString Made = BuildAt(FTransform(FRotator::ZeroRotator, FVector(LB::X0, LB::Y0, Floor)));
    UE_LOG(LogTemp, Display, TEXT("PALM_LOBBY placed floor=%.1f highest=%s hidden=%d %s"), Floor, *What, Gone, *Made);
}

void UPalmHotelLobby::Turn(int32 Index, int32 PartIndex, const FTransform& By)
{
    if (!Pieces.IsValidIndex(Index)) return;
    FPiece& Piece = Pieces[Index];
    FPart& Part = Piece.Parts[PartIndex < 0 ? Piece.Parts.Num() - 1 : PartIndex];
    Part.Own.Reset();
    for (FFace& F : Part.F) { for (FVector& P : F.P) P = By.TransformPosition(P); F.N = By.TransformVectorNoScale(F.N); Part.Own.Add(FPlane(F.P[0], F.N)); }
    Refresh(Piece);
}

void UPalmHotelLobby::Design()
{
    using namespace PalmLobby;
    const FSide Sides[4] = {
        { FVector2D(0., 0.), FVector2D(0., 1.), FVector2D(-1., 0.), 0., L, 500., 3 },
        { FVector2D(0., L), FVector2D(1., 0.), FVector2D(0., 1.), 22., W - 22., 550., 4 },
        { FVector2D(0., 0.), FVector2D(1., 0.), FVector2D(0., -1.), 22., W - 22., 550., 4 },
        { FVector2D(W, 0.), FVector2D(0., 1.), FVector2D(1., 0.), 0., L, 500., 3 } };
    UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));

    GroundBatch = BatchOf(TEXT("ground"));
    auto Ground = [&](double Xa, double Xb, double Ya, double Yb, uint8 Top) { return AddBox(ELayer::Slab, FVector(Xa, Ya, -Deep), FVector(Xb, Yb, 0.), Pave, Top, Pave, GroundBatch); };
    for (int32 I = 0; I < 4; ++I) for (int32 J = 0; J < 3; ++J) Ground(I * 550., (I + 1) * 550., J * 500., (J + 1) * 500., FloorTile);
    Ground(-150., 0., -100., L + 60., Pave); Ground(0., W + 80., -100., 0., Pave); Ground(-150., 400., -500., -100., Pave); Ground(0., W + 80., L, L + 60., Pave); Ground(W, W + 80., 0., L, Pave);
    auto Slope = [&](double Xa, double Xb, double Ya, double Yb, const FVector& HighAt, const FVector& LowAt)
    {
        const int32 I = Ground(Xa, Xb, Ya, Yb, Pave);
        const FVector Along = LowAt - HighAt, Side = FVector::CrossProduct(FVector::UpVector, Along).GetSafeNormal();
        FVector N = FVector::CrossProduct(Along, Side).GetSafeNormal();
        if (N.Z < 0.) N = -N;
        FPart& Part = Pieces[I].Parts[0];
        Clip(Part, N, FVector::DotProduct(N, HighAt), Pave);
        for (FFace& F : Part.F) F.bCut = false;
        Refresh(Pieces[I]);
    };
    Slope(-760., -150., -500., L + 60., FVector(-150., 0., 0.), FVector(-760., 0., -Floor - 2.));
    Slope(-150., W + 80., L + 60., L + 520., FVector(0., L + 60., 0.), FVector(0., L + 520., -Floor));

    auto Win = [&](const FSide& R, double W0, double W1, double Z0, double Z1, int32 Panes, int32 BFit, int32 BGlass, TArray<int32>* Out)
    {
        int32 Fit = AddPrism(ELayer::Fit, On(R, W0, W1, 6., 13.), Z0, Z0 + 5., Frame, Frame, Frame, BFit);
        AddPrism(ELayer::Fit, On(R, W0, W1, 6., 13.), Z1 - 5., Z1, Frame, Frame, Frame, BFit, Fit);
        for (int32 M = 0; M <= Panes; ++M) { const double A = FMath::Lerp(W0 + 2.5, W1 - 2.5, double(M) / Panes); AddPrism(ELayer::Fit, On(R, A - 2.5, A + 2.5, 6., 13.), Z0 + 5., Z1 - 5., Frame, Frame, Frame, BFit, Fit); }
        for (int32 M = 0; M < Panes; ++M)
        {
            const int32 G = AddPrism(ELayer::Glass, On(R, FMath::Lerp(W0 + 2.5, W1 - 2.5, double(M) / Panes) + 2.5, FMath::Lerp(W0 + 2.5, W1 - 2.5, double(M + 1) / Panes) - 2.5, 9., 10.4), Z0 + 5., Z1 - 5., Glass, Glass, Glass, BGlass);
            if (Out) Out->Add(G);
        }
    };
    auto Wall1 = [&](const FSide& R, int32 S, double A0, double A1, double W0, double W1, double Z0, double Z1, uint8 Out, uint8 In, int32 B)
    {
        const double Lo = Lv[S], T = Lv[S + 1] - Sl, Top = Lv[S + 1];
        auto Skin = [&](double U0, double U1, double Za, double Zb, double ZbOut)
        {
            if (U1 - U0 < 1. || Zb - Za < 1.) return;
            AddPrism(ELayer::Brick, On(R, U0, U1, 0., 22.), Za, Zb, Brick, Brick, Brick, B, -1, S == 0 ? -1 : 1, In);
            AddPrism(ELayer::Plaster, On(R, U0, U1, -3.5, 0.), Za, ZbOut, Out, Out, Out, B);
            if (S == 0) AddPrism(ELayer::Plaster, On(R, U0, U1, 22., 24.5), Za, Zb, In, In, In, B);
        };
        if (W1 <= W0) { const double M = .5 * (A0 + A1); Skin(A0, M, Lo, T, Top); Skin(M, A1, Lo, T, Top); return; }
        Skin(A0, A1, Lo, Z0, Z0); Skin(A0, W0, Z0, Z1, Z1); Skin(W1, A1, Z0, Z1, Z1); Skin(A0, A1, Z1, T, Top);
    };

    auto Screen = [&](const FSide& R, double U0, double D0, int32 Nu, double Z0, int32 Nz, int32 B)
    {
        for (int32 I = 0; I < Nu; ++I) for (int32 K = 0; K < Nz; ++K)
        {
            const double U = U0 + I * 40., Z = Z0 + K * 40., D1 = D0 + 13.;
            int32 P = AddPrism(ELayer::Ledge, On(R, U, U + 40., D0, D1), Z, Z + 5., Block, Block, Block, B);
            AddPrism(ELayer::Ledge, On(R, U, U + 40., D0, D1), Z + 35., Z + 40., Block, Block, Block, B, P);
            AddPrism(ELayer::Ledge, On(R, U, U + 5., D0, D1), Z + 5., Z + 35., Block, Block, Block, B, P); AddPrism(ELayer::Ledge, On(R, U + 35., U + 40., D0, D1), Z + 5., Z + 35., Block, Block, Block, B, P);
            const FVector2D C2 = R.O + R.U * (U + 20.) - R.N * (.5 * (D0 + D1));
            const FVector C(C2.X, C2.Y, Z + 20.);
            const FVector Ax(R.N.X, R.N.Y, 0.);
            if ((I + K) % 2 == 0)
                for (int32 Q = 0; Q < 4; ++Q)
                {
                    AddPrism(ELayer::Ledge, On(R, U + 9.4, U + 30.6, D0 + 1., D1 - 1.), Z + 18., Z + 22., Block, Block, Block, B, P);
                    Turn(P, -1, FTransform(FQuat::Identity, -C) * FTransform(FQuat(Ax, .25 * UE_PI + .5 * UE_PI * Q), C + FQuat(Ax, .25 * UE_PI + .5 * UE_PI * Q).RotateVector(FVector(0., 0., 10.6))));
                }
            else { AddPrism(ELayer::Ledge, On(R, U + 5., U + 35., D0 + 1., D1 - 1.), Z + 18., Z + 22., Block, Block, Block, B, P); AddPrism(ELayer::Ledge, On(R, U + 18., U + 22., D0 + 1., D1 - 1.), Z + 5., Z + 35., Block, Block, Block, B, P); }
        }
    };
    for (int32 Side = 0; Side < 4; ++Side)
    {
        const FSide& R = Sides[Side];
        for (int32 S = 0; S < 3; ++S)
            for (int32 B = 0; B < R.Bays; ++B)
            {
                const double A0 = FMath::Max(R.From, B * R.Step), A1 = FMath::Min(R.To, (B + 1) * R.Step), Mid = (B + .5) * R.Step;
                const FString Tag = FString::Printf(TEXT("%dq%dq%d"), Side, S, B);
                const int32 BW = BatchOf(TEXT("wall") + Tag), BF = BatchOf(TEXT("fit") + Tag), BG = BatchOf(TEXT("glass") + Tag);
                if (S == 0)
                {
                    if (Side == 0 && B == 0) { Wall1(R, 0, A0, A1, 70., 400., 70., 350., Wall, RoomA, BW); Win(R, 70., 400., 70., 350., 3, BF, BG, nullptr); }
                    else if (Side == 0 && B == 1)
                    {
                        // The way in for someone on foot: the two middle doors stand open.
                        Wall1(R, 0, A0, A1, 640., 930., 5., 370., Wall, RoomA, BW);
                        Win(R, 640., 712., 5., 290., 1, BF, BG, nullptr); Win(R, 858., 930., 5., 290., 1, BF, BG, nullptr);
                        Win(R, 640., 930., 290., 370., 2, BF, BG, nullptr);
                    }
                    else if (Side == 0) { Wall1(R, 0, A0, A1, 1070., 1430., 40., 400., Wall, RoomA, BW); Screen(R, 1070., 4., 9, 40., 9, BatchOf(TEXT("screenW"))); }
                    else if (Side == 1 && B == 2)
                    {
                        Wall1(R, 0, A0, A1, 0., 0., 0., 0., Wall, RoomB, BW);
                        for (int32 K = 0; K < 9; ++K) AddPrism(ELayer::Ledge, On(R, 1135. + K * 60., 1149. + K * 60., -13., -3.5), 0., 440., Trim, Trim, Trim, BW);
                    }
                    else if (Side == 3) Wall1(R, 0, A0, A1, 0., 0., 0., 0., Wall, RoomC, BW);
                    else { Wall1(R, 0, A0, A1, Mid - 175., Mid + 175., 70., 350., Wall, Side == 1 ? RoomB : RoomA, BW); Win(R, Mid - 175., Mid + 175., 70., 350., 3, BF, BG, nullptr); }
                    if (!(Side == 0 && B > 0) && !(Side == 1 && B == 2) && Side < 3) AddPrism(ELayer::Ledge, On(R, Side == 0 ? 60. : Mid - 187., Side == 0 ? 410. : Mid + 187., -12., 0.), 62., 70., Trim, Trim, Trim, BF);
                    continue;
                }
                const double Fl = Lv[S], W0 = Mid - 190., W1 = Mid + 90., Z1 = Fl + 238.;
                const uint8 Paint = B % 3 == 0 ? RoomA : B % 3 == 1 ? RoomC : RoomB;
                Wall1(R, S, A0, A1, W0, W1, Fl + 4., Z1, Wall, Paint, BW);
                TArray<int32> Panes;
                Win(R, W0, W1, Fl + 4., Z1, 3, BF, BG, &Panes);
                AddPrism(ELayer::Plaster, On(R, Mid + 105., Mid + 195., -7., -3.5), Fl + 4., Z1, Accent, Accent, Accent, BW);
                {
                    UStaticMeshComponent* Card = NewObject<UStaticMeshComponent>(Holder);
                    Card->SetMobility(EComponentMobility::Movable);
                    Card->SetStaticMesh(Plane);
                    Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                    Card->SetCastShadow(false);
                    Card->SetupAttachment(Holder->GetRootComponent());
                    const FVector2D M = R.O + R.U * (.5 * (W0 + W1)) - R.N * 32.;
                    Card->SetRelativeTransform(FTransform(FRotator(0., FMath::RadiansToDegrees(FMath::Atan2(R.N.Y, R.N.X)) - 90., 90.), FVector(M.X, M.Y, .5 * (Fl + 4. + Z1)), FVector((W1 - W0) / 100., (Z1 - Fl - 4.) / 100., 1.)));
                    const uint32 Hash = (uint32(Side * 100 + S * 10 + B) + 91u) * 2654435761u;
                    DressRoom(Card, float((Hash >> 9) % 1000u) < 450.f, Hash, B + 3 * S + 2 * Side);
                    Card->RegisterComponent();
                    const int32 At = Cards.Add(Card);
                    for (int32 G : Panes) if (G >= 0) Pieces[G].Card = At;
                }
                if (Side == 3) continue;

                const double E0 = Side == 0 && B == 0 ? -112. : A0, E1 = Side == 0 && B == R.Bays - 1 ? L + 112. : A1;
                AddPrism(ELayer::Ledge, On(R, E0, E1, -112., 0.), Fl - 22., Fl, Trim, Trim, White, BF);
                int32 Rail = AddPrism(ELayer::Fit, On(R, E0, E1, -109., -103.), Fl + 92., Fl + 97., Frame, Frame, Frame, BF);
                AddPrism(ELayer::Fit, On(R, E0, E1, -108., -104.), Fl + 9., Fl + 13., Frame, Frame, Frame, BF, Rail);
                for (double U = E0 + 6.; U < E1 - 2.; U += 17.) AddPrism(ELayer::Fit, On(R, U - .9, U + .9, -107., -105.2), Fl, Fl + 92., Frame, Frame, Frame, BF, Rail);
                if (B > 0) AddPrism(ELayer::Ledge, On(R, B * R.Step - 7., B * R.Step + 7., -100., 0.), Fl, Lv[S + 1] - 22., Trim, Trim, Trim, BF);
            }

        for (int32 B = 0; B < R.Bays; ++B)
        {
            const double A0 = FMath::Max(R.From, B * R.Step), A1 = FMath::Min(R.To, (B + 1) * R.Step);
            const double E0 = Side == 0 && B == 0 ? -150. : A0, E1 = Side == 0 && B == R.Bays - 1 ? L + 150. : A1;
            const int32 BT = BatchOf(FString::Printf(TEXT("top%d"), Side));
            if (Side < 3) AddPrism(ELayer::Ledge, On(R, E0, E1, -150., 0.), Lv[3] - 24., Lv[3] + 2., Trim, Trim, White, BT);
            AddPrism(ELayer::Brick, On(R, A0, A1, 0., 18.), Lv[3], Lv[3] + 62., Wall, Trim, Brick, BT);
        }
    }

    const double Xs[5] = { 42., 550., 1100., 1650., W - 42. }, Ys[4] = { 42., 500., 1000., L - 42. };
    for (int32 S = 0; S < 3; ++S)
    {
        const double Lo = Lv[S], T = Lv[S + 1] - Sl;
        for (int32 I = 0; I < 5; ++I) for (int32 J = 0; J < 4; ++J)
        {
            const int32 B = BatchOf(FString::Printf(TEXT("frame%dq%dq%d"), S, I / 2, J / 2));
            const FVector2D P(Xs[I], Ys[J]);
            const bool bIn = S == 0 && I > 0 && I < 4 && J > 0 && J < 3;
            if (bIn)
            {
                AddPrism(ELayer::Column, Round(P.X, P.Y, 21., 16), Lo, T, White, Concrete, Concrete, B);
                AddPrism(ELayer::Plaster, Round(P.X, P.Y, 25., 16), 0., 26., Brass, Brass, Brass, B);
            }
            else AddBox(ELayer::Column, FVector(P.X - 17., P.Y - 17., Lo), FVector(P.X + 17., P.Y + 17., T), S == 0 ? White : Concrete, Concrete, Concrete, B);
            for (int32 Dir = 0; Dir < 2; ++Dir)
            {
                if ((Dir == 0 && I == 4) || (Dir == 1 && J == 3)) continue;
                const FVector2D Q = Dir == 0 ? FVector2D(Xs[I + 1], Ys[J]) : FVector2D(Xs[I], Ys[J + 1]), D = (Q - P).GetSafeNormal(), N(-D.Y, D.X), E0 = P + D * 21.5, E1 = Q - D * 21.5;
                AddPrism(ELayer::Beam, { E0 - N * 14., E1 - N * 14., E1 + N * 14., E0 + N * 14. }, T - 32., T, S == 0 ? White : Concrete, Concrete, White, B);
            }
        }
        for (int32 I = 0; I < 4; ++I) for (int32 J = 0; J < 3; ++J)
            AddBox(ELayer::Slab, FVector(I * 550., J * 500., T), FVector((I + 1) * 550., (J + 1) * 500., Lv[S + 1]), Concrete, S == 2 ? Concrete : FloorTile, White, BatchOf(FString::Printf(TEXT("slab%dq%dq%d"), S, I / 2, J)));
        if (S == 0) continue;

        const int32 BI = BatchOf(FString::Printf(TEXT("inner%d"), S)), BT = BatchOf(FString::Printf(TEXT("beds%d"), S));
        for (int32 I = 0; I < 4; ++I)
            for (int32 K = 0; K < 2; ++K)
            {
                const double Y = K == 0 ? 690. : 810., Xa = I * 550. + (I ? 7. : 24.), Xb = (I + 1) * 550. - (I < 3 ? 7. : 24.), Dr = Xa + 160.;
                const uint8 P = I % 3 == 0 ? RoomA : I % 3 == 1 ? RoomC : RoomB;
                AddBox(ELayer::Inner, FVector(Xa, Y - 5., Lo), FVector(Dr, Y + 5., T), P, Brick, Brick, BI);
                AddBox(ELayer::Inner, FVector(Dr + 90., Y - 5., Lo), FVector(Xb, Y + 5., T), P, Brick, Brick, BI);
                AddBox(ELayer::Inner, FVector(Dr, Y - 5., Lo + 210.), FVector(Dr + 90., Y + 5., T), P, Brick, Brick, BI);
                const double By = K == 0 ? 330. : 960., Bx = I * 550. + 200.;
                const int32 Bed = AddBox(ELayer::Fit, FVector(Bx, By, Lo), FVector(Bx + 165., By + 205., Lo + 26.), Wood, Wood, Wood, BT);
                AddBox(ELayer::Fit, FVector(Bx + 4., By + 4., Lo + 26.), FVector(Bx + 161., By + 201., Lo + 50.), White, I % 2 ? Cloth : Green, White, BT, Bed);
                AddBox(ELayer::Fit, FVector(Bx + 190., By + 20., Lo), FVector(Bx + 240., By + 70., Lo + 55.), Wood, Wood, Wood, BT);
            }
        for (int32 I = 1; I < 4; ++I) { AddBox(ELayer::Inner, FVector(I * 550. - 6., 60., Lo), FVector(I * 550. + 6., 482., T - 32.), RoomB, Brick, Brick, BI); AddBox(ELayer::Inner, FVector(I * 550. - 6., 1018., Lo), FVector(I * 550. + 6., L - 60., T - 32.), RoomA, Brick, Brick, BI); }
    }

    const int32 BFront = BatchOf(TEXT("canopy"));
    for (int32 K = 0; K < 4; ++K)
    {
        const double Ya = 585. + K * 100., Rise = 34. * (K % 2 ? -1. : 1.), A = FMath::Atan2(Rise, 100.), Half = 50. / FMath::Cos(A);
        const int32 P = AddBox(ELayer::Ledge, FVector(-430., -Half, -6.), FVector(1., Half, 6.), Trim, Trim, White, BFront);
        Turn(P, 0, FTransform(FQuat(FVector(1., 0., 0.), A), FVector(0., Ya + 50., 415.)));
    }
    AddBox(ELayer::Ledge, FVector(-420., 585., 384.), FVector(-408., 985., 398.), Accent, Accent, Accent, BFront);
    AddPrism(ELayer::Column, Round(-414., 640., 5., 10), 0., 384., Accent, Accent, Accent, BFront); AddPrism(ELayer::Column, Round(-414., 930., 5., 10), 0., 384., Accent, Accent, Accent, BFront);
    const int32 BPylon = BatchOf(TEXT("pylon"));
    for (int32 K = 0; K < 6; ++K) AddBox(ELayer::Brick, FVector(-190., -178., K * 260.), FVector(60., -122., (K + 1) * 260.), Coral, Coral, Coral, BPylon);
    AddBox(ELayer::Ledge, FVector(-200., -188., 1560.), FVector(70., -112., 1575.), Trim, Trim, Trim, BPylon);
    const int32 BSign = BatchOf(TEXT("sign"));
    double Pen = 175.;
    auto Letters = [&](const TCHAR* Text)
    {
        for (const TCHAR* C = Text; *C; ++C)
        {
            if (*C == TEXT(' ')) { Pen += 55.; continue; }
            constexpr double Wd = 88., Hg = 150., T = 21., Z = 1174.;
            int32 P = -1;
            auto Bar1 = [&](double Ua, double Ub, double Za, double Zb) { P = AddBox(ELayer::Fit, FVector(-96., Pen + Ua, Z + Za), FVector(-80., Pen + Ub, Z + Zb), Trim, Trim, Trim, BSign, P); };
            if (*C == TEXT('L')) { Bar1(0., T, 0., Hg); Bar1(T, Wd * .85, 0., T); }
            if (*C == TEXT('I')) { Bar1(0., T, 0., Hg); Pen -= Wd - T; }
            if (*C == TEXT('D')) { Bar1(0., T, 0., Hg); Bar1(T, Wd - 10., 0., T); Bar1(T, Wd - 10., Hg - T, Hg); Bar1(Wd - T, Wd, 10., Hg - 10.); }
            if (*C == TEXT('O')) { Bar1(0., T, 8., Hg - 8.); Bar1(8., Wd - 8., 0., T); Bar1(8., Wd - 8., Hg - T, Hg); Bar1(Wd - T, Wd, 8., Hg - 8.); }
            if (*C == TEXT('H')) { Bar1(0., T, 0., Hg); Bar1(Wd - T, Wd, 0., Hg); Bar1(T, Wd - T, .5 * (Hg - T), .5 * (Hg + T)); }
            if (*C == TEXT('T')) { Bar1(.5 * (Wd - T), .5 * (Wd + T), 0., Hg - T); Bar1(0., Wd, Hg - T, Hg); }
            if (*C == TEXT('E')) { Bar1(0., T, 0., Hg); Bar1(T, Wd * .85, 0., T); Bar1(T, Wd * .75, .5 * (Hg - T), .5 * (Hg + T)); Bar1(T, Wd * .85, Hg - T, Hg); }
            for (const double U : { 6., *C == TEXT('I') ? 9. : 60. }) P = AddBox(ELayer::Fit, FVector(-90., Pen + (*C == TEXT('I') ? Wd - T : *C == TEXT('T') ? 32. : 0.) + (*C == TEXT('T') ? 6. : U), 1142.), FVector(-86., Pen + (*C == TEXT('I') ? Wd - T : *C == TEXT('T') ? 32. : 0.) + (*C == TEXT('T') ? 6. : U) + 4., 1174.5), Frame, Frame, Frame, BSign, P);
            Pen += Wd + 24.;
        }
    };
    Letters(TEXT("LIDO HOTEL"));
    const int32 BRoof = BatchOf(TEXT("roof"));
    for (int32 I = 0; I < 5; ++I) AddBox(ELayer::Fit, FVector(500. + I * 290., 520. + (I % 2) * 330., Lv[3]), FVector(640. + I * 290., 650. + (I % 2) * 330., Lv[3] + 100.), Frame, Frame, Frame, BRoof);
    AddBox(ELayer::Brick, FVector(1500., 420., Lv[3]), FVector(2000., 1050., Lv[3] + 230.), Trim, Trim, Trim, BRoof);
    Screen(Sides[3], 560., 1430., 14, 0., 5, BatchOf(TEXT("screenI")));
    Furnish();
}

void UPalmHotelLobby::Furnish()
{
    using namespace PalmLobby;
    auto Cell = [&](double X, double Y) { return BatchOf(FString::Printf(TEXT("lobby%dq%d"), int32(X / 400.), int32(Y / 400.))); };
    auto Box = [&](double Xa, double Xb, double Ya, double Yb, double Za, double Zb, uint8 Slot, int32 Join = -1) { return AddBox(ELayer::Fit, FVector(Xa, Ya, Za), FVector(Xb, Yb, Zb), Slot, Slot, Slot, Cell(Xa, Ya), Join); };
    auto Sofa = [&](double X, double Y, double Yaw, uint8 Fabric)
    {
        const FTransform At(FRotator(0., Yaw, 0.), FVector(X, Y, 0.));
        const int32 B = Cell(X, Y);
        auto Part = [&](const FVector& Mn, const FVector& Mx, uint8 Slot, int32 Join) { const int32 I = AddBox(ELayer::Fit, Mn, Mx, Slot, Slot, Slot, B, Join); Turn(I, -1, At); return I; };
        const int32 S = Part(FVector(-105., -42., 10.), FVector(105., 42., 30.), Fabric, -1);
        for (int32 K = 0; K < 4; ++K) Part(FVector(K % 2 ? 90. : -98., K / 2 ? 28. : -36., 0.), FVector(K % 2 ? 98. : -90., K / 2 ? 36. : -28., 10.), Brass, S);
        Part(FVector(-105., 26., 30.), FVector(105., 44., 80.), Fabric, -1); Part(FVector(-108., -42., 30.), FVector(-90., 26., 60.), Fabric, -1); Part(FVector(90., -42., 30.), FVector(108., 26., 60.), Fabric, -1);
        for (int32 K = 0; K < 3; ++K) { Part(FVector(-88. + K * 59.4, -40., 30.), FVector(-31. + K * 59.4, 24., 46.), Fabric, -1); if (K != 1) Part(FVector(-80. + K * 59.4, 4., 46.), FVector(-40. + K * 59.4, 20., 82.), K ? Accent : White, -1); }
    };
    auto Table = [&](double X, double Y, double R)
    {
        const int32 B = Cell(X, Y);
        const int32 T = AddPrism(ELayer::Fit, Round(X, Y, R, 18), 38., 42., White, White, White, B);
        AddPrism(ELayer::Fit, Round(X, Y, 5., 10), 2., 38., Brass, Brass, Brass, B, T); AddPrism(ELayer::Fit, Round(X, Y, R * .55, 14), 0., 2., Brass, Brass, Brass, B, T);
        AddPrism(ELayer::Fit, Round(X + 8., Y - 5., 7., 10), 42., 66., Coral, Coral, Coral, B);
        Box(X - 30., X - 8., Y + 4., Y + 20., 42., 45., Accent); Box(X - 27., X - 6., Y + 5., Y + 19., 45., 47., RoomC);
    };
    auto Plant = [&](double X, double Y, double High)
    {
        const int32 B = Cell(X, Y), P = AddPrism(ELayer::Fit, Round(X, Y, 25., 12), 0., 48., Coral, Coral, Coral, B);
        (void)P;
        const int32 G = AddPrism(ELayer::Fit, Round(X, Y, 4., 6), 48., 48. + High * .4, Leaf, Leaf, Leaf, B);
        for (int32 K = 0; K < 22; ++K)
        {
            const double Len = High * (.65 + .4 * Rng.FRand());
            AddBox(ELayer::Fit, FVector(-4.5, -.35, 0.), FVector(4.5, .35, Len), Leaf, Leaf, Leaf, B, G);
            Turn(G, -1, FTransform(FRotator(0., Rng.FRand() * 360., 12. + 52. * Rng.FRand()), FVector(X, Y, 48. + High * .4 * Rng.FRand())));
        }
    };
    auto Lamp1 = [&](double X, double Y, double Z, double R)
    {
        const int32 B = Cell(X, Y);
        const int32 P = AddBox(ELayer::Fit, FVector(X - .7, Y - .7, Z + R), FVector(X + .7, Y + .7, Lv[1] - Sl), Brass, Brass, Brass, B);
        AddPrism(ELayer::Fit, Round(X, Y, R, 14), Z - R * .5, Z + R * .5, Lamp, Lamp, Lamp, B, P); AddPrism(ELayer::Fit, Round(X, Y, R * .74, 14), Z + R * .5, Z + R, Lamp, Lamp, Lamp, B, P); AddPrism(ELayer::Fit, Round(X, Y, R * .74, 14), Z - R, Z - R * .5, Lamp, Lamp, Lamp, B, P);
    };

    Box(130., 640., 180., 440., 0., 1.4, Rug); Box(170., 680., 600., 960., 0., 1.4, Rug);
    Sofa(300., 400., 0., Green); Sofa(300., 190., 180., Green); Table(300., 295., 38.); Table(500., 300., 26.);
    Sofa(330., 900., 0., Cloth); Sofa(330., 650., 180., Cloth); Table(330., 775., 42.); Sofa(560., 770., 90., Green);
    Sofa(960., 210., 180., Cloth); Sofa(960., 460., 0., Cloth); Table(960., 335., 40.); Sofa(1260., 330., 90., Green); Table(1130., 330., 24.);
    Plant(80., 560., 120.); Plant(80., 960., 130.); Plant(700., 110., 150.); Plant(1430., 120., 140.); Plant(90., 1420., 120.); Plant(810., 1130., 130.); Plant(1490., 900., 150.);

    {
        const int32 B = Cell(620., 700.);
        const int32 T = AddBox(ELayer::Fit, FVector(610., 975., 14.), FVector(720., 1035., 20.), Rug, Brass, Brass, B);
        for (int32 K = 0; K < 4; ++K) { const double X = K % 2 ? 716. : 612., Y = K / 2 ? 1031. : 977.; AddPrism(ELayer::Fit, Round(X, Y, 1.6, 8), 20., 180., Brass, Brass, Brass, B, T); AddPrism(ELayer::Fit, Round(X, Y, 6., 10), 0., 14., Frame, Frame, Frame, B, T); }
        for (int32 K = 0; K < 2; ++K) AddBox(ELayer::Fit, FVector(610., K ? 1029. : 975., 180.), FVector(718., K ? 1033. : 979., 184.), Brass, Brass, Brass, B, T);
        Box(618., 690., 982., 1026., 20., 48., Wood); Box(622., 684., 986., 1022., 48., 70., Coral); Box(630., 678., 990., 1020., 70., 90., Frame); Box(694., 714., 984., 1028., 20., 86., Green);
    }

    for (int32 K = 0; K < 5; ++K)
    {
        const double X = 850. + K * 105.;
        const int32 D = Box(X, X + 104., 1185., 1240., 0., 104., Wood);
        for (int32 Q = 0; Q < 7; ++Q) Box(X + 4. + Q * 15., X + 8. + Q * 15., 1181., 1185., 8., 98., Brass, D);
        Box(X - .5, X + 104.5, 1172., 1248., 104., 110., White);
        if (K % 2 == 0) { const int32 M = Box(X + 30., X + 74., 1214., 1217., 122., 150., Frame); Box(X + 49., X + 55., 1213., 1219., 110., 122., Frame, M); Box(X + 40., X + 64., 1208., 1224., 110., 111.2, Frame, M); }
        else { Box(X + 12., X + 34., 1200., 1230., 110., 113., White); AddPrism(ELayer::Fit, Round(X + 70., 1200., 5., 12), 110., 116., Brass, Brass, Brass, Cell(X, 1200.)); Box(X + 44., X + 62., 1205., 1231., 110., 118., Coral); }
    }
    for (int32 K = 0; K < 4; ++K)
    {
        const double X = (K < 2 ? 864. : 1128.) + (K % 2) * 105.;
        const int32 B = Cell(X, 1455.), Bk = AddBox(ELayer::Fit, FVector(X, 1472., 118.), FVector(X + 104., 1475., 318.), Wood, Wood, Wood, B);
        for (int32 Q = 0; Q <= 6; ++Q) AddBox(ELayer::Fit, FVector(X, 1450., 118. + Q * 33.), FVector(X + 104., 1472., 120.4 + Q * 33.), Wood, Wood, Wood, B, Bk);
        for (int32 Q = 0; Q <= 5; ++Q) AddBox(ELayer::Fit, FVector(X + Q * 20.4, 1450., 120.), FVector(X + 2. + Q * 20.4, 1472., 316.), Wood, Wood, Wood, B, Bk);
        for (int32 Q = 0; Q < 30; ++Q) if ((Q * 7 + K * 5) % 10 < 7) { const double Kx = X + 8. + (Q % 5) * 20.4, Kz = 124. + (Q / 5) * 33.; AddBox(ELayer::Fit, FVector(Kx, 1452., Kz), FVector(Kx + 7., 1454., Kz + 15.), Brass, Brass, Brass, B, Bk); }
    }
    for (int32 K = 0; K < 3; ++K) { const double X = 900. + K * 190.; const int32 S = AddPrism(ELayer::Fit, Round(X, 1130., 19., 14), 66., 74., Cloth, Cloth, Cloth, Cell(X, 1130.)); AddPrism(ELayer::Fit, Round(X, 1130., 3., 8), 3., 66., Brass, Brass, Brass, Cell(X, 1130.), S); AddPrism(ELayer::Fit, Round(X, 1130., 20., 14), 0., 3., Brass, Brass, Brass, Cell(X, 1130.), S); }

    const int32 BB = BatchOf(TEXT("backwall"));
    const double T = Lv[1] - Sl;
    for (int32 K = 0; K < 3; ++K) AddBox(ELayer::Inner, FVector(1560., K == 0 ? 25. : K == 1 ? 530. : 980., 0.), FVector(1572., K == 0 ? 470. : K == 1 ? 970. : L - 45., T - 32.), RoomC, Brick, Brick, BB);
    for (int32 K = 0; K < 2; ++K)
    {
        const double Y = 600. + K * 180.;
        const int32 D = Box(1556., 1560., Y, Y + 110., 0., 225., Brass);
        Box(1554.5, 1556., Y + 5., Y + 54., 3., 220., Frame, D); Box(1554.5, 1556., Y + 56., Y + 105., 3., 220., Frame, D);
    }
    for (int32 K = 0; K < 4; ++K) { const double Y = 90. + K * 95.; const int32 D = Box(1557., 1560., Y, Y + 70., 130., 230., Wood); Box(1556., 1557., Y + 6., Y + 64., 136., 224., K % 2 ? Accent : Green, D); }
    for (int32 K = 0; K < 12; ++K) AddBox(ELayer::Fit, FVector(830. + K * 50., 1060., T - 12.), FVector(836. + K * 50., 1430., T), Wood, Wood, Wood, Cell(830. + K * 50., 1200.));
    for (int32 I = 0; I < 3; ++I) for (int32 J = 0; J < 3; ++J)
    {
        const double X = 296. + I * 540., Y = 270. + J * 480.;
        const int32 P = AddBox(ELayer::Fit, FVector(X - 150., Y - 50., T - 9.), FVector(X + 150., Y + 50., T), Trim, White, Panel, Cell(X, Y));
        (void)P;
    }
    for (int32 I = 0; I < 3; ++I) for (int32 J = 0; J < 4; ++J) Lamp1(200. + I * 190., 230. + J * 205., 318. - 26. * ((I + J) % 2), 15.);
    for (int32 I = 0; I < 5; ++I) Lamp1(902. + I * 105., 1212., 250., 10.);
    for (int32 I = 0; I < 3; ++I) for (int32 J = 0; J < 2; ++J) Lamp1(900. + I * 200., 260. + J * 220., 318. - 26. * ((I + J) % 2), 15.);
}

void UPalmHotelLobby::Ghost(const FVector2D& From, const FVector2D& To, double Kmh, double Second)
{
    const FVector2D D = (To - From).GetSafeNormal();
    for (int32 K = 0; K < (Second > 0. ? 2 : 1); ++K)
    {
        FRammer& R = Rammers.AddDefaulted_GetRef();
        R.bGhost = R.bSeen = true;
        R.Half = K ? FVector(330., 120., 125.) : FVector(225., 95., 62.);
        const FVector2D A = From - D * (Second * K);
        R.At = ToWorld.InverseTransformPosition(FVector(A.X, A.Y, Floor + 20. + R.Half.Z));
        R.GhostTo = ToWorld.InverseTransformPosition(FVector(To.X, To.Y, Floor + 20. + R.Half.Z));
        R.V = FVector(D.X, D.Y, 0.) * (Kmh / .036);
        R.Q = FRotator(0., FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)), 0.).Quaternion();
    }
}

void UPalmHotelLobby::Unjoin(int32 Index, TArray<int32>& Out)
{
    Out.Reset(); Out.Add(Index);
    while (Pieces[Index].Parts.Num() > 1)
    {
        FPiece New;
        New.Parts.Add(Pieces[Index].Parts.Pop());
        New.Layer = Pieces[Index].Layer; New.Batch = Pieces[Index].Batch; New.bAnchor = false; New.Cost = Pieces[Index].Cost;
        Refresh(New);
        const int32 I = Pieces.Add(MoveTemp(New));
        Batches[Pieces[I].Batch].Pieces.Add(I);
        Out.Add(I);
    }
    Refresh(Pieces[Index]);
    Batches[Pieces[Index].Batch].bDirty = true;
}

void UPalmHotelLobby::Ram(FRammer& R, float Dt, double Now)
{
    const double Pace = R.V.Size2D();
    if (Pace < 120.) return;
    const FVector Fwd = R.V.GetSafeNormal2D(), Right(-Fwd.Y, Fwd.X, 0.);
    const FBox House(FVector(-450., -200., 0.), FVector(LB::W + 60., LB::L + 60., 1200.));
    if (House.ComputeSquaredDistanceToPoint(R.At) > FMath::Square(R.Half.X + 260.)) return;
    const FQuat Back = R.Q.Inverse();

    const bool bWide = UPalmCarWreck::Asked() && R.Car.IsValid() && R.Car->GetDriverCharacter() && FString(R.Car->GetBodyKey()) == TEXT("pack:Muscle") && R.At.Y > 320.;
    double Tall = 0., Broad = 0.;
    auto Widen = [&](ELayer Layer)
    {
        const bool bRoom = R.At.Y < LB::L - 330.;
        Tall = !bWide ? 0. : Layer == ELayer::Fit ? 170. : bRoom ? 100. : 0.;
        Broad = !bWide ? 0. : Layer == ELayer::Fit ? 75. : bRoom ? 30. : 0.;
    };

    auto Out = [&](const FVector& P, double Lead)
    {
        const FVector Q = Back.RotateVector(P - R.At);
        return FVector(FMath::Max3(0., Q.X - R.Half.X - Lead, -R.Half.X - Q.X), FMath::Max(0., FMath::Abs(Q.Y) - R.Half.Y - Broad), FMath::Max3(0., Q.Z - R.Half.Z - Tall, -R.Half.Z - 30. - Q.Z)).Size();
    };
    auto OutBox = [&](const FBox& B, double Lead)
    {
        FVector P = B.GetClosestPointTo(R.At + Fwd * (R.Half.X * .6));
        for (int32 K = 0; K < 4; ++K)
        {
            FVector Q = Back.RotateVector(P - R.At);
            Q = FVector(FMath::Clamp(Q.X, -R.Half.X, R.Half.X + Lead), FMath::Clamp(Q.Y, -R.Half.Y - Broad, R.Half.Y + Broad), FMath::Clamp(Q.Z, -R.Half.Z - 30., R.Half.Z + Tall));
            P = B.GetClosestPointTo(R.At + R.Q.RotateVector(Q));
        }
        return Out(P, Lead);
    };
    const double Look = 60. + Pace * .07, Near = 14. + Pace * Dt * 1.6;
    const FBox Room = FBox(R.At - FVector(1.), R.At + FVector(1.)).ExpandBy(R.Half.X + Look + 330.);
    const double Seed = 31.7 * double(&R - Rammers.GetData()) + 5.;

    int32 Cut = 0;
    for (const ELayer Layer : { ELayer::Brick, ELayer::Inner, ELayer::Plaster, ELayer::Ledge, ELayer::Column, ELayer::Beam, ELayer::Fit })
    {
        Widen(Layer);
        const double Reach = Layer == ELayer::Plaster ? 270. : Layer == ELayer::Brick ? 215. : Layer == ELayer::Inner ? 200. : Layer == ELayer::Ledge ? 45. : Layer == ELayer::Column ? 60. : Layer == ELayer::Beam ? 40. : 12.;
        const double Mul = Layer == ELayer::Inner ? 1.15 : Layer == ELayer::Column ? .85 : Layer == ELayer::Fit ? 2.2 : 1.;
        auto SizeAt = [&](const FVector& P) { return Mul * (13.5 + .30 * Out(P, 2000.) + .0011 * FMath::Square(Out(P, 2000.))) * (1. + .35 * LB::Noise(P / 60. + FVector(Seed))); };
        TArray<int32> Which, Made;
        bool bNow = false;
        for (int32 I = 0; I < Pieces.Num(); ++I)
        {
            const FPiece& P = Pieces[I];
            if (P.State != EState::Stands || P.Layer != Layer || P.Batch == GroundBatch || !P.Box.Intersect(Room)) continue;
            const double D = OutBox(P.Box, Look);
            if (D > Reach) continue;
            const double Big = P.Box.GetSize().GetMax();
            if (Layer == ELayer::Fit) { if (P.bCut || Big < 85. || P.Parts.Num() > 1) continue; }
            else if (P.bCut && Big < 1.8 * SizeAt(P.Box.GetClosestPointTo(R.At))) continue;
            Which.Add(I);
            if (D < 6. && (!P.bCut || Big > 120.)) bNow = true;
        }
        if (!bNow) continue;
        Fracture(Which, Layer, SizeAt, 1500, Made);
        Cut += Made.Num();
    }
    Cuts += Cut;

    TArray<int32> Go, Bits, Whole;
    for (int32 I = 0, Was = Pieces.Num(); I < Was; ++I)
    {
        if (Pieces[I].State != EState::Stands || Pieces[I].Batch == GroundBatch || !Pieces[I].Box.Intersect(Room)) continue;
        const ELayer Layer = Pieces[I].Layer;
        if (Layer == ELayer::Slab) continue;
        Widen(Layer);
        const FVector C = Pieces[I].C;
        const double Un = 1. + .95 * LB::Noise(C / 85. + FVector(Seed, 0., 0.)) + .5 * LB::Noise(C / 31. + FVector(0., Seed, 0.));
        if (Layer == ELayer::Fit)
        {
            if (OutBox(Pieces[I].Box, Near) > 5.) continue;
            if (Pieces[I].Parts.Num() == 1) { Go.Add(I); continue; }
            Unjoin(I, Bits);
            for (int32 B : Bits)
            {
                const FVector E = Pieces[B].Box.GetSize();
                if (E.GetMax() > 70. && E.GetMin() > 2.) Whole.Add(B);
                else if (OutBox(Pieces[B].Box, Near) < 26. + 40. * Rng.FRand()) Go.Add(B);
            }
            continue;
        }
        const double Take = Layer == ELayer::Glass ? 120. : Layer == ELayer::Plaster ? 46. : Layer == ELayer::Ledge ? 14. : Layer == ELayer::Column ? 16. : 27.;
        const double D = Layer == ELayer::Glass ? OutBox(Pieces[I].Box, Near) : FMath::Min(Out(C, Near), OutBox(Pieces[I].Box, Near) + 6.);
        if (D < Take * FMath::Max(.12, Un)) { if (Layer != ELayer::Glass && !Pieces[I].bCut && Pieces[I].Box.GetSize().GetMax() > 160.) continue; Go.Add(I); continue; }
        if (Pieces[I].bCut && Layer != ELayer::Glass && D < Take * Un + 62. && Pieces[I].Shift.IsNearlyZero() && Pieces[I].Box.GetSize().GetMax() < 95.)
        {

            const double K = Rng.FRand() * (1. - FMath::Max(0., D - Take * Un) / 62.);
            Pieces[I].Shift = Fwd * (9. * K) + FVector(0., 0., -2. * K);
            Pieces[I].Turn = FRotator((Rng.FRand() - .5) * 12. * K, (Rng.FRand() - .5) * 10. * K, (Rng.FRand() - .5) * 12. * K);
            Batches[Pieces[I].Batch].bDirty = true;
        }
    }
    if (Whole.Num())
    {
        Widen(ELayer::Fit);
        TArray<int32> Made;
        Fracture(Whole, ELayer::Fit, [&](const FVector& P) { return 24. * (1. + .55 * LB::Noise(P / 40. + FVector(Seed))); }, 1500, Made);
        for (int32 M : Made) if (Pieces[M].State == EState::Stands && OutBox(Pieces[M].Box, Near) < 26. + 50. * Rng.FRand()) Go.AddUnique(M);
        Cut += Made.Num();
    }
    if (Go.Num() == 0 && Cut == 0) return;
    bAwake = true;
    int32 Solid = 0, Panes = 0;
    double Mass = 0.;
    FVector Where = FVector::ZeroVector, Pane = FVector::ZeroVector;
    const double T0 = FPlatformTime::Seconds();
    TArray<FLoose> Loose;
    for (int32 I : Go)
    {
        FPiece& P = Pieces[I];
        if (P.State != EState::Stands) continue;
        if (P.Layer != ELayer::Glass) Mass += P.Vol * (P.Layer == ELayer::Fit ? .0005 : .0018);
        Batches[P.Batch].bDirty = true;
        Batches[P.Batch].Pieces.RemoveSwap(I);
        if (P.Card >= 0 && Cards.IsValidIndex(P.Card) && Cards[P.Card]) Cards[P.Card]->SetVisibility(false);
        const double Size = P.Box.GetSize().GetMax();
        FVector Side = P.C - R.At;
        Side -= Fwd * FVector::DotProduct(Side, Fwd);
        const double Off = Side.Size() / FMath::Max(1., R.Half.Y);
        Side = Side.GetSafeNormal();
        const double Light = FMath::Clamp(FMath::Pow(34. / FMath::Max(Size, 8.), .4), .55, 1.5);
        const FVector V = R.V * ((.35 + .85 * Rng.FRand()) * FMath::Clamp(1.25 - .35 * Off, .35, 1.1)) + Side * (Light * (70. + 420. * FMath::Square(Rng.FRand()))) + FVector(0., 0., 40. + 260. * FMath::Square(Rng.FRand())) + FVector(Rng.VRand()) * (60. * Light);
        const FVector Wv = FVector(Rng.VRand()) * Rng.FRandRange(1.f, 9.f) * Light;
        if (P.Layer == ELayer::Glass)
        {
            P.State = EState::Gone;
            ++Panes; Pane = P.C;
            const FVector E = P.Box.GetSize();
            const int32 N = FMath::Clamp(int32(E.X * E.Z / 900. + E.Y * E.Z / 900.), 3, 26);
            for (int32 K = 0; K < N; ++K) Crumbs(P.Box.Min + E * FVector(Rng.FRand(), Rng.FRand(), Rng.FRand()), 5, 9., V * .8, 150., 3, 3.f, 15.f);
            continue;
        }
        if (P.Layer != ELayer::Fit) { ++Solid; Where += P.C; }
        if (Size < (P.Layer == ELayer::Fit ? 5. : 15.))
        {
            P.State = EState::Gone;
            Crumbs(P.C, 3, Size * .35, V, 130., P.Layer == ELayer::Plaster ? 2 : P.Layer == ELayer::Brick || P.Layer == ELayer::Inner ? 1 : 0, 5.f, 13.f);
            continue;
        }
        Loose.Add({ { I }, P.C, V, Wv, .12 + .14 * Rng.FRand() });
    }
    MakeBodies(Loose);
    Torn += Go.Num();
    Heard.Panes(this, ToWorld.TransformPosition(Pane), Panes);

    UPalmCarWreck* Wreck = UPalmCarWreck::In(this);
    APalmVehicle* Own = R.Car.Get();
    const bool bHis = Wreck && Own && FString(Own->GetBodyKey()) == TEXT("pack:Muscle") && Own->GetDriverCharacter();
    if (bHis)
    {
        const FVector At = Solid > 0 ? ToWorld.TransformPosition(Where / double(Solid)) : Own->GetActorLocation() + Fwd * R.Half.X;
        const int32 Part = R.At.Y < 420. ? 1 : R.At.Y < LB::L - 420. ? 2 : 3;
        if (Part != R.PaidAt) { R.PaidAt = Part; R.Paid = Part == 1 ? 0. : Part == 2 ? .22 : .10; }
        if (Solid > 5) Wreck->Wall(*Own, At, Part);
        const double Share = FMath::Min3(.35 * Mass / (1650. + .35 * Mass), .13, FMath::Max(0., .46 - R.Paid));
        R.Paid += Share;
        Own->Road.Velocity *= 1. - Share;
        Wreck->Pushed(At, float(Pace * Share));
        Wreck->Rumble(1.f);
        if (Share > .02) UE_LOG(LogTemp, Display, TEXT("PALM_WRECK push kg=%.0f share=%.3f paid=%.2f kmh=%.0f y=%.0f t=%.2f"), Mass, Share, R.Paid, Pace * .036, R.At.Y, Now);
        for (const FVector& W : Wreck->TakeShards()) Crumbs(ToWorld.InverseTransformPosition(W), 7, 9., R.V * .8 + FVector(0., 0., 60.), 210., 3, 1.6f, 6.f);
    }
    else if (Wreck && Solid > 12 && Now - R.LastBig > .45) Wreck->Shake(.4f);
    if (Solid > 0)
    {
        Where /= double(Solid);
        LastHit = Where;
        bPending = true;
        StirUntil = Now + 6.;
        SettleAt = Now + .1;
        const int32 N = FMath::Min(Solid, 26);
        Crumbs(Where, N * 4, 62., R.V * .75 + FVector(0., 0., 130.), 330., 1, 2.5f, 10.f);
        Crumbs(Where, N * 3, 70., R.V * .7 + FVector(0., 0., 110.), 300., 2, 2.5f, 11.f);
        Crumbs(Where, N * 3, 66., R.V * .8 + FVector(0., 0., 120.), 310., 0, 2.5f, 9.f);
        const FVector World = ToWorld.TransformPosition(Where);
        if (Now - R.LastTouch > .35 || (Solid > 24 && Now - R.LastBig > .45))
        {
            R.LastBig = Now;
            ++R.Walls;
            FPalmRubbleSound::Ram(this, World, Pace, Solid > 5, bHis || !R.Car.IsValid());
            if (Solid > 5)
            {
                Cloud.Burst(World + Fwd * 40., R.V * .55 + FVector(0., 0., 60.), 270.f, bWide ? 26 : 46, Rng);
                Cloud.Burst(World - Fwd * 50., -R.V * .12 + FVector(0., 0., 40.), 240.f, 24, Rng);
                MakeCracks({ FVector(Where.X, Where.Y, Where.Z), 300., Now });
            }
            if (APalmVehicle* Car = R.Car.Get(); Car && Solid > 5)
            {

                FHitResult Hit;
                Hit.ImpactPoint = Hit.Location = Car->GetActorLocation() + Fwd * (R.Half.X - 6.) + Right * (R.Half.Y * (Rng.FRand() - .5));
                Hit.ImpactNormal = Hit.Normal = -Fwd;
                Hit.bBlockingHit = true;
                if (!bHis) { Car->ReportImpact(Hit, nullptr, .55f); Car->Road.Velocity *= .93; }
            }
            UE_LOG(LogTemp, Display, TEXT("PALM_LOBBY wall n=%d by=%s at=(%.0f,%.0f,%.0f) kmh=%.0f cut=%d solid=%d t=%.2f"), R.Walls, R.Car.IsValid() ? *R.Car->GetName() : TEXT("ghost"), Where.X, Where.Y, Where.Z, Pace * .036, Cut, Solid, Now);
        }
        R.LastTouch = Now;
        if (Now - R.LastDust > .06) { R.LastDust = Now; Cloud.Burst(World, R.V * .3 + FVector(0., 0., 30.), 190.f, bWide ? FMath::Clamp(Solid / 8, 1, 3) : FMath::Clamp(Solid / 4, 3, 10), Rng); }
    }
    UE_LOG(LogTemp, Verbose, TEXT("PALM_LOBBY ram go=%d ms=%.0f"), Go.Num(), (FPlatformTime::Seconds() - T0) * 1000.);
}

void UPalmHotelLobby::LoseBay(const FVector& Mid, const FVector& Way)
{

    auto Far = [&](const FVector& P) { const double X = FMath::Abs(P.X - Mid.X) / 1.05, Y = FMath::Abs(P.Y - Mid.Y); return FMath::Pow(X * X * X + Y * Y * Y, 1. / 3.); };
    for (int32 N = 0; N < int32(ELayer::Count); ++N)
    {
        const ELayer Layer = ELayer(N);
        if (Layer == ELayer::Fit || Layer == ELayer::Glass) continue;
        TArray<int32> Which, Made;
        for (int32 I = 0; I < Pieces.Num(); ++I)
        {
            const FPiece& P = Pieces[I];
            if (P.State != EState::Stands || P.Layer != Layer || P.Batch == GroundBatch || P.Box.GetSize().GetMax() < 130. || P.Box.Max.Z < 430.) continue;
            if (P.Box.ComputeSquaredDistanceToPoint(FVector(Mid.X, Mid.Y, P.C.Z)) < FMath::Square(540.)) Which.Add(I);
        }
        const double Mean = Layer == ELayer::Slab ? 80. : Layer == ELayer::Plaster ? 48. : 56.;
        Fracture(Which, Layer, [&](const FVector& P) { return Mean * (1. + .7 * LB::Noise(P / 150.)); }, 2000, Made);
    }
    TArray<int32> Gone;
    for (int32 I = 0; I < Pieces.Num(); ++I)
    {
        FPiece& P = Pieces[I];
        if (P.State != EState::Stands || P.Batch == GroundBatch || P.C.Z < 425. + 60. * LB::Noise(P.C / 80.)) continue;
        if (Far(P.C) > 330. + 190. * LB::Noise(P.C / 170. + FVector(9.1, 0., 0.)) + 60. * LB::Noise(P.C / 55.) - .06 * (P.C.Z - 440.)) continue;
        Gone.Add(I);
        P.State = EState::Falls;
    }
    Connect();
    Weigh();
    for (int32 I : Gone) { Pieces[I].State = EState::Stands; Pieces[I].Cost = 1.e9; }
    LastHit = Mid - Way * 60. + FVector(0., 0., 520.);
    const FVector World = ToWorld.TransformPosition(LastHit);
    Cloud.Burst(World, Way * 160. + FVector(0., 0., -60.), 300.f, 40, Rng);
    Puff(LastHit - FVector(0., 0., 480.), 1.6f, 0, 1.2f);
    UE_LOG(LogTemp, Display, TEXT("PALM_LOBBY bay x=%.0f y=%.0f pieces=%d"), Mid.X, Mid.Y, Gone.Num());
}

void UPalmHotelLobby::Tick(float Dt)
{
    UWorld* World = GetWorld();
    if (!Asked() || !World || Dt <= 0.f) return;
    if (!bBuilt)
    {
        if (++Tries > 10 && UPalmMapBeachLot::Is(World) && UPalmMapBeachLot::Ready(World)) Place();
        return;
    }
    const double Now = Clock();
    if (const APlayerController* PC = World->GetFirstPlayerController())
        if (const APalmVehicle* His = Cast<APalmVehicle>(PC->GetPawn()); His && His->GetActorLocation().Y > 8500. && His->GetActorLocation().Y < 14500. && !GLobbyHold && !bLost)
        {
            GLobbyHold = true;
            UE_LOG(LogTemp, Display, TEXT("PALM_LOBBY hold oncoming t=%.2f"), Now);
        }
    if (bLost && Now > LoseAt + 4.) GLobbyHold = false;

    const APlayerController* HoldPC = GLobbyHold ? World->GetFirstPlayerController() : nullptr;
    const APalmVehicle* HoldCar = HoldPC ? Cast<APalmVehicle>(HoldPC->GetPawn()) : nullptr;
    if (HoldCar && ((HoldCar->GetActorLocation().Y > 8500. && HoldCar->GetActorLocation().Y < 14500.) || Around(HoldCar->GetActorLocation()))) GLobbyHoldSeen = Now;
    else if (GLobbyHold && !bLost && LoseAt > 1.e8 && Now > GLobbyHoldSeen + 3.)
    {
        GLobbyHold = false;
        UE_LOG(LogTemp, Display, TEXT("PALM_LOBBY hold freed t=%.2f"), Now);
    }

    for (TActorIterator<APalmVehicle> It(World); It; ++It)
    {
        APalmVehicle* Car = *It;
        if (Car->IsHidden() || !Car->IsRoadVehicle() || !Around(Car->GetActorLocation())) continue;
        FRammer* R = Rammers.FindByPredicate([Car](const FRammer& X) { return X.Car.Get() == Car; });
        if (!R) { if (Car->GetActorLocation().X < 900.) continue; R = &Rammers.AddDefaulted_GetRef(); R->Car = Car; }
        R->Half = Car->Hull->GetScaledBoxExtent();
        const FVector At = ToWorld.InverseTransformPosition(Car->Hull->GetComponentLocation());
        R->V = FVector(Car->Road.Velocity.X, Car->Road.Velocity.Y, 0.);
        R->At = At; R->Q = Car->Hull->GetComponentQuat(); R->bSeen = true;
    }
    for (int32 I = Rammers.Num() - 1; I >= 0; --I)
    {
        FRammer& R = Rammers[I];
        if (R.bGhost)
        {
            R.At += R.V * Dt;
            if (FVector::DotProduct(R.GhostTo - R.At, R.V) < 0.) { if (R.Stand.IsValid()) R.Stand->DestroyComponent(); Rammers.RemoveAt(I); continue; }
        }
        else if (!R.Car.IsValid()) { if (R.Stand.IsValid()) R.Stand->DestroyComponent(); Rammers.RemoveAt(I); continue; }
        const FVector Place = ToWorld.TransformPosition(R.At);
        if (!R.Stand.IsValid())
        {
            UBoxComponent* Box = NewObject<UBoxComponent>(Holder);
            Box->SetMobility(EComponentMobility::Movable);
            Box->SetBoxExtent(R.Half - FVector(8., 8., 6.));
            Box->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
            Box->SetCollisionObjectType(ECC_Vehicle);
            Box->SetCollisionResponseToAllChannels(ECR_Ignore);
            Box->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
            Box->SetGenerateOverlapEvents(false);
            Box->SetCanEverAffectNavigation(false);
            Box->SetupAttachment(Holder->GetRootComponent());
            Box->SetUsingAbsoluteLocation(true); Box->SetUsingAbsoluteRotation(true);
            Box->SetWorldLocationAndRotation(Place, R.Q);
            Box->RegisterComponent();
            R.Stand = Box;
        }
        else R.Stand->SetWorldLocationAndRotation(Place, R.Q);
        Ram(R, Dt, Now);

        if (!R.bLeft && R.Walls > 0 && R.At.Y > LB::L + 30. && R.At.X > 0. && R.At.X < LB::W)
        {
            R.bLeft = true;
            OutX = FMath::Clamp(R.At.X - R.V.X / FMath::Max(1., R.V.Y) * (R.At.Y - LB::L), 300., LB::W - 300.);
            LoseAt = FMath::Min(LoseAt, Now + (R.Half.X > 280. ? .12 : 3.5));
        }
    }
    if (UPalmCarWreck* Wreck = UPalmCarWreck::In(this); Wreck && Wreck->GetStage() >= 2 && Now - LastSteam > .07)
    {
        LastSteam = Now;
        Cloud.Burst(Wreck->Bonnet(), FVector(0., 0., 150.), 34.f, Wreck->GetStage() >= 3 ? 2 : 1, Rng);
    }
    if (!bLost && Now > LoseAt) { if (UPalmCarWreck* Wreck = UPalmCarWreck::In(this)) Wreck->Shake(.5f); }
    if (!bLost && Now > LoseAt) { bLost = bLose = bPending = bAwake = true; SettleAt = Now; }
    if (bPending && NextStep != 1 && (Now - LastWeigh > .16 || Now > SettleAt))
    {
        const double T0 = FPlatformTime::Seconds();
        LastWeigh = Now;
        bPending = false;
        Connect();
        Weigh();
        if (bLose) { bLose = false; LoseBay(FVector(OutX, LB::L, 0.), FVector(0., 1., 0.)); }
        DropTheUnheld(Now, LastHit);
        RebuildDirty();
        MakeBars();
        UE_LOG(LogTemp, Display, TEXT("PALM_LOBBY weighed t=%.2f torn=%d cuts=%d %s ms=%.0f"), Now, Torn, Cuts, *Facts(), (FPlatformTime::Seconds() - T0) * 1000.);
    }
    else if (bAwake && (NextStep == 0 || NextStep > 3)) RebuildDirty();     // 1 to 3: a hit is about to tear the walls, and makes them itself, some in each frame
    Super::Tick(Dt);
    Harden();
}
