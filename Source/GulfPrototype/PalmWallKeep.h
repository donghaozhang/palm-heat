#pragma once

#include "CoreMinimal.h"

// What took seconds to paint is kept on the disk, and the next game has it in a blink: Saved/PalmArt, one file a name. It is good for this very program only, for after
// the next build the pictures may be others, and then they are painted and kept anew. It reads and writes at once: for the background.
namespace PalmWallKeep
{
/** What was kept under that name, piece by piece. False when there is nothing, or what another program has left, or half of a file. */
bool Read(const TCHAR* Name, TArray<TArray<uint8>>& Pieces);
bool Write(const TCHAR* Name, const TArray<TArray<uint8>>& Pieces);
}
