#pragma once
#include "CoreMinimal.h"

class FMpqManager;

/**
 * Shared localized string store populated directly from the user's WoW 3.3.5a client data:
 *   - Interface\GlueXML\GlueStrings.lua  (login, realm select, character select/create)
 *   - Interface\FrameXML\GlobalStrings.lua (menus, quest log, loot, tooltips, item stats)
 *   - DBFilesClient\GameTips.dbc          (loading screen tips)
 *   - DBFilesClient\ItemSubClass.dbc      (localized armor/weapon subclass names)
 *
 * Keeps native Slate widgets automatically localized to whatever language the user's MPQs contain,
 * with clean English fallbacks when no data is mounted.
 */
class WOWDATA_API FWowLocalizedStrings
{
public:
	static FWowLocalizedStrings& Get();

	/** Parse localized strings and DBCs from an initialized MPQ manager. */
	void LoadFromMpq(const FMpqManager& Mpq);

	bool HasGlueStrings() const;
	bool HasGlobalStrings() const;

	/** Look up a GlueStrings.lua key (falls back to GlobalStrings, then Fallback). */
	FString Glue(const TCHAR* Key, const TCHAR* Fallback) const;

	/** Look up a GlobalStrings.lua key (falls back to GlueStrings, then Fallback). */
	FString Global(const TCHAR* Key, const TCHAR* Fallback) const;

	/** Format a WoW printf-style localized template (supports %s, %d, %u, %.1f, %.2f, %c, and %1$s/%2$d positional args). */
	FString FormatGlobal(const TCHAR* Key, const TCHAR* FallbackFmt, const TArray<FString>& Args) const;
	FString FormatGlue(const TCHAR* Key, const TCHAR* FallbackFmt, const TArray<FString>& Args) const;

	/** Localized ItemSubClass.dbc DisplayName for (ClassId, SubClassId), or empty if unavailable. */
	FString ItemSubClassName(uint32 ClassId, uint32 SubClassId) const;

	/** Localized loading-screen tips from DBFilesClient\GameTips.dbc. */
	TArray<FString> GetGameTips() const;

	/** Helper for WoWUnreal-specific UI controls not defined in Blizzard's GlueStrings/GlobalStrings. */
	static FString CustomUi(const TCHAR* EnglishFallback, const TCHAR* ZhCnFallback, const TCHAR* ZhTwFallback);

	/** Format a WoW template string with arbitrary positional or sequential args safely. */
	static FString FormatWowTemplate(const FString& Template, const TArray<FString>& Args);

	/** Strip WoW color escapes (|cAARRGGBB / |r) from a string. */
	static FString StripColorCodes(const FString& Input);

private:
	static void ParseLuaStringTable(const TArray<uint8>& Data, TMap<FString, FString>& OutMap);

	mutable FCriticalSection Lock;
	TMap<FString, FString> GlueMap;
	TMap<FString, FString> GlobalMap;
	TMap<uint64, FString> ItemSubClassMap;
	TArray<FString> GameTips;
	FString LoadedSourceKey;
};
