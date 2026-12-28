![仙剑奇侠传四 RG DS 双屏实机画面，主屏青鸾峰探索，副屏地图与七键助手](https://github.com/jimowo/OpenPAL4-RGDS/releases/download/rgds-r37-walk/RGDS-dual.png)

# RGDS双屏七键助手版

## 系统依赖

- RG DS 标准版，BananaOS（ARM64），实测系统版本 0.8.1。
- 内核版本须为 `7.2.7-banana`，可用 `uname -r` 查看。安装包已包含对应驱动和视频解码库，无需安装 Peel3DS 或 Bilinana。
- 需自备正版《仙剑奇侠传四》PC 版游戏数据，并下载高清界面包 1.0.0。

## 安装方法

1. 下载 [OpenPAL4-RGDS-R37-Standalone.zip](https://github.com/jimowo/OpenPAL4-RGDS/releases/download/rgds-r37-walk/OpenPAL4-RGDS-R37-Standalone.zip)。
2. 将安装包解压到存储卡的 `roms/ports/`，让 `仙剑奇侠传4.sh` 与 `openpal4/` 并列。避免多套一层压缩包目录。
3. 下载 [OpenPAL4 高清界面包 1.0.0](https://github.com/betesla/OpenPAL4/releases/download/hd-ui-v1.0.0/OpenPAL4-HD-UI-1.0.0.zip)，把压缩包内容解压到 `roms/ports/openpal4/ui/`。确认该目录直接包含 `manifest.json`、`layouts` 和 `fonts`。
4. 从正版 PC 安装目录完整复制 `gamedata` 文件夹到 `roms/ports/openpal4/`，确认能看到 `openpal4/gamedata/database.cpk`。保留原有大小写与子目录。
5. 在掌机 Ports 菜单选择「仙剑奇侠传4」。首次启动需要加载资源，请等待标题界面出现。

## 按键操作

| 操作 | 按键 |
| --- | --- |
| 八向走路 | 方向键，可斜走 |
| 跑步 | 左摇杆 |
| 转动视角 | 右摇杆 |
| 拉近、拉远上屏镜头 | 按住 L2，再点 ↑、↓ |
| 下屏区域全图、近景图 | 按住 L2，再点 ←、→ |
| 菜单选择、确认、返回 | 方向键、A、B |
| 打开系统页 | 自由探索时按 Start |
| 镜像上屏并开启虚拟鼠标 | 按下右摇杆（R3），再按一次返回助手 |

组合键每点一次生效一次。先松开 L2 也不会误走，松开方向键后再按即可走路。

### 下屏助手

下屏默认显示助手。对话、剧情、战斗和菜单期间，助手暂停响应，回到探索后恢复。探索时轻触下屏地图切换区域图和近景图。右侧七键依次为队列、物品、装备、技能、锻冶、任务、系统。松开触发，滑出取消。灰色表示游戏尚未开放该项。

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
