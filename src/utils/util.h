#pragma once
#include <string>
#include <vector>
#include <functional>
#include <filesystem>
namespace fs = std::filesystem;
namespace util {
std::wstring widen(const std::string& s);
std::string narrow(const std::wstring& s);
fs::path path(const std::string& s);
std::string str(const fs::path& p);
fs::path exeDir();
fs::path dataDir();              // %LOCALAPPDATA%\NouseyTools
fs::path userDir(const char* sub); // %USERPROFILE%\sub
void log(const std::string& msg);
bool exists(const std::string& p);
// Renames a file, retrying while a virus scanner or indexer still holds it; copies as a last resort.
bool moveFile(const fs::path& from, const fs::path& to, std::string* error = nullptr);
void openUrl(const char* url);
std::string uniquePath(const std::string& p);
std::string fmtSize(double bytes);
std::string fmtTime(double secs);
double parseTime(const std::string& s); // "1:02:03.5" -> seconds, -1 if invalid
// Runs a process without a window. Every output line (split on \n or \r) goes to onLine.
// Setting *cancel kills the whole process tree. Returns exit code, -1 if it could not start.
int run(const std::vector<std::string>& args, const std::function<void(const std::string&)>& onLine,
        const bool volatile* cancel = nullptr);
std::vector<std::string> openFiles(void* hwnd);
std::string pickFolder(void* hwnd, const std::string& start);
void reveal(const std::string& file);
void openFolder(const std::string& dir);
std::string clipboard();
}
