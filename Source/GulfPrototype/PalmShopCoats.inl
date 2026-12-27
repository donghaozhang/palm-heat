// Included in PalmFrontArt after all the drawn details and their gradients
// have been painted. A new tint samples another patch of the same wall.
namespace
{
void DressRender(FSheets& Into, const PalmCoastSurface::FMaps& Wall, EPalmSkin Skin)
{
    using namespace PalmCoastSurface;
    const FIntRect Is = Cell(Skin);
    const int32 OffsetX = (int32(Skin)*311+37) % Input;
    const int32 OffsetY = (int32(Skin)*149+17) % Input;
    const bool Base = Skin==EPalmSkin::Cast || Skin==EPalmSkin::DarkCast;
    // One scan is four metres square. A metre on a pastel wall uses
    // one quarter of each axis. Feather marks at the boundary into the
    // existing seamless finish, including the mip gutters.
    for (int32 Y = 0; Y < Is.Height(); ++Y)
        for (int32 X = 0; X < Is.Width(); ++X)
        {
            const int32 U = OffsetX + X*256/Is.Width(), V = OffsetY + Y*256/Is.Height();
            const int32 At = (Is.Min.Y+Y)*Side + Is.Min.X+X;
            const int32 Edge = FMath::Min(FMath::Min(X,Is.Width()-1-X), FMath::Min(Y,Is.Height()-1-Y));
            const float Blend = FMath::SmoothStep(0.f, 12.f, float(Edge));
            const FVector3f A = FMaps::Mean(Wall.Arm,U,V);
            const FVector3f C = FMaps::Mean(Wall.Colour,U,V);
            const FVector3f N = FMaps::Mean(Wall.Normal,U,V);
            FColor& Paint = Into.Colour.Px[At];
            FColor& Bump = Into.Bumps.Px[At];
            FColor& Shine = Into.Shine.Px[At];
            const float Light = (C.X + 2.f*C.Y + C.Z)*.25f;
            // Preserve the tenant's original paint. Chips show the warmer
            // substrate, independent of whether the whole facade is green.
            const float Gain = FMath::Clamp((Light-161.f)*.0052f,-.43f,.106f) + (A.X-247.f)*.00087f;
            const float Worn = FMath::Clamp((150.f-Light)*.014f,0.f,.61f);
            const float Amount = (Base ? .99f : .87f) * Blend;
            auto Coat = [&](uint8 Old, float Raw)
            {
                const float New = FMath::Lerp(Old*(1.f+Gain),Raw*.8f,Worn);
                return Byte(FMath::Lerp(float(Old),New,Amount));
            };
            Paint.R=Coat(Paint.R,C.X);
            Paint.G=Coat(Paint.G,C.Y);
            Paint.B=Coat(Paint.B,C.Z);
            Bump=PackNormal((Bump.R-128.f)+(N.X-127.5f)*Amount*1.4f,
                (Bump.G-128.f)+(N.Y-127.5f)*Amount*1.4f);
            Shine.G=Byte(FMath::Lerp(float(Shine.G),A.X,.69f*Amount));
            Shine.A=Byte(FMath::Lerp(float(Shine.A),235.f-A.Y,.64f*Amount));
        }
}

void DressShutter(FSheets& Into, const PalmCoastSurface::FMaps& Steel, EPalmSkin Skin, FColor Tint)
{
    using namespace PalmCoastSurface;
    const FIntRect Is = Cell(Skin);
    const int32 Change = int32(Skin)-int32(EPalmSkin::Shutter);
    // The scan has 31 slats over 1.8 m. Use 17 complete slats for
    // a metre. Replacing the old corrugation avoids a second rhythm
    // beating against the first when the door recedes down the street.
    constexpr int32 Span = (Input*17+15)/31;
    for (int32 Y = -Rim; Y < Is.Height()+Rim; ++Y)
        for (int32 X = -Rim; X < Is.Width()+Rim; ++X)
        {
            const int32 U = 157*Change + Round(X,Is.Width())*Span/Is.Width();
            const int32 V = 113*Change + Round(Y,Is.Height())*Span/Is.Height();
            const FVector3f A = FMaps::Mean(Steel.Arm,U,V);
            const FVector3f C = FMaps::Mean(Steel.Colour,U,V);
            const FVector3f N = FMaps::Mean(Steel.Normal,U,V);
            const int32 At = (Is.Min.Y+Y)*Side + Is.Min.X+X;
            const float Light = (C.X + 2.f*C.Y + C.Z)*.25f;
            const float Gain = FMath::Clamp(.89f+(Light-81.f)*.0095f,.33f,1.2f);
            const float Rust = FMath::Clamp(.10f + (C.X-C.Z-23.f)*.014f,.06f,.66f);
            auto Shade = [&](uint8 Old, float Raw) { return Byte(FMath::Lerp(Old*Gain,Raw*1.17f,Rust)); };
            Into.Colour.Px[At] = FColor(Shade(Tint.R,C.X),Shade(Tint.G,C.Y),Shade(Tint.B,C.Z),255);
            Into.Bumps.Px[At] = PackNormal(N.X-127.5f,N.Y-127.5f,N.Z-127.5f);
            FColor Out = Response(A,44.f,.88f);
            Out.R = Byte(24.f+38.f*(1.f-Rust));
            Into.Shine.Px[At] = Out;
        }
}

void ScannedFronts(FSheets& Into)
{
    const double Begin = FPlatformTime::Seconds();
    bool Brick=false, Metal=false;
    {
        PalmCoastSurface::FMaps Wall;
        Brick=Wall.Read(TEXT("preconcrete_wall_001"));
        if (Brick)
        {
            const EPalmSkin Sections[] = { EPalmSkin::Cream,EPalmSkin::Pink,EPalmSkin::Mint,EPalmSkin::Sky,
                EPalmSkin::Butter,EPalmSkin::Peach,EPalmSkin::White,EPalmSkin::Grey,EPalmSkin::Cast,EPalmSkin::DarkCast };
            ParallelFor(UE_ARRAY_COUNT(Sections),[&](int32 K) { DressRender(Into,Wall,Sections[K]); },
                EParallelForFlags::BackgroundPriority);
        }
    }
    {
        PalmCoastSurface::FMaps Steel;
        Metal=Steel.Read(TEXT("rusty_metal_shutter_02"));
        if (Metal)
        {
            DressShutter(Into,Steel,EPalmSkin::Shutter,FColor(155,163,166));
            DressShutter(Into,Steel,EPalmSkin::GreenShutter,FColor(62,127,110));
            DressShutter(Into,Steel,EPalmSkin::CoralShutter,FColor(201,100,80));
        }
    }
    UE_LOG(LogTemp,Display,TEXT("PALM_COAST_SCAN plaster=%d shutters=%d ms=%.1f"),
        Brick?10:0,Metal?3:0,(FPlatformTime::Seconds()-Begin)*1000.);
}
}
