# Upstream research

Reference checkouts were inspected read-only in a temporary location outside this project on 2026-12-02. No upstream sound assets were copied.

| Project | Exact revision | Relevant paths |
|---|---|---|
| [Thock](https://github.com/christophervistal25/thock) | `a44c66111be2a36c1ce887ea1457864c470e9041` | `thock/engine.py` (lines 71–111: key and button state); `thock/listener.py` (lines 13–20: backend selection); `thock/packs.py` |
| [Mechvibes](https://github.com/hainguyents13/mechvibes) | `ff1a4b3077f937fa5fc0fc4bd64f6e7637767660` | `docs/soundpack-config-v2.md` (timing and formats); `src/libs/audio/engine.rs` (lines 248, 275, 392: lookup and playback); `src/libs/audio/soundpack_loader.rs` |

Thock retains held-key state, handles release samples separately, and accepts repeated X key events with per-key rate limiting. Keythock uses Windows physical scan codes and an internal repeat clock instead. The planned single hold owner and monophonic group policy intentionally differs from upstream per-key repeat.

Mechvibes V2 uses millisecond intervals, one or two segments, and physical key identifiers. Multi packs can specify each file independently and fall back to their shared audio file. Its exact per-key lookup produces no sound for undefined keys. Keythock preserves the clip intervals and uses its built-in group default for unmapped inputs, fulfilling the planned audible press policy.

The upstream Hayyoth packs are V2 `single` Ogg Vorbis packs with 95 keyboard definitions sharing four clips and two mouse definitions sharing one clip. The Keythock preset in `assets/skins/default/` keeps those mappings in a native manifest and stores the five clips as separate FLAC files. Provenance and license information are in `assets/skins/default/LICENSE`.

Windows API references:

- [Raw Input](https://learn.microsoft.com/en-us/windows/win32/inputdev/using-raw-input)
- [XAudio2 versions](https://learn.microsoft.com/en-us/windows/win32/xaudio2/xaudio2-versions)
- [XAudio2 buffer replacement](https://learn.microsoft.com/en-us/windows/desktop/api/xaudio2/nf-xaudio2-ixaudio2sourcevoice-flushsourcebuffers)

UI quality-of-life references: Mechvibes `src/components/pages/settings.rs` offers optional 200% boost and clamps values when disabled; Thock `thock/ui.py` provides tray volume presets. Keythock implements these concepts independently with separate keyboard/mouse controls, persistent mute, and reset-to-100%.
