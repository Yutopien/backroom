# 计算机图形图像处理上机作业 —— 第一人称低恐后室

本目录是根据 `上机说明.pdf` 和 `上机准备` 环境包搭好的 Visual Studio 2022 工程，当前已完成场景主体、低恐氛围、自动截图和项目说明文档。

> **项目说明文档（在线预览）**：[项目说明文档.md](项目说明文档.md)  
> 下载版：[项目说明文档.pdf](项目说明文档.pdf) · [项目说明文档.docx](项目说明文档.docx)

## 1. 快速开始

- 用 VS2022 打开 `build/Backrooms.sln`，选择 `Release | x64`（或 `Debug | x64`），生成并运行 `Backrooms`。
- 如果是新拉取仓库（没有 `build` 目录），先执行下面的 CMake 命令生成 `build/Backrooms.sln`。
- 项目说明文档在仓库根目录：`项目说明文档.pdf`（阅读）/ `项目说明文档.docx`（编辑）。
- 或使用命令行：

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
.\bin\Release\Backrooms.exe
```

运行后：

- 鼠标：转动视角（启动时鼠标被锁定，按 `ESC` 退出）
- `W A S D`：前 / 左 / 后 / 右移动
- `Shift`：加速
- 滚轮：缩放视角
- `-` / `=`：降低 / 提高鼠标灵敏度（窗口标题会显示当前 `Sens` 值）
- 游戏窗口会禁用输入法关联，中文输入法不会拦截 WASD 和鼠标输入
- 窗口标题：每 0.5 秒刷新 `FPS` 和相机坐标 `(x, y, z)`
- 右上角：俯视小地图（黄色方块是玩家位置）
- 自动截图：在工程根目录运行 `bin/Release/Backrooms.exe --tour docs/tour`，会生成 8 张不同区域/光照条件的 PPM 截图（`docs/tour` 下另有转换后的 PNG）

## 2. 环境

| 组件 | 版本 / 位置 |
|---|---|
| Visual Studio | Community 2022 17.14，MSVC 14.44，Windows SDK 10.0.26100 |
| CMake | 3.31.6（VS2022 自带；`上机准备` 里的 `cmake-4.1.2-windows-x86_64.msi` 未安装也不影响） |
| GLFW | 3.4，源码编译，`OpenGL/libs/glfw3.lib`（Release）/ `glfw3d.lib`（Debug） |
| GLAD | OpenGL 3.3 core，`OpenGL/include/glad` + `OpenGL/src/glad.c` |
| GLM | 0.9.8.5，header-only，`OpenGL/include/glm` |

## 3. 目录结构

```text
dsh/
├─ CMakeLists.txt              # 工程构建脚本
├─ build/Backrooms.sln         # VS2022 解决方案（由 CMake 生成）
├─ bin/Release/Backrooms.exe   # 可执行文件
├─ 项目说明文档.docx          # 项目说明文档 Word 版（仓库第一层）
├─ 项目说明文档.pdf           # 项目说明文档 PDF 版（仓库第一层）
├─ 项目说明文档.md            # 项目说明文档在线预览版（GitHub 原生渲染）
├─ src/
│  ├─ main.cpp                 # 窗口、输入、主循环、第一人称移动与碰撞
│  ├─ Scene.h / Scene.cpp      # 随机迷宫、程序化网格与贴图、灯光、小地图
│  ├─ Shader.h                 # 老师提供的着色器工具类
│  └─ Camera.h                 # 老师提供的第一人称相机类
├─ shaders/
│  ├─ scene.vert / scene.frag  # 场景主着色器（光照 + 雾）
│  ├─ flat.vert / flat.frag    # 灯管纯色绘制
│  └─ minimap.vert / minimap.frag
├─ tools/
│  └─ make_project_doc.py      # 生成 docs/项目说明文档.docx
├─ OpenGL/
│  ├─ include/                 # GLFW / GLAD / GLM 头文件
│  ├─ libs/                    # glfw3.lib / glfw3d.lib
│  └─ src/glad.c
└─ docs/
   ├─ screenshot_env_black_window.png
   ├─ screenshot_scene_skeleton.png
   ├─ screenshot_scene_slopes.png
   ├─ screenshot_scene_atmosphere.png
   ├─ tour/                         # 自动截图生成的 8 张 PNG
   └─ tour_contact_sheet.png        # 8 张截图的拼图预览
```

## 4. 已实现的骨架功能

- 每次启动随机生成 **29 × 29 网格**的连通迷宫布局（包含随机房间、环路和分支）；生成后会统计并校验 **可走格、死胡同、岔路口、转角、直线走廊段、BFS 连通性**，不满足约束会自动换种子重试。
- **连续高度场 / 上下坡**：地图中随机叠加 1~2 个平缓坡地，地面四个角的高度连续变化（高度范围约 -0.6 ~ 0），相机按地面高度自动升降；同时保留大量平地。
- 场景几何全部由代码生成的顶点数据构成：地面、天花板、墙体、灯管，无外部模型。
- 程序化贴图：墙纸竖条纹 + 污渍、地毯颗粒噪声、天花板方格，运行时由算法生成，无外部图片。
- 顶点/片元着色器为独立的 `.vert` / `.frag` 文件，运行时从磁盘读取并编译（使用老师提供的 `Shader.h`）。
- 第一人称相机：WASD、鼠标视角、Shift 加速、滚轮缩放（使用老师提供的 `Camera.h`）。
- 碰撞：按网格做圆-格碰撞检测，X / Z 分轴处理，不能穿墙。
- 光照：多盏黄色荧光灯点光源，按距离衰减；每帧只把离相机最近的 16 盏传给 shader；每盏灯亮度有随机差异，离玩家最近的那盏会做明显的“坏灯管”闪烁。
- 雾：线性雾，`uFogStart` / `uFogEnd` 可调；叠加轻微屏幕暗角，增强压抑感。
- 场景细节（全部程序化几何/纹理）：深色踢脚线、少量暗门与门框、天花板通风口、缺失的吊顶格、墙面水渍/滴痕、地毯污渍、天花板水渍。
- 窗口标题：周期性刷新 FPS 与相机坐标 `(x, y, z)`。
- 右上角小地图：迷宫俯视图 + 黄色玩家标记。
- 轻量低恐氛围：低照度、近距雾、随机亮度、灯管故障闪烁、污渍与暗角；不做全屏强闪。

## 5. 与上机说明的差距（TODO）

当前已经完成场景主体、低恐氛围、自动截图和项目说明文档，剩余主要是提交环节：

- [ ] **低恐氛围继续深化（可选）**：目前已有低照度、雾、灯管故障闪烁、污渍和暗角；可继续增加空间设计、远景剪影、灯光故障区域等。
- [ ] **上传公开代码仓库**并把仓库地址填入腾讯文档本人所在行。
- [ ] 如果提交格式要求 PDF，可直接使用 `docs/项目说明文档.pdf`；如需修改文档，用 `tools/make_project_doc.py` 重新生成 DOCX 后再导出 PDF。

## 6. 已知说明

- 本机 VS2022 自带 CMake 3.31.6，已足够构建 GLFW；`上机准备` 中的 CMake 4.1.2 MSI 未安装。
- 工程路径包含中文，已在 `CMakeLists.txt` 中设置 `TrackFileAccess=false` 并加 `/utf-8`，避免 MSBuild 的 `TRK0002` 和源文件编码问题。
- Debug 和 Release 分别链接 `glfw3d.lib` / `glfw3.lib`，两个配置都已验证可编译。
