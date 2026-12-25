#include <windows.h>

#include "loader.h"

BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        tgl::loader_init();
    }
    return TRUE;
}
