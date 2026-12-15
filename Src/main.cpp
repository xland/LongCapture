#include "pch.h"
#include <climits>
#include <cstdlib>
#include <cwchar>
#include <shellapi.h>
#include "MainApp.h"

namespace {

void EnsureStderr() {
    if (GetConsoleWindow() == nullptr && AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE* stream = nullptr;
        freopen_s(&stream, "CONOUT$", "w", stderr);
    }
}

bool ParseInt(const wchar_t* s, int& out) {
    if (s == nullptr || *s == L'\0') return false;
    wchar_t* end = nullptr;
    const long v = wcstol(s, &end, 10);
    if (end == s || *end != L'\0' || v < INT_MIN || v > INT_MAX) return false;
    out = static_cast<int>(v);
    return true;
}

const wchar_t* MatchKey(const wchar_t* arg, const wchar_t* key) {
    const size_t n = wcslen(key);
    if (_wcsnicmp(arg, key, n) == 0 && arg[n] == L'=') return arg + n + 1;
    return nullptr;
}

// 返回 false = 参数错误。
bool ParseCommandLine(CliOptions& cli) {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv == nullptr) return false;
    for (int i = 1; i < argc; ++i) {
        const wchar_t* arg = argv[i];
        if (const wchar_t* v = MatchKey(arg, L"--limit")) {
            int limit = 0;
            if (!ParseInt(v, limit)) {
                LocalFree(argv);
                EnsureStderr();
                fwprintf(stderr, L"Invalid --limit: %ls\n", v);
                return false;
            }
            g_maxStitchHeight = limit;
            continue;
        }
        if (const wchar_t* v = MatchKey(arg, L"--region")) {
            long x = 0, y = 0, w = 0, h = 0;
            if (swscanf_s(v, L"%ld,%ld,%ld,%ld", &x, &y, &w, &h) != 4 || w <= 0 || h <= 0) {
                LocalFree(argv);
                EnsureStderr();
                fwprintf(stderr, L"Invalid --region: %ls\n", v);
                return false;
            }
            cli.hasRegion = true;
            cli.region = { x, y, x + w, y + h };
            continue;
        }
        if (const wchar_t* v = MatchKey(arg, L"--output")) {
            if (*v == L'\0') {
                LocalFree(argv);
                return false;
            }
            wchar_t full[MAX_PATH]{};
            if (GetFullPathNameW(v, MAX_PATH, full, nullptr) == 0) {
                LocalFree(argv);
                EnsureStderr();
                fwprintf(stderr, L"Invalid --output: %ls\n", v);
                return false;
            }
            cli.output = full;
            continue;
        }
        LocalFree(argv);
        EnsureStderr();
        fwprintf(stderr, L"Unknown argument: %ls\n", arg);
        return false;
    }
    LocalFree(argv);
    return true;
}

}  // namespace

int WINAPI wWinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ PWSTR, _In_ int) {
    CliOptions cli;
    if (!ParseCommandLine(cli)) return 1;

    MainApp app;
    return app.run(cli);
}
