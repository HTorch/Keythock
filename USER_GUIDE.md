# Keythock — Client quick start / 客户端使用说明

1. On Windows x64, extract the entire ZIP to a dedicated folder you can write to. Do not run the EXE from inside the ZIP. Run `Keythock.exe`. No installation or administrator privileges are required.
2. Adjust keyboard and mouse volume independently. Enable **Volume Boost (200%)** to extend both sliders. High gain may distort. **Mute All** preserves your volume and group preferences, and **Reset Volume** restores both sliders to 100%. Minimizing Settings hides it in the notification area. Closing Settings does the same by default. Enable **Exit Keythock when closing this window** to quit the app when you close Settings. The tray icon reopens Settings. Its right-click menu includes volume presets and Exit Keythock.
   Enable **Random Volume** to vary each keystroke and click from 50% to 100% of its group's slider setting. The setting is off by default.
3. **Run at Startup** launches Keythock in the tray when you sign in to Windows. Enable **Start silently next time** to keep Keythock in the tray when you double-click the executable or launch it at sign-in. Use the tray icon to open Settings. Before moving or deleting the folder, turn off **Run at Startup**. If you already moved it, open Keythock from the new location and check **Run at Startup** to repair a missing old path. If startup belongs to another existing copy, turn it off in that copy first. If Windows disabled it, re-enable Keythock in **Windows Settings > Apps > Startup**.
4. Keyboard repeat follows Windows by default. Esc, Tab, Caps Lock, modifier and function keys do not generate hold repeats unless explicitly configured. Ctrl/Alt/Win shortcuts also suppress hold repeats by default. Normal letters, Backspace and arrow keys still repeat. Shift + letter works normally. Some Fn keys are handled entirely by keyboard firmware.
5. Open **Sound Pack Editor** from Settings. Pick a sound in the library and select the blue **Press**, green **Release**, or purple **Repeat Sound** layer. Click a key to paint it or drag over several. Shift-drag fills a rectangle, right-drag erases the current layer, and Ctrl-drag selects keys for batch actions. **Reset Selected Keys** clears the selected keys’ custom mappings. **Reset Entire Sound Pack** restores the built-in mappings, group sounds, and repeat settings for the whole sound pack. Both actions preserve imported files. Undo with Ctrl+Z, redo with Ctrl+Y or Ctrl+Shift+Z, and save and apply with Ctrl+S.
6. The sound pack editor opens the active sound pack and shows its audio in an expandable Sound Library. New packs contain Keyboard and Mouse folders. Select a folder before importing audio. File names can be freely chosen. The included Hayyoth preset at `assets/soundpacks/default/soundpack.json` plays by default. Use **Open Sound Pack** to edit a different sound pack or **Use Default Sounds** in Settings to switch playback back to the saved default sound pack.
7. WAV, MP3, FLAC, and Ogg Vorbis use bundled decoders. AAC, M4A, MP4 audio, WMA, Opus, and WebM audio depend on Windows Media Foundation and installed codecs. Sound pack clips can be up to 10 seconds long.
8. Mouse buttons 4 and 5 are shown as **4 / X1** and **5 / X2**. For more side buttons, assign them to F13–F24 in the mouse driver and use the corresponding **Extra Keys** tiles.
9. Keythock follows the Windows display language by default. Choose **Language** in Settings to switch languages immediately.
10. Drop a Mechvibes ZIP into the Sound Library. Keythock reads `config.json` and creates WAV files named by key and event, such as `KeyA - Press.wav` and `KeyA - Release.wav`. You can preview and map them like any other file. If no sound pack is open, the editor starts a new draft named after the pack. **Save and Apply** saves the draft and activates your mappings.
11. The sound library has an independent **Preview Volume** slider and **Mute Preview** checkbox. Double-click a sound or click **Preview** to hear it.
    The **Input Sound Test** area plays the active sound pack as you type, click, or scroll. Use **Save and Apply** to test newly edited mappings. Wheel sounds require a wheel mapping in that sound pack.
12. Ctrl-drag to select keys, then click **Randomize Selected** and check the sounds to use. The editor assigns sounds as evenly as possible across the selection. By default it changes only the current layer. Check **Assign to All Layers** to use the same randomized sound across all three layers of each key.

## 中文快速上手

- 将压缩包完整解压到单独目录，运行 `Keythock.exe`，无需安装。
- 设置页的滑块可分别调节键盘和鼠标音量。开启「音量增强」后上限为 200%，可能产生失真。「全部静音」会保留音量设置，「重置音量」会恢复到 100%。关闭设置页后程序驻留托盘，可通过右键菜单快速调节音量或退出。
- 开机自启默认关闭，按需开启；移动或删除客户端前请关闭自启。如果已移动，请在新位置打开 Keythock；若提示旧路径失效，重新勾选自启即可修复。若自启指向另一个仍存在的副本，请先在该副本中关闭；若被 Windows 禁用，请在「设置 > 应用 > 启动」中重新启用。
- 默认跟随系统按键重复延迟与速度，也可自行设置。功能键和 Ctrl/Alt/Win 快捷键默认不长按重复，正常输入不受影响。
- 单击或双击托盘图标可打开设置页。点击「音效包编辑器」或双击正在使用的音效包即可进入编辑器。新建和打开从便携版的 `assets/soundpacks` 开始。可把多个文件拖到音效库，也可把单个文件拖到键位上；按键帽太短时，悬停可看全名。
- 编辑器支持 ANSI/ISO/JIS、单选、Ctrl 多选和框选。鼠标侧键 4、5 显示为 X1、X2；更多侧键可在驱动内设为 F13–F24，再使用对应的扩展键。
- WAV、MP3、FLAC 和 Ogg Vorbis 使用内置解码器；AAC、M4A、MP4 音轨、WMA、Opus 和 WebM 音轨由 Windows 和已安装的解码器决定。音效包中的每段音频最长 10 秒。
- 打开音效包编辑器时会自动载入正在使用的音效包及其音效。默认使用随包提供的 Hayyoth 键鼠音效，配置位于 `assets/soundpacks/default/soundpack.json`。
- 默认跟随 Windows 显示语言。更改「语言」后界面会立即切换。
- 可把下载的 Mechvibes ZIP 直接拖进音效库。编辑器读取包内的 `config.json`，按键位和按下、松开事件生成独立 WAV，供试听和自由映射。没有打开音效包时会自动新建草稿。
- 选音效和颜色层后，点一下键帽即可涂上音效，拖动可连续涂刷。Shift 框涂，右键擦除当前层，Ctrl 框选后可用「恢复默认（选中）」。用「恢复默认（全部）」可重置当前音效包的所有键位和组默认设置，导入的音频会保留。Ctrl+Z 撤销、Ctrl+Y 或 Ctrl+Shift+Z 重做、Ctrl+S 保存并应用。试听有独立音量和静音。
- Ctrl 框选后点击「随机音效（选中）」，勾选多个音效即可随机分配。默认只修改当前层。勾选「分配到全部层」后，同一个键的三个层会使用同一个随机分到的音效。
- 编辑器底部的「键鼠音效测试」用于打字、点击和滚动，播放当前已应用的音效包。修改后可先「保存并应用」再测试。滚轮需要在当前音效包中有音效映射。
- 主界面的「随机音量」默认关闭。开启后，每次按键和点击使用对应滑块设定音量的 50% 到 100%。
- 在设置页点击「选择外观」，打开 `assets/themes/midnight/theme.json` 即可试用深色主题。复制该文件夹并编辑其中的 `theme.json` 可自定义按钮、勾选框、滑块、列表和托盘菜单等配色。点击「默认外观」恢复 Windows 控件样式，音效包和音量保持不变。

This development build is still undergoing compatibility testing.

## Appearance themes

In Settings, click **Choose Appearance** and open `assets/themes/midnight/theme.json` for a dark palette. The settings window, editor, random sound dialog and tray menu update without a restart. **Default Appearance** brings back the standard Windows controls. Changing appearance leaves the sound pack and its mappings intact.

To create your own theme, copy the Midnight folder and edit its `theme.json`. Change the `name` and any `#RRGGBB` colors you want. The `control_*` colors cover text, surfaces, borders and interaction states. Pair `selection` with a contrasting `selection_foreground` for readable lists and menus. See `docs/appearance-v1.schema.json` for all options. The smaller `assets/themes/default/theme.json` example uses automatic control colors.

You can reference an ICO file with `icon` and a BMP file with `background_image`. Keep both inside the theme folder and use relative paths. Windows manages the executable icon in Explorer, file pickers and system dialogs.

Existing sound packs with a `skin.json` manifest and older saved selections can still be opened.
