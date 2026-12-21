#include "BackroomsUIStyle.h"
#include "MyProject2.h"
#include "Engine/Font.h"

UFont* BackroomsUIStyle::GetVCRFontAsset()
{
	static TWeakObjectPtr<UFont> CachedFont;
	static bool bLoggedMissingWarning = false;

	if (CachedFont.IsValid())
	{
		return CachedFont.Get();
	}

	UFont* Loaded = LoadObject<UFont>(nullptr, VCRFontAssetPath);
	if (Loaded)
	{
		CachedFont = Loaded;
		bLoggedMissingWarning = false;
		return Loaded;
	}

	if (!bLoggedMissingWarning)
	{
		bLoggedMissingWarning = true;
		UE_LOG(LogBackrooms, Warning, TEXT("BackroomsUIStyle: Failed to load '%s' — check Content/UI/Fonts and DirectoriesToAlwaysCook."), VCRFontAssetPath);
	}
	return nullptr;
}

FSlateFontInfo BackroomsUIStyle::MakeVCRFont(int32 Size, int32 LetterSpacing)
{
	FSlateFontInfo Info;
	if (UFont* VCRFont = GetVCRFontAsset())
	{
		Info = FSlateFontInfo(VCRFont, Size, FName(TEXT("Default")));
	}
	else
	{
		Info.Size = Size;
	}
	Info.LetterSpacing = LetterSpacing;
	return Info;
}
