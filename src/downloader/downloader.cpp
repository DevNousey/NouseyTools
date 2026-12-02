#include "downloader.h"
#include "../converter/converter.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <set>
using nlohmann::json;
namespace dl {
static std::mutex infoMx;
static Info current;

static std::string findTool(const std::string& configured, const wchar_t* name) {
    if (util::exists(configured)) return configured;
    for (auto& d : {util::dataDir() / L"bin", util::exeDir() / L"bin", util::exeDir()}) {
        std::error_code ec;
        if (fs::exists(d / name, ec)) return util::str(d / name);
    }
    return "";
}
std::string ytdlpPath() { return findTool(g_settings.ytdlp, L"yt-dlp.exe"); }
std::string denoPath() { return findTool("", L"deno.exe"); }
bool validUrl(const std::string& u) {
    return (u.rfind("https://", 0) == 0 || u.rfind("http://", 0) == 0) && u.size() > 10 &&
           u.find_first_of(" \t\r\n\"") == std::string::npos;
}
std::string detectSite(const std::string& u) {
    size_t s = u.find("://");
    if (s == std::string::npos) return "";
    std::string host = u.substr(s + 3, u.find_first_of("/?#", s + 3) - s - 3);
    std::transform(host.begin(), host.end(), host.begin(), [](unsigned char c) { return (char)tolower(c); });
    auto is = [&](const std::string& d) {
        return host == d || (host.size() > d.size() && host.compare(host.size() - d.size() - 1, d.size() + 1, "." + d) == 0);
    };
    if (is("youtube.com") || is("youtu.be")) return "YouTube";
    if (is("tiktok.com")) return "TikTok";
    if (is("instagram.com")) return "Instagram";
    return "Other site";
}
static std::vector<std::string> baseArgs() {
    std::vector<std::string> a = {ytdlpPath(), "--ignore-config", "--no-playlist", "--encoding", "utf-8", "--color", "never"};
    std::string deno = denoPath();
    if (!deno.empty()) a.insert(a.end(), {"--js-runtimes", "deno:" + deno});
    a.insert(a.end(), {"--remote-components", "ejs:github"});
    if (g_settings.browserCookies) {
        const char* b[] = {"firefox", "edge", "chrome"};
        a.insert(a.end(), {"--cookies-from-browser", b[g_settings.cookieBrowser]});
    }
    return a;
}
static std::string friendly(std::string m) {
    if (m.rfind("ERROR: ", 0) == 0) m = m.substr(7);
    std::string low = m;
    std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return (char)tolower(c); });
    if (low.find("login") != std::string::npos || low.find("sign in") != std::string::npos || low.find("private") != std::string::npos ||
        low.find("cookies") != std::string::npos)
        m = "Login required or private. You can enable browser cookies in Settings. (" + m + ")";
    else if (low.find("403") != std::string::npos || low.find("challenge") != std::string::npos)
        m = "Blocked by the site. Update components in Settings and retry. (" + m + ")";
    else if (low.find("no video formats") != std::string::npos || low.find("there is no video") != std::string::npos)
        m = "No video in this post. yt-dlp cannot download most photo-only posts. (" + m + ")";
    return m.substr(0, 400);
}
static double num(const std::string& s) {
    char* e = nullptr;
    double v = strtod(s.c_str(), &e);
    return e == s.c_str() ? -1 : v;
}
static void work(Job& j, Request r) {
    std::string ff = conv::ffmpegPath();
    if (ytdlpPath().empty()) throw std::runtime_error("yt-dlp is missing. Open Settings and install components.");
    if (ff.empty() && r.mode != Image) throw std::runtime_error("FFmpeg is not installed yet. Wait for the setup or open Settings.");
    std::error_code ec;
    fs::create_directories(util::path(r.dir), ec);
    if (ec) throw std::runtime_error("Cannot create the download folder.");
    auto a = baseArgs();
    a.insert(a.end(), {"--newline", "--progress", "--windows-filenames", "--no-overwrites", "--retries", "10",
                       "--fragment-retries", "10", "--concurrent-fragments", "4", "-P", r.dir});
    if (!ff.empty()) a.insert(a.end(), {"--ffmpeg-location", ff});
    // The quality tag keeps different qualities of the same video from colliding.
    // Audio needs its own name too: otherwise yt-dlp would reuse an existing video as the
    // intermediate file and delete it after extracting the MP3.
    std::string tag = r.mode == Mp3 ? " audio" : r.mode == Video && r.maxHeight ? " " + std::to_string(r.maxHeight) + "p" : "";
    a.insert(a.end(), {"-o", "%(title).150B [%(id)s]" + tag + ".%(ext)s"});
    a.insert(a.end(), {"--progress-template",
                       "download:NTP|%(progress.downloaded_bytes)s|%(progress.total_bytes)s|%(progress.total_bytes_estimate)s|%(progress.speed)s|%(progress.eta)s",
                       "--print", "before_dl:NTT|%(title)s", "--print", "after_move:NTF|%(filepath)s", "--no-simulate"});
    if (r.mode == Mp3) a.insert(a.end(), {"-f", "ba/b", "-x", "--audio-format", "mp3", "--audio-quality", "0", "--embed-metadata"});
    else if (r.mode == Image) a.insert(a.end(), {"--skip-download", "--write-thumbnail", "--convert-thumbnails", "jpg",
                                                 "--print", "NTI|%(title).150B [%(id)s]"});
    else {
        // Highest resolution first; H.264/AAC preferred only between equal resolutions.
        std::string h = r.maxHeight ? "[height<=" + std::to_string(r.maxHeight) + "]" : "";
        a.insert(a.end(), {"-f", "bv*" + h + "+ba/b" + h + "/bv*+ba/b", "-S", "res,fps,vcodec:h264,acodec:m4a",
                           "--merge-output-format", "mp4/mkv", "--embed-metadata"});
    }
    a.insert(a.end(), {"--", r.url});
    std::string file, lastError, imageName;
    int part = 0;
    double last = 0;
    g_jobs.set(j, -1, "Reading link");
    int code = util::run(a, [&](const std::string& line) {
        if (line.rfind("NTP|", 0) == 0) {
            std::vector<std::string> f;
            for (size_t s = 4;;) {
                size_t e = line.find('|', s);
                f.push_back(line.substr(s, e == std::string::npos ? e : e - s));
                if (e == std::string::npos) break;
                s = e + 1;
            }
            if (f.size() < 5) return;
            double done = num(f[0]), total = num(f[1]) > 0 ? num(f[1]) : num(f[2]), speed = num(f[3]), eta = num(f[4]);
            float p = total > 0 ? (float)std::min(1.0, done / total) : -1.f;
            if (p >= 0 && p + 0.5 < last) part++;
            if (p >= 0) last = p;
            std::string s = part ? "Downloading part " + std::to_string(part + 1) : "Downloading";
            if (total > 0) s += "  \xC2\xB7  " + util::fmtSize(done) + " / " + util::fmtSize(total);
            if (speed > 0) s += "  \xC2\xB7  " + util::fmtSize(speed) + "/s";
            if (eta >= 0) s += "  \xC2\xB7  " + util::fmtTime(eta) + " left";
            g_jobs.set(j, p, s);
        } else if (line.rfind("NTT|", 0) == 0) {
            std::lock_guard<std::mutex> l(g_jobs.mx);
            j.title = line.substr(4);
        } else if (line.rfind("NTF|", 0) == 0) file = line.substr(4);
        else if (line.rfind("NTI|", 0) == 0) imageName = line.substr(4);
        else {
            if (line.rfind("ERROR", 0) == 0) lastError = line;
            if (line.rfind("[info] Writing video thumbnail", 0) == 0) g_jobs.set(j, -1, "Saving image");
            if (line.rfind("[Merger]", 0) == 0 || line.rfind("[ExtractAudio]", 0) == 0) g_jobs.set(j, -1, "Processing with FFmpeg");
            util::log("yt-dlp: " + line);
        }
    }, &j.cancel);
    if (j.cancel) return;
    if (code != 0) throw std::runtime_error(lastError.empty() ? "yt-dlp failed (code " + std::to_string(code) + ")" : friendly(lastError));
    if (r.mode == Image) {
        // yt-dlp does not report thumbnail paths, so find the file by its video id.
        size_t o = imageName.rfind('['), c = imageName.rfind(']');
        std::string id = o != std::string::npos && c > o ? imageName.substr(o, c - o + 1) : "";
        for (auto& e : fs::directory_iterator(util::path(r.dir), ec)) {
            std::string n = util::str(e.path().filename());
            if (!id.empty() && n.find(id) != std::string::npos && e.path().extension() == L".jpg") file = util::str(e.path());
        }
    }
    if (file.empty() || !util::exists(file)) throw std::runtime_error(r.mode == Image ? "No cover image is available for this link." : "No file was produced. See the log for details.");
    {
        std::lock_guard<std::mutex> l(g_jobs.mx);
        j.output = file, j.progress = 1, j.status = "Done";
    }
    g_jobs.addHistory({util::str(util::path(file).filename()), file, r.url, "Download", ""});
}
void start(const Request& r) {
    const char* m[] = {"Video", "MP3 audio", "Cover image"};
    std::string d = detectSite(r.url) + "  \xC2\xB7  " + m[r.mode];
    if (r.mode == Video) d += r.maxHeight ? "  \xC2\xB7  up to " + std::to_string(r.maxHeight) + "p" : "  \xC2\xB7  best quality";
    g_jobs.add(Kind::Download, r.url, d, [r](Job& j) { work(j, r); });
}
Info info() {
    std::lock_guard<std::mutex> l(infoMx);
    return current;
}
void fetchInfo(const std::string& url) {
    {
        std::lock_guard<std::mutex> l(infoMx);
        current = Info{};
        current.loading = true, current.url = url;
    }
    g_jobs.add(Kind::Info, "Analyze", url, [url](Job& j) {
        Info i;
        i.url = url;
        if (ytdlpPath().empty()) i.error = "yt-dlp is missing. Open Settings and install components.";
        else {
            auto a = baseArgs();
            a.insert(a.end(), {"-J", "--no-warnings", "--", url});
            std::string out, err;
            int code = util::run(a, [&](const std::string& l) {
                if (!l.empty() && l[0] == '{') out = l;
                else if (l.rfind("ERROR", 0) == 0) err = l;
            }, &j.cancel);
            try {
                if (code != 0 || out.empty()) i.error = err.empty() ? "Could not read this link." : friendly(err);
                else {
                    json x = json::parse(out);
                    auto s = [&](const char* k) { return x.contains(k) && x[k].is_string() ? x[k].get<std::string>() : std::string(); };
                    i.title = s("title"), i.uploader = s("uploader"), i.site = s("extractor_key");
                    if (x.contains("duration") && x["duration"].is_number()) i.duration = x["duration"].get<double>();
                    std::set<int> hs;
                    if (x.contains("formats"))
                        for (auto& f : x["formats"])
                            if (f.contains("height") && f["height"].is_number() && f.value("vcodec", json("")) != "none") {
                                int h = f["height"].get<int>(), w = f.contains("width") && f["width"].is_number() ? f["width"].get<int>() : 0;
                                if (h >= 144) hs.insert(w && w < h ? w : h); // vertical video: label by short side
                            }
                    i.heights.assign(hs.rbegin(), hs.rend());
                    i.ok = true;
                }
            } catch (const std::exception& e) { i.error = e.what(); }
        }
        std::lock_guard<std::mutex> l(infoMx);
        if (current.url == url) current = i;
    });
}
void updateComponents() {
    static const char* TITLE = "Install / update components";
    {
        // two installers at once would write to the same files
        std::lock_guard<std::mutex> l(g_jobs.mx);
        for (auto& j : g_jobs.list)
            if (j->title == TITLE && (j->state == State::Queued || j->state == State::Running)) return;
    }
    g_jobs.add(Kind::Download, TITLE, "yt-dlp, Deno and FFmpeg (from GitHub)", [](Job& j) {
        fs::path bin = util::dataDir() / L"bin";
        fs::create_directories(bin);
        auto fetch = [&](const std::string& url, const fs::path& dst, const std::string& label) {
            g_jobs.set(j, -1, "Downloading " + label);
            fs::path tmp = dst;
            tmp += L".part";
            std::string err;
            int c = util::run({"curl.exe", "-fL", "--retry", "3", "-sS", "-o", util::str(tmp), url},
                              [&](const std::string& l) { err = l; }, &j.cancel);
            if (j.cancel) return;
            if (c != 0) throw std::runtime_error("Download of " + label + " failed. " + err);
            if (!util::moveFile(tmp, dst)) throw std::runtime_error("Could not replace " + label + " (is it in use?)");
        };
        fetch("https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe", bin / L"yt-dlp.exe", "yt-dlp");
        if (j.cancel) return;
        fetch("https://github.com/denoland/deno/releases/latest/download/deno-x86_64-pc-windows-msvc.zip", bin / L"deno.zip", "Deno");
        if (j.cancel) return;
        g_jobs.set(j, -1, "Unpacking Deno");
        if (util::run({"tar.exe", "-xf", util::str(bin / L"deno.zip"), "-C", util::str(bin)}, nullptr, &j.cancel) != 0)
            throw std::runtime_error("Could not unpack Deno.");
        std::error_code ec;
        fs::remove(bin / L"deno.zip", ec);
        if (conv::ffmpegPath().empty()) {
            fs::path zip = bin / L"ffmpeg.zip", tmp = bin / L"ffmpeg_tmp";
            fetch("https://github.com/yt-dlp/FFmpeg-Builds/releases/download/latest/ffmpeg-master-latest-win64-gpl.zip",
                  zip, "FFmpeg (about 200 MB, this takes a while)");
            if (j.cancel) return;
            g_jobs.set(j, -1, "Unpacking FFmpeg");
            fs::remove_all(tmp, ec);
            fs::create_directories(tmp);
            int c = util::run({"tar.exe", "-xf", util::str(zip), "-C", util::str(tmp), "*/bin/ffmpeg.exe"}, nullptr, &j.cancel);
            fs::path found;
            for (fs::recursive_directory_iterator it(tmp, ec), end; !ec && it != end; it.increment(ec))
                if (it->path().filename() == L"ffmpeg.exe") found = it->path();
            bool ok = c == 0 && !found.empty() && util::moveFile(found, bin / L"ffmpeg.exe");
            fs::remove_all(tmp, ec);
            fs::remove(zip, ec);
            if (j.cancel) return;
            if (!ok) throw std::runtime_error("Could not unpack FFmpeg. Is there enough free disk space?");
        }
        g_jobs.set(j, 1, "Components are up to date");
    });
}
}
