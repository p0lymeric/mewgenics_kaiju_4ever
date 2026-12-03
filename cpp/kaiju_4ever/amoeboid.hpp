#pragma once

#include "utilities/signature.hpp"

#include <cstdint>
#include <optional>

// Main program declarations.
//
// polymeric 2026

// CONSTANTS

// Mod information

inline constexpr char MOD_AUTHOR[] = "polymeric";
inline constexpr char MOD_NAME[] = "Kaiju 4Ever";
inline constexpr char MOD_IDENTIFIER[] = "polymeric.kaiju_4ever";
inline constexpr char MOD_URL[] = "https://www.nexusmods.com/mewgenics/mods/328\nhttps://github.com/p0lymeric/mewgenics_kaiju_4ever";
inline constexpr char MOD_VERSION[] = "1.0.8";

// These signatures were extracted from Mewgenics.exe

// Semantic release version of the Mewgenics.exe binary last used to update hardcoded offsets
inline constexpr char EXE_VERSION[] = "1.2|21663";

// Anchor string used to export Mewgenics.exe version
// Tyler: "ok starting at 1.2 this string will be somewhere in the exe's static string pool"
//        "you can load the exe into memory and search for |MEWGENICSEXEVERSIONINFO| to find it"
// https://discord.com/channels/1233174948898668614/1233174948898668617/1575238864929292361
inline constexpr const auto DATAOFF_MEWGENICSEXEVERSIONINFO = PatternDescriptor::make<"7C 4D 45 57 47 45 4E 49 43 53 45 58 45 56 45 52 53 49 4F 4E 49 4E 46 4F 7C">();

// Function offsets are encoded as relative VAs
inline constexpr const auto ADDRESS_maybe_get_sql_properties_int64 = DirectSig::make<"48 89 54 24 10 55 53 56 57 41 56 48 8D 6C 24 C9 48 81 EC E0 00 00 00 49 8B F0 48 8B FA 48 8B D9">(0);
inline constexpr const auto ADDRESS_glaiel__BackgroundKaiju__unlocked_update = DirectSig::make<"48 89 5C 24 18 55 56 57 48 83 EC 70 0F 29 74 24 60 48 8B F9 48 8B 41 28 F2 0F 10 48 28 F2 0F 59 49 78">(0);

// Data offsets are encoded as relative VAs
inline constexpr const auto DATAOFF_glaiel__MewDirector__p_singleton = IndirectSig::make<"48 89 5C 24 10 48 89 4C 24 08 57 48 83 EC 40 48 8B CA 48 8B 05 ?? ?? ?? ?? 48 8B B8 A8 05 00 00">(21, 4, true, true);

// TLS variable offsets are encoded relative to the base VA of their TLS slot

// Verify that structure offsets have not changed from reference disassembly
// Kaiju's name "48 8B 93 A8 05 00 00  48 81 C2 !! !! 00 00" (*(p_MewDirector + 0x5a8) + 0x!!!)
// Need to then discriminate !! !! between GLOBALPROGRESSIONDATA_KAIJU_NAME_OFFSET_V1_0 or GLOBALPROGRESSIONDATA_KAIJU_NAME_OFFSET_V1_2
inline constexpr const auto VERIFY_glaiel__GlobalProgressionData__kaiju_name = DirectSig::make<"48 8B 1D ?? ?? ?? ?? 48 8B 93 A8 05 00 00 48 81 C2 ?? ?? 00 00 48 8D 71 40 48 3B F2 74 ?? 4C 8B 42 10">(0);
// SQL properties "48 8D 4B 38 E8" (*(p_MewDirector + 0x38))
inline constexpr const auto VERIFY_glaiel__MewDirector__properties = DirectSig::make<"45 33 C0 48 8B D0 48 8D 4B 38 E8 ?? ?? ?? ?? 48 8B D8 48 8D 4C 24 20 E8 ?? ?? ?? ?? 48 85 DB 74 ?? 48 89 6E 10">(0);

// Structure offsets are encoded relative to structure base
inline const ptrdiff_t MEWDIRECTOR_PROPERTIES_OFFSET = 0x38;
inline const ptrdiff_t MEWDIRECTOR_GLOBALPROGRESSIONDATA_OFFSET = 0x5a8;
inline const ptrdiff_t GLOBALPROGRESSIONDATA_KAIJU_NAME_OFFSET_V1_0 = 0x4b8;
inline const ptrdiff_t GLOBALPROGRESSIONDATA_KAIJU_NAME_OFFSET_V1_2 = 0x590;

// CROSS-TU DECLARATIONS

// Call to perform version-specific initialization of globalprogressiondata_kaiju_name_offset
// Exporter: kaiju_4ever.cpp
bool kaiju4ever_fallible_init();

// The "everything" struct
// Exporter: amoeboid.cpp
struct GlobalContext;
extern GlobalContext G;

// TYPE DECLARATIONS
enum class KaijuSetting {
    Pyrophina,
    Zaratana,
    Never,
    Auto,
};

inline std::string kaiju_setting_to_string(KaijuSetting level) {
    switch(level) {
        case KaijuSetting::Pyrophina:
            return "Pyrophina";
        case KaijuSetting::Zaratana:
            return "Zaratana";
        case KaijuSetting::Never:
            return "Never";
        case KaijuSetting::Auto:
            return "Auto";
    }
    return "Unknown";
}

struct GlobalContext {
    // amoeboid.dll offset.
    uintptr_t dll_base_va;
    uintptr_t dll_image_size;

    // Mewgenics.exe offset.
    uintptr_t host_exec_base_va;
    uintptr_t host_exec_image_size;

    // Whether it is permissible for the dll to self-eject.
    // (false if the dll cannot self-uninstall its hooks)
    bool dll_can_self_eject;

    // Mewgenics version, as extracted from the exe e.g. ("1.2|21663") (DATAOFF_MEWGENICSEXEVERSIONINFO)
    std::optional<std::string> mew_versioninfo;

    // Configuration
    KaijuSetting kaiju_setting;

    ptrdiff_t globalprogressiondata_kaiju_name_offset;
};
