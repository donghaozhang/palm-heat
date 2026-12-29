#include "PalmCarWreck.h"
#include "PalmCarPart.h"
#include "PalmCrashFx.h"
#include "PalmDent.h"
#include "PalmVehicle.h"
#include "PalmVehicleCabin.h"
#include "Async/ParallelFor.h"
#include "Camera/CameraTypes.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshResources.h"

namespace
{
double WkNoise(const FVector& P) { return double(FMath::PerlinNoise3D(P)); }
FVector WkNoise3(const FVector& P) { return FVector(WkNoise(P), WkNoise(P + FVector(31.7, 4.1, 9.2)), WkNoise(P + FVector(7.3, 57.9, 22.4))); }
double WkFold(double X) { return FMath::Asin(-.90 * FMath::Cos(2. * UE_PI * X)) / FMath::Asin(.90); }
double WkStep(double X, double A, double B) { const double T = FMath::Clamp((X - A) / (B - A), 0., 1.); return T * T * (3. - 2. * T); }

bool WkClip() { static const bool bClip = [] { int32 V = 0; return FParse::Value(FCommandLine::Get(), TEXT("-PalmClipHud="), V) && V != 0; }(); return bClip; }
// The release always cuts the panels to 2.6 cm. -PalmWreckLight=1 leaves them coarser, for a cheaper first crash.
bool WkLight() { static const bool bLight = [] { int32 V = 0; return FParse::Value(FCommandLine::Get(), TEXT("-PalmWreckLight="), V) && V != 0; }(); return bLight; }
double WkRoof(const FVector& P) { return 1. - .9 * FMath::Max(WkStep(P.X, -18., 8.), (1. - WkStep(FMath::Abs(P.Y + 35.), 34., 64.)) * WkStep(P.X, -98., -72.)); }
}

bool UPalmCarWreck::Asked()
{
    static const bool bAsked = [] { int32 V = 0; return FParse::Value(FCommandLine::Get(), TEXT("-PalmCarWreck="), V) && V != 0; }();
    return bAsked;
}
UPalmCarWreck* UPalmCarWreck::In(const UObject* C) { const UWorld* World = C ? C->GetWorld() : nullptr; return World && Asked() ? World->GetSubsystem<UPalmCarWreck>() : nullptr; }

// Reading the car's skin and cutting it fine takes a good part of a second. It starts when he sits down in the car and is long done when he hits a wall.
void UPalmCarWreck::Prepare(APalmVehicle& Car)
{
    if (Ready && Ready->Car == &Car) return;
    Cutting.Wait();
    Ready = MakeShared<FReady>();
    Ready->Car = &Car;
    if (!Car.Body || !Car.LeftDoor || !Car.RightDoor || FString(Car.GetBodyKey()) != TEXT("pack:Muscle")) return;
    TArray<FSource> From;
    UStaticMeshComponent* const Pieces[] = { Car.Body.Get(), Car.LeftDoor.Get(), Car.RightDoor.Get() };
    for (int32 I = 0; I < 3; ++I)
    {
        UStaticMeshComponent* const Part = Pieces[I];
        UStaticMesh* Mesh = UPalmDents::AsBuilt(Car, I);        // he may have dented it before he sat in another car
        if (!Mesh || !Mesh->GetRenderData() || Mesh->GetRenderData()->LODResources.Num() == 0) continue;
        Kept.AddUnique(Mesh);    // the car shows its own bent copies later on, and Make still reads this one's materials
        FSource& In = From.AddDefaulted_GetRef();
        In.Lod = &Mesh->GetRenderData()->LODResources[0];
        In.From = Part; In.Mesh = Mesh; In.Offset = Part->GetRelativeLocation();
        In.Side = Part == Car.Body ? 0 : In.Offset.Y < 0. ? -1 : 1;
        for (const FStaticMaterial& M : Mesh->GetStaticMaterials()) In.Slots.Add(M.MaterialSlotName.ToString());
    }
    Cutting = UE::Tasks::Launch(UE_SOURCE_LOCATION, [From = MoveTemp(From), To = Ready]
    {
        const double T0 = FPlatformTime::Seconds();
        for (const FSource& In : From) Read(In, To->Parts);
        int32 Was[PartCount];
        for (uint8 W = 0; W < PartCount; ++W) Was[W] = To->Parts[W].T.Num();
        ParallelFor(PartCount, [&To](int32 W) { Fine(To->Parts[W], false); });
        for (uint8 W = 0; W < PartCount; ++W) To->Say += FString::Printf(TEXT(" %d:%d>%d"), W, Was[W], To->Parts[W].T.Num());
        To->Ms = (FPlatformTime::Seconds() - T0) * 1000.;
    });
}
void UPalmCarWreck::Read(const FSource& In, FPart* Parts)
{
    const FStaticMeshLODResources& Lod = *In.Lod;
    const FIndexArrayView Index = Lod.IndexBuffer.GetArrayView();
    const auto& Pos = Lod.VertexBuffers.PositionVertexBuffer;
    const auto& Tan = Lod.VertexBuffers.StaticMeshVertexBuffer;
    const auto& Col = Lod.VertexBuffers.ColorVertexBuffer;
    const int32 Count = int32(Pos.GetNumVertices()), Uvs = FMath::Clamp(int32(Tan.GetNumTexCoords()), 1, 4);
    // What the renderer alone needs is no longer in memory: a mesh made while the game runs keeps its corners and not its triangles.
    int32 Ends = 0;
    for (const FStaticMeshSection& S : Lod.Sections) Ends = FMath::Max(Ends, int32(S.FirstIndex + S.NumTriangles * 3));
    if (Count == 0 || !Pos.GetVertexData() || !Tan.GetTangentData() || !Tan.GetTexCoordData() || Ends == 0 || Index.Num() < Ends)
    {
        UE_LOG(LogTemp, Warning, TEXT("PALM_WRECK cannot be read, side=%d corners=%d triangles=%d of %d"), In.Side, Count, Index.Num() / 3, Ends / 3);
        return;
    }
    const FVector Offset = In.Offset;
    TArray<FVert> All;
    All.SetNum(Count);
    TMap<FIntVector, int32> Same;
    TArray<int32> Up;
    Up.SetNum(Count);
    for (int32 I = 0; I < Count; ++I)
    {
        FVert& V = All[I];
        const FVector P(Pos.VertexPosition(I)), N(FVector3f(Tan.VertexTangentZ(I))), T(FVector3f(Tan.VertexTangentX(I)));
        V.P = FVector(-P.X, -P.Y, P.Z) + Offset; V.N = FVector(-N.X, -N.Y, N.Z); V.T = FVector(-T.X, -T.Y, T.Z);
        V.Sign = Tan.VertexTangentZ(I).W < 0.f ? -1.f : 1.f;
        for (int32 K = 0; K < Uvs; ++K) V.Uv[K] = Tan.GetVertexUV(I, K);
        if (Col.GetNumVertices() == uint32(Count) && Col.GetVertexData()) V.C = FVector4f(FLinearColor(Col.VertexColor(I)));
        const FIntVector Key(FMath::RoundToInt32(P.X * 50.), FMath::RoundToInt32(P.Y * 50.), FMath::RoundToInt32(P.Z * 50.));
        Up[I] = Same.FindOrAdd(Key, I);
    }
    auto Root = [&Up](int32 A) { while (Up[A] != A) { Up[A] = Up[Up[A]]; A = Up[A]; } return A; };
    TArray<FTri> Tris;
    for (const FStaticMeshSection& S : Lod.Sections)
        for (uint32 I = 0; I < S.NumTriangles; ++I)
        {
            FTri T;
            for (int32 K = 0; K < 3; ++K) T.V[K] = int32(Index[S.FirstIndex + I * 3 + K]);
            T.Slot = S.MaterialIndex;
            const int32 A = Root(T.V[0]), B = Root(T.V[1]); Up[B] = A;
            const int32 C = Root(T.V[2]); Up[C] = Root(A);
            Tris.Add(T);
        }
    TMap<int32, FBox> Boxes;
    for (const FTri& T : Tris) { FBox& B = Boxes.FindOrAdd(Root(T.V[0]), FBox(ForceInit)); for (int32 K = 0; K < 3; ++K) B += All[T.V[K]].P; }
    auto SlotHas = [&In](int32 Slot, const TCHAR* Word) { return In.Slots.IsValidIndex(Slot) && In.Slots[Slot].Contains(Word); };
    auto Which = [&](const FTri& T) -> uint8
    {
        const FBox& B = Boxes[Root(T.V[0])];
        const FVector S = B.GetSize(), C = B.GetCenter();
        if (In.Side != 0)
        {
            if (S.X < 30. && B.Min.Z - Offset.Z > 30. && FMath::Abs(C.Y) > FMath::Abs(Offset.Y) - 2. && C.X - Offset.X > -36.) return In.Side < 0 ? MirrorL : MirrorR;
            if (SlotHas(T.Slot, TEXT("MI_Pack_Glass"))) return In.Side < 0 ? PaneL : PaneR;
            return In.Side < 0 ? DoorL : DoorR;
        }
        if (B.Min.X > 70. && B.Max.X < 230. && B.Min.Z > 60. && S.Y > 140. && S.X > 110.) return Hood;
        if (B.Min.X > 195. && S.Y > 150. && B.Max.Z < 78.) return BumperF;
        if (B.Min.X > 217. && S.Y < 90.) return BumperF;
        if (B.Min.X > 199. && FMath::Abs(C.Y) > 25. && B.Min.Z > 48.) return C.Y < 0. ? LampL : LampR;
        if (B.Max.X < -212. && S.Y > 150. && B.Min.Z < 45.) return BumperR;
        if (B.Max.X < -185. && B.Min.Z > 86.) return Spoiler;
        if (SlotHas(T.Slot, TEXT("DarkGlass"))) return RearPane;
        return Main;
    };
    TMap<int32, int32> To[PartCount];
    for (const FTri& T : Tris)
    {
        const uint8 W = Which(T);
        FPart& Part = Parts[W];
        FTri New; New.Slot = T.Slot;
        for (int32 K = 0; K < 3; ++K)
        {
            if (const int32* Had = To[W].Find(T.V[K])) New.V[K] = *Had;
            else { New.V[K] = Part.V.Add(All[T.V[K]]); To[W].Add(T.V[K], New.V[K]); Part.Box += All[T.V[K]].P; }
        }
        Part.T.Add(New);
        Part.Uvs = Uvs; Part.From = In.From; Part.Source = In.Mesh; Part.Offset = Offset;
    }
}
void UPalmCarWreck::Fine(FPart& Part, bool bTail)
{
    const bool bLight = WkLight();
    auto PlaySpacing = [](const FVector& M)
    {
        const double AbsX = FMath::Abs(M.X);
        if (FMath::Abs(M.Y) > 80. && M.Z > 24. && M.Z < 94.)
            return AbsX < 72. && M.Z >= 42. && M.Z <= 80. ? 2.6 : 3.6;
        if (M.X > 86. && M.Z >= 79.) return 5.;
        if (M.Z >= 79. || AbsX > 205.) return 8.;
        return 20.;
    };
    for (int32 Pass = 0; Pass < 7; ++Pass)
    {
        TMap<TPair<int32, int32>, int32> Mid;
        TArray<FTri> Out;
        auto Long = [&](int32 A, int32 B)
        {
            const FVector& P = Part.V[A].P; const FVector& Q = Part.V[B].P;
            const FVector M = .5 * (P + Q);
            if (bLight) return FVector::DistSquared(P, Q) > FMath::Square(PlaySpacing(M));
            const bool bPanel = M.Z > 23. && (FMath::Abs(M.Y) > 70. || M.X > 88.);
            const double Most = bPanel ? 2.6 : M.Z > 62. || (bTail && M.X < -130.) ? 3.8 : 9.;
            return FVector::DistSquared(P, Q) > Most * Most;
        };
        auto Half = [&](int32 A, int32 B)
        {
            const TPair<int32, int32> Key(FMath::Min(A, B), FMath::Max(A, B));
            if (const int32* Had = Mid.Find(Key)) return *Had;
            const FVert P = Part.V[Key.Key], Q = Part.V[Key.Value];
            FVert M;
            M.P = .5 * (P.P + Q.P); M.N = (P.N + Q.N).GetSafeNormal(UE_SMALL_NUMBER, P.N); M.T = (P.T + Q.T).GetSafeNormal(UE_SMALL_NUMBER, P.T); M.Sign = P.Sign; M.C = (P.C + Q.C) * .5f;
            for (int32 K = 0; K < 4; ++K) M.Uv[K] = (P.Uv[K] + Q.Uv[K]) * .5f;
            const int32 I = Part.V.Add(M);
            Mid.Add(Key, I);
            return I;
        };
        bool bAny = false;
        for (const FTri& T : Part.T)
        {
            const int32 A = T.V[0], B = T.V[1], C = T.V[2];
            const bool L[3] = { Long(A, B), Long(B, C), Long(C, A) };
            const int32 N = int32(L[0]) + int32(L[1]) + int32(L[2]);
            auto Put = [&Out, &T](int32 X, int32 Y, int32 Z) { FTri R; R.V[0] = X; R.V[1] = Y; R.V[2] = Z; R.Slot = T.Slot; Out.Add(R); };
            if (N == 0) { Out.Add(T); continue; }
            bAny = true;
            if (N == 3) { const int32 X = Half(A, B), Y = Half(B, C), Z = Half(C, A); Put(A, X, Z); Put(X, B, Y); Put(Z, Y, C); Put(X, Y, Z); continue; }

            int32 S = 0;
            if (N == 1) S = L[0] ? 0 : L[1] ? 1 : 2; else S = !L[2] ? 0 : !L[0] ? 1 : 2;
            const int32 a = T.V[S], b = T.V[(S + 1) % 3], c = T.V[(S + 2) % 3], X = Half(a, b);
            if (N == 1) { Put(a, X, c); Put(X, b, c); }
            else { const int32 Y = Half(b, c); Put(a, X, c); Put(X, Y, c); Put(X, b, Y); }
        }
        Part.T = MoveTemp(Out);
        if (!bAny) break;
    }
}
void UPalmCarWreck::Rest()
{
    Shelf.RemoveAll([](const FRest& R) { return !R.One.His.IsValid(); });
    if (APalmVehicle* Car = His.Get())
    {
        if (bLaid) Car->ModelRoot->SetRelativeLocationAndRotation(BasePlace, BaseTurn);
        if (SparkPart) SparkPart->ClearInstances();
        bLaid = false; Kick = KickV = FVector::ZeroVector; Heave = HeaveV = Rough = Ahead = AheadV = 0.f;
        FRest& R = Shelf.AddDefaulted_GetRef();
        R.SparkPart = SparkPart.Get(); R.Dirt = Dirt.Get();
        R.One = MoveTemp(static_cast<FPalmCarWreckOne&>(*this));
    }
    static_cast<FPalmCarWreckOne&>(*this) = FPalmCarWreckOne();
    SparkPart = nullptr; Dirt = nullptr;
}
bool UPalmCarWreck::TakeUp(const APalmVehicle& Car)
{
    const int32 I = Shelf.IndexOfByPredicate([&Car](const FRest& R) { return R.One.His.Get() == &Car; });
    if (I == INDEX_NONE) return false;
    FRest R = MoveTemp(Shelf[I]);
    Shelf.RemoveAt(I);
    Rest();
    static_cast<FPalmCarWreckOne&>(*this) = MoveTemp(R.One);
    SparkPart = R.SparkPart.Get(); Dirt = R.Dirt.Get();
    UE_LOG(LogTemp, Display, TEXT("PALM_WRECK again car=%s stage=%d tail=%d resting=%d"), *Car.GetName(), Stage, TailStage, Shelf.Num());
    return true;
}
bool UPalmCarWreck::Take(APalmVehicle& Car)
{
    if (Is(Car) || TakeUp(Car)) return true;
    const double T0 = FPlatformTime::Seconds();
    Prepare(Car);
    Cutting.Wait();
    if (Ready->Parts[Main].T.Num() < 1000) { Ready.Reset(); return false; }      // nothing to read yet: asked again
    if (His.IsValid() || PartsOf[Main].T.Num() > 0) Rest();

    for (int32 I = 0; I < 4; ++I) { Car.DamageZones[I].Point = FVector(45., 0., 108.); Car.DamageZones[I].Crush = 0.f; }
    Car.DamageZones[0].Glazing = .75f;
    Car.UpdateDamageMaterials();
    const TSharedPtr<FReady> Cut = MoveTemp(Ready);
    His = &Car;
    UMaterialInterface* Dust = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmDetail/M_RoninWear.M_RoninWear"));
    if (!Dust) Dust = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/HotelNew/M_LB_CarDust.M_LB_CarDust"));
    if (Dust) Dirt = UMaterialInstanceDynamic::Create(Dust, this);
    for (uint8 W = 0; W < PartCount; ++W)
    {
        FPart& Part = PartsOf[W];
        Part = MoveTemp(Cut->Parts[W]);
        if (Part.T.Num() == 0) { Part.bGone = true; continue; }
        if (W == Main || W == DoorL || W == DoorR) { Part.Comp = Part.From; continue; }
        UStaticMeshComponent* C = NewObject<UPalmCarPart>(&Car, NAME_None, RF_Transient);
        C->SetMobility(EComponentMobility::Movable);
        C->SetupAttachment(Car.ModelRoot);
        C->SetRelativeLocationAndRotation(Part.Offset, FRotator(0., 180., 0.));
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetCanEverAffectNavigation(false);
        C->SetStaticMesh(Part.Source.Get());
        for (int32 S = 0; S < Part.From->GetNumMaterials(); ++S) C->SetMaterial(S, Part.From->GetMaterial(S));
        C->SetLightingChannels(Part.From->LightingChannels.bChannel0, Part.From->LightingChannels.bChannel1, Part.From->LightingChannels.bChannel2);
        C->RegisterComponent();
        Part.Comp = C;
    }

    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UMaterialInterface* Steel = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/HotelNew/MI_LB_Bar.MI_LB_Bar"));
    UMaterialInterface* Dark = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/HotelNew/MI_LB_Frame.MI_LB_Frame"));
    auto Put = [&](const FVector& Mn, const FVector& Mx, UMaterialInterface* M, const FRotator& R)
    {
        UStaticMeshComponent* C = NewObject<UPalmCarPart>(&Car, NAME_None, RF_Transient);
        C->SetMobility(EComponentMobility::Movable);
        C->SetupAttachment(Car.ModelRoot);
        C->SetRelativeTransform(FTransform(R, .5 * (Mn + Mx), (Mx - Mn) / 100.));
        C->SetStaticMesh(Cube); C->SetMaterial(0, M);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetCanEverAffectNavigation(false);
        C->RegisterComponent();
        Behind.Add(C); BehindAt.Add(.5 * (Mn.X + Mx.X));
    };
    Put(FVector(186., -50., 29.), FVector(193., 50., 63.), Dark, FRotator(4., 3., 0.));
    for (int32 K = 0; K < 9; ++K) Put(FVector(192., -48. + K * 11., 31.), FVector(194.5, -44. + K * 11., 61.), Steel, FRotator(4., 3., (K % 3 - 1) * 4.));
    Put(FVector(196., -68., 41.), FVector(203., 4., 51.), Steel, FRotator(0., 7., 2.)); Put(FVector(196., -4., 41.), FVector(203., 68., 51.), Steel, FRotator(0., -5., -3.));
    SparkPart = NewObject<UInstancedStaticMeshComponent>(&Car, NAME_None, RF_Transient);
    SparkPart->SetMobility(EComponentMobility::Movable);
    SparkPart->SetupAttachment(Car.GetRootComponent());
    SparkPart->SetUsingAbsoluteLocation(true); SparkPart->SetUsingAbsoluteRotation(true); SparkPart->SetUsingAbsoluteScale(true);
    SparkPart->SetStaticMesh(Cube);
    SparkPart->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/HotelNew/M_LB_Spark.M_LB_Spark")));
    SparkPart->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SparkPart->SetCastShadow(false);
    SparkPart->SetCanEverAffectNavigation(false);
    SparkPart->RegisterComponent();
    SparkPart->SetWorldTransform(FTransform::Identity);
    UE_LOG(LogTemp, Display, TEXT("PALM_WRECK read car=%s dirt=%d ms=%.0f beside_ms=%.0f parts%s"), *Car.GetName(), Dirt ? 1 : 0, (FPlatformTime::Seconds() - T0) * 1000., Cut->Ms, *Cut->Say);
    return true;
}

FVector UPalmCarWreck::Bent(const FVector& In, uint8 Which) const
{
    FVector P = In;
    for (const FDent& D : DentList)
    {
        FVector Sample = In;
        if (FMath::Abs(D.C.Y) > 84. && FMath::Abs(D.Dir.Y) > .8)
            Sample.Y = FMath::Lerp(In.Y, D.C.Y, WkStep(In.Y * FMath::Sign(D.C.Y), 48., 70.));
        const double T = FVector::DistSquared(Sample, D.C) / (D.R * D.R);
        if (T < 1.) P += D.Dir * ((D.C.Z > 118. && !WkClip() ? WkRoof(In) : 1.) * .88 * D.Depth * FMath::Square(1. - T) * (1. + .20 * WkNoise(Sample / 17. + D.C)));
    }
    constexpr double Zone = 112.;
    const double S = FMath::Clamp((In.X - (Nose - Zone)) / Zone, 0., 1.);
    if (S > 0. && Depth > 0.)
    {
        const double Wy = FMath::Lerp(.58, 1., FMath::Exp(-FMath::Square((In.Y - Skew) / 58.))) * (1. + .32 * WkNoise(FVector(In.Y / 26., In.Z / 30., 3.1)));
        const double High = FMath::Lerp(1., .74, WkStep(In.Z, 52., 78.));
        P.X -= Depth * Wy * High * FMath::Pow(S, 1.2);
        const double Upper = WkStep(In.Z, 56., 72.);
        const double Fold = WkFold(In.X / 34. + .34 * WkNoise(FVector(In.Y / 40., 1.7, 0.)) + In.Y / 210.);
        P.Z += Upper * Depth * Wy * S * (1.15 - .8 * S) * (.12 * Fold + .16);
        const double Outer = WkStep(FMath::Abs(In.Y), 58., 86.);
        P.Y += FMath::Sign(In.Y) * Outer * Depth * (.15 * FMath::Sin(UE_PI * S) + .04 * S * WkFold(In.X / 31. + .3));
        P += (WkNoise3(In / 24.) * .085 + WkNoise3(In / 9.) * .009) * (Depth * S);
    }

    if (const double B = FMath::Clamp((TailAt + 88. - In.X) / 88., 0., 1.); B > 0. && TailDepth > 0.)
    {
        const double Wy = FMath::Lerp(.62, 1., FMath::Exp(-FMath::Square((In.Y - Skew) / 64.))) * (1. + .32 * WkNoise(FVector(In.Y / 26., In.Z / 30., 7.7)));
        P.X += TailDepth * Wy * FMath::Lerp(1., .72, WkStep(In.Z, 58., 88.)) * FMath::Pow(B, 1.2);
        P.Z += WkStep(In.Z, 58., 76.) * TailDepth * Wy * B * (1.15 - .8 * B) * (.12 * WkFold(In.X / 32. + .34 * WkNoise(FVector(In.Y / 40., 5.1, 0.)) + In.Y / 210.) + .14);
        P.Y += FMath::Sign(In.Y) * WkStep(FMath::Abs(In.Y), 58., 86.) * TailDepth * (.15 * FMath::Sin(UE_PI * B) + .04 * B * WkFold(In.X / 31. + .3));
        P += (WkNoise3(In / 24.) * .085 + WkNoise3(In / 9.) * .009) * (TailDepth * B);
    }
    if (Which == Hood && Tent > 0.)
    {

        const double Crease = 146. + 9. * WkNoise(FVector(In.Y / 34., 8.8, 0.)) + .05 * In.Y;
        const double H = In.X < Crease ? FMath::Clamp((In.X - 84.) / (Crease - 84.), 0., 1.) : FMath::Clamp((Nose - 8. - In.X) / (Nose - 8. - Crease), 0., 1.);
        const double Ridge = H - FMath::Square(FMath::Max(0., H - .91)) / .18;
        P.Z += Tent * Ridge * (1. - .14 * FMath::Square(In.Y / 78.)) + Latch * FMath::Clamp((In.X - 100.) / 110., 0., 1.) * (1. + .3 * In.Y / 78.);
        P.X -= .20 * Tent * WkStep(In.X, Crease - 20., Crease + 30.);
    }
    return P;
}
// Fills the vertex and index buffers itself, where the engine would first have a mesh description made: for the half million triangles of this car
// that detour is most of the time a crash takes.
UStaticMesh* UPalmCarWreck::Make(const FPart& Part, uint8 Which)
{
    const int32 Count = Part.V.Num();
    const TArray<FStaticMaterial>& Mats = Part.Source->GetStaticMaterials();
    TArray<TArray<uint32>> Corners;
    Corners.SetNum(FMath::Max(1, Mats.Num()));
    for (const FTri& X : Part.T)
        if (X.V[0] != X.V[1] && X.V[1] != X.V[2] && X.V[2] != X.V[0])
            Corners[Mats.IsValidIndex(X.Slot) ? X.Slot : 0].Append({ uint32(X.V[0]), uint32(X.V[1]), uint32(X.V[2]) });

    UStaticMesh* Mesh = NewObject<UStaticMesh>(this, NAME_None, RF_Transient);
    Mesh->NeverStream = Mesh->bDoFastBuild = true;
    Mesh->SetRenderData(MakeUnique<FStaticMeshRenderData>());
    FStaticMeshRenderData& Data = *Mesh->GetRenderData();
    Data.AllocateLODResources(1);
    FStaticMeshLODResources& Lod = Data.LODResources[0];
    FPositionVertexBuffer& Pos = Lod.VertexBuffers.PositionVertexBuffer;
    FStaticMeshVertexBuffer& Tan = Lod.VertexBuffers.StaticMeshVertexBuffer;
    FColorVertexBuffer& Col = Lod.VertexBuffers.ColorVertexBuffer;
    Tan.SetUseFullPrecisionUVs(true); Tan.SetUseHighPrecisionTangentBasis(true);
    Pos.Init(Count); Tan.Init(Count, Part.Uvs); Col.Init(Count);
    Lod.bHasColorVertexData = true;
    auto Turned = [](const FVector& Q) { return FVector3f(FVector(-Q.X, -Q.Y, Q.Z)); };
    ParallelFor(Count, [&](int32 I)
    {
        const FVert& V = Part.V[I];
        constexpr double E = 1.6;
        const FVector A = V.T.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector), B = FVector::CrossProduct(V.N, A).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
        const FVector Da = Bent(V.P + A * E, Which) - Bent(V.P - A * E, Which), Db = Bent(V.P + B * E, Which) - Bent(V.P - B * E, Which);
        FVector M = FVector::CrossProduct(Da, Db);
        if (!M.Normalize()) M = V.N;
        const FVector3f Nz = Turned(M), Tx = Turned((Da - M * FVector::DotProduct(Da, M)).GetSafeNormal(UE_SMALL_NUMBER, A));
        Pos.VertexPosition(I) = Turned(Bent(V.P, Which) - Part.Offset);
        Tan.SetVertexTangents(I, Tx, FVector3f::CrossProduct(Nz, Tx).GetSafeNormal() * V.Sign, Nz);
        for (int32 U = 0; U < Part.Uvs; ++U) Tan.SetVertexUV(I, U, V.Uv[U]);
        Col.VertexColor(I) = FLinearColor(V.C).ToFColor(true);
    });

    TArray<uint32> Index;
    Index.Reserve(Part.T.Num() * 3);
    for (int32 S = 0; S < Mats.Num(); ++S)
    {
        Mesh->GetStaticMaterials().Add_GetRef(FStaticMaterial(Mats[S].MaterialInterface, FName(*FString::Printf(TEXT("S%d"), S)))).UVChannelData = Mats[S].UVChannelData;      // the packaged game does not measure it
        if (Corners[S].Num() == 0) continue;
#if WITH_EDITOR
        Mesh->GetSectionInfoMap().Set(0, Lod.Sections.Num(), FMeshSectionInfo(S));    // InitResources puts these over what is set below
#endif
        FStaticMeshSection& Section = Lod.Sections.AddDefaulted_GetRef();
        Section.MaterialIndex = S;
        Section.FirstIndex = Index.Num(); Section.NumTriangles = Corners[S].Num() / 3;
        Section.MinVertexIndex = 0; Section.MaxVertexIndex = Count - 1;
        Section.bEnableCollision = Section.bCastShadow = true;
        Index.Append(Corners[S]);
    }
    Lod.IndexBuffer.SetIndices(Index, EIndexBufferStride::AutoDetect);

    FBox Box(ForceInit);
    for (int32 I = 0; I < Count; ++I) Box += FVector(Pos.VertexPosition(I));
    Data.Bounds = FBoxSphereBounds(Box);
    Data.ScreenSize[0].Default = 1.f;
    if (Mesh->bSupportRayTracing) Data.InitializeRayTracingRepresentationFromRenderingLODs();
    Mesh->InitResources();
    Mesh->CalculateExtendedBounds();
    Mesh->CreateBodySetup();
    UBodySetup* Body = Mesh->GetBodySetup();
    Body->CollisionTraceFlag = CTF_UseSimpleAsComplex; Body->bNeverNeedsCookedCollisionData = true;
    const FVector Size = Box.GetSize();
    FKBoxElem Elem(FMath::Max(4., Size.X * .8), FMath::Max(4., Size.Y * .94), FMath::Max(4., Size.Z * (Which == Hood ? .4 : .8)));
    Elem.Center = Box.GetCenter();
    Body->AggGeom.BoxElems.Add(Elem);
    Body->bCreatedPhysicsMeshes = true;
    return Mesh;
}
void UPalmCarWreck::Shape()
{
    const double T0 = FPlatformTime::Seconds();
    int32 Tris = 0;
    for (uint8 W = 0; W < PartCount; ++W)
    {
        FPart& Part = PartsOf[W];
        UStaticMeshComponent* C = Part.Comp.Get();
        if (Part.bGone || !C) continue;
        if (UStaticMesh* Mesh = Make(Part, W)) { C->SetStaticMesh(Mesh); C->SetEvaluateWorldPositionOffset(false); Tris += Part.T.Num(); }
        if (Dirt) C->SetOverlayMaterial(Dirt);
    }
    BonnetTop = 0.;
    for (const FVert& V : PartsOf[Hood].V) if (FMath::Abs(V.P.Y) < 45. && V.P.X > 95.) BonnetTop = FMath::Max(BonnetTop, Bent(V.P, Hood).Z);
    UE_LOG(LogTemp, Display, TEXT("PALM_WRECK shaped stage=%d depth=%.0f tent=%.0f dents=%d tris=%d ms=%.0f tail=%d/%.0f car=%s"), Stage, Depth, Tent, DentList.Num(), Tris, (FPlatformTime::Seconds() - T0) * 1000.,
        TailStage, TailDepth, His.IsValid() ? *His->GetName() : TEXT("-"));
}
void UPalmCarWreck::Dents(int32 Count, const FBox& Where, const FVector& Dir, double Low, double High, double RLow, double RHigh)
{
    for (int32 I = 0; I < Count; ++I)
    {
        FDent D;
        D.C = Where.Min + Where.GetSize() * FVector(Rng.FRand(), Rng.FRand(), Rng.FRand());
        D.Dir = (Dir + FVector(Rng.VRand()) * .25).GetSafeNormal();
        D.Depth = Rng.FRandRange(float(Low), float(High)); D.R = Rng.FRandRange(float(RLow), float(RHigh));
        DentList.Add(D);
    }
}
void UPalmCarWreck::ComeOff(uint8 Which, const FVector& Extra, const FVector& Spin)
{
    FPart& Part = PartsOf[Which];
    UStaticMeshComponent* C = Part.Comp.Get();
    APalmVehicle* Car = His.Get();
    if (Part.bGone || !C || !Car) return;
    if (UStaticMesh* Mesh = Make(Part, Which)) { C->SetStaticMesh(Mesh); C->SetEvaluateWorldPositionOffset(false); }
    Part.bGone = true;
    C->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
    C->SetCollisionProfileName(TEXT("BlockAll"));
    C->SetCollisionObjectType(ECC_PhysicsBody);
    C->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore); C->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore); C->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    C->SetLinearDamping(.08f); C->SetAngularDamping(.5f);
    C->SetSimulatePhysics(true);
    C->BodyInstance.SetMaxDepenetrationVelocity(200.f);
    const FQuat Q = Car->GetActorQuat();
    C->SetPhysicsLinearVelocity(Car->Road.Velocity * .75 + Q.RotateVector(Extra));
    C->SetPhysicsAngularVelocityInRadians(Q.RotateVector(Spin));
}

void UPalmCarWreck::Pane(uint8 W, const FTransform& Model)
{
    FPart& Part = PartsOf[W];
    if (Part.bGone) return;
    Part.bGone = true;
    if (UStaticMeshComponent* C = Part.Comp.Get()) C->DestroyComponent();
    const FVector E = Part.Box.GetSize();
    for (int32 K = 0; K < 14; ++K) Shards.Add(Model.TransformPosition(Part.Box.Min + E * FVector(Rng.FRand(), Rng.FRand(), Rng.FRand())));
}
void UPalmCarWreck::Tail(APalmVehicle& Car, int32 Next)
{
    const FTransform Model = Car.ModelRoot->GetComponentTransform();
    const bool bFirst = TailStage == 0;
    for (int32 S = TailStage + 1; S <= Next; ++S)
    {
        TailStage = S;
        TailDepth = S == 1 ? 17. : S == 2 ? 25. : 34.;
        Dents(3, FBox(FVector(-222., -70., 84.), FVector(-160., 70., 92.)), FVector(.2, 0., -1.), 3., 7., 16., 34.);
        Dents(3, FBox(FVector(-215., -92., 44.), FVector(-60., -88., 80.)), FVector(0., 1., 0.), 3., 8., 18., 44.);
        Dents(3, FBox(FVector(-215., 88., 44.), FVector(-60., 92., 80.)), FVector(0., -1., 0.), 3., 8., 18., 44.);
        if (S == 1) { Pane(RearPane, Model); Pane(PaneL, Model); Pane(PaneR, Model); }
        if (S == 2) ComeOff(Spoiler, FVector(220., 60., 300.), FVector(2., 9., 3.));
        if (S == 3) ComeOff(BumperR, FVector(160., -40., 170.), FVector(3., 6., -2.));
        const float Dusts[4] = { 0.f, .22f, .34f, .44f };
        if (Dirt) Dirt->SetScalarParameterValue(TEXT("Level"), Dusts[FMath::Max(S, Stage)]);
    }
    if (bFirst && !WkLight()) ParallelFor(PartCount, [this](int32 W) { if (!PartsOf[W].bGone && PartsOf[W].Box.Min.X < -130.) Fine(PartsOf[W], true); });
    Shape();

    TInlineComponentArray<UStaticMeshComponent*> All(&Car);
    for (UStaticMeshComponent* C : All)
    {
        if (C == SparkPart || !C->IsUsingAbsoluteScale() || !C->IsUsingAbsoluteRotation() || C->GetRelativeLocation().X > -120.) continue;
        FVector P = C->GetRelativeLocation();
        const double Was = TailCards.FindOrAdd(C, P.X);
        P.X = Was + Bent(FVector(TailAt + 3., P.Y, FMath::Min(P.Z, 70.)), Main).X - (TailAt + 3.);
        C->SetRelativeLocation(P);
    }
}
void UPalmCarWreck::Wall(APalmVehicle& Car, const FVector& WorldAt, int32 Next)
{
    if (!Take(Car)) return;

    if (FVector::DotProduct(Car.Road.Velocity, Car.GetActorForwardVector()) < 0.)
    {
        if (Next <= TailStage) return;
        Tail(Car, Next);
        Sparks(WorldAt, Car.Road.Velocity * .5, Next == 2 ? 50 : 110);
        LastWall = GetWorld()->GetTimeSeconds();
        return;
    }
    if (Next <= Stage) return;
    const FTransform Model = Car.ModelRoot->GetComponentTransform();
    for (int32 S = Stage + 1; S <= Next; ++S)
    {
        Stage = S;
        if (S == 1)
        {
            Depth = 20.; Tent = 8.;
            Dents(4, FBox(FVector(100., -60., 84.), FVector(205., 60., 90.)), FVector(-.2, 0., -1.), 3., 7., 16., 34.);
            Dents(5, FBox(FVector(-170., -92., 42.), FVector(190., -88., 78.)), FVector(0., 1., 0.), 3., 8., 18., 46.);
            Dents(5, FBox(FVector(-170., 88., 42.), FVector(190., 92., 78.)), FVector(0., -1., 0.), 3., 8., 18., 46.);
            ComeOff(MirrorL, FVector(-120., -260., 190.), FVector(4., 9., 3.)); ComeOff(MirrorR, FVector(-90., 280., 160.), FVector(-5., 7., -4.));
            Pane(PaneL, Model); Pane(PaneR, Model);

            if (UStaticMeshComponent* C = PartsOf[LampL].Comp.Get())
                for (int32 M = 0; M < C->GetNumMaterials(); ++M)
                    if (UMaterialInstanceDynamic* Had = Cast<UMaterialInstanceDynamic>(C->GetMaterial(M)))
                    {
                        UMaterialInstanceDynamic* Dead = UMaterialInstanceDynamic::Create(Had->Parent, C);
                        Dead->CopyParameterOverrides(Had);
                        Dead->SetScalarParameterValue(TEXT("Lights"), 0.f);
                        C->SetMaterial(M, Dead);
                    }
        }
        if (S == 2)
        {
            Depth = 27.; Tent = 15.;
            Dents(4, FBox(FVector(-90., -50., 122.), FVector(20., 50., 128.)), FVector(0., 0., -1.), 3., 7., 16., 34.);
            Dents(4, FBox(FVector(-225., -70., 84.), FVector(-195., 70., 92.)), FVector(.3, 0., -1.), 3., 7., 16., 32.);
            Pane(RearPane, Model);
            ComeOff(Spoiler, FVector(-240., 60., 330.), FVector(2., -9., 3.));
        }
        if (S == 3)
        {
            Depth = 36.; Tent = 18.; Latch = 5.;
            Dents(6, FBox(FVector(-100., -56., 120.), FVector(30., 56., 128.)), FVector(0., 0., -1.), 4., 9., 18., 40.);
            Dents(4, FBox(FVector(-200., -92., 45.), FVector(150., -88., 80.)), FVector(0., 1., 0.), 5., 10., 24., 50.);
            Dents(4, FBox(FVector(-200., 88., 45.), FVector(150., 92., 80.)), FVector(0., -1., 0.), 5., 10., 24., 50.);
            Dents(5, FBox(FVector(-236., -80., 40.), FVector(-228., 80., 80.)), FVector(1., 0., 0.), 4., 9., 18., 40.);
        }
        const float Dusts[4] = { 0.f, .22f, .34f, .44f };
        if (Dirt) Dirt->SetScalarParameterValue(TEXT("Level"), Dusts[FMath::Max(S, TailStage)]);
    }
    Shape();

    TInlineComponentArray<USceneComponent*> All(&Car);
    for (USceneComponent* C : All)
    {
        const bool bCard = Cast<UStaticMeshComponent>(C) && C->IsUsingAbsoluteScale() && C->IsUsingAbsoluteRotation() && C != SparkPart, bLight = C->IsA<USpotLightComponent>();
        if ((!bCard && !bLight) || C->GetRelativeLocation().X < 120.) continue;
        FVector P = C->GetRelativeLocation();
        if (bCard && P.Y < -20.) { C->SetHiddenInGame(true); continue; }
        if (bCard) { P.X = Bent(FVector(217., 50., 62.), LampR).X + 5.; C->SetRelativeLocation(P); }
        if (bLight && P.Y > -1.) { P.Y = 48.; C->SetRelativeLocation(P); }
    }
    for (int32 I = 0; I < Behind.Num(); ++I)
        if (UStaticMeshComponent* C = Behind[I].Get()) { FVector P = C->GetRelativeLocation(); P.X = BehindAt[I] - .62 * Depth; C->SetRelativeLocation(P); }
    Sparks(WorldAt, Car.Road.Velocity * .5, Next == 2 ? 50 : 110);
    LastWall = GetWorld()->GetTimeSeconds();
}
void UPalmCarWreck::Pushed(const FVector& WorldAt, float Lost)
{
    APalmVehicle* Car = His.Get();
    if (!Car || !Car->Driver || Lost <= 0.f) return;
    const float Way = FVector::DotProduct(Car->Road.Velocity, Car->GetActorForwardVector()) < 0. ? -1.f : 1.f;
    const FVector L = Car->GetActorTransform().InverseTransformPosition(WorldAt);
    const float Side = FMath::Clamp(float(L.Y) / 70.f, -1.f, 1.f);
    KickV.X -= Lost * .20f * Way;
    KickV.Y += Lost * .085f * (Side + (Rng.FRand() - .5f) * .8f);
    KickV.Z += Lost * .05f * (Side + (Rng.FRand() - .5f) * .8f);
    HeaveV += Lost * .13f;
    AheadV += Lost * .85f * Way;
    Trauma = FMath::Min(1.f, Trauma + Lost / 620.f);
}
FVector UPalmCarWreck::Bonnet() const
{
    const APalmVehicle* Car = His.Get();
    return Car ? Car->ModelRoot->GetComponentTransform().TransformPosition(FVector(165., -18., 92.)) : FVector::ZeroVector;
}
double UPalmCarWreck::OverBonnet(const APalmVehicle& Car, double Z)
{
    const UPalmCarWreck* S = In(&Car);
    return S && S->Is(Car) && S->Stage > 0 ? FMath::Max(Z, S->BonnetTop + 13.) : Z;
}
bool UPalmCarWreck::Reshaped(const APalmVehicle& Car)
{
    const UPalmCarWreck* S = In(&Car);
    return S && (S->Is(Car) || S->Shelf.ContainsByPredicate([&Car](const FRest& R) { return R.One.His.Get() == &Car; }));
}
bool UPalmCarWreck::Mend(APalmVehicle& Car)
{
    if (Car.Driver || Car.IsBoarding() || Reshaped(Car)) return false;
    for (APalmVehicle::FDamageZone& Zone : Car.DamageZones) Zone = APalmVehicle::FDamageZone();
    for (APalmVehicle::FRoadWheel& Wheel : Car.RoadWheels) Wheel.Damage = 0.f;
    for (const float Side : { -1.f, 1.f }) Car.SetDoorOpening(Side, 0.f);
    if (Car.bDamageMaterialsReady) Car.UpdateDamageMaterials();
    if (Car.BaseMotorAcceleration > 0.f) { Car.Road.MotorAcceleration = Car.BaseMotorAcceleration; Car.Road.TyreGrip = Car.BaseTyreGrip; }      // it pulls and holds the road like a whole one again
    return true;
}
void UPalmCarWreck::Redraw(APalmVehicle& Car) { if (Car.bDamageMaterialsReady) Car.UpdateDamageMaterials(); }
FPalmCarMetal UPalmCarWreck::MetalOf(const APalmVehicle& Car)
{
    FPalmCarMetal Out;
    Out.Pieces[0] = Car.Body; Out.Pieces[1] = Car.LeftDoor; Out.Pieces[2] = Car.RightDoor;
    for (UStaticMeshComponent* const Extra : Car.Extras) Out.Extras.Add(Extra);
    Out.Model = Car.ModelRoot; Out.Hull = Car.Hull;
    Out.Size = Car.Dimensions;
    Out.bBends = Car.PackRow && Car.Kind == EPalmVehicleKind::Car && Car.Body && Car.LeftDoor && Car.RightDoor;
    return Out;
}
void UPalmCarWreck::Before(APalmVehicle& Car)
{
    UPalmCrashFx::PutBack(Car);
    UPalmCarWreck* S = In(&Car);
    if (S && Car.Driver && !S->Is(Car) && !S->TakeUp(Car)) S->Prepare(Car);
    if (S && S->bLaid && S->Is(Car)) Car.ModelRoot->SetRelativeLocationAndRotation(S->BasePlace, S->BaseTurn);
}
void UPalmCarWreck::After(APalmVehicle& Car, float Dt)
{
    UPalmCarWreck* S = In(&Car);
    if (!S || !S->Is(Car)) return;
    S->BasePlace = Car.ModelRoot->GetRelativeLocation(); S->BaseTurn = Car.ModelRoot->GetRelativeRotation().Quaternion(); S->bLaid = true;
    S->Clock += Dt;

    for (int32 I = 0, N = 4; I < N; ++I)
    {
        const float H = Dt / N;
        S->KickV += (S->Kick * -170. - S->KickV * 8.5) * double(H); S->Kick += S->KickV * double(H);
        S->HeaveV += (S->Heave * -190.f - S->HeaveV * 8.f) * H; S->Heave += S->HeaveV * H;
        S->AheadV += (S->Ahead * -95.f - S->AheadV * 13.f) * H; S->Ahead += S->AheadV * H;
    }
    const float Pace = FMath::Clamp(float(Car.Road.Velocity.Size2D()) / 1300.f, 0.f, 1.f), R = S->Rough * Pace;
    const FVector Jolt = WkNoise3(FVector(S->Clock * 6.1, 2.3, 7.7)) * double(R);
    const FRotator Turn(FMath::Clamp(S->Kick.X, -8., 6.) + Jolt.X * 1.6, FMath::Clamp(S->Kick.Z, -5., 5.), FMath::Clamp(S->Kick.Y, -7., 7.) + Jolt.Y * 2.4 - (S->Stage >= 3 ? 1.2 : 0.));
    Car.ModelRoot->SetRelativeLocationAndRotation(S->BasePlace + FVector(0., 0., FMath::Clamp(S->Heave, -5.f, 9.f) + Jolt.Z * 3.), S->BaseTurn * Turn.Quaternion());

    if (UStaticMeshComponent* C = S->PartsOf[BumperF].Comp.Get(); C && !S->PartsOf[BumperF].bGone && S->Stage >= 1)
    {
        const double Swing = (S->Stage == 1 ? 5. : S->Stage == 2 ? 8. : 11.) + 2.2 * FMath::Sin(S->Clock * 17.) * Pace + .5 * S->Kick.X;
        const FTransform About(FVector(-218., -70., -50.));
        const FTransform Hung = FTransform(FRotator(0., 180., 0.), S->PartsOf[BumperF].Offset) * About * FTransform(FRotator(0., -5., -Swing)) * About.Inverse();
        C->SetRelativeTransform(Hung);
    }
    if (UStaticMeshComponent* C = S->PartsOf[Hood].Comp.Get(); C && S->Stage >= 2)
    {
        const double Flap = (S->Stage >= 3 ? 1.7 : .7) * Pace * (.6 * FMath::Sin(S->Clock * 21.) + .4 * FMath::Sin(S->Clock * 34.)) - .25 * S->Kick.X;
        const FTransform About(FVector(-86., 0., -90.));
        C->SetRelativeTransform(FTransform(FRotator(0., 180., 0.), S->PartsOf[Hood].Offset) * About * FTransform(FRotator(Flap, 0., .4 * Flap)) * About.Inverse());
    }
    S->Rough = FMath::Max(0.f, S->Rough - Dt * 1.6f);
}
void UPalmCarWreck::Lens(const APalmVehicle& Car, float Dt, FMinimalViewInfo& Out)
{
    UPalmCarWreck* S = In(&Car);
    if (!S || !S->Is(Car)) return;
    const double Now = Car.GetWorld()->GetTimeSeconds();
    const float Step = S->LensAt < 0. ? 0.f : FMath::Clamp(float(Now - S->LensAt), 0.f, .1f);
    S->LensAt = Now;
    const float Pace = FMath::Clamp(float(Car.Road.Velocity.Size2D()) / 1300.f, 0.f, 1.f);
    const double A = FMath::Square(S->Trauma) + .10 * S->Rough * Pace;
    const FVector M = WkNoise3(FVector(Now * 8.3, 11.9, 2.7)), T = WkNoise3(FVector(Now * 7.1, 4.4, 71.3));
    const FVector Fwd = Car.GetActorForwardVector().GetSafeNormal2D();
    Out.Location += Fwd * double(FMath::Clamp(S->Ahead, -40.f, 62.f)) + Out.Rotation.RotateVector(M * (13. * A));
    Out.Rotation = (Out.Rotation.Quaternion() * FRotator(T.X * 3.4 * A, T.Y * 2.6 * A, T.Z * 5.5 * A).Quaternion()).Rotator();
    Out.FOV += 3.5f * float(A);
    S->Trauma = FMath::Max(0.f, S->Trauma - Step * 1.35f);
}

void UPalmCarWreck::Sparks(const FVector& At, const FVector& V, int32 Count)
{
    for (int32 I = 0; I < Count && SparkList.Num() < 700; ++I)
        SparkList.Add({ At + FVector(Rng.VRand()) * 24., V + FVector(Rng.VRand()) * double(Rng.FRandRange(120.f, 620.f)) + FVector(0., 0., 130.), Rng.FRandRange(.18f, .7f) });
}
void UPalmCarWreck::Tick(float Dt)
{
    APalmVehicle* Car = His.Get();
    if (!Car || !SparkPart || Dt <= 0.f) return;

    if (Stage >= 1 && !PartsOf[BumperF].bGone && Car->Road.Velocity.Size2D() > 250.) Sparks(Car->ModelRoot->GetComponentTransform().TransformPosition(FVector(212., -66., 6.)), Car->Road.Velocity * .35, 5);
    TArray<FTransform> Show;
    for (int32 I = SparkList.Num() - 1; I >= 0; --I)
    {
        FSpark& S = SparkList[I];
        S.Life -= Dt;
        if (S.Life <= 0.f) { SparkList.RemoveAtSwap(I); continue; }
        S.V.Z -= 980. * Dt; S.V *= 1. - .6 * Dt; S.X += S.V * Dt;
        const double Len = FMath::Clamp(S.V.Size() * .014, 1.2, 8.), W = .22 + .22 * FMath::Min(1.f, S.Life * 3.f);
        Show.Add(FTransform(S.V.ToOrientationQuat(), S.X, FVector(Len, W, W) / 100.));
    }
    SparkPart->ClearInstances();
    if (Show.Num()) SparkPart->AddInstances(Show, false, true);
}
