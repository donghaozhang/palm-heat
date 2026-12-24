#pragma once

// On a Mac the engine cuts new graphics memory for every buffer it writes again, some hundred times a frame, from a list of free pieces. It
// walks that list from the front to the first piece that is large enough. What comes back from the very end of a block goes to the front
// and is never joined to its neighbours again. So after a city has been read in, or a tower has come down, thousands of crumbs stand before
// the first piece of any size, and every frame pays for walking past them: 43 ms instead of 18, with nothing moving.
//
// This sets a block aside and puts a part of it before the crumbs. What is cut from there finds the rest of it right behind it when it
// comes back. When finding a piece has become slow again, the next part goes to the front.
#include "CoreMinimal.h"

namespace PalmUploads
{
    /** Once, when all that stays has been read in. Does nothing on other systems, on a Mac with little memory, or with palm.Uploads.Room 0. */
    void MakeRoom();
}
