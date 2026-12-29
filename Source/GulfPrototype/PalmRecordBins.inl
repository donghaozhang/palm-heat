// The record shop already has its own material and light. Give that material
// a compact layout with full-size sleeves without adding sections or draws.
// All positions here are atlas texels. Originals stay intact for other shops.
struct FRecordPrint
{
    PalmPicture::FSizes Ink, Bumps, Mask;
    int32 Used = 0;

    static FIntPoint Cell(int32 I)
    {
        return I < 16 ? FIntPoint((I % 8) * 128, 768 + (I / 8) * 128)
                      : FIntPoint(512 + (I % 4) * 128, ((I - 16) / 4) * 128);
    }

    void Page(const PalmPicture::FSizes& Source, PalmPicture::FSizes& Target, PalmShopPrints::FSheet& Sheet)
    {
        const int32 Scale = DepthSide / Source.W, Width = Source.W / 2;
        TArray<FColor> Pixels;
        Pixels.SetNumUninitialized(Width * Width);
        const uint8* From = Source.Mips[0].GetData();
        const auto Copy = [&](int32 X, int32 Y, int32 W, int32 H, int32 ToX, int32 ToY)
        {
            for (int32 Row = 0; Row < H / Scale; ++Row)
                FMemory::Memcpy(&Pixels[(ToY / Scale + Row) * Width + ToX / Scale],
                    From + ((Y / Scale + Row) * Source.W + X / Scale) * sizeof(FColor), W / Scale * sizeof(FColor));
        };
        Copy(0, 0, 1024, 1024, 0, 0);
        Copy(768, 1152, 512, 256, 256, 256); // localized sign
        for (int32 I = 0; I < 24; ++I)
        {
            const FIntPoint To = Cell(I);
            if (Scale == 1) Sheet.Put(Pixels, Width, FIntRect(To.X, To.Y, To.X + 128, To.Y + 128), I % 8 * 128, I / 8 * 128);
            else Copy(768 + I % 8 * 128, 1408, 128, 128, To.X, To.Y); // keep paper grain and gloss
        }
        PalmPicture::Shrink(MoveTemp(Pixels), Width, Width, Source.Use, Target);
    }

    void Press(TArray<FPalmCast>& Models, const PalmPicture::FSizes& Paint,
        const PalmPicture::FSizes& Relief, const PalmPicture::FSizes& Surface)
    {
        PalmShopPrints::FSheet Sheet;
        if (!Sheet.Open()) return;
        // Validate every mapping before touching the geometry. In case of a
        // missing or newer asset set, the common material is still usable.
        struct FRemap
        {
            FMeshDescription* Shape = nullptr;
            TArray<TPair<FVertexInstanceID, FVector2f>> Map;
        };
        TArray<FRemap> Changes;
        int32 Count = 0;
        for (int32 K = 0; K < Models.Num(); ++K)
        {
            const int32 Kind = DepthShape(K);
            if (Kind != Shop::FloorDark && Kind != Shop::WallPlum && Kind != Shop::SignRecords &&
                Kind != Shop::CoverWall && Kind != Shop::RecordBin && Kind != Shop::DeckRecords) continue;
            FRemap& Edit = Changes.AddDefaulted_GetRef();
            Edit.Shape = Models[K].Shape.Get();
            if (!Edit.Shape) return;
            FStaticMeshAttributes Attr(*Edit.Shape);
            const auto UV = Attr.GetVertexInstanceUVs();
            int32 Corners = 0;
            for (const FVertexInstanceID V : Edit.Shape->VertexInstances().GetElementIDs())
            {
                FVector2f At = UV.Get(V, 0) * 2048.f;
                if (At.X > 768.f && At.X < 1792.f && At.Y > 1408.f && At.Y < 1536.f)
                {
                    // Four independent corners per sleeve in kit.py, including
                    // both restocked variants. Consecutive titles never repeat.
                    const int32 Title = ((Corners / 4) * 7 + K * 5) % 24;
                    const FIntPoint To = Cell(Title);
                    const float U = FMath::Fmod(At.X, 128.f), W = At.Y - 1408.f;
                    if (FMath::Abs(FMath::Abs(U - 64.f) - 63.f) > .1f ||
                        FMath::Abs(FMath::Abs(W - 64.f) - 63.f) > .1f) return;
                    At = FVector2f(To.X + U, To.Y + W);
                    ++Corners;
                }
                else if (At.X > 768.f && At.X < 1280.f && At.Y > 1152.f && At.Y < 1408.f)
                    At -= FVector2f(512.f, 896.f);
                else if (!((At.Y < 256.f && At.X < 512.f) || (At.Y < 512.f && At.X < 256.f) ||
                    (At.Y > 512.f && At.Y < 768.f && At.X < 768.f))) return;
                Edit.Map.Emplace(V, At / 1024.f);
            }
            if (Corners % 4) return;
            Count += Corners / 4;
        }
        if (!Count) return;
        Page(Paint, Ink, Sheet);
        Page(Relief, Bumps, Sheet);
        Page(Surface, Mask, Sheet);
        for (const FRemap& Edit : Changes)
        {
            FStaticMeshAttributes Attr(*Edit.Shape);
            auto UV = Attr.GetVertexInstanceUVs();
            for (const auto& Pair : Edit.Map) UV.Set(Pair.Key, 0, Pair.Value);
        }
        Used = Count;
        UE_LOG(LogTemp, Display, TEXT("PALM_SHOP_PRINT sleeves=%d titles=24 shapes=%d"), Count, Changes.Num());
    }
};
