#include "amoeboid.hpp"
#include "utilities/debug_console.hpp"
#include "utilities/function_hook.hpp"
#include "utilities/memory.hpp"
#include "utilities/strings.hpp"
#include "utilities/portal.hpp"
#include "utilities/stopwatch.hpp"
#include "utilities/pe_view.hpp"

#include <fstream>

#include <windows.h>

#include "detours.h"

// Amoeboid
//
// A base DLL implementation for Mewgenics modding.
//
// polymeric 2026

GlobalContext G;

enum class AmoeboidErrorCode {
    Success,
    FailedToResolveSymbol,
    FailedToHook,
    FailedToUnhook,
    FallibleInitFailed,
};

std::string get_user_facing_error_message(AmoeboidErrorCode error_code) {
    std::string builder;
    switch(error_code) {
        case AmoeboidErrorCode::Success:
            builder += "A supposedly impossible error occurred where something failed successfully.\n";
            builder += "(but seriously, the author of this mod probably did something very silly if you are seeing this message)\n";
            break;
        case AmoeboidErrorCode::FailedToResolveSymbol:
            builder += std::format("A function/data symbol failed to resolve.\n");
            break;
        case AmoeboidErrorCode::FailedToHook:
            builder += std::format("A function hook failed to install.\n");
            break;
        case AmoeboidErrorCode::FailedToUnhook:
            builder += std::format("A function hook failed to uninstall.\n");
            break;
        case AmoeboidErrorCode::FallibleInitFailed:
            builder += std::format("The mod failed to initialize.\n");
            break;
    }

    builder += std::format("\nPlease check for a mod update or report an issue at:\n{}\n\n", MOD_URL);

    builder += std::format("Additional information:\n");
    builder += std::format("Mod: {} version {}\n", MOD_NAME, MOD_VERSION);
    builder += std::format("Mewgenics expected version: {} or below\n", EXE_VERSION);
    builder += std::format("Mewgenics actual version: {}\n", G.mew_versioninfo.has_value() ? *G.mew_versioninfo : "<unknown (probably lower than 1.2)>");

    return builder;
}

AmoeboidErrorCode on_attach() {
    // Fetch the Mewjector API if it is present
    MJ_SUPPORT_InitAPI(MOD_IDENTIFIER);

    // Actual virtual address where mapped executable begins
    HMODULE host_exec_module = GetModuleHandle(NULL);
    uintptr_t host_exec_base_va = reinterpret_cast<uintptr_t>(host_exec_module);
    size_t host_exec_image_size = get_pe_image_mapped_size(host_exec_module);
    G.host_exec_base_va = host_exec_base_va;
    G.host_exec_image_size = host_exec_image_size;

    // Map the raw executable for hashing and signature scanning
    PeView host_exec_pe_view;
    host_exec_pe_view.open(get_module_file_path(NULL));

    // Create a Win32 console window with which to print log messages. ENABLE_CONSOLE_LOGGING disables this for public release.
    ALLOC_CONSOLE();

    // Locate |MEWGENICSEXEVERSIONINFO|
    {
        MAKE_STOPWATCH_SCOPE(sct, "version string search");
        if(host_exec_pe_view.is_opened()) {
            // Extract |MEWGENICSEXEVERSIONINFO| if it exists
            std::span<const uint8_t> host_exec_pe_view_span = host_exec_pe_view.get_file_span();
            const uint8_t *start = DATAOFF_MEWGENICSEXEVERSIONINFO.find_unique_match_or_none(
                host_exec_pe_view_span.data(),
                host_exec_pe_view_span.size()
            );
            const uint8_t *limit = host_exec_pe_view_span.data() + host_exec_pe_view_span.size();
            if(start != nullptr) {
                constexpr size_t LENGTH_ANCHOR = sizeof("|MEWGENICSEXEVERSIONINFO|") - 1;
                constexpr size_t LENGTH_LIMIT = 64;
                const uint8_t *mid = start + LENGTH_ANCHOR;
                // Look for "|\0" in the next 64 characters
                for(size_t i = 0; i < LENGTH_LIMIT && (mid + i + 1) < limit; i++) {
                    if(mid[i] == '|' && mid[i + 1] == '\0') {
                        // Copy the version portion only and not the left nor right anchors
                        // e.g. "|MEWGENICSEXEVERSIONINFO|1.2|21663|\0" => "1.2|21663"
                        G.mew_versioninfo = std::string(mid, mid + i);
                        break;
                    }
                }
            }
        }
    }

    // Show or hide the kaiju based on the contents of a simple text file
    // (hacky configuration system)
    std::filesystem::path dll_path = get_module_file_path(reinterpret_cast<HMODULE>(G.dll_base_va));
    std::string dll_stem = dll_path.stem().string();
    G.kaiju_setting = KaijuSetting::Pyrophina;
    {
        std::ifstream simple_config_file(dll_path.parent_path() / "kaiju_4ever.txt");
        if(simple_config_file.is_open()) {
            std::string first_line;
            std::getline(simple_config_file, first_line);
            if(first_line.find("zaratana") != std::string::npos) {
                G.kaiju_setting = KaijuSetting::Zaratana;
            } else if(first_line.find("never") != std::string::npos) {
                // *gasp*, how could you!
                G.kaiju_setting = KaijuSetting::Never;
            } else if(first_line.find("auto") != std::string::npos) {
                G.kaiju_setting = KaijuSetting::Auto;
            }
            // otherwise pyrophina will be shown
        }
        simple_config_file.close();
    }

    D::info("Initializing {} version {}", MOD_NAME, MOD_VERSION);
    D::info("kaiju_setting: {}", kaiju_setting_to_string(G.kaiju_setting));
    // D::info("Hook base VA: 0x{:x}", G.dll_base_va);
    // D::info("Hook mapped size: {}\n", G.dll_image_size);
    // D::info("Mewgenics version: {}\n", G.mew_versioninfo.has_value() ? *G.mew_versioninfo : "<unknown (probably < 1.2)>");
    // D::info("Executable base VA: 0x{:x}", host_exec_base_va);
    // D::info("Executable mapped size: {}\n", host_exec_image_size);

    // Resolve symbols (calculate VAs, do proc lookups, do signature scans)
    {
        MAKE_STOPWATCH_SCOPE(sct, "symbol resolution");
        // Resolve portals (trampolines to functions and data)
        if(!SPortalRegistry::resolve_portals(host_exec_base_va, host_exec_pe_view)) {
            return AmoeboidErrorCode::FailedToResolveSymbol;
        }
        // Resolve function hook targets
        if(!SFunctionHookRegistry::resolve_hooks(host_exec_base_va, host_exec_pe_view, 0)) {
            return AmoeboidErrorCode::FailedToResolveSymbol;
        }
    }

    // Perform fallible init
    {
        if(!kaiju4ever_fallible_init()) {
            return AmoeboidErrorCode::FallibleInitFailed;
        }
    }

    // Try to install function hooks
    {
        MAKE_STOPWATCH_SCOPE(sct, "function hook installation");
        G.dll_can_self_eject = true;
        if(SFunctionHookRegistry::api_is_present(EFunctionHookProvider::Mewjector)) {
            // Use Mewjector if present for coordinated hooking
            if(!SFunctionHookRegistry::install_hooks(EFunctionHookProvider::Mewjector, 0)) {
                return AmoeboidErrorCode::FailedToHook;
            }
            G.dll_can_self_eject = false;
        } else {
            if(!SFunctionHookRegistry::install_hooks(EFunctionHookProvider::Detours, 0)) {
                return AmoeboidErrorCode::FailedToHook;
            }
        }
    }

    return AmoeboidErrorCode::Success;
}

AmoeboidErrorCode on_unload_detach() {
    D::info("Uninitializing {} (Unload)", MOD_NAME);
    // Try to gracefully remove our hooks if this dll was ejected by an external tool (e.g. via System Informer).
    if(!SFunctionHookRegistry::uninstall_hooks_all(true)) {
        return AmoeboidErrorCode::FailedToUnhook;
    }
    return AmoeboidErrorCode::Success;
}

AmoeboidErrorCode on_exitprocess_detach() {
    D::info("Uninitializing {} (ExitProcess)", MOD_NAME);
    // May as well clean up resources properly, even if the process is going down.
    // Remove hooks, but don't fail if the API is unable to uninstall hooks.
    if(!SFunctionHookRegistry::uninstall_hooks_all(false)) {
        return AmoeboidErrorCode::FailedToUnhook;
    }
    return AmoeboidErrorCode::Success;
}

void on_error(bool is_detach, AmoeboidErrorCode error_code) {
    std::string user_facing_error_message = get_user_facing_error_message(error_code);
    if(is_detach) {
        D::error("An unrecoverable error occurred during uninitialization.");
        D::error("{}", user_facing_error_message);
        // don't pop up an error message on uninit
    } else {
        D::error("An unrecoverable error occurred during initialization.");
        D::error("{}", user_facing_error_message);

        // would be good to flash a user-visible message, but an exclusive fullscreen window will aggressively fight to be on top and obscure the error message
        // std::wstring caption_wstring = std::format(L"Error - {}", convert_utf8_string_to_utf16_wstring(MOD_NAME));
        // std::wstring user_facing_error_message_wstring = convert_utf8_string_to_utf16_wstring(user_facing_error_message);
        // MessageBoxW(NULL, user_facing_error_message_wstring.c_str(), caption_wstring.c_str(), MB_OK | MB_ICONERROR | MB_TOPMOST);
    }
}

void final_rites() {
    FREE_CONSOLE();
}

BOOL WINAPI DllMain(
    HINSTANCE hinstDLL,  // handle to DLL module
    DWORD fdwReason,     // reason for calling function
    LPVOID lpReserved    // reserved
) {
    if(DetourIsHelperProcess()) {
        return TRUE;
    }

    AmoeboidErrorCode error_code = AmoeboidErrorCode::Success;

    // Perform actions based on the reason for calling.
    switch(fdwReason) {
        case DLL_PROCESS_ATTACH:
            // Initialize once for each new process.
            // Return FALSE to fail DLL load.
            DetourRestoreAfterWith();

            G.dll_base_va = reinterpret_cast<uintptr_t>(hinstDLL);
            G.dll_image_size = get_pe_image_mapped_size(hinstDLL);

            error_code = on_attach();

            break;

        case DLL_THREAD_ATTACH:
            // Do thread-specific initialization.
            break;

        case DLL_THREAD_DETACH:
            // Do thread-specific cleanup.
            break;

        case DLL_PROCESS_DETACH:
            // Perform any necessary cleanup.
            if(lpReserved == NULL) {
                // traversed when the dll is ejected
                error_code = on_unload_detach();
            } else {
                // traversed when Mewgenics is exiting
                error_code = on_exitprocess_detach();
            }
            break;
    }

    if(error_code != AmoeboidErrorCode::Success) {
        on_error(fdwReason == DLL_PROCESS_DETACH, error_code);
    }

    if(fdwReason == DLL_PROCESS_DETACH) {
        final_rites();
    }

    // Successful DLL_PROCESS_ATTACH.
    return TRUE;
}
