#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <d3d11.h>
#include <imgui.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_dx11.h>
#include <cstdio>
#include "core/app.h"
#include "ui/ui.h"
#include "converter/converter.h"
#include "downloader/downloader.h"

static ID3D11Device* dev;
static ID3D11DeviceContext* ctx;
static IDXGISwapChain* swap;
static ID3D11RenderTargetView* rtv;
static UINT newW, newH;
static float newDpi;

static void createTarget() {
    ID3D11Texture2D* b = nullptr;
    if (SUCCEEDED(swap->GetBuffer(0, IID_PPV_ARGS(&b)))) dev->CreateRenderTargetView(b, nullptr, &rtv), b->Release();
}
static void releaseTarget() { if (rtv) rtv->Release(), rtv = nullptr; }
static bool createDevice(HWND h) {
    DXGI_SWAP_CHAIN_DESC d{};
    d.BufferCount = 2;
    d.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d.OutputWindow = h;
    d.SampleDesc.Count = 1;
    d.Windowed = TRUE;
    d.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    const D3D_FEATURE_LEVEL lv[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    for (auto type : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP})
        if (SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr, type, nullptr, 0, lv, 2, D3D11_SDK_VERSION, &d, &swap, &dev, nullptr, &ctx))) {
            createTarget();
            return true;
        }
    return false;
}
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (ImGui_ImplWin32_WndProcHandler(h, m, wp, lp)) return 1;
    switch (m) {
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) newW = LOWORD(lp), newH = HIWORD(lp);
        return 0;
    case WM_GETMINMAXINFO: {
        float s = ImGui_ImplWin32_GetDpiScaleForHwnd(h);
        ((MINMAXINFO*)lp)->ptMinTrackSize = {(LONG)(960 * s), (LONG)(620 * s)};
        return 0;
    }
    case WM_DPICHANGED: {
        newDpi = LOWORD(wp) / 96.f;
        RECT* r = (RECT*)lp;
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_DROPFILES: {
        HDROP d = (HDROP)wp;
        UINT n = DragQueryFileW(d, 0xFFFFFFFF, nullptr, 0);
        std::vector<std::string> files;
        for (UINT i = 0; i < n; i++) {
            std::wstring s(DragQueryFileW(d, i, nullptr, 0) + 1, 0);
            s.resize(DragQueryFileW(d, i, s.data(), (UINT)s.size()));
            files.push_back(util::narrow(s));
        }
        DragFinish(d);
        ui::drop(files);
        return 0;
    }
    case WM_CLOSE:
        if (g_jobs.active() && MessageBoxW(h, L"Jobs are still running. Cancel them and quit?", L"NouseyTools",
                                            MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
            return 0;
        DestroyWindow(h);
        return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}
static int finish() {
    while (g_jobs.active()) Sleep(100);
    int rc;
    {
        std::lock_guard<std::mutex> l(g_jobs.mx);
        auto& j = *g_jobs.list.back();
        rc = j.state == State::Done ? 0 : 1;
        printf("%s | %s\n", j.status.c_str(), j.output.c_str());
    }
    g_jobs.stop();
    return rc;
}
// First start: keep a private copy of FFmpeg and fetch yt-dlp / Deno if they are missing.
static void firstRunSetup() {
    std::string ff = conv::ffmpegPath();
    std::string desktop = util::str(util::userDir("Desktop"));
    if (g_settings.ffmpeg.empty() && (ff.rfind(desktop + "\\Downloaderrr", 0) == 0 || ff.rfind(desktop + "\\files", 0) == 0)) {
        g_jobs.add(Kind::Download, "Set up FFmpeg", "Copying your existing FFmpeg", [ff](Job& j) {
            fs::path bin = util::dataDir() / L"bin", part = bin / L"ffmpeg.part", dst = bin / L"ffmpeg.exe";
            std::error_code ec;
            fs::create_directories(bin, ec);
            auto want = fs::file_size(util::path(ff), ec);
            // a complete copy may be left over from an earlier start
            if (!fs::exists(part, ec) || fs::file_size(part, ec) != want) {
                g_jobs.set(j, -1, "Copying");
                fs::copy_file(util::path(ff), part, fs::copy_options::overwrite_existing, ec);
            }
            if (!j.cancel) g_jobs.set(j, -1, "Waiting for Windows to release the file");
            if (!ec && util::moveFile(part, dst)) g_jobs.set(j, 1, "FFmpeg is ready");
            else g_jobs.set(j, 1, "Using your existing FFmpeg"); // not fatal: the original keeps working
        });
    }
    if (dl::ytdlpPath().empty() || dl::denoPath().empty() || conv::ffmpegPath().empty()) dl::updateComponents();
}
// NouseyTools.exe --convert <input> <format> <outdir> [op] : headless mode used for testing and scripting
static int cli(int argc, wchar_t** argv) {
    conv::Options o;
    std::string in = util::narrow(argv[2]);
    o.format = util::narrow(argv[3]);
    o.outDir = util::narrow(argv[4]);
    if (argc > 5) o.op = (conv::Op)_wtoi(argv[5]);
    if (argc > 6) o.height = _wtoi(argv[6]);
    if (argc > 7) o.targetMB = _wtof(argv[7]);
    g_jobs.start();
    conv::start(in, o);
    return finish();
}
// NouseyTools.exe --download <url> <dir> [0 video | 1 mp3 | 2 image]
static int cliDownload(int argc, wchar_t** argv) {
    g_jobs.start();
    dl::start({util::narrow(argv[2]), argc > 4 ? (dl::Mode)_wtoi(argv[4]) : dl::Video, 0, util::narrow(argv[3])});
    return finish();
}
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    g_settings.load();
    g_jobs.maxDownloads = g_settings.parallelDownloads;
    g_jobs.maxConversions = g_settings.parallelConversions;
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argc >= 5 && std::wstring(argv[1]) == L"--convert") return cli(argc, argv);
    if (argc >= 4 && std::wstring(argv[1]) == L"--download") return cliDownload(argc, argv);

    HANDLE once = CreateMutexW(nullptr, TRUE, L"NouseyTools.single");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND h = FindWindowW(L"NouseyTools", nullptr)) ShowWindow(h, SW_RESTORE), SetForegroundWindow(h);
        return 0;
    }
    ImGui_ImplWin32_EnableDpiAwareness();
    float dpi = ImGui_ImplWin32_GetDpiScaleForMonitor(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY));
    WNDCLASSEXW wc{sizeof wc, CS_CLASSDC, proc, 0, 0, inst, LoadIconW(inst, MAKEINTRESOURCEW(1)), LoadCursor(nullptr, IDC_ARROW),
                   nullptr, nullptr, L"NouseyTools", nullptr};
    RegisterClassExW(&wc);
    RECT work;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int ww = (int)(1200 * dpi), wh = (int)(800 * dpi);
    if (ww > work.right - work.left) ww = work.right - work.left;
    if (wh > work.bottom - work.top) wh = work.bottom - work.top;
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"NouseyTools  \u00b7  by DevNousey", WS_OVERLAPPEDWINDOW, work.left + (work.right - work.left - ww) / 2,
                              work.top + (work.bottom - work.top - wh) / 2, ww, wh, nullptr, nullptr, inst, nullptr);
    if (!createDevice(hwnd)) {
        MessageBoxW(hwnd, L"DirectX 11 could not be initialised.", L"NouseyTools", MB_ICONERROR);
        return 1;
    }
    // dark title bar (Windows 10 20H1+ / 11)
    if (HMODULE m = LoadLibraryW(L"dwmapi.dll")) {
        using Fn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
        if (auto f = (Fn)(void*)GetProcAddress(m, "DwmSetWindowAttribute")) {
            BOOL on = TRUE;
            COLORREF cap = RGB(24, 17, 13);
            f(hwnd, 20, &on, sizeof on);
            f(hwnd, 35, &cap, sizeof cap);
        }
    }
    DragAcceptFiles(hwnd, TRUE);
    ShowWindow(hwnd, show);
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ui::loadFonts(dpi);
    ui::applyTheme(dpi);
    ui::createTextures(dev);
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(dev, ctx);
    if (argc >= 3 && std::wstring(argv[1]) == L"--page") ui::setPage(_wtoi(argv[2]));
    g_jobs.start();
    if (argc < 3) firstRunSetup();
    for (bool done = false; !done;) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) done = true;
        }
        if (done) break;
        if (IsIconic(hwnd)) { Sleep(60); continue; }
        if (newW) {
            releaseTarget();
            swap->ResizeBuffers(0, newW, newH, DXGI_FORMAT_UNKNOWN, 0);
            newW = 0;
            createTarget();
        }
        if (newDpi > 0) {
            dpi = newDpi, newDpi = 0;
            ImGui_ImplDX11_InvalidateDeviceObjects();
            ImGui::GetIO().Fonts->Clear();
            ui::loadFonts(dpi);
            ui::applyTheme(dpi);
        }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        ui::draw(hwnd);
        ImGui::Render();
        const float clear[4] = {0.114f, 0.082f, 0.062f, 1};
        ctx->OMSetRenderTargets(1, &rtv, nullptr);
        ctx->ClearRenderTargetView(rtv, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        HRESULT hr = swap->Present(1, 0);
        if (hr == DXGI_STATUS_OCCLUDED) Sleep(50);
        if (GetForegroundWindow() != hwnd) Sleep(30); // save power in the background
    }
    g_jobs.stop();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    releaseTarget();
    swap->Release();
    ctx->Release();
    dev->Release();
    CloseHandle(once);
    CoUninitialize();
    return 0;
}
