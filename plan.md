# Thock for Windows — 一轮实施计划

> 状态：规划阶段。本轮仅创建本文件，不编写程序、不初始化 Git、不上传。下一轮工作模型按本文执行，除明确的外部权限或环境阻塞外，不在中途等待确认。

## 1. 目标与范围

开发一个受 christophervistal25/thock 启发的 Windows 原生移植/重实现：全局键盘和鼠标音效、每次按下均可听见的短促触发音、每个音效类别最多一个长按重复声部、托盘常驻、完全离线、类似 osu! 皮肤的可替换素材目录。键盘和鼠标各有独立单声部通道；键盘快速输入不能因另一个键仍按住而吞音。优先小体积、低延迟、低资源占用，而不是复刻 Linux UI。暂用工作名 `ThockWin`，发布前检查名称冲突及上游署名；不暗示官方移植。

- 支持 Windows 8、8.1、10、11 桌面版（明确不支持 Windows 7）；x86/x64 均构建，ARM64 原生作为后续事项，Win11 ARM 模拟运行需实测。
- 无 Electron、WebView、Python/.NET 运行时、管理员权限、驱动、服务、联网 API、遥测、自动下载或更新。仅当前交互式会话，不覆盖安全桌面、其他用户会话。
- 首版包含键盘/鼠标独立启停、音量、素材选择、预览、重新扫描、开机自启（默认关闭）、退出、配置保存。无在线商店、音频编辑器、复杂主题或安装器。

## 2. 上游调查与素材

参考链接（2026-12-02 查阅公开仓库和文档）：

- 原视频：https://www.youtube.com/watch?v=tiMHtc6l7xM
- Hayyoth keyboard：https://mechvibes.com/sound-packs/hayyoth-s-keyboard
- Hayyoth mouse：https://mechvibes.com/sound-packs/hayyoth-s-mouse
- Mechvibes：https://mechvibes.com ；源码 https://github.com/hainguyents13/mechvibes
- Mechvibes V2 格式：https://github.com/hainguyents13/mechvibes/blob/main/docs/soundpack-config-v2.md
- Linux Thock：https://github.com/christophervistal25/thock
- 作者文章：https://dev.to/christophervistal25/i-built-a-keyboard-sound-app-for-myself-and-fell-in-love-with-it-2dnj

已确认：当前 Mechvibes 主线为 Rust/Dioxus，原版为 Electron；V2 支持 single/multi、毫秒切片、按下/释放音效，WAV/OGG/MP3/FLAC。Thock 使用 X11 X RECORD 或 Wayland 输入辅助服务，代码 MIT，音频单独授权。尚未核实其源码中长按行为，不将推测视为事实。工作模型首先克隆两仓库至项目之外的临时参考目录，记录 commit SHA，搜索 repeat/held/key_down/key_up/audio/voice/pack，追踪输入→调度→播放链路和测试；在 `docs/upstream.md` 记录文件、行号、差异、许可证与实际复现结果。不得直接照搬 Linux 输入/音频依赖。

用户本地已有素材（只读，不修改、不移动、不删除）：

```text
C:\Users\Lenovo\AppData\Roaming\Mechvibes\soundpacks\keyboard\mv-3a137eb4382f4c63bc782fb72d3af5d7
C:\Users\Lenovo\AppData\Roaming\Mechvibes\soundpacks\mouse\mv-8766755ac0114af6910846c956403ee4
```

优先从 `%APPDATA%\Mechvibes\soundpacks` 发现上述包；WSL 可只读检查 `/mnt/c/Users/Lenovo/AppData/Roaming/Mechvibes/soundpacks/`。检查真实 config.json、编码、键名、音频格式、切片边界；不要猜测文件名或映射。若路径不存在，使用生成的测试包继续实现，并明确真实包测试未完成。默认本地选中可用的 Hayyoth 键鼠包，否则选内置测试包。Coding Relax 可作为额外参考，不要求捆绑。

用户计划非商业使用。个人导入不设额外流程；公开仓库与个人素材分离：Thock 作者明确 Coding Relax 仅供个人使用、非自由许可，Mechvibes 下载可用亦不自动等于允许再分发。未确认允许再分发的音频只在本地使用，不进入 Git、CI、Release；提供导入说明、署名及链接。公开发布用自行生成的测试音效或授权明确的素材。代码优先 MIT（保留上游及依赖通知，若实际复用的许可证不兼容则改为独立实现或按其要求处理）。

## 3. 固定技术路线

- C++17、CMake、原生 Unicode Win32 API，使用 MSVC v143 或兼容的固定工具链，静态 CRT `/MT`；`_WIN32_WINNT=0x0602`、`WINVER=0x0602`。检查实际 PE imports、子系统版本和运行库，不把宏或成功编译当成旧系统兼容证明。若工具链引入 Windows 10+ API，换兼容工具链或局部动态探测；记录版本。
- 输入：Raw Input (`RegisterRawInputDevices`, `RIDEV_INPUTSINK | RIDEV_DEVNOTIFY`, `WM_INPUT`)，注册键盘及鼠标，不使用 `RIDEV_NOLEGACY`，不拦截输入。原生隐藏窗口及消息循环；可用同一个顶层隐藏窗口处理托盘和会话消息。使用 `GetRawInputData`、物理扫描码+E0/E1+设备标识区别按键，处理左右修饰键、主键盘/小键盘。鼠标仅处理按钮和可选滚轮，不为移动播放声音。设备拔出清理状态。
- 音频：优先原生 XAudio2.8（Windows 8 起），固定 48kHz float PCM 内部格式；keyboard 与 mouse 各有独立单声部调度通道，每个通道同一时刻最多一个活动音频 voice。不同通道可混音，最终统一限幅；同一通道的新按下触发音可替换当前声音，但绝不叠加。必要时由单一软件混音流实现精确替换及限幅。不得静态依赖 XAudio2.9-only API。验证 Windows 8 SDK/运行时兼容；若不可行，以 WASAPI shared event-driven 为后端，保持接口和行为不变。不得为解决旧系统问题引入大型框架。
- 解码：固定版本的小型离线解码器，例如 dr_wav、dr_mp3、dr_flac、stb_vorbis；JSON 使用固定版本的轻量库（如 nlohmann/json 单头文件）。仅按需加入，保留许可和哈希，源码构建无需网络。解码/重采样在加载阶段完成，播放时不读磁盘、不启动进程、不反复解码。
- 托盘 `Shell_NotifyIconW`、原生对话框/菜单；单实例命名 mutex，第二次启动打开设置；处理 Explorer 重启的 TaskbarCreated。自启仅写 HKCU Run，带引号的绝对路径，可关闭；便携模式默认不自启。
- 调度使用单线程确定性事件状态机和 monotonic clock（QPC）；输入/音频线程之间使用有界队列，所有资源 RAII；不在消息回调中解码或执行阻塞 I/O。空闲事件等待，不忙轮询，不全局修改系统计时器精度。

参考 API：https://learn.microsoft.com/en-us/windows/win32/inputdev/using-raw-input 、https://learn.microsoft.com/en-us/windows/win32/inputdev/about-keyboard-input 、https://learn.microsoft.com/en-us/windows/win32/xaudio2/xaudio2-versions

## 4. 核心行为（不可退化为普通按下音效软件）

### 4.1 声音类别、短促触发与单声部约束

先区分三个概念，禁止把“按键按下事件”“长按所有权”和“音频正在播放”混为一谈：

- **声音类别/通道（group）**：MVP 固定为 `keyboard` 和 `mouse` 两类。所有键盘按键无论映射到什么素材，都共用一个 keyboard 通道；所有鼠标按钮/滚轮共用一个 mouse 通道。按键映射不同音效，不会因此变成不同互斥类。
- **短促触发音（press/attack）**：每个物理按键从未按下变为按下时，去重后必须触发一次对应素材。即使另一个键当前拥有长按权，这次短促触发也不能被吞掉。
- **长按所有权（hold owner）**：每个类别最多一个 owner，只有它可以产生自动重复音。其他仍按住的键只是候选，不会同时启动自己的重复声部。

**单声部规则：**

1. 每个类别任一时刻最多一个活动 voice；不允许同类声音叠加、交叉淡化或通过降低音量模拟互斥。键盘与鼠标通道独立，可以同时发声。
2. 新的 `press` 触发拥有高优先级：立即开始新素材，必要时先对当前同类 voice 做约 1–3ms 极短淡出/停止，再启动新 voice；不排队。这样快速键入时每个新 key-down 都有自己的可听起音，不会因前一个键尚未松开而被静音。前一个素材可能被截短，这是单声部、无排队条件下的明确取舍。
3. 新 `press` 可以替换当前同类的长按重复音，但**不会改变 hold owner**。例如 A 是 owner，按下 B 时播放 B 的短促触发音，A 仍是 owner；B 不会开启第二个重复声部。
4. owner 的 repeat tick 不能截断另一个键刚触发的短音：若当前 voice 来自非 owner 的 `press`/`release`，该 tick 跳过，不排队、不补播；后续只在下一个未来节拍重新尝试。若当前 voice 属于 owner 自己（初始 press 或上一次 repeat），owner 的新 repeat 可以替换它，以维持重复节奏。
5. 可选 `release` 素材也作为同类别的单次触发，遵循单声部替换规则；它不取得或转移 hold owner。无 release 素材时松开不播放声音。
6. 同一类别不建立声音等待队列，不积累待播放按键音。高频输入时新 press 总是优先开始；先前素材允许被截短。重复 tick 发生拥塞时跳过过期节拍，不追赶播放。
7. 不同类别完全独立：keyboard 的 owner/voice 不阻塞 mouse，反之亦然。最终跨类别混音限幅到 [-1,1]，避免削波。

### 4.2 长按所有权、候选键与重复节拍

默认使用内部 typematic 定时，读取 `SPI_GETKEYBOARDDELAY`（0..3 对应约 250..1000ms）和 `SPI_GETKEYBOARDSPEED`（0..31，对应约 2.5..30 次/秒，映射是近似值）。默认跟随系统，可在设置中指定 delay_ms (100..2000)、repeat_hz (1..40)。鼠标按钮默认不自动重复，可单独开启。键盘键可按映射设置 `repeat=false`；这类键仍会播放 press 音，但不会占有或阻塞长按通道。

为避免 Raw Input 重复事件与自有定时叠加：第一次 make 为 Down，后续同一设备物理键的 make 在持有集合中则忽略（不重置计时）；break 为 Up。Pause 等特殊无正常 break 的键按单次脉冲处理。不要依赖 WM_KEYDOWN 的前台消息来捕获全局输入，也不发送模拟按键。

每类别状态至少包含：`owner`（设备+扫描码或按钮）、所有已按下键的集合及按下序号、`next_repeat`、当前 voice 的来源键/类型。所有事件按时间及接收序号串行处理。只有 `repeat=true` 的按键能成为 hold owner。

- 当没有 owner 时，第一个新按下且允许 repeat 的键立即成为 owner，并按其映射播放 press 音；从 key-down 时刻开始计算首次 repeat delay。
- owner 存在时，后续按键仍立即播放自己的 press 音并进入 pressed 候选集合，但不取得 owner，也不启动自己的 repeat。
- owner 释放时，先移除它并按需播放 release 音；默认把**最早按下且仍保持按下、并且 repeat=true 的候选键**提升为新 owner。候选键的 press 音在它最初按下时已经播放过，接管时不重复播放初始 press；从接管时刻重新计算首次 repeat delay。
- 若没有符合条件的候选键，owner 清空，repeat 停止。已释放候选键永不补播。
- 可选 `handoff=oldest_held|fresh_press`；默认 `oldest_held`。`fresh_press` 表示旧 owner 释放后不接管已按住的候选键，只让之后新按下的键取得 owner。
- `repeat=false` 键只触发 press/release 单次音，不进入 owner 候选集合；因此不会挡住后续可重复按键成为 owner。

重复调度不制造声音堆积：owner 的 repeat 到期时，如果通道空闲，或当前 voice 正是 owner 自己的 press/repeat，则开始 repeat（替换 owner 自己的旧 voice）；如果当前 voice 属于其他键的 press/release，则跳过本次 tick。无论播放还是跳过，都把 deadline 推进到第一个未来节拍，不补播错过的 tick。

```text
Down(k):
  if k already pressed: return
  insert k into pressed with monotonic press_sequence
  play_press(k)  # 每个新 key-down 都播放；替换当前同类 voice，不排队
  if not repeat_enabled(k): return
  if group.owner is empty:
    group.owner = k
    group.next_repeat = now + initial_delay

Up(k):
  if k not pressed: return
  remove k from pressed
  if release_clip exists: play_release(k)  # 单次触发，不改变 owner
  if group.owner != k: return
  group.owner = oldest eligible held key, or empty
  if owner exists:
    group.next_repeat = now + initial_delay

Tick(now):
  if no owner or now < next_repeat: return
  if group.voice is empty or group.voice.source_key == owner:
    play_repeat(owner)  # 只替换 owner 自己的 voice
  else:
    skip this tick  # 不打断其他键的短促音
  advance next_repeat to first future deadline  # 不追补

Reset:
  clear all owners/pressed/timers; stop voices; invalidate pending events
```

### 4.3 输入状态和异常恢复

设备拔出、按键状态丢失、锁屏、睡眠、禁用、配置/皮肤切换及退出时清理相关状态。恢复后不自动恢复旧长按。队列溢出时安全 reset 而非积累幽灵按键。音频设备失效后保留输入状态但停止输出，设备恢复后从干净状态继续；不补播此前事件。

## 5. Assets、皮肤与可视化按键映射

设计原则：**用户选择一个完整音效文件，再把它应用到一个或多个按键**。原生 DIY 流程不要求用户打开波形编辑器、手动打点或切割 sprite sheet；不把 Mechvibes 的时间区间编辑方式作为新皮肤制作的基础。

原生包采用可直接编辑的目录，不要求用户必须使用专用编辑器。默认 `%APPDATA%\ThockWin\assets\skins`；EXE 同级出现 `portable.flag` 则使用同级 `assets/skins` 和 `settings.json`。不依赖当前工作目录。示例：

```text
ThockWin.exe
portable.flag             # 可选
assets/skins/my-skin/
  skin.json
  keyboard/default.wav
  keyboard/space.wav
  keyboard/backspace.wav
  keyboard/backspace-up.wav
  mouse/left.ogg
  mouse/right.ogg
  README.md
```

原生 `skin.json` schema v1（实际实现需提供 JSON Schema 和完整示例）：

```json
{
  "schema_version": 1,
  "id": "my-skin",
  "name": "My Skin",
  "author": "User",
  "keyboard": {
    "default": {
      "press": "keyboard/default.wav",
      "repeat": true
    },
    "keys": {
      "KeyA": {"press": "keyboard/type-a.wav"},
      "Space": {"press": "keyboard/space.wav"},
      "Backspace": {
        "press": "keyboard/backspace.wav",
        "release": "keyboard/backspace-up.wav",
        "repeat": true
      }
    }
  },
  "mouse": {
    "default": {
      "press": "mouse/click.wav",
      "repeat": false
    },
    "buttons": {
      "MouseLeft": {"press": "mouse/left.ogg"},
      "MouseRight": {"press": "mouse/right.ogg"}
    }
  }
}
```

- `press` 是每次新 key-down 的单次触发素材；`repeat` 控制该键是否可以成为长按 owner；可选 `repeat_sound` 指定长按重复素材，缺省时复用 `press`；`release` 可选。若 default 或单键映射没有配置独立素材，按继承规则回退。所有素材都是完整的独立音频文件。
- `default` 提供类别默认素材和行为，`keys`/`buttons` 提供逐键覆盖。一个音频文件可以分配给任意多个键；每个键也可以拥有不同文件。MVP 的所有 keyboard 键仍共享同一个 keyboard 声音通道，所有 mouse 控件共享 mouse 通道；映射不同文件不改变互斥关系。
- 支持 WAV/OGG/MP3/FLAC；加载时解码、缓存并转换为内部 PCM，播放时不读磁盘、不反复解码。音频素材可以在文件管理器中直接复制进皮肤目录，也可以在应用内导入（复制前确认）；不修改用户原始素材。
- **可视化映射编辑器是 MVP 功能**：显示可选键盘布局（ANSI/ISO/JIS），每个键对应稳定物理键 ID；用户先从素材库选择/试听一个完整音频，再点击单个键应用，或拖动鼠标框选一片键盘区域后批量应用到所有选中键。也支持多选键、将音效拖放到键帽、替换/清除映射、恢复 default、逐键试听、撤销/重做。选区应用后保存为明确的逐键映射，避免不同键盘布局下区域几何信息产生歧义。
- 鼠标映射使用独立区域/按钮列表，流程与键盘一致；键盘与鼠标的素材、音量和启停可分别设置。映射界面要清楚显示 default 继承与单键 override。
- 不实现音频时间轴、波形打点、sprite sheet 手动切片或逐帧裁切 UI。用户 DIY 的最小步骤应是“添加音频 → 试听 → 选择一个键或框选区域 → 应用”。
- `MechvibesPackAdapter` 作为**旧包兼容导入器**，不作为原生 DIY 工作流。只读加载用户已有包，也允许用户确认后复制到自己的素材目录；支持真实 Hayyoth 两包以及 V2 `single`/`multi`、`definitions`/`defs`、时间区间、每键文件、fallback 规则。对旧 sprite sheet 包，自动读取现有 config 的 timing 元数据并生成可选的虚拟/缓存 clip 条目，用户无需手动打点；可将导入出的 clip 当作普通素材再逐键或框选分配。也允许用户直接把完整音频文件作为一个普通素材使用。解析时统一转换为内部 SoundBank，不改写源 config。检查 V1 实际格式并实现常见 V1；未支持的变体给明确错误，不假装完全兼容。解码每个文件一次，切片使用 PCM 范围而非复制整段。
- 本轮上传的 Hayyoth keyboard 样本已实测：`config_version=2`、`definition_method=single`、`soundpack_type=Keyboard`、`audio_file=audio.ogg`；`definitions` 有 95 个键定义，引用同一段音频中的 4 个不同时间区间（约 0–186.667ms、186.667–358.292ms、358.292–526.792ms、526.792–701.167ms，分别被 46、10、6、33 个键使用）。配套 `audio.ogg` 实际约 701.167ms，48kHz、双声道。该数据证明旧包依赖时间区间映射；适配器应自动解析这些元数据，但新皮肤和编辑器不得要求用户自己创建这些区间。鼠标包尚需在实施阶段检查，不能据此推断其格式。
- 对相对路径做规范化，拒绝绝对路径、越界路径、逃逸的链接/junction；限制 manifest 1 MiB、文件数 1024、解码 PCM 总量默认 128 MiB、单个 clip 长度默认 10 秒，所有整数计算检查溢出。无效片段/格式明确报错；失败不破坏正在使用的包。皮肤切换后台加载成功后原子交换，清理旧输入状态再释放资源。
- 提供打开素材目录、选择键盘/鼠标皮肤、重新扫描和预览；手动重扫而非永久文件轮询。配置 JSON 原子写入（同目录临时文件+替换），损坏时使用默认并提示，保留原文件。路径支持 Unicode、空格；不把用户绝对路径写进公共源码。
## 6. 模块与工程结构

```text
CMakeLists.txt
CMakePresets.json
src/
  app/             # main, message loop, lifecycle, settings, tray
  input/           # IInputSource, RawInputSource, physical key mapping
  core/            # InputEvent, HoldOwnerArbiter, VoiceArbiter, repeat clock, group state
  audio/           # IAudioSink, decoder, SoundBank, per-group VoiceChannel, native backend
  assets/          # native manifest, Mechvibes adapter, validation, asset library
  ui/              # native keyboard layout, single-key/region mapping editor, undo/redo
  platform/        # Windows paths, session, autostart, single instance
assets/skins/example/   # synthetic/redistributable fixtures only
schemas/skin-v1.schema.json
tests/             # deterministic core, parser, mapping editor, audio, integration
third_party/       # pinned minimal dependencies and notices
docs/              # upstream, design, skins, compatibility, privacy
scripts/           # build/package/test tools
.github/workflows/ # CI and release (no publishing in plan stage)
README.md
LICENSE
THIRD_PARTY_NOTICES.md
CHANGELOG.md
.gitignore
plan.md
```

接口约束：InputEvent 仅含设备、物理键 ID、动作、单调时间及序号；不读取文本、剪贴板、窗口标题，不储存/发送原始按键序列。HoldOwnerArbiter 只决定每个类别当前哪个物理键拥有 repeat 权，不直接播放声音；VoiceArbiter 负责每类别单声部、press/release/repeat 优先级及跳过过期 tick。两者依赖注入时钟和 AudioSink，测试无需真实设备。AudioCommand 至少包含 group、source_key、voice_kind、clip、generation，旧 generation 丢弃。SoundBank 不可变且共享生命周期安全；原生素材为完整音频，旧 Mechvibes 区间只由兼容导入器自动转换。键盘映射编辑器将框选结果保存为显式物理键 ID 列表，支持撤销/重做。错误日志仅记录模块错误、计数和性能聚合，不含键码或用户输入。调试测试使用合成事件，不录制真实键序列。
## 7. 实施顺序（下一轮按顺序连续执行）

1. 检查工作目录、现有文件、Git 状态、Windows 编译器/CMake/SDK，保护用户改动；只在当前项目内创建文件。完成上游调查及真实包检查，记录不可访问项。检查用户提供的 Hayyoth keyboard 与 mouse 包，确认 config、音频文件、时间区间和键名；keyboard 已有本轮上传样本作为基准。初始化本地 Git（已有则复用），建立 `.gitignore`，不将参考仓库或私人素材提交。
2. 建立 CMake x86/x64 Debug/Release presets、纯核心状态机、fake clock/audio sink 和单元测试。先实现并验证 `HoldOwnerArbiter` 与 `VoiceArbiter` 分离：每个新 key-down 都触发 press；同类最多一个 owner/voice；非 owner 的 press 不被吞；owner repeat 不截断其他键的 press；接管和无补播规则确定。
3. 实现 Raw Input、设备状态和锁屏/休眠生命周期；最小托盘程序验证全局按下/释放，不影响正常输入。重点验证快速连续输入、多个键盘设备、IME 和系统快捷键不受影响。
4. 实现解码、缓存、每类别单声部调度和跨类别混音；测试 press/release/repeat 优先级、voice 替换、tick 跳过、取消、音量与采样边界。接入真实音频输出。
5. 实现原生皮肤、素材库、键盘可视化映射编辑器、单键分配/框选区域批量分配/拖放/试听/撤销重做、Mechvibes adapter、示例包、设置及托盘 UI；接入两个本地 Hayyoth 包。确认用户不需要手动切片或打点即可 DIY；旧包切片由 adapter 自动读取元数据。以失败可恢复为原则处理无效包和音频设备不可用。
6. 完成全量测试、实际 Windows 运行验证、资源测量、兼容性检查、README 中英文说明、DIY 文档、第三方许可和发布包。逐步提交可构建的本地 commits。
7. 建立 CI：Windows x64/x86 Debug/Release 编译、CTest、PE import 检查、打包便携 ZIP；可额外 Linux 编译纯核心测试，但不能代替 Windows 测试。使用固定版本的 Actions/依赖。创建 tag/release 工作流配置（仅明确 tag 或手动触发）。
8. GitHub 发布目标：准备 public 仓库所需 README、LICENSE、release ZIP、SHA256、版本号 v0.1.0；优先使用用户已授权的 GitHub CLI/连接器，先检查身份及目标仓库。如果没有明确的仓库名/上传许可或凭据，仅保留本地 commit 和准确的后续命令，绝不擅自创建远端、push、发布 Release 或删除用户文件。不得强推或覆盖已有远端。发布操作不作为本地实施成功的前提。
## 8. 验收矩阵（必须自动化的核心测试）

| 场景 | 期望 |
|---|---|
| A 单击 | 一次 press；有 release 素材才在松开时播放 release |
| A 持有 3 秒 | 首次立即播放 press；延迟后由 A 单独 repeat；松开后停止 |
| Backspace/方向键长按 | 与 A 相同行为，适用于系统重复键 |
| A 持有，B 按下 | B 的 press 必须立即可听；A 仍是唯一 hold owner；B 不启动 repeat |
| A 持有，B 按下再松开 | B 的 press 已播放；A owner 不变，A 后续 repeat 正常 |
| A 持有，B/C 依次按下，释放 A | 最早仍按住且 repeat=true 的候选键接管；不重播该键最初的 press，接管后重新等待首次 repeat delay |
| A 持有，B 已释放，再释放 A | 无候选 owner、无补播、无幽灵 repeat |
| A 持有时 B 的 press 正在播放，A repeat 到期 | repeat tick 跳过，不截断 B 的 press，不积压；后续未来 tick 正常 |
| A 持有时 A 自己的 press/repeat 正在播放，A repeat 到期 | 可替换 A 自己的旧 voice；同组始终只有一个 voice |
| A 持有，B press 正在播放时 C 按下 | C 的 press 立即替换 B 的 voice；不叠加、不排队，A 仍是 owner |
| `repeat=false` 的 A 按下，随后 repeat=true 的 B 按下 | A 只播放 press，不占有/阻塞 hold owner；B 可以成为 owner |
| A 持有且鼠标左键点击 | 两类独立响应，可跨类别同时混音 |
| 鼠标左右同时持有 | 两个 press 都触发并按单声部规则替换；默认不启用 hold repeat，若启用则同样最多一个 mouse owner |
| Raw Input 重复 make 100 次 | 不增加 press 次数，不重置首次 repeat delay |
| 同时到达的两个 Down | 接收序号先者成为 owner；两次 press 都触发并按单声部规则替换 |
| 两个键盘的同扫描码 | 按设备区分；拔出 owner 设备时清理或按候选规则接管 |
| 快速连续普通敲击 | 每个新 key-down 都启动对应 press；可能截断前一个片段，但绝不因另一个键仍按住而静音；无同组叠加/排队 |
| 长音频 + 高频重复 | 同组同时 voice 数始终 <=1；repeat 只替换 owner 自己的 voice，不打断其他键的 press |
| 时钟跳进/系统卡顿 | 不追补历史 repeat；只推进到未来节拍，不产生声音突发 |
| 锁屏/睡眠/禁用/皮肤切换 | 清理 owner、pressed、队列和音频，恢复无残留 |
| 缺文件/错误 JSON/路径逃逸/超长片段 | 安全失败，不崩溃，不破坏原皮肤 |
| 单键映射 | 选择完整音频并应用到一个键，保存为该物理键 override |
| 区域框选映射 | 框选多个键后一次应用同一素材；保存为明确逐键映射 |
| default 与 per-key override | 未覆盖键继承 default；覆盖键使用自身素材；可清除 override 回退 |
| 拖放/试听/撤销重做 | 素材可拖到单键或选区；试听不触发全局按键；映射操作可撤销/重做 |
| 完整音频 DIY | 用户无需波形打点/切片即可将完整音频分配给一个或多个键 |
| Mechvibes V2 single sprite sheet | 自动读取 definitions/timing，正确导入 clip；无需用户手工标记时间 |
| Mechvibes V2 multi / per-file 及 V1 fixture | 映射、切片、press/release 正确；真实 Hayyoth keyboard 包另做实测，mouse 包实施阶段检查 |
| 音量 0/100、跨组重叠、设备切换 | 静音正确、峰值合法、可恢复 |
| 退出/重复打开设置/Explorer 重启 | 无残留进程、托盘重复或资源泄漏 |

集成测试需要记事本后台输入、Ctrl/Alt/Shift、IME、方向键、小键盘、鼠标侧键、快速切换窗口、睡眠恢复、USB 拔插、音频输出设备变更。禁止程序改变输入内容；UAC 安全桌面与锁屏无声是预期。测试真实输入不得记录文本或原始按键日志。
## 9. 性能、兼容性和完成标准

以下是目标而非已测数据：Release x64 EXE <= 5 MiB（不计素材），便携 ZIP <= 10 MiB（不计用户包）；空闲 CPU 平均 < 0.5%（记录机器及采样方式），工作集目标 <= 30 MiB（不计解码素材实际占用，另报总值），输入事件到提交音频命令 p95 <= 5ms，实际出声端到端目标 p95 <= 25ms（有回环设备才测，不能以命令时间冒充出声延迟）。长按 10 分钟、连续高频 30 分钟，无持续资源增长、队列积压或声音失控。超预算先测量再优化，不为数字牺牲稳定性。

Windows 10/11 真实运行优先；Windows 8/8.1 x86/x64 需实际 VM/机器验证，不要求工作模型凭空拥有旧 OS。无 VM 时检查目标 API、PE imports、子系统版本并标注“未实测”，不得宣称完整兼容。Windows N 版、RDP、多声卡、ARM64 等若无法验证也单列。构建示例（preset 名按实现固定）：

```powershell
cmake --preset win-x64-release
cmake --build --preset win-x64-release
ctest --preset win-x64-release --output-on-failure
cmake --preset win-x86-release
cmake --build --preset win-x86-release
ctest --preset win-x86-release --output-on-failure
```

完成时必须汇报：实际技术路线及偏差、上游 SHA、文件列表、构建/测试命令及通过/失败数、可执行文件/ZIP 路径和大小、实测性能、真实 Hayyoth 包测试结果、旧 Windows 验证范围、Git commits/远端状态、剩余阻塞。不得以 stub、TODO、仅编译或模拟测试代替可运行 MVP。外部环境缺失时尽可能完成其他步骤，并精确列出未验证事项。
