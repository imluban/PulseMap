# PulseMap repository notes

- PulseMap application source is C (`main.c`).
- SDL3 and SDL_ttf are third-party dependencies; their vendor folders are marked `linguist-vendored` in `.gitattributes`.
- The uploaded project contained SDL_ttf build outputs but not its source distribution. To keep this repository buildable for the configured Android target, this package retains the matching arm64 `libSDL3_ttf.so` from the existing project build and registers it as an ndk-build prebuilt module.
- The included `SDL_ttf.h` is a compatibility header declaring only the SDL_ttf 3.2.2 API calls used by PulseMap. It is not the full upstream header.
- The Android Gradle configuration is restricted to `arm64-v8a`; other ABIs require the corresponding SDL_ttf runtime library.
- For a fully source-reproducible build, replace the prebuilt SDL_ttf runtime and compatibility header with the official SDL_ttf 3.2.2 Android source/development package and its complete upstream headers.
- The project uses ndk-build (`app/jni/Android.mk`); the obsolete app-level CMake file was removed.
