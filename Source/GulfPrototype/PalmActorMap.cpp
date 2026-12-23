#include "PalmActorMap.h"

#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

namespace
{

TMap<FString, PalmActorMap::FEntry> ReadActorMap()
{
    TMap<FString, PalmActorMap::FEntry> Rows;
    const FString Path = FPaths::ProjectContentDir() / TEXT("PalmDetail/UI/city-tags.tsv");
    TArray<FString> Lines;
    const double Began = FPlatformTime::Seconds();
    if (!FPaths::FileExists(Path) || !FFileHelper::LoadFileToStringArray(Lines, *Path))
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_ACTOR_MAP no %s: folders and labels come from the editor, a packaged game has none"), *Path);
        return Rows;
    }

    Rows.Reserve(Lines.Num());
    for (const FString& Line : Lines)
    {
        FString Key, Rest, Folder, Label;
        if (Line.Split(TEXT("\t"), &Key, &Rest) && Rest.Split(TEXT("\t"), &Folder, &Label))
            Rows.Add(MoveTemp(Key), {FName(*Folder), MoveTemp(Label)});
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_ACTOR_MAP rows=%d lines=%d ms=%.0f file=%s"), Rows.Num(), Lines.Num(), (FPlatformTime::Seconds() - Began) * 1000., *Path);
    return Rows;
}

// The level's name on disk: Play In Editor puts UEDPIE_0_ before it, a level instance is loaded as Name_LevelInstance_<id>.
FString LevelOnDisk(const ULevel& Level)
{
    FString Name = UWorld::RemovePIEPrefix(FPackageName::GetShortName(Level.GetOutermost()));
    const int32 Tail = Name.Find(TEXT("_LevelInstance_"));
    if (Tail > 0) Name.LeftInline(Tail);
    return Name;
}

}

const PalmActorMap::FEntry* PalmActorMap::Find(const AActor* Actor)
{
    const ULevel* Level = Actor ? Actor->GetLevel() : nullptr;
    if (!Level) return nullptr;
    static const TMap<FString, FEntry> Rows = ReadActorMap();
    return Rows.IsEmpty() ? nullptr : Rows.Find(LevelOnDisk(*Level) / Actor->GetName());
}

FString PalmActorMap::Folder(const AActor* Actor)
{
    const FEntry* Row = Find(Actor);
    FName Path = Row ? Row->Folder : FName();
#if WITH_EDITOR
    if (!Row && Actor) Path = Actor->GetFolderPath();
#endif
    return Path.IsNone() ? FString() : Path.ToString();
}

FString PalmActorMap::Label(const AActor* Actor)
{
    if (!Actor) return FString();
    if (const FEntry* Row = Find(Actor)) return Row->Label;
#if WITH_EDITOR
    if (const FString& Given = Actor->GetActorLabel(false); !Given.IsEmpty()) return Given;
#endif
    return Actor->GetName();
}
