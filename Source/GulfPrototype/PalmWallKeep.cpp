#include "PalmWallKeep.h"

#include "Compression/OodleDataCompression.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Hash/CityHash.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"

namespace
{
constexpr uint32 Sign = 0x31574b50;
constexpr int32 Most = 256;                     // pieces
constexpr int64 Large = int64(1) << 30;         // bytes

// At the beginning of the file; then the length of each piece, then all of them packed together.
struct FHead
{
    uint32 Is = Sign;
    int32 Pieces = 0;
    int64 Program = 0, Plain = 0, Packed = 0;
    uint64 Sum = 0;         // of what is packed: a file that was cut off, or that two games wrote at once, does not have it
};

FString FileOf(const TCHAR* Name) { return FPaths::ProjectSavedDir() / TEXT("PalmArt") / Name + TEXT(".bin"); }

/** Another number after every build; 0 when it cannot be told. */
int64 Program()
{
#if IS_MONOLITHIC
    const FString Its = FPlatformProcess::ExecutablePath();
#else
    const FString Its = FModuleManager::Get().GetModuleFilename(TEXT("GulfPrototype"));     // the editor stays the same when the game is built anew
#endif
    const FDateTime Made = IFileManager::Get().GetTimeStamp(*Its);
    return Made == FDateTime::MinValue() ? 0 : Made.GetTicks();
}
}

namespace PalmWallKeep
{
bool Read(const TCHAR* Name, TArray<TArray<uint8>>& Pieces)
{
    Pieces.Reset();
    const int64 Mine = Program();
    TArray64<uint8> File;
    if (!Mine || !FFileHelper::LoadFileToArray(File, *FileOf(Name), FILEREAD_Silent) || File.Num() < int64(sizeof(FHead))) return false;
    FHead Head;
    FMemory::Memcpy(&Head, File.GetData(), sizeof(FHead));
    if (Head.Is != Sign || Head.Program != Mine || Head.Pieces < 1 || Head.Pieces > Most || Head.Plain < 1 || Head.Plain > Large) return false;
    const int64 From = int64(sizeof(FHead)) + Head.Pieces * int64(sizeof(int32));
    if (Head.Packed < 1 || From + Head.Packed != File.Num() || CityHash64(reinterpret_cast<const char*>(File.GetData() + From), Head.Packed) != Head.Sum) return false;
    TArray<int32> Long;
    Long.SetNumUninitialized(Head.Pieces);
    FMemory::Memcpy(Long.GetData(), File.GetData() + sizeof(FHead), Long.Num() * sizeof(int32));
    int64 All = 0;
    for (const int32 L : Long) { if (L < 0) return false; All += L; }
    if (All != Head.Plain) return false;
    TArray64<uint8> Plain;
    Plain.SetNumUninitialized(All);
    if (!FOodleDataCompression::Decompress(Plain.GetData(), All, File.GetData() + From, Head.Packed)) return false;
    int64 At = 0;
    for (const int32 L : Long)
    {
        Pieces.AddDefaulted_GetRef().Append(Plain.GetData() + At, L);
        At += L;
    }
    return true;
}

bool Write(const TCHAR* Name, const TArray<TArray<uint8>>& Pieces)
{
    FHead Head;
    Head.Program = Program();
    Head.Pieces = Pieces.Num();
    for (const TArray<uint8>& Each : Pieces) Head.Plain += Each.Num();
    if (!Head.Program || Head.Pieces < 1 || Head.Pieces > Most || Head.Plain < 1 || Head.Plain > Large) return false;
    TArray64<uint8> Plain, File;
    Plain.Reserve(Head.Plain);
    const int64 From = int64(sizeof(FHead)) + Head.Pieces * int64(sizeof(int32));
    File.SetNumUninitialized(From + FOodleDataCompression::CompressedBufferSizeNeeded(Head.Plain));
    for (int32 I = 0; I < Pieces.Num(); ++I)
    {
        const int32 Long = Pieces[I].Num();
        FMemory::Memcpy(File.GetData() + sizeof(FHead) + I * sizeof(int32), &Long, sizeof(int32));
        Plain.Append(Pieces[I].GetData(), Long);
    }
    Head.Packed = FOodleDataCompression::Compress(File.GetData() + From, File.Num() - From, Plain.GetData(), Head.Plain, FOodleDataCompression::ECompressor::Mermaid, FOodleDataCompression::ECompressionLevel::VeryFast);
    if (Head.Packed < 1) return false;
    Head.Sum = CityHash64(reinterpret_cast<const char*>(File.GetData() + From), Head.Packed);
    FMemory::Memcpy(File.GetData(), &Head, sizeof(FHead));
    return FFileHelper::SaveArrayToFile(TArrayView64<const uint8>(File.GetData(), From + Head.Packed), *FileOf(Name));
}
}
