// zig-cxx.exe — drop-in CMAKE_CXX_COMPILER wrapper: forwards to `zig c++`.
// CMake invokes the compiler as a single executable; zig needs the `c++`
// subcommand, so this shim prepends it. Used only for the LSP/build-lsp
// CMake configure (see CMakeLists.txt header).
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char kZig[] = "D:\\tools\\zig-windows-x86_64-0.13.0\\zig.exe";

// Append `a` to `out` as a quoted Windows command-line token.
static void append_quoted(char* out, size_t cap, const char* a) {
    const size_t n = strlen(a);
    size_t j = strlen(out);
    if (j + n + 3 >= cap) return;
    out[j++] = '"';
    for (size_t i = 0; i < n; ++i) {
        if (a[i] == '\\') {
            size_t k = 0;
            while (i + k < n && a[i + k] == '\\') ++k;
            int quote_follows = (i + k < n && a[i + k] == '"');
            for (size_t q = 0; q < k * 2 + (quote_follows ? 1 : 0); ++q) out[j++] = '\\';
            i += k - 1;
        } else if (a[i] == '"') {
            out[j++] = '\\'; out[j++] = '"';
        } else out[j++] = a[i];
    }
    out[j++] = '"'; out[j] = 0;
}

int main(int argc, char** argv) {
    size_t cap = 1 << 16;
    char* cmd = (char*)malloc(cap);
    cmd[0] = 0;
    append_quoted(cmd, cap, kZig);
    strncat(cmd, " c++", cap - strlen(cmd) - 1);
    for (int i = 1; i < argc; ++i) {
        strncat(cmd, " ", cap - strlen(cmd) - 1);
        append_quoted(cmd, cap, argv[i]);
    }
    STARTUPINFOA si; PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof si); si.cb = sizeof si;
    memset(&pi, 0, sizeof pi);
    if (!CreateProcessA(NULL, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
        fprintf(stderr, "zig-cxx: CreateProcess failed %lu\n", GetLastError());
        return 1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    free(cmd);
    return (int)code;
}
