// Hardware for the three independent shells, in centimetres in the vehicle frame.
// The car-body worker reads the profiles and bakes the gaps. Only the upload and
// the material instances belong to the game thread. See Tools/Vehicles.
#include "PalmCarSignals.h"
#include "PalmCoachLine.h"
#include "PalmSolanoCabin.h"
#include "Misc/Crc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"

namespace PalmCoachwork
{
// A fixed lamp tray is useful for checking panel clearances in the workshop.
// Normal play uses the ignition and the actual brake/vehicle speed signals.
TAutoConsoleVariable<int32> ServicePods(TEXT("palm.Coach.Pods"), 0,
    TEXT("1 holds the Vespera lamps open for inspection. 0 follows the ignition."));
TAutoConsoleVariable<int32> TraceMotion(TEXT("palm.Coach.Trace"), 0,
    TEXT("Report hinge travel, brake light and power transitions on the three custom cars."));
TAutoConsoleVariable<int32> DetailLevel(TEXT("palm.Coach.LOD"), 0,
    TEXT("Fixed coachwork only. 0: choose by screen size, 1: close detail, 2: street detail."));
const FName Folded(TEXT("PalmPodsFolded"));
const FName Integrated(TEXT("PalmIntegratedOptics"));

enum class EMotion : uint8 { AirBrake, Fixed, Lamps };

struct FFinish
{
    const TCHAR* Model;
    FLinearColor Colour;
    float Flake, Gloss, Half, Front, Rear;
    EMotion Motion;
    FVector Hinge;
};

const FFinish Finishes[] = {
    { TEXT("Scythe"),  {.179f,.432f,.021f,0.f}, .29f, .081f, 86.f, 125.52f, -138.33f, EMotion::AirBrake, {-215., 0., 105.7} },
    { TEXT("Meteora"), {.662f,.327f,.037f,0.f}, .48f, .079f, 84.f, 121.54f, -135.32f, EMotion::Fixed, FVector::ZeroVector },
    { TEXT("Vespera"), {.697f,.706f,.697f,0.f}, .205f, .096f, 83.f, 113.78f, -135.60f, EMotion::Lamps, {153., 0., 65.36} },
    { TEXT("Solano"),  {.009f,.116f,.617f,0.f}, .465f, .077f, 84.f, 121.54f, -135.32f, EMotion::Fixed, FVector::ZeroVector },
    { TEXT("Cinder"),  {.593f,.018f,.006f,0.f}, .295f, .078f, 86.f, 125.52f, -138.33f, EMotion::AirBrake, {-215., 0., 105.7} },
    { TEXT("Sable"),   {.255f,.022f,.429f,0.f}, .42f, .087f, 83.f, 113.78f, -135.60f, EMotion::Fixed, FVector::ZeroVector }
};
constexpr int32 Count = UE_ARRAY_COUNT(Finishes);

struct FKit
{
    PalmCarShapes::FLevels Gaps;
    PalmCarShapes::FPart Parts[5];  // body, two doors, light pipes, optional hinged assembly
    PalmCarShapes::FPart Street;
    TStrongObjectPtr<UStaticMesh> Meshes[5];
    int32 PartCount = 4;
    TStrongObjectPtr<UTexture2D> Seams;
    bool bValid = false;

    // PHK2 adds the actuated assembly after the four PHK1 sections.
    // PHK3 stores an extra lower-detail body after all near parts. The
    // model determines whether there is a moving assembly before it.
    // A corrupt, truncated or mismatched set must leave the stock shell playable.
    bool Read(int32 Index)
    {
        TArray<uint8> Data;
        const FString Path = FPaths::ProjectDir() / TEXT("Resources/PalmDetail") / FString(Finishes[Index].Model) + TEXT(".phc");
        if (!FPaths::FileExists(Path) || !FFileHelper::LoadFileToArray(Data, *Path)
            || Data.Num() < 16 || Data.Num() > 8 * 1024 * 1024) return false;
        FMemoryReader File(Data, true);
        uint32 Magic, Model, Check, Words;
        File << Magic << Model << Check << Words;
        const bool bStreet = Magic == 0x334b4850u;
        const bool bMoves = Finishes[Index].Motion != EMotion::Fixed;
        if (!bStreet && Magic != (bMoves ? 0x324b4850u : 0x314b4850u)) return false;
        PartCount = bMoves ? 5 : 4;
        if (Model != uint32(Index) || Check != FCrc::MemCrc32(Data.GetData() + 12, Data.Num() - 12)
            || Words > 8192 || 2 * Words > File.TotalSize() - File.Tell()) return false;
        TArray<int16> Paths;
        Paths.SetNumUninitialized(Words);
        for (int16& Word : Paths) File << Word;
        for (int32 I = 0; I < Paths.Num();)
        {
            if (I + 2 > Paths.Num() || Paths[I] < 0 || Paths[I] > 5 || Paths[I + 1] < 2) return false;
            I += 2 + 2 * Paths[I + 1];
            if (I > Paths.Num()) return false;
        }
        for (int32 K = 0; K < PartCount + int32(bStreet); ++K)
        {
            if (File.TotalSize() - File.Tell() < 12) return false;
            uint32 Verts, A, B;
            File << Verts << A << B;
            if (Verts > 65535 || Verts < 3 || A == 0 || A > 393216 || B > 393216 || A % 3 || B % 3
                || (K == 3 && B == 0) || 17 * Verts + 2 * (A + B) > File.TotalSize() - File.Tell()) return false;
            if (K == PartCount && (Verts > uint32(Parts[0].Corners.Num()) ||
                (B == 0) != Parts[0].Tris[1].IsEmpty() ||
                A + B >= uint32(Parts[0].Tris[0].Num() + Parts[0].Tris[1].Num()))) return false;
            PalmCarShapes::FPart& Part = K == PartCount ? Street : Parts[K];
            Part.Corners.Reserve(Verts);
            for (uint32 I = 0; I < Verts; ++I)
            {
                int16 X, Y, Z, U, V, W;
                uint8 R, G, Blue, Rough, Metal;
                File << X << Y << Z << U << V << W << R << G << Blue << Rough << Metal;
                const FVector Normal(U / 32767., V / 32767., W / 32767.);
                if (FMath::Abs(Normal.SizeSquared() - 1.) > .01 || FMath::Abs(int32(X)) > 26000
                    || FMath::Abs(int32(Y)) > 13000 || Z < -100 || Z > 15000) return false;
                const FLinearColor Ink(FMath::Square(R / 255.f), FMath::Square(G / 255.f), FMath::Square(Blue / 255.f), 1.f);
                Part.Corners.Add({ FVector(X * .01, Y * .01, Z * .01), Normal, Ink, Rough / 255.f, Metal / 255.f });
            }
            for (int32 Slot = 0; Slot < 2; ++Slot)
            {
                TArray<uint32>& Tris = Part.Tris[Slot];
                Tris.SetNumUninitialized(Slot == 0 ? A : B);
                for (uint32& Id : Tris)
                {
                    uint16 Value;
                    File << Value;
                    if (Value >= Verts) return false;
                    Id = Value;
                    if (K != 3 && Slot == 1) Part.Corners[Value].Ink.A = 0.f;
                }
            }
        }
        if (File.IsError() || File.Tell() != File.TotalSize()) return false;
        PalmCarShapes::DrawSeamPaths(Paths, Gaps);
        return true;
    }

    bool Upload(UObject* Outer, const FPalmCarLook& Look, UMaterialInterface* Trim, UMaterialInterface* Glow)
    {
        if (Meshes[PartCount - 1].IsValid()) return true;
        Seams.Reset(PalmCarSkin::Hang(Gaps, PalmCarShapes::SeamsWide, PalmCarShapes::SeamsHigh, TA_Clamp));
        if (!Seams.IsValid()) return false;
        const int32 FarSaving = Street.Corners.IsEmpty() ? 0 :
            (Parts[0].Tris[0].Num() + Parts[0].Tris[1].Num() - Street.Tris[0].Num() - Street.Tris[1].Num()) / 3;
        int32 Tris = 0, Draws = 0;
        for (int32 K = 0; K < PartCount; ++K)
        {
            const FVector Pivot = Look.Pieces[K >= 3 ? 0 : K]->GetRelativeLocation();
            UMaterialInterface* Base = K == 3 ? Glow : Trim;
            Meshes[K].Reset(PalmCarSkin::Mould(Outer, Parts[K], Pivot, Base, Base, false, K == 0 ? &Street : nullptr));
            if (!Meshes[K].IsValid()) return false;
            Draws += Parts[K].Tris[1].IsEmpty() ? 1 : 2;
            Tris += (Parts[K].Tris[0].Num() + Parts[K].Tris[1].Num()) / 3;
            Parts[K] = PalmCarShapes::FPart();
        }
        Street = PalmCarShapes::FPart();
        UE_LOG(LogTemp, Display, TEXT("PALM_COACH mesh=%s tris=%d draws=%d street_tris=%d levels=%d"),
            *Look.Pieces[0]->GetStaticMesh()->GetName(), Tris, Draws, Tris - FarSaving, FarSaving > 0 ? 2 : 1);
        return true;
    }
};

struct FCar
{
    TWeakObjectPtr<APalmVehicle> Car;
    TWeakObjectPtr<UStaticMeshComponent> Hardware[5];
    FVector LocalHinge = FVector::ZeroVector;
    float Travel = -1.f, Hold = 0.f;
    int32 LastTrace = INDEX_NONE;
    float LastDent = 0.f;
    TWeakObjectPtr<UMaterialInstanceDynamic> Trim[3], Enamel[3], Head, Tail;
    TStrongObjectPtr<UMaterialInterface> Factory[3];
    int32 Index = 0;
    int32 PaintSlot[3] = {INDEX_NONE, INDEX_NONE, INDEX_NONE};
    float Rain = -1.f, Night = -1.f, Reflection = -1.f, Road = -1.f, Stop = -1.f;
    bool bApplied = false;

    void Finish(FKit& Kit, UTexture2D* Noise, UMaterialInterface* Paint, UMaterialInterface* Small, UMaterialInterface* Glow)
    {
        APalmVehicle& V = *Car.Get();
        const FPalmCarLook Look = UPalmCarSignals::LookOf(V);
        const FFinish& F = Finishes[Index];
        for (int32 K = 0; K < 3; ++K)
        {
            UStaticMeshComponent& Piece = *Look.Pieces[K];
            const FVector At = Piece.GetRelativeLocation();
            UMaterialInstanceDynamic* const TrimMID = UMaterialInstanceDynamic::Create(Small, &Piece);
            TrimMID->SetVectorParameterValue(TEXT("Piece"), FLinearColor(0.f, 0.f, At.Z, 0.f));
            Trim[K] = TrimMID;
            UStaticMeshComponent* const Add = PalmCarSkin::Fix(Piece, Kit.Meshes[K].Get(), TrimMID, TrimMID, true, true);
            Add->ComponentTags.AddUnique(TEXT("CoachTrim"));
            Add->SetCachedMaxDrawDistance(K == 0 ? 5200.f : 4200.f);
            Hardware[K] = Add;
            // Glass is the first slot of a door. Find its paint in the authored
            // material list and remember the actual slot for subsequent toggles.
            for (int32 Slot = 0; Slot < Piece.GetNumMaterials(); ++Slot)
            {
                UMaterialInterface* const Source = Piece.GetMaterial(Slot);
                if (!Source || !Source->GetName().EndsWith(TEXT("_Paint"))) continue;
                PaintSlot[K] = Slot;
                Factory[K].Reset(Source);
                break;
            }
            if (PaintSlot[K] != INDEX_NONE && !Look.bDented)
            {
                UMaterialInstanceDynamic* const Coat = UMaterialInstanceDynamic::Create(Paint, &Piece);
                Coat->SetVectorParameterValue(TEXT("Car Paint Color"), F.Colour);
                Coat->SetScalarParameterValue(TEXT("Car Paint Metallic"), F.Flake);
                Coat->SetScalarParameterValue(TEXT("Orange Peel Strength"), .19f);
                Coat->SetScalarParameterValue(TEXT("Final Flake Brightness"), .35f);
                Coat->SetScalarParameterValue(TEXT("Show Decal"), 0.f);
                Coat->SetScalarParameterValue(TEXT("Seam Dark"), .96f);
                Coat->SetVectorParameterValue(TEXT("Piece"), FLinearColor(At.X, At.Y, At.Z, .13f + Index * .19f));
                Coat->SetVectorParameterValue(TEXT("Shape"), FLinearColor(F.Half, F.Front, F.Rear, 0.f));
                Coat->SetTextureParameterValue(TEXT("Noise"), Noise);
                Coat->SetTextureParameterValue(TEXT("Seams"), Kit.Seams.Get());
                Enamel[K] = Coat;
                Piece.SetMaterial(PaintSlot[K], Coat);
                Add->SetMaterial(1, Coat);
            }
        }
        UMaterialInstanceDynamic* const White = UMaterialInstanceDynamic::Create(Glow, Look.Pieces[0]);
        UMaterialInstanceDynamic* const Ruby = UMaterialInstanceDynamic::Create(Glow, Look.Pieces[0]);
        White->SetVectorParameterValue(TEXT("Tint"), (Index == 2 || Index == 5) ? FLinearColor(3.9f,3.33f,2.39f) : FLinearColor(3.5f,4.1f,4.6f));
        Ruby->SetVectorParameterValue(TEXT("Tint"), FLinearColor(12.f,.023f,.005f));
        Head = White;
        Tail = Ruby;
        Hardware[3] = PalmCarSkin::Fix(*Look.Pieces[0], Kit.Meshes[3].Get(), White, Ruby, false, false);
        Hardware[3]->SetCachedMaxDrawDistance(6200.f);
        UE_LOG(LogTemp, Display, TEXT("PALM_COACH fitted=%s lacquer=%d doors=2"), F.Model, int32(Enamel[0].IsValid()) + int32(Enamel[1].IsValid()) + int32(Enamel[2].IsValid()));
        if (Kit.PartCount == 5)
        {
            UStaticMeshComponent& Body = *Look.Pieces[0];
            UMaterialInterface* Top = Enamel[0].IsValid() ? Enamel[0].Get() : Trim[0].Get();
            Hardware[4] = PalmCarSkin::Fix(Body, Kit.Meshes[4].Get(), Trim[0].Get(), Top, true, true);
            Hardware[4]->SetCachedMaxDrawDistance(5200.f);
            // Mould reverses local X and Y. The assembly's vertices stay in the
            // panel frame for identical paint projection and crash displacement.
            LocalHinge = (F.Hinge - Body.GetRelativeLocation()) * FVector(-1., -1., 1.);
        }
        bApplied = true;
    }

    bool Articulate(APalmVehicle& V, bool bDetail, bool bLive, bool bBrake, float Dt)
    {
        UStaticMeshComponent* Moving = Hardware[4].Get();
        if (!Moving) return true;
        const bool bPods = Finishes[Index].Motion == EMotion::Lamps;
        const bool bVisible = bDetail && V.GetBodyDamage() < .32f;
        if (Moving->IsVisible() != bVisible) Moving->SetVisibility(bVisible);
        const float Speed = V.GetSpeedKmh();
        // Hold briefly on release, then lower smoothly. The aero surface is
        // cosmetic and never feeds forces or braking changes back into the car.
        Hold = bBrake && Speed > 32.f ? .32f : FMath::Max(0.f, Hold - Dt);
        const float Cruise = .26f * FMath::SmoothStep(72.f, 134.f, Speed);
        // Possession starts while the driver is still reaching for the handle.
        // Only deploy the trays once seated, and begin stowing on exit.
        const bool bIgnition = bLive && !V.IsBoarding();
        const float Target = bPods ? (bIgnition || ServicePods.GetValueOnGameThread() ? 1.f : 0.f)
                                   : bLive ? (Hold > 0.f ? 1.f : Cruise) : 0.f;
        const float Rate = bPods ? 1.68f : (Target > Travel ? 3.8f : 1.92f);
        const float Next = Travel < 0.f ? Target : FMath::FInterpConstantTo(Travel, Target, Dt, Rate);
        if (Next != Travel)
        {
            Travel = Next;
            const float Ease = FMath::SmoothStep(0.f, 1.f, Travel);
            const FRotator Rotation(bPods ? 19.7f * (1.f - Ease) : 32.f * Ease, 0., 0.);
            Moving->SetRelativeLocationAndRotation(LocalHinge - Rotation.RotateVector(LocalHinge), Rotation);
        }
        // The emitter is fixed to the precise fully-open lens. In transit
        // its beam and halo must be dark, while rear lights still operate.
        const bool bStowed = bPods && bVisible && Travel < .995f;
        if (bPods && bStowed != V.ActorHasTag(Folded))
        {
            if (bStowed) V.Tags.AddUnique(Folded);
            else V.Tags.Remove(Folded);
        }
        return !bStowed;
    }

    void Update(float Wet, float Dark, float Sky, const UPalmCarSignals* Signals, float Dt)
    {
        APalmVehicle& V = *Car.Get();
        const FPalmCarLook Look = UPalmCarSignals::LookOf(V);
        if (UStaticMeshComponent* Panel = Hardware[0].Get())
        {
            const int32 Choice = FMath::Clamp(DetailLevel.GetValueOnGameThread(), 0, 2);
            if (Panel->GetForcedLodModel() != Choice) Panel->SetForcedLodModel(Choice);
        }
        if (Index == 3 && Look.Pieces[0]) PalmSolanoCabin::Keep(*Look.Pieces[0], Look.bDented);
        const bool bPaint = PalmCarSkin::GCoat != 0;
        const bool bDetail = PalmCarSkin::GBody != 0 && PalmCarSkin::GShape != 0;
        for (int32 K = 0; K < 3; ++K)
        {
            if (UStaticMeshComponent* Piece = Look.Pieces[K]; Piece && !Look.bDented && Enamel[K].IsValid())
            {
                UMaterialInterface* const Wanted = bPaint ? Enamel[K].Get() : Factory[K].Get();
                UMaterialInterface* const Current = Piece->GetMaterial(PaintSlot[K]);
                if (Current != Wanted && (Current == Enamel[K].Get() || Current == Factory[K].Get()))
                {
                    Piece->SetMaterial(PaintSlot[K], Wanted);
                    if (UStaticMeshComponent* Add = Hardware[K].Get()) Add->SetMaterial(1, Wanted);
                    if (K == 0 && Hardware[4].IsValid()) Hardware[4]->SetMaterial(1, Wanted);
                }
            }
            if (Wet != Rain || Dark != Night || Sky != Reflection)
            {
                const FLinearColor Wear(.049f, .0f, Wet, Sky);
                if (Trim[K].IsValid()) Trim[K]->SetVectorParameterValue(TEXT("Wear"), Wear);
                if (UMaterialInstanceDynamic* const Coat = Enamel[K].Get())
                {
                    Coat->SetVectorParameterValue(TEXT("Wear"), Wear);
                    Coat->SetScalarParameterValue(TEXT("Clear Coat Top Roughness"), Finishes[Index].Gloss + .045f * Dark);
                }
            }
        }
        Rain = Wet;
        Night = Dark;
        Reflection = Sky;
        // Additive light guides cannot follow a heavily folded bumper. Keep the actual lens, which can.
        const bool bLive = bDetail && Look.bDriven && V.GetBodyDamage() < .12f;
        for (int32 K = 0; K < 4; ++K)
            if (UStaticMeshComponent* Part = Hardware[K].Get(); Part && Part->IsVisible() != (K < 3 ? bDetail : bLive))
                Part->SetVisibility(K < 3 ? bDetail : bLive);
        // The two independent legacy halo passes can now hand off to the
        // actual illuminated surface up close. Unpowered and damaged cars
        // retain the fallback behaviour, as do builds without these parts.
        if (bLive != V.ActorHasTag(Integrated))
        {
            if (bLive) V.Tags.AddUnique(Integrated);
            else V.Tags.Remove(Integrated);
        }
        const bool bBrake = bLive && Signals && Signals->ShowsBrake(V);
        const bool bReady = Articulate(V, bDetail, bLive, bBrake, Dt);
        if (TraceMotion.GetValueOnGameThread())
        {
            const float Damage = V.GetBodyDamage();
            if (!FMath::IsNearlyEqual(Damage, LastDent, .001f))
            {
                LastDent = Damage;
                int32 Checked = 0, Same = 0, Active = 0;
                for (int32 K = 0; K < 3; ++K)
                {
                    if (!Trim[K].IsValid() || !Enamel[K].IsValid()) continue;
                    for (int32 I = 0; I < 4; ++I)
                    {
                        const FHashedMaterialParameterInfo C(FName(*FString::Printf(TEXT("CrashC%d"), I)));
                        const FHashedMaterialParameterInfo D(FName(*FString::Printf(TEXT("CrashD%d"), I)));
                        FLinearColor PC, PD, TC, TD;
                        if (!Enamel[K]->GetVectorParameterValue(C, PC) || !Enamel[K]->GetVectorParameterValue(D, PD) ||
                            !Trim[K]->GetVectorParameterValue(C, TC) || !Trim[K]->GetVectorParameterValue(D, TD)) continue;
                        ++Checked;
                        if (PD.A > 0.f && PC.A > 0.f) ++Active;
                        if (PC.Equals(TC) && PD.Equals(TD)) ++Same;
                    }
                }
                UE_LOG(LogTemp, Display, TEXT("PALM_COACH impact=%s damage=%.3f dented=%d active=%d matched=%d/%d"),
                    Finishes[Index].Model, Damage, int32(Look.bDented), Active, Same, Checked);
            }
            const int32 Step = Travel == 0.f ? -1 : FMath::FloorToInt(Travel * 4.f);
            const int32 State = (Step + 4) * 8 + (bLive ? 4 : 0) + (bBrake ? 2 : 0) + (bReady ? 1 : 0);
            if (State != LastTrace)
            {
                UE_LOG(LogTemp, Display, TEXT("PALM_COACH act=%s speed=%.1f live=%d brake=%d travel=%.3f head=%d boarding=%d"),
                    Finishes[Index].Model, V.GetSpeedKmh(), int32(bLive), int32(bBrake), Travel, int32(bLive && bReady), int32(Look.bBoards));
                LastTrace = State;
            }
        }
        if (!bLive) return;
        const float Front = bReady ? .34f + Dark * .88f : 0.f;
        const float Back = bBrake ? 1.57f : .14f + Dark * .34f;
        if (Front != Road && Head.IsValid()) Head->SetScalarParameterValue(TEXT("Glow"), Road = Front);
        if (Back != Stop && Tail.IsValid()) Tail->SetScalarParameterValue(TEXT("Glow"), Stop = Back);
    }
};

struct FShop
{
    FKit Kits[Count];
    TArray<FCar> Fleet;
    TStrongObjectPtr<UMaterialInterface> Glow;

    void Read()
    {
        if (FParse::Param(FCommandLine::Get(), TEXT("PalmFactorySupers"))) return;
        for (int32 I = 0; I < Count; ++I)
        {
            Kits[I].bValid = Kits[I].Read(I);
            UE_LOG(LogTemp, Display, TEXT("PALM_COACH load=%s ok=%d"), Finishes[I].Model, Kits[I].bValid);
        }
        PalmSolanoCabin::Read();
    }

    void Meet(APalmVehicle& Car)
    {
        FString Key = Car.GetBodyKey();
        if (Key.StartsWith(TEXT("old:")))
        {
            for (const PalmCoachLine::FVariant& Option : PalmCoachLine::Specials)
            {
                if (Key == FString(TEXT("old:")) + Option.Body && Car.ActorHasTag(FName(Option.Kit)))
                {
                    Key = FString(TEXT("old:")) + Option.Kit;
                    break;
                }
            }
        }
        for (int32 I = 0; I < Count; ++I)
        {
            if (!Kits[I].bValid || Key != FString(TEXT("old:")) + Finishes[I].Model) continue;
            if (Fleet.ContainsByPredicate([&Car](const FCar& Entry) { return Entry.Car.Get() == &Car; })) return;
            const FPalmCarLook Look = UPalmCarSignals::LookOf(Car);
            if (!Look.Pieces[0] || !Look.Pieces[0]->GetStaticMesh() || !Look.Pieces[1] || !Look.Pieces[2] || Look.bDented) return;
            FCar& Entry = Fleet.AddDefaulted_GetRef();
            Entry.Car = &Car;
            Entry.Index = I;
            return;
        }
    }

    void Tick(UWorld& World, UObject* Outer, UTexture2D* Noise, UMaterialInterface* Paint, UMaterialInterface* Trim,
              float Wet, float Dark, float Sky, bool bLoading)
    {
        Fleet.RemoveAllSwap([](const FCar& Entry) { return !Entry.Car.IsValid(); });
        if (!Trim || !Paint || !Noise || Fleet.IsEmpty()) return;
        if (!Glow.IsValid()) Glow.Reset(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/BlastFx/Materials/M_PalmGlow.M_PalmGlow"), nullptr, LOAD_NoWarn | LOAD_Quiet));
        if (!Glow.IsValid()) return;
        const UPalmCarSignals* Signals = World.GetSubsystem<UPalmCarSignals>();
        int32 Budget = bLoading ? Count : 1;
        for (FCar& One : Fleet)
        {
            FKit& Kit = Kits[One.Index];
            if (!Kit.bValid) continue;
            if (!One.bApplied)
            {
                if (Budget <= 0) continue;
                const FPalmCarLook Look = UPalmCarSignals::LookOf(*One.Car);
                if (!Look.Pieces[0] || !Look.Pieces[1] || !Look.Pieces[2] || Look.bDented) continue;
                if (!Kit.Upload(Outer, Look, Trim, Glow.Get())) { Kit.bValid = false; continue; }
                One.Finish(Kit, Noise, Paint, Trim, Glow.Get());
                --Budget;
            }
            One.Update(Wet, Dark, Sky, Signals, World.GetDeltaSeconds());
        }
    }
};
}
