# Keythock

An independent native Windows keyboard and mouse sound application inspired by Thock.

Hayyoth’s keyboard sounded so good in his terminal video that it inspired Keythock’s default sound pack. [Hear the original recording on YouTube](https://www.youtube.com/watch?v=WLih6RtW_hE).

## Development status

The initial implementation includes physical Raw Input, two independent single-voice audio groups, deterministic hold ownership, XAudio2.8 playback, an offline sound bank, read-only Mechvibes import, a native visual mapping editor, persisted settings, and portable client packaging. Older Windows runtime verification remains in development.

## Build

Requires CMake 3.20+ and MSVC with a Windows SDK. The initial local presets use the installed VS 2019 v142 toolchain. On Windows, select one of `win-x64-release`, `win-x64-debug`, `win-x86-release`, `win-x86-debug`:

```powershell
cmake --preset win-x64-release
cmake --build --preset win-x64-release
ctest --preset win-x64-release --output-on-failure
```

Builds are offline; the decoder and JSON libraries are included in `third_party/`.

Keythock ships with one Hayyoth keyboard and mouse preset at `assets/skins/default/skin.json`. Its audio files are in the same skin folder. **Open Skin** opens that preset in the editor, and **Use Default Sounds** loads its saved settings. The app falls back to local Mechvibes packs or synthetic clicks if the preset is unavailable.

For a tested portable client ZIP, run `scripts/build-client.ps1` (pass `-CMake` if needed). It builds, tests the bundled preset and any locally installed Hayyoth fixtures, then creates a timestamped ZIP and SHA256 file under `dist/`.

Single-click or double-click the tray icon to open **Settings**. To edit a skin, click **Skin Editor** in Settings.

Keythock follows the Windows display language by default. Choose **Language** in Settings to switch languages immediately. The portable ZIP includes the UTF-8 translation files under `assets/locales/` next to the executable. For translation edits, use `en.json` as the key reference. Missing translations fall back to English.

## Make a skin

1. Click **Skin Editor** in Settings. Choose **New Skin** to create `skin.json` in a dedicated folder under the portable client's `assets/skins` directory.
2. Use **Import Audio** or drag files into the Sound Library. To assign a file directly, drag it onto a key.
3. Select an audio asset in the Sound Library. Click one key or drag a selection rectangle. Hold Ctrl to add keys to the selection or toggle an individual key.
4. Choose **Press**, **Release**, or **Repeat Sound**, then click **Apply to Selection**. To use a file as a group default, click the corresponding default button. Green keys have overrides and blue keys are selected. **Reset Selected Keys** clears per-key overrides. **Reset Entire Skin** also resets both groups’ default sounds and repeat settings.
5. **Save and Apply** validates the manifest before writing it and activates the skin.

## Privacy

Keythock does not record typed text or input history. Physical key identifiers and current held-state are transient, used only to pick and schedule audio. There is no networking or telemetry in the application.
