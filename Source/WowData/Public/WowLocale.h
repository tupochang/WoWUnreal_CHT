#pragma once
#include "CoreMinimal.h"

// Runtime language (DBC, auth challenge, Lua GetLocale) can be decoupled from
// the on-disk MPQ subfolder (AssetLocale) for patched clients such as enGB-zhCN.
namespace WowLocale
{
    WOWDATA_API FString Get();
    WOWDATA_API FString AssetLocale();
    WOWDATA_API uint32 DbcIndex();
    WOWDATA_API uint32 DbcIndexForLocale(const FString& Code);
}
