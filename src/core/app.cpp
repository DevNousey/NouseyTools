#include "app.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <algorithm>
#include <ctime>
using nlohmann::json;
Settings g_settings;
Jobs g_jobs;

static bool writeAtomic(const fs::path& p, const std::string& s) {
    fs::path tmp = p;
    tmp += L".tmp";
    {
        std::ofstream f(tmp, std::ios::binary);
        if (!(f << s)) return false;
    }
    return util::moveFile(tmp, p);
}

void Settings::load() {
    downloadDir = util::str(util::userDir("Downloads") / L"NouseyTools");
    outputDir = util::str(util::userDir("Videos") / L"NouseyTools");
    try {
        std::ifstream f(util::dataDir() / L"settings.json", std::ios::binary);
        if (f) {
            json j = json::parse(f);
            downloadDir = j.value("downloadDir", downloadDir);
            outputDir = j.value("outputDir", outputDir);
            ffmpeg = j.value("ffmpeg", "");
            ytdlp = j.value("ytdlp", "");
            parallelDownloads = std::clamp(j.value("parallelDownloads", 3), 1, 6);
            parallelConversions = std::clamp(j.value("parallelConversions", 1), 1, 4);
            accent = std::clamp(j.value("accent", 0), 0, 2);
            animations = j.value("animations", true);
            browserCookies = j.value("browserCookies", false);
            cookieBrowser = std::clamp(j.value("cookieBrowser", 0), 0, 2);
        }
    } catch (const std::exception& e) { util::log(std::string("settings: ") + e.what()); }
}
void Settings::save() const {
    json j = {{"downloadDir", downloadDir}, {"outputDir", outputDir}, {"ffmpeg", ffmpeg}, {"ytdlp", ytdlp},
              {"parallelDownloads", parallelDownloads}, {"parallelConversions", parallelConversions},
              {"accent", accent}, {"animations", animations}, {"browserCookies", browserCookies}, {"cookieBrowser", cookieBrowser}};
    if (!writeAtomic(util::dataDir() / L"settings.json", j.dump(2, ' ', false, json::error_handler_t::replace)))
        util::log("settings: save failed");
}

void Jobs::start() {
    loadHistory();
    dispatcher = std::thread([this] { loop(); });
}
void Jobs::stop() {
    {
        std::lock_guard<std::mutex> l(mx);
        quit = true;
        for (auto& j : list) j->cancel = true;
    }
    cv.notify_all();
    if (dispatcher.joinable()) dispatcher.join();
    for (auto& t : workers) t.join();
    workers.clear();
}
JobPtr Jobs::add(Kind k, const std::string& title, const std::string& detail, std::function<void(Job&)> work) {
    auto j = std::make_shared<Job>();
    j->kind = k, j->title = title, j->detail = detail, j->status = "Waiting", j->work = std::move(work);
    {
        std::lock_guard<std::mutex> l(mx);
        j->id = nextId++;
        list.push_back(j);
    }
    cv.notify_all();
    return j;
}
void Jobs::cancel(const JobPtr& j) {
    std::lock_guard<std::mutex> l(mx);
    j->cancel = true;
    if (j->state == State::Queued) j->state = State::Cancelled, j->status = "Cancelled";
}
void Jobs::clearFinished(Kind k) {
    std::lock_guard<std::mutex> l(mx);
    std::erase_if(list, [&](const JobPtr& j) { return j->kind == k && j->state != State::Queued && j->state != State::Running; });
}
void Jobs::set(Job& j, float p, const std::string& s) {
    std::lock_guard<std::mutex> l(mx);
    j.progress = p, j.status = s;
}
int Jobs::active() {
    std::lock_guard<std::mutex> l(mx);
    return (int)std::count_if(list.begin(), list.end(), [](const JobPtr& j) {
        return j->kind != Kind::Info && (j->state == State::Queued || j->state == State::Running);
    });
}
void Jobs::loop() {
    std::unique_lock<std::mutex> l(mx);
    while (!quit) {
        for (auto& j : list) {
            if (j->state != State::Queued) continue;
            int k = (int)j->kind;
            int lim = j->kind == Kind::Download ? maxDownloads.load() : j->kind == Kind::Convert ? maxConversions.load() : 2;
            if (running[k] >= lim) continue;
            running[k]++;
            j->state = State::Running, j->status = "Starting";
            workers.emplace_back([this, j, k] {
                try {
                    j->work(*j);
                } catch (const std::exception& e) {
                    util::log(std::string("job: ") + e.what());
                    std::lock_guard<std::mutex> g(mx);
                    j->state = State::Error, j->status = e.what();
                }
                {
                    std::lock_guard<std::mutex> g(mx);
                    if (j->cancel) j->state = State::Cancelled, j->status = "Cancelled";
                    else if (j->state == State::Running) j->state = State::Done;
                    running[k]--;
                }
                cv.notify_all();
            });
        }
        cv.wait_for(l, std::chrono::milliseconds(200));
    }
}
void Jobs::addHistory(HistoryEntry e) {
    std::error_code ec;
    auto sz = fs::file_size(util::path(e.path), ec);
    e.size = ec ? 0 : (double)sz;
    time_t t = time(nullptr);
    char b[32];
    strftime(b, sizeof b, "%d.%m.%Y %H:%M", localtime(&t));
    e.date = b;
    std::lock_guard<std::mutex> l(mx);
    history.insert(history.begin(), e);
    if (history.size() > 500) history.resize(500);
    saveHistory();
}
void Jobs::removeHistory(size_t i) {
    std::lock_guard<std::mutex> l(mx);
    if (i < history.size()) history.erase(history.begin() + i), saveHistory();
}
void Jobs::clearHistory() {
    std::lock_guard<std::mutex> l(mx);
    history.clear();
    saveHistory();
}
void Jobs::loadHistory() {
    try {
        std::ifstream f(util::dataDir() / L"history.json", std::ios::binary);
        if (!f) return;
        for (auto& j : json::parse(f))
            history.push_back({j.value("title", ""), j.value("path", ""), j.value("source", ""),
                               j.value("type", ""), j.value("date", ""), j.value("size", 0.0)});
    } catch (const std::exception& e) { util::log(std::string("history: ") + e.what()); }
}
void Jobs::saveHistory() {
    json a = json::array();
    for (auto& h : history)
        a.push_back({{"title", h.title}, {"path", h.path}, {"source", h.source}, {"type", h.type}, {"date", h.date}, {"size", h.size}});
    writeAtomic(util::dataDir() / L"history.json", a.dump(1, ' ', false, json::error_handler_t::replace));
}
