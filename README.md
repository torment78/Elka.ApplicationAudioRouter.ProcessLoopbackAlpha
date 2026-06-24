# Elka Application Audio Router - Process Loopback Alpha

Elka Application Audio Router is a Windows desktop alpha for routing audio from individual running applications into a chosen multichannel output. It is the no-extra-driver feasibility build: it uses Windows process loopback capture, then mixes the captured streams into channel slots that can be sent to a WASAPI or ASIO output.

This is test software. It is meant to prove the user-space process-loopback path before deciding whether the project needs a deeper APO or virtual-driver design.

## What It Does

- Lists active Windows audio processes exposed through process loopback capture.
- Lets each router window feed one selected output endpoint.
- Supports WASAPI render endpoints and ASIO drivers in the same output picker.
- Caps WASAPI routing to the channel count reported by the endpoint, up to 8 channels.
- Supports ASIO output maps up to 512 channels when the driver exposes them.
- Maps each source as mono to one output channel or stereo to an output pair.
- Shows active route meters and output channel meters.
- Persists the selected output and route layout between app launches.
- Allows multiple copies of the router app to run at the same time for separate output groups.

## How It Works

The app has two layers:

- `Elka.ApplicationAudioRouter.ProcessLoopbackAlpha.App` is the WPF user interface. It shows live audio sessions, output devices, route rows, channel assignment, meters, and saved settings.
- `Elka.ApplicationAudioRouter.ProcessLoopbackAlpha.Engine` is the native Windows audio bridge. It captures process loopback streams, resamples/aligns them into the active output clock, mixes them into the chosen channel map, and renders to WASAPI or ASIO.

The alpha uses process loopback as a tap. It copies audio from the selected process path; it does not take exclusive ownership of that app's original Windows playback route. If the original app is still audible on its normal endpoint, you can hear both the original and the routed copy.

For a final version that must intercept app PCM before the Windows Audio Engine mixes it, or prevent the original endpoint playback path, the project likely moves into APO or virtual-driver territory.

## Output Backends

### WASAPI

WASAPI output uses the selected render endpoint in shared mode. For practical testing, keep the Windows speaker configuration set to the intended channel layout, for example 7.1 when testing 8-channel routing.

### ASIO

ASIO drivers are discovered from `HKLM\SOFTWARE\ASIO` and loaded by CLSID. The engine uses the driver-reported sample rate and buffer sizes instead of forcing a fixed rate. Channel count follows the ASIO driver output count, up to the app limit of 512 channels.

## Persistence

Settings are saved when the app closes and restored on the next launch:

```text
%AppData%\ElkaSoft\ProcessLoopbackRouterAlpha\settings.json
```

The app restores the selected output and route rows, but it does not auto-start audio routing. Press `Start` after launch when you are ready to route audio.

## Requirements

- Windows 10 2004 or newer recommended for process loopback capture.
- x64 Windows.
- .NET 8 Desktop Runtime installed on the machine.
- Visual Studio 2026 / MSBuild with the C++ desktop toolchain to build from source.
- Optional: an ASIO driver if you want ASIO output.

## Running The Alpha Release

Download the `win-x64-framework-dependent.exe` release asset and run it from any folder. The exe is published as a framework-dependent single-file app, so the native engine DLL and app metadata are bundled into the exe.

A zip asset is also provided for people who prefer downloading a compressed package. It contains the same runnable exe.

## Building From Source

Open this solution in Visual Studio:

```text
Elka.ApplicationAudioRouter.ProcessLoopbackAlpha.slnx
```

Build as:

```text
Release | x64
```

The native engine project copies its DLL into the WPF app output folder as part of the build.

## Publishing The Single-File Exe

Build `Release | x64` first, then publish the WPF app as framework-dependent single-file:

```powershell
dotnet publish .\Elka.ApplicationAudioRouter.ProcessLoopbackAlpha.App\Elka.ApplicationAudioRouter.ProcessLoopbackAlpha.App.csproj -c Release -r win-x64 --self-contained false -p:Platform=x64 -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true -p:DebugType=embedded
```

## Current Alpha Limits

- Browser tabs may not appear as separate sources because browsers split and combine audio work across child processes.
- Process loopback is a duplicate/tap path, not a true pre-mixer app-audio redirect.
- WASAPI is intentionally conservative and capped at 8 channels for this alpha.
- The routing engine is still being tested for latency, buffer behavior, and driver compatibility.
- Public API, UI layout, and saved settings format may change while this remains alpha software.
