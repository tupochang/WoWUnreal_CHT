#include "WowLocalizedStrings.h"
#include "Mpq/MpqManager.h"
#include "Formats/DbcParser.h"
#include "WowLocale.h"

DEFINE_LOG_CATEGORY_STATIC(LogWowLocStrings, Log, All);

FWowLocalizedStrings& FWowLocalizedStrings::Get()
{
	static FWowLocalizedStrings Instance;
	return Instance;
}

void FWowLocalizedStrings::ParseLuaStringTable(const TArray<uint8>& Data, TMap<FString, FString>& OutMap)
{
	if (Data.IsEmpty()) return;
	const int32 Skip = Data.Num() >= 3 && Data[0] == 0xEF && Data[1] == 0xBB && Data[2] == 0xBF ? 3 : 0;
	FUTF8ToTCHAR Conv(reinterpret_cast<const ANSICHAR*>(Data.GetData()) + Skip, Data.Num() - Skip);
	TArray<FString> Lines;
	FString(Conv.Length(), Conv.Get()).ParseIntoArrayLines(Lines);

	for (const FString& RawLine : Lines)
	{
		int32 Eq = INDEX_NONE;
		if (!RawLine.FindChar(TEXT('='), Eq)) continue;
		const FString Key = RawLine.Left(Eq).TrimStartAndEnd();
		if (Key.IsEmpty() || Key.StartsWith(TEXT("--"))) continue;

		FString Rest = RawLine.Mid(Eq + 1).TrimStartAndEnd();
		if (!Rest.StartsWith(TEXT("\""))) continue;

		// Parse double-quoted Lua string literal (tolerating trailing ; and -- comments).
		FString Value;
		Value.Reserve(Rest.Len());
		bool bClosed = false;
		for (int32 I = 1; I < Rest.Len(); ++I)
		{
			const TCHAR C = Rest[I];
			if (C == TEXT('\\') && I + 1 < Rest.Len())
			{
				const TCHAR Next = Rest[++I];
				if (Next == TEXT('n')) Value.AppendChar(TEXT('\n'));
				else if (Next == TEXT('t')) Value.AppendChar(TEXT('\t'));
				else if (Next == TEXT('r')) { /* skip CR */ }
				else Value.AppendChar(Next);
				continue;
			}
			if (C == TEXT('"'))
			{
				bClosed = true;
				break;
			}
			Value.AppendChar(C);
		}
		if (!bClosed) continue;
		Value.ReplaceInline(TEXT("|n"), TEXT("\n"));
		Value.ReplaceInline(TEXT("%%"), TEXT("%"));
		OutMap.Add(Key, MoveTemp(Value));
	}
}

FString FWowLocalizedStrings::StripColorCodes(const FString& Input)
{
	FString Out;
	Out.Reserve(Input.Len());
	for (int32 I = 0; I < Input.Len(); ++I)
	{
		if (Input[I] == TEXT('|') && I + 1 < Input.Len())
		{
			const TCHAR Next = Input[I + 1];
			if ((Next == TEXT('c') || Next == TEXT('C')) && I + 9 < Input.Len())
			{
				I += 9;
				continue;
			}
			if (Next == TEXT('r') || Next == TEXT('R'))
			{
				I += 1;
				continue;
			}
			if (Next == TEXT('n') || Next == TEXT('N'))
			{
				Out.AppendChar(TEXT('\n'));
				I += 1;
				continue;
			}
		}
		Out.AppendChar(Input[I]);
	}
	return Out;
}

void FWowLocalizedStrings::LoadFromMpq(const FMpqManager& Mpq)
{
	if (!Mpq.IsInitialized()) return;

	const FString SourceKey = Mpq.GetDataPath() + TEXT("|") + WowLocale::Get()
		+ TEXT("|") + (Mpq.GetAssetProfile() == EWowAssetProfile::OriginalWotlk335 ? TEXT("0") : TEXT("1"));
	{
		FScopeLock Guard(&Lock);
		if (LoadedSourceKey == SourceKey && !GlueMap.IsEmpty() && !GlobalMap.IsEmpty())
		{
			return;
		}
		// Never downgrade already-loaded override strings back to OriginalWotlk335-only data.
		if (Mpq.GetAssetProfile() == EWowAssetProfile::OriginalWotlk335 && !GlueMap.IsEmpty() && !GlobalMap.IsEmpty())
		{
			return;
		}
	}

	TMap<FString, FString> NewGlue;
	TMap<FString, FString> NewGlobal;
	TMap<uint64, FString> NewSubClasses;
	TArray<FString> NewTips;

	TArray<uint8> Data;
	if (Mpq.ReadFile(TEXT("Interface\\GlueXML\\GlueStrings.lua"), Data))
	{
		ParseLuaStringTable(Data, NewGlue);
	}
	Data.Reset();
	if (Mpq.ReadFile(TEXT("Interface\\FrameXML\\GlobalStrings.lua"), Data))
	{
		ParseLuaStringTable(Data, NewGlobal);
	}

	// Loading-screen tips from DBFilesClient\GameTips.dbc
	Data.Reset();
	if (Mpq.ReadFile(TEXT("DBFilesClient\\GameTips.dbc"), Data))
	{
		FDbcParser Parser;
		if (Parser.Parse(Data) && Parser.GetFieldCount() >= 2)
		{
			const bool bLocalized = Parser.GetFieldCount() >= 18;
			for (uint32 Row = 0; Row < Parser.GetRecordCount(); ++Row)
			{
				FString Tip = bLocalized ? Parser.GetLocalizedString(Row, 1) : Parser.GetString(Row, 1);
				Tip = StripColorCodes(Tip).TrimStartAndEnd();
				if (!Tip.IsEmpty())
				{
					NewTips.Add(MoveTemp(Tip));
				}
			}
		}
	}

	// Localized item subclass names from DBFilesClient\ItemSubClass.dbc
	// WotLK 3.3.5a layout: col 0 = ClassID, col 1 = SubClassID, col 10..26 = DisplayName (localized string + flags).
	Data.Reset();
	if (Mpq.ReadFile(TEXT("DBFilesClient\\ItemSubClass.dbc"), Data))
	{
		FDbcParser Parser;
		if (Parser.Parse(Data) && Parser.GetFieldCount() >= 27)
		{
			for (uint32 Row = 0; Row < Parser.GetRecordCount(); ++Row)
			{
				const uint32 ClassId = Parser.GetUInt(Row, 0);
				const uint32 SubClassId = Parser.GetUInt(Row, 1);
				FString Name = Parser.GetLocalizedString(Row, 10).TrimStartAndEnd();
				if (!Name.IsEmpty())
				{
					const uint64 Key = (static_cast<uint64>(ClassId) << 32) | static_cast<uint64>(SubClassId);
					NewSubClasses.Add(Key, MoveTemp(Name));
				}
			}
		}
	}

	{
		FScopeLock Guard(&Lock);
		if (!NewGlue.IsEmpty()) GlueMap = MoveTemp(NewGlue);
		if (!NewGlobal.IsEmpty()) GlobalMap = MoveTemp(NewGlobal);
		if (!NewSubClasses.IsEmpty()) ItemSubClassMap = MoveTemp(NewSubClasses);
		if (!NewTips.IsEmpty()) GameTips = MoveTemp(NewTips);
		LoadedSourceKey = SourceKey;
	}

	UE_LOG(LogWowLocStrings, Log, TEXT("Loaded localized strings from MPQ: Glue=%d Global=%d ItemSubClass=%d GameTips=%d"),
		GlueMap.Num(), GlobalMap.Num(), ItemSubClassMap.Num(), GameTips.Num());
}

bool FWowLocalizedStrings::HasGlueStrings() const
{
	FScopeLock Guard(&Lock);
	return !GlueMap.IsEmpty();
}

bool FWowLocalizedStrings::HasGlobalStrings() const
{
	FScopeLock Guard(&Lock);
	return !GlobalMap.IsEmpty();
}

FString FWowLocalizedStrings::Glue(const TCHAR* Key, const TCHAR* Fallback) const
{
	if (!Key || !*Key) return Fallback ? FString(Fallback) : FString();
	FScopeLock Guard(&Lock);
	if (const FString* Found = GlueMap.Find(Key); Found && !Found->IsEmpty()) return *Found;
	if (const FString* Found = GlobalMap.Find(Key); Found && !Found->IsEmpty()) return *Found;
	return Fallback ? FString(Fallback) : FString();
}

FString FWowLocalizedStrings::Global(const TCHAR* Key, const TCHAR* Fallback) const
{
	if (!Key || !*Key) return Fallback ? FString(Fallback) : FString();
	FScopeLock Guard(&Lock);
	if (const FString* Found = GlobalMap.Find(Key); Found && !Found->IsEmpty()) return *Found;
	if (const FString* Found = GlueMap.Find(Key); Found && !Found->IsEmpty()) return *Found;
	return Fallback ? FString(Fallback) : FString();
}

FString FWowLocalizedStrings::FormatWowTemplate(const FString& Template, const TArray<FString>& Args)
{
	FString Out;
	Out.Reserve(Template.Len() + 32);
	int32 SeqIndex = 0;

	for (int32 I = 0; I < Template.Len(); ++I)
	{
		if (Template[I] != TEXT('%') || I + 1 >= Template.Len())
		{
			Out.AppendChar(Template[I]);
			continue;
		}
		if (Template[I + 1] == TEXT('%'))
		{
			Out.AppendChar(TEXT('%'));
			++I;
			continue;
		}

		// Parse optional positional index (%1$s), flags/width/precision (%.1f, %+d, %02d), and specifier (s/d/i/u/f/c).
		int32 Cursor = I + 1;
		int32 ArgIdx = -1;
		int32 NumStart = Cursor;
		while (Cursor < Template.Len() && FChar::IsDigit(Template[Cursor])) ++Cursor;
		if (Cursor > NumStart && Cursor < Template.Len() && Template[Cursor] == TEXT('$'))
		{
			ArgIdx = FCString::Atoi(*Template.Mid(NumStart, Cursor - NumStart)) - 1;
			++Cursor;
		}
		else
		{
			Cursor = I + 1;
		}

		// Skip flags, width, precision
		while (Cursor < Template.Len() && (Template[Cursor] == TEXT('-') || Template[Cursor] == TEXT('+')
			|| Template[Cursor] == TEXT(' ') || Template[Cursor] == TEXT('#') || Template[Cursor] == TEXT('.')
			|| FChar::IsDigit(Template[Cursor])))
		{
			++Cursor;
		}

		if (Cursor < Template.Len())
		{
			const TCHAR Spec = Template[Cursor];
			if (Spec == TEXT('s') || Spec == TEXT('d') || Spec == TEXT('i') || Spec == TEXT('u')
				|| Spec == TEXT('f') || Spec == TEXT('g') || Spec == TEXT('c') || Spec == TEXT('x') || Spec == TEXT('X'))
			{
				const int32 UseIdx = (ArgIdx >= 0) ? ArgIdx : SeqIndex++;
				if (Args.IsValidIndex(UseIdx))
				{
					Out += Args[UseIdx];
				}
				I = Cursor;
				continue;
			}
		}

		Out.AppendChar(Template[I]);
	}
	return Out;
}

FString FWowLocalizedStrings::FormatGlobal(const TCHAR* Key, const TCHAR* FallbackFmt, const TArray<FString>& Args) const
{
	return FormatWowTemplate(Global(Key, FallbackFmt), Args);
}

FString FWowLocalizedStrings::FormatGlue(const TCHAR* Key, const TCHAR* FallbackFmt, const TArray<FString>& Args) const
{
	return FormatWowTemplate(Glue(Key, FallbackFmt), Args);
}

FString FWowLocalizedStrings::ItemSubClassName(uint32 ClassId, uint32 SubClassId) const
{
	FScopeLock Guard(&Lock);
	const uint64 Key = (static_cast<uint64>(ClassId) << 32) | static_cast<uint64>(SubClassId);
	return ItemSubClassMap.FindRef(Key);
}

TArray<FString> FWowLocalizedStrings::GetGameTips() const
{
	FScopeLock Guard(&Lock);
	return GameTips;
}

FString FWowLocalizedStrings::CustomUi(const TCHAR* EnglishFallback, const TCHAR* ZhCnFallback, const TCHAR* ZhTwFallback)
{
	const FString Locale = WowLocale::Get();
	if (Locale.Equals(TEXT("zhTW"), ESearchCase::IgnoreCase) && ZhTwFallback && *ZhTwFallback)
	{
		return FString(ZhTwFallback);
	}
	if (Locale.Equals(TEXT("zhCN"), ESearchCase::IgnoreCase) && ZhCnFallback && *ZhCnFallback)
	{
		return FString(ZhCnFallback);
	}
	return EnglishFallback ? FString(EnglishFallback) : FString();
}
