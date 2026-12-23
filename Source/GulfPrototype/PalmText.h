#pragma once

// The language of the interface. The code keeps its English; the words are changed where they are drawn, because some of them are also
// what the code goes by (the name of a district chooses the sound of the place). Signs in the city are part of the picture and stay.
#include "CoreMinimal.h"

struct FCompositeFont;

namespace PalmText
{
    /** Chinese or English: -PalmLang=zh|en, else what he chose in the settings, else Chinese. */
    bool Chinese();
    void SetChinese(bool bOn);

    /** What to draw for these words. "who: words" is looked up in two halves; words the table does not know come back unchanged. */
    FString T(const FString& English);

    /** Gives a font its Chinese glyphs. Once per font, before anything is drawn with it. */
    void AddHan(FCompositeFont& Font);
}
