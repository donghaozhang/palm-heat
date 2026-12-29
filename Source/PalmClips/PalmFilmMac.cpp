#include "PalmFilm.h"

#include "Widgets/SWindow.h"

#if PLATFORM_MAC

#include "AudioDevice.h"
#include "CommonRenderResources.h"
#include "Containers/Queue.h"
#include "Engine/Engine.h"
#include "Framework/Application/SlateApplication.h"
#include "GlobalShader.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "IMetalDynamicRHI.h"
#include "ISubmixBufferListener.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Modules/ModuleManager.h"
#include "PipelineStateCache.h"
#include "RHIStaticStates.h"
#include "RendererInterface.h"
#include "RenderingThread.h"
#include "ScreenRendering.h"
#include "Slate/SlateViewportProvider.h"

#include <atomic>

#include "Apple/PreAppleSystemHeaders.h"
#import <AVFoundation/AVFoundation.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <Metal/Metal.h>
#import <VideoToolbox/VideoToolbox.h>
#include "Apple/PostAppleSystemHeaders.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmFilm, Display, All);

namespace
{

constexpr int32 Ticks = 90000;          // a second, in the times of the files
constexpr int32 SheetCount = 6;         // two are drawn on, two are with the encoder, two to spare

std::atomic<double> SoundMoment{0.};    // where the next sound belongs, if somebody has said it

/** One picture on its way from the graphics processor to the encoder. Both work on the same memory, so nothing is ever copied back. */
struct FSheet
{
    enum EState : uint8 { Blank, Drawn, Coding };
    CVPixelBufferRef Pixels = nullptr;
    FTextureRHIRef Texture;
    FGPUFenceRHIRef Fence;
    double When = 0.;
    std::atomic<uint8> State{Blank};
};

/** A compressed picture or a block of sound, the way the system takes it for a file. Whoever holds one has retained the sample. */
struct FPiece
{
    CMSampleBufferRef Sample = nullptr;
    double When = 0.;
    bool bSound = false, bKey = false;
};

/** One file. Lives on a queue of its own, since a slow disk may keep it waiting. */
class FFile
{
public:
    explicit FFile(double InZero) : Zero(InZero) {}

    void Start(const FString& InPath, const TArray<FPiece>& Pieces, bool bWithSound)
    {
        Path = InPath; Part = FPaths::Combine(FPaths::GetPath(InPath), TEXT(".") + FPaths::GetCleanFilename(InPath) + TEXT(".part"));
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
        IFileManager::Get().Delete(*Part, false, true, true);
        const FPiece* Picture = Pieces.FindByPredicate([](const FPiece& Each) { return !Each.bSound; });
        NSError* Error = nil;
        Writer = [[AVAssetWriter alloc] initWithURL:[NSURL fileURLWithPath:Part.GetNSString()] fileType:AVFileTypeMPEG4 error:&Error];
        if (Writer && Picture)
        {
            Writer.shouldOptimizeForNetworkUse = NO;        // it would copy the whole file once more at the end: a minute on a slow disk
            Inputs[0] = [[AVAssetWriterInput alloc] initWithMediaType:AVMediaTypeVideo outputSettings:nil sourceFormatHint:CMSampleBufferGetFormatDescription(Picture->Sample)];
            Inputs[0].expectsMediaDataInRealTime = YES;
            Inputs[0].mediaTimeScale = Ticks;
            [Writer addInput:Inputs[0]];
            if (bWithSound)
            {
                NSDictionary* How = @{ AVFormatIDKey: @(kAudioFormatMPEG4AAC), AVSampleRateKey: @48000, AVNumberOfChannelsKey: @2, AVEncoderBitRateKey: @160000 };
                Inputs[1] = [[AVAssetWriterInput alloc] initWithMediaType:AVMediaTypeAudio outputSettings:How];
                Inputs[1].expectsMediaDataInRealTime = YES;
                [Writer addInput:Inputs[1]];
            }
            if ([Writer startWriting])
            {
                From = To = Picture->When;
                [Writer startSessionAtSourceTime:CMTimeMake(FMath::RoundToInt64((From - Zero) * Ticks), Ticks)];
                bGood = true;
            }
        }
        if (!bGood) Complain(TEXT("begin"));
        for (const FPiece& Each : Pieces) Add(Each);
    }

    /** Takes over the sample. */
    void Add(const FPiece& Piece)
    {
        if (!bGood || (Piece.bSound && !Inputs[1])) { CFRelease(Piece.Sample); return; }
        if (!Piece.bSound) { ++Pictures; To = Piece.When; }
        Waiting[Piece.bSound ? 1 : 0].Add(Piece.Sample);
        Feed();
    }

    /** The game ends: from now on a slow disk is given three minutes for all the films that are left. From any thread. */
    void Leaves() { LeavesAt = FPlatformTime::Seconds(); }

    FPalmFilmDone Finish()
    {
        bool bEnded[2] = { false, false };
        // A busy disk takes minutes over one film, and the longest of the tests' may need a quarter of an hour. One that is stuck for good must not keep the file open for ever,
        // nor the game when it wants to end. PalmPlaytest waits for two of these: change them together.
        const double Began = FPlatformTime::Seconds();
        const auto InTime = [this, Began]() { const double Now = FPlatformTime::Seconds(), Left = LeavesAt.load(); return Now - Began < 1500. && (Left <= 0. || Now - Left < 180.); };
        while (bGood && !(bEnded[0] && bEnded[1]) && InTime())
        {
            Feed();
            for (int32 Which = 0; Which < 2; ++Which)
            {
                if (bEnded[Which] || Waiting[Which].Num()) continue;
                [Inputs[Which] markAsFinished];             // or the other would wait for more of this
                bEnded[Which] = true;
            }
            FPlatformProcess::Sleep(.002f);
        }
        if (bGood && !(bEnded[0] && bEnded[1])) Complain(TEXT("take all of it in time"));
        if (bGood)
        {
            dispatch_semaphore_t Written = dispatch_semaphore_create(0);
            [Writer finishWritingWithCompletionHandler:^{ dispatch_semaphore_signal(Written); }];
            bool bWritten = false;
            do bWritten = dispatch_semaphore_wait(Written, dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC)) == 0; while (!bWritten && InTime());
            dispatch_release(Written);
            if (!bWritten) Complain(TEXT("finish in time"));
            else if (Writer.status != AVAssetWriterStatusCompleted) Complain(TEXT("finish"));
        }
        FPalmFilmDone Out;
        Out.Path = Path; Out.Seconds = To - From; Out.Pictures = Pictures; Out.bSound = Inputs[1] != nil;
        Out.bWell = bGood && IFileManager::Get().Move(*Path, *Part, true, true);
        Out.Megabytes = IFileManager::Get().FileSize(*Path) / 1048576.f;
        if (!Out.bWell)
        {
            IFileManager::Get().Delete(*Part, false, true, true);
            UE_LOG(LogPalmFilm, Error, TEXT("PALM_FILM lost %s"), *Path);      // here and not only by whoever asked: when the game ends nobody asks any more
        }
        for (int32 Which = 0; Which < 2; ++Which)
        {
            for (CMSampleBufferRef Sample : Waiting[Which]) CFRelease(Sample);
            Waiting[Which].Reset();
            [Inputs[Which] release]; Inputs[Which] = nil;
        }
        [Writer release]; Writer = nil;
        Pictures = 0; bGood = false;
        return Out;
    }

private:
    void Feed()
    {
        for (bool bMoved = true; bMoved && bGood;)
        {
            bMoved = false;
            for (int32 Which = 0; Which < 2 && bGood; ++Which)
            {
                if (!Waiting[Which].Num() || !Inputs[Which].readyForMoreMediaData) continue;
                CMSampleBufferRef Sample = Waiting[Which][0];
                Waiting[Which].RemoveAt(0, 1, EAllowShrinking::No);
                bMoved = true;
                if (![Inputs[Which] appendSampleBuffer:Sample]) Complain(Which ? TEXT("take a sound") : TEXT("take a picture"));
                CFRelease(Sample);
            }
        }
    }

    void Complain(const TCHAR* What)
    {
        bGood = false;
        UE_LOG(LogPalmFilm, Warning, TEXT("PALM_FILM the file would not %s: %s (%s)"), What, Writer && Writer.error ? *FString(Writer.error.localizedDescription) : TEXT("no reason given"), *Path);
    }

    const double Zero;
    std::atomic<double> LeavesAt{0.};
    FString Path, Part;
    AVAssetWriter* Writer = nil;
    AVAssetWriterInput* Inputs[2] = { nil, nil };
    TArray<CMSampleBufferRef> Waiting[2];
    double From = 0., To = 0.;
    int32 Pictures = 0;
    bool bGood = false;
};

class FFilm;

/** Where the pictures get their names on the graphics side. It stays for as long as the game does: the engine lets go of a film's last pictures only when
 *  the graphics processor is through with them, some time after the film itself is gone, and each of them then reports to the cache it came from. */
static CVMetalTextureCacheRef PictureCache()
{
    static const CVMetalTextureCacheRef Cache = []
    {
        CVMetalTextureCacheRef Made = nullptr;
        const CVReturn Status = CVMetalTextureCacheCreate(kCFAllocatorDefault, nullptr, (__bridge id<MTLDevice>)GetIMetalDynamicRHI()->RHIGetDevice(), nullptr, &Made);
        return Status == kCVReturnSuccess ? Made : nullptr;
    }();
    return Cache;
}

/** Hears what the loudspeakers get. The sound engine may hold on to it a little longer than the film lasts. */
class FEar final : public ISubmixBufferListener
{
public:
    explicit FEar(FFilm& InFilm) : Film(&InFilm) {}
    void Leave() { FScopeLock Lock(&Guard); Film = nullptr; }
    virtual void OnNewSubmixBuffer(const USoundSubmix* Submix, float* Samples, int32 Count, int32 Channels, const int32 Rate, double AudioClock) override;
    virtual bool IsRenderingAudio() const override { return true; }         // silence has to be heard too, or the sound would slip
    virtual const FString& GetListenerName() const override { static const FString Name(TEXT("PalmFilm")); return Name; }
private:
    FCriticalSection Guard;
    FFilm* Film;
};

class FFilm final : public FPalmFilm
{
public:
    FFilm(const TSharedRef<SWindow>& InWindow, const FPalmFilmLook& InLook)
        : Window(&InWindow.Get()), Look(InLook), Step(1. / FMath::Clamp(InLook.Rate, 5, 120)), Zero(FApp::GetCurrentTime() - 1.), File(Zero)
    {
        Renderer = &FModuleManager::GetModuleChecked<IRendererModule>(TEXT("Renderer"));       // modules are only looked up on this thread
        Line = dispatch_queue_create("palmheat.film", DISPATCH_QUEUE_SERIAL);
        Files = dispatch_queue_create("palmheat.film.files", dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL, QOS_CLASS_UTILITY, 0));
        for (int32 At = 0; At < SheetCount; ++At) Sheets.Add(MakeUnique<FSheet>());
        OnShow = FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent().AddRaw(this, &FFilm::Show);
        if (GEngine)
        {
            if (FAudioDeviceHandle Device = GEngine->GetMainAudioDevice())
            {
                Ear = MakeShared<FEar, ESPMode::ThreadSafe>(*this);
                Device->RegisterSubmixBufferListener(Ear.ToSharedRef(), Device->GetMainSubmixObject());
            }
        }
    }

    virtual ~FFilm() override
    {
        if (FSlateApplication::IsInitialized()) FSlateApplication::Get().GetRenderer()->OnBackBufferReadyToPresent().Remove(OnShow);
        FlushRenderingCommands();
        if (Ear)
        {
            Ear->Leave();
            if (FAudioDeviceHandle Device = GEngine ? GEngine->GetMainAudioDevice() : FAudioDeviceHandle()) Device->UnregisterSubmixBufferListener(Ear.ToSharedRef(), Device->GetMainSubmixObject());
        }
        dispatch_sync(Line, ^{});
        if (Session) VTCompressionSessionCompleteFrames(Session, kCMTimeInvalid);
        Close();
        File.Leaves();
        dispatch_sync(Line, ^{ Forget(); });
        dispatch_sync(Files, ^{});
        if (Session) { VTCompressionSessionInvalidate(Session); CFRelease(Session); }
        for (TUniquePtr<FSheet>& Sheet : Sheets) { Sheet->Texture.SafeRelease(); Sheet->Fence.SafeRelease(); if (Sheet->Pixels) CVPixelBufferRelease(Sheet->Pixels); }
        FlushRenderingCommands();
        if (SoundKind) CFRelease(SoundKind);
        dispatch_release(Files);
        dispatch_release(Line);
    }

    virtual void Open(const FString& Path, float Before) override
    {
        if (bOpen) Close();
        bOpen = true;
        ++Pending;
        const FString Into = Path;              // a block would only keep the reference
        const double From = FApp::GetCurrentTime() - Before;
        dispatch_async(Line, ^{ Wanted = Into; WantedFrom = From; Serve(); });
    }

    virtual void Close() override
    {
        if (!bOpen) return;
        bOpen = false;
        dispatch_async(Line, ^{
            if (!bWriting)                                  // there was nothing yet to begin it with
            {
                FPalmFilmDone None;
                None.Path = Wanted;
                Wanted.Reset();
                Done.Enqueue(MoveTemp(None));
                return;
            }
            Wanted.Reset();
            bWriting = false;
            dispatch_async(Files, ^{ @autoreleasepool { Done.Enqueue(File.Finish()); } });
        });
    }

    virtual bool IsOpen() const override { return bOpen; }
    virtual bool IsBusy() const override { return Pending.load() > 0; }
    virtual void Rest(bool bOn) override
    {
        if (bRests == bOn) return;                          // only the game thread changes it
        if (!bOn) PlaysFrom = FApp::GetCurrentTime();       // the frame before still has the menu in it, and may not be drawn yet
        bRests = bOn;
        if (!bOn) dispatch_async(Line, ^{ Forget(); });     // what comes now does not join on to what was before
    }
    virtual void Frame(double At) override
    {
        ENQUEUE_RENDER_COMMAND(PalmFilmFrame)([this, At](FRHICommandListImmediate&) { FrameAt = At; });
    }
    virtual bool Finished(FPalmFilmDone& Out) override
    {
        if (!Done.Dequeue(Out)) return false;
        --Pending;
        return true;
    }
    virtual bool Fits() const override { return !Seen.load() || !Shape.load() || Seen.load() == Shape.load(); }

    virtual FString Describe() const override
    {
        return FString::Printf(TEXT("size=%dx%d pictures=%d missed=%d memory_s=%.1f memory_mb=%.1f sound=%d"), Wide, High, Taken.load(), Missed.load(), HeldSeconds.load(), HeldBytes.load() / 1048576., HeardLast.load() > 0. ? 1 : 0);
    }

    /** From the sound engine's own thread. */
    void Hear(const float* Samples, int32 Frames, int32 Channels, int32 Rate)
    {
        if (Frames <= 0 || Channels <= 0) return;
        if (bRests) { SoundAt = 0; return; }
        if (!SoundKind || Rate != SoundRate)
        {
            if (SoundKind) CFRelease(SoundKind);
            SoundKind = nullptr; SoundRate = Rate; SoundAt = 0;
            AudioStreamBasicDescription How = {};
            How.mSampleRate = Rate; How.mFormatID = kAudioFormatLinearPCM; How.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
            How.mBytesPerPacket = How.mBytesPerFrame = 2 * sizeof(float); How.mFramesPerPacket = 1; How.mChannelsPerFrame = 2; How.mBitsPerChannel = 32;
            if (CMAudioFormatDescriptionCreate(kCFAllocatorDefault, &How, 0, nullptr, 0, nullptr, nullptr, &SoundKind) != noErr) { SoundKind = nullptr; return; }
        }
        // One block follows the other to the sample; the file knows of no gaps. Where the sound engine left some out there is silence,
        // or all that follows would come too early; where it is ahead of the pictures some is left out. For a loudspeaker a block is made just before
        // it is heard; without one the blocks of a whole frame come at once, and only the first of them is told where it belongs.
        static const bool bAtOnce = FParse::Param(FCommandLine::Get(), TEXT("NonRealtimeAudio"));
        const double Told = SoundMoment.exchange(0.);
        if (!bAtOnce || Told > 0.)
        {
            const int64 Due = bAtOnce ? FMath::RoundToInt64((Told - Zero) * Rate) : FMath::RoundToInt64((FPlatformTime::Seconds() - Zero) * Rate) - Frames;
            const int32 Near = bAtOnce ? Rate / 20 : Rate / 8;
            if (!SoundAt) SoundAt = Due;
            else if (Due - SoundAt > Near) Put(nullptr, int32(FMath::Min<int64>(Due - SoundAt, int64(Rate) * 10)), Channels, Rate);
            else if (SoundAt - Due > Near) return;
        }
        if (SoundAt) Put(Samples, Frames, Channels, Rate);
    }

private:
    /** So much more sound; without samples, silence. */
    void Put(const float* Samples, int32 Frames, int32 Channels, int32 Rate)
    {
        const size_t Length = size_t(Frames) * 2 * sizeof(float);
        CMBlockBufferRef Block = nullptr;
        if (CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, nullptr, Length, kCFAllocatorDefault, nullptr, 0, Length, kCMBlockBufferAssureMemoryNowFlag, &Block) != noErr) return;
        char* Raw = nullptr;
        CMBlockBufferGetDataPointer(Block, 0, nullptr, nullptr, &Raw);
        float* To = reinterpret_cast<float*>(Raw);
        if (!Samples) FMemory::Memzero(To, Length);
        else for (int32 At = 0; At < Frames; ++At, Samples += Channels, To += 2)
        {
            const float Centre = Channels > 2 ? .7f * Samples[2] : 0.f;
            To[0] = FMath::Clamp(Samples[0] + Centre, -1.f, 1.f);
            To[1] = FMath::Clamp((Channels > 1 ? Samples[1] : Samples[0]) + Centre, -1.f, 1.f);
        }
        CMSampleBufferRef Sample = nullptr;
        const OSStatus Status = CMAudioSampleBufferCreateReadyWithPacketDescriptions(kCFAllocatorDefault, Block, SoundKind, Frames, CMTimeMake(SoundAt, Rate), nullptr, &Sample);
        CFRelease(Block);
        if (Status != noErr || !Sample) return;
        const double When = Zero + double(SoundAt) / Rate;
        SoundAt += Frames;
        HeardLast = When;
        dispatch_async(Line, ^{ Hold({ Sample, When, true, false }); });
    }

    // ---- the render thread

    void Show(SWindow& Shown, ISlateViewportProvider& Provider)
    {
        if (&Shown != Window || Stage == EStage::Broken) return;
        Send();
        const double Now = FrameAt;
        FrameAt = 0.;
        if (Now < FMath::Max(Next - .25 * Step, .001)) return;         // one picture for a frame, at most
        FRHITexture* Picture = Provider.GetBackBufferResource();
        if (!Picture) return;
        const FIntPoint Size = Picture->GetSizeXY();
        Seen = Pack(Size);
        if (Stage == EStage::New)
        {
            Stage = EStage::Asked;
            Shape = Pack(Size);
            High = FMath::Max(2, FMath::Min(Look.High, Size.Y) / 2 * 2);
            Wide = FMath::Max(2, FMath::RoundToInt32(.5 * Size.X * High / Size.Y) * 2);
            dispatch_async(Line, ^{ @autoreleasepool { Stage = Prepare() ? EStage::Made : EStage::Broken; } });       // takes the system a while
            return;
        }
        if (Stage == EStage::Made) Stage = Wrap() ? EStage::Runs : EStage::Broken;
        if (Stage != EStage::Runs || bRests || Now < PlaysFrom) return;

        Next = FMath::Max(Next + Step, Now + .5 * Step);
        const TUniquePtr<FSheet>* Free = Sheets.FindByPredicate([](const TUniquePtr<FSheet>& Each) { return Each->State == FSheet::Blank; });
        if (!Free) { ++Missed; return; }
        FSheet& Sheet = **Free;
        Sheet.When = Now;
        Draw(FRHICommandListImmediate::Get(), *Picture, Sheet);
        Sheet.State = FSheet::Drawn;
        ++Taken;
    }

    void Draw(FRHICommandListImmediate& RHICmdList, FRHITexture& Picture, FSheet& Sheet) const
    {
        const FIntPoint Has = Picture.GetSizeXY();
        const float Scale = FMath::Min(float(Wide) / Has.X, float(High) / Has.Y);       // black beside it if the window has changed its shape
        const float Across = Has.X * Scale, Down = Has.Y * Scale;

        RHICmdList.Transition(FRHITransitionInfo(&Picture, ERHIAccess::Unknown, ERHIAccess::SRVGraphics));
        RHICmdList.Transition(FRHITransitionInfo(Sheet.Texture, ERHIAccess::Unknown, ERHIAccess::RTV));
        FRHIRenderPassInfo Pass(Sheet.Texture, ERenderTargetActions::Clear_Store);
        RHICmdList.BeginRenderPass(Pass, TEXT("PalmFilm"));
        RHICmdList.SetViewport(0.f, 0.f, 0.f, float(Wide), float(High), 1.f);

        const FGlobalShaderMap* Shaders = GetGlobalShaderMap(GMaxRHIShaderPlatform);
        TShaderMapRef<FScreenVS> Vertices(Shaders);
        TShaderMapRef<FScreenPS> Pixels(Shaders);
        FGraphicsPipelineStateInitializer Pipeline;
        RHICmdList.ApplyCachedRenderTargets(Pipeline);
        Pipeline.BlendState = TStaticBlendState<>::GetRHI();
        Pipeline.RasterizerState = TStaticRasterizerState<>::GetRHI();
        Pipeline.DepthStencilState = TStaticDepthStencilState<false, CF_Always>::GetRHI();
        Pipeline.BoundShaderState.VertexDeclarationRHI = GFilterVertexDeclaration.VertexDeclarationRHI;
        Pipeline.BoundShaderState.VertexShaderRHI = Vertices.GetVertexShader();
        Pipeline.BoundShaderState.PixelShaderRHI = Pixels.GetPixelShader();
        Pipeline.PrimitiveType = PT_TriangleList;
        SetGraphicsPipelineState(RHICmdList, Pipeline, 0);
        SetShaderParametersLegacyPS(RHICmdList, Pixels, TStaticSamplerState<SF_Bilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI(), &Picture);
        Renderer->DrawRectangle(RHICmdList, .5f * (Wide - Across), .5f * (High - Down), Across, Down, 0.f, 0.f, 1.f, 1.f, FIntPoint(Wide, High), FIntPoint(1, 1), Vertices, EDRF_Default);
        RHICmdList.EndRenderPass();

        Sheet.Fence->Clear();
        RHICmdList.WriteGPUFence(Sheet.Fence);
    }

    /** What the graphics processor is done with goes to the encoder, in the order it was drawn. */
    void Send()
    {
        for (;;)
        {
            FSheet* First = nullptr;
            for (const TUniquePtr<FSheet>& Each : Sheets) if (Each->State == FSheet::Drawn && (!First || Each->When < First->When)) First = Each.Get();
            if (!First || !First->Fence->Poll()) return;
            First->State = FSheet::Coding;
            dispatch_async(Line, ^{ @autoreleasepool {
                const CMTime When = CMTimeMake(FMath::RoundToInt64((First->When - Zero) * Ticks), Ticks);
                const bool bWhole = IsCut(First->Pixels) || bAnew;
                bAnew = false;
                NSDictionary* const How = bWhole ? @{ (id)kVTEncodeFrameOptionKey_ForceKeyFrame: @YES } : nil;
                if (VTCompressionSessionEncodeFrame(Session, First->Pixels, When, kCMTimeInvalid, (CFDictionaryRef)How, First, nullptr) != noErr) First->State = FSheet::Blank;
            } });
        }
    }

    /** Another picture altogether than the one before: it is kept whole, a film can be cut there. On the line. */
    bool IsCut(CVPixelBufferRef Pixels)
    {
        if (CVPixelBufferLockBaseAddress(Pixels, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess) return false;
        const uint8* const Base = static_cast<const uint8*>(CVPixelBufferGetBaseAddress(Pixels));
        const SIZE_T Row = CVPixelBufferGetBytesPerRow(Pixels);
        int32 Sum = 0;
        for (int32 At = 0; Base && At < DotsWide * DotsHigh; ++At)
        {
            const int32 X = (2 * (At % DotsWide) + 1) * Wide / (2 * DotsWide), Y = (2 * (At / DotsWide) + 1) * High / (2 * DotsHigh);
            const uint8* const Dot = Base + Y * Row + X * 4;
            const int32 Light = (Dot[0] + 5 * Dot[1] + 2 * Dot[2]) / 8;
            Sum += FMath::Abs(Light - Dots[At]);
            Dots[At] = uint8(Light);
        }
        CVPixelBufferUnlockBaseAddress(Pixels, kCVPixelBufferLock_ReadOnly);
        return Sum > 22 * DotsWide * DotsHigh;          // a drive through the streets stays below 20, a cut is above 30
    }

    /** The encoder's memory, as something the engine can draw on. */
    bool Wrap()
    {
        @autoreleasepool
        {
            NSDictionary* Use = @{ (id)kCVMetalTextureUsage: @(MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead) };
            for (const TUniquePtr<FSheet>& Sheet : Sheets)
            {
                CVMetalTextureRef Made = nullptr;
                if (CVMetalTextureCacheCreateTextureFromImage(kCFAllocatorDefault, PictureCache(), Sheet->Pixels, (CFDictionaryRef)Use, MTLPixelFormatBGRA8Unorm, Wide, High, 0, &Made) != kCVReturnSuccess || !Made)
                {
                    UE_LOG(LogPalmFilm, Warning, TEXT("PALM_FILM no picture to draw on, %dx%d"), Wide, High);
                    return false;
                }
                Sheet->Texture = GetIMetalDynamicRHI()->RHICreateTexture2DFromCVMetalTexture(PF_B8G8R8A8, ETextureCreateFlags::RenderTargetable | ETextureCreateFlags::ShaderResource, FClearValueBinding::Black, Made);
                Sheet->Fence = RHICreateGPUFence(TEXT("PalmFilm"));
                CFRelease(Made);
            }
        }
        return true;
    }

    // ---- the line everything compressed goes through

    bool Prepare()
    {
        NSDictionary* Memory = @{ (id)kCVPixelBufferIOSurfacePropertiesKey: @{}, (id)kCVPixelBufferMetalCompatibilityKey: @YES };
        for (const TUniquePtr<FSheet>& Sheet : Sheets)
        {
            if (CVPixelBufferCreate(kCFAllocatorDefault, Wide, High, kCVPixelFormatType_32BGRA, (CFDictionaryRef)Memory, &Sheet->Pixels) != kCVReturnSuccess) return false;
            CVBufferSetAttachment(Sheet->Pixels, kCVImageBufferColorPrimariesKey, kCVImageBufferColorPrimaries_ITU_R_709_2, kCVAttachmentMode_ShouldPropagate);
            CVBufferSetAttachment(Sheet->Pixels, kCVImageBufferTransferFunctionKey, kCVImageBufferTransferFunction_ITU_R_709_2, kCVAttachmentMode_ShouldPropagate);
            CVBufferSetAttachment(Sheet->Pixels, kCVImageBufferYCbCrMatrixKey, kCVImageBufferYCbCrMatrix_ITU_R_709_2, kCVAttachmentMode_ShouldPropagate);
        }
        if (!PictureCache()) return false;

        const OSStatus Status = VTCompressionSessionCreate(kCFAllocatorDefault, Wide, High, kCMVideoCodecType_H264, nullptr, nullptr, nullptr, &FFilm::Coded, this, &Session);
        if (Status != noErr)
        {
            UE_LOG(LogPalmFilm, Warning, TEXT("PALM_FILM no encoder for %dx%d (%d)"), Wide, High, int32(Status));
            Session = nullptr;
            return false;
        }
        VTSessionSetProperty(Session, kVTCompressionPropertyKey_RealTime, kCFBooleanTrue);
        VTSessionSetProperty(Session, kVTCompressionPropertyKey_AllowFrameReordering, kCFBooleanFalse);
        VTSessionSetProperty(Session, kVTCompressionPropertyKey_ProfileLevel, kVTProfileLevel_H264_High_AutoLevel);
        VTSessionSetProperty(Session, kVTCompressionPropertyKey_AverageBitRate, (CFTypeRef)@(int32(Look.Megabits * 1.e6f)));
        VTSessionSetProperty(Session, kVTCompressionPropertyKey_ExpectedFrameRate, (CFTypeRef)@(Look.Rate));
        VTSessionSetProperty(Session, kVTCompressionPropertyKey_MaxKeyFrameIntervalDuration, (CFTypeRef)@1);        // a film can begin at any second
        VTSessionSetProperty(Session, kVTCompressionPropertyKey_ColorPrimaries, kCMFormatDescriptionColorPrimaries_ITU_R_709_2);
        VTSessionSetProperty(Session, kVTCompressionPropertyKey_TransferFunction, kCMFormatDescriptionTransferFunction_ITU_R_709_2);
        VTSessionSetProperty(Session, kVTCompressionPropertyKey_YCbCrMatrix, kCMFormatDescriptionYCbCrMatrix_ITU_R_709_2);
        VTCompressionSessionPrepareToEncodeFrames(Session);
        UE_LOG(LogPalmFilm, Display, TEXT("PALM_FILM runs size=%dx%d rate=%d mbit=%.1f keeps_s=%.0f"), Wide, High, Look.Rate, Look.Megabits, Look.Keep);
        return true;
    }

    /** From the encoder, on a thread of its own. */
    static void Coded(void* Film, void* Sheet, OSStatus Status, VTEncodeInfoFlags Flags, CMSampleBufferRef Sample)
    {
        static_cast<FSheet*>(Sheet)->State = FSheet::Blank;
        if (Status != noErr || !Sample || !CMSampleBufferDataIsReady(Sample)) return;
        FFilm* Self = static_cast<FFilm*>(Film);
        const double When = Self->Zero + CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(Sample));
        bool bKey = true;
        if (CFArrayRef Notes = CMSampleBufferGetSampleAttachmentsArray(Sample, false))
            if (CFArrayGetCount(Notes) > 0)
                bKey = !CFDictionaryContainsKey(static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(Notes, 0)), kCMSampleAttachmentKey_NotSync);
        CFRetain(Sample);
        dispatch_async(Self->Line, ^{ Self->Hold({ Sample, When, false, bKey }); });
    }

    void Hold(const FPiece& Piece)
    {
        Kept.Add(Piece);
        Bytes += CMSampleBufferGetTotalSampleSize(Piece.Sample);
        if (bWriting) Give({ Piece });
        else if (!Wanted.IsEmpty() && Piece.bKey) Serve();
        if (Piece.bSound)
        {
            if (Piece.When - LastPicture > Look.Keep) Forget();         // the window is hidden: sound alone makes no film
            return;
        }
        LastPicture = Piece.When;

        // Out go the oldest, as far as a key picture: nothing before the first of those could be shown. Its sound came here before it and stays.
        int32 First = 0;
        for (int32 At = 0; At < Kept.Num() && Kept[At].When <= Piece.When - Look.Keep; ++At) if (Kept[At].bKey) First = At;
        if (First)
        {
            const double Edge = Kept[First].When;
            int32 Stay = 0;
            for (int32 At = 0; At < Kept.Num(); ++At)
            {
                if (At >= First || (Kept[At].bSound && Kept[At].When >= Edge)) { Kept[Stay++] = Kept[At]; continue; }
                Bytes -= CMSampleBufferGetTotalSampleSize(Kept[At].Sample);
                CFRelease(Kept[At].Sample);
            }
            Kept.SetNum(Stay, EAllowShrinking::No);
        }
        HeldBytes = double(Bytes);
        HeldSeconds = float(Piece.When - Kept[0].When);
    }

    void Forget()
    {
        for (const FPiece& Each : Kept) CFRelease(Each.Sample);
        Kept.Reset();
        bAnew = true;
        Bytes = 0;
        HeldBytes = 0.;
        HeldSeconds = 0.f;
    }

    /** Begins the file that was asked for, once there is a key picture to begin it with. */
    void Serve()
    {
        int32 First = INDEX_NONE;
        for (int32 At = 0; At < Kept.Num(); ++At) if (Kept[At].bKey && (First == INDEX_NONE || Kept[At].When <= WantedFrom)) First = At;
        if (First == INDEX_NONE) return;
        TArray<FPiece> Pieces;                  // the sound of a picture comes to this line before it: the encoder takes its time
        for (int32 At = 0; At < Kept.Num(); ++At) if (At >= First || (Kept[At].bSound && Kept[At].When >= Kept[First].When)) Pieces.Add(Kept[At]);
        for (const FPiece& Each : Pieces) CFRetain(Each.Sample);
        const FString Path = Wanted;
        const bool bWithSound = HeardLast.load() > LastPicture - 1. || Pieces.ContainsByPredicate([](const FPiece& Each) { return Each.bSound; });
        Wanted.Reset();
        bWriting = true;
        dispatch_async(Files, ^{ @autoreleasepool { File.Start(Path, Pieces, bWithSound); } });
    }

    void Give(const FPiece& Piece)
    {
        CFRetain(Piece.Sample);
        const FPiece Given = Piece;
        dispatch_async(Files, ^{ @autoreleasepool { File.Add(Given); } });
    }

    static uint32 Pack(const FIntPoint& Size) { return uint32(Size.X) << 16 | uint32(Size.Y & 0xffff); }

    enum class EStage : uint8 { New, Asked, Made, Runs, Broken };

    const SWindow* const Window;
    const FPalmFilmLook Look;
    const double Step, Zero;
    IRendererModule* Renderer = nullptr;
    FDelegateHandle OnShow;
    TSharedPtr<FEar, ESPMode::ThreadSafe> Ear;
    bool bOpen = false;
    std::atomic<int32> Pending{0};

    std::atomic<EStage> Stage{EStage::New};
    std::atomic<uint32> Seen{0}, Shape{0};
    int32 Wide = 0, High = 0;
    double Next = 0., FrameAt = 0.;         // the graphics side's own
    TArray<TUniquePtr<FSheet>> Sheets;
    VTCompressionSessionRef Session = nullptr;
    std::atomic<int32> Taken{0}, Missed{0};
    std::atomic<bool> bRests{false};
    std::atomic<double> PlaysFrom{0.};      // what was drawn before it is not taken

    CMAudioFormatDescriptionRef SoundKind = nullptr;
    int32 SoundRate = 0;
    int64 SoundAt = 0;
    std::atomic<double> HeardLast{0.};

    dispatch_queue_t Line = nullptr, Files = nullptr;
    TArray<FPiece> Kept;                    // from here on only on the line
    int64 Bytes = 0;
    double LastPicture = 0.;
    FString Wanted;
    double WantedFrom = 0.;
    bool bWriting = false;
    bool bAnew = false;                     // the next picture has none before it to lean on
    static constexpr int32 DotsWide = 48, DotsHigh = 27;
    uint8 Dots[DotsWide * DotsHigh] = {};   // how light the last picture was, here and there
    std::atomic<double> HeldBytes{0.};
    std::atomic<float> HeldSeconds{0.f};

    FFile File;                             // only on its own queue
    TQueue<FPalmFilmDone, EQueueMode::Mpsc> Done;
};

void FEar::OnNewSubmixBuffer(const USoundSubmix* Submix, float* Samples, int32 Count, int32 Channels, const int32 Rate, double AudioClock)
{
    FScopeLock Lock(&Guard);
    if (Film && Channels > 0) Film->Hear(Samples, Count / Channels, Channels, Rate);
}

}

void FPalmFilm::SoundFrom(double At) { SoundMoment = At; }

TUniquePtr<FPalmFilm> FPalmFilm::Make(const TSharedRef<SWindow>& Window, const FPalmFilmLook& Look)
{
    if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer() || !GDynamicRHI || !IsRHIMetal()) return nullptr;
    return MakeUnique<FFilm>(Window, Look);
}

#else

void FPalmFilm::SoundFrom(double At) {}
TUniquePtr<FPalmFilm> FPalmFilm::Make(const TSharedRef<SWindow>& Window, const FPalmFilmLook& Look) { return nullptr; }

#endif
