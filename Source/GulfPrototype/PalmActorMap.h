#pragma once

#include "CoreMinimal.h"

class AActor;

// Which house of the Beach City map an actor belongs to. The map tells it by the editor's folders and labels, and a packaged
// game has neither, so the release carries them in Content/PalmDetail/UI/city-tags.tsv, one line an actor:
//     level/actor <tab> folder <tab> label
// (level = its short name, for a level instance the one it was made from). The table is taken from the bought map and is not
// in the repository; without it everything here answers from the editor, as before, and a packaged game knows no houses.
namespace PalmActorMap
{

    struct FEntry
    {
        FName Folder;
        FString Label;
    };

    const FEntry* Find(const AActor* Actor);

    FString Folder(const AActor* Actor);

    FString Label(const AActor* Actor);
}
