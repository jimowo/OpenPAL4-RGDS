# RG DS 副屏开发指南

> 本文按迭代顺序记录。当前版本以[移植说明](../game/ports/linux/rgds/README.md)及文末增量为准。文中提到的本地测试日志、存档、旧安装包与截图未随源码发布。

适用范围为《仙剑奇侠传四》OpenPAL4 Fast R37、RG DS、BananaOS。配套资料见[优化复盘](RGDS-OPTIMIZATION.md)与R37 收尾实测。

**原版 R37 功能**　上屏和下屏同步显示同一张 640×480 画面。下屏单指触摸模拟鼠标左键，右摇杆可切换到虚拟鼠标。游戏只渲染一次，两块屏幕共用同一份显示内存。从 R37 地图版开始，探索期间改用独立地图和触摸快捷菜单，见第 7 节。

## 1. 从哪里改

|任务|源码或配置|关键入口|
|---|---|---|
|选择面板、发现触摸设备、切换和恢复 GPU 驱动|实际 Fast 启动器、[源码启动器](../game/ports/linux/rgds/OpenPAL4.sh)|`PAL4_RGDS_PANEL`、`BANANA_TOUCH`、`finish`|
|接管显示、绑定双屏、拷贝像素和退出恢复|[display.cpp](../game/ports/linux/r36s/display.cpp)|`Display::Impl::init`、`mirror`、`present`、`restore`|
|Vulkan 离屏渲染、读回与显示排序|[vulkan_host.cpp](../game/ports/linux/r36s/vulkan_host.cpp)|`Initialize`、`RecordReadback`、`OrderedDisplay`、`CompleteDisplay`|
|触摸、虚拟鼠标、按键互斥|[pointer.h](../game/ports/linux/rgds/pointer.h)、[pointer.cpp](../game/ports/linux/rgds/pointer.cpp)|`readTouch`、`touch`、`poll`、`pop`|
|准星颜色、形状及边缘裁剪|[cursor.h](../game/ports/linux/rgds/cursor.h)|`cursor`、`drawCursor`|
|接入游戏事件与屏蔽重复操作|[main.cpp](../game/app/sdl/main.cpp)|搜索 `rgdsPointer`，可定位构造、轮询、事件分发、手柄及相机处理|
|编译与诊断输入|[CMakeLists.txt](../game/ports/linux/CMakeLists.txt)、[build.ps1](../game/ports/linux/rgds/build.ps1)、[pointer_replay.inc](../game/ports/linux/rgds/pointer_replay.inc)|`PAL4_RGDS`、`PAL4_RGDS_POINTER_REPLAY`|

RG DS 复用了 `r36s` 目录里的 Linux DRM/Vulkan 后端。只复制 `rgds` 目录会漏掉显示实现。R37 的累计补丁以 1.0 为基线，已有的双屏代码要从基线源码或完整工作树取得。

## 2. 先识别面板和触摸设备

在掌机 Shell 中执行以下只读检查。设备编号取决于驱动枚举，移植到其他固件时先检查真实路径。

```sh
for p in /sys/class/drm/card0-DSI-*; do
    [ -r "$p/connector_id" ] || continue
    echo "$p"
    cat "$p/connector_id" "$p/status" "$p/modes"
done
for n in /sys/class/input/event*; do
    echo "${n##*/} $(cat "$n/device/name") $(readlink -f "$n/device")"
done
ls /sys/class/backlight
```

|对象|R37 设备记录|开发时如何确定|
|---|---|---|
|上屏|DSI-2，connector 76，CRTC 72|读 `/sys/class/drm/card0-DSI-2/connector_id`，再通过 DRM 查询 encoder 和 CRTC|
|下屏|DSI-1，connector 74，CRTC 71|读 DSI-1 对应节点，要求已有独立、有效的 640×480 显示模式|
|下屏触摸|Goodix，`/dev/input/event2`，X 为 0–639，Y 为 0–479|启动器按设备真实路径的 I²C 标识查找，程序用 ioctl 读轴范围|
|显示设备|Rockchip DRM，`/dev/dri/card0`|显示由 DRM/KMS 接管，Vulkan 负责渲染，SDL 使用 dummy 视频驱动|

**关键条件**　启动脚本默认以 `DSI-2` 为主屏。当 `PAL4_RGDS_BOTTOM=1` 时，遍历 `/sys/class/input/event*`，匹配 `readlink -f "$node/device"` 中的 `BANANA_TOUCH`，默认值为 `fe5e0000.i2c`。命中后设置 `PAL4_RGDS_TOUCH=/dev/input/eventN`。

R37 的 `mirror()` 判断的是 **`PAL4_RGDS_TOUCH` 环境变量是否存在**。没找到触摸节点时，镜像也会被跳过。变量存在但设备打开失败时，仍可能有镜像而没有触摸。把变量设为空字符串也算存在。需要明确关闭下屏时，在启动器自动探测逻辑之前用以下设置，并从 Ports 启动。

```sh
export PAL4_RGDS_BOTTOM=0
unset PAL4_RGDS_TOUCH
```

要恢复默认行为，去掉上面的覆盖设置。换固件后如果触摸总线变化，先按只读检查结果设置 `BANANA_TOUCH`。选 `PAL4_RGDS_PANEL=DSI-1` 会把下屏当主屏，现有镜像目标仍是 DSI-1，因此不会自动反向镜像到上屏。

## 3. 双屏输出的实现顺序

```text
游戏画面 → Vulkan 主画面 → GPU 读回缓冲 → 等待对应 fence → 按顺序显示
                                                         ↓
                                       DRM XRGB8888 帧缓冲 + 准星
                                             ↙           ↘
                                     上屏 CRTC 72     下屏 CRTC 71
                                         DSI-2           DSI-1
```

1. **从 BananaOS 的 Ports 菜单启动。** 启动器检查 GPU 占用，调用本机 Vulkan 辅助脚本选择、加载驱动并启动看护。直接从 SSH 启动图形进程时，菜单可能仍然占用 DRM master。
2. **先取得显示控制权，再初始化 Vulkan。** `R36sHost::Initialize` 在创建 Vulkan 实例之前构造 `Display`。Mali 驱动也可能打开 card0。显示端先打开 `/dev/dri/card0`，用 `drmIsMaster` 检查，必要时调用 `drmSetMaster`。
3. **保存上屏状态。** 根据 connector ID 找已连接且支持 640×480 的模式，优先使用当前 encoder 的 CRTC。没有当前绑定时，主屏路径可从 `possible_crtcs` 选取。用 `drmModeGetCrtc` 保存原状态。
4. **创建可由 CPU 写入的显示帧缓冲。** 用 `DRM_IOCTL_MODE_CREATE_DUMB` 申请 32 bpp 缓冲，用 `drmModeAddFB` 以深度 24、每像素 32 位注册。取得映射偏移后 `mmap` 并清零。绑定上屏后重新查询 CRTC，确认模式有效且 `buffer_id` 正确。
5. **让下屏读取同一份像素。** 通过 DSI-1 当前 encoder 取得不同于主屏的 CRTC，保存下屏原状态。下屏模式必须有效且尺寸一致。执行 `drmModeSetCrtc(fd, target, fb, 0, 0, &lowerId, 1, &previous->mode)`，这里的 `fb` 就是上屏使用的 ID。回读核对并记录 `verified`。辅助屏条件不满足时保留主屏工作。
6. **逐帧只拷贝一次。** GPU 图像复制到读回缓冲，等待对应 fence，非一致性内存先失效刷新。按提交顺序调用 `Display::Present`。在本机小端 CPU 上，BGRA 源可逐行复制，RGBA 源需交换红蓝通道。目标地址用 `map + y * pitch`，每行有效数据为 `640 * 4` 字节。不能把驱动返回的行跨度写死成 2560。
7. **最后叠加准星。** 游戏线程把坐标编码为原子整数 `y * 640 + x`，隐藏值为 −1。显示线程复制完画面再画准星。两屏都会显示，截图和存档缩略图仍取原始游戏像素。截图里看不到准星是预期行为。

**性能经验**　两个屏幕共用的 DRM 帧缓冲、Vulkan 轮换读回缓冲和命令录制槽各有用途。R36 为离屏任务单独分配 fence，只有主画面推进显示轮换。R37 在交替命令槽录制下一轮，提交前仍等待前一轮 GPU 完成。不要为了副屏再跑一次完整战斗渲染，也不要让副屏任务额外推进主画面队列。共享同一帧缓冲不能证明两块面板物理刷新严格同步。

## 4. 从触摸事件生成游戏鼠标事件

### 坐标与事件边界

`Pointer` 以只读、非阻塞方式打开 evdev 节点，用 `EVIOCGABS` 查询 `ABS_MT_POSITION_X/Y` 的最小值与最大值。轴无效时关闭设备，手柄虚拟鼠标仍能单独工作。每次轮询先通过 `SDL_GetWindowSize` 更新窗口尺寸。坐标换算分两步，以下与现有代码等价。

```cpp
float px = std::clamp(639.f * (rawX - minX) / (maxX - minX), 0.f, 639.f);
float py = std::clamp(479.f * (rawY - minY) / (maxY - minY), 0.f, 479.f);
int mouseX = std::lround(px * (windowWidth  - 1) / 639.f);
int mouseY = std::lround(py * (windowHeight - 1) / 479.f);
```

例如轴范围为 0–639、0–479，SDL 窗口为 800×600 时，右下角应得到 (799, 599)。公式假定横屏、同向、全屏铺满。若新面板旋转或 UI 留黑边，应先反向处理旋转、偏移及缩放，再换算到窗口坐标。

|读取到的事件|处理|
|---|---|
|`ABS_MT_SLOT`|只处理槽 0，忽略其他手指。当前没有双指或捏合手势。|
|`ABS_MT_TRACKING_ID`|非负表示触点存在，−1 表示抬起。|
|`ABS_MT_POSITION_X/Y`|暂存原始坐标，等一组数据完整再分发。|
|`SYN_REPORT`|首次接触先释放虚拟鼠标旧按键，再立即移动到触点并按下左键。持续触摸只移动，抬起只释放一次。|
|`SYN_DROPPED`|释放左键，忽略丢失期间的数据，等下一次同步边界。当前没有主动重建全部触点状态。|
|设备断开或不可恢复的读取错误|释放触摸按键并关闭文件描述符。现有实现不自动热插拔重连。|

每轮最多处理 512 条输入记录，避免事件过多占满主循环。触摸在常规手柄模式和虚拟鼠标模式下都可用。游戏收到的是 SDL 鼠标事件，能否滚动、拖动或点击仍由各界面原有鼠标逻辑决定。

### 手柄和触摸共用一条输入链

在 `main.cpp` 中，先执行 `SDL_PumpEvents()` 和 `rgdsPointer.poll(...)`，再用 `rgdsPointer.pop(event) || SDL_PollEvent(&event)` 将合成事件送入原有分发逻辑。保持事件先后顺序，避免同一次点击又直接调用 UI 回调。

|输入|行为|
|---|---|
|R3|按下沿切换虚拟鼠标，退出后等待按键释放和摇杆回中，防止误触。|
|右摇杆|死区 0.20，越过死区后按平方曲线加速，每次移动计算最多取 80 ms，避免卡顿后准星突然跳跃。|
|A / B|左键 / 右键，按住 A 移动可拖动。|
|L1 / R1|向上 / 向下滚动，首次等待 340 ms，之后每 110 ms 连发。|
|下屏单指|触摸期间优先使用触点位置。抬起后需先松开鼠标按键再接受新点击。|

`Pointer::active()` 的返回值是 `enabled || waitRelease`。主循环据此清空普通手柄采样并停用右摇杆相机增量。普通模式单指触摸并不会因此自动屏蔽全部手柄输入。扩展双屏交互时要明确哪一侧接收当前操作。

## 5. 退出和异常恢复

1. 关闭显示前等待异步显示任务退出、GPU 空闲。分别保留下屏和上屏接管前的 CRTC 信息，按下屏、上屏顺序恢复。
2. 若系统菜单已销毁旧帧缓冲，恢复原 ID 可能失败。此时解除本程序的扫描输出绑定，让菜单自行重建。日志中的 `released connector=… to menu` 来自该回退分支；直接恢复成功时不一定出现这行。
3. 解除映射，删除 framebuffer，销毁 dumb buffer，关闭 DRM 文件描述符。不要在任何一个 CRTC 仍引用画面时提前释放它。
4. 启动器退出钩子检查 GPU 占用文件的所有者，只恢复本次接管的驱动。检查 Panfrost 已加载、Mali 模块已退出、渲染设备存在、调频策略恢复。遇到 `CHECK RESTORE` 时检查启动日志，不要直接删除占用文件或无条件卸载驱动。

## 6. 编译、回放与验收

已有本项目 SDK 和依赖时，在工作区根目录增量编译。

```powershell
pwsh -File OpenPAL4/game/ports/linux/rgds/build.ps1
Get-FileHash stage/openpal4/pal4-linux-vulkan
```

首次搭建参考[端口说明](../game/ports/linux/rgds/README.md)。构建脚本输出通用名称 `pal4-linux-vulkan` 和 `OpenPAL4.sh`。旧版 Fast 使用 `OpenPAL4-Fast.sh` 和 `openpal4/pal4-fast`，制作 Fast 包时应核对可执行文件名和启动器相符，避免把整个 stage 当成 Fast 更新包覆盖过去。

**诊断回放**　正式构建明确设置 `-DPAL4_RGDS_POINTER_REPLAY=OFF`。如需复现，另建诊断构建目录，沿用 build.ps1 的 SDK、依赖、工具链及 CMake 参数，将该选项改为 ON，构建 `pal4-linux-vulkan`。诊断程序设 `PAL4_TEST_TOUCH=1` 时通过管道向同一解析器输入按下、移动和抬起；变量未设置时自动模拟虚拟鼠标。代码判断变量是否存在，设为 0 仍会进入触摸分支。诊断版会自动输入，使用隔离存档，不能替换日常版本。

**现场检查**　从 Ports 启动后，在掌机 Shell 查看最近一次运行。启动日志会追加，注意区分历史记录。

```sh
cd /roms/ports/openpal4
grep -E 'RGDS DRM|RGDS lower|touch unavailable|released connector|OpenPAL4 status|RESTORED|CHECK RESTORE' logs/start.log | tail -16
```

以下是 R37 菜单路线 的实机记录，编号只作示例。早期镜像版验收看两个不同 CRTC 指向相同的 FB，当前助手模式应指向不同的 FB、下屏校验成功、触摸轴范围正确，以及退出恢复完成。

```text
RGDS DRM master=1 connector=76 crtc=72 fb=77 640x480
RGDS lower connector=74 crtc=71 fb=77 verified=1
RGDS lower touch /dev/input/event2 X=0..639 Y=0..479
RGDS released connector=74 to menu
RGDS released connector=76 to menu
OpenPAL4 status=0
RESTORED panfrost governor=performance
```

|现象|优先排查|
|---|---|
|上屏也黑，无法取得 DRM master|是否经 Ports 启动，是否先构造 Display，是否误设 `PAL4_R36S_HEADLESS=1`。离屏模式不能验收真屏。|
|上屏正常，下屏无镜像日志|检查主屏选择、BOTTOM、触摸总线路径、TOUCH 是否导出，再检查 DSI-1 当前 encoder、CRTC 和模式。|
|有镜像但触摸无效|检查 `RGDS touch unavailable`、节点权限、MT 坐标轴和槽 0。先确认 SDL 事件进入游戏，再查界面命中区域。|
|点击错位、拖动后按键粘住|检查轴方向和窗口尺寸，确认在 SYN_REPORT 才派发，抬起、丢包和切换模式均有释放。|
|画面颜色异常或错行|核对 RGBA/BGRA、XRGB8888 和驱动实际 pitch。|
|退出后菜单黑屏|检查 CRTC 恢复或解绑、显示任务回收及驱动恢复日志，区分画面释放失败与 GPU 驱动恢复失败。|

**验证边界**　历史触摸回放和虚拟鼠标回放均进入设置页，见触摸截图与虚拟鼠标截图。R37 两轮验证了双屏绑定、输入节点识别及退出恢复。尚未逐项手测实体触屏四角、长拖、手柄与触摸交替、休眠唤醒及所有菜单。本次整理时 SSH 连接超时，未新增实机测量。

## 7. R37 地图版

自由探索时，左侧显示当前场景地图，红点表示玩家。点击地图在区域图和两倍近景间切换。近景在人物离开中心区域时重新居中。没有地图资源时提示“无地图”。右侧六键依次为角色、物品、装备、仙术、任务、系统。未开放的入口灰显。菜单、战斗、对话和 R3 虚拟鼠标模式回到镜像触摸。启动脚本内指定 `export PAL4_RGDS_MAP=0` 可恢复原版镜像。

- [显示管理](../game/ports/linux/r36s/display.cpp) 增加一块 640×480 的 DRM 缓冲，约 1.17 MiB。仅在状态切换时更换下屏 CRTC 的 FB。仍依赖触摸设备，分配失败保留镜像。退出先恢复 CRTC 后释放资源。
- [绘制](../game/ports/linux/rgds/map_panel.h) 直接采样 SceneMinimap 的 ActiveImage 和 Player，按 DisplayMode 保留探索遮罩。普通移动每 125 毫秒检查一次，累计两次绘制间玩家轨迹的包围盒，覆盖探索笔刷和旧标记。切层、缩放或近景重新居中时整图刷新。未额外渲染 3D 场景。
- [触摸分发](../game/ports/linux/rgds/lower.h) 在生成 SDL 鼠标事件前接管地图触摸，至松手才释放。[主循环](../game/app/sdl/main.cpp) 复用原页面权限和快捷操作，禁止打开未解锁页面。

### 掌机微基准与验收边界

测试程序 使用模拟 768×640 纹理、真实 DRM dumb buffer 和模拟切屏回调。六键、锁定、缩放和切屏触点隔离断言通过。每档 200 次移动样本。区域图耗时中位数 0.058 ms，P95 为 0.059 ms。近景中位数 0.136 ms，P95 为 2.414 ms。此测试不接管屏幕。启动器环境下已验证程序版本命令及 SHA256，尚未验证实际切屏、真人触控、战斗回归和游戏帧率。

实机验收时从 Ports 启动「仙剑奇侠传4」，读档进入可控场景，依次验证六键、缩放、R3、进出战斗和退出恢复。用同一存档与路线分别启用和关闭地图，比较帧时间 P95、超过 33 ms 的帧数和切屏停顿。
## 8. R37 地图版补丁 · 上屏同步和下屏按压

探索期间用两个上屏 FB 轮换。OrderedDisplay 写后台缓冲，画完准星后调用 drmModePageFlip，等待 DRM_MODE_PAGE_FLIP_EVENT 才复用上一块。Vulkan 显示线程跳过原来的定时休眠。回到镜像时切回共享 FB。若无法创建后台缓冲或翻页失败则回退，启动器设置 PAL4_RGDS_VSYNC=0 也可关闭。新增约 1.17 MiB 内存。镜像场景仍使用原显示路径。

六个快捷键的按压反馈独立于地图 8 Hz 刷新。按下时高亮并分两步下沉，长按保持，松开后回弹再分发一次。短按至少显示 64 ms，再回弹 32 ms。滑出、输入丢失、切出地图会取消。灰色按钮有轻微反馈，仍受游戏权限限制。掌机模拟触点测试覆盖以上常用动作。测试没有真人触屏。实机日志记录翻页事件和退出恢复。

## 9. 直接启动助手与地图后台换帧

R37 地图修订版在绑定 DSI-1 前调用 [PanelArt::standby](../game/ports/linux/rgds/panel_art.h)，先画无地图占位和灰色按钮。首次自由探索前默认保留助手，R3 可主动切到镜像触控。进入游戏后的菜单与战斗仍保留镜像。启动日志中上屏与下屏 FB 应不同。

全量刷新时在备用 FB 完成绘制，再提交下屏翻页。下屏不申请事件，防止干扰上屏事件消费。若驱动不支持则回退到切换 CRTC。半透明地图像素按实际底色 #112935 合成。普通移动保持局部更新。模拟测试覆盖占位、半透明、十次变焦、前台像素不变及切回区域图逐字节一致。测试用模拟交换回调，实际启动与面板残影仍需目视验证。

## 10. 启动与加载阶段的镜像策略

上次实机日志确认上屏 FB 77、下屏 FB 78 已分离，但用户仍观察到短暂镜像。原逻辑见到单帧自由探索就结束保护，之后失去 HUD 即切回镜像。现由 [PanelMode](../game/ports/linux/rgds/panel_mode.h) 控制，进入加载及返回标题时重置。连续 30 帧自由探索后才允许明确的交互界面自动镜像。保护期内需要触控上屏时按 R3。空闲或 HUD 短暂消失时保持助手。检查 start.log 中 RGDS panel 的 started、fieldFrames、manual、interactive 可区分切换原因。掌机模拟状态测试通过，用户仍在运行旧进程，尚未以新程序冷启动复测。

### 启动保护实机复测

首次启动探针抢占 DRM master，游戏未启动。修正探针使其立即释放主控权后，使用 BananaOS Ports 实际入口完成三轮独立启动。通过 DRM 采样脚本 每次读取后休眠 2 ms，记录缓冲变化与总次数。普通启动 4926 次，标题菜单选择并确认读取隔离档 99 2787 次，青鸾峰移动 8712 次。共 16425 次，含启停阶段。上屏非零 FB 77/80，下屏非零 FB 78/79，无共享编号，未出现镜像切换日志。三次均退出码 0，原入口哈希已核对，驱动恢复。验证范围为显示控制器绑定，未拍摄物理屏幕。

## 11. 下屏山水与玉色快捷键

[素材生成脚本](../game/ports/linux/rgds/panel_skin.py) 通过 Python、Pillow 和 NumPy 合成待机山水、题字、罗盘、六个图标及其按压状态。使用本地 deps/hd-ui-1.0.0 的 toolbar、skins、sprites 和 fonts。执行脚本生成 stage/openpal4/assistant.bin，与 pal4-fast 放在同一目录。启动时检查 PAL4ART2 文件头并加载一次，文件异常则自动使用原界面。

待机画面和青鸾峰地图来自掌机下屏缓冲。隔离测试中同时指定 PAL4_RGDS_QA=1 与 PAL4_RGDS_PANEL_CAPTURE=1 可保存 /tmp/pal4-standby.bgrx、pal4-region.bgrx 或 pal4-close.bgrx，格式为 640×480 BGRX。正式入口关闭截取。按钮触摸区域保持原位，按下和回弹仅替换一枚按钮。

## 12. 七键版

按系统栏顺序显示队列、物品、装备、技能、锻冶、任务、系统。锻冶为零基页面 4，选择器 5。助手与系统栏共用 Enabled，要求队伍已准备且第四位成员的物品栏已启用。旧版检查 game_entries.Get(0) 的判断错误，已移除。图集版本 PAL4ART3，六组状态各七枚按钮。按钮宽 172、高 60，起点 (456,12)，纵向间距 66。第五键 y 为 276 至 335。掌机模拟触点测试覆盖七键、锁定与解锁、相邻间隙及缩放。运行中的旧进程未中断。布局预览

### 七键实机回归

诊断构建在 RG DS 上以管道向原触摸解析器送入七组按下和松开事件，比较实际页面编号以及系统栏各项是否启用。隔离档 99 中第 5 键灰显，其余六项打开正确。第二轮仅在隔离进程内模拟第四人可用，不导出存档，此时第 5 键开启并进入锻冶，权限项 0 仍为零。两轮退出码 0。对照截图及实机日志。正式包关闭触摸回放，另测启动、读档与退出。


## R37 手柄控制下屏地图

自由探索先按住 L2，点左选全图，点右选近景。按下沿写入 lowerPanel.zoom，复用触摸的地图缓存和刷新判断，避免长按反复重绘。上下调整主屏镜头。诊断回放确认 zoom 从 0 到 1 再到 0，七键 MENU7 PASS，第五项按当前剧情锁定。诊断构建启用 PAL4_RGDS_POINTER_REPLAY，使用隔离档、--hidden、PAL4_RGDS_QA=1 和 PAL4_TEST_WALK=1 复测走跑。

## R37 只用 R3 切换镜像

默认双屏配置下用 Pointer::mirror() 读取 R3 开关。active() 包含退出后的松键保护，不能用它决定显示。触摸设备断开也不再视为持续触摸。对话等非探索阶段 MapPanel 取消输入，冻结最后的助手帧，不传空地图触发重绘。R3 镜像期间加载场景仍维持镜像。关闭地图功能或驱动无法分配助手缓冲时仍走原有降级路径。
诊断构建使用 PAL4_RGDS_QA=1、PAL4_TEST_FREEZE=1 和 --hidden，青鸾峰隔离档 99。用独立 DialogServices 显示和关闭八轮测试对白，间隔四帧，288 帧可见，错误 0。模拟 R3 往返一次，下屏 DRM 记录在测试中为 78 → 77 → 78。七键回归 MENU7 PASS。未覆盖全部剧情。
