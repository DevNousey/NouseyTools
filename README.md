# NouseyTools

## Starten
`NouseyTools.exe` doppelklicken. Beim ersten Start werden fehlende Komponenten
(yt-dlp, Deno, FFmpeg, zusammen ueber 200 MB) von GitHub nach
`%LOCALAPPDATA%\NouseyTools\bin` geladen. Dafuer ist Internet noetig.

## Weitergeben
Nur `NouseyTools.exe` weitergeben. Der Quellcode steckt nicht darin.

## Daten
Einstellungen, Verlauf und Log: `%LOCALAPPDATA%\NouseyTools`
Standardordner: `Downloads\NouseyTools` und `Videos\NouseyTools`

## Selbst bauen
Visual Studio 2022 + CMake: `source\build.bat`.
Cross-Build unter Linux: `cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=toolchain.cmake`
(So wurde die EXE gebaut. Der MSVC-Build ist nicht getestet.)

## Kommandozeile
    NouseyTools.exe --convert <datei> <format> <zielordner>
    NouseyTools.exe --download <url> <zielordner> [0=Video 1=MP3 2=Cover]

## Grenzen
- Reine Foto-Posts (Instagram, TikTok-Slideshows) kann yt-dlp meist nicht laden.
  "Cover image" speichert das Vorschaubild.
- Kein Installer, kein File Organizer, kein eigener Metadata Viewer.

## Credits
Made by Nousey, TikTok [@nousey.vfx](https://www.tiktok.com/@nousey.vfx), GitHub [DevNousey](https://github.com/DevNousey)
