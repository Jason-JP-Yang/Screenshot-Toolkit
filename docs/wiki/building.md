# Building and running

[Wiki](README.md)

Screenshot Toolkit is a single native Win32 program written in C++20, with no third-party dependencies. Rendering uses DirectComposition and Direct3D 11, images go through WIC, downloads through WinHTTP, and the long-image work is plain C++ with SSE2. It builds and runs on Windows only.

## Requirements

Windows 10 or 11 x64 with:

- Visual Studio 2022 or later, or the Build Tools, with the **Desktop development with C++** workload (MSVC and a current Windows SDK)
- CMake 3.21 or later and Ninja (the copies installed with Visual Studio work)
- Git, which is used to stamp each build with its commit

## Building

From the repository root:

```powershell
scripts\build.cmd Release
```

The script locates the newest Visual Studio installation with `vswhere`, sets up its x64 environment, configures `build\Release` with Ninja, and builds `build\Release\ScreenshotToolkit.exe`. Pass `Debug` instead of `Release` for an unoptimized build in `build\Debug`.

Configuring also writes `compile_commands.json`, so clangd, VS Code, and CLion pick up the project without extra setup. Visual Studio can open the folder directly as a CMake project.

### What happens during a build

1. `scripts/version.cmake` runs on every build and writes two files under `build/<config>/generated/`: a header with the version name and build number, and a source file with the build time in UTC. Each file is only rewritten when its content changes, so only a new commit triggers a recompile.
2. `sstk_iconbake` is built and run. It draws the icon with the same code the program uses for its other graphics and writes `app.ico`, which `res/app.rc` embeds. There is no image file to keep in sync.
3. The program is linked, with link-time code generation in Release builds. The graphics, imaging, shell, and networking DLLs are delay-loaded, so the service, which runs from the same executable, never loads them.

### Version names

Builds are named `vX.Y.Z[-dev]-<commit>`, for example `v1.1.0-dev-1a2b3c4d`. The `dev` part is dropped only when `HEAD` is exactly the commit tagged `vX.Y.Z`. Versions before 1.0.0 were betas and end in `-beta`. The build number is the count of commits leading to `HEAD`, and installed copies only ever [update](service-and-updates.md#updating) to a higher one.

A build made before a commit carries the previous commit's name, so build once more after committing when the name matters.

## Running a development build

Only one copy can run in a session, so stop the installed one first. A copy stopped this way stays stopped, and the service won't restart it.

```powershell
& "$env:ProgramFiles\Screenshot Toolkit\ScreenshotToolkit.exe" --quit
```

```powershell
.\build\Release\ScreenshotToolkit.exe --run
```

A build started with `--run` behaves like the installed program, except that it doesn't have UI Access. Its thumbnails stay below Start and Task View, and its hooks don't see keys pressed while an administrator window has focus. To test either of those, install the build with `--install` instead, and set `AutoUpdate=0` in settings.ini while you do, so that a newer release doesn't replace it.

When you are done, stop the development build with `--quit` and start the installed one again with **Quick Restart** in its About window, or by signing out and back in.

### Environment variables

| Variable | Effect |
|---|---|
| `SSTK_TRACE` | Appends timings and lifecycle events to `%TEMP%\ScreenshotToolkit.log` |
| `SSTK_GALLERY_DIR` | Saves screenshots to a different folder, overriding `settings.ini`, so test shots stay out of your own |
| `SSTK_DEBUG_VISIBLE` | Makes the thumbnails visible to screen recorders and frame-capture tools. Screenshots then include the thumbnails too, so don't use it for builds other people will run |

```powershell
$env:SSTK_TRACE = '1'; $env:SSTK_GALLERY_DIR = "$env:TEMP\sstk-shots"; .\build\Release\ScreenshotToolkit.exe --run
```
