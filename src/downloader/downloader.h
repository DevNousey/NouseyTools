#pragma once
#include "../core/app.h"
namespace dl {
enum Mode { Video = 0, Mp3 = 1, Image = 2 };
struct Request { std::string url; Mode mode = Video; int maxHeight = 0; std::string dir; };
struct Info {
    bool loading = false, ok = false;
    std::string url, title, uploader, site, error;
    double duration = -1;
    std::vector<int> heights;
};
std::string ytdlpPath();
std::string denoPath();
bool validUrl(const std::string& u);
std::string detectSite(const std::string& u);
void start(const Request& r);
void fetchInfo(const std::string& url);
Info info();
void updateComponents(); // downloads / updates yt-dlp and deno, installs FFmpeg if missing
}
