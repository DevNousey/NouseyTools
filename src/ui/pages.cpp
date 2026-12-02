#include "ui.h"
#include "widgets.h"
#include "../downloader/downloader.h"
#include "../converter/converter.h"
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>
#include <windows.h>
#include <d3d11.h>
#include <set>
#include <algorithm>
#include <cmath>
using w::S;
using w::col;
namespace ui {
Fonts fonts;
static int page = 0;
static void* window = nullptr;
static const ImU32 MUTED = IM_COL32(176, 156, 139, 255), TXT = IM_COL32(246, 238, 228, 255),
                   GOOD = IM_COL32(150, 205, 140, 255), BAD = IM_COL32(242, 122, 106, 255);
static const char* TIKTOK = "https://www.tiktok.com/@nousey.vfx";
static const char* GITHUB = "https://github.com/DevNousey";
static ImTextureID logoTex = 0;
static float logoAspect = 2.6f;

static ImTextureID makeTexture(ID3D11Device* dev, int w, int h, const void* px) {
    D3D11_TEXTURE2D_DESC d{};
    d.Width = w, d.Height = h, d.ArraySize = 1;
    d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    d.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS; // smooth logo at small sizes
    ID3D11Texture2D* t = nullptr;
    if (FAILED(dev->CreateTexture2D(&d, nullptr, &t))) return 0;
    ID3D11DeviceContext* c = nullptr;
    dev->GetImmediateContext(&c);
    c->UpdateSubresource(t, 0, nullptr, px, w * 4, 0);
    ID3D11ShaderResourceView* v = nullptr;
    if (SUCCEEDED(dev->CreateShaderResourceView(t, nullptr, &v))) c->GenerateMips(v);
    c->Release();
    t->Release();
    return (ImTextureID)v;
}
void createTextures(ID3D11Device* dev) {
    std::vector<unsigned> g(128 * 128);
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            float dx = (x - 63.5f) / 63.5f, dy = (y - 63.5f) / 63.5f, r = std::sqrt(dx * dx + dy * dy);
            float a = r >= 1 ? 0 : (std::exp(-r * r * 4.f) - std::exp(-4.f)) / (1 - std::exp(-4.f));
            g[y * 128 + x] = 0x00FFFFFF | ((unsigned)(a * 255) << 24);
        }
    w::glowTex = makeTexture(dev, 128, 128, g.data());
    if (HRSRC r = FindResourceW(nullptr, L"LOGO", (LPCWSTR)RT_RCDATA)) {
        const unsigned* p = (const unsigned*)LockResource(LoadResource(nullptr, r));
        if (p && SizeofResource(nullptr, r) >= 8 + (size_t)p[0] * p[1] * 4) {
            logoTex = makeTexture(dev, p[0], p[1], p + 2);
            logoAspect = (float)p[0] / p[1];
        }
    }
}
// The NOUSEY wordmark centred at c, with a breathing glow.
static void logo(ImDrawList* d, ImVec2 c, float width, float alpha = 1) {
    float t = g_settings.animations ? (float)ImGui::GetTime() : 0, h = width / logoAspect;
    float pulse = .5f + .5f * std::sin(t * 1.6f);
    w::glow(d, c, width * .75f, h * 1.25f, col(255, 232, 214, (int)((26 + 24 * pulse) * alpha)));
    if (!logoTex) return;
    ImVec2 a = {c.x - width / 2, c.y - h / 2}, b = {c.x + width / 2, c.y + h / 2};
    d->AddImage(logoTex, a, b, {0, 0}, {1, 1}, col(255, 248, 240, (int)(255 * alpha)));
    float s = std::fmod(t * .28f, 2.2f); // a glint travelling over the letters
    if (s < 1) {
        float x = a.x + width * s, wd = width * .06f;
        d->PushClipRect({x - wd, a.y}, {x + wd, b.y}, true);
        for (float o : {-1.5f, 1.5f})
            d->AddImage(logoTex, {a.x + o * S, a.y}, {b.x + o * S, b.y}, {0, 0}, {1, 1}, col(255, 255, 255, (int)(190 * alpha * std::sin(s * 3.14159f))));
        d->PopClipRect();
    }
}
static const char* NAMES[] = {"Dashboard", "Downloader", "Converter", "Compressor", "Image Tools", "Audio Tools", "History", "Settings"};

void setPage(int p) { page = std::clamp(p, 0, 7); }

void loadFonts(float scale) {
    ImGuiIO& io = ImGui::GetIO();
    static const ImWchar ranges[] = {0x20, 0x24F, 0x370, 0x3FF, 0x400, 0x52F, 0x2000, 0x206F, 0x20A0, 0x20CF, 0x2100, 0x22FF, 0x29F8, 0x29F9, 0xFF00, 0xFF5E, 0};
    auto load = [&](const char* file, float size) {
        std::string p = util::str(util::path("C:\\Windows\\Fonts") / file);
        ImFont* f = nullptr;
        if (util::exists(p)) f = io.Fonts->AddFontFromFileTTF(p.c_str(), size * scale, nullptr, ranges);
        if (!f) {
            ImFontConfig c;
            c.SizePixels = std::floor(size * scale);
            f = io.Fonts->AddFontDefault(&c);
        } else if (util::exists("C:\\Windows\\Fonts\\seguisym.ttf")) {
            ImFontConfig c;
            c.MergeMode = true;
            io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\seguisym.ttf", size * scale, &c, ranges);
        }
        return f;
    };
    fonts.body = load("segoeui.ttf", 17);
    fonts.small = load("segoeui.ttf", 14.5f);
    fonts.bold = load("seguisb.ttf", 18);
    fonts.title = load(util::exists("C:\\Windows\\Fonts\\georgia.ttf") ? "georgia.ttf" : "seguisb.ttf", 32);
    fonts.hero = load(util::exists("C:\\Windows\\Fonts\\georgia.ttf") ? "georgia.ttf" : "seguisb.ttf", 40);
}
void applyTheme(float scale) {
    S = scale;
    ImGuiStyle& s = ImGui::GetStyle();
    s = ImGuiStyle();
    s.WindowRounding = 0;
    s.ChildRounding = 16;
    s.FrameRounding = s.PopupRounding = s.GrabRounding = 8;
    s.ScrollbarRounding = 8;
    s.ScrollbarSize = 10;
    s.FramePadding = {12, 8};
    s.ItemSpacing = {10, 10};
    s.WindowBorderSize = 0;
    s.FrameBorderSize = 1;
    s.PopupBorderSize = 1;
    s.ScaleAllSizes(scale);
    auto c = [&](ImGuiCol i, ImU32 v) { s.Colors[i] = ImGui::ColorConvertU32ToFloat4(v); };
    c(ImGuiCol_Text, TXT);
    c(ImGuiCol_TextDisabled, MUTED);
    c(ImGuiCol_WindowBg, col(29, 21, 16));
    c(ImGuiCol_PopupBg, col(46, 34, 27, 250));
    c(ImGuiCol_Border, col(104, 82, 65, 130));
    c(ImGuiCol_FrameBg, col(25, 17, 13, 225));
    c(ImGuiCol_FrameBgHovered, col(44, 31, 23));
    c(ImGuiCol_FrameBgActive, col(52, 37, 28));
    c(ImGuiCol_Button, col(66, 51, 41));
    c(ImGuiCol_ButtonHovered, col(94, 73, 58));
    c(ImGuiCol_ButtonActive, col(112, 88, 70));
    c(ImGuiCol_Header, w::accent(.35f));
    c(ImGuiCol_HeaderHovered, w::accent(.25f));
    c(ImGuiCol_HeaderActive, w::accent(.45f));
    c(ImGuiCol_SliderGrab, w::accent());
    c(ImGuiCol_SliderGrabActive, w::accent());
    c(ImGuiCol_CheckMark, w::accent());
    c(ImGuiCol_TextSelectedBg, w::accent(.4f));
    c(ImGuiCol_ScrollbarBg, col(0, 0, 0, 0));
    c(ImGuiCol_ScrollbarGrab, col(98, 76, 60, 190));
    c(ImGuiCol_ModalWindowDimBg, col(10, 6, 4, 170));
    c(ImGuiCol_Separator, col(122, 96, 76, 90));
}

static void label(const char* s) { w::text(s, MUTED, fonts.small); }
static void heading(const char* s) { w::text(s, TXT, fonts.bold); }

static void folderRow(const char* id, std::string& dir) {
    ImGui::PushID(id);
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 200 * S);
    ImGui::InputText("##dir", &dir);
    if (ImGui::IsItemDeactivatedAfterEdit()) g_settings.save();
    ImGui::SameLine();
    if (w::button("Browse", false, {90 * S, 0})) {
        std::string p = util::pickFolder(window, dir);
        if (!p.empty()) dir = p, g_settings.save();
    }
    ImGui::SameLine();
    if (w::button("Open", false, {90 * S, 0})) util::openFolder(dir);
    ImGui::PopID();
}

// ------------------------------------------------------------ job cards
static void jobCard(const JobPtr& j) {
    State st;
    float pr;
    std::string title, detail, status, output;
    Kind kind;
    {
        std::lock_guard<std::mutex> l(g_jobs.mx);
        st = j->state, pr = j->progress, title = j->title, detail = j->detail, status = j->status, output = j->output, kind = j->kind;
    }
    ImGui::PushID(j->id);
    w::beginCard("job");
    float bw = !output.empty() ? 110 * S : 90 * S;
    float tw = ImGui::GetContentRegionAvail().x - bw - 16 * S;
    ImGui::BeginGroup();
    w::text(w::ellipsize(title, tw), TXT);
    w::text(w::ellipsize(detail, tw), MUTED, fonts.small);
    ImGui::EndGroup();
    ImGui::SameLine(ImGui::GetWindowWidth() - bw - 16 * S);
    if (st == State::Running || st == State::Queued) {
        if (w::button("Cancel", false, {bw, 0})) g_jobs.cancel(j);
    } else if (!output.empty()) {
        if (w::button("Show file", false, {bw, 0})) util::reveal(output);
    } else ImGui::Dummy({bw, 34 * S});
    ImU32 c = st == State::Done ? GOOD : st == State::Error ? BAD : st == State::Cancelled ? col(120, 120, 130) : w::accent();
    w::progress(st == State::Done || st == State::Error ? 1.f : st == State::Running ? pr : 0.f, c);
    if (st == State::Running && pr >= 0) status = std::to_string((int)(pr * 100)) + "%  \xC2\xB7  " + status;
    if (st == State::Done) { // check mark that draws itself
        float t = w::anim(ImGui::GetID("check"), true, 6);
        float* seen = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID("checkT"), 0);
        *seen = g_settings.animations ? std::min(1.f, *seen + ImGui::GetIO().DeltaTime * 3) : 1;
        t = w::ease(*seen);
        ImVec2 q = ImGui::GetCursorScreenPos();
        float u = ImGui::GetFontSize() * .5f, y = q.y + u;
        ImDrawList* dd = ImGui::GetWindowDrawList();
        ImVec2 a = {q.x + 2 * S, y}, m = {q.x + 2 * S + u * .45f, y + u * .4f}, b = {q.x + 2 * S + u * 1.3f, y - u * .45f};
        float t1 = std::min(1.f, t * 2), t2 = std::max(0.f, t * 2 - 1);
        dd->AddLine(a, {a.x + (m.x - a.x) * t1, a.y + (m.y - a.y) * t1}, GOOD, 2.2f * S);
        if (t2 > 0) dd->AddLine(m, {m.x + (b.x - m.x) * t2, m.y + (b.y - m.y) * t2}, GOOD, 2.2f * S);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + u * 2);
    }
    w::text(status, st == State::Error ? BAD : MUTED, fonts.small);
    w::endCard();
    ImGui::PopID();
}
static void jobList(Kind kind, const char* title) {
    std::vector<JobPtr> v;
    {
        std::lock_guard<std::mutex> l(g_jobs.mx);
        for (auto it = g_jobs.list.rbegin(); it != g_jobs.list.rend(); ++it)
            if ((*it)->kind == kind) v.push_back(*it);
    }
    if (v.empty()) return;
    ImGui::Dummy({0, 4 * S});
    heading(title);
    ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - 120 * S);
    if (w::button("Clear finished", false, {120 * S, 28 * S})) g_jobs.clearFinished(kind);
    for (auto& j : v) jobCard(j);
}

// ------------------------------------------------------------ downloader
static std::string urls;
static int dlMode = 0, dlQuality = 0;
static void downloader() {
    w::beginCard("input");
    heading("Paste links");
    label("YouTube, TikTok or Instagram. One link per line for batch downloads.");
    ImGui::InputTextMultiline("##urls", &urls, {-1, 86 * S});
    std::vector<std::string> list;
    int bad = 0;
    for (size_t p = 0; p < urls.size();) {
        size_t a = urls.find_first_not_of(" \t\r\n", p);
        if (a == std::string::npos) break;
        size_t b = urls.find_first_of(" \t\r\n", a);
        std::string u = urls.substr(a, b == std::string::npos ? b : b - a);
        if (dl::validUrl(u)) list.push_back(u);
        else bad++;
        p = b == std::string::npos ? urls.size() : b;
    }
    if (w::button("Paste from clipboard")) {
        std::string c = util::clipboard();
        if (!c.empty()) urls += (urls.empty() || urls.back() == '\n' ? "" : "\n") + c;
    }
    ImGui::SameLine();
    dl::Info info = dl::info();
    if (w::button(info.loading ? "Analyzing..." : "Analyze", false, {120 * S, 0}, !list.empty() && !info.loading))
        dl::fetchInfo(list[0]), dlQuality = 0;
    ImGui::SameLine();
    if (w::button("Clear", false, {0, 0}, !urls.empty())) urls.clear();
    if (!list.empty()) {
        std::string d = list.size() == 1 ? "Detected: " + dl::detectSite(list[0]) : std::to_string(list.size()) + " links detected";
        if (bad) d += "  \xC2\xB7  " + std::to_string(bad) + " invalid entries ignored";
        label(d.c_str());
    } else if (bad) w::text("That does not look like a link.", BAD, fonts.small);
    bool matches = !list.empty() && info.url == list[0];
    if (matches && info.ok) {
        ImGui::Separator();
        w::text(info.title, TXT, fonts.bold);
        std::string d = info.site + (info.uploader.empty() ? "" : "  \xC2\xB7  " + info.uploader);
        if (info.duration > 0) d += "  \xC2\xB7  " + util::fmtTime(info.duration);
        d += info.heights.empty() ? "  \xC2\xB7  no video resolution reported" : "  \xC2\xB7  up to " + std::to_string(info.heights[0]) + "p";
        label(d.c_str());
    } else if (matches && !info.error.empty()) w::text(info.error, BAD, fonts.small);
    w::endCard();

    w::beginCard("opts");
    label("Type");
    w::segmented("mode", {"Video", "Audio (MP3)", "Cover image"}, dlMode);
    std::vector<int> heights = {0};
    if (matches && info.ok && !info.heights.empty()) heights.insert(heights.end(), info.heights.begin(), info.heights.end());
    else heights = {0, 2160, 1440, 1080, 720, 480, 360};
    if (dlMode == 0) {
        label("Maximum resolution");
        std::vector<std::string> names;
        for (int h : heights) names.push_back(h ? std::to_string(h) + "p" : "Best");
        std::vector<const char*> c;
        for (auto& n : names) c.push_back(n.c_str());
        if (dlQuality >= (int)c.size()) dlQuality = 0;
        w::segmented("res", c, dlQuality);
    }
    label("Save to");
    folderRow("dl", g_settings.downloadDir);
    bool ready = !dl::ytdlpPath().empty();
    if (!ready) {
        w::text("yt-dlp is not installed yet.", BAD, fonts.small);
        if (w::button("Install components", true)) dl::updateComponents();
    }
    std::string b = list.size() > 1 ? "Download " + std::to_string(list.size()) + " items###go" : "Download###go";
    if (w::button(b.c_str(), true, {ImGui::GetContentRegionAvail().x, 42 * S}, ready && !list.empty())) {
        for (auto& u : list)
            dl::start({u, (dl::Mode)dlMode, dlMode == 0 && dlQuality < (int)heights.size() ? heights[dlQuality] : 0, g_settings.downloadDir});
        urls.clear();
    }
    w::endCard();
    jobList(Kind::Download, "Download queue");
}

// ------------------------------------------------------------ file based tools
struct Panel {
    std::vector<std::string> files;
    conv::Options o;
    int fmt = 0, size = 0, mode = 0, fps = 0;
    std::string from, to, vbr, abr, width, note;
    float target = 25;
};
static Panel panels[4]; // converter, compressor, image, audio

static bool accepts(int pg, conv::Type t) {
    using conv::Type;
    if (t == Type::Unknown) return false;
    if (pg == 3) return t == Type::Video;
    if (pg == 4) return t == Type::Image || t == Type::Video;
    if (pg == 5) return t == Type::Video || t == Type::Audio;
    return true;
}
static void addFiles(int pg, const std::vector<std::string>& in) {
    Panel& p = panels[pg - 2];
    int skipped = 0;
    std::vector<std::string> all;
    std::error_code ec;
    for (auto& f : in) {
        if (fs::is_directory(util::path(f), ec)) {
            for (auto& e : fs::directory_iterator(util::path(f), ec))
                if (e.is_regular_file(ec)) all.push_back(util::str(e.path()));
        } else all.push_back(f);
    }
    for (auto& f : all) {
        if (!accepts(pg, conv::typeOf(f))) skipped++;
        else if (std::find(p.files.begin(), p.files.end(), f) == p.files.end()) p.files.push_back(f);
    }
    p.note = skipped ? std::to_string(skipped) + " file(s) skipped: not supported on this page." : "";
}
void drop(const std::vector<std::string>& f) {
    if (page == 1) return;
    if (page < 2 || page > 5) page = 2;
    addFiles(page, f);
}
static void dropZone(int pg) {
    Panel& p = panels[pg - 2];
    w::beginCard("files");
    ImVec2 a = ImGui::GetCursorScreenPos(), sz(ImGui::GetContentRegionAvail().x, 92 * S);
    bool click = ImGui::InvisibleButton("zone", sz);
    float h = w::anim(ImGui::GetItemID(), ImGui::IsItemHovered());
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(a, {a.x + sz.x, a.y + sz.y}, w::accent(.05f + .08f * h), 12 * S);
    float now = g_settings.animations ? (float)ImGui::GetTime() : 0;
    w::glow(d, {a.x + sz.x / 2, a.y + sz.y / 2}, sz.x * (.28f + .12f * h), sz.y * .9f, w::accent(.08f + .14f * h + .03f * std::sin(now * 2)));
    // marching dashed border
    float per = 2 * (sz.x + sz.y), dash = 12 * S, gap = 8 * S, off = std::fmod(now * (14 + 46 * h) * S, dash + gap);
    auto at = [&](float s) {
        if (s < sz.x) return ImVec2(a.x + s, a.y);
        s -= sz.x;
        if (s < sz.y) return ImVec2(a.x + sz.x, a.y + s);
        s -= sz.y;
        if (s < sz.x) return ImVec2(a.x + sz.x - s, a.y + sz.y);
        return ImVec2(a.x, a.y + sz.y - (s - sz.x));
    };
    for (float s = off - dash - gap; s < per; s += dash + gap) {
        float from = std::max(0.f, s), to = std::min(per, s + dash);
        for (float corner : {sz.x, sz.x + sz.y, 2 * sz.x + sz.y})
            if (from < corner && to > corner) d->AddLine(at(from), at(corner), w::accent(.4f + .55f * h), 1.5f * S), from = corner;
        if (to > from) d->AddLine(at(from), at(to - .01f), w::accent(.4f + .55f * h), 1.5f * S);
    }
    const char* t1 = "Drop files or folders here";
    const char* t2 = "or click to browse";
    ImVec2 s1 = ImGui::CalcTextSize(t1), s2 = ImGui::CalcTextSize(t2);
    d->AddText({a.x + (sz.x - s1.x) / 2, a.y + 24 * S}, TXT, t1);
    d->AddText({a.x + (sz.x - s2.x) / 2, a.y + 50 * S}, MUTED, t2);
    if (click) addFiles(pg, util::openFiles(window));
    if (!p.note.empty()) w::text(p.note, BAD, fonts.small);
    for (int i = 0; i < (int)p.files.size(); i++) {
        ImGui::PushID(i);
        bool rm = w::button("Remove", false, {84 * S, 26 * S});
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(w::ellipsize(util::str(util::path(p.files[i]).filename()), ImGui::GetContentRegionAvail().x).c_str());
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", p.files[i].c_str());
        ImGui::PopID();
        if (rm) p.files.erase(p.files.begin() + i--);
    }
    if (p.files.size() > 1 && w::button("Remove all")) p.files.clear();
    w::endCard();
}
static void field(const char* name, std::string& v, const char* hint, float wd = 120) {
    ImGui::GetCurrentWindow()->DC.CurrLineTextBaseOffset = 0; // keep side-by-side fields level
    ImGui::BeginGroup();
    label(name);
    ImGui::SetNextItemWidth(wd * S);
    ImGui::PushID(name);
    ImGui::InputTextWithHint("##f", hint, &v);
    ImGui::PopID();
    ImGui::EndGroup();
}
static void runPanel(int pg, conv::Options o, const char* verb) {
    Panel& p = panels[pg - 2];
    label("Output folder (originals are never overwritten)");
    folderRow("out", g_settings.outputDir);
    bool ff = !conv::ffmpegPath().empty();
    if (!ff) {
        w::text("FFmpeg is not installed yet. The setup downloads it once (about 200 MB).", BAD, fonts.small);
        if (w::button("Install components", true)) dl::updateComponents();
    }
    std::string err;
    if (!p.from.empty() && util::parseTime(p.from) < 0) err = "Start time must look like 12.5, 1:30 or 1:02:03.";
    if (!p.to.empty() && util::parseTime(p.to) < 0) err = "End time must look like 12.5, 1:30 or 1:02:03.";
    if (!err.empty()) w::text(err, BAD, fonts.small);
    std::string b = std::string(verb) + (p.files.size() > 1 ? " " + std::to_string(p.files.size()) + " files" : "") + "###go";
    if (w::button(b.c_str(), true, {ImGui::GetContentRegionAvail().x, 42 * S}, ff && err.empty() && !p.files.empty())) {
        o.outDir = g_settings.outputDir;
        for (auto& f : p.files) conv::start(f, o);
        p.files.clear();
    }
}
static const std::vector<const char*> VF = {"mp4", "mkv", "mov", "avi", "webm", "wmv", "gif"};
static const std::vector<const char*> AF = {"mp3", "wav", "flac", "aac", "ogg", "m4a"};
static const std::vector<const char*> IF = {"png", "jpg", "webp", "bmp", "tiff", "ico"};
static const std::vector<const char*> QUALITY = {"Best", "High", "Balanced", "Small"};

static void converter() {
    Panel& p = panels[0];
    dropZone(2);
    w::beginCard("opts");
    label("Category");
    if (w::segmented("cat", {"Video", "Audio", "Image"}, p.mode)) p.fmt = 0;
    const auto& F = p.mode == 0 ? VF : p.mode == 1 ? AF : IF;
    label("Format");
    p.fmt = std::min(p.fmt, (int)F.size() - 1);
    w::segmented("fmt", F, p.fmt);
    label("Quality");
    w::segmented("q", QUALITY, p.o.quality);
    if (p.mode == 0) {
        label("Resolution");
        w::segmented("size", {"Keep", "2160p", "1440p", "1080p", "720p", "480p"}, p.size);
        label("Frame rate");
        w::segmented("fps", {"Keep", "24", "30", "60"}, p.fps);
        field("Video bitrate (kbit/s)", p.vbr, "auto", 170);
        ImGui::SameLine();
        field("Audio bitrate (kbit/s)", p.abr, "auto", 170);
        if (p.o.quality == 0) label("Best keeps the original streams when the target format allows it and nothing else changes.");
    } else if (p.mode == 1) field("Bitrate (kbit/s)", p.abr, "auto", 170);
    else field("Width in pixels", p.width, "keep", 150);
    if (p.mode != 2) {
        field("Trim start", p.from, "0:00");
        ImGui::SameLine();
        field("Trim end", p.to, "end");
    }
    conv::Options o;
    o.format = F[p.fmt];
    o.quality = p.o.quality;
    auto num = [](const std::string& s, int hi) { return std::clamp(atoi(s.c_str()), 0, hi); };
    if (p.mode == 0) {
        const int hs[] = {0, 2160, 1440, 1080, 720, 480}, fr[] = {0, 24, 30, 60};
        o.height = hs[p.size], o.fps = fr[p.fps], o.vbitrate = num(p.vbr, 500000);
    }
    if (p.mode != 2) o.abitrate = num(p.abr, 640), o.from = util::parseTime(p.from), o.to = util::parseTime(p.to);
    else o.width = num(p.width, 16000);
    runPanel(2, o, "Convert");
    w::endCard();
    jobList(Kind::Convert, "Conversions");
}
static void compressor() {
    Panel& p = panels[1];
    dropZone(3);
    w::beginCard("opts");
    label("Method");
    w::segmented("m", {"By quality", "Target file size"}, p.mode);
    conv::Options o;
    o.op = conv::Op::Compress, o.format = "mp4";
    if (p.mode == 0) {
        label("Compression");
        w::segmented("c", {"Light", "Medium", "Strong"}, p.fmt);
        o.quality = 1 + std::min(p.fmt, 2);
    } else {
        label("Target size per file (MB)");
        ImGui::SetNextItemWidth(200 * S);
        ImGui::InputFloat("##mb", &p.target, 1, 10, "%.0f");
        p.target = std::clamp(p.target, 1.f, 100000.f);
        o.targetMB = p.target, o.quality = 2;
        label("The size is approximate. Very small targets on long videos may not be reachable.");
    }
    label("Resolution");
    w::segmented("size", {"Keep", "1080p", "720p", "480p"}, p.size);
    const int hs[] = {0, 1080, 720, 480};
    o.height = hs[std::min(p.size, 3)];
    runPanel(3, o, "Compress");
    w::endCard();
    jobList(Kind::Convert, "Jobs");
}
static void imageTools() {
    Panel& p = panels[2];
    dropZone(4);
    w::beginCard("opts");
    label("Tool");
    if (w::segmented("t", {"Resize / convert", "Thumbnail from video"}, p.mode)) p.fmt = 0;
    conv::Options o;
    if (p.mode == 0) {
        label("Format");
        w::segmented("f", IF, p.fmt);
        label("Quality (JPG and WEBP)");
        w::segmented("q", QUALITY, p.o.quality);
        field("Width in pixels (height follows)", p.width, "keep", 240);
        o.format = IF[std::min(p.fmt, 5)], o.quality = p.o.quality, o.width = std::clamp(atoi(p.width.c_str()), 0, 16000);
    } else {
        label("Format");
        w::segmented("f", {"jpg", "png"}, p.fmt);
        field("Time in video", p.from, "10% in", 150);
        o.op = conv::Op::Thumbnail, o.format = p.fmt == 1 ? "png" : "jpg", o.from = util::parseTime(p.from);
    }
    runPanel(4, o, p.mode ? "Extract" : "Process");
    w::endCard();
    jobList(Kind::Convert, "Jobs");
}
static void audioTools() {
    Panel& p = panels[3];
    dropZone(5);
    w::beginCard("opts");
    label("Tool");
    w::segmented("t", {"Extract / convert audio", "Normalize loudness"}, p.mode);
    label("Format");
    w::segmented("f", AF, p.fmt);
    label("Quality");
    w::segmented("q", QUALITY, p.o.quality);
    field("Trim start", p.from, "0:00");
    ImGui::SameLine();
    field("Trim end", p.to, "end");
    conv::Options o;
    o.format = AF[p.fmt], o.quality = p.o.quality, o.from = util::parseTime(p.from), o.to = util::parseTime(p.to);
    if (p.mode == 1) o.op = conv::Op::Normalize;
    runPanel(5, o, p.mode ? "Normalize" : "Extract");
    w::endCard();
    jobList(Kind::Convert, "Jobs");
}

// ------------------------------------------------------------ dashboard / history / settings
static void historyRows(int limit, const std::string& filter, const char* type, bool removable) {
    std::vector<HistoryEntry> h;
    {
        std::lock_guard<std::mutex> l(g_jobs.mx);
        h = g_jobs.history;
    }
    int shown = 0;
    auto low = [](std::string s) {
        for (auto& c : s) c = (char)tolower((unsigned char)c);
        return s;
    };
    for (int i = 0; i < (int)h.size() && shown < limit; i++) {
        auto& e = h[i];
        if (type && e.type != type) continue;
        if (!filter.empty() && low(e.title + e.source).find(low(filter)) == std::string::npos) continue;
        shown++;
        ImGui::PushID(i);
        w::beginCard("h");
        bool there = util::exists(e.path);
        float bw = removable ? 200 * S : 100 * S;
        float tw = ImGui::GetContentRegionAvail().x - bw - 16 * S;
        ImGui::BeginGroup();
        w::text(w::ellipsize(e.title, tw), there ? TXT : MUTED);
        w::text(w::ellipsize(e.type + "  \xC2\xB7  " + e.date + "  \xC2\xB7  " + util::fmtSize(e.size) + (there ? "" : "  \xC2\xB7  file moved or deleted"), tw),
                MUTED, fonts.small);
        ImGui::EndGroup();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s\n%s", e.path.c_str(), e.source.c_str());
        ImGui::SameLine(ImGui::GetWindowWidth() - bw - 16 * S);
        if (w::button("Show file", false, {100 * S, 0}, there)) util::reveal(e.path);
        bool rm = false;
        if (removable) {
            ImGui::SameLine(0, 8 * S);
            rm = w::button("Remove", false, {92 * S, 0});
        }
        w::endCard();
        ImGui::PopID();
        if (rm) { g_jobs.removeHistory(i); break; }
    }
    if (!shown) label("Nothing here yet.");
}
static void dashboard() {
    int downloads = 0, conversions = 0;
    double bytes = 0;
    {
        std::lock_guard<std::mutex> l(g_jobs.mx);
        for (auto& e : g_jobs.history) (e.type == "Download" ? downloads : conversions)++, bytes += e.size;
    }
    ImDrawList* d = ImGui::GetWindowDrawList();
    float width = ImGui::GetContentRegionAvail().x, gap = 14 * S;
    // hero banner
    w::beginCard("hero");
    {
        ImDrawList* h = ImGui::GetWindowDrawList();
        ImVec2 p = ImGui::GetCursorScreenPos();
        float wd = ImGui::GetContentRegionAvail().x, ht = 150 * S;
        float bob = g_settings.animations ? std::sin((float)ImGui::GetTime() * 1.1f) * 4 * S : 0;
        float lw = std::min(330 * S, wd * .44f);
        logo(h, {p.x + wd - lw / 2 - 6 * S, p.y + ht / 2 + bob}, lw);
        h->AddText(fonts.hero, fonts.hero->FontSize, {p.x + 6 * S, p.y + 14 * S}, TXT, "NouseyTools");
        h->AddText(fonts.body, fonts.body->FontSize, {p.x + 8 * S, p.y + 66 * S}, MUTED, "Download. Convert. Create.");
        ImGui::SetCursorScreenPos({p.x + 6 * S, p.y + 102 * S});
        if (w::button("Start downloading", true)) page = 1;
        ImGui::SameLine();
        if (w::button("TikTok @nousey.vfx")) util::openUrl(TIKTOK);
        ImGui::SetCursorScreenPos(p);
        ImGui::Dummy({wd, ht});
    }
    w::endCard();
    static double shown[4] = {0, 0, 0, 0}; // counters roll up to their value
    double target_[4] = {(double)downloads, (double)conversions, bytes, (double)g_jobs.active()};
    const char* statName[] = {"Downloads", "Conversions", "Total output", "Active jobs"};
    float cw = (width - gap * 3) / 4;
    ImVec2 a = ImGui::GetCursorScreenPos();
    for (int i = 0; i < 4; i++) {
        shown[i] += (target_[i] - shown[i]) * (g_settings.animations ? std::min(1.f, ImGui::GetIO().DeltaTime * 5) : 1.f);
        if (std::fabs(target_[i] - shown[i]) < .5) shown[i] = target_[i];
        std::string v = i == 2 ? util::fmtSize(shown[i]) : std::to_string((long long)std::llround(shown[i]));
        ImVec2 p(a.x + i * (cw + gap), a.y), q(p.x + cw, p.y + 90 * S);
        d->AddRectFilled(p, q, col(52, 39, 31, 190), 16 * S);
        d->AddRect(p, q, col(122, 96, 76, 100), 16 * S);
        d->PushClipRect(p, q, true);
        w::glow(d, {p.x + cw * .72f, p.y + 45 * S}, cw * .4f, 44 * S, w::accent(.13f));
        d->AddText(fonts.title, fonts.title->FontSize, {p.x + 18 * S, p.y + 12 * S}, TXT, v.c_str());
        d->AddText(fonts.small, fonts.small->FontSize, {p.x + 18 * S, p.y + 58 * S}, MUTED, statName[i]);
        d->PopClipRect();
    }
    ImGui::Dummy({width, 94 * S});
    heading("Quick actions");
    a = ImGui::GetCursorScreenPos();
    const int target[] = {1, 2, 3, 4};
    const char* sub[] = {"Video, MP3 or image", "Video, audio, images", "Shrink video files", "Resize and thumbnails"};
    for (int i = 0; i < 4; i++) {
        ImVec2 p(a.x + i * (cw + gap), a.y + 6 * S);
        ImGui::SetCursorScreenPos(p);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("quick", {cw, 112 * S})) page = target[i];
        float h = w::anim(ImGui::GetItemID(), ImGui::IsItemHovered());
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImGui::PopID();
        p.y -= 6 * S * h; // lift
        ImVec2 q(p.x + cw, p.y + 112 * S), m = ImGui::GetIO().MousePos;
        w::glow(d, {p.x + cw / 2, q.y}, cw * .65f, 55 * S, w::accent(.3f * h));
        d->AddRectFilled(p, q, col(52 + (int)(22 * h), 39 + (int)(16 * h), 31 + (int)(12 * h), 225), 16 * S);
        d->PushClipRect(p, q, true);
        if (h > .02f) w::glow(d, m, cw * .6f, cw * .6f, col(255, 224, 196, (int)(40 * h)));
        d->PopClipRect();
        d->AddRect(p, q, h > .05f ? w::accent(h) : col(122, 96, 76, 100), 16 * S);
        w::icon(d, target[i], {p.x + 29 * S, p.y + 29 * S}, (10 + 2 * h) * S, w::accent());
        d->PushClipRect(p, q, true);
        d->AddText(fonts.bold, fonts.bold->FontSize, {p.x + 18 * S, p.y + 54 * S}, TXT, NAMES[target[i]]);
        d->AddText(fonts.small, fonts.small->FontSize, {p.x + 18 * S, p.y + 82 * S}, MUTED, sub[i]);
        d->PopClipRect();
    }
    ImGui::SetCursorScreenPos(a);
    ImGui::Dummy({width, 124 * S});
    std::vector<JobPtr> act;
    {
        std::lock_guard<std::mutex> l(g_jobs.mx);
        for (auto& j : g_jobs.list)
            if (j->kind != Kind::Info && (j->state == State::Running || j->state == State::Queued)) act.push_back(j);
    }
    if (!act.empty()) {
        heading("Current activity");
        for (auto& j : act) jobCard(j);
    }
    heading("Recent downloads");
    ImGui::PushID("rd");
    historyRows(4, "", "Download", false);
    ImGui::PopID();
    heading("Recent conversions");
    ImGui::PushID("rc");
    historyRows(4, "", "Conversion", false);
    ImGui::PopID();
}
static std::string search;
static void history() {
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 170 * S);
    ImGui::InputTextWithHint("##s", "Search history", &search);
    ImGui::SameLine();
    if (w::button("Clear history", false, {160 * S, 0})) ImGui::OpenPopup("Clear history?");
    if (ImGui::BeginPopupModal("Clear history?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("This removes the list only. Your files stay where they are.");
        if (w::button("Clear", true)) g_jobs.clearHistory(), ImGui::CloseCurrentPopup();
        ImGui::SameLine();
        if (w::button("Keep")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    historyRows(500, search, nullptr, true);
}
static void settings() {
    w::beginCard("folders");
    heading("Folders");
    label("Downloads");
    folderRow("d", g_settings.downloadDir);
    label("Converted files");
    folderRow("o", g_settings.outputDir);
    w::endCard();
    w::beginCard("perf");
    heading("Queue");
    bool ch = false;
    ImGui::SetNextItemWidth(220 * S);
    ch |= ImGui::SliderInt("Parallel downloads", &g_settings.parallelDownloads, 1, 6);
    ImGui::SetNextItemWidth(220 * S);
    ch |= ImGui::SliderInt("Parallel conversions", &g_settings.parallelConversions, 1, 4);
    if (ch) g_jobs.maxDownloads = g_settings.parallelDownloads, g_jobs.maxConversions = g_settings.parallelConversions, g_settings.save();
    w::endCard();
    w::beginCard("tools");
    heading("Components");
    auto tool = [](const char* n, const std::string& p) { w::text(std::string(n) + ": " + (p.empty() ? "not found" : p), p.empty() ? BAD : MUTED, fonts.small); };
    tool("FFmpeg", conv::ffmpegPath());
    tool("yt-dlp", dl::ytdlpPath());
    tool("Deno (needed for YouTube)", dl::denoPath());
    if (w::button("Install / update components", true)) dl::updateComponents();
    label("Custom FFmpeg path (optional)");
    ImGui::SetNextItemWidth(-1);
    ImGui::InputText("##ff", &g_settings.ffmpeg);
    if (ImGui::IsItemDeactivatedAfterEdit()) g_settings.save();
    w::endCard();
    jobList(Kind::Download, "Activity");
    w::beginCard("acc");
    heading("Site access");
    if (w::toggle("Use cookies from my browser", g_settings.browserCookies)) g_settings.save();
    label("Off by default. Only needed for content your own account may view (often Instagram). Firefox works most reliably.");
    if (g_settings.browserCookies && w::segmented("cb", {"Firefox", "Edge", "Chrome"}, g_settings.cookieBrowser)) g_settings.save();
    w::endCard();
    w::beginCard("look");
    heading("Appearance");
    if (w::segmented("accent", {"Caramel", "Cream", "Copper"}, g_settings.accent)) applyTheme(S), g_settings.save();
    if (w::toggle("Animations", g_settings.animations)) g_settings.save();
    if (w::button("Open log folder")) util::openFolder(util::str(util::dataDir()));
    w::endCard();
    w::beginCard("about");
    heading("Credits");
    ImVec2 p = ImGui::GetCursorScreenPos();
    float wd = ImGui::GetContentRegionAvail().x;
    logo(ImGui::GetWindowDrawList(), {p.x + wd / 2, p.y + 70 * S}, std::min(300 * S, wd));
    ImGui::Dummy({wd, 140 * S});
    w::text("NouseyTools is designed and made by Nousey.", TXT);
    label("TikTok: @nousey.vfx");
    if (w::button("Follow @nousey.vfx on TikTok", true)) util::openUrl(TIKTOK);
    label("GitHub: DevNousey");
    if (w::button("Open GitHub profile")) util::openUrl(GITHUB);
    label("Built with Dear ImGui, FFmpeg, yt-dlp and Deno.");
    w::endCard();
}

static void background(ImVec2 size) {
    ImDrawList* d = ImGui::GetBackgroundDrawList();
    float t = g_settings.animations ? (float)ImGui::GetTime() : 0;
    d->AddRectFilled({0, 0}, size, col(29, 21, 16));
    // the soft warm light from the logo artwork, drifting slowly
    w::glow(d, {size.x * (.62f + .07f * std::sin(t * .21f)), size.y * (.34f + .08f * std::cos(t * .17f))}, size.x * .62f, size.y * .68f, col(112, 88, 82, 125));
    w::glow(d, {size.x * (.34f + .09f * std::cos(t * .13f)), size.y * (.95f + .05f * std::sin(t * .19f))}, size.x * .5f, size.y * .55f, col(128, 82, 48, 80));
    static ImVec2 m = {size.x / 2, size.y / 2};
    ImVec2 mp = ImGui::GetIO().MousePos;
    if (g_settings.animations && mp.x >= 0 && mp.y >= 0) {
        float k = std::min(1.f, ImGui::GetIO().DeltaTime * 4);
        m.x += (mp.x - m.x) * k, m.y += (mp.y - m.y) * k;
        w::glow(d, m, 260 * S, 260 * S, col(255, 214, 180, 22));
    }
    if (!g_settings.animations) return;
    for (int i = 0; i < 46; i++) { // floating dust
        auto rnd = [&](int k) { float v = std::sin(i * 127.1f + k * 311.7f) * 43758.5f; return v - std::floor(v); };
        float y = 1 - std::fmod(rnd(1) + t * (.008f + .018f * rnd(2)), 1.f);
        float x = rnd(3) + .018f * std::sin(t * (.3f + rnd(4)) + i);
        float a = std::sin(y * 3.14159f) * (.35f + .65f * std::fabs(std::sin(t * .7f + i * 2.f)));
        ImVec2 p = {x * size.x, y * size.y};
        float r = (.7f + 1.6f * rnd(5)) * S;
        w::glow(d, p, r * 6, r * 6, col(255, 220, 190, (int)(55 * a)));
        d->AddCircleFilled(p, r * .7f, col(255, 234, 214, (int)(150 * a)), 8);
    }
}
struct Toast { std::string title, text, file; bool ok; float age = 0; };
static std::vector<Toast> toasts;
static void notifications(ImVec2 size) {
    static std::set<int> seen;
    {
        std::lock_guard<std::mutex> l(g_jobs.mx);
        for (auto& j : g_jobs.list)
            if (j->kind != Kind::Info && (j->state == State::Done || j->state == State::Error) && seen.insert(j->id).second)
                toasts.push_back({j->state == State::Done ? "Finished" : "Failed", j->state == State::Done ? j->title : j->status, j->output, j->state == State::Done});
    }
    if (toasts.size() > 4) toasts.erase(toasts.begin(), toasts.end() - 4);
    ImDrawList* d = ImGui::GetForegroundDrawList();
    float y = size.y - 16 * S, wd = 340 * S, ht = 70 * S;
    for (int i = (int)toasts.size() - 1; i >= 0; i--) {
        Toast& t = toasts[i];
        t.age += std::min(.1f, ImGui::GetIO().DeltaTime);
        float in = w::ease(t.age / .4f) * (1 - w::ease((t.age - 4.6f) / .4f));
        ImVec2 a = {size.x - (wd + 18 * S) * in, y - ht}, b = {a.x + wd, y};
        ImU32 c = t.ok ? GOOD : BAD;
        w::glow(d, {a.x + 30 * S, (a.y + b.y) / 2}, 120 * S, 70 * S, (c & 0x00FFFFFF) | ((unsigned)(50 * in) << 24));
        d->AddRectFilled(a, b, col(56, 41, 32, (int)(245 * in)), 12 * S);
        d->AddRect(a, b, col(140, 110, 86, (int)(150 * in)), 12 * S);
        d->AddCircleFilled({a.x + 22 * S, a.y + 24 * S}, 5 * S, c);
        d->PushClipRect(a, {b.x - 12 * S, b.y}, true);
        d->AddText(fonts.bold, fonts.bold->FontSize, {a.x + 38 * S, a.y + 12 * S}, TXT, t.title.c_str());
        d->AddText(fonts.small, fonts.small->FontSize, {a.x + 38 * S, a.y + 40 * S}, MUTED, t.text.c_str());
        d->PopClipRect();
        d->AddRectFilled({a.x + 12 * S, b.y - 3 * S}, {a.x + 12 * S + (wd - 24 * S) * std::max(0.f, 1 - t.age / 5), b.y - 1 * S}, w::accent(in), 2 * S);
        // click a toast to show the file
        if (ImGui::IsMouseHoveringRect(a, b, false)) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (ImGui::IsMouseClicked(0)) {
                if (t.ok && !t.file.empty()) util::reveal(t.file);
                else if (!t.ok) page = 1;
                t.age = 4.6f;
            }
        }
        y -= (ht + 10 * S) * in;
    }
    std::erase_if(toasts, [](const Toast& t) { return t.age >= 5; });
}
// Intro animation with the logo; any click or key skips it.
static bool splash(ImVec2 size) {
    static float t = 0;
    if (t >= 2.6f || !g_settings.animations) return false;
    ImGuiIO& io = ImGui::GetIO();
    t += std::min(.05f, io.DeltaTime);
    if (t < 2.15f && t > .2f && (ImGui::IsMouseClicked(0) || ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsKeyPressed(ImGuiKey_Space))) t = 2.15f;
    ImDrawList* d = ImGui::GetForegroundDrawList();
    float out = 1 - w::ease((t - 2.15f) / .45f), in = w::ease(t / 1.1f);
    d->AddRectFilled({0, 0}, size, col(31, 23, 17, (int)(255 * out)));
    ImVec2 c = {size.x / 2, size.y / 2 - 20 * S};
    w::glow(d, c, size.x * .55f * (.6f + .4f * in), size.y * .6f * (.6f + .4f * in), col(104, 82, 80, (int)(170 * in * out)));
    logo(d, c, std::min(620 * S, size.x * .7f) * (.86f + .14f * in), in * out);
    const char* by = "made by  github.com/DevNousey";
    float a = w::ease((t - .7f) / .6f) * out;
    ImVec2 ts = fonts.bold->CalcTextSizeA(fonts.bold->FontSize, FLT_MAX, 0, by);
    float ly = c.y + std::min(620 * S, size.x * .7f) / logoAspect / 2 + 34 * S + (1 - a) * 12 * S;
    d->AddText(fonts.bold, fonts.bold->FontSize, {c.x - ts.x / 2, ly}, col(226, 205, 185, (int)(255 * a)), by);
    float lw = std::max(90 * S, ts.x / 2) * w::ease((t - .5f) / 1.4f);
    d->AddRectFilled({c.x - lw, ly + 34 * S}, {c.x + lw, ly + 36 * S}, w::accent(a), 2 * S);
    return true;
}

void draw(void* hwnd) {
    window = hwnd;
    ImGuiIO& io = ImGui::GetIO();
    background(io.DisplaySize);
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::Begin("root", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                      ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar();
    static float intro = g_settings.animations ? 0.f : 3.f;
    intro += std::min(.05f, io.DeltaTime);
    bool blocked = intro < 2.2f && g_settings.animations;
    if (blocked) ImGui::BeginDisabled(), ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 1);
    float side = 232 * S;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, col(20, 14, 10, 185));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0);
    ImGui::BeginChild("side", {side, 0});
    ImGui::PopStyleVar();
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImVec2 o = ImGui::GetWindowPos();
    float height = ImGui::GetWindowHeight();
    d->AddRectFilledMultiColor({o.x + side - 1.5f * S, o.y}, {o.x + side, o.y + height / 2}, w::accent(0), w::accent(0), w::accent(.45f), w::accent(.45f));
    d->AddRectFilledMultiColor({o.x + side - 1.5f * S, o.y + height / 2}, {o.x + side, o.y + height}, w::accent(.45f), w::accent(.45f), w::accent(0), w::accent(0));
    logo(d, {o.x + side / 2, o.y + 52 * S}, 168 * S);
    {
        const char* t = "T  O  O  L  S";
        ImVec2 ts = fonts.small->CalcTextSizeA(fonts.small->FontSize, FLT_MAX, 0, t);
        d->AddText(fonts.small, fonts.small->FontSize, {o.x + (side - ts.x) / 2, o.y + 89 * S}, w::accent(), t);
    }
    int active = g_jobs.active();
    auto itemY = [&](int i) { return i == 7 ? std::max(height - 112 * S, (116 + 7 * 42) * S) : (116 + i * 42) * S; };
    // one highlight that glides between entries
    float hy = w::approach(ImGui::GetID("navpill"), itemY(page), 16);
    ImVec2 pa = {o.x + 12 * S, o.y + hy}, pb = {o.x + side - 12 * S, o.y + hy + 38 * S};
    w::glow(d, {pa.x + 20 * S, (pa.y + pb.y) / 2}, 130 * S, 40 * S, w::accent(.28f));
    d->AddRectFilled(pa, pb, w::accent(.18f), 11 * S);
    d->AddRect(pa, pb, w::accent(.35f), 11 * S);
    d->AddRectFilled({pa.x, pa.y + 10 * S}, {pa.x + 3 * S, pb.y - 10 * S}, w::accent(), 2 * S);
    for (int i = 0; i < 8; i++) {
        ImGui::SetCursorPos({12 * S, itemY(i)});
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("nav", {side - 24 * S, 38 * S})) page = i;
        bool hov = ImGui::IsItemHovered();
        float h = w::anim(ImGui::GetItemID(), hov);
        ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        ImGui::PopID();
        if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (page != i) d->AddRectFilled(a, b, col(255, 226, 200, (int)(18 * h)), 11 * S);
        float shift = 4 * S * h;
        w::icon(d, i, {a.x + 23 * S + shift, (a.y + b.y) / 2}, (8 + 1.2f * h) * S, page == i || hov ? w::accent() : MUTED);
        d->AddText({a.x + 44 * S + shift, (a.y + b.y - ImGui::GetFontSize()) / 2}, page == i || hov ? TXT : col(196, 178, 162), NAMES[i]);
        if (active && i == 0) {
            std::string n = std::to_string(active);
            float p = .5f + .5f * std::sin((float)ImGui::GetTime() * 4);
            ImVec2 c = {b.x - 18 * S, (a.y + b.y) / 2};
            w::glow(d, c, 24 * S, 24 * S, w::accent(.2f + .35f * p));
            d->AddCircleFilled(c, 10 * S, w::accent());
            ImVec2 ts = ImGui::CalcTextSize(n.c_str());
            d->AddText({c.x - ts.x / 2, c.y - ts.y / 2}, col(34, 22, 14), n.c_str());
        }
    }
    // credits
    ImGui::SetCursorPos({12 * S, std::max(height - 66 * S, itemY(7) + 46 * S)});
    if (ImGui::InvisibleButton("credit", {side - 24 * S, 52 * S})) util::openUrl(GITHUB);
    {
        bool hov = ImGui::IsItemHovered();
        float h = w::anim(ImGui::GetItemID(), hov);
        ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand), ImGui::SetTooltip("Open GitHub");
        d->AddRectFilled(a, b, col(255, 226, 200, 10 + (int)(22 * h)), 12 * S);
        d->AddRect(a, b, w::accent(.2f + .6f * h), 12 * S);
        d->AddText(fonts.small, fonts.small->FontSize, {a.x + 14 * S, a.y + 7 * S}, MUTED, "Made by Nousey");
        d->AddText(fonts.bold, fonts.bold->FontSize, {a.x + 14 * S, a.y + 25 * S}, h > .5f ? w::accent() : TXT, "GitHub DevNousey");
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::SameLine(0, 0);
    static int last = -1;
    static double changed = 0;
    if (last != page) last = page, changed = ImGui::GetTime(), w::pageStart();
    float fade = g_settings.animations ? w::ease((float)(ImGui::GetTime() - changed) / .4f) : 1;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {30 * S, 20 * S});
    ImGui::PushID(page); // separate scroll position per page
    ImGui::BeginChild("content", {0, 0}, ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar();
    if (page != 0) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, .05f + .95f * fade);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() - (1 - fade) * 24 * S);
        w::text(NAMES[page], TXT, fonts.title);
        float lw = 56 * S * fade;
        float ly = ImGui::GetCursorScreenPos().y - 4 * S;
        ImGui::GetWindowDrawList()->AddRectFilled({p.x, ly}, {p.x + lw, ly + 3 * S}, w::accent(), 2 * S);
        ImGui::PopStyleVar();
        ImGui::Dummy({0, 4 * S});
    }
    switch (page) {
    case 0: dashboard(); break;
    case 1: downloader(); break;
    case 2: converter(); break;
    case 3: compressor(); break;
    case 4: imageTools(); break;
    case 5: audioTools(); break;
    case 6: history(); break;
    default: settings(); break;
    }
    ImGui::Dummy({0, 20 * S});
    ImGui::EndChild();
    ImGui::PopID();
    if (blocked) ImGui::PopStyleVar(), ImGui::EndDisabled();
    ImGui::End();
    if (!splash(io.DisplaySize)) notifications(io.DisplaySize);
}
}
