#include "WowLocale.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace WowLocale
{
static const TCHAR* const KnownCodes[] = {TEXT("enUS"), TEXT("enGB"), TEXT("deDE"), TEXT("frFR"),
    TEXT("esES"), TEXT("esMX"), TEXT("ruRU"), TEXT("koKR"), TEXT("zhCN"), TEXT("zhTW")};

static FString CanonicalCode(const FString& Candidate)
{
    for (const TCHAR* Code : KnownCodes)
        if (Candidate.Equals(Code, ESearchCase::IgnoreCase)) return Code;
    return FString();
}

static FString ResolveDataDir()
{
    FString Data;
    if (GConfig)
        GConfig->GetString(TEXT("WowUnreal.ClientPreferences"), TEXT("DataSource"), Data, GGameUserSettingsIni);
    if (!Data.IsEmpty() && !FPaths::GetCleanFilename(Data).Equals(TEXT("Data"), ESearchCase::IgnoreCase)
        && FPaths::DirectoryExists(Data / TEXT("Data")))
        Data /= TEXT("Data");
    return Data;
}

static FString ReadConfigWtfLocale(const FString& Data)
{
    FString Config;
    if (Data.IsEmpty() || !FFileHelper::LoadFileToString(Config, *(FPaths::GetPath(Data) / TEXT("WTF/Config.wtf"))))
        return FString();
    TArray<FString> Lines;
    Config.ParseIntoArrayLines(Lines);
    for (FString Line : Lines)
    {
        Line.TrimStartAndEndInline();
        TArray<FString> Tokens;
        Line.ParseIntoArrayWS(Tokens);
        if (Tokens.Num() != 3 || !Tokens[0].Equals(TEXT("SET"), ESearchCase::IgnoreCase)
            || !Tokens[1].Equals(TEXT("locale"), ESearchCase::IgnoreCase)) continue;
        const FString Canonical = CanonicalCode(Tokens[2].Replace(TEXT("\""), TEXT("")));
        if (!Canonical.IsEmpty()) return Canonical;
    }
    return FString();
}

// Detect enGB-folder clients carrying a Chinese localization patch (e.g. zhCN/zhTW WDB cache or
// patch-enGB-4.MPQ + CJK loose fonts). Never triggers on pure English enGB installations.
static FString DetectEnGBChineseCompat(const FString& Data)
{
    if (Data.IsEmpty()) return FString();
    const FString ClientRoot = FPaths::GetPath(Data);
    const TCHAR* WdbFiles[] = {
        TEXT("Cache/WDB/enGB/creaturecache.wdb"),
        TEXT("Cache/WDB/enGB/itemcache.wdb"),
        TEXT("Cache/WDB/enGB/questcache.wdb")
    };
    for (const TCHAR* Rel : WdbFiles)
    {
        TArray<uint8> Bytes;
        if (FFileHelper::LoadFileToArray(Bytes, *(ClientRoot / Rel)) && Bytes.Num() >= 16)
        {
            // WoW 3.3.5a WDB header bytes 12..15 hold the reversed 4-char client locale.
            const ANSICHAR Tag[5] = {
                static_cast<ANSICHAR>(Bytes[15]), static_cast<ANSICHAR>(Bytes[14]),
                static_cast<ANSICHAR>(Bytes[13]), static_cast<ANSICHAR>(Bytes[12]), 0
            };
            const FString Detected = CanonicalCode(ANSI_TO_TCHAR(Tag));
            if (Detected == TEXT("zhCN") || Detected == TEXT("zhTW")) return Detected;
        }
    }
    if (FPaths::FileExists(Data / TEXT("enGB/patch-enGB-4.MPQ"))
        && (FPaths::FileExists(ClientRoot / TEXT("Fonts/ZYKai_T.ttf"))
            || FPaths::FileExists(ClientRoot / TEXT("Fonts/ZYHei.ttf"))))
    {
        return TEXT("zhCN");
    }
    return FString();
}

static FString ResolveAssetLocale()
{
    FString ExplicitAsset, Selected;
    if (GConfig)
    {
        GConfig->GetString(TEXT("WowUnreal.ClientPreferences"), TEXT("AssetLocale"), ExplicitAsset, GGameUserSettingsIni);
        GConfig->GetString(TEXT("WowUnreal.ClientPreferences"), TEXT("Locale"), Selected, GGameUserSettingsIni);
    }
    const FString Data = ResolveDataDir();
    auto Available = [&](const FString& Code) { return Data.IsEmpty() || FPaths::DirectoryExists(Data / Code); };

    if (const FString Code = CanonicalCode(ExplicitAsset); !Code.IsEmpty() && Available(Code)) return Code;
    if (const FString Code = CanonicalCode(Selected); !Code.IsEmpty() && Available(Code)) return Code;
    // Automatic selection honors the source WoW installation without modifying it.
    if (const FString WtfCode = ReadConfigWtfLocale(Data); !WtfCode.IsEmpty() && Available(WtfCode)) return WtfCode;
    for (const TCHAR* Code : KnownCodes) if (Available(Code)) return Code;
    return TEXT("enUS");
}

static FString Resolve()
{
    FString Selected, Compat;
    if (GConfig)
    {
        GConfig->GetString(TEXT("WowUnreal.ClientPreferences"), TEXT("Locale"), Selected, GGameUserSettingsIni);
        GConfig->GetString(TEXT("WowUnreal.ClientPreferences"), TEXT("LocaleCompat"), Compat, GGameUserSettingsIni);
    }
    const FString Data = ResolveDataDir();
    const FString Asset = ResolveAssetLocale();

    // Explicit compatibility mode for patched enGB clients (preserves English/other locales when unset).
    if (Compat.Equals(TEXT("enGB_zhCN"), ESearchCase::IgnoreCase) || Compat.Equals(TEXT("zhCN"), ESearchCase::IgnoreCase))
        return TEXT("zhCN");
    if (Compat.Equals(TEXT("enGB_zhTW"), ESearchCase::IgnoreCase) || Compat.Equals(TEXT("zhTW"), ESearchCase::IgnoreCase))
        return TEXT("zhTW");

    const bool bDisableAutoCompat = Compat.Equals(TEXT("off"), ESearchCase::IgnoreCase)
        || Compat.Equals(TEXT("none"), ESearchCase::IgnoreCase);

    const FString Explicit = CanonicalCode(Selected);
    if (!Explicit.IsEmpty())
    {
        // Allow explicit runtime locale (e.g. Locale=zhCN) even when MPQs reside under Data/enGB.
        if (Explicit != TEXT("enGB") || bDisableAutoCompat) return Explicit;
        if (Asset == TEXT("enGB"))
            if (const FString Detected = DetectEnGBChineseCompat(Data); !Detected.IsEmpty()) return Detected;
        return Explicit;
    }

    if (!bDisableAutoCompat && Asset == TEXT("enGB"))
        if (const FString Detected = DetectEnGBChineseCompat(Data); !Detected.IsEmpty()) return Detected;

    return Asset;
}
FString Get()
{
    // Language changes apply on restart; avoid filesystem work per DBC string.
    static const FString Selected = Resolve();
    return Selected;
}
FString AssetLocale()
{
    static const FString SelectedAsset = ResolveAssetLocale();
    return SelectedAsset;
}
uint32 DbcIndexForLocale(const FString& Code)
{
    if (Code == TEXT("koKR")) return 1;
    if (Code == TEXT("frFR")) return 2;
    if (Code == TEXT("deDE")) return 3;
    if (Code == TEXT("zhCN")) return 4;
    if (Code == TEXT("zhTW")) return 5;
    if (Code == TEXT("esES")) return 6;
    if (Code == TEXT("esMX")) return 7;
    if (Code == TEXT("ruRU")) return 8;
    return 0;
}
uint32 DbcIndex() { return DbcIndexForLocale(Get()); }
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWowLocaleSelectionTest, "WowUnreal.Locale.Selection",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWowLocaleSelectionTest::RunTest(const FString& Parameters)
{
    const TCHAR* Section = TEXT("WowUnreal.ClientPreferences");
    FString OldLocale, OldData, OldCompat, OldAsset;
    const bool HadLocale = GConfig->GetString(Section, TEXT("Locale"), OldLocale, GGameUserSettingsIni);
    const bool HadData = GConfig->GetString(Section, TEXT("DataSource"), OldData, GGameUserSettingsIni);
    const bool HadCompat = GConfig->GetString(Section, TEXT("LocaleCompat"), OldCompat, GGameUserSettingsIni);
    const bool HadAsset = GConfig->GetString(Section, TEXT("AssetLocale"), OldAsset, GGameUserSettingsIni);
    GConfig->SetString(Section, TEXT("DataSource"), TEXT(""), GGameUserSettingsIni);
    GConfig->RemoveKey(Section, TEXT("LocaleCompat"), GGameUserSettingsIni);
    GConfig->RemoveKey(Section, TEXT("AssetLocale"), GGameUserSettingsIni);
    GConfig->SetString(Section, TEXT("Locale"), TEXT("enGB"), GGameUserSettingsIni);
    TestEqual(TEXT("Explicit British English"), WowLocale::Resolve(), FString(TEXT("enGB")));
    GConfig->SetString(Section, TEXT("Locale"), TEXT("RURU"), GGameUserSettingsIni);
    TestEqual(TEXT("Canonical Russian locale"), WowLocale::Resolve(), FString(TEXT("ruRU")));
    GConfig->SetString(Section, TEXT("Locale"), TEXT("invalid"), GGameUserSettingsIni);
    TestEqual(TEXT("Invalid locale has a safe fallback"), WowLocale::Resolve(), FString(TEXT("enUS")));
    GConfig->SetString(Section, TEXT("Locale"), TEXT("enGB"), GGameUserSettingsIni);
    GConfig->SetString(Section, TEXT("LocaleCompat"), TEXT("enGB_zhCN"), GGameUserSettingsIni);
    TestEqual(TEXT("enGB Chinese compat runtime locale"), WowLocale::Resolve(), FString(TEXT("zhCN")));
    TestEqual(TEXT("enGB Chinese compat keeps enGB asset locale"), WowLocale::ResolveAssetLocale(), FString(TEXT("enGB")));
    GConfig->SetString(Section, TEXT("LocaleCompat"), TEXT("off"), GGameUserSettingsIni);
    TestEqual(TEXT("Disabled compat restores enGB"), WowLocale::Resolve(), FString(TEXT("enGB")));
    if (HadLocale) GConfig->SetString(Section, TEXT("Locale"), *OldLocale, GGameUserSettingsIni);
    else GConfig->RemoveKey(Section, TEXT("Locale"), GGameUserSettingsIni);
    if (HadData) GConfig->SetString(Section, TEXT("DataSource"), *OldData, GGameUserSettingsIni);
    else GConfig->RemoveKey(Section, TEXT("DataSource"), GGameUserSettingsIni);
    if (HadCompat) GConfig->SetString(Section, TEXT("LocaleCompat"), *OldCompat, GGameUserSettingsIni);
    else GConfig->RemoveKey(Section, TEXT("LocaleCompat"), GGameUserSettingsIni);
    if (HadAsset) GConfig->SetString(Section, TEXT("AssetLocale"), *OldAsset, GGameUserSettingsIni);
    else GConfig->RemoveKey(Section, TEXT("AssetLocale"), GGameUserSettingsIni);
    return true;
}
#endif
