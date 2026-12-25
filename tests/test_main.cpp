// main de core_tests: los tests comparan con los oráculos del FlatCAM original, así que reproducen sus errores
// (core/OriginalBugs.h); los que prueban las correcciones usan OriginalBugsScope(false).
#include <gtest/gtest.h>

#include "core/OriginalBugs.h"

#ifdef _WIN32
// Diagnóstico de una caída intermitente de Windows al salir del proceso (después de que el test pasa): con
// FLATCAM_CRASH_TRACE=1 se instala un manejador que imprime el código, la dirección, el módulo y la pila de la
// excepción fatal. Sin esa variable no cambia nada.
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <dbghelp.h>

namespace {

volatile LONG g_phase = 0;  // 0 = antes de los tests, 1 = corriendo, 2 = después de los tests (salida del proceso)

void describeAddress(void* address) {
    HMODULE module = nullptr;
    char name[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCSTR>(address), &module)) {
        GetModuleFileNameA(module, name, MAX_PATH);
    }
    char buffer[sizeof(SYMBOL_INFO) + 256] = {};
    auto* symbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = 255;
    DWORD64 displacement = 0;
    const char* symbolName = SymFromAddr(GetCurrentProcess(), reinterpret_cast<DWORD64>(address), &displacement, symbol)
                                 ? symbol->Name
                                 : "(sin símbolo)";
    std::fprintf(stderr, "  %p  %s+0x%llx  [%s +0x%llx]\n", address, symbolName,
                 static_cast<unsigned long long>(displacement), name,
                 static_cast<unsigned long long>(reinterpret_cast<char*>(address) - reinterpret_cast<char*>(module)));
}

LONG CALLBACK crashHandler(PEXCEPTION_POINTERS info) {
    const DWORD code = info->ExceptionRecord->ExceptionCode;
    // Solo las fatales (las de C++ y las de depuración son normales).
    if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_STACK_OVERFLOW && code != EXCEPTION_ILLEGAL_INSTRUCTION &&
        code != EXCEPTION_INT_DIVIDE_BY_ZERO && code != EXCEPTION_PRIV_INSTRUCTION && code != 0xC0000409 &&
        code != 0xC0000374)
        return EXCEPTION_CONTINUE_SEARCH;
    static LONG once = 0;
    if (InterlockedExchange(&once, 1)) return EXCEPTION_CONTINUE_SEARCH;
    std::fprintf(stderr, "\n=== CAIDA: codigo 0x%08lx fase=%ld hilo=%lu direccion=%p", static_cast<unsigned long>(code),
                 static_cast<long>(g_phase), static_cast<unsigned long>(GetCurrentThreadId()),
                 info->ExceptionRecord->ExceptionAddress);
    if (code == EXCEPTION_ACCESS_VIOLATION && info->ExceptionRecord->NumberParameters >= 2)
        std::fprintf(stderr, " tipo=%llu (0 lee, 1 escribe, 8 ejecuta) objetivo=%p",
                     static_cast<unsigned long long>(info->ExceptionRecord->ExceptionInformation[0]),
                     reinterpret_cast<void*>(info->ExceptionRecord->ExceptionInformation[1]));
    std::fprintf(stderr, " ===\n");
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES);
    SymInitialize(GetCurrentProcess(), nullptr, TRUE);
    describeAddress(info->ExceptionRecord->ExceptionAddress);
    void* frames[48];
    const USHORT n = CaptureStackBackTrace(0, 48, frames, nullptr);
    std::fprintf(stderr, "pila (%u):\n", static_cast<unsigned>(n));
    for (USHORT i = 0; i < n; ++i) describeAddress(frames[i]);
    std::fflush(stderr);
    return EXCEPTION_CONTINUE_SEARCH;
}

}  // namespace
#endif

int main(int argc, char** argv) {
#ifdef _WIN32
    const char* trace = std::getenv("FLATCAM_CRASH_TRACE");
    if (trace && trace[0] == '1') AddVectoredExceptionHandler(1, crashHandler);
#endif
    ::testing::InitGoogleTest(&argc, argv);
    flatcam::setReproduceOriginalBugs(true);
#ifdef _WIN32
    g_phase = 1;
#endif
    const int result = RUN_ALL_TESTS();
#ifdef _WIN32
    g_phase = 2;
#endif
    return result;
}
