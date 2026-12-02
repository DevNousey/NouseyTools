#pragma once
#include "../core/app.h"
namespace conv {
enum class Type { Video, Audio, Image, Unknown };
enum class Op { Convert, Compress, Thumbnail, Normalize };
struct Media {
    bool ok = false;
    Type type = Type::Unknown;
    std::string vcodec, acodec, raw;
    int w = 0, h = 0, sampleRate = 44100;
    double duration = -1, fps = 0;
};
struct Options {
    Op op = Op::Convert;
    std::string format = "mp4"; // target extension
    int quality = 0;            // 0 best, 1 high, 2 balanced, 3 small
    int height = 0;             // video: max height, 0 = keep
    int width = 0;              // image: target width, 0 = keep
    int fps = 0, vbitrate = 0, abitrate = 0; // kbit/s, 0 = auto
    double from = -1, to = -1;  // trim in seconds
    double targetMB = 0;        // compressor target size
    std::string outDir;
};
std::string ffmpegPath();
Type typeOf(const std::string& path);
Media probe(const std::string& path);
std::vector<std::string> buildArgs(const Media& m, const std::string& in, const std::string& out, const Options& o);
void start(const std::string& input, const Options& o);
}
