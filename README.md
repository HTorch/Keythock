# Keythock

An independent native Windows keyboard and mouse sound application inspired by Thock.

Hayyoth’s keyboard sounded so good in his terminal video that it inspired Keythock’s default sound pack. [Hear the original recording on YouTube](https://www.youtube.com/watch?v=WLih6RtW_hE).

## Development status

The initial implementation includes physical Raw Input, independent keyboard and mouse audio with bounded keyboard voices, deterministic hold ownership, XAudio2.8 playback, an offline sound bank, read-only Mechvibes import, a native visual mapping editor, persisted settings, and portable client packaging. Older Windows runtime verification remains in development.

## Build

Requires CMake 3.20+ and MSVC with a Windows SDK. The initial local presets use the installed VS 2019 v142 toolchain. On Windows, select one of `win-x64-release`, `win-x64-debug`, `win-x86-release`, `win-x86-debug`:

```powershell
cmake --preset win-x64-release
cmake --build --preset win-x64-release
ctest --preset win-x64-release --output-on-failure
```

Builds are offline; the decoder and JSON libraries are included in `third_party/`.

Keythock ships with one Hayyoth keyboard and mouse preset at `assets/soundpacks/default/soundpack.json`. Its audio files are in the same sound pack folder. **Open Sound Pack** opens that preset in the editor, and **Use Default Sounds** loads its saved settings. Existing sound packs using `skin.json` and the old `skin` setting remain supported. The app falls back to local Mechvibes packs or synthetic clicks if the preset is unavailable.

For a tested portable client ZIP, run `scripts/build-client.ps1` (pass `-CMake` if needed). It builds, tests the bundled preset and any locally installed Hayyoth fixtures, then creates a timestamped ZIP and SHA256 file under `dist/`.

Single-click or double-click the tray icon to open **Settings**. To edit a sound pack, click **Sound Pack Editor** in Settings.

Keythock follows the Windows display language by default. Choose **Language** in Settings to switch languages immediately. The portable ZIP includes the UTF-8 translation files under `assets/locales/` next to the executable. For translation edits, use `en.json` as the key reference. Missing translations fall back to English.

## Make a sound pack

1. Click **Sound Pack Editor** in Settings. Choose **New Sound Pack** to create `soundpack.json` in a dedicated folder under the portable client's `assets/soundpacks` directory.
2. Use **Import Audio** or drag files into the Sound Library. To assign a file directly, drag it onto a key.
3. Select an audio asset in the Sound Library. Click one key or drag a selection rectangle. Hold Ctrl to add keys to the selection or toggle an individual key.
4. Choose **Press**, **Release**, or **Repeat Sound** and paint a sound onto keys. Ctrl-drag selects keys for batch actions. To use a file as a group default, click the corresponding default button. **Reset Selected Keys** clears per-key overrides. **Reset Entire Sound Pack** also resets both groups’ default sounds and repeat settings.
5. **Save and Apply** validates the manifest before writing it and activates the sound pack.

## Privacy

Keythock does not record typed text or input history. Physical key identifiers and current held-state are transient, used only to pick and schedule audio. There is no networking or telemetry in the application.

## Appearance themes

In Settings, choose **Choose Appearance** and open `assets/themes/midnight/theme.json` to try a dark theme. **Default Appearance** restores the Windows controls. Both actions leave your sound pack, mappings and volume settings intact.

To make a theme, copy the Midnight folder, rename it and edit `theme.json`. The [appearance schema](schemas/appearance-v1.schema.json) describes all fields. Only `schema_version` (1) and `name` are required. Colors use `#RRGGBB`.

| Fields | What they change |
| --- | --- |
| `font`, `background`, `foreground` | Window typeface, background and labels |
| `control_background`, `control_foreground`, `control_border` | Buttons, fields, lists, menus and control outlines |
| `control_hover`, `control_active`, `control_disabled` | Hover, pressed and disabled states |
| `selection`, `selection_foreground` | Highlights, check marks, slider progress and text on highlighted rows |
| `key`, `press`, `release`, `repeat` | Keycaps and mapped layers |
| `press_brush`, `release_brush`, `repeat_brush` | Keys painted with the selected sound |
| `background_image`, `icon` | Relative paths to a BMP background and an ICO for the running windows and tray |

Existing version 1 themes still work. Missing control colors use the window palette. The selection color defaults to `press_brush` and selected text defaults to `control_foreground`. Use contrasting colors for those two fields. Resources must stay inside the theme folder and cannot be links. Windows controls the file picker, system messages and the executable icon shown in Explorer.

The settings window, sound pack editor and random sound dialog adjust to the display scale when moved between monitors.
