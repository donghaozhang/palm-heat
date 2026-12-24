struct FReferenceDay
{
    struct FLobbyGrade
    {
        TWeakObjectPtr<APostProcessVolume> Volume;
        FVector4 Contrast;
        float Bias;
        float Glow;
    };

    struct FLamp { float Own = 0.f, Now = 0.f; };       // the map's strength, and what was written last: a lamp that holds another number is somebody else's

    FDetailGround Ground;
    TMap<TWeakObjectPtr<ULocalLightComponent>, FLamp> Lamps;
    TArray<TWeakObjectPtr<ULocalLightComponent>> LampOrder;     // the same lamps, to go through them a few at a time

    // What the clock of the weather moves. Found once, when the look is laid on.
    TArray<TWeakObjectPtr<UDirectionalLightComponent>> LiveSuns;
    TArray<TWeakObjectPtr<USkyLightComponent>> LiveSkies;
    TArray<TWeakObjectPtr<UExponentialHeightFogComponent>> LiveFogs;
    TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> LiveDomes;
    struct FFogOwn { float High = 0.f, HighFalloff = .2f, Near = 0.f, SunExponent = 4.f, SunStart = 10000.f; };
    FFogOwn FogOwn;                                             // what the level's fog had, for the presets that do not say
    int32 DomePicture = 0;                                      // the number of the picture this look has put on the dome; 0 = none
    bool bMoved = false;                                        // the clock has moved this look: a lamp counts even when its strength is its own now
    TArray<TFunction<void()>> Undo;
    TArray<FLobbyGrade> Grades;
    float PuddleNormal = .15f;
    float LocalLamps = .2024f;
    float LobbyContrast = 1.2f;
    float LobbyBias = -.2f;
    float LobbyGlow = 2.9f;
    float LobbyWeight = 0.f;
    float LobbySeen = 0.f;      // the same for everybody else: the clock sets the one above to -1 to have it written anew
    float Daylight = 1.f;       // 0 = a night with its own moon and sky: lamps and explosions are what they are in the dark

    explicit FReferenceDay(const FLookPreset& Preset)
    {
        LookNum(Preset, TEXT("PuddleNormal"), PuddleNormal);
        LookNum(Preset, TEXT("LocalLamps"), LocalLamps);
        LookNum(Preset, TEXT("Daylight"), Daylight);
        LookNum(Preset, TEXT("WalkAlbedo"), Ground.WalkAlbedo);
        LookNum(Preset, TEXT("RoadAlbedo"), Ground.RoadAlbedo);
        LookNum(Preset, TEXT("RoadRoughness"), Ground.RoadRoughness);
        LookNum(Preset, TEXT("WalkNormal"), Ground.WalkNormal);
        LookNum(Preset, TEXT("SeaEdgeSpecular"), Ground.SeaSpecular);
        LookNum(Preset, TEXT("SeaEdgeRoughness"), Ground.SeaRoughness);
        LookNum(Preset, TEXT("LobbyContrast"), LobbyContrast);
        LookNum(Preset, TEXT("LobbyBias"), LobbyBias);
        LookNum(Preset, TEXT("LobbyGlow"), LobbyGlow);
    }

    static FLinearColor Color(const FLookPreset& Preset, const TCHAR* Key, FLinearColor Default)
    {
        TArray<float> Values;
        if (!LookParts(Preset, Key, Values)) return Default;
        if (Values.Num() == 1) return FLinearColor(Values[0], Values[0], Values[0]);
        return FLinearColor(Values[0], Values[1], Values[2]);
    }

    static FSoftObjectPath CubePath(const FLookPreset& Preset, const TCHAR* Key)
    {
        const FString* Number = LookText(Preset, Key);
        if (!Number) return FSoftObjectPath();
        const FString Asset = FString::Printf(TEXT("T_HDRI_%02d"), FCString::Atoi(**Number));
        return FSoftObjectPath(FString::Printf(TEXT("/Game/CityBeachStrip/HDRI/%s.%s"), *Asset, *Asset));
    }

    static UTextureCube* Cube(const FLookPreset& Preset, const TCHAR* Key) { return Cast<UTextureCube>(CubePath(Preset, Key).TryLoad()); }

    void ApplySun(UDirectionalLightComponent& Sun, const FLookPreset& Preset)
    {
        Undo.Add([Weak = MakeWeakObjectPtr(&Sun), Mobility = Sun.Mobility, Rotation = Sun.GetComponentRotation(),
                  Intensity = Sun.Intensity, Color = Sun.LightColor, Angle = Sun.LightSourceAngle,
                  Bounce = Sun.IndirectLightingIntensity, Haze = Sun.VolumetricScatteringIntensity,
                  Specular = Sun.SpecularScale, Atmosphere = bool(Sun.bAtmosphereSunLight)]()
        {
            if (!Weak.IsValid()) return;
            Weak->SetWorldRotation(Rotation);
            Weak->Intensity = Intensity;
            Weak->LightColor = Color;
            Weak->LightSourceAngle = Angle;
            Weak->IndirectLightingIntensity = Bounce;
            Weak->VolumetricScatteringIntensity = Haze;
            Weak->SpecularScale = Specular;
            Weak->bAtmosphereSunLight = Atmosphere;
            Weak->SetMobility(Mobility);
            Weak->MarkRenderStateDirty();
        });
        Sun.SetMobility(EComponentMobility::Movable);
        const FRotator Rotation = Sun.GetComponentRotation();
        float Pitch = Rotation.Pitch, Yaw = Rotation.Yaw;
        LookNum(Preset, TEXT("SunPitch"), Pitch);
        LookNum(Preset, TEXT("SunYaw"), Yaw);
        Sun.SetWorldRotation(FRotator(Pitch, Yaw, Rotation.Roll));
        LookNum(Preset, TEXT("SunIntensity"), Sun.Intensity);
        LookNum(Preset, TEXT("SunSourceAngle"), Sun.LightSourceAngle);
        LookNum(Preset, TEXT("SunBounce"), Sun.IndirectLightingIntensity);
        LookNum(Preset, TEXT("SunHaze"), Sun.VolumetricScatteringIntensity);
        LookNum(Preset, TEXT("SunSpecular"), Sun.SpecularScale);
        Sun.LightColor = Color(Preset, TEXT("SunColor"), Sun.LightColor.ReinterpretAsLinear()).ToFColor(false);
        Sun.bAtmosphereSunLight = false;
        Sun.MarkRenderStateDirty();
        LiveSuns.Add(&Sun);
    }

    void ApplySky(USkyLightComponent& Sky, const FLookPreset& Preset, UTextureCube* Texture)
    {
        Undo.Add([Weak = MakeWeakObjectPtr(&Sky), Map = TStrongObjectPtr<UTextureCube>(Sky.Cubemap.Get()),
                  Source = Sky.SourceType, Angle = Sky.SourceCubemapAngle, Intensity = Sky.Intensity, Color = Sky.LightColor]()
        {
            if (!Weak.IsValid()) return;
            Weak->Cubemap = Map.Get();
            Weak->SourceType = Source;
            Weak->SourceCubemapAngle = Angle;
            Weak->Intensity = Intensity;
            Weak->LightColor = Color;
            Weak->MarkRenderStateDirty();
            Weak->RecaptureSky();
        });
        if (Texture)
        {
            Sky.SourceType = SLS_SpecifiedCubemap;
            Sky.Cubemap = Texture;
        }
        LookNum(Preset, TEXT("SkyAngle"), Sky.SourceCubemapAngle);
        LookNum(Preset, TEXT("SkyIntensity"), Sky.Intensity);
        Sky.LightColor = Color(Preset, TEXT("SkyColor"), Sky.GetLightColor()).ToFColor(true);
        Sky.MarkRenderStateDirty();
        Sky.RecaptureSky();
        LiveSkies.Add(&Sky);
    }

    void ApplyFog(UExponentialHeightFogComponent& Fog, const FLookPreset& Preset)
    {
        Undo.Add([Weak = MakeWeakObjectPtr(&Fog), Color = Fog.FogInscatteringLuminance,
                  SunColor = Fog.DirectionalInscatteringLuminance, Density = Fog.FogDensity, Opacity = Fog.FogMaxOpacity,
                  Distance = Fog.VolumetricFogDistance, Start = Fog.VolumetricFogStartDistance, Fade = Fog.VolumetricFogNearFadeInDistance,
                  High = Fog.SecondFogData, Near = Fog.StartDistance, Wide = Fog.DirectionalInscatteringExponent, From = Fog.DirectionalInscatteringStartDistance]()
        {
            if (!Weak.IsValid()) return;
            Weak->FogInscatteringLuminance = Color;
            Weak->DirectionalInscatteringLuminance = SunColor;
            Weak->FogDensity = Density;
            Weak->FogMaxOpacity = Opacity;
            Weak->VolumetricFogDistance = Distance;
            Weak->VolumetricFogStartDistance = Start;
            Weak->VolumetricFogNearFadeInDistance = Fade;
            Weak->SecondFogData = High;                 // these four only the clock changes
            Weak->StartDistance = Near;
            Weak->DirectionalInscatteringExponent = Wide;
            Weak->DirectionalInscatteringStartDistance = From;
            Weak->MarkRenderStateDirty();
        });
        if (LiveFogs.IsEmpty())
            FogOwn = {Fog.SecondFogData.FogDensity, Fog.SecondFogData.FogHeightFalloff, Fog.StartDistance, Fog.DirectionalInscatteringExponent, Fog.DirectionalInscatteringStartDistance};
        Fog.FogInscatteringLuminance = Color(Preset, TEXT("FogColor"), Fog.FogInscatteringLuminance);
        Fog.DirectionalInscatteringLuminance = Color(Preset, TEXT("FogSunColor"), Fog.DirectionalInscatteringLuminance);
        LookNum(Preset, TEXT("FogDensity"), Fog.FogDensity);
        LookNum(Preset, TEXT("FogMaxOpacity"), Fog.FogMaxOpacity);
        LookNum(Preset, TEXT("VolumetricFogDistance"), Fog.VolumetricFogDistance);
        LookNum(Preset, TEXT("VolumetricFogStart"), Fog.VolumetricFogStartDistance);
        LookNum(Preset, TEXT("VolumetricFogFade"), Fog.VolumetricFogNearFadeInDistance);
        Fog.MarkRenderStateDirty();
        LiveFogs.Add(&Fog);
    }

    int32 ApplyDome(UStaticMeshComponent& Mesh, const FLookPreset& Preset, UTextureCube* Texture)
    {
        int32 Count = 0;
        for (int32 Slot = 0; Slot < Mesh.GetNumMaterials(); ++Slot)
        {
            UMaterialInterface* Original = Mesh.GetMaterial(Slot);
            UTexture* Map = nullptr;
            if (!Original || !Original->GetTextureParameterValue(FMaterialParameterInfo(TEXT("HDRI_Map")), Map)) continue;
            UMaterialInstanceDynamic* Previous = Cast<UMaterialInstanceDynamic>(Original);
            auto* Material = UMaterialInstanceDynamic::Create(Previous ? Previous->Parent.Get() : Original, &Mesh);
            if (!Material) continue;
            if (Previous) Material->CopyInterpParameters(Previous);
            float Value;
            if (LookNum(Preset, TEXT("DomeIntensity"), Value)) Material->SetScalarParameterValue(TEXT("Intensity"), Value);
            if (LookNum(Preset, TEXT("DomeAngle"), Value)) Material->SetScalarParameterValue(TEXT("HDRI_Angle"), Value);
            if (Texture) Material->SetTextureParameterValue(TEXT("HDRI_Map"), Texture);
            Undo.Add([Weak = MakeWeakObjectPtr(&Mesh), Slot, Was = TStrongObjectPtr<UMaterialInterface>(Original),
                      Ours = MakeWeakObjectPtr(Material)]()
            {
                if (Weak.IsValid() && Weak->GetMaterial(Slot) == Ours.Get()) Weak->SetMaterial(Slot, Was.Get());
            });
            Mesh.SetMaterial(Slot, Material);
            LiveDomes.Add(Material);
            ++Count;
        }
        return Count;
    }

    void ApplyLevel(ULevel& Level)
    {
        Ground.Apply(Level);
        for (AActor* Actor : Level.Actors)
        {
            if (!Actor || Actor->IsA<APawn>()) continue;
            for (ULocalLightComponent* Light : TInlineComponentArray<ULocalLightComponent*>(Actor))
            {
                if (!Light || Lamps.Contains(Light)) continue;
                const FVector At = Light->GetComponentLocation();
                if (At.X > 1500 && At.X < 4300 && At.Y > 10800 && At.Y < 14300) continue;
                const float Before = Light->Intensity;
                Light->SetIntensity(Before * LocalLamps);
                if (Light->Intensity == Before && !(bMoved && Before > 0.f)) continue;
                Lamps.Add(Light, {Before, Light->Intensity});
                LampOrder.Add(Light);
            }
        }
    }

    int32 Apply(UWorld& World, ULevel& Level, const FLookPreset& Preset, const TArray<APostProcessVolume*>& Volumes)
    {
        UTextureCube* SkyMap = Cube(Preset, TEXT("SkyHDRI"));
        UTextureCube* DomeMap = Cube(Preset, TEXT("DomeHDRI"));
        int32 Suns = 0, Skies = 0, Fogs = 0, Domes = 0;
        for (AActor* Actor : Level.Actors)
        {
            if (!Actor || Actor->IsHidden()) continue;
            if (auto* Sun = Actor->FindComponentByClass<UDirectionalLightComponent>(); Sun && Sun->IsVisible())
            {
                ApplySun(*Sun, Preset);
                ++Suns;
            }
            if (auto* Sky = Actor->FindComponentByClass<USkyLightComponent>(); Sky && Sky->IsVisible())
            {
                ApplySky(*Sky, Preset, SkyMap);
                ++Skies;
            }
            if (auto* Fog = Actor->FindComponentByClass<UExponentialHeightFogComponent>(); Fog && Fog->IsVisible())
            {
                ApplyFog(*Fog, Preset);
                ++Fogs;
            }
            if (auto* Dome = Cast<AStaticMeshActor>(Actor); Dome && Dome->GetStaticMeshComponent())
                Domes += ApplyDome(*Dome->GetStaticMeshComponent(), Preset, DomeMap);
        }
        if (const FString* Number = LookText(Preset, TEXT("DomeHDRI")); Number && DomeMap && Domes > 0) DomePicture = FCString::Atoi(**Number);
        for (ULevel* Loaded : World.GetLevels()) if (Loaded) ApplyLevel(*Loaded);
        if (UPalmHotelLobby::Asked())
            for (APostProcessVolume* Volume : Volumes)
            {
                const auto& S = Volume->Settings;
                Grades.Add({Volume, S.ColorContrast, S.AutoExposureBias, S.BloomIntensity});
            }
        UE_LOG(LogTemp, Display, TEXT("PALM_REFDAY sun=%d sky=%d map=%s fog=%d dome=%d back=%s lamps=%d lobby=%d"),
            Suns, Skies, *GetNameSafe(SkyMap), Fogs, Domes, *GetNameSafe(DomeMap), Lamps.Num(), Grades.Num());
        return !Suns + !Skies + !Fogs + !Domes + !SkyMap + !DomeMap;
    }

    void Update(UWorld& World)
    {
        Ground.UpdateCar(World);
        if (Grades.IsEmpty()) return;
        const APlayerController* PC = World.GetFirstPlayerController();
        if (!PC || !PC->PlayerCameraManager) return;
        const FVector Camera = PC->PlayerCameraManager->GetCameraLocation();
        const double Inside = FMath::Min(1100. - FMath::Abs(Camera.X - 2850.), 750. - FMath::Abs(Camera.Y - 11950.));
        const float Weight = Camera.Z > 50. && Camera.Z < 560. ? FMath::SmoothStep(-120., 200., Inside) : 0.f;
        LobbySeen = Weight;
        if (Weight == LobbyWeight) return;
        LobbyWeight = Weight;
        for (const FLobbyGrade& Grade : Grades)
        {
            if (!Grade.Volume.IsValid()) continue;
            auto& S = Grade.Volume->Settings;
            S.ColorContrast = Grade.Contrast * FMath::Lerp(1.f, LobbyContrast, Weight);
            S.ColorContrast.W = Grade.Contrast.W;
            S.AutoExposureBias = Grade.Bias + Weight * LobbyBias;
            S.BloomIntensity = FMath::Lerp(Grade.Glow, LobbyGlow, Weight);
        }
    }

    void Restore()
    {
        Ground.Restore();
        for (const auto& Lamp : Lamps)
            if (Lamp.Key.IsValid() && Lamp.Key->Intensity == Lamp.Value.Now)
                Lamp.Key->SetIntensity(Lamp.Value.Own);
        for (int32 I = Undo.Num() - 1; I >= 0; --I) Undo[I]();
    }
};
