# NouseyTools

**A Windows media suite for editors.** Download, convert, compress, and edit in one app.

![NouseyTools screenshot]([https://i.imgur.com/MgSR6Yw.jpeg](https://i.imgur.com/Tl6rK2O.png))

## ✨ Features

- ⬇️ **Downloader**: YouTube, TikTok and Instagram links, one per line for batches. Video up to 2160p, MP3, or cover image.
- 🔄 **Converter**: video, audio and images in common formats, with trim, resolution, frame rate and bitrate.
- 🗜️ **Compressor**: shrink videos by quality level or aim for a target file size.
- 🖼️ **Image tools**: resize and convert pictures, or grab a thumbnail from a video.
- 🎧 **Audio tools**: extract audio from clips or normalize loudness.
- 📋 **Queue and history**: batch jobs with live progress and a searchable history.
- 🔒 Your original files are never overwritten.

## 📦 Download

Get the latest version under **[Releases](https://github.com/DevNousey/NouseyTools/releases)**.

1. Unzip `NouseyTools-App.zip`.
2. Start `NouseyTools.exe`.

Requires Windows 10 or 11 (64-bit).

## ⚠️ Notes

- 🌐 On first start, the app downloads yt-dlp, Deno and FFmpeg (a few hundred MB). An internet connection is required.
- 🛡️ The app is not code-signed, so Windows SmartScreen may warn you. Choose **More info** → **Run anyway**.
- ✅ Only download content you have permission to use.
- 🚫 Not affiliated with YouTube, TikTok or Instagram.

## 🛠️ Build from source

Requires Visual Studio 2022 and CMake. Run `build.bat`, or:

```
cmake -S . -B build
cmake --build build --config Release
```

Command line:

```
NouseyTools.exe --convert <file> <format> <output folder>
NouseyTools.exe --download <url> <output folder> [0=Video 1=MP3 2=Cover]
```

## 👤 Credits

Made by **[DevNousey](https://github.com/DevNousey)**. Built with Dear ImGui, FFmpeg, yt-dlp and Deno.

## 📄 License

NouseyTools License (non-commercial, attribution required). See [LICENSE](LICENSE). Third-party components keep their own licenses.
