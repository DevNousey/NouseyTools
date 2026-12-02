#pragma once
#include "../utils/util.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <deque>
#include <condition_variable>

struct Settings {
    std::string downloadDir, outputDir, ffmpeg, ytdlp;
    int parallelDownloads = 3, parallelConversions = 1, accent = 0;
    bool browserCookies = false, animations = true;
    int cookieBrowser = 0; // 0 firefox, 1 edge, 2 chrome
    void load();
    void save() const;
};

enum class Kind { Download, Convert, Info };
enum class State { Queued, Running, Done, Error, Cancelled };

struct Job {
    int id = 0;
    Kind kind = Kind::Convert;
    // guarded by Jobs::mx
    State state = State::Queued;
    float progress = 0; // 0..1, <0 = unknown
    std::string title, detail, status, output;
    volatile bool cancel = false;
    std::function<void(Job&)> work;
};
using JobPtr = std::shared_ptr<Job>;

struct HistoryEntry {
    std::string title, path, source, type, date;
    double size = 0;
};

class Jobs {
public:
    std::mutex mx;
    std::vector<JobPtr> list;
    std::vector<HistoryEntry> history;
    std::atomic<int> maxDownloads{3}, maxConversions{1};
    void start();
    void stop();
    JobPtr add(Kind k, const std::string& title, const std::string& detail, std::function<void(Job&)> work);
    void cancel(const JobPtr& j);
    void clearFinished(Kind k);
    void set(Job& j, float progress, const std::string& status);
    void addHistory(HistoryEntry e);
    void removeHistory(size_t i);
    void clearHistory();
    int active();
private:
    std::thread dispatcher;
    std::vector<std::thread> workers;
    std::condition_variable cv;
    std::atomic<bool> quit{false};
    int running[3] = {0, 0, 0}, nextId = 1;
    void loop();
    void loadHistory();
    void saveHistory();
};
extern Settings g_settings;
extern Jobs g_jobs;
