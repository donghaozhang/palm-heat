#pragma once

// The pictures that go to the window and the sound that goes with them, compressed by the system's own encoder as they appear. The last
// seconds stay in memory; a file takes what it wants of them and goes on with what follows. Only on the Mac so far.
#include "CoreMinimal.h"

class SWindow;

struct FPalmFilmLook
{
    int32 High = 1080;              // lines, never more than the window has
    int32 Rate = 30;                // pictures a second, never more than the game draws
    float Megabits = 10.f;          // a second
    float Keep = 12.f;              // seconds in memory

    bool operator==(const FPalmFilmLook&) const = default;
};

struct FPalmFilmDone
{
    FString Path;
    float Seconds = 0.f, Megabytes = 0.f;
    int32 Pictures = 0;
    bool bWell = false, bSound = false;
};

/** All of it on the game thread. */
class FPalmFilm
{
public:
    /** Null where there is no way to do it. */
    static TUniquePtr<FPalmFilm> Make(const TSharedRef<SWindow>& Window, const FPalmFilmLook& Look);
    virtual ~FPalmFilm() = default;             // finishes the file that is open

    /** A file that begins so many seconds ago, or as long ago as there is something in memory. One at a time. */
    virtual void Open(const FString& Path, float Before) = 0;
    virtual void Close() = 0;
    virtual bool IsOpen() const = 0;
    /** A file is open, or is still on its way to the disk: to let go of the film now would mean to wait for that. */
    virtual bool IsBusy() const = 0;
    /** Nothing is taken meanwhile, and the last seconds before it stay in memory; they go when it is over. */
    virtual void Rest(bool bOn) = 0;

    /** The game begins a frame, and this is the time in it (FApp::GetCurrentTime). What is seen of the frame belongs to this moment, however long it takes to
     *  draw; so it goes with the sound, and what moves in it moves evenly. */
    virtual void Frame(double At) = 0;
    /** The sound that is made next belongs to this moment and what follows. Only for sound that is made without a loudspeaker; on the thread that makes it. */
    static void SoundFrom(double At);

    /** Asked until it says false: the files finished since the last time. */
    virtual bool Finished(FPalmFilmDone& Out) = 0;

    /** Whether the window still has the shape it had when this began. */
    virtual bool Fits() const = 0;

    /** For the log: how many pictures were taken, how many came too late to be. */
    virtual FString Describe() const = 0;
};
