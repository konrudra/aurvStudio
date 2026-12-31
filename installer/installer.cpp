// AURVSTUDIO 3.0 Setup — native Win32 GUI installer / uninstaller (original code).
//
// The application executable is embedded as a byte array in payload.h, which
// build.sh generates from dist/AURVSTUDIO.exe before compiling this file and
// deletes again afterwards (payload.h is generated, never committed; see
// .gitignore). If payload.h is missing/empty this installer still compiles,
// but Install reports an error instead of writing anything.
//
// Behaviour:
//   AURVSTUDIO-Setup.exe              GUI install
//   AURVSTUDIO-Setup.exe /S           silent install   (also --silent)
//   Uninstall.exe --uninstall       GUI uninstall    (also /uninstall)
//   Uninstall.exe --uninstall /S    silent uninstall
//
// Install target : %LOCALAPPDATA%\AURVSTUDIO\AURVSTUDIO.exe  (per-user, no admin)
// Shortcuts      : Desktop + Start Menu\Programs\AURVSTUDIO.lnk
// Note           : installs beside (does not remove) any AURVWave 2.0 install;
//                  .aurv v2 projects still open in AURVSTUDIO 3.0.
// Uninstall info : HKCU\Software\Microsoft\Windows\CurrentVersion\
//                  Uninstall\AURVSTUDIO, plus a copy of this exe as
//                  %LOCALAPPDATA%\AURVSTUDIO\Uninstall.exe
//
// Build (done by ../build.sh):
//   zig c++ -target x86_64-windows-gnu -O2 -std=c++17 -municode \
//       -o dist/AURVSTUDIO-Setup.exe installer/installer.cpp \
//       -lshell32 -lole32 -luuid -luser32 -lkernel32 -ladvapi32 -lgdi32 \
//       -Wl,--subsystem,windows

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <objbase.h>
#include <string>
#include <vector>

// ---------------------------------------------------------------- payload ---
#if defined(__has_include)
#  if __has_include("payload.h")
#    include "payload.h"   // generated: kPayload[], kPayloadSize
#    define AURV_HAVE_PAYLOAD 1
#  endif
#endif
#ifndef AURV_HAVE_PAYLOAD
static const unsigned char kPayload[] = {0};
static const unsigned int  kPayloadSize = 0;  // 0 => no payload embedded
#endif

namespace {

const wchar_t* kAppName     = L"AURVSTUDIO";
const wchar_t* kVersion     = L"3.0";
const wchar_t* kPublisher   = L"Rudra";
const wchar_t* kExeName     = L"AURVSTUDIO.exe";
const wchar_t* kUninstName  = L"Uninstall.exe";
const wchar_t* kRegKey      =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\AURVSTUDIO";

bool g_silent = false;
bool g_uninstall = false;

// ------------------------------------------------------------- path helpers -
std::wstring JoinPath(const std::wstring& dir, const std::wstring& name) {
    if (dir.empty()) return name;
    if (dir.back() == L'\\' || dir.back() == L'/') return dir + name;
    return dir + L"\\" + name;
}

std::wstring KnownFolder(int csidl) {
    wchar_t buf[MAX_PATH] = {0};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, csidl, nullptr,
                                   SHGFP_TYPE_CURRENT, buf)))
        return buf;
    return L"";
}

// %LOCALAPPDATA%\AURVSTUDIO
std::wstring InstallDir() {
    wchar_t buf[MAX_PATH] = {0};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    std::wstring base = (n > 0 && n < MAX_PATH)
        ? std::wstring(buf)
        : KnownFolder(CSIDL_LOCAL_APPDATA);
    if (base.empty()) return L"";
    return JoinPath(base, kAppName);
}

std::wstring SelfPath() {
    std::vector<wchar_t> buf(MAX_PATH);
    DWORD n = GetModuleFileNameW(nullptr, buf.data(), (DWORD)buf.size());
    while (n == buf.size()) {  // truncated: grow and retry
        buf.resize(buf.size() * 2);
        n = GetModuleFileNameW(nullptr, buf.data(), (DWORD)buf.size());
    }
    return std::wstring(buf.data(), n);
}

bool EnsureDir(const std::wstring& dir) {
    if (dir.empty()) return false;
    if (CreateDirectoryW(dir.c_str(), nullptr)) return true;
    if (GetLastError() == ERROR_ALREADY_EXISTS) return true;
    // Create missing parents one level at a time.
    size_t pos = dir.find_last_of(L"\\/");
    if (pos == std::wstring::npos || pos == 0) return false;
    if (!EnsureDir(dir.substr(0, pos))) return false;
    return CreateDirectoryW(dir.c_str(), nullptr) ||
           GetLastError() == ERROR_ALREADY_EXISTS;
}

bool WriteFileBytes(const std::wstring& path, const unsigned char* data,
                    size_t size) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    size_t done = 0;
    bool ok = true;
    while (done < size) {
        DWORD chunk = (DWORD)((size - done > 1u << 20) ? (1u << 20)
                                                       : (size - done));
        DWORD wrote = 0;
        if (!WriteFile(h, data + done, chunk, &wrote, nullptr) || wrote == 0) {
            ok = false;
            break;
        }
        done += wrote;
    }
    CloseHandle(h);
    if (!ok) DeleteFileW(path.c_str());
    return ok;
}

bool SamePath(const std::wstring& a, const std::wstring& b) {
    return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL;
}

// --------------------------------------------------------------- shortcuts --
bool CreateShortcut(const std::wstring& linkPath, const std::wstring& target,
                    const std::wstring& workDir, const std::wstring& desc) {
    IShellLinkW* link = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_IShellLinkW, (void**)&link);
    if (FAILED(hr) || !link) return false;
    link->SetPath(target.c_str());
    link->SetWorkingDirectory(workDir.c_str());
    link->SetDescription(desc.c_str());
    link->SetIconLocation(target.c_str(), 0);
    IPersistFile* file = nullptr;
    hr = link->QueryInterface(IID_IPersistFile, (void**)&file);
    bool ok = false;
    if (SUCCEEDED(hr) && file) {
        ok = SUCCEEDED(file->Save(linkPath.c_str(), TRUE));
        file->Release();
    }
    link->Release();
    return ok;
}

std::vector<std::wstring> ShortcutPaths() {
    std::vector<std::wstring> out;
    std::wstring desktop = KnownFolder(CSIDL_DESKTOPDIRECTORY);
    std::wstring programs = KnownFolder(CSIDL_PROGRAMS);
    if (!desktop.empty())  out.push_back(JoinPath(desktop, L"AURVSTUDIO.lnk"));
    if (!programs.empty()) out.push_back(JoinPath(programs, L"AURVSTUDIO.lnk"));
    return out;
}

// ---------------------------------------------------------------- registry --
bool RegSetString(HKEY key, const wchar_t* name, const std::wstring& value) {
    return RegSetValueExW(key, name, 0, REG_SZ,
                          (const BYTE*)value.c_str(),
                          (DWORD)((value.size() + 1) * sizeof(wchar_t))) ==
           ERROR_SUCCESS;
}

bool WriteUninstallRegistry(const std::wstring& dir) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRegKey, 0, nullptr, 0,
                        KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return false;
    std::wstring exe = JoinPath(dir, kExeName);
    std::wstring uninst = JoinPath(dir, kUninstName);
    bool ok = true;
    ok &= RegSetString(key, L"DisplayName", L"AURVSTUDIO 3.0");
    ok &= RegSetString(key, L"DisplayVersion", kVersion);
    ok &= RegSetString(key, L"Publisher", kPublisher);
    ok &= RegSetString(key, L"InstallLocation", dir);
    ok &= RegSetString(key, L"DisplayIcon", exe);
    ok &= RegSetString(key, L"UninstallString",
                       L"\"" + uninst + L"\" --uninstall");
    ok &= RegSetString(key, L"QuietUninstallString",
                       L"\"" + uninst + L"\" --uninstall /S");
    DWORD sizeKb = (DWORD)((kPayloadSize + 1023) / 1024);
    RegSetValueExW(key, L"EstimatedSize", 0, REG_DWORD, (const BYTE*)&sizeKb,
                   sizeof(sizeKb));
    DWORD one = 1;
    RegSetValueExW(key, L"NoModify", 0, REG_DWORD, (const BYTE*)&one, sizeof(one));
    RegSetValueExW(key, L"NoRepair", 0, REG_DWORD, (const BYTE*)&one, sizeof(one));
    RegCloseKey(key);
    return ok;
}

// ------------------------------------------------------------- install core -
struct Result {
    bool ok = false;
    std::wstring message;
};

Result DoInstall() {
    if (kPayloadSize == 0) {
        return {false,
                L"This setup file has no AURVSTUDIO payload embedded "
                L"(payload.h was missing at build time).\n"
                L"Rebuild with build.sh so the application is embedded, "
                L"or use the portable zip instead."};
    }
    std::wstring dir = InstallDir();
    if (dir.empty())
        return {false, L"Could not find %LOCALAPPDATA% on this PC."};
    if (!EnsureDir(dir))
        return {false, L"Could not create the install folder:\n" + dir};

    std::wstring exe = JoinPath(dir, kExeName);
    if (!WriteFileBytes(exe, kPayload, kPayloadSize)) {
        return {false,
                L"Could not write:\n" + exe +
                L"\n\nIf AURVSTUDIO is currently running, close it and retry."};
    }

    // Copy ourselves as the uninstaller (unless we already are that file).
    std::wstring uninst = JoinPath(dir, kUninstName);
    std::wstring self = SelfPath();
    if (!SamePath(self, uninst))
        CopyFileW(self.c_str(), uninst.c_str(), FALSE);  // best effort

    // Shortcuts (best effort: a missing shortcut must not fail the install).
    for (const std::wstring& link : ShortcutPaths())
        CreateShortcut(link, exe, dir, L"AURVSTUDIO DAW");

    if (!WriteUninstallRegistry(dir)) {
        return {false,
                L"AURVSTUDIO was copied to:\n" + dir +
                L"\nbut writing the uninstall registry entry failed."};
    }
    return {true, L"AURVSTUDIO 3.0 installed to:\n" + dir +
                  L"\n\nShortcuts were added to the Desktop and Start Menu."};
}

Result DoUninstall() {
    std::wstring dir = InstallDir();
    if (dir.empty())
        return {false, L"Could not find %LOCALAPPDATA% on this PC."};
    std::wstring exe = JoinPath(dir, kExeName);
    std::wstring uninst = JoinPath(dir, kUninstName);
    std::wstring self = SelfPath();

    bool exeRemoved = DeleteFileW(exe.c_str()) ||
                      GetLastError() == ERROR_FILE_NOT_FOUND;
    for (const std::wstring& link : ShortcutPaths()) DeleteFileW(link.c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, kRegKey);

    if (!SamePath(self, uninst)) {
        DeleteFileW(uninst.c_str());
        RemoveDirectoryW(dir.c_str());  // only succeeds when empty
    } else {
        // We are the running Uninstall.exe: a process cannot delete its own
        // image, so hand the final cleanup to a detached cmd that waits a
        // moment, deletes this file, then removes the (now empty) folder.
        std::wstring cmd = L"cmd.exe /c ping -n 2 127.0.0.1 >nul & del /f /q \"" +
                           uninst + L"\" & rmdir \"" + dir + L"\"";
        std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
        cmdBuf.push_back(L'\0');
        STARTUPINFOW si = {sizeof(si)};
        PROCESS_INFORMATION pi = {};
        if (CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, FALSE,
                           CREATE_NO_WINDOW | DETACHED_PROCESS, nullptr,
                           nullptr, &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        } else {
            // Fallback: delete on next reboot.
            MoveFileExW(uninst.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
        }
    }

    if (!exeRemoved) {
        return {false,
                L"Could not delete:\n" + exe +
                L"\n\nIf AURVSTUDIO is currently running, close it and retry. "
                L"Shortcuts and registry entry were already removed."};
    }
    return {true, L"AURVSTUDIO has been uninstalled."};
}

// --------------------------------------------------------------------- GUI --
HWND g_status = nullptr;
HWND g_actionBtn = nullptr;
HWND g_launchCheck = nullptr;
bool g_done = false;

void SetStatus(const std::wstring& text) {
    if (g_status) SetWindowTextW(g_status, text.c_str());
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        HINSTANCE inst = ((CREATESTRUCTW*)lp)->hInstance;
        HFONT font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        auto add = [&](const wchar_t* cls, const wchar_t* text, DWORD style,
                       int x, int y, int w, int h, int id) {
            HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style,
                                     x, y, w, h, hwnd, (HMENU)(INT_PTR)id,
                                     inst, nullptr);
            SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);
            return c;
        };
        std::wstring intro = g_uninstall
            ? L"Remove AURVSTUDIO 3.0 from this PC?\n"
              L"This deletes the program, its shortcuts and its uninstall "
              L"entry. Your saved .aurv projects are not touched."
            : L"Install AURVSTUDIO 3.0 — a native Windows DAW by Rudra.\n"
              L"Installs per-user (no admin needed) to:\n" +
              InstallDir();
        add(L"STATIC", intro.c_str(), SS_LEFT, 20, 16, 420, 64, -1);
        if (!g_uninstall) {
            g_launchCheck = add(L"BUTTON", L"Launch AURVSTUDIO after install",
                                BS_AUTOCHECKBOX, 20, 86, 300, 22, 3);
            SendMessageW(g_launchCheck, BM_SETCHECK, BST_CHECKED, 0);
        }
        g_status = add(L"STATIC", L"", SS_LEFT, 20, 116, 420, 58, -1);
        g_actionBtn = add(L"BUTTON", g_uninstall ? L"Uninstall" : L"Install",
                          BS_DEFPUSHBUTTON, 240, 182, 96, 30, 1);
        add(L"BUTTON", L"Close", BS_PUSHBUTTON, 344, 182, 96, 30, 2);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == 1 && !g_done) {  // Install / Uninstall
            EnableWindow(g_actionBtn, FALSE);
            SetStatus(g_uninstall ? L"Uninstalling..." : L"Installing...");
            Result r = g_uninstall ? DoUninstall() : DoInstall();
            SetStatus(r.message);
            if (r.ok) {
                g_done = true;
                SetWindowTextW(g_actionBtn, L"Done");
                if (!g_uninstall && g_launchCheck &&
                    SendMessageW(g_launchCheck, BM_GETCHECK, 0, 0) == BST_CHECKED) {
                    std::wstring exe = JoinPath(InstallDir(), kExeName);
                    ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr,
                                  InstallDir().c_str(), SW_SHOWNORMAL);
                }
            } else {
                EnableWindow(g_actionBtn, TRUE);
                MessageBoxW(hwnd, r.message.c_str(), L"AURVSTUDIO 3.0 Setup",
                            MB_OK | MB_ICONERROR);
            }
        } else if (LOWORD(wp) == 2) {  // Close
            DestroyWindow(hwnd);
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int RunGui(HINSTANCE inst) {
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));  // IDC_ARROW
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = L"AURVSTUDIOSetup";
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));  // icon from aurv.rc
    if (!wc.hIcon) wc.hIcon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));  // IDI_APPLICATION
    RegisterClassW(&wc);

    RECT r = {0, 0, 460, 228};
    AdjustWindowRect(&r, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, FALSE);
    int w = r.right - r.left, h = r.bottom - r.top;
    int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"AURVSTUDIO 3.0 Setup",
                                WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
                                x, y, w, h, nullptr, nullptr, inst, nullptr);
    if (!hwnd) return 1;
    ShowWindow(hwnd, SW_SHOWNORMAL);
    UpdateWindow(hwnd);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}

bool ArgIs(const wchar_t* arg, const wchar_t* a, const wchar_t* b) {
    return _wcsicmp(arg, a) == 0 || _wcsicmp(arg, b) == 0;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; argv && i < argc; i++) {
        if (ArgIs(argv[i], L"/S", L"--silent") ||
            ArgIs(argv[i], L"/silent", L"-s"))
            g_silent = true;
        else if (ArgIs(argv[i], L"--uninstall", L"/uninstall"))
            g_uninstall = true;
    }
    if (argv) LocalFree(argv);

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    int rc;
    if (g_silent) {
        Result r = g_uninstall ? DoUninstall() : DoInstall();
        rc = r.ok ? 0 : 1;
    } else {
        rc = RunGui(inst);
    }
    CoUninitialize();
    return rc;
}
