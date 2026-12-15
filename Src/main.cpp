#include "pch.h"
#include <climits>
#include <cstdlib>
#include <cwchar>
#include <shellapi.h>
#include "MainApp.h"

namespace {

// 错误提示直写 STD_ERROR_HANDLE：fwprintf/freopen_s 会把 CRT 宽字符 stdio
// 整套拉进 exe（实测约 +40KB），这里只保留固定 ASCII 文案。
void PrintErr(const char* msg) {
    if (GetConsoleWindow() == nullptr) AttachConsole(ATTACH_PARENT_PROCESS);
    HANDLE h = GetStdHandle(STD_ERROR_HANDLE);
    if (h == INVALID_HANDLE_VALUE || h == nullptr) return;
    DWORD len = 0;
    while (msg[len] != '\0') ++len;
    DWORD written = 0;
    WriteFile(h, msg, len, &written, nullptr);
}

bool ParseInt(const wchar_t* s, int& out) {
    if (s == nullptr || *s == L'\0') return false;
    wchar_t* end = nullptr;
    const long v = wcstol(s, &end, 10);
    if (end == s || *end != L'\0' || v < INT_MIN || v > INT_MAX) return false;
    out = static_cast<int>(v);
    return true;
}

// 逗号分隔的四个整数，替代 swscanf_s 的 "%ld,%ld,%ld,%ld"。
bool ParseRegion(const wchar_t* s, long out[4]) {
    for (int i = 0; i < 4; ++i) {
        if (s == nullptr) return false;
        wchar_t* end = nullptr;
        const long v = wcstol(s, &end, 10);
        if (end == s) return false;
        out[i] = v;
        s = end;
        if (i < 3) {
            if (*s != L',') return false;
            ++s;
        } else if (*s != L'\0') {
            return false;
        }
    }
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
                PrintErr("Invalid --limit\n");
                return false;
            }
            g_maxStitchHeight = limit;
            continue;
        }
        if (const wchar_t* v = MatchKey(arg, L"--region")) {
            long rc[4]{};
            if (!ParseRegion(v, rc) || rc[2] <= 0 || rc[3] <= 0) {
                LocalFree(argv);
                PrintErr("Invalid --region\n");
                return false;
            }
            cli.hasRegion = true;
            cli.region = { rc[0], rc[1], rc[0] + rc[2], rc[1] + rc[3] };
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
                PrintErr("Invalid --output\n");
                return false;
            }
            cli.output = full;
            continue;
        }
        LocalFree(argv);
        PrintErr("Unknown argument\n");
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
