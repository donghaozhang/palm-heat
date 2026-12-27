#include "PalmBlastFx.h"
#include "PalmCrashFx.h"
#include "PalmMap.h"
#include "PalmMapBeachLook.h"
#include "PalmPuffs.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Particles/WorldPSCPool.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/EngineVersionComparison.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "NiagaraComponent.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraRendererProperties.h"
#include "NiagaraScript.h"
#include "NiagaraSystem.h"
#include "Distributions/DistributionFloat.h"
#include "Distributions/DistributionVector.h"
#include "Particles/Lifetime/ParticleModuleLifetime.h"
#include "Particles/Light/ParticleModuleLight.h"
#include "Particles/Parameter/ParticleModuleParameterDynamic.h"
#include "Particles/ParticleEmitter.h"
#include "Particles/ParticleLODLevel.h"
#include "Particles/ParticleModule.h"
#include "Particles/ParticleModuleRequired.h"
#include "Particles/ParticleSystem.h"
#include "Particles/ParticleSystemComponent.h"
#include "Particles/Size/ParticleModuleSize.h"
#include "Particles/Spawn/ParticleModuleSpawn.h"
#include "Particles/TypeData/ParticleModuleTypeDataBase.h"
#include "UObject/Package.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"

// 5.9 moved Cascade into a plugin and its emitter calls with it; UGameplayStatics only forwards them until they are removed.
#if UE_VERSION_OLDER_THAN(5, 9, 0)
using FPalmEmitters = UGameplayStatics;
#else
#include "CascadeFunctionLibrary.h"
using FPalmEmitters = UCascadeFunctionLibrary;
#endif

#ifndef PALM_BLASTFX_TESTS
#define PALM_BLASTFX_TESTS 0
#endif

namespace
{
TAutoConsoleVariable<int32> CVarPalmBlastFx(TEXT("palm.BlastFx"), 1,
    TEXT("1: the launcher's shot, the rocket's flight and the burst of a rocket or grenade are shown (the effects pack's Cascade systems, lights). ")
    TEXT("0: today's build, nothing drawn, nothing loaded. Start switch -PalmBlastFx=0|1."));

const TCHAR* const VfxFolder = TEXT("/Game/ConcreteCity/VFX");
const TCHAR* const Pack2Folder = TEXT("/Game/Realistic_Starter_VFX_Pack_Vol2");
const TCHAR* const OwnFolder = TEXT("/Game/PalmHeat/BlastFx");
const FName NameRocketBurst(TEXT("RocketBurst")), NameGrenadeBurst(TEXT("GrenadeBurst")), NameShot(TEXT("Shot")),
    NameBackBlast(TEXT("BackBlast")), NameExhaust(TEXT("Exhaust")), NameTrail(TEXT("Trail")), NameFlight(TEXT("Flight"));
const FName NamePhFire(TEXT("PhFire")), NamePhPlace(TEXT("PhPlace")), NamePhShow(TEXT("PhShow")), NameEmissive(TEXT("Emissive"));
enum { KindShot = 0, KindFlight = 1, KindBurst = 2, KindWarm = 3, KindBack = 4, KindNear = 5 };

int32 KindOfEffect(FName Effect)
{
    if (Effect == NameShot) return KindShot;
    if (Effect == NameBackBlast) return KindBack;
    if (Effect == NameExhaust || Effect == NameTrail || Effect == NameFlight) return KindFlight;
    return KindBurst;
}

UPalmBlastFx* Stage(const UObject* WorldContext)
{
    UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    return World ? World->GetSubsystem<UPalmBlastFx>() : nullptr;
}

float Gain3(float DayValue, float SunsetValue, float NightValue, float DayShare)
{
    const float SunsetShare = .735f;
    const bool bUpper = DayShare > SunsetShare;
    const float A = bUpper ? SunsetValue : NightValue, B = bUpper ? DayValue : SunsetValue;
    const float T = FMath::Clamp(bUpper ? (DayShare - SunsetShare) / (1.f - SunsetShare) : DayShare / SunsetShare, 0.f, 1.f);
    return A > 0.f && B > 0.f ? A * FMath::Pow(B / A, T) : FMath::Lerp(A, B, T);
}

#if PALM_BLASTFX_TESTS
FString PropText(const UStruct* Type, const void* Container, const TCHAR* Name)
{
    FString Out;
    if (const FProperty* P = Type ? Type->FindPropertyByName(Name) : nullptr)
        P->ExportTextItem_InContainer(Out, Container, nullptr, nullptr, PPF_None);
    else Out = TEXT("-");
    return Out;
}

FString StoreText(const FNiagaraParameterStore& Store, const FString& Lead)
{
    FString Out;
    for (const FNiagaraVariableWithOffset& V : Store.ReadParameterVariables())
    {
        const int32 Size = V.GetSizeInBytes();
        const uint8* Data = Store.GetParameterData(V);
        const FString Type = V.GetType().GetName();
        FString Value;
        if (Data && Size > 0 && Size <= 64 && Size % 4 == 0)
        {
            const bool bWhole = Type.Contains(TEXT("int")) || Type.Contains(TEXT("bool")) || Type.Contains(TEXT("Enum")) || Type.StartsWith(TEXT("E"));
            for (int32 I = 0; I < Size / 4; ++I)
            {
                if (bWhole) { int32 N; FMemory::Memcpy(&N, Data + I * 4, 4); Value += FString::Printf(TEXT("%s%d"), I ? TEXT(",") : TEXT(""), N); }
                else { float F; FMemory::Memcpy(&F, Data + I * 4, 4); Value += FString::Printf(TEXT("%s%g"), I ? TEXT(",") : TEXT(""), F); }
            }
        }
        else Value = FString::Printf(TEXT("<%d bytes>"), Size);
        Out += FString::Printf(TEXT("%s %s : %s = %s\n"), *Lead, *V.GetName().ToString(), *Type, *Value);
    }
    return Out;
}

FString MaterialText(const UMaterialInterface* Material, const FString& Lead)
{
    if (!Material) return Lead + TEXT(" material=none\n");
    FString Out = FString::Printf(TEXT("%s material=%s class=%s blend=%d two_sided=%d"), *Lead, *Material->GetPathName(),
        *Material->GetClass()->GetName(), int32(Material->GetBlendMode()), Material->IsTwoSided() ? 1 : 0);
    if (const UMaterial* Base = Material->GetMaterial())
    {
        Out += FString::Printf(TEXT(" shading=%d lighting_mode=%s"), int32(Material->GetShadingModels().GetFirstShadingModel()),
            *PropText(Base->GetClass(), Base, TEXT("TranslucencyLightingMode")));
#if WITH_EDITORONLY_DATA
        if (const UMaterialEditorOnlyData* Data = Base->GetEditorOnlyData())
            Out += FString::Printf(TEXT(" inputs=%s%s%s%s"), Data->EmissiveColor.IsConnected() ? TEXT("E") : TEXT(""), Data->BaseColor.IsConnected() ? TEXT("B") : TEXT(""),
                Data->Opacity.IsConnected() ? TEXT("O") : TEXT(""), Data->Refraction.IsConnected() ? TEXT("R") : TEXT(""));
#endif
    }
    for (const UMaterialInterface* M = Material; M; )
    {
        const UMaterialInstance* Instance = Cast<UMaterialInstance>(M);
        M = Instance ? Instance->Parent.Get() : nullptr;
        if (M) Out += TEXT(" parent=") + M->GetPathName();
    }
    Out += TEXT("\n");
    TArray<FMaterialParameterInfo> Infos;
    TArray<FGuid> Ids;
    Material->GetAllScalarParameterInfo(Infos, Ids);
    for (const FMaterialParameterInfo& Info : Infos)
    {
        float Value = 0.f;
        Material->GetScalarParameterValue(Info, Value);
        Out += FString::Printf(TEXT("%s   scalar %s = %g\n"), *Lead, *Info.Name.ToString(), Value);
    }
    Infos.Reset(); Ids.Reset();
    Material->GetAllVectorParameterInfo(Infos, Ids);
    for (const FMaterialParameterInfo& Info : Infos)
    {
        FLinearColor Value(ForceInitToZero);
        Material->GetVectorParameterValue(Info, Value);
        Out += FString::Printf(TEXT("%s   vector %s = %s\n"), *Lead, *Info.Name.ToString(), *Value.ToString());
    }
    Infos.Reset(); Ids.Reset();
    Material->GetAllTextureParameterInfo(Infos, Ids);
    for (const FMaterialParameterInfo& Info : Infos)
    {
        UTexture* Value = nullptr;
        Material->GetTextureParameterValue(Info, Value);
        Out += FString::Printf(TEXT("%s   texture %s = %s\n"), *Lead, *Info.Name.ToString(), *GetPathNameSafe(Value));
    }
    return Out;
}
#endif
}

bool UPalmBlastFx::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPalmBlastFx::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmBlastFx, STATGROUP_Tickables); }

void UPalmBlastFx::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    int32 Switch = 0;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmBlastFx="), Switch)) CVarPalmBlastFx->Set(Switch != 0 ? 1 : 0, ECVF_SetByCommandline);
    bBegun = true;
    if (CVarPalmBlastFx.GetValueOnGameThread() != 0) Load();
    else UE_LOG(LogTemp, Display, TEXT("PALM_BLASTFX state=off reason=variable"));
}

void UPalmBlastFx::Load()
{
    if (bLoaded) return;
    bLoaded = true;
    const double Began = FPlatformTime::Seconds();
    const UPalmBlastFxSettings* Settings = GetDefault<UPalmBlastFxSettings>();
    Missing = 0;
    for (const FPalmBlastFxPiece& Piece : Settings->Pieces)
    {
        if (Piece.System.IsEmpty() || Systems.Contains(Piece.System) || Cascades.Contains(Piece.System)) continue;
        const FString Package = FPackageName::ObjectPathToPackageName(Piece.System);
        UObject* Found = FPackageName::DoesPackageExist(Package) ? LoadObject<UObject>(nullptr, *Piece.System) : nullptr;
        if (UParticleSystem* Pack = Cast<UParticleSystem>(Found)) { Cascades.Add(Piece.System, Pack); continue; }
        UNiagaraSystem* Loaded = Cast<UNiagaraSystem>(Found);
        if (!Loaded) { ++Missing; UE_LOG(LogTemp, Display, TEXT("PALM_BLASTFX missing system=%s"), *Piece.System); }
#if WITH_EDITOR
        else Loaded->WaitForCompilationComplete(false, false);
#endif
        Systems.Add(Piece.System, Loaded);
    }
    Have = Cascades.Num();
    for (const auto& Pair : Systems) Have += Pair.Value ? 1 : 0;

    int32 Worn0 = 0, Plain = 0;
    if (Cascades.Num() && FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Settings->Collection)))
        Gains = LoadObject<UMaterialParameterCollection>(nullptr, *Settings->Collection);
    for (const auto& Pair : Cascades)
    {
        const UParticleSystem* Pack = Pair.Value;
        TArray<UMaterialInterface*>& Row = Worn.Add(Pack);
        Row.SetNumZeroed(Pack->Emitters.Num());

        TArray<int32>& LitRow = LitOf.Add(Pack);
        int32 DonorIndex = INDEX_NONE;
        for (int32 I = 0; I < Pack->Emitters.Num(); ++I)
        {
            const UParticleEmitter* Emitter = Pack->Emitters[I];
            const UParticleLODLevel* Level = Emitter && Emitter->LODLevels.Num() ? Emitter->LODLevels[0].Get() : nullptr;
            if (!Level) continue;
            bool bLight = false, bDynamic = false;
            for (const UParticleModule* Module : Level->Modules)
            {
                bLight |= Module && Module->IsA<UParticleModuleLight>();
                bDynamic |= Module && Module->IsA<UParticleModuleParameterDynamic>();
            }
            if (bLight) LitRow.Add(I);
            else if (DonorIndex == INDEX_NONE && !bDynamic && !Level->TypeDataModule && Level->bEnabled) DonorIndex = I;
        }
        Donor.Add(Pack, DonorIndex);
        for (int32 I = 0; I < Pack->Emitters.Num(); ++I)
        {
            const UParticleEmitter* Emitter = Pack->Emitters[I];
            const UParticleLODLevel* Level = Emitter && Emitter->LODLevels.Num() ? Emitter->LODLevels[0].Get() : nullptr;
            UMaterialInterface* Original = Level && Level->RequiredModule ? Level->RequiredModule->Material.Get() : nullptr;
            if (!Original) continue;
            if (Original->IsA<UMaterialInstance>())
            {
                float Own = 0.f;
                if (!Original->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Emissive")), Own)) { ++Plain; continue; }
                TObjectPtr<UMaterialInstanceDynamic>& Copy = EmissiveCopies.FindOrAdd(Original->GetPathName());
                if (!Copy) Copy = UMaterialInstanceDynamic::Create(Original, GetTransientPackage());
                Row[I] = Copy;
                ++Worn0;
                continue;
            }
            const FString Short = FPackageName::GetShortName(Original->GetOutermost()->GetName());
            const FString Path = FString::Printf(TEXT("%s/%s_PH.%s_PH"), *Settings->CopyFolder, *Short, *Short);
            if (!Assets.Contains(Path))
                Assets.Add(Path, FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Path)) ? LoadObject<UMaterialInterface>(nullptr, *Path) : nullptr);
            Row[I] = Cast<UMaterialInterface>(Assets.FindRef(Path));
            if (Row[I]) ++Worn0; else ++Plain;
        }
    }

    int32 Pictures = 0;
    {
        TSet<const UTexture*> Kept;
        for (const auto& Pair : Cascades)
        {
            const UParticleSystem* Pack = Pair.Value;
            const TArray<UMaterialInterface*>* Row = Worn.Find(Pack);
            for (int32 I = 0; I < Pack->Emitters.Num(); ++I)
            {
                const UParticleEmitter* Emitter = Pack->Emitters[I];
                const UParticleLODLevel* Level = Emitter && Emitter->LODLevels.Num() ? Emitter->LODLevels[0].Get() : nullptr;
                const UMaterialInterface* Material = Row && Row->IsValidIndex(I) && (*Row)[I] ? (*Row)[I] : (Level && Level->RequiredModule ? Level->RequiredModule->Material.Get() : nullptr);
                if (!Material) continue;
                TArray<UTexture*> Used;
                Material->GetUsedTextures(Used);
                for (UTexture* Picture : Used)
                {
                    if (!Picture || Kept.Contains(Picture)) continue;
                    Kept.Add(Picture);
                    KeptPictures.Emplace(Picture, bool(Picture->bForceMiplevelsToBeResident));
                    Picture->bForceMiplevelsToBeResident = true;
                    ++Pictures;
                }
            }
        }
    }
    for (const FPalmBlastFxGlint& Glint : Settings->Glints)
        for (const FString* Path : {&Glint.Mesh, &Glint.Material})
        {
            if (Path->IsEmpty() || Assets.Contains(*Path)) continue;
            UObject* Loaded = FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(*Path)) ? LoadObject<UObject>(nullptr, **Path) : nullptr;
            if (!Loaded) { ++Missing; UE_LOG(LogTemp, Display, TEXT("PALM_BLASTFX missing asset=%s"), **Path); }
            Assets.Add(*Path, Loaded);
        }

    int32 Copies = 0;
    for (const auto& Pair : Systems)
    {
        if (!Pair.Value) continue;
        for (const FNiagaraEmitterHandle& Handle : Pair.Value->GetEmitterHandles())
        {
            const FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData();
            if (!Data) continue;
            for (UNiagaraRendererProperties* Renderer : Data->GetRenderers())
            {
                FObjectProperty* Slot = Renderer ? CastField<FObjectProperty>(Renderer->GetClass()->FindPropertyByName(TEXT("Material"))) : nullptr;
                UMaterialInterface* Original = Slot ? Cast<UMaterialInterface>(Slot->GetObjectPropertyValue_InContainer(Renderer)) : nullptr;
                if (!Original || Original->IsA<UMaterialInstanceDynamic>()) continue;
                for (const FPalmBlastFxGlow& Glow : Settings->Glows)
                {
                    if (Glow.Material != Original->GetPathName()) continue;
                    TObjectPtr<UMaterialInstanceDynamic>& Copy = GlowCopies.FindOrAdd(Glow.Material);
                    if (!Copy) { Copy = UMaterialInstanceDynamic::Create(Original, GetTransientPackage()); ++Copies; }
                    PutBack.Add({Renderer, Slot, Original});
                    Slot->SetObjectPropertyValue_InContainer(Renderer, Copy);
                    break;
                }
            }
        }
    }
    DayApplied = -1.f;
    MeasureDay();
    int32 LitCount = 0;
    for (const auto& Pair : LitOf) LitCount += Pair.Value.Num();
    UE_LOG(LogTemp, Display, TEXT("PALM_BLASTFX state=%s systems=%d cascade=%d missing=%d pieces=%d lights=%d glints=%d glow_copies=%d emitters_in_copies=%d emitters_plain=%d emitters_with_light=%d pictures_kept=%d collection=%d fire_gain=%.3f smoke_glow=%.3f day=%.3f load_ms=%.1f name=%s"),
        Have > 0 ? TEXT("on") : TEXT("off reason=no_content"), Have, Cascades.Num(), Missing, Settings->Pieces.Num(), Settings->Lights.Num(), Settings->Glints.Num(), Copies, Worn0, Plain, LitCount, Pictures,
        Gains ? 1 : 0, FireNow, SmokeNow, Day, (FPlatformTime::Seconds() - Began) * 1000., Settings->StateName.IsEmpty() ? TEXT("unnamed") : *Settings->StateName);
}

void UPalmBlastFx::MeasureDay()
{
    UWorld* World = GetWorld();
    if (!World) return;
    const float MapDay = UPalmMapStage::EffectsDay(World);
    if (MapDay < 0.f && !Sun.IsValid())
        for (TActorIterator<ADirectionalLight> It(World); It; ++It)
            if (It->ActorHasTag(TEXT("PalmFinish"))) { Sun = Cast<UDirectionalLightComponent>(It->GetLightComponent()); break; }

    const float Lux = Sun.IsValid() ? FMath::Max(Sun->Intensity, .01f) : 42000.f;
    Day = FMath::Clamp(FMath::Loge(Lux / 2.5f) / FMath::Loge(42000.f / 2.5f), 0.f, 1.f);

    if (MapDay >= 0.f) Day = FMath::Clamp(MapDay, 0.f, 1.f);
    const bool bMapSun = MapDay >= 0.f && FPalmBeachLook::IsReferenceDay(World);
    if (FMath::IsNearlyEqual(Day, DayApplied, .002f) && bMapSun == bMapSunApplied) return;
    DayApplied = Day;
    bMapSunApplied = bMapSun;
    const UPalmBlastFxSettings* Settings = GetDefault<UPalmBlastFxSettings>();
    FireNow = TestFire >= 0.f ? TestFire : Gain3(Settings->FireGainDay, Settings->FireGainSunset, Settings->FireGainNight, Day);
    SmokeNow = TestSmoke >= 0.f ? TestSmoke : Gain3(Settings->SmokeGlowDay, Settings->SmokeGlowSunset, Settings->SmokeGlowNight, Day);
    const float SmokeShare = bMapSun && Settings->SmokeMapDay > 0.f ? Settings->SmokeMapDay : Gain3(1.f, FMath::Max(Settings->SmokeDusk, .01f), FMath::Max(Settings->SmokeDark, .01f), Day);
    if (Gains)
    {
        UKismetMaterialLibrary::SetScalarParameterValue(World, Gains, TEXT("FireGain"), FireNow);
        UKismetMaterialLibrary::SetScalarParameterValue(World, Gains, TEXT("SmokeGlow"), SmokeNow);
        UKismetMaterialLibrary::SetScalarParameterValue(World, Gains, TEXT("SmokeLo"), Settings->SmokeLo * SmokeShare);
        UKismetMaterialLibrary::SetScalarParameterValue(World, Gains, TEXT("SmokeHi"), Settings->SmokeHi * SmokeShare);
        UKismetMaterialLibrary::SetScalarParameterValue(World, Gains, TEXT("SmokeG"), Settings->SmokeGreen);
        UKismetMaterialLibrary::SetScalarParameterValue(World, Gains, TEXT("SmokeB"), Settings->SmokeBlue);
    }

    const FVector* Fire[3] = {&Settings->ShotFire, &Settings->FlightFire, &Settings->BurstFire};
    const FVector* Smoke[3] = {&Settings->ShotSmoke, &Settings->FlightSmoke, &Settings->BurstSmoke};
    const float Show[3] = {Settings->ShotShow, Settings->FlightShow, Settings->BurstShow};
    for (int32 K = 0; K < 3; ++K)
    {
        KindFire[K] = Gain3(float(Fire[K]->X), float(Fire[K]->Y), float(Fire[K]->Z), Day);
        KindSmoke[K] = Gain3(float(Smoke[K]->X), float(Smoke[K]->Y), float(Smoke[K]->Z), Day);
        KindShow[K] = Show[K];
    }
    KindFire[KindWarm] = KindSmoke[KindWarm] = KindShow[KindWarm] = 0.f;
    KindFire[KindBack] = KindFire[KindShot];
    KindSmoke[KindBack] = KindSmoke[KindShot];
    KindShow[KindBack] = Settings->BackShow;

    KindFire[KindNear] = KindFire[KindBurst] * Gain3(float(Settings->NearFire.X), float(Settings->NearFire.Y), float(Settings->NearFire.Z), Day);
    KindSmoke[KindNear] = KindSmoke[KindBurst];
    KindShow[KindNear] = KindShow[KindBurst];
    for (int32 I = 0; I < KindCopies.Num(); ++I) ApplyKind(I);
    for (const auto& Pair : EmissiveCopies)
    {
        UMaterialInstanceDynamic* Copy = Pair.Value;
        if (!Copy || !Copy->Parent) continue;
        float Own = 1.f;
        Copy->Parent->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Emissive")), Own);
        Copy->SetScalarParameterValue(TEXT("Emissive"), Own * FireNow * Settings->SparkGain);
    }
    for (const FPalmBlastFxGlow& Glow : Settings->Glows)
    {
        UMaterialInstanceDynamic* Copy = GlowCopies.FindRef(Glow.Material);
        if (!Copy || !Copy->Parent) continue;
        float Own = 1.f;
        Copy->Parent->GetScalarParameterValue(FMaterialParameterInfo(Glow.Parameter), Own);
        Copy->SetScalarParameterValue(Glow.Parameter, Own * Candelas(Glow.Day, Glow.Night, Day));
    }
}

void UPalmBlastFx::WarmUp()
{

    UWorld* World = GetWorld();
    if (!World || Have <= 0) { Warmed = 2; return; }
    const APlayerCameraManager* Camera = World ? UGameplayStatics::GetPlayerCameraManager(World, 0) : nullptr;
    if (!Camera) return;

    ++Warmed;
    const FRotator Look = Camera->GetCameraRotation();
    const FRotationMatrix View(Look);
    const FVector Far = Camera->GetCameraLocation() + View.GetUnitAxis(EAxis::X) * 200.f + View.GetUnitAxis(EAxis::Z) * 58.f
        + View.GetUnitAxis(EAxis::Y) * (Warmed == 1 ? 0.f : 45.f);
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    int32 Made = 0;
    if (auto* Warm = World->SpawnActor<APalmBlastFxActor>(Far, FRotator::ZeroRotator, Params)) Made = Warm->BeginWarm(2.5f);
    UE_LOG(LogTemp, Display, TEXT("PALM_BLASTFX warm pieces=%d at=(%.0f,%.0f,%.0f) game_s=%.2f"), Made, Far.X, Far.Y, Far.Z, World->GetTimeSeconds());
}

void UPalmBlastFx::ApplyKind(int32 Index)
{
    UMaterialInstanceDynamic* Copy = KindCopies.IsValidIndex(Index) ? KindCopies[Index].Get() : nullptr;
    if (!Copy || !KindOf.IsValidIndex(Index)) return;
    const FDressed& What = KindOf[Index];
    if (What.bSpark) { Copy->SetScalarParameterValue(NameEmissive, 0.f); return; }
    const UPalmBlastFxSettings* Settings = GetDefault<UPalmBlastFxSettings>();
    const float Place = FMath::Lerp(FMath::Clamp(Settings->ShadeShare, 0.f, 1.f), 1.f, FMath::Clamp(What.Level, 0, 4) / 4.f);
    Copy->SetScalarParameterValue(NamePhFire, KindFire[What.Kind]);
    Copy->SetScalarParameterValue(NamePhPlace, KindSmoke[What.Kind] * Place);
    Copy->SetScalarParameterValue(NamePhShow, KindShow[What.Kind]);
}

UMaterialInterface* UPalmBlastFx::Dress(UMaterialInterface* Base, int32 Kind, int32 Level)
{
    if (!Base) return nullptr;
    Kind = FMath::Clamp(Kind, 0, 5);
    Level = FMath::Clamp(Level, 0, 4);

    UMaterialInstanceDynamic* Spark = Cast<UMaterialInstanceDynamic>(Base);
    if (Spark && Kind != KindWarm) return Base;
    if (Spark || Kind == KindWarm) Level = 4;
    const FString Key = FString::Printf(TEXT("%s|%d|%d"), *Base->GetPathName(), Kind, Level);
    if (const int32* Found = KindIndex.Find(Key)) return KindCopies[*Found].Get();
    UMaterialInterface* Parent = Spark ? Spark->Parent.Get() : Base;
    UMaterialInstanceDynamic* Copy = Parent ? UMaterialInstanceDynamic::Create(Parent, GetTransientPackage()) : nullptr;
    if (!Copy) return Base;
    const int32 Index = KindCopies.Add(Copy);
    FDressed What;
    What.Kind = Kind;
    What.Level = Level;
    What.bSpark = Spark != nullptr;
    KindOf.Add(What);
    KindIndex.Add(Key, Index);
    ApplyKind(Index);
    return Copy;
}

int32 UPalmBlastFx::PlaceLevel(const FVector& At)
{

    const UPalmBlastFxSettings* Settings = GetDefault<UPalmBlastFxSettings>();
    UWorld* World = GetWorld();
    LastLevel = 4;
    if (!World || !Sun.IsValid() || Day < .9f || Settings->ShadeShare >= 1.f) return LastLevel;
    const FVector ToSun = -Sun->GetDirection();
    if (ToSun.Z < .05f) return LastLevel;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmBlastFxPlace), false);
    if (const APlayerController* Player = World->GetFirstPlayerController())
        if (const APawn* Pawn = Player->GetPawn()) Query.AddIgnoredActor(Pawn);
    const FVector Offsets[5] = {FVector(0, 0, 80), FVector(200, 0, 120), FVector(-200, 0, 120), FVector(0, 200, 120), FVector(0, -200, 120)};
    int32 Free = 0;
    for (const FVector& Offset : Offsets)
    {
        FHitResult Hit;
        const FVector From = At + Offset;
        if (!World->LineTraceSingleByChannel(Hit, From, From + ToSun * 30000.f, ECC_Visibility, Query)) ++Free;
    }
    LastLevel = FMath::Clamp(FMath::RoundToInt(Free * 4.f / 5.f), 0, 4);
    return LastLevel;
}

void UPalmBlastFx::Deinitialize()
{

    for (const FPutBack& Row : PutBack)
    {
        UObject* Renderer = Row.Renderer.Get();
        UMaterialInterface* Original = Row.Original.Get();
        if (Renderer && Original && Row.Slot) Row.Slot->SetObjectPropertyValue_InContainer(Renderer, Original);
    }
    PutBack.Reset();
    for (const TPair<TWeakObjectPtr<UTexture>, bool>& Pair : KeptPictures)
        if (UTexture* Picture = Pair.Key.Get()) Picture->bForceMiplevelsToBeResident = Pair.Value;
    KeptPictures.Reset();
    Worn.Reset();
    LitOf.Reset();
    Donor.Reset();
    KindIndex.Reset();
    KindOf.Reset();
    KindCopies.Reset();
    EmissiveCopies.Reset();
    GlowCopies.Reset();
    Assets.Reset();
    Cascades.Reset();
    Systems.Reset();
    Gains = nullptr;
    bLoaded = false;
    bBegun = false;
    Have = 0;
    Super::Deinitialize();
}

float UPalmBlastFx::Candelas(float DayPeak, float NightPeak, float DayShare)
{
    if (DayPeak <= 0.f || NightPeak <= 0.f) return FMath::Lerp(NightPeak, DayPeak, DayShare);
    return NightPeak * FMath::Pow(DayPeak / NightPeak, DayShare);
}

float UPalmBlastFx::LightPeak(const FPalmBlastFxLight& Row, float DayShare)
{

    const float SunsetShare = .735f;
    if (Row.Sunset <= 0.f) return Candelas(Row.Day, Row.Night, DayShare);
    return DayShare <= SunsetShare ? FMath::Lerp(Row.Night, Row.Sunset, DayShare / SunsetShare)
        : FMath::Lerp(Row.Sunset, Row.Day, (DayShare - SunsetShare) / (1.f - SunsetShare));
}

void UPalmBlastFx::Tick(float DeltaTime)
{
    if (!bBegun) return;
    if (!bLoaded) { if (CVarPalmBlastFx.GetValueOnGameThread() != 0) Load(); return; }
    MeasureDay();
    if (Warmed < 2 && CVarPalmBlastFx.GetValueOnGameThread() != 0 && GetWorld() && GetWorld()->GetTimeSeconds() > (Warmed == 0 ? 3.f : 8.f)) WarmUp();
}

bool UPalmBlastFx::Enabled(const UObject* WorldContext)
{
    if (CVarPalmBlastFx.GetValueOnGameThread() == 0) return false;
    const UPalmBlastFx* Self = Stage(WorldContext);
    return Self && Self->bLoaded && Self->Have > 0;
}

UNiagaraSystem* UPalmBlastFx::System(const FString& Path) const { return Systems.FindRef(Path); }
UParticleSystem* UPalmBlastFx::Cascade(const FString& Path) const { return Cascades.FindRef(Path); }

void UPalmBlastFx::TestGain(UObject* WorldContext, float Fire, float Smoke)
{
#if PALM_BLASTFX_TESTS
    UPalmBlastFx* Self = Stage(WorldContext);
    if (!Self) return;
    Self->TestFire = Fire;
    Self->TestSmoke = Smoke;
    Self->DayApplied = -1.f;
    Self->MeasureDay();
#endif
}

void UPalmBlastFx::Launched(AActor* Projectile, AActor* Hero, const FVector& Location, const FVector& Direction, bool bLob)
{
    if (!Projectile || !Enabled(Projectile)) return;
    UPalmBlastFx* Self = Stage(Projectile);
    UWorld* World = Projectile->GetWorld();
    const UPalmBlastFxSettings* Settings = GetDefault<UPalmBlastFxSettings>();
    const FVector Dir = Direction.GetSafeNormal();
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    if (bLob) return;

    FVector Front = Location, Back = Location - Dir * 110.f, Axis = Dir;
    float Along = 1.f;
    bool bTube = false;
    if (Hero)
    {
        TInlineComponentArray<UStaticMeshComponent*> Meshes(Hero);
        for (const UStaticMeshComponent* Mesh : Meshes)
        {
            const UStaticMesh* Asset = Mesh ? Mesh->GetStaticMesh().Get() : nullptr;
            if (!Asset || !Asset->GetName().EndsWith(TEXT("_rpg")) || !Mesh->IsVisible()) continue;
            const FBoxSphereBounds Local = Asset->GetBounds();
            const FTransform& T = Mesh->GetComponentTransform();
            const FVector Extent = Local.BoxExtent * T.GetScale3D().GetAbs();
            const int32 Long = Extent.X >= Extent.Y && Extent.X >= Extent.Z ? 0 : Extent.Y >= Extent.Z ? 1 : 2;
            FVector Unit = FVector::ZeroVector;
            Unit[Long] = 1.f;
            FVector WorldAxis = T.TransformVectorNoScale(Unit).GetSafeNormal();
            if ((WorldAxis | Dir) < 0.f) WorldAxis = -WorldAxis;
            const FVector Centre = T.TransformPosition(Local.Origin);
            Along = WorldAxis | Dir;

            Front = Centre + WorldAxis * Extent[Long];
            Back = Centre - WorldAxis * Extent[Long];
            Axis = Along > .5f ? WorldAxis : Dir;
            bTube = true;
            break;
        }
    }
    ++Self->Shots;
    if (auto* Shot = World->SpawnActor<APalmBlastFxActor>(Front, Dir.Rotation(), Params))
        Shot->Begin(NameShot, {NameShot}, Settings->ShotLife, nullptr, Dir);
    if (auto* Blast = World->SpawnActor<APalmBlastFxActor>(Back, (-Axis).Rotation(), Params))
        Blast->Begin(NameBackBlast, {NameBackBlast}, Settings->ShotLife, nullptr, -Axis);
    ++Self->Flights;
    if (auto* Flight = World->SpawnActor<APalmBlastFxActor>(Projectile->GetActorLocation(), (-Dir).Rotation(), Params))
        Flight->Begin(NameFlight, {NameExhaust, NameTrail, NameFlight}, 3.2f + Settings->TrailLinger, Projectile, -Dir);
    UE_LOG(LogTemp, Display, TEXT("PALM_BLASTFX shot tube=%d front=(%.0f,%.0f,%.0f) back=(%.0f,%.0f,%.0f) launch=(%.0f,%.0f,%.0f) tube_along_shot=%.2f day=%.3f"),
        bTube ? 1 : 0, Front.X, Front.Y, Front.Z, Back.X, Back.Y, Back.Z, Location.X, Location.Y, Location.Z, Along, Self->Day);
}

void UPalmBlastFx::Burst(AActor* Projectile, bool bLob)
{
    if (!Projectile || !Enabled(Projectile)) return;
    UPalmBlastFx* Self = Stage(Projectile);
    UWorld* World = Projectile->GetWorld();
    const UPalmBlastFxSettings* Settings = GetDefault<UPalmBlastFxSettings>();
    const FVector At = Projectile->GetActorLocation();

    FVector Foot = At;
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmBlastFxFloor), false, Projectile);
    const bool bGround = World->LineTraceSingleByObjectType(Hit, At + FVector(0, 0, 30), At - FVector(0, 0, 300),
        FCollisionObjectQueryParams(ECC_WorldStatic), Query);
    if (bGround) Foot.Z = Hit.ImpactPoint.Z;
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ++Self->Bursts;
    for (TActorIterator<APalmBlastFxActor> It(World); It; ++It) It->RocketEnded(Projectile, At);
    const FName Name = bLob ? NameGrenadeBurst : NameRocketBurst;
    const FVector Shown = bLob ? At : At - Projectile->GetActorForwardVector() * Settings->BurstBack;

    const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(World, 0);
    const float CameraAway = Camera ? float(FVector::Dist(Camera->GetCameraLocation(), Shown)) : -1.f;
    const bool bNear = Settings->NearDist > 0.f && CameraAway >= 0.f && CameraAway < Settings->NearDist;
    if (auto* Fx = World->SpawnActor<APalmBlastFxActor>(Shown, FRotator::ZeroRotator, Params))
    {
        if (!bLob)
        {
            Fx->LightBack = -Projectile->GetActorForwardVector().GetSafeNormal();
            Fx->LightBackMax = FMath::Max(CameraAway, 0.f) * FMath::Clamp(Settings->BackShare, 0.f, 1.f);
        }
        Fx->bNearCamera = bNear;
        Fx->CameraAway = CameraAway;
        Fx->Begin(Name, {Name}, Settings->BurstLife, nullptr, FVector::ForwardVector, bGround ? float(Shown.Z - Foot.Z) : -1.f);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_BLASTFX burst kind=%s at=(%.0f,%.0f,%.0f) ground=%d ground_z=%.0f day=%.3f place=%d near=%d camera_m=%.1f"),
        bLob ? TEXT("grenade") : TEXT("rocket"), At.X, At.Y, At.Z, bGround ? 1 : 0, Foot.Z, Self->Day, Self->LastLevel, bNear ? 1 : 0, CameraAway / 100.f);
}

FString UPalmBlastFx::Status(UObject* WorldContext)
{
    UPalmBlastFx* Self = Stage(WorldContext);
    if (!Self) return TEXT("enabled=0 loaded=0");
    UWorld* World = Self->GetWorld();
    int32 Actors = 0, Niagara = 0, Lights = 0, Vfx = 0, Pack2 = 0, Own = 0, Cascade = 0;
    for (TActorIterator<APalmBlastFxActor> It(World); It; ++It)
    {
        ++Actors;
        TInlineComponentArray<UPointLightComponent*> Found(*It);
        Lights += Found.Num();
    }
    for (TObjectIterator<UNiagaraComponent> It; It; ++It)
        if (It->GetWorld() == World && IsValid(*It) && It->IsRegistered()) ++Niagara;
    for (TObjectIterator<UParticleSystemComponent> It; It; ++It)
        if (It->GetWorld() == World && IsValid(*It) && It->IsRegistered()) ++Cascade;
    for (TObjectIterator<UPackage> It; It; ++It)
    {
        const FString Name = It->GetName();
        if (Name.StartsWith(VfxFolder)) ++Vfx;
        else if (Name.StartsWith(Pack2Folder)) ++Pack2;
        else if (Name.StartsWith(OwnFolder)) ++Own;
    }
    return FString::Printf(TEXT("enabled=%d loaded=%d systems=%d missing=%d actors=%d niagara=%d cascade=%d lights=%d shots=%d flights=%d bursts=%d trail_instances=%d vfx_objects=%d pack2_objects=%d own_objects=%d fire_gain=%.3f smoke_glow=%.3f day=%.3f worn=%d place=%d"),
        CVarPalmBlastFx.GetValueOnGameThread() != 0 ? 1 : 0, Self->bLoaded ? 1 : 0, Self->Have, Self->Missing, Actors, Niagara, Cascade, Lights,
        Self->Shots, Self->Flights, Self->Bursts, Self->TrailInstances, Vfx, Pack2, Own, Self->FireNow, Self->SmokeNow, Self->Day, Self->KindCopies.Num(), Self->LastLevel);
}

void UPalmBlastFx::TestView(UObject* WorldContext, FVector Location, FRotator Rotation, float Fov)
{
#if PALM_BLASTFX_TESTS
    UPalmBlastFx* Self = Stage(WorldContext);
    UWorld* World = Self ? Self->GetWorld() : nullptr;
    APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    if (!Player) return;
    if (Fov <= 0.f)
    {
        Player->SetViewTargetWithBlend(Player->GetPawn(), 0.f);
        if (AActor* Old = Self->TestCamera.Get()) Old->Destroy();
        return;
    }
    ACameraActor* Camera = Cast<ACameraActor>(Self->TestCamera.Get());
    if (!Camera)
    {
        FActorSpawnParameters Params;
        Params.ObjectFlags |= RF_Transient;
        Camera = World->SpawnActor<ACameraActor>(Location, Rotation, Params);
        Self->TestCamera = Camera;
    }
    if (!Camera) return;
    Camera->SetActorLocationAndRotation(Location, Rotation);
    Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
    Camera->GetCameraComponent()->SetFieldOfView(Fov);
    Player->SetViewTargetWithBlend(Camera, 0.f);
#endif
}

int32 UPalmBlastFx::TestGlow(UObject* WorldContext, const FString& MaterialName, FName Parameter, float DayFactor, float NightFactor)
{
#if !PALM_BLASTFX_TESTS
    return 0;
#else
    UPalmBlastFx* Self = Stage(WorldContext);
    if (!Self) return 0;
    int32 Changed = 0;
    for (FPalmBlastFxGlow& Glow : GetMutableDefault<UPalmBlastFxSettings>()->Glows)
        if (Glow.Material.EndsWith(MaterialName) && (Parameter.IsNone() || Glow.Parameter == Parameter)) { Glow.Day = DayFactor; Glow.Night = NightFactor; ++Changed; }
    Self->DayApplied = -1.f;
    Self->MeasureDay();
    return Changed;
#endif
}

FString UPalmBlastFx::Describe(const FString& SystemPath)
{
#if !PALM_BLASTFX_TESTS
    return TEXT("not in this build (PALM_BLASTFX_TESTS 0)");
#else
    UNiagaraSystem* S = LoadObject<UNiagaraSystem>(nullptr, *SystemPath);
    if (!S) return TEXT("missing ") + SystemPath;
    FString Out = FString::Printf(TEXT("system %s fixed_bounds=%s bounds=%s warmup_time=%s warmup_ticks=%s effect_type=%s\n"), *S->GetPathName(),
        *PropText(S->GetClass(), S, TEXT("bFixedBounds")), *PropText(S->GetClass(), S, TEXT("FixedBounds")),
        *PropText(S->GetClass(), S, TEXT("WarmupTime")), *PropText(S->GetClass(), S, TEXT("WarmupTickCount")),
        *PropText(S->GetClass(), S, TEXT("EffectType")));
    TArray<FNiagaraVariable> Users;
    S->GetExposedParameters().GetUserParameters(Users);
    Out += FString::Printf(TEXT("user_parameters=%d\n"), Users.Num());
    for (const FNiagaraVariable& V : Users) Out += FString::Printf(TEXT("user %s : %s\n"), *V.GetName().ToString(), *V.GetType().GetName());
    if (const UNiagaraScript* Script = S->GetSystemSpawnScript()) Out += StoreText(Script->RapidIterationParameters, TEXT("system_spawn"));
    if (const UNiagaraScript* Script = S->GetSystemUpdateScript()) Out += StoreText(Script->RapidIterationParameters, TEXT("system_update"));
    for (const FNiagaraEmitterHandle& Handle : S->GetEmitterHandles())
    {
        const FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData();
        const FString Name = Handle.GetName().ToString();
        if (!Data) { Out += FString::Printf(TEXT("emitter %s enabled=%d no_data\n"), *Name, Handle.GetIsEnabled() ? 1 : 0); continue; }
        const UStruct* Type = FVersionedNiagaraEmitterData::StaticStruct();
        Out += FString::Printf(TEXT("emitter %s enabled=%d sim=%s local_space=%s interpolated_spawn=%s determinism=%s bounds_mode=%s fixed_bounds=%s requires_persistent_ids=%s\n"),
            *Name, Handle.GetIsEnabled() ? 1 : 0, *PropText(Type, Data, TEXT("SimTarget")), *PropText(Type, Data, TEXT("bLocalSpace")),
            *PropText(Type, Data, TEXT("InterpolatedSpawnMode")), *PropText(Type, Data, TEXT("bDeterminism")),
            *PropText(Type, Data, TEXT("CalculateBoundsMode")), *PropText(Type, Data, TEXT("FixedBounds")),
            *PropText(Type, Data, TEXT("bRequiresPersistentIDs")));
        for (const UNiagaraRendererProperties* Renderer : Data->GetRenderers())
        {
            if (!Renderer) continue;
            Out += FString::Printf(TEXT("emitter %s renderer %s enabled=%d\n"), *Name, *Renderer->GetClass()->GetName(), Renderer->GetIsEnabled() ? 1 : 0);
            TArray<UMaterialInterface*> Materials;
            Renderer->GetUsedMaterials(nullptr, Materials);
            for (const UMaterialInterface* Material : Materials) Out += MaterialText(Material, FString::Printf(TEXT("emitter %s"), *Name));
            for (const TCHAR* Field : {TEXT("Alignment"), TEXT("FacingMode"), TEXT("SubImageSize"), TEXT("bSubImageBlend"), TEXT("SortMode"), TEXT("Meshes"),
                    TEXT("RadiusScale"), TEXT("ColorAdd"), TEXT("bUseInverseSquaredFalloff"), TEXT("bAffectsTranslucency"), TEXT("DefaultExponent")})
            {
                const FString Text = PropText(Renderer->GetClass(), Renderer, Field);
                if (Text != TEXT("-")) Out += FString::Printf(TEXT("emitter %s   %s=%s\n"), *Name, Field, *Text.Left(400));
            }
        }
        TArray<UNiagaraScript*> Scripts;
        Data->GetScripts(Scripts, false);
        for (const UNiagaraScript* Script : Scripts)
            if (Script) Out += StoreText(Script->RapidIterationParameters, FString::Printf(TEXT("emitter %s script %s"), *Name, *Script->GetName()));
    }
    return Out;
#endif
}

FString UPalmBlastFx::DescribeCascade(const FString& SystemPath)
{
#if !PALM_BLASTFX_TESTS
    return TEXT("not in this build (PALM_BLASTFX_TESTS 0)");
#else
    UParticleSystem* S = LoadObject<UParticleSystem>(nullptr, *SystemPath);
    if (!S) return TEXT("missing ") + SystemPath;
    FString Out = FString::Printf(TEXT("system %s emitters=%d looping=%d immortal=%d zombie=%d fixed_bounds=%s bounds=%s warmup=%s delay=%s update_mode=%s lod_method=%s lod_distances=%s auto_deactivate=%s seconds_before_inactive=%s max_pool=%s\n"),
        *S->GetPathName(), S->Emitters.Num(), S->IsLooping() ? 1 : 0, S->IsImmortal() ? 1 : 0, S->WillBecomeZombie() ? 1 : 0,
        *PropText(S->GetClass(), S, TEXT("bUseFixedRelativeBoundingBox")), *PropText(S->GetClass(), S, TEXT("FixedRelativeBoundingBox")),
        *PropText(S->GetClass(), S, TEXT("WarmupTime")), *PropText(S->GetClass(), S, TEXT("Delay")), *PropText(S->GetClass(), S, TEXT("SystemUpdateMode")),
        *PropText(S->GetClass(), S, TEXT("LODMethod")), *PropText(S->GetClass(), S, TEXT("LODDistances")), *PropText(S->GetClass(), S, TEXT("bAutoDeactivate")),
        *PropText(S->GetClass(), S, TEXT("SecondsBeforeInactive")), *PropText(S->GetClass(), S, TEXT("MaxPoolSize")));
    for (UParticleEmitter* E : S->Emitters)
    {
        UParticleLODLevel* L = E && E->LODLevels.Num() ? E->LODLevels[0].Get() : nullptr;
        if (!L) { Out += TEXT("emitter none\n"); continue; }
        const FString Name = E->EmitterName.ToString();
        UParticleModuleRequired* Rq = L->RequiredModule;
        float LifeMin = 0.f, LifeMax = 0.f, SizeMin = 0.f, SizeMax = 0.f, RateMin = 0.f, RateMax = 0.f;
        FString Modules, Bursts;
        for (UParticleModule* M : L->Modules)
        {
            if (!M) continue;
            Modules += M->GetClass()->GetName().Replace(TEXT("ParticleModule"), TEXT("")) + (M->bEnabled ? TEXT(" ") : TEXT("(off) "));
            if (UParticleModuleLifetime* Life = Cast<UParticleModuleLifetime>(M)) Life->Lifetime.GetOutRange(LifeMin, LifeMax);
            if (UParticleModuleSize* Size = Cast<UParticleModuleSize>(M)) Size->StartSize.GetOutRange(SizeMin, SizeMax);
        }
        if (UParticleModuleSpawn* Spawn = L->SpawnModule)
        {
            Spawn->Rate.GetOutRange(RateMin, RateMax);
            for (const FParticleBurst& B : Spawn->BurstList) Bursts += FString::Printf(TEXT("%d@%g "), B.Count, B.Time);
        }
        Out += FString::Printf(TEXT("emitter %s enabled=%d type=%s lods=%d peak=%d duration=%s loops=%s delay=%s local_space=%s align=%s sub_images=%sx%s kill_on_deactivate=%s kill_on_completed=%s sort=%s detail_mask=%s significance=%s life=%g..%g size=%g..%g rate=%g..%g bursts=[%s] modules=[%s]\n"),
            *Name, L->bEnabled ? 1 : 0, L->TypeDataModule ? *L->TypeDataModule->GetClass()->GetName().Replace(TEXT("ParticleModuleTypeData"), TEXT("")) : TEXT("Sprite"),
            E->LODLevels.Num(), E->PeakActiveParticles,
            *PropText(Rq->GetClass(), Rq, TEXT("EmitterDuration")), *PropText(Rq->GetClass(), Rq, TEXT("EmitterLoops")), *PropText(Rq->GetClass(), Rq, TEXT("EmitterDelay")),
            *PropText(Rq->GetClass(), Rq, TEXT("bUseLocalSpace")), *PropText(Rq->GetClass(), Rq, TEXT("ScreenAlignment")),
            *PropText(Rq->GetClass(), Rq, TEXT("SubImages_Horizontal")), *PropText(Rq->GetClass(), Rq, TEXT("SubImages_Vertical")),
            *PropText(Rq->GetClass(), Rq, TEXT("bKillOnDeactivate")), *PropText(Rq->GetClass(), Rq, TEXT("bKillOnCompleted")), *PropText(Rq->GetClass(), Rq, TEXT("SortMode")),
            *PropText(E->GetClass(), E, TEXT("DetailModeBitmask")), *PropText(E->GetClass(), E, TEXT("SignificanceLevel")),
            LifeMin, LifeMax, SizeMin, SizeMax, RateMin, RateMax, *Bursts.TrimEnd(), *Modules.TrimEnd());
        Out += MaterialText(Rq->Material, FString::Printf(TEXT("emitter %s"), *Name));
    }
    return Out;
#endif
}

FString UPalmBlastFx::TestTrace(UObject* WorldContext, FVector From, FVector To)
{
#if !PALM_BLASTFX_TESTS
    return TEXT("hit=0 not_in_this_build=1");
#else
    UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    if (!World) return TEXT("hit=0");
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmBlastFxTest), false);
    if (const APawn* Pawn = World->GetFirstPlayerController() ? World->GetFirstPlayerController()->GetPawn() : nullptr) Query.AddIgnoredActor(Pawn);
    if (!World->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Query)) return TEXT("hit=0");
    return FString::Printf(TEXT("hit=1 at=%.1f,%.1f,%.1f normal=%.3f,%.3f,%.3f actor=%s"), Hit.ImpactPoint.X, Hit.ImpactPoint.Y, Hit.ImpactPoint.Z,
        Hit.ImpactNormal.X, Hit.ImpactNormal.Y, Hit.ImpactNormal.Z, *GetNameSafe(Hit.GetActor()));
#endif
}

FString UPalmBlastFx::DescribeMaterial(const FString& MaterialPath)
{
#if !PALM_BLASTFX_TESTS
    return TEXT("not in this build (PALM_BLASTFX_TESTS 0)");
#else
    const UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *MaterialPath);
    return Material ? MaterialText(Material, TEXT("")) : TEXT("missing ") + MaterialPath;
#endif
}

APalmBlastFxActor::APalmBlastFxActor()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    SetRootComponent(Root);
    Root->SetMobility(EComponentMobility::Movable);
    SetCanBeDamaged(false);
}

namespace
{
constexpr float RocketScale = 1.6f;
constexpr float TruckFlameScale = .7f;
constexpr float RocketIntensity = .6f;

float FxRise(float Frame, float From, float To)
{
    return FMath::Clamp((Frame - From) / (To - From), 0.f, 1.f);
}

float FireProfile(bool bRocket, float Frame)
{
    if (bRocket)
        return RocketIntensity * (1.f - .45f * FxRise(Frame, 6, 16)
                                      - .30f * FxRise(Frame, 16, 26)
                                      - .13f * FxRise(Frame, 26, 40));
    return .3f * (1.f - .50f * FxRise(Frame, 5, 12)
                      - .28f * FxRise(Frame, 12, 20)
                      - .10f * FxRise(Frame, 20, 30));
}

bool OnCar(FName Effect) { return Effect == TEXT("CarFire") || Effect == TEXT("CarFireShort"); }

/** What burns on a car is no flash: by day it keeps its light for as long as it burns. */
float FireProfile(FName Effect, float Frame)
{
    return OnCar(Effect) ? .27f : FireProfile(Effect == NameRocketBurst, Frame);
}

/** The rows of a blast that are nothing but smoke, and how big a cloud with a lit and a dark side takes their place (palm.Puffs). */
bool SmokeAlone(const FPalmBlastFxPiece& Piece)
{
    return Piece.System.Contains(TEXT("/Smoke/")) || Piece.Only == TEXT("shockwave_smoke") || Piece.Only == TEXT("smoke_after_a");
}
float SmokeSize(FName Effect)
{
    return Effect == NameRocketBurst ? 400.f : Effect == NameGrenadeBurst ? 265.f : Effect == TEXT("TruckBurst") ? 540.f : 0.f;
}
}

UMaterialInterface* APalmBlastFxActor::FlameMaterial(UMaterialInterface* Source)
{
    auto* Base = Cast<UMaterialInstanceDynamic>(Source);
    if (!Base || !Base->Parent) return Source;
    if (auto* Found = Flames.Find(Base); Found && Found->Material.IsValid())
        return Found->Material.Get();
    float Gain;
    if (!Base->GetScalarParameterValue(FMaterialParameterInfo(NamePhFire), Gain)) return Source;
    auto* Copy = UMaterialInstanceDynamic::Create(Base->Parent, this);
    if (!Copy) return Source;
    Copy->CopyInterpParameters(Base);
    Copy->SetScalarParameterValue(NamePhFire, Gain * FireProfile(Effect, Age * 30.f));
    Flames.Add(Base, FFire{Copy, Gain});
    return Copy;
}

UMaterialInterface* APalmBlastFxActor::Veil(UMaterialInterface* Source, UParticleSystemComponent& Film)
{
    auto* Skin = Cast<UMaterialInstanceDynamic>(Source);
    float Show;
    if (!Skin || !Skin->Parent || !Skin->GetScalarParameterValue(FMaterialParameterInfo(NamePhShow), Show)) return Source;
    if (Skin->GetOuter() != this)           // one that all the blasts share
    {
        auto* Copy = UMaterialInstanceDynamic::Create(Skin->Parent, this);
        if (!Copy) return Source;
        Copy->CopyInterpParameters(Skin);
        Skin = Copy;
    }
    Veils.Add(FVeil{Skin, &Film, Show});
    return Skin;
}

void APalmBlastFxActor::ThinFilm()
{
    // The film runs slower by day: see FadeBurst. Many layers of it lie over each other, so it has to fall steeply to be seen to fall.
    const float Left = 1.f - FMath::Clamp((Age - (bBrightBurst ? .6f : .45f)) / .75f, 0.f, 1.f);
    for (const FVeil& Each : Veils)
        if (auto* Skin = Each.Skin.Get()) Skin->SetScalarParameterValue(NamePhShow, Each.Show * Left * Left * Left);
    if (Left > 0.f) return;
    // Nothing of it is to be seen any more, and it would still be drawn, as big as the picture. The sparks of the pack are in there too when they are in use.
    if (UPalmCrashFx::In(this))
        for (const FVeil& Each : Veils)
            if (auto* Film = Each.Film.Get()) Film->KillParticlesForced();
    Veils.Reset();
}

void APalmBlastFxActor::ShapeBurst(const FPalmBlastFxPiece& Piece, UParticleSystemComponent& Particle)
{
    const FName System = Particle.Template->GetFName();
    float Scale = 1.f;
    if (System == TEXT("P_Explosion_Big_B"))
    {
        Particle.SetEmitterEnable(TEXT("sparks_l"), false);
        if (Piece.Only.IsEmpty())
        {
            Scale = Effect == NameRocketBurst ? RocketScale : 1.3f;
            Plumes.Add(FPlume{&Particle, Age, false});
            Particle.CustomTimeDilation = 2.2f;
        }
        else if (Piece.Only == TEXT("smoke_after_a") && Piece.Scale < 2.f)
            Scale = 1.3f;
    }
    else if (System == TEXT("P_Smoke_D"))
    {
        Scale = 2.2f;
        Plumes.Add(FPlume{&Particle, Age, true});
        Particle.CustomTimeDilation = 1.6f;
    }
    else if (System == TEXT("P_Fire_Big"))
        Scale = Effect == NameRocketBurst || Effect == NameGrenadeBurst ? RocketScale : TruckFlameScale;
    Particle.SetWorldScale3D(FVector(Piece.Scale * Scale));
}

void APalmBlastFxActor::FadeBurst()
{
    const float Fade = FireProfile(Effect, Age * 30.f);
    for (const auto& Entry : Flames)
        if (auto* Copy = Entry.Value.Material.Get())
            Copy->SetScalarParameterValue(NamePhFire, Entry.Value.Gain * Fade);
    for (const auto& Plume : Plumes)
        if (auto* Particle = Plume.Particle.Get())
        {
            const float Frame = (Age - Plume.Born) * 30.f;
            Particle->CustomTimeDilation = Plume.bSmoke
                ? 1.6f - .75f * FxRise(Frame, 4, 6)
                : 2.2f - 1.58f * FxRise(Frame, 3, 4) + .38f * FxRise(Frame, 22, 30);
        }
}

UFXSystemComponent* APalmBlastFxActor::Start(const FPalmBlastFxPiece& Piece, const FTransform& Frame, bool bAttach, int32 WearFrom, int32 OnlyEmitter)
{
    UPalmBlastFx* Stage = GetWorld() ? GetWorld()->GetSubsystem<UPalmBlastFx>() : nullptr;
    if (UParticleSystem* Pack = Stage ? Stage->Cascade(Piece.System) : nullptr)
    {

        FTransform Placed(Piece.Turn, Piece.Offset, FVector(Piece.Scale));
        if (Piece.bOnGround && GroundDrop >= 0.f) Placed.AddToTranslation(FVector(0, 0, -GroundDrop));
        UParticleSystemComponent* P = nullptr;
        if (bAttach)
        {
            P = FPalmEmitters::SpawnEmitterAttached(Pack, Root, NAME_None, Placed.GetLocation(), Placed.Rotator(), Placed.GetScale3D(),
                EAttachLocation::KeepRelativeOffset, true, EPSCPoolMethod::None, false);
            if (P && Piece.bUpright) P->SetUsingAbsoluteRotation(true);
        }
        else
        {
            FTransform World = Placed * Frame;

            if (Piece.bUpright) World.SetRotation(FQuat(FRotator(0.f, Piece.Turn.Yaw, 0.f)));
            P = FPalmEmitters::SpawnEmitterAtLocation(GetWorld(), Pack, World, true, EPSCPoolMethod::None, false);
        }
        if (!P) return nullptr;

        P->bOverrideLODMethod = true;
        P->LODMethod = PARTICLESYSTEMLODMETHOD_DirectSet;
        P->SetLODLevel(0);
        P->SetCanEverAffectNavigation(false);
        P->CastShadow = false;

        P->SetVisibleInRayTracing(false);

        const bool bClouds = (SmokeSize(Effect) > 0.f || OnCar(Effect)) && UPalmPuffs::In(this);
        const bool bFilm = bClouds && Piece.Only.IsEmpty() && Pack->GetFName() == TEXT("P_Explosion_Big_B");
        if (bClouds) P->SetTranslucentSortPriority(1);      // the fire is drawn over the clouds, whichever of them has its middle nearer to the camera

        const TArray<UMaterialInterface*>* Copies = Stage->EmitterCopies(Pack);
        if (Copies)
            for (int32 I = 0; I < Copies->Num(); ++I)
                if ((*Copies)[I])
                {
                    UMaterialInterface* Material = Stage->Dress((*Copies)[I], Kind, Level);
                    if (bBrightBurst) Material = FlameMaterial(Material);
                    if (bFilm && Pack->Emitters[I] && (Pack->Emitters[I]->EmitterName == TEXT("main") || Pack->Emitters[I]->EmitterName == TEXT("main_ground")))
                        Material = Veil(Material, *P);
                    P->SetMaterial(I, Material);
                }
        if (OnlyEmitter != INDEX_NONE && WearFrom != INDEX_NONE && Pack->Emitters.IsValidIndex(WearFrom))
        {

            const UParticleLODLevel* Theirs = Pack->Emitters[WearFrom] && Pack->Emitters[WearFrom]->LODLevels.Num() ? Pack->Emitters[WearFrom]->LODLevels[0].Get() : nullptr;
            UMaterialInterface* Material = Copies && Copies->IsValidIndex(WearFrom) && (*Copies)[WearFrom] ? (*Copies)[WearFrom]
                : (Theirs && Theirs->RequiredModule ? Theirs->RequiredModule->Material.Get() : nullptr);
            if (Material) P->SetMaterial(OnlyEmitter, Stage->Dress(Material, Kind, Level));
        }

        const float Speed = Piece.Speed > 0.f ? Piece.Speed : 1.f;
        const float FrameTime = GetWorld()->GetDeltaSeconds();

        const bool bShortStep = bAttach || (Piece.StopAfter > 0.f && Piece.StopAfter < .034f);
        const float First = bShortStep && FrameTime > .034f ? .034f / FrameTime : 1.f;
        P->CustomTimeDilation = Speed * First;
        if (First < 1.f) FirstStep.Add({P, Speed, GFrameCounter});
        P->ActivateSystem(true);

        const TArray<int32>* NoLight = Kind == KindWarm ? Stage->LitEmitters(Pack) : nullptr;
        if (!Piece.Only.IsEmpty() || !Piece.Off.IsEmpty() || OnlyEmitter != INDEX_NONE || (NoLight && NoLight->Num()))
        {
            TArray<FString> Keep, Drop;
            Piece.Only.ParseIntoArray(Keep, TEXT(","));
            Piece.Off.ParseIntoArray(Drop, TEXT(","));
            for (int32 I = 0; I < Pack->Emitters.Num(); ++I)
            {
                const UParticleEmitter* Emitter = Pack->Emitters[I];
                if (!Emitter) continue;
                const FString Name = Emitter->EmitterName.ToString();
                const bool bOff = OnlyEmitter != INDEX_NONE ? I != OnlyEmitter
                    : ((Keep.Num() && !Keep.Contains(Name)) || Drop.Contains(Name) || (NoLight && NoLight->Contains(I)));
                if (bOff) P->SetEmitterEnable(Emitter->EmitterName, false);
            }
        }
        if (bBrightBurst) ShapeBurst(Piece, *P);
        // The sparks of the pack are white and violet nearly until they die, and for three seconds they hop about the street as glaring balls. See Begin.
        // Its shock wave bends whole buildings and cars like rubber, and there is no dial to have less of it.
        if (SmokeSize(Effect) > 0.f && Pack->GetFName() == TEXT("P_Explosion_Big_B") && UPalmCrashFx::In(this))
            for (const TCHAR* Name : { TEXT("sparks"), TEXT("sparks_l"), TEXT("refraction") }) P->SetEmitterEnable(Name, false);
        if (Piece.StopAfter > 0.f) Timed.Add({P, Age + Piece.StopAfter});
        if (!bAttach) Loose.Add(P);
        return P;
    }
    UNiagaraSystem* Asset = Stage ? Stage->System(Piece.System) : nullptr;
    if (!Asset) return nullptr;
    UNiagaraComponent* C = NewObject<UNiagaraComponent>(this, NAME_None, RF_Transient);
    C->SetAsset(Asset);
    C->SetAutoActivate(false);
    C->SetAutoDestroy(true);
    C->SetCanEverAffectNavigation(false);
    C->bCastDynamicShadow = false;
    C->CastShadow = false;
    C->SetAllowScalability(false);
    FTransform Local(Piece.Turn, Piece.Offset, FVector(Piece.Scale));
    if (Piece.bOnGround && GroundDrop >= 0.f) Local.AddToTranslation(FVector(0, 0, -GroundDrop));
    if (bAttach)
    {
        C->SetupAttachment(Root);
        C->SetRelativeTransform(Local);
        if (Piece.bUpright) C->SetUsingAbsoluteRotation(true);
    }
    else
    {
        FTransform World = Local * Frame;
        if (Piece.bUpright) World.SetRotation(FQuat::Identity);
        C->SetWorldTransform(World);
    }
    C->RegisterComponent();
    if (!FMath::IsNearlyEqual(Piece.Speed, 1.f) && Piece.Speed > 0.f) C->SetCustomTimeDilation(Piece.Speed);
    C->Activate(true);
    if (!Piece.Only.IsEmpty() || !Piece.Off.IsEmpty())
    {
        TArray<FString> Keep, Drop;
        Piece.Only.ParseIntoArray(Keep, TEXT(","));
        Piece.Off.ParseIntoArray(Drop, TEXT(","));
        for (const FNiagaraEmitterHandle& Handle : Asset->GetEmitterHandles())
            if ((Keep.Num() && !Keep.Contains(Handle.GetName().ToString())) || Drop.Contains(Handle.GetName().ToString())) C->SetEmitterEnable(Handle.GetName(), false);
    }
    if (Piece.StopAfter > 0.f) Timed.Add({C, Age + Piece.StopAfter});
    return C;
}

void APalmBlastFxActor::Begin(FName InEffect, const TArray<FName>& Effects, float InLife, AActor* InFollow, const FVector& InForward, float InGroundDrop)
{
    Effect = InEffect;
    GroundDrop = InGroundDrop;
    Life = InLife;
    Follow = InFollow;
    bRiding = InFollow != nullptr;
    Forward = InForward;
    LastAt = GetActorLocation();
    UPalmBlastFx* Stage = GetWorld()->GetSubsystem<UPalmBlastFx>();
    const UPalmBlastFxSettings* Settings = GetDefault<UPalmBlastFxSettings>();

    // A muzzle seen over the shooter's shoulder can span the whole sight picture.
    // Budget the pulse by its angular size. Keep the original flash at street distances.
    const bool bHeavyMuzzle = Effects.Contains(FName(TEXT("MuzzleBig")));
    const bool bMuzzle = bHeavyMuzzle || Effects.Contains(FName(TEXT("Muzzle")));
    float FlashSize = 1.f;
    if (bMuzzle)
    {
        if (const APlayerCameraManager* Lens = UGameplayStatics::GetPlayerCameraManager(this, 0))
        {
            const float Range = float(FVector::Distance(Lens->GetCameraLocation(), LastAt));
            const float Width = Range * 2.f * FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Lens->GetFOVAngle(), 30.f, 115.f) * .5f));
            FlashSize = FMath::Clamp(Width * (bHeavyMuzzle ? .072f / 90.f : .054f / 55.f), .088f, 1.f);
        }
    }
    const float CloseFlash = 1.f - FMath::SmoothStep(.26f, 1.f, FlashSize);
    const float FlashTime = 1.f - .34f * CloseFlash;

    Kind = KindOfEffect(InEffect);
    bBrightBurst = Kind == KindBurst && FPalmBeachLook::IsReferenceDay(GetWorld());
    if (Kind == KindBurst && bNearCamera) Kind = KindNear;
    Level = Stage ? Stage->PlaceLevel(GetActorLocation()) : 4;
    Chance.Initialize(7919 * (Stage ? Stage->Flights : 0) + 13);
    UPalmPuffs* const Puffs = SmokeSize(InEffect) > 0.f ? UPalmPuffs::In(this) : nullptr;
    if (Puffs) Puffs->Blast(GetActorLocation(), SmokeSize(InEffect));
    if (UPalmCrashFx* const Crash = SmokeSize(InEffect) > 0.f ? UPalmCrashFx::In(this) : nullptr) Crash->Embers(GetActorLocation(), SmokeSize(InEffect), InGroundDrop);
    for (int32 I = 0; I < Settings->Pieces.Num(); ++I)
    {
        const FPalmBlastFxPiece& Piece = Settings->Pieces[I];
        if (!Effects.Contains(Piece.Effect) || (Puffs && SmokeAlone(Piece))) continue;
        if (Piece.Effect == NameTrail && Piece.Every > 0.f) { TrailPieces.Add(I); TrailDue.Add(Piece.Every * .5f); continue; }
        if (Piece.Delay > 0.f) { Pending.Add({I, Piece.Effect}); continue; }
        Start(Piece, GetActorTransform(), true);
    }
    for (const FPalmBlastFxLight& Row : Settings->Lights)
    {
        if (!Effects.Contains(Row.Effect)) continue;
        const float Share = Stage ? Stage->DayShare() : 1.f;

        const auto Three = [Share](const FVector& V)
        {
            return float(Share <= .735f ? FMath::Lerp(V.Z, V.Y, Share / .735f) : FMath::Lerp(V.Y, V.X, (Share - .735f) / (1.f - .735f)));
        };

        const float Near = Settings->LightFar > 0.f && CameraAway >= 0.f && CameraAway < Settings->LightFar
            ? FMath::Clamp(FMath::Square(CameraAway / Settings->LightFar), FMath::Clamp(Three(Settings->NearLight), 0.f, 1.f), 1.f) : 1.f;
        const float Lighting = bBrightBurst ? (Effect == NameRocketBurst ? .6f : .25f) : 1.f;
        const float Peak = UPalmBlastFx::LightPeak(Row, Share) * Near * Lighting * (1.f - .61f * CloseFlash);
        if (Peak <= 0.f) continue;
        UPointLightComponent* Light = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetupAttachment(Root);

        const float BackNow = FMath::Min(FMath::Max(Three(Row.Back), 0.f), LightBackMax), LiftNow = Three(Row.Lift);
        Light->SetRelativeLocation(BackNow > 0.f || LiftNow != 0.f ? Row.Offset + LightBack * BackNow + FVector(0., 0., LiftNow) : Row.Offset);
        Light->SetIntensityUnits(ELightUnits::Candelas);
        Light->SetUseInverseSquaredFalloff(true);
        Light->SetAttenuationRadius(Row.Radius * (1.f - .52f * CloseFlash));
        Light->SetSourceRadius(Row.Source);
        Light->SetLightColor(Row.Color);
        Light->SetCastShadows(false);
        Light->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
        Light->SetVolumetricScatteringIntensity(0.f);
        // On a wet road the lamp itself would show as a white disc, and one that is moved towards the camera would do so where there is no fire.
        if (SmokeSize(Effect) > 0.f && UPalmCrashFx::In(this))
        {
            Light->SetSpecularScale(BackNow > 0.f || LiftNow != 0.f ? 0.f : .3f);
            Light->SetSoftSourceRadius(220.f);
        }
        Light->SetIntensity(Row.Rise > 0.f ? 0.f : Peak);
        Light->RegisterComponent();
        Lit.Add({Light, Peak, Row.Rise, Row.Hold * FlashTime, Row.Fall * FlashTime, Row.Effect == NameFlight});
    }
    for (const FPalmBlastFxGlint& Row : Settings->Glints)
    {
        if (!Effects.Contains(Row.Effect) || !Stage) continue;
        UStaticMesh* Shape = Cast<UStaticMesh>(Stage->Asset(Row.Mesh));
        UMaterialInterface* Material = Cast<UMaterialInterface>(Stage->Asset(Row.Material));
        if (!Shape || !Material) continue;
        UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetupAttachment(Root);
        Mesh->SetRelativeLocation(Row.Offset);
        Mesh->SetUsingAbsoluteRotation(true);
        Mesh->SetStaticMesh(Shape);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCastShadow(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->bAffectDistanceFieldLighting = false;
        Mesh->bAffectDynamicIndirectLighting = false;
        Mesh->SetVisibleInRayTracing(false);

        const bool bBurstRow = Row.Effect == NameRocketBurst || Row.Effect == NameGrenadeBurst;
        const float NearSize = bBurstRow && Settings->GlintFar > 0.f && CameraAway >= 0.f && CameraAway < Settings->GlintFar
            ? FMath::Clamp(CameraAway / Settings->GlintFar, FMath::Clamp(Settings->GlintNear, .01f, 1.f), 1.f) : 1.f;
        const float Across = FMath::Max(1.f, float(Shape->GetBounds().BoxExtent.GetMax()) * 2.f) / (NearSize * FlashSize);
        const bool bRide = Row.Effect == NameFlight;
        Mesh->SetWorldScale3D(FVector(bRide || Row.Rise <= 0.f ? Row.Size / Across : .001f));
        UMaterialInstanceDynamic* Copy = UMaterialInstanceDynamic::Create(Material, Mesh);
        if (!Row.Scalar.IsNone())
        {
            float Own = 1.f;
            Material->GetScalarParameterValue(FMaterialParameterInfo(Row.Scalar), Own);
            if (bBrightBurst) Own *= Effect == NameRocketBurst ? .25f : .03f;
            if (bMuzzle) Own *= 1.f - CloseFlash * (Row.Scalar == FName(TEXT("Glow")) ? .63f : .39f);

            Copy->SetScalarParameterValue(Row.Scalar, Own * (Row.Sunset > 0.f ? Gain3(Row.Day, Row.Sunset, Row.Night, Stage->DayShare())
                : UPalmBlastFx::Candelas(Row.Day, Row.Night, Stage->DayShare())));
        }
        if (!Row.Scalar2.IsNone()) Copy->SetScalarParameterValue(Row.Scalar2, Row.Value2);
        for (int32 I = 0; I < FMath::Max(1, Mesh->GetNumMaterials()); ++I) Mesh->SetMaterial(I, Copy);
        Mesh->RegisterComponent();
        Glinting.Add({Mesh, Row.Size / Across, Row.Rise, Row.Hold * FlashTime, Row.Fall * FlashTime, Row.bFaceCamera, bRide});
    }
}

int32 APalmBlastFxActor::BeginWarm(float InLife)
{
    Effect = TEXT("Warm");
    Kind = KindWarm;
    Level = 4;
    Life = InLife;
    UPalmBlastFx* Stage = GetWorld()->GetSubsystem<UPalmBlastFx>();
    const UPalmBlastFxSettings* Settings = GetDefault<UPalmBlastFxSettings>();
    TSet<FString> Seen;
    int32 Made = 0;
    for (const FPalmBlastFxPiece& Row : Settings->Pieces)
    {
        const FString Key = Row.System + TEXT("|") + Row.Only + TEXT("|") + Row.Off;
        if (Seen.Contains(Key)) continue;
        Seen.Add(Key);
        FPalmBlastFxPiece Piece = Row;
        Piece.Offset = FVector::ZeroVector;
        Piece.Delay = 0.f;
        Piece.Speed = 1.f;
        Piece.Scale = FMath::Clamp(Settings->WarmScale, .00001f, .01f);
        Piece.StopAfter = 0.f;
        Piece.bOnGround = false;
        if (Start(Piece, GetActorTransform(), true)) ++Made;

        const UParticleSystem* Pack = Stage ? Stage->Cascade(Row.System) : nullptr;
        const TArray<int32>* NoLight = Pack ? Stage->LitEmitters(Pack) : nullptr;
        const int32 DonorIndex = Pack ? Stage->DonorEmitter(Pack) : INDEX_NONE;
        if (!NoLight || DonorIndex == INDEX_NONE) continue;
        TArray<FString> Keep, Drop;
        Row.Only.ParseIntoArray(Keep, TEXT(","));
        Row.Off.ParseIntoArray(Drop, TEXT(","));
        for (const int32 I : *NoLight)
        {
            const UParticleEmitter* Emitter = Pack->Emitters.IsValidIndex(I) ? Pack->Emitters[I].Get() : nullptr;
            if (!Emitter) continue;
            const FString Name = Emitter->EmitterName.ToString();
            if ((Keep.Num() && !Keep.Contains(Name)) || Drop.Contains(Name)) continue;
            const FString Paid = FString::Printf(TEXT("%s|lit|%d"), *Row.System, I);
            if (Seen.Contains(Paid)) continue;
            Seen.Add(Paid);
            if (Start(Piece, GetActorTransform(), true, I, DonorIndex)) ++Made;
        }
    }

    for (const FPalmBlastFxGlint& Row : Settings->Glints)
    {
        const FString Key = TEXT("glint|") + Row.Mesh + TEXT("|") + Row.Material;
        if (Seen.Contains(Key) || !Stage) continue;
        Seen.Add(Key);
        UStaticMesh* Shape = Cast<UStaticMesh>(Stage->Asset(Row.Mesh));
        UMaterialInterface* Material = Cast<UMaterialInterface>(Stage->Asset(Row.Material));
        if (!Shape || !Material) continue;
        UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetupAttachment(Root);
        Mesh->SetUsingAbsoluteRotation(true);
        Mesh->SetStaticMesh(Shape);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCastShadow(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->bAffectDistanceFieldLighting = false;
        Mesh->bAffectDynamicIndirectLighting = false;
        Mesh->SetVisibleInRayTracing(false);
        const float Tiny = .002f / FMath::Max(.01f, float(Shape->GetBounds().BoxExtent.GetMax()) * .02f);
        Mesh->SetWorldScale3D(FVector(Tiny));
        UMaterialInstanceDynamic* Copy = UMaterialInstanceDynamic::Create(Material, Mesh);
        if (!Row.Scalar.IsNone()) Copy->SetScalarParameterValue(Row.Scalar, 0.f);
        for (int32 I = 0; I < FMath::Max(1, Mesh->GetNumMaterials()); ++I) Mesh->SetMaterial(I, Copy);
        Mesh->RegisterComponent();
        Glinting.Add({Mesh, Tiny, 0.f, InLife, .1f, Row.bFaceCamera, false});
        ++Made;
    }

    UPointLightComponent* Light = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
    Light->SetMobility(EComponentMobility::Movable);
    Light->SetupAttachment(Root);
    Light->SetIntensityUnits(ELightUnits::Candelas);
    Light->SetUseInverseSquaredFalloff(true);
    Light->SetAttenuationRadius(60.f);
    Light->SetSourceRadius(5.f);
    Light->SetLightColor(FLinearColor(1.f, .6f, .28f));
    Light->SetCastShadows(false);
    Light->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
    Light->SetVolumetricScatteringIntensity(0.f);
    Light->SetIntensity(.02f);
    Light->RegisterComponent();
    Lit.Add({Light, .02f, 0.f, .15f, .1f, false});
    return Made;
}

void APalmBlastFxActor::EndPlay(const EEndPlayReason::Type Reason)
{

    for (const TWeakObjectPtr<UParticleSystemComponent>& One : Loose)
        if (UParticleSystemComponent* P = One.Get()) P->DestroyComponent();
    Loose.Reset();
    Super::EndPlay(Reason);
}

void APalmBlastFxActor::EndRide()
{
    if (!bRiding) return;
    bRiding = false;
    EndedAt = Age;
    const UPalmBlastFxSettings* Settings = GetDefault<UPalmBlastFxSettings>();
    Life = Age + Settings->TrailLinger;

    Pending.Reset();

    TInlineComponentArray<UFXSystemComponent*> Systems(this);
    for (UFXSystemComponent* C : Systems)
        if (C && C->GetAttachParent() == Root) C->Deactivate();
}

void APalmBlastFxActor::LayTrail(const FVector& Now)
{
    const UPalmBlastFxSettings* Settings = GetDefault<UPalmBlastFxSettings>();
    const FVector Step = Now - LastAt;
    const float Length = Step.Size();

    UPalmBlastFx* Stage = GetWorld()->GetSubsystem<UPalmBlastFx>();
    for (int32 K = 0; K < TrailPieces.Num() && Length > KINDA_SMALL_NUMBER; ++K)
    {
        const FPalmBlastFxPiece& Piece = Settings->Pieces[TrailPieces[K]];
        float Done = 0.f;
        while (TrailDue[K] <= Length - Done && TrailMade < Settings->TrailMax)
        {
            Done += TrailDue[K];
            TrailDue[K] = Piece.Every;

            const float Far = Flown + Done;
            if (Far < Piece.From) continue;
            FPalmBlastFxPiece Sized = Piece;
            if (Piece.Grow > Piece.From)
                Sized.Scale *= FMath::Lerp(FMath::Clamp(Piece.GrowFrom, .01f, 1.f), 1.f, FMath::Clamp((Far - Piece.From) / (Piece.Grow - Piece.From), 0.f, 1.f));

            if (Piece.Vary > 0.f)
            {
                const float Spread = FMath::Clamp(Piece.Vary, 0.f, .9f);
                Sized.Scale *= 1.f + Spread * (Chance.FRand() * 2.f - 1.f);
                Sized.Turn.Yaw = Chance.FRand() * 360.f;
            }
            Start(Sized, FTransform(GetActorRotation(), LastAt + Step * (Done / Length)), false);
            ++TrailMade;
            if (Stage) ++Stage->TrailInstances;
        }
        TrailDue[K] -= FMath::Max(0.f, Length - Done);
    }
    Flown += Length;
    LastAt = Now;
    SetActorLocation(Now);
}

void APalmBlastFxActor::RocketEnded(const AActor* Rocket, const FVector& At)
{
    if (!bRiding || Follow.Get() != Rocket) return;
    LayTrail(At);
    EndRide();
}

void APalmBlastFxActor::Tick(float Dt)
{
    Super::Tick(Dt);
    Age += Dt;
    const UPalmBlastFxSettings* Settings = GetDefault<UPalmBlastFxSettings>();
    if (bRiding)
    {
        AActor* Rocket = Follow.Get();
        if (!Rocket || !IsValid(Rocket)) EndRide();
        else LayTrail(Rocket->GetActorLocation());
    }
    for (int32 I = Pending.Num() - 1; I >= 0; --I)
    {
        const FPalmBlastFxPiece& Piece = Settings->Pieces[Pending[I].Piece];
        if (Age < Piece.Delay) continue;
        Start(Piece, GetActorTransform(), true);
        Pending.RemoveAtSwap(I);
    }
    for (int32 I = FirstStep.Num() - 1; I >= 0; --I)
    {
        if (GFrameCounter <= FirstStep[I].Frame) continue;
        if (UParticleSystemComponent* P = FirstStep[I].System.Get()) P->CustomTimeDilation = FirstStep[I].Speed;
        FirstStep.RemoveAtSwap(I);
    }
    if (bBrightBurst && Age - Dt < 2.f) FadeBurst();
    if (Veils.Num()) ThinFilm();
    for (int32 I = Timed.Num() - 1; I >= 0; --I)
    {
        if (Age < Timed[I].StopAt) continue;
        if (UFXSystemComponent* C = Timed[I].System.Get()) C->Deactivate();
        Timed.RemoveAtSwap(I);
    }
    for (int32 I = Lit.Num() - 1; I >= 0; --I)
    {
        FLit& L = Lit[I];
        UPointLightComponent* Light = L.Light.Get();
        if (!Light) { Lit.RemoveAtSwap(I); continue; }
        float Share;
        if (L.bRide)
        {

            Share = EndedAt < 0.f ? (L.Rise > 0.f ? FMath::Clamp(Age / L.Rise, 0.f, 1.f) : 1.f)
                : (L.Fall > 0.f ? 1.f - (Age - EndedAt) / L.Fall : 0.f);
        }
        else if (Age < L.Rise) Share = L.Rise > 0.f ? Age / L.Rise : 1.f;
        else if (Age < L.Rise + L.Hold) Share = 1.f;
        else Share = L.Fall > 0.f ? 1.f - (Age - L.Rise - L.Hold) / L.Fall : 0.f;
        if (Share <= 0.f && (!L.bRide || EndedAt >= 0.f)) { Light->DestroyComponent(); Lit.RemoveAtSwap(I); continue; }

        const float Flicker = L.Hold > .3f ? .84f + .32f * FMath::PerlinNoise1D(Age * 9.f + I * 7.3f) : 1.f;      // what burns for a while is never still
        Light->SetIntensity(L.Peak * Flicker * FMath::Square(FMath::Clamp(Share, 0.f, 1.f)));
    }
    if (Glinting.Num())
    {
        const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
        for (int32 I = Glinting.Num() - 1; I >= 0; --I)
        {
            FGlinting& Row = Glinting[I];
            UStaticMeshComponent* Mesh = Row.Mesh.Get();
            if (!Mesh) { Glinting.RemoveAtSwap(I); continue; }
            float Share;
            if (Row.bRide) Share = EndedAt < 0.f ? 1.f : (Row.Fall > 0.f ? 1.f - (Age - EndedAt) / Row.Fall : 0.f);
            else if (Age < Row.Rise) Share = Row.Rise > 0.f ? Age / Row.Rise : 1.f;
            else if (Age < Row.Rise + Row.Hold) Share = 1.f;
            else Share = Row.Fall > 0.f ? 1.f - (Age - Row.Rise - Row.Hold) / Row.Fall : 0.f;
            if (Share <= 0.f) { Mesh->DestroyComponent(); Glinting.RemoveAtSwap(I); continue; }
            Mesh->SetWorldScale3D(FVector(Row.Size * FMath::Clamp(Share, .001f, 1.f)));

            if (Row.bFace && Camera)
                Mesh->SetWorldRotation(FRotationMatrix::MakeFromZX(Camera->GetCameraLocation() - Mesh->GetComponentLocation(), Row.Up).Rotator());
        }
    }
    if (Age >= Life) Destroy();
}
