// The look between two presets of DefaultPalmBeachLook.ini, for the clock of PalmWeather. Included by PalmMapBeachLook.cpp only.
// Laying a look on anew touches some four thousand pieces and costs a dozen long frames. Here nothing is laid on: the sun, the sky, the fog,
// the volume and the lamps of the look that is on get other numbers, a few at a time. The ground stays as the evening's look made it.

struct FLookNumbers
{
    enum EScene
    {
        SunPitch, SunYaw, SunIntensity, SunBounce, SunHaze, SkyIntensity, DomeIntensity, DomeAngle, FogDensity, FogMaxOpacity, FogFar, FogStart,
        FogHigh, FogHighFalloff, FogNear, FogSunExponent, FogSunStart, SunUp, LocalLamps, Daylight, LobbyContrast, LobbyBias, LobbyGlow,
        SunSoft, GlowYaw, MoonYaw, EyeHome, SceneCount
    };
    struct FPart { FVector4 V = FVector4(0., 0., 0., 0.); bool bHas = false, bW = false; };

    TArray<float> Nums;             // in the order of GVolNums
    TArray<bool> HasNum;
    TArray<FPart> Colours, Vectors;  // in the order of GVolColours and GVolVectors
    float Scene[SceneCount] = {};
    FLinearColor Sun = FLinearColor::White, Sky = FLinearColor::White, Fog = FLinearColor::Black, FogSun = FLinearColor::Black;
    FLinearColor PaintSun = FLinearColor::Black, PaintBelt = FLinearColor::Black, PaintHigh = FLinearColor::Black, PaintHalo = FLinearColor::Black, PaintDisc = FLinearColor::Black;
    FLinearColor PaintStars = FLinearColor::Black, PaintMoon = FLinearColor::Black, PaintClouds = FLinearColor::Black, PaintLow = FLinearColor::Black;
    int32 DomeMap = 0;

    static const TCHAR* SceneKey(int32 I)
    {
        static const TCHAR* const Keys[] = {
            TEXT("SunPitch"), TEXT("SunYaw"), TEXT("SunIntensity"), TEXT("SunBounce"), TEXT("SunHaze"), TEXT("SkyIntensity"), TEXT("DomeIntensity"), TEXT("DomeAngle"),
            TEXT("FogDensity"), TEXT("FogMaxOpacity"), TEXT("VolumetricFogDistance"), TEXT("VolumetricFogStart"),
            TEXT("FogHigh"), TEXT("FogHighFalloff"), TEXT("FogNear"), TEXT("FogSunExponent"), TEXT("FogSunStart"), TEXT("SunUp"),
            TEXT("LocalLamps"), TEXT("Daylight"), TEXT("LobbyContrast"), TEXT("LobbyBias"), TEXT("LobbyGlow"),
            TEXT("SunSourceAngle"), TEXT("GlowYaw"), TEXT("MoonYaw"), TEXT("EyeHome")};
        static_assert(UE_ARRAY_COUNT(Keys) == SceneCount);
        return Keys[I];
    }

    // The clock keeps the sky light's own picture of the evening, where the night's look has another. "ClockSkyIntensity" and the like are for the clock alone.
    static float Number(const FLookPreset& Preset, const TCHAR* Key, float Default)
    {
        float Value = Default;
        if (!LookNum(Preset, *(FString(TEXT("Clock")) + Key), Value)) LookNum(Preset, Key, Value);
        return Value;
    }
    static FLinearColor Colour(const FLookPreset& Preset, const TCHAR* Key, const FLinearColor& Default)
    {
        const FString Own = FString(TEXT("Clock")) + Key;
        return FReferenceDay::Color(Preset, LookText(Preset, *Own) ? *Own : Key, Default);
    }
    static FPart Part(const FLookPreset& Preset, const TCHAR* Key)
    {
        FPart Out;
        TArray<float> Parts;
        if (!LookParts(Preset, Key, Parts)) return Out;
        Out.bHas = true;
        Out.bW = Parts.Num() == 4;
        Out.V = FVector4(Parts[0], Parts.Num() > 1 ? Parts[1] : Parts[0], Parts.Num() > 1 ? Parts[2] : Parts[0], Out.bW ? Parts[3] : 0.f);
        return Out;
    }

    // How bright a street is on the average at an hour whose preset has no EyeHome: what the renderer measures, so before the local exposure lifts the
    // shade. From thirty pictures of a day played through, and from what the log of a filmed day measured; palm.Eye.Home moves all of them.
    static float UsualHome(float Day) { return FMath::GetMappedRangeValueClamped(FVector2f(.3f, .95f), FVector2f(-1.5f, -.22f), Day); }

    static FLookNumbers Read(const FLookPreset& Preset, const FReferenceDay::FFogOwn& Own)
    {
        FLookNumbers Out;
        // What a preset does not say. The level's own numbers of its fog are read from it in the game and stand in no file.
        float Default[SceneCount] = {};
        Default[Daylight] = 1.f;
        Default[FogHigh] = Own.High;
        Default[FogHighFalloff] = Own.HighFalloff;
        Default[FogNear] = Own.Near;
        Default[FogSunExponent] = Own.SunExponent;
        Default[FogSunStart] = Own.SunStart;
        Default[SunSoft] = 1.f;
        constexpr float Unsaid = -1.e6f;
        Default[GlowYaw] = Default[MoonYaw] = Default[EyeHome] = Unsaid;
        for (const FVolNum& Each : GVolNums)
        {
            float Value = 0.f;
            Out.HasNum.Add(LookNum(Preset, Each.Key, Value));
            Out.Nums.Add(Value);
        }
        for (const FVolColour& Each : GVolColours) Out.Colours.Add(Part(Preset, Each.Key));
        for (const FVolVector& Each : GVolVectors) Out.Vectors.Add(Part(Preset, Each.Key));
        for (int32 I = 0; I < SceneCount; ++I) Out.Scene[I] = Number(Preset, SceneKey(I), Default[I]);
        for (const EScene Yaw : {GlowYaw, MoonYaw}) if (Out.Scene[Yaw] == Unsaid) Out.Scene[Yaw] = Out.Scene[SunYaw];
        if (Out.Scene[EyeHome] == Unsaid) Out.Scene[EyeHome] = UsualHome(Out.Scene[Daylight]);
        Out.Sun = Colour(Preset, TEXT("SunColor"), Out.Sun);
        Out.Sky = Colour(Preset, TEXT("SkyColor"), Out.Sky);
        Out.Fog = Colour(Preset, TEXT("FogColor"), Out.Fog);
        Out.FogSun = Colour(Preset, TEXT("FogSunColor"), Out.FogSun);
        Out.PaintSun = Colour(Preset, TEXT("HorizonSun"), Out.PaintSun);
        Out.PaintBelt = Colour(Preset, TEXT("HorizonBelt"), Out.PaintBelt);
        Out.PaintHigh = Colour(Preset, TEXT("HighSky"), Out.PaintHigh);
        Out.PaintHalo = Colour(Preset, TEXT("SunHalo"), Out.PaintHalo);
        Out.PaintDisc = Colour(Preset, TEXT("SunDisc"), Out.PaintDisc);
        Out.PaintStars = Colour(Preset, TEXT("Stars"), Out.PaintStars);
        Out.PaintMoon = Colour(Preset, TEXT("Moon"), Out.PaintMoon);
        Out.PaintClouds = Colour(Preset, TEXT("Clouds"), Out.PaintClouds);
        Out.PaintLow = Colour(Preset, TEXT("LowSky"), Out.PaintLow);
        Out.DomeMap = int32(Number(Preset, TEXT("DomeHDRI"), 0.f));
        return Out;
    }

    static FPart Mix(const FPart& A, const FPart& B, float T)
    {
        if (!A.bHas || !B.bHas) return A.bHas ? A : B;
        FPart Out;
        Out.bHas = true;
        Out.bW = A.bW && B.bW;
        Out.V = A.V + (B.V - A.V) * double(T);
        return Out;
    }

    // Half way between 8 and 1/8 is 1 for an eye and 4 for a sum: added up, a light that goes out stays bright for most of the way and then falls off a
    // cliff. The floor lets it reach 0.
    static float Stops(float A, float B, float T, float Floor = .02f)
    {
        return A == B || A < 0.f || B < 0.f ? FMath::Lerp(A, B, T) : FMath::Exp(FMath::Lerp(FMath::Loge(A + Floor), FMath::Loge(B + Floor), T)) - Floor;
    }
    static FLinearColor Stops(const FLinearColor& A, const FLinearColor& B, float T)
    {
        return FLinearColor(Stops(A.R, B.R, T), Stops(A.G, B.G, T), Stops(A.B, B.B, T), FMath::Lerp(A.A, B.A, T));
    }

    static FLookNumbers Mix(const FLookNumbers& A, const FLookNumbers& B, float T, bool bStops)
    {
        FLookNumbers Out = A;
        for (int32 I = 0; I < A.Nums.Num(); ++I)
        {
            Out.HasNum[I] = A.HasNum[I] || B.HasNum[I];
            Out.Nums[I] = !A.HasNum[I] ? B.Nums[I] : !B.HasNum[I] ? A.Nums[I] : FMath::Lerp(A.Nums[I], B.Nums[I], T);
        }
        for (int32 I = 0; I < A.Colours.Num(); ++I) Out.Colours[I] = Mix(A.Colours[I], B.Colours[I], T);
        for (int32 I = 0; I < A.Vectors.Num(); ++I) Out.Vectors[I] = Mix(A.Vectors[I], B.Vectors[I], T);
        for (int32 I = 0; I < SceneCount; ++I) Out.Scene[I] = FMath::Lerp(A.Scene[I], B.Scene[I], T);
        if (bStops) for (const EScene I : {SunIntensity, SkyIntensity}) Out.Scene[I] = Stops(A.Scene[I], B.Scene[I], T);
        const auto Light = [bStops, T](const FLinearColor& From, const FLinearColor& To) { return bStops ? Stops(From, To, T) : FMath::Lerp(From, To, T); };
        Out.Sun = FMath::Lerp(A.Sun, B.Sun, T);
        Out.Sky = FMath::Lerp(A.Sky, B.Sky, T);
        Out.Fog = Light(A.Fog, B.Fog);
        Out.FogSun = Light(A.FogSun, B.FogSun);
        Out.PaintSun = Light(A.PaintSun, B.PaintSun);
        Out.PaintBelt = Light(A.PaintBelt, B.PaintBelt);
        Out.PaintHigh = Light(A.PaintHigh, B.PaintHigh);
        Out.PaintHalo = Light(A.PaintHalo, B.PaintHalo);
        Out.PaintDisc = Light(A.PaintDisc, B.PaintDisc);
        Out.PaintStars = Light(A.PaintStars, B.PaintStars);
        Out.PaintMoon = Light(A.PaintMoon, B.PaintMoon);
        Out.PaintClouds = Light(A.PaintClouds, B.PaintClouds);
        Out.PaintLow = Light(A.PaintLow, B.PaintLow);
        return Out;
    }
};

struct FLookLive
{
    TMap<FString, FLookNumbers> Read;           // each preset once: it is text in the ini
    FString From, To;
    float Share = -1.f, Cloud = -1.f;
    float Daylight = 1.f, Home = 0.f;           // Home: EyeHome of the hour, for the exposure
    double Clock = 0., SunAt = -100., FogAt = -100., LampsAt = -100.;
    static constexpr int32 FogCount = 15;
    float FogShown[FogCount] = {};              // the numbers the fog was given last
    bool bFogShown = false;
    int32 LampNext = MAX_int32;             // behind the last: a round begins with the first goal
    float LampRound = -1.f;                     // the share of their own strength this round gives the lamps; below 0 no round has begun
    int32 DomeShown = -1;
    bool bSwapped = false;                      // on this leg the dome shows the picture of its far end
    float DomeAt = 0.f;                         // how far on this leg the dome was; the hours may be sent back
    float DomeClear = 1.f;                      // how much of the picture is there; what is missing the painted sky gives
    FLinearColor VeilRim = FLinearColor::Black, VeilHigh = FLinearColor::Black;
    TMap<int32, TSharedPtr<FStreamableHandle>> Pictures;        // of the dome, kept once they are here
    FVector CameraWas = FVector::ZeroVector, AheadWas = FVector::ForwardVector;
    int32 Turns = 0, Swaps = 0, Rounds = 0, Dark = -1, Cine = -1;
    bool bLampsOneByOne = false;
    FPalmSkyPaint Paint;

    // A number of a preset has changed: all of them are read anew and shown again.
    void Forget()
    {
        Read.Reset();
        Share = -1.f;
        bFogShown = false;
    }

    static FSoftObjectPath PicturePath(int32 Map)
    {
        const FString Asset = FString::Printf(TEXT("T_HDRI_%02d"), Map);
        return FSoftObjectPath(FString::Printf(TEXT("/Game/CityBeachStrip/HDRI/%s.%s"), *Asset, *Asset));
    }

    // The picture when it is in memory. When it is not, it is read beside the game, or at once if the caller cannot wait.
    UTextureCube* Picture(int32 Map, bool bAtOnce)
    {
        if (Map <= 0) return nullptr;
        TSharedPtr<FStreamableHandle>& Handle = Pictures.FindOrAdd(Map);
        if (!Handle) Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(PicturePath(Map));
        if (Handle && bAtOnce && !Handle->HasLoadCompleted()) Handle->WaitUntilComplete();
        return Handle && Handle->HasLoadCompleted() ? Cast<UTextureCube>(Handle->GetLoadedAsset()) : nullptr;
    }

    const FLookNumbers* Numbers(const TCHAR* Preset, const FReferenceDay& Day)
    {
        if (const FLookNumbers* Had = Read.Find(Preset)) return Had;
        const FLookPreset* Found = GLookSections.Find(Preset);
        return Found && LookText(*Found, TEXT("SunPitch")) ? &Read.Add(Preset, FLookNumbers::Read(*Found, Day.FogOwn)) : nullptr;
    }

    // How bright the pictures of the dome are beside each other, by eye: BlueDay and CloudDay need so much more of theirs for the same sky.
    static float PictureLight(int32 Map) { return Map == 9 ? .42f : Map == 8 ? .6f : 1.f; }

    // The plain sky that is as bright as a picture of the dome at the intensity 1, clouds and sun left out: along the horizon and high up.
    static bool Plain(int32 Map, FLinearColor& Rim, FLinearColor& High)
    {
        if (Map == 10) { Rim = FLinearColor(1.2f, 1.f, 1.25f); High = FLinearColor(.55f, .68f, 1.2f); return true; }
        if (Map == 9) { Rim = FLinearColor(.21f, .33f, .52f); High = FLinearColor(.01f, .03f, .1f); return true; }
        return false;
    }

    void MoveVolumes(FReferenceDay& Day, TArray<FKeptVolume>& Volumes, const FLookNumbers& N, float Grey)
    {
        for (FKeptVolume& Kept : Volumes)
        {
            APostProcessVolume* Volume = Kept.Volume.Get();
            if (!Volume) continue;
            FPostProcessSettings& S = Volume->Settings;
            // Only what the evening's look has laid hands on: that is what is put back at the end.
            for (const FKeptNum& Each : Kept.Nums)
                if (N.HasNum[Each.Index])
                    GVolNums[Each.Index].Ref(S) = FCString::Strcmp(GVolNums[Each.Index].Key, TEXT("ExposureBiasDelta")) == 0 ? Each.Was + N.Nums[Each.Index] : N.Nums[Each.Index];
            for (const FKeptColour& Each : Kept.Colours)
                if (const FLookNumbers::FPart& P = N.Colours[Each.Index]; P.bHas)
                    GVolColours[Each.Index].Ref(S) = FLinearColor(float(P.V.X), float(P.V.Y), float(P.V.Z), P.bW ? float(P.V.W) : Each.Was.A);
            for (const FKeptVector& Each : Kept.Vectors)
                if (const FLookNumbers::FPart& P = N.Vectors[Each.Index]; P.bHas)
                    GVolVectors[Each.Index].Ref(S) = FVector4(P.V.X, P.V.Y, P.V.Z, P.bW ? P.V.W : Each.Was.W);
            if (Grey > 0.f)
            {
                S.ColorSaturation.X *= 1.f - Grey;
                S.ColorSaturation.Y *= 1.f - Grey;
                S.ColorSaturation.Z *= 1.f - Grey;
            }
            // The lobby grades the same volume from these; without them the colours would jump at its door.
            for (FReferenceDay::FLobbyGrade& Grade : Day.Grades)
                if (Grade.Volume == Volume)
                {
                    Grade.Contrast = S.ColorContrast;
                    Grade.Bias = S.AutoExposureBias;
                    Grade.Glow = S.BloomIntensity;
                }
        }
        Day.LobbyContrast = N.Scene[FLookNumbers::LobbyContrast];
        Day.LobbyBias = N.Scene[FLookNumbers::LobbyBias];
        Day.LobbyGlow = N.Scene[FLookNumbers::LobbyGlow];
        Day.LobbyWeight = -1.f;         // Update writes it anew this frame
    }

    void MoveSun(FReferenceDay& Day, const FLookNumbers& A, const FLookNumbers& B, const FLookNumbers& N, float T, const FPalmLookMods& Mods, bool bCut, bool bPan)
    {
        using E = FLookNumbers;
        const float Calm = N.Scene[E::SunIntensity] * (1.f - .88f * Mods.Cloud);
        // Lightning comes with the moon's light, whose shadows are drawn already. Where neither sun nor moon shines a new light would have all of them to draw.
        const float Bolt = Mods.Flash > 0.f && Calm >= .02f ? Mods.Flash : 0.f, Goal = Calm + 5.f * Bolt;
        const auto Far = [](float Is, float Want) { return FMath::Abs(Is - Want) > .005f * FMath::Max(FMath::Abs(Want), .02f) || (Want == 0.f && Is != 0.f); };
        const float Ia = A.Scene[E::SunIntensity], Ib = B.Scene[E::SunIntensity];
        const double Wait = Mods.bRush ? .1 : FMath::Min(double(Mods.SunWait), bCut ? 1. : Mods.bRoof || bPan ? 4. : 60.);
        bool bAim = true;
        FRotator Aim(N.Scene[E::SunPitch], N.Scene[E::SunYaw], 0.);
        if (Ia < .02f && Ib < .02f) bAim = false;
        else if (Ia < .02f) Aim = FRotator(B.Scene[E::SunPitch], B.Scene[E::SunYaw], 0.);      // another body rises: it is in its place before it gives any light
        else if (Ib < .02f && FMath::Abs(A.Scene[E::SunPitch] - B.Scene[E::SunPitch]) > 10.f) Aim = FRotator(A.Scene[E::SunPitch], A.Scene[E::SunYaw], 0.);
        for (const TWeakObjectPtr<UDirectionalLightComponent>& Weak : Day.LiveSuns)
        {
            UDirectionalLightComponent* Sun = Weak.Get();
            if (!Sun) continue;
            // Setters that send a few numbers to the renderer. MarkRenderStateDirty and SetSpecularScale would throw every shadow away.
            // Four times brighter or darker from one picture to the next is a new scene to Lumen, which then lights all of it anew at once: a jump on every wall.
            const float Next = Mods.bGentle && !Mods.bNow && Bolt <= 0.f && Sun->Intensity > .01f ? FMath::Clamp(Goal, Sun->Intensity / 3.f, Sun->Intensity * 3.f) : Goal;
            if (Far(Sun->Intensity, Next)) Sun->SetIntensity(Next);
            if (const FColor Colour = (Bolt > 0.f ? FLinearColor(.8f, .88f, 1.f) : N.Sun).ToFColor(false); Colour != Sun->LightColor) Sun->SetLightFColor(Colour);
            if (Far(Sun->IndirectLightingIntensity, N.Scene[E::SunBounce])) Sun->SetIndirectLightingIntensity(N.Scene[E::SunBounce]);
            if (Far(Sun->VolumetricScatteringIntensity, N.Scene[E::SunHaze])) Sun->SetVolumetricScatteringIntensity(N.Scene[E::SunHaze]);
            // How soft the edges of its shadows are: one number for the renderer, no shadow is drawn anew for it.
            if (FMath::Abs(Sun->LightSourceAngle - N.Scene[E::SunSoft]) > .03f) Sun->SetLightSourceAngle(N.Scene[E::SunSoft]);
            if (!bAim) continue;
            // Every turn of the sun has all its shadows drawn anew, which is one long frame. Once a second that was a stutter, so the turns are saved up:
            // for a cut, where nobody notices it, for a fast turn of the camera, for a roof over it, or for the end of SunWait. Looking down is no such moment, shadows lie there.
            const FRotator Is = Sun->GetComponentRotation();
            const double Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Is.Vector(), Aim.Vector()), -1., 1.)));
            const bool bUnseen = Mods.bNow || Calm < .02f;
            if (bUnseen ? Off < .02 : Off < Mods.SunStep || Clock - SunAt < Wait) continue;
            Sun->SetWorldRotation(FRotator(Aim.Pitch, Aim.Yaw, Is.Roll));
            SunAt = Clock;
            ++Turns;
            PalmCity::Did(TEXT("sun turned"));
        }
    }

    void MoveSky(FReferenceDay& Day, const FLookNumbers& N, const FPalmLookMods& Mods)
    {
        using E = FLookNumbers;
        // A sky full of clouds gives nearly as much light as a clear one, and no colour of the evening's.
        const float Goal = N.Scene[E::SkyIntensity] * (1.f - (Mods.bHours ? .12f : .3f) * Mods.Cloud) + .8f * Mods.Flash;
        const FLinearColor Colour = FMath::Lerp(N.Sky, FLinearColor(.82f, .9f, 1.f), (Mods.bHours ? .85f : .5f) * Mods.Cloud);
        for (const TWeakObjectPtr<USkyLightComponent>& Weak : Day.LiveSkies)
            if (USkyLightComponent* Sky = Weak.Get())
            {
                Sky->SetIntensity(Goal);
                Sky->SetLightColor(Colour);
            }
        const float Light = N.Fog.GetLuminance() * .8f, Clear = 1.f - Mods.Cloud, Thick = Mods.bGolden ? Mods.Cloud : 0.f;       // the plainer hours leave the higher fog and the start alone
        const FLinearColor Fog = FMath::Lerp(N.Fog, FLinearColor(.86f * Light, .97f * Light, 1.12f * Light), (Mods.bHours ? .9f : .6f) * Mods.Cloud);
        const FLinearColor Glow = N.FogSun * Clear;
        // The renderer ends the volume at the start and the distance together. Its first centimetres would end before the nearest slice begins: none of either then.
        const bool bDeep = N.Scene[E::FogFar] >= 60.f;
        const float Want[] = {Fog.R, Fog.G, Fog.B, Glow.R, Glow.G, Glow.B, N.Scene[E::FogDensity] * (1.f + 1.6f * Mods.Cloud), FMath::Min(1.f, N.Scene[E::FogMaxOpacity] * (1.f + .5f * Mods.Cloud)),
            N.Scene[E::FogHigh] * (1.f + .8f * Thick), N.Scene[E::FogHighFalloff], N.Scene[E::FogNear] * (1.f - Thick), N.Scene[E::FogSunExponent], N.Scene[E::FogSunStart],
            bDeep ? N.Scene[E::FogFar] : 0.f, bDeep ? N.Scene[E::FogStart] : 0.f};
        static_assert(UE_ARRAY_COUNT(Want) == FogCount);
        // The fog has no such setters: every change makes its proxy anew. So only when a number is another one, as it is for hours on end at night, and
        // five times a second at most, which is smooth enough for a thing this slow.
        bool bOther = !bFogShown;
        for (int32 I = 0; I < FogCount; ++I) bOther |= FMath::Abs(Want[I] - FogShown[I]) > .004f * FMath::Max(FMath::Abs(Want[I]), FMath::Abs(FogShown[I]));
        if (!bOther || (!Mods.bNow && Clock - FogAt < (Mods.bRush ? .05 : .2))) return;
        for (int32 I = 0; I < FogCount; ++I) FogShown[I] = Want[I];
        bFogShown = true;
        FogAt = Clock;
        for (const TWeakObjectPtr<UExponentialHeightFogComponent>& Weak : Day.LiveFogs)
            if (UExponentialHeightFogComponent* Haze = Weak.Get())
            {
                Haze->FogInscatteringLuminance = Fog;
                Haze->DirectionalInscatteringLuminance = Glow;
                Haze->FogDensity = Want[6];
                Haze->FogMaxOpacity = Want[7];
                Haze->SecondFogData.FogDensity = Want[8];
                Haze->SecondFogData.FogHeightFalloff = Want[9];
                Haze->StartDistance = Want[10];
                Haze->DirectionalInscatteringExponent = Want[11];
                Haze->DirectionalInscatteringStartDistance = Want[12];
                Haze->VolumetricFogDistance = Want[13];
                Haze->VolumetricFogStartDistance = Want[14];
                Haze->MarkRenderStateDirty();
            }
    }

    // The dome's material mixes no two pictures, so between them there is one hard change. It waits for a moment in which nobody sees the sky.
    void MoveDome(FReferenceDay& Day, const FLookNumbers& A, const FLookNumbers& B, float T, const FPalmLookMods& Mods, bool bHidden)
    {
        using E = FLookNumbers;
        // A look that was laid on anew has its own picture on the dome, whatever the hour is: the first time the right one is there at once.
        const bool bNow = Mods.bNow || DomeShown < 0;
        if (DomeShown < 0) DomeShown = Day.DomePicture > 0 ? Day.DomePicture : A.DomeMap;
        const bool bTwo = A.DomeMap != B.DomeMap;
        const bool bUnseen = bNow || bHidden;
        // Sent back over the middle it takes the near end's picture again. Only on the way back: L may start its rush on a leg that has changed early, unseen.
        const bool bBack = T < DomeAt;
        DomeAt = T;
        if (bTwo && bBack) Picture(A.DomeMap, false);
        if (bTwo && bSwapped && bBack && T < .5f) bSwapped = false;
        if (bTwo && !bSwapped && T > (bNow || Mods.bRush ? .5f : .25f) && (bUnseen || T > (Mods.bRush ? .5f : .85f)) && Picture(B.DomeMap, bNow)) bSwapped = true;
        if (bTwo && T > .02f) Picture(B.DomeMap, false);
        const FLookNumbers& Owner = bTwo && !bSwapped ? A : B;
        int32 Want = Owner.DomeMap;
        UTextureCube* Map = Want != DomeShown ? Picture(Want, bNow) : nullptr;
        if (Want != DomeShown && !Map) Want = DomeShown;        // not here yet
        const float Light = FMath::Exp(FMath::Lerp(FMath::Loge(FMath::Max(A.Scene[E::DomeIntensity] * PictureLight(A.DomeMap), .001f)),
            FMath::Loge(FMath::Max(B.Scene[E::DomeIntensity] * PictureLight(B.DomeMap), .001f)), T));
        const float Intensity = Light / PictureLight(Want) * (1.f - .5f * Mods.Cloud) * (1.f + 1.5f * Mods.Flash) + .5f * Mods.Flash;
        // One picture for the whole leg, but the sun in it goes on round the sky with the one that gives the light.
        const float Angle = bTwo ? Owner.Scene[E::DomeAngle] + Owner.Scene[E::SunYaw] - FMath::Lerp(A.Scene[E::SunYaw], B.Scene[E::SunYaw], T) : FMath::Lerp(A.Scene[E::DomeAngle], B.Scene[E::DomeAngle], T);
        for (const TWeakObjectPtr<UMaterialInstanceDynamic>& Weak : Day.LiveDomes)
            if (UMaterialInstanceDynamic* Dome = Weak.Get())
            {
                Dome->SetScalarParameterValue(TEXT("Intensity"), Intensity);
                Dome->SetScalarParameterValue(TEXT("HDRI_Angle"), Angle);
                if (Map) Dome->SetTextureParameterValue(TEXT("HDRI_Map"), Map);
            }
        if (Map)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_WEATHER sky picture=%d was=%d share=%.2f unseen=%d"), Want, DomeShown, T, bUnseen ? 1 : 0);
            DomeShown = Want;
            ++Swaps;
            PalmCity::Did(TEXT("sky picture"));
        }
    }

    // The same with the painted sky's help, so that it may be looked at all the while: the picture goes out and a plain sky of its colours stands in for it,
    // which turns into the colours of the other picture, and out of that the other one comes up.
    bool VeilDome(FReferenceDay& Day, const FLookNumbers& A, const FLookNumbers& B, float T, const FPalmLookMods& Mods, float DeltaSeconds)
    {
        using E = FLookNumbers;
        FLinearColor RimA, RimB, HighA, HighB;
        if (!Mods.bVeil || !Plain(A.DomeMap, RimA, HighA) || !Plain(B.DomeMap, RimB, HighB))
        {
            DomeClear = 1.f;
            VeilRim = VeilHigh = FLinearColor::Black;
            return false;
        }
        const bool bNow = Mods.bNow || DomeShown < 0, bTwo = A.DomeMap != B.DomeMap;
        if (DomeShown < 0) DomeShown = Day.DomePicture > 0 ? Day.DomePicture : A.DomeMap;
        if (bTwo && T > .02f) Picture(B.DomeMap, false);
        const FLookNumbers& Owner = bTwo && T < .5f ? A : B;
        UTextureCube* Map = Owner.DomeMap != DomeShown ? Picture(Owner.DomeMap, bNow) : nullptr;
        const bool bRight = Owner.DomeMap == DomeShown || (bNow && Map);
        const float Goal = !bRight ? 0.f : bTwo ? FMath::SmoothStep(.012f, .11f, FMath::Abs(T - .5f)) : 1.f;
        DomeClear = bNow ? Goal : FMath::FInterpConstantTo(DomeClear, Goal, DeltaSeconds, Mods.bRush ? 10.f : 1.5f);
        if (Map && !bNow && DomeClear > .04f) Map = nullptr;        // it is still seen
        const int32 Was = DomeShown;
        if (Map) DomeShown = Owner.DomeMap;
        // MoveDome goes on from here when the painted sky is switched off half way.
        bSwapped = bTwo && DomeShown == B.DomeMap;
        DomeAt = T;
        // As bright as each other, so that neither gets brighter on the way to a change.
        const auto Even = [](int32 Which) { return Which == 9 ? .19f : 1.f; };
        const float Light = FMath::Exp(FMath::Lerp(FMath::Loge(FMath::Max(A.Scene[E::DomeIntensity] * Even(A.DomeMap), .001f)), FMath::Loge(FMath::Max(B.Scene[E::DomeIntensity] * Even(B.DomeMap), .001f)), T));
        const float Dim = (1.f - .5f * Mods.Cloud) * (1.f + 1.5f * Mods.Flash);
        const FLookNumbers& Mine = DomeShown == A.DomeMap ? A : B;
        const float Angle = bTwo ? Mine.Scene[E::DomeAngle] + Mine.Scene[E::SunYaw] - FMath::Lerp(A.Scene[E::SunYaw], B.Scene[E::SunYaw], T) : FMath::Lerp(A.Scene[E::DomeAngle], B.Scene[E::DomeAngle], T);
        for (const TWeakObjectPtr<UMaterialInstanceDynamic>& Weak : Day.LiveDomes)
            if (UMaterialInstanceDynamic* Dome = Weak.Get())
            {
                Dome->SetScalarParameterValue(TEXT("Intensity"), (Light / Even(DomeShown) * Dim + .5f * Mods.Flash) * DomeClear);
                Dome->SetScalarParameterValue(TEXT("HDRI_Angle"), Angle);
                if (Map) Dome->SetTextureParameterValue(TEXT("HDRI_Map"), Map);
            }
        const float Gone = (1.f - DomeClear) * Dim * Light;
        VeilRim = FMath::Lerp(RimA * (1.f / Even(A.DomeMap)), RimB * (1.f / Even(B.DomeMap)), T) * Gone;
        VeilHigh = FMath::Lerp(HighA * (1.f / Even(A.DomeMap)), HighB * (1.f / Even(B.DomeMap)), T) * Gone;
        if (Map)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_WEATHER sky picture=%d was=%d share=%.2f unseen=%d veil=1 clear=%.2f"), DomeShown, Was, T, bNow ? 1 : 0, DomeClear);
            ++Swaps;
            PalmCity::Did(TEXT("sky picture"));
        }
        return true;
    }

    void MovePaint(const FLookNumbers& N, const FPalmLookMods& Mods)
    {
        using E = FLookNumbers;
        const float Clear = 1.f - .85f * Mods.Cloud;
        Paint.Sun = N.PaintSun * Clear;
        Paint.Belt = N.PaintBelt * Clear + FLinearColor(.35f, .4f, .6f) * Mods.Flash;
        Paint.High = N.PaintHigh * Clear + FLinearColor(.12f, .14f, .22f) * Mods.Flash + VeilHigh;
        Paint.Veil = VeilRim;
        Paint.Halo = N.PaintHalo * (Clear * Clear);
        // The other pictures have a sun of their own, at another place. And it is out before all of it is under the sea, which may let light through.
        Paint.Disc = DomeShown == 10 ? N.PaintDisc * (DomeClear * FMath::Max(0.f, 1.f - 1.5f * Mods.Cloud) * FMath::Clamp((N.Scene[E::SunUp] + 1.6f) / 1.2f, 0.f, 1.f)) : FLinearColor::Black;
        Paint.Stars = N.PaintStars * FMath::Max(0.f, 1.f - 1.4f * Mods.Cloud);
        Paint.Moon = N.PaintMoon * FMath::Max(0.f, 1.f - 1.2f * Mods.Cloud);
        Paint.Clouds = N.PaintClouds * Clear;
        Paint.Low = N.PaintLow * Clear;
        Paint.SunYaw = N.Scene[E::GlowYaw] + 180.f;
        Paint.MoonYaw = N.Scene[E::MoonYaw] + 180.f;
        Paint.SunUp = N.Scene[E::SunUp];
    }

    // What one lamp gives while the whole of them is at Round. By day all give the same little, at night the same; between the two each has a moment of its own
    // for the step from one to the other, by where it stands, and one in ten flickers before it burns.
    float LampShare(const ULocalLightComponent& Light, float Round, bool bOneByOne) const
    {
        constexpr float Day = .32f, Full = .94f;
        if (!bOneByOne || Round <= Day || Round >= Full) return Round;
        const FVector At = Light.GetComponentLocation();
        const uint32 Hash = GetTypeHash(FIntVector(FMath::RoundToInt32(At.X / 50.), FMath::RoundToInt32(At.Y / 50.), 0));
        const float Moment = float(Hash % 1009u) / 1009.f * .92f, Gone = (Round - Day) / (Full - Day) - Moment;
        if (Gone <= 0.f) return Day;
        if (Gone < .015f && Hash / 1009u % 10u == 0u && (Rounds & 1)) return Day;
        return Full;
    }

    // Some 740 lamps: a round goes through them a few at a time, and all lamps of a round are told the same share.
    void MoveLamps(FReferenceDay& Day, float Goal, const FPalmLookMods& Mods)
    {
        const int32 Count = Day.LampOrder.Num();
        if (Mods.bOneByOne != bLampsOneByOne)
        {
            bLampsOneByOne = Mods.bOneByOne;
            if (LampRound >= 0.f) { LampRound = -1.f; LampNext = MAX_int32; }
        }
        if (LampNext >= Count)
        {
            if (LampRound >= 0.f && (FMath::Abs(Goal - LampRound) < .004f * FMath::Max(Goal, .05f) || (!Mods.bNow && Clock - LampsAt < (Mods.bRush ? .1 : .5)))) return;
            LampNext = 0;
            LampRound = Goal;
            LampsAt = Clock;
            Day.LocalLamps = Goal;      // for a level that comes in later
            ++Rounds;
        }
        const int32 End = Mods.bNow ? Count : FMath::Min(Count, LampNext + (Mods.bRush ? 128 : 32));
        for (; LampNext < End; ++LampNext)
        {
            ULocalLightComponent* Light = Day.LampOrder[LampNext].Get();
            FReferenceDay::FLamp* Lamp = Light ? Day.Lamps.Find(Day.LampOrder[LampNext]) : nullptr;
            if (!Lamp || Light->Intensity != Lamp->Now) continue;
            Light->SetIntensity(Lamp->Own * LampShare(*Light, LampRound, Mods.bOneByOne));
            Lamp->Now = Light->Intensity;
        }
        if (Count == 0) LampRound = Goal;
    }

    bool Step(UWorld& World, FReferenceDay& Day, TArray<FKeptVolume>& Volumes, const TCHAR* InFrom, const TCHAR* InTo, float InShare, const FPalmLookMods& Mods, float DeltaSeconds)
    {
        if (const int32 Want = (CVarCineLight.GetValueOnGameThread() != 0 ? 1 : 0) + (CVarEveningLight.GetValueOnGameThread() != 0 ? 2 : 0); Want != Cine)
        {
            if (Cine >= 0) Forget();
            Cine = Want;
            UE_LOG(LogTemp, Display, TEXT("PALM_CINELIGHT on=%d"), Cine & 1);
            UE_LOG(LogTemp, Display, TEXT("PALM_EVENINGLIGHT on=%d"), Cine >> 1);
        }
        if (!Numbers(InFrom, Day) || !Numbers(InTo, Day)) return false;
        const FLookNumbers& A = *Read.Find(InFrom);
        const FLookNumbers& B = *Read.Find(InTo);
        Clock += DeltaSeconds;
        if (From != InFrom || To != InTo)
        {
            From = InFrom;
            To = InTo;
            bSwapped = false;
            DomeAt = 0.f;
            Share = -1.f;
        }
        const float T = FMath::Clamp(InShare, 0.f, 1.f);
        const bool bSame = T == Share && Mods.Cloud == Cloud && !Mods.bNow;
        Share = T;
        Cloud = Mods.Cloud;
        Day.bMoved = true;
        const FLookNumbers N = FLookNumbers::Mix(A, B, T, Mods.bHours);
        Daylight = Day.Daylight = N.Scene[FLookNumbers::Daylight];
        Home = N.Scene[FLookNumbers::EyeHome];
        if (!bSame) MoveVolumes(Day, Volumes, N, .12f * Mods.Cloud);
        bool bCut = false, bDown = false, bPan = false;
        if (const APlayerController* PC = World.GetFirstPlayerController(); PC && PC->PlayerCameraManager)
        {
            const FVector Camera = PC->PlayerCameraManager->GetCameraLocation();
            bCut = FVector::DistSquared(Camera, CameraWas) > FMath::Square(1500.);
            bDown = PC->PlayerCameraManager->GetCameraRotation().GetNormalized().Pitch < -28.;
            CameraWas = Camera;
            // Everything runs across the picture at more than fifty degrees a second: a shadow that is a hand's breadth further is not seen.
            const FVector Ahead = PC->PlayerCameraManager->GetCameraRotation().Vector();
            bPan = Mods.bPanHides && DeltaSeconds > .001f && FVector::DotProduct(Ahead, AheadWas) < FMath::Cos(FMath::DegreesToRadians(FMath::Min(50. * DeltaSeconds, 60.)));
            AheadWas = Ahead;
        }
        MoveSun(Day, A, B, N, T, Mods, bCut, bPan);
        MoveSky(Day, N, Mods);
        if (!VeilDome(Day, A, B, T, Mods, DeltaSeconds)) MoveDome(Day, A, B, T, Mods, bCut || bDown || Mods.bRoof);
        MovePaint(N, Mods);
        MoveLamps(Day, N.Scene[FLookNumbers::LocalLamps], Mods);
        return true;
    }
};
