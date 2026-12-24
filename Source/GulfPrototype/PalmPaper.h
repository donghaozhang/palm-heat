#pragma once

#include "CoreMinimal.h"
#include "Tasks/Task.h"

class UMaterialInstanceDynamic;
class UTexture2D;
class UWorld;

// Words on a board: one line above the other on one picture, each in its own colours, for shop signs and banners.
struct FPalmPaperLine { FString Text; FLinearColor Ink = FLinearColor::White, Paper = FLinearColor::Black; };

struct FPalmPaper
{
    /** Draws them and reads the picture back; the graphics card is waited for, once. The smaller copies are then made in the background. */
    bool Draw(UWorld& World, TConstArrayView<FPalmPaperLine> Lines, FIntPoint LineSize);
    bool IsReady() const { return Work.IsValid() && Work.IsCompleted(); }
    /** Once it is ready. Keep it in a UPROPERTY. Line I is between I / Lines and (I + 1) / Lines of its height. */
    UTexture2D* Finish();
    /** It shines by itself, so many times as bright as the colours are. Not for many of a shape at once: the material does not take that. */
    static UMaterialInstanceDynamic* Skin(UObject* Outer, UTexture2D* Picture, float Glow);

private:
    struct FPicture { FIntPoint Size = FIntPoint::ZeroValue; TArray<TArray<FColor>> Mips; };
    TSharedPtr<FPicture, ESPMode::ThreadSafe> Picture;
    UE::Tasks::FTask Work;
};
