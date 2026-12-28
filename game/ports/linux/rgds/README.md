# OpenPAL4 for RG DS

适配 BananaOS 的 AArch64 版本。前台从 Ports 运行 OpenPAL4，使用 DSI-2 上屏 640×480。DSI-1 下屏显示独立地图和七键助手，按 R3 切换镜像触摸。安装包已集成 Vulkan 驱动、切换脚本与视频解码库，无需安装 Peel3DS 或 Bilinana。适用于 BananaOS 内核 `7.2.7-banana`，仍需正版游戏数据和高清 UI 包。实测 BananaOS 0.8.1。退出时恢复 Panfrost。升级请同时覆盖中文启动脚本、程序和整个 `openpal4/runtime/` 目录。

## R37 七键助手

自由探索时点击地图可切换区域图和近景图。右侧依次为队列、物品、装备、技能、锻冶、任务、系统。按钮按下时下沉，松开后触发，滑出取消。灰显与游戏系统栏采用同一判断，锻冶需要第四位成员的物品栏可用。仅按 R3 才切换到镜像鼠标操作，再按一次返回助手。对话、剧情、战斗和菜单期间保留最后的助手画面，暂停地图更新和助手触摸，恢复探索后自动启用。

助手界面使用上游高清 UI 图标与字体。启动器从 openpal4/assistant.bin 加载图集，缺失时使用简易样式。设置 PAL4_RGDS_MAP=0 可恢复镜像，PAL4_RGDS_VSYNC=0 可关闭探索时的上屏垂直同步。

## 文件和操作

- 从 [最新 Release](https://github.com/jimowo/OpenPAL4-RGDS/releases/latest) 下载安装包，解压到 `roms/ports/`，确保 `仙剑奇侠传4.sh` 与 `openpal4/` 并列。首次安装需按 Release 说明另装高清界面包并复制正版游戏数据。
- 把本人正版安装的 gamedata 目录放入 openpal4，保留内部目录层级。将上游高清界面包解压到 openpal4/ui，确认能看到 ui/manifest.json、ui/layouts 和 ui/fonts。
- 自由探索时方向键八向走路，左摇杆越过死区后跑步，右摇杆控制视角。Start 打开系统页面，菜单中方向键选择，A 确定，B 返回。
- 探索时先按住 L2，再点方向键。上拉近镜头，下拉远镜头，左切下屏全图，右切下屏近景。松开方向键后可继续走路。内置手柄按机身键帽映射。
- 正式存档位于 openpal4/user/pal4/save，日志位于 openpal4/logs。更新前保留 user 目录。测试用的 qa 目录与正式存档分开。
- 请通过系统的 Ports 菜单启动。直接从 SSH 运行时，菜单可能仍持有 DRM master，无法上屏。调试时设置 PAL4_R36S_HEADLESS=1 可离屏运行。
- 默认关闭阴影和多重采样，保留场景静态缓存。对内存敏感的关卡可以设置 PAL4_LOW_MEMORY=1，代价是降低纹理分辨率并禁用部分缓存。
- 本机扬声器采用独立的 ALSA 混音配置，让 SDL_mixer、OpenAL 和影片音频共享输出。其他音频路由沿用系统配置。不会修改系统音量或覆盖全局 ALSA 配置。

### 虚拟鼠标模式（R3）

按下右摇杆（R3），下屏会镜像上屏。用右摇杆把黄色准星移到目标上，**按 A 就是单击鼠标左键**。

| 操作 | 按键或手势 |
| --- | --- |
| 移动指针 | 右摇杆，轻推慢移，推到底快速移动 |
| 鼠标左键 | A，或单指轻点下屏 |
| 鼠标右键 | B |
| 拖动 | 按住 A 并移动右摇杆，松开 A 放下。也可用单指在下屏按住拖动 |
| 滚轮向上 / 向下 | L1 / R1 |
| 退出并返回下屏助手 | 再按一次 R3，松开按键并让右摇杆回中 |

未实现多点手势。各界面实际支持的点击和滚动操作取决于原有鼠标逻辑。可在启动前设置 PAL4_RGDS_BOTTOM=0 关闭下屏镜像和触摸。

## Windows 构建

工作目录包含 OpenPAL4 源码目录，上一级放置 rgds-sdk，内含 Zig 0.13、CMake、Ninja 和 ARM64 SDL2、DRM、Vulkan 开发文件。使用 Python 3.12 以上和 PowerShell 7，从工作目录执行以下命令。

```powershell
git clone https://github.com/jimowo/OpenPAL4-RGDS.git OpenPAL4
python -B OpenPAL4/game/ports/linux/rgds/prepare.py
pwsh -File OpenPAL4/game/ports/linux/rgds/build.ps1 -Fresh
python -m pip install Pillow numpy
python OpenPAL4/game/ports/linux/rgds/panel_skin.py
```

prepare.py 下载交叉链接所需的开发库、主机着色器工具和上游高清界面包，校验后的界面位于 deps/hd-ui-1.0.0。构建时通过 CMake 获取固定版本 SDL2_mixer 2.8.1 并静态启用 minimp3。程序和着色器输出到 stage，游戏数据和 UI 单独放置。增量构建可省略 -Fresh。

构建需要外部 rgds-sdk。目录应包含 ziglang/zig.exe、tools/bin/ninja.exe、tools/cmake/data/bin/cmake.exe 和 sysroot 下的 include、lib。SDK 和游戏资源未随仓库发布。生成的 stage/openpal4/pal4-linux-vulkan 与 stage/OpenPAL4.sh 配套。从 Release 安装包复制 openpal4/runtime 到 stage/openpal4/，用本目录 vulkan.sh 覆盖 runtime/vulkan.sh。发布时将程序改名为 pal4-fast，并把脚本内 pal4-linux-vulkan 同步改成 pal4-fast。保留 user 目录。

prepare.py 会校验配套源码包并解压 FFmpeg 头文件和链接库。自行编译时在源码包目录解压 FFmpeg 源码，按 build-ffmpeg.sh 的说明构建。仅启用 Bink 解复用及视频、音频解码，动态链接 LGPL 版 FFmpeg。内核模块源码与构建说明见源码包的 vulkan-driver.tar.gz。

## 数据校验

```powershell
python OpenPAL4/game/ports/linux/rgds/manifest.py "D:\SteamLibrary\steamapps\common\Chinese Paladin 4" data.sha256
```

把 data.sha256 复制到掌机的 openpal4 下，从该目录执行 sha256sum -c data.sha256。文件名和内容以本人的安装为准。请勿将原版游戏文件、个人存档或测试日志提交到源码仓库。

## RG DS 性能设置

默认开启性能档，探索目标为 60 FPS，读档、进洞及转场可能有停顿，帧率上限仍可在游戏设置中选择。保留 640×480 双屏显示，缩短密集场景中部分带透明纹理物件的显示距离，并对静态镂空材质采用单次绘制。远处枝叶可能随靠近才出现，半透明边缘会变硬。已有游戏内远景选项优先。

在 仙剑奇侠传4.sh 的性能档判断行前加入 export PAL4_RGDS_PERFORMANCE=0 可关闭这两项画质取舍。若曾在游戏设置中保存简化远景，也需在游戏内关闭。可单独设 PAL4_RGDS_CUTOUT=0 恢复两次绘制，或将 PAL4_RGDS_FOLIAGE 从 32 调高到 100 延长显示距离。

异步显示默认开启，游戏逻辑运行期间等待 GPU 并读回上一帧。设 PAL4_RGDS_ASYNC=0 可切回同步显示。可用 PAL4_VULKAN_DFF_CULL_WORKER=1 恢复后台场景剔除。
