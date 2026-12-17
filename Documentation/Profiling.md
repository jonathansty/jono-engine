# Profiling with Tracy

The engine is instrumented with [Tracy](https://github.com/wolfpld/tracy) (client v0.15.0, `External/tracy` submodule).
The client is compiled into every configuration with `TRACY_ENABLE` and `TRACY_ON_DEMAND` (see `LibTracy` in
`dependencies.lua`): nothing is recorded until a viewer connects, so running without a viewer costs almost nothing.

## Get the viewer
The viewer must be the same version as the client. `Tools/GetTracyViewer.cmd` downloads the matching Windows release
into `build/tools/tracy-0.15.0/` (`Tools/GetTracyViewer.cmd run` also starts it). Manual download:
<https://github.com/wolfpld/tracy/releases/tag/v0.15.0> (`windows-0.15.0.zip`). The manual (`tracy.pdf`) is on the same page.

## Take a capture
1. Start `tracy-profiler.exe`.
2. Start the engine (Editor or a game). It shows up in the viewer's client list (UDP broadcast, port 8086); click it, or
   type `127.0.0.1` and press Connect. Allow it through the Windows firewall if asked.
3. Let it run over the part you care about, then press **Stop** (or close the connection). Save with the disk icon to
   get a `.tracy` file you can reopen later.
4. Run both as administrator to also get context switches and CPU sampling (Windows ETW needs it).

Headless capture: `tracy-capture.exe -a 127.0.0.1 -o capture.tracy -s 10` records 10 seconds.

## What you will see
- **Frames**: the main thread marks the main frame set (`JONO_FRAME()` in `EngineLoop.cpp`). The graphics thread marks a
  secondary set called `Graphics`. Building the render frame snapshot on the main thread (`GraphicsThread::sync`) is a
  third, discontinuous set called `BuildFrame`: pick it in the frame set dropdown to see its own timings and histogram.
- **Threads**: `MainThread`, `GraphicsThread` and `TaskThread N` (enkiTS workers).
- **GPU**: a GPU row called `Graphics queue` with one zone per `GPU_SCOPED_EVENT` (`graphics/Perf.cpp`). The zones come
  from RHI timestamp pools, one per frame in flight (256 zones per frame at most), and show up a few frames late, once the
  GPU has finished the frame. Tracy matches GPU and CPU time from one timestamp taken at start-up (`Perf::initialize`)
  and does not recalibrate later, so in a very long capture the GPU row can drift a little against the CPU rows.
  A frame only records GPU zones when a viewer was connected at its start.

## Instrumenting code
Use the macros in `core/Core.h` (they compile to nothing without `TRACY_ENABLE`):

| Macro | Tracy | Notes |
|---|---|---|
| `JONO_EVENT()` / `JONO_EVENT("Name")` | `ZoneNamedN` | Scoped CPU zone. No name = function name. Name must be a string literal. |
| `JONO_EVENT_DYNAMIC(name)` | `ZoneTransientN` | Runtime name (copied). Slower; use when the name is built at runtime. |
| `JONO_THREAD("Name")` | `tracy::SetThreadName` | Call once at the top of a thread. Also sets the OS thread description. |
| `JONO_FRAME()` / `JONO_FRAME("Name")` | `FrameMark` / `FrameMarkNamed` | End of a frame. Name must be a string literal. |
| `JONO_FRAME_START(name)` / `JONO_FRAME_END(name)` | `FrameMarkStart` / `FrameMarkEnd` | Brackets one piece of work as its own frame set. Pass the same `static constexpr char[]` to both. |
| `GPU_SCOPED_EVENT(&ctx, name)` (`graphics/Perf.h`) | `ZoneTransientN` + GPU zone | Graphics thread only, between `Perf::begin_frame`/`end_frame`. Also a debug label (RenderDoc). `name` must outlive the scope. |

To build without the profiler, remove `TRACY_ENABLE` from `LibTracy.Defines` and regenerate.
