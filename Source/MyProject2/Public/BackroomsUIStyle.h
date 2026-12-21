#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"

class UFont;

// Centralized retro VCR font style helper ("/Game/UI/Fonts/F_VCROSDMono").
// Ensures zero silent fallbacks to default Roboto and safe GC lifetime across PIE restarts.
class MYPROJECT2_API BackroomsUIStyle
{
public:
	static constexpr const TCHAR* VCRFontAssetPath = TEXT("/Game/UI/Fonts/F_VCROSDMono.F_VCROSDMono");

	static UFont* GetVCRFontAsset();
	static FSlateFontInfo MakeVCRFont(int32 Size, int32 LetterSpacing = 0);
};
