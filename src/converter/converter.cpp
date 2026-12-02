#include "converter.h"
#include <algorithm>
#include <regex>
#include <set>
#include <chrono>
namespace conv {
static std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)tolower(c); });
    return s;
}
static std::string extOf(const std::string& p) {
    std::string e = lower(util::str(util::path(p).extension()));
    return e.empty() ? e : e.substr(1);
}
std::string ffmpegPath() {
    if (util::exists(g_settings.ffmpeg)) return g_settings.ffmpeg;
    std::error_code ec;
    for (auto& p : {util::dataDir() / L"bin" / L"ffmpeg.exe", util::exeDir() / L"bin" / L"ffmpeg.exe",
                    util::exeDir() / L"ffmpeg.exe",
                    // reuse the copies that came with the earlier NouseyDown / NouseyConvert tools
                    util::userDir("Desktop") / L"Downloaderrr" / L"bin" / L"ffmpeg.exe",
                    util::userDir("Desktop") / L"files" / L"bin" / L"ffmpeg.exe"})
        if (fs::exists(p, ec)) return util::str(p);
    return "";
}
Type typeOf(const std::string& p) {
    static const std::set<std::string> v = {"mp4", "mkv", "mov", "avi", "webm", "wmv", "flv", "m4v", "mpg", "mpeg", "ts", "mts", "m2ts", "3gp", "gif"},
        a = {"mp3", "wav", "flac", "aac", "ogg", "m4a", "opus", "wma", "aiff", "alac"},
        i = {"png", "jpg", "jpeg", "webp", "bmp", "tif", "tiff", "ico"};
    std::string e = extOf(p);
    return v.count(e) ? Type::Video : a.count(e) ? Type::Audio : i.count(e) ? Type::Image : Type::Unknown;
}
Media probe(const std::string& in) {
    Media m;
    std::string ff = ffmpegPath();
    if (ff.empty()) return m;
    util::run({ff, "-hide_banner", "-nostdin", "-i", in}, [&](const std::string& l) { m.raw += l + "\n"; });
    if (m.raw.find("Input #0") == std::string::npos) return m;
    std::smatch s;
    static const std::regex dur(R"(Duration: (\d+):(\d+):(\d+(\.\d+)?))"), dim(R"(, (\d{1,5})x(\d{1,5}))"),
        fps(R"(([\d.]+) fps)"), hz(R"((\d+) Hz)"), codec(R"((Video|Audio): (\w+))");
    size_t pos = 0;
    while (pos < m.raw.size()) {
        size_t e = m.raw.find('\n', pos);
        std::string line = m.raw.substr(pos, e - pos);
        pos = e == std::string::npos ? m.raw.size() : e + 1;
        if (std::regex_search(line, s, dur)) m.duration = std::stod(s[1]) * 3600 + std::stod(s[2]) * 60 + std::stod(s[3]);
        if (line.find("Stream #0:") == std::string::npos || !std::regex_search(line, s, codec)) continue;
        if (s[1] == "Video") {
            if (!m.vcodec.empty() || line.find("attached pic") != std::string::npos) continue;
            m.vcodec = s[2];
            if (std::regex_search(line, s, dim)) m.w = std::stoi(s[1]), m.h = std::stoi(s[2]);
            if (std::regex_search(line, s, fps)) m.fps = atof(s[1].str().c_str());
        } else if (m.acodec.empty()) {
            m.acodec = s[2];
            if (std::regex_search(line, s, hz)) m.sampleRate = std::stoi(s[1]);
        }
    }
    Type t = typeOf(in);
    if (t == Type::Image && !m.vcodec.empty()) m.type = Type::Image;
    else if (!m.vcodec.empty()) m.type = Type::Video;
    else if (!m.acodec.empty()) m.type = Type::Audio;
    m.ok = m.type != Type::Unknown;
    return m;
}
static std::string n(int v) { return std::to_string(v); }
static std::string secs(double v) {
    char b[32];
    snprintf(b, sizeof b, "%.3f", v);
    return b;
}
std::vector<std::string> buildArgs(const Media& m, const std::string& in, const std::string& out, const Options& o) {
    std::vector<std::string> a = {ffmpegPath(), "-hide_banner", "-nostdin", "-n", "-loglevel", "error", "-progress", "pipe:1", "-nostats"};
    auto add = [&](std::initializer_list<std::string> x) { a.insert(a.end(), x); };
    const std::string f = o.format;
    const bool imageOut = f == "png" || f == "jpg" || f == "webp" || f == "bmp" || f == "tiff" || f == "ico";
    const bool audioOut = f == "mp3" || f == "wav" || f == "flac" || f == "aac" || f == "ogg" || f == "m4a";
    const int q = std::clamp(o.quality, 0, 3);
    if (o.op == Op::Thumbnail) {
        double at = o.from >= 0 ? o.from : (m.duration > 0 ? m.duration * 0.1 : 0);
        add({"-ss", secs(at), "-i", in, "-map", "0:v:0", "-frames:v", "1"});
        if (f == "jpg") add({"-q:v", "2"});
        add({"-update", "1", out});
        return a;
    }
    if (o.from > 0 && !imageOut) add({"-ss", secs(o.from)});
    add({"-i", in});
    if (o.to > 0 && !imageOut) add({"-t", secs(o.to - std::max(0.0, o.from))});

    if (imageOut) {
        std::string vf;
        if (f == "ico") {
            int s = o.width > 0 ? std::min(o.width, 256) : 256;
            vf = "scale=" + n(s) + ":" + n(s) + ":force_original_aspect_ratio=decrease,format=rgba,pad=" + n(s) + ":" + n(s) +
                 ":(ow-iw)/2:(oh-ih)/2:color=black@0";
        } else if (o.width > 0) vf = "scale=" + n(o.width) + ":-2:flags=lanczos";
        if (f == "jpg" || f == "bmp") {
            // flatten transparency onto white
            std::string pre = vf.empty() ? "" : vf + ",";
            add({"-filter_complex", "[0:v:0]" + pre + "format=rgba,split[a][b];[a]drawbox=c=white:replace=1:t=fill[bg];[bg][b]overlay=format=auto,format=" +
                                        std::string(f == "jpg" ? "yuvj420p" : "bgr24")});
        } else {
            add({"-map", "0:v:0"});
            if (!vf.empty()) add({"-vf", vf});
        }
        add({"-frames:v", "1"});
        const int jq[] = {2, 4, 7, 12}, wq[] = {100, 90, 75, 55};
        if (f == "jpg") add({"-q:v", n(jq[q])});
        if (f == "webp") add({"-c:v", "libwebp", "-quality", n(wq[q])});
        if (f == "webp" && q == 0) add({"-lossless", "1"});
        add({"-update", "1", out});
        return a;
    }
    add({"-map_metadata", "0"});
    const int abr[] = {320, 256, 192, 128};
    const std::string ab = n(o.abitrate > 0 ? o.abitrate : abr[q]) + "k";
    if (audioOut) {
        add({"-map", "0:a:0", "-vn"});
        if (o.op == Op::Normalize) add({"-af", "loudnorm=I=-14:TP=-1.5:LRA=11", "-ar", "48000"});
        // keep the original stream when nothing would change it
        bool copy = o.op == Op::Convert && q == 0 && o.abitrate == 0 &&
                    ((f == "mp3" && m.acodec == "mp3") || (f == "flac" && m.acodec == "flac") ||
                     ((f == "m4a" || f == "aac") && m.acodec == "aac") || (f == "ogg" && m.acodec == "vorbis"));
        if (copy) add({"-c:a", "copy"});
        else if (f == "mp3") add({"-c:a", "libmp3lame", "-b:a", ab});
        else if (f == "wav") add({"-c:a", "pcm_s24le"});
        else if (f == "flac") add({"-c:a", "flac"});
        else if (f == "ogg" && o.abitrate == 0) { const int vq[] = {9, 7, 5, 4}; add({"-c:a", "libvorbis", "-q:a", n(vq[q])}); }
        else if (f == "ogg") add({"-c:a", "libvorbis", "-b:a", ab});
        else add({"-c:a", "aac", "-b:a", ab});
        add({out});
        return a;
    }
    if (f == "gif") {
        int fps = o.fps > 0 ? o.fps : 15, h = o.height > 0 ? o.height : 480;
        add({"-filter_complex", "[0:v:0]fps=" + n(fps) + ",scale=-2:'min(" + n(h) +
             ",ih)':flags=lanczos,split[a][b];[a]palettegen[p];[b][p]paletteuse", "-loop", "0", out});
        return a;
    }
    std::string vf;
    if (o.height > 0 && m.h > o.height) vf = "scale=-2:" + n(o.height) + ":flags=lanczos,";
    vf += "scale=trunc(iw/2)*2:trunc(ih/2)*2";
    const bool edited = o.op == Op::Compress || o.height > 0 || o.fps > 0 || o.vbitrate > 0 || o.from > 0 || o.to > 0 || q != 0;
    auto in_ = [](const std::string& c, std::initializer_list<const char*> l) {
        for (auto x : l) if (c == x) return true;
        return false;
    };
    // Stream copy when the container can hold the codec. HEVC is re-encoded for MP4/MOV (DaVinci Resolve compatibility).
    bool vcopy = !edited && (f == "mkv" || ((f == "mp4" || f == "mov") && in_(m.vcodec, {"h264", "mpeg4"})) ||
                             (f == "webm" && in_(m.vcodec, {"vp8", "vp9", "av1"})) || (f == "avi" && in_(m.vcodec, {"mpeg4", "mjpeg"})));
    bool acopy = o.abitrate == 0 && q == 0 && (f == "mkv" || ((f == "mp4" || f == "mov") && in_(m.acodec, {"aac", "mp3", "alac"})) ||
                 (f == "webm" && in_(m.acodec, {"opus", "vorbis"})) || (f == "avi" && in_(m.acodec, {"mp3", "ac3"})));
    add({"-map", "0:v:0", "-map", f == "avi" ? "0:a:0?" : "0:a?"});
    int kbps = o.vbitrate;
    if (o.targetMB > 0 && m.duration > 0) {
        double dur = (o.to > 0 ? o.to : m.duration) - std::max(0.0, o.from);
        kbps = std::max(80, (int)(o.targetMB * 8192 * 0.95 / std::max(1.0, dur)) - 128);
    }
    if (vcopy) add({"-c:v", "copy"});
    else {
        add({"-vf", vf});
        if (o.fps > 0) add({"-r", n(o.fps)});
        if (f == "webm") {
            const int crf[] = {18, 28, 34, 42};
            add({"-c:v", "libvpx-vp9", "-row-mt", "1", "-cpu-used", "4", "-crf", n(crf[q])});
            add({"-b:v", kbps ? n(kbps) + "k" : "0"});
        } else if (f == "wmv" || f == "avi") {
            add({"-c:v", f == "wmv" ? "wmv2" : "mpeg4"});
            const int qs[] = {2, 3, 5, 9};
            if (kbps) add({"-b:v", n(kbps) + "k"});
            else add({"-q:v", n(qs[q])});
        } else {
            const int crf[] = {16, 20, 25, 30};
            add({"-c:v", "libx264", "-preset", "medium"});
            if (kbps) add({"-b:v", n(kbps) + "k", "-maxrate", n(kbps) + "k", "-bufsize", n(kbps * 2) + "k"});
            else add({"-crf", n(crf[q])});
        }
        add({"-pix_fmt", "yuv420p"});
    }
    if (acopy) add({"-c:a", "copy"});
    else if (f == "webm") add({"-c:a", "libopus", "-b:a", n(o.targetMB > 0 ? 128 : std::min(256, o.abitrate ? o.abitrate : abr[q])) + "k", "-ac", "2"});
    else if (f == "avi") add({"-c:a", "libmp3lame", "-b:a", ab, "-ac", "2", "-ar", "48000"});
    else if (f == "wmv") add({"-c:a", "wmav2", "-b:a", ab, "-ac", "2", "-ar", "48000"});
    else add({"-c:a", "aac", "-b:a", o.targetMB > 0 ? "128k" : ab});
    if (f == "mp4" || f == "mov") add({"-movflags", "+faststart"});
    add({out});
    return a;
}
static void work(Job& j, const std::string& input, Options o) {
    if (ffmpegPath().empty()) throw std::runtime_error("FFmpeg is missing. Set its path in Settings.");
    if (!util::exists(input)) throw std::runtime_error("The input file no longer exists.");
    g_jobs.set(j, -1, "Reading file");
    Media m = probe(input);
    if (!m.ok) throw std::runtime_error("Not a readable media file.");
    const std::string f = o.format;
    bool imageOut = f == "png" || f == "jpg" || f == "webp" || f == "bmp" || f == "tiff" || f == "ico";
    bool audioOut = f == "mp3" || f == "wav" || f == "flac" || f == "aac" || f == "ogg" || f == "m4a";
    if (audioOut && m.acodec.empty()) throw std::runtime_error("This file has no audio track.");
    if (!audioOut && m.type == Type::Audio) throw std::runtime_error("An audio file cannot become " + f + ".");
    if (!audioOut && !imageOut && m.type == Type::Image) throw std::runtime_error("A still image cannot become a video.");
    if (imageOut && o.op != Op::Thumbnail && m.type != Type::Image) throw std::runtime_error("Use the thumbnail tool to get images from a video.");
    if (o.from >= 0 && m.duration > 0 && o.from >= m.duration) throw std::runtime_error("Start time is past the end of the file.");
    if (o.to > 0 && o.to <= std::max(0.0, o.from)) throw std::runtime_error("End time must be after the start time.");
    std::error_code ec;
    fs::create_directories(util::path(o.outDir), ec);
    if (ec) throw std::runtime_error("Cannot create the output folder.");
    const char* suffix = o.op == Op::Compress ? "_compressed" : o.op == Op::Thumbnail ? "_thumbnail" : o.op == Op::Normalize ? "_normalized" : "";
    fs::path base = util::path(o.outDir) / (util::path(input).stem().wstring() + util::widen(suffix) + util::widen("." + f));
    // Work in a temporary file, then move to a free name: originals are never overwritten.
    fs::path tmp = util::path(o.outDir) / util::widen(".nt_" + std::to_string((long long)std::chrono::steady_clock::now().time_since_epoch().count()) + "_" + std::to_string(j.id) + "." + f);
    double total = o.op == Op::Thumbnail || imageOut ? -1 : (o.to > 0 ? o.to : m.duration) - std::max(0.0, o.from);
    auto args = buildArgs(m, input, util::str(tmp), o);
    std::string cmdline;
    for (auto& s : args) cmdline += s + " ";
    util::log("ffmpeg: " + cmdline);
    std::string lastErr, speed;
    g_jobs.set(j, -1, "Converting");
    int code = util::run(args, [&](const std::string& l) {
        if (l.rfind("out_time=", 0) == 0) {
            double t = util::parseTime(l.substr(9));
            if (t >= 0 && total > 0) g_jobs.set(j, (float)std::min(0.99, t / total), "Converting" + (speed.empty() ? "" : "  \xC2\xB7  " + speed));
        } else if (l.rfind("speed=", 0) == 0) speed = l.substr(6);
        else if (l.find('=') == std::string::npos || l.find(' ') < l.find('=')) {
            lastErr = l;
            util::log("ffmpeg: " + l);
        }
    }, &j.cancel);
    auto size = fs::file_size(tmp, ec);
    if (j.cancel || code != 0 || ec || size == 0) {
        fs::remove(tmp, ec);
        if (j.cancel) return;
        throw std::runtime_error(lastErr.empty() ? "FFmpeg failed. See the log." : lastErr);
    }
    std::string final = util::uniquePath(util::str(base));
    std::string why;
    if (!util::moveFile(tmp, util::path(final), &why)) throw std::runtime_error("Could not save the output file. " + why);
    std::string status = "Done  \xC2\xB7  " + util::fmtSize((double)size);
    if (o.targetMB > 0 && size > o.targetMB * 1048576 * 1.02) status += "  (above the target size)";
    {
        std::lock_guard<std::mutex> l(g_jobs.mx);
        j.output = final, j.progress = 1, j.status = status;
    }
    g_jobs.addHistory({util::str(util::path(final).filename()), final, input, "Conversion", ""});
}
void start(const std::string& input, const Options& o) {
    const char* op[] = {"Convert", "Compress", "Thumbnail", "Normalize"};
    g_jobs.add(Kind::Convert, util::str(util::path(input).filename()), std::string(op[(int)o.op]) + " to " + o.format,
               [input, o](Job& j) { work(j, input, o); });
}
}
