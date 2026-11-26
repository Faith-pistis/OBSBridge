# OBS Bridge

A VST3 effect for the end of your master chain. It passes audio through untouched and plays a copy out of a second Windows audio device. OBS captures that device. FL Studio keeps running on Focusrite USB ASIO the whole time.

ASIO talks to the interface directly and skips the Windows mixer, so OBS never sees the DAW's audio. This plugin opens its own shared-mode WASAPI stream on a different device and sends the mix there. The DAW and that device run on separate clocks, so the plugin buffers about 40 ms and adjusts playback speed by a tiny amount (at most 0.5%) to keep the two in step. You won't hear it, and the buffer never creeps or runs dry over a long stream.

## What you need

A device for the plugin to send to. The cleanest choice is VB-CABLE, a free virtual audio cable from vb-audio.com. It shows up as "CABLE Input" (where the plugin plays) and "CABLE Output". If you'd rather not install anything, any spare Windows output works, such as your monitor's HDMI audio or the onboard Realtek. Avoid picking the Focusrite's own Windows device while FL holds it in ASIO.

## Build

The easy way, with no compiler on your PC: push this folder to a GitHub repo. The included workflow builds on GitHub's Windows machines. Open the Actions tab, open the latest run, and download the `OBS-Bridge-VST3-Windows` artifact.

To build locally, install Visual Studio 2022 (the "Desktop development with C++" workload) and CMake, then run:

```
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

The first configure downloads JUCE 8.0.4. The plugin ends up in `build/OBSBridge_artefacts/Release/VST3/OBS Bridge.vst3`.

## Install

Copy `OBS Bridge.vst3` (it's a folder) into `C:\Program Files\Common Files\VST3\`. In FL Studio, open Options > Manage plugins and run a scan.

## Use

1. In FL's mixer, put OBS Bridge in the last slot of the Master track, after your limiter.
2. Open the plugin. Leave the driver on "Windows Audio" and choose "CABLE Input" (or your spare output) under "Send to". Click Connect.
3. In OBS, add a source: Audio Output Capture, device "CABLE Input". The meter should move when FL plays.
4. Mute or remove OBS's Desktop Audio if it doubles up with anything.

The plugin saves the device in your FL project and reconnects when you open it again.

## Controls

Send level trims only what goes to OBS, so you can keep the stream quieter than your monitors. Send on mutes the stream feed without bypassing anything. Buffer (ms) sets how much audio sits between the two clocks. 40 ms is a safe default; raise it if the status line shows dropouts, lower it to tighten sync. OBS lets you offset the audio source (Advanced Audio Properties > Sync Offset) if you need to line it up with a camera.

## Notes

The status line shows the device, its sample rate, the current buffer, and a dropout count when there are any. If FL runs at 44.1 kHz and the cable at 48 kHz, the plugin resamples. Setting both to the same rate (CABLE's rate is in Windows Sound settings > Recording > CABLE Output > Properties > Advanced) avoids that.

Each instance opens its own device, so use one instance per destination.
