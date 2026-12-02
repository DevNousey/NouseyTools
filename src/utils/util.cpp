#include "util.h"
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <cstdio>
#include <cmath>
#include <ctime>
#include <mutex>
namespace util {
std::wstring widen(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}
std::string narrow(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}
fs::path path(const std::string& s) { return fs::path(widen(s)); }
std::string str(const fs::path& p) { return narrow(p.wstring()); }
fs::path exeDir() {
    wchar_t b[32768];
    GetModuleFileNameW(nullptr, b, 32768);
    return fs::path(b).parent_path();
}
static fs::path env(const wchar_t* name) {
    wchar_t b[32768];
    DWORD n = GetEnvironmentVariableW(name, b, 32768);
    return n && n < 32768 ? fs::path(b) : fs::path();
}
fs::path dataDir() {
    fs::path p = env(L"LOCALAPPDATA");
    if (p.empty()) p = exeDir();
    p /= L"NouseyTools";
    std::error_code ec;
    fs::create_directories(p, ec);
    return p;
}
fs::path userDir(const char* sub) { return env(L"USERPROFILE") / widen(sub); }
void log(const std::string& m) {
    static std::mutex mx;
    std::lock_guard<std::mutex> l(mx);
    fs::path p = dataDir() / L"NouseyTools.log";
    std::error_code ec;
    bool big = fs::exists(p, ec) && fs::file_size(p, ec) > 2000000;
    if (FILE* f = _wfopen(p.c_str(), big ? L"wb" : L"ab")) {
        time_t t = time(nullptr);
        char ts[32];
        strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S ", localtime(&t));
        fprintf(f, "%s%s\n", ts, m.c_str());
        fclose(f);
    }
}
bool exists(const std::string& p) { std::error_code ec; return !p.empty() && fs::exists(path(p), ec); }
bool moveFile(const fs::path& from, const fs::path& to, std::string* error) {
    DWORD e = 0;
    for (int i = 0; i < 60; i++) {
        if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) return true;
        e = GetLastError();
        Sleep(i < 10 ? 100 : 400);
    }
    if (CopyFileW(from.c_str(), to.c_str(), FALSE)) {
        DeleteFileW(from.c_str());
        return true;
    }
    e = GetLastError();
    std::string m = "Windows error " + std::to_string(e);
    log("move failed (" + m + "): " + str(from) + " -> " + str(to));
    if (error) *error = m;
    return false;
}
void openUrl(const char* url) { ShellExecuteW(nullptr, L"open", widen(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL); }
std::string uniquePath(const std::string& p) {
    fs::path full = path(p), dir = full.parent_path();
    std::wstring stem = full.stem().wstring(), ext = full.extension().wstring();
    std::error_code ec;
    fs::path c = full;
    for (int i = 1; fs::exists(c, ec); i++) c = dir / (stem + L" (" + std::to_wstring(i) + L")" + ext);
    return str(c);
}
std::string fmtSize(double n) {
    const char* u[] = {"B", "KB", "MB", "GB", "TB"};
    int i = 0;
    while (n >= 1024 && i < 4) n /= 1024, i++;
    char b[32];
    snprintf(b, sizeof b, i ? "%.1f %s" : "%.0f %s", n, u[i]);
    return b;
}
std::string fmtTime(double s) {
    if (s < 0) return "";
    long t = lround(s);
    char b[32];
    if (t >= 3600) snprintf(b, sizeof b, "%ld:%02ld:%02ld", t / 3600, t / 60 % 60, t % 60);
    else snprintf(b, sizeof b, "%ld:%02ld", t / 60, t % 60);
    return b;
}
double parseTime(const std::string& s) {
    if (s.empty()) return -1;
    double total = 0;
    size_t start = 0;
    for (int parts = 0; parts < 3; parts++) {
        size_t c = s.find(':', start);
        std::string x = s.substr(start, c == std::string::npos ? c : c - start);
        char* end = nullptr;
        double v = strtod(x.c_str(), &end);
        if (x.empty() || *end || v < 0) return -1;
        total = total * 60 + v;
        if (c == std::string::npos) return total;
        start = c + 1;
    }
    return -1;
}
static std::wstring quote(const std::wstring& a) {
    if (!a.empty() && a.find_first_of(L" \t\n\v\"") == std::wstring::npos) return a;
    std::wstring r = L"\"";
    for (size_t i = 0;; i++) {
        size_t bs = 0;
        while (i < a.size() && a[i] == L'\\') i++, bs++;
        if (i == a.size()) { r.append(bs * 2, L'\\'); break; }
        if (a[i] == L'"') r.append(bs * 2 + 1, L'\\');
        else r.append(bs, L'\\');
        r += a[i];
    }
    return r + L"\"";
}
int run(const std::vector<std::string>& args, const std::function<void(const std::string&)>& onLine,
        const bool volatile* cancel) {
    std::wstring cmd;
    for (auto& a : args) cmd += (cmd.empty() ? L"" : L" ") + quote(widen(a));
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE rd, wr;
    if (!CreatePipe(&rd, &wr, &sa, 1 << 16)) return -1;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ, &sa, OPEN_EXISTING, 0, nullptr);
    // Serialise process creation so parallel jobs do not inherit each other's pipe handles.
    static std::mutex spawn;
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nul;
    si.hStdOutput = si.hStdError = wr;
    PROCESS_INFORMATION pi{};
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{};
    li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li);
    BOOL ok;
    {
        std::lock_guard<std::mutex> l(spawn);
        ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
                            nullptr, nullptr, &si, &pi);
        CloseHandle(wr);
    }
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) {
        CloseHandle(rd);
        CloseHandle(job);
        return -1;
    }
    AssignProcessToJobObject(job, pi.hProcess);
    ResumeThread(pi.hThread);
    std::string buf;
    char chunk[4096];
    bool killed = false;
    auto drain = [&] {
        DWORD avail = 0;
        while (PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr) && avail) {
            DWORD got = 0;
            if (!ReadFile(rd, chunk, sizeof chunk, &got, nullptr) || !got) break;
            for (DWORD i = 0; i < got; i++) {
                if (chunk[i] == '\n' || chunk[i] == '\r') {
                    if (!buf.empty() && onLine) onLine(buf);
                    buf.clear();
                } else buf += chunk[i];
            }
        }
    };
    for (;;) {
        bool done = WaitForSingleObject(pi.hProcess, 40) == WAIT_OBJECT_0;
        drain();
        if (done) break;
        if (cancel && *cancel && !killed) TerminateJobObject(job, 1), killed = true;
    }
    if (!buf.empty() && onLine) onLine(buf);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(rd);
    CloseHandle(job);
    return (int)code;
}
static std::string itemPath(IShellItem* it) {
    PWSTR p = nullptr;
    std::string r;
    if (SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &p))) r = narrow(p), CoTaskMemFree(p);
    return r;
}
std::vector<std::string> openFiles(void* hwnd) {
    std::vector<std::string> out;
    IFileOpenDialog* d = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_IFileOpenDialog, (void**)&d))) return out;
    d->SetOptions(FOS_ALLOWMULTISELECT | FOS_FORCEFILESYSTEM);
    if (SUCCEEDED(d->Show((HWND)hwnd))) {
        IShellItemArray* a = nullptr;
        if (SUCCEEDED(d->GetResults(&a))) {
            DWORD n = 0;
            a->GetCount(&n);
            for (DWORD i = 0; i < n; i++) {
                IShellItem* it = nullptr;
                if (SUCCEEDED(a->GetItemAt(i, &it))) out.push_back(itemPath(it)), it->Release();
            }
            a->Release();
        }
    }
    d->Release();
    return out;
}
std::string pickFolder(void* hwnd, const std::string& start) {
    std::string r;
    IFileOpenDialog* d = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_IFileOpenDialog, (void**)&d))) return r;
    d->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    IShellItem* s = nullptr;
    if (!start.empty() && SUCCEEDED(SHCreateItemFromParsingName(widen(start).c_str(), nullptr, IID_IShellItem, (void**)&s)))
        d->SetFolder(s), s->Release();
    if (SUCCEEDED(d->Show((HWND)hwnd))) {
        IShellItem* it = nullptr;
        if (SUCCEEDED(d->GetResult(&it))) r = itemPath(it), it->Release();
    }
    d->Release();
    return r;
}
void reveal(const std::string& f) {
    if (!exists(f)) return;
    std::wstring a = L"/select,\"" + widen(f) + L"\"";
    ShellExecuteW(nullptr, L"open", L"explorer.exe", a.c_str(), nullptr, SW_SHOWNORMAL);
}
void openFolder(const std::string& d) {
    std::error_code ec;
    fs::create_directories(path(d), ec);
    if (fs::is_directory(path(d), ec)) ShellExecuteW(nullptr, L"open", widen(d).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
std::string clipboard() {
    std::string r;
    if (!OpenClipboard(nullptr)) return r;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
        if (auto* p = (const wchar_t*)GlobalLock(h)) r = narrow(p), GlobalUnlock(h);
    }
    CloseClipboard();
    return r;
}
}
