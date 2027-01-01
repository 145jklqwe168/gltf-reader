﻿# player —— glTF / GLB 动画播放器（Win7 可用）

C++ + OpenGL + GLFW + GLAD + Dear ImGui + cgltf，自带一个像视频播放器的界面：
底部进度条可以点、可以拖，拖到一半停住，再按播放就从那里继续。

打开就能看到一个纸箱子的双盖翻开动画（`box.gltf`，动画名 `animation.model.new`，1.5 秒）。

---

## 一、Dev-C++ 5.11 编译（最常用）

1. 解压 `player.7z` 到任意目录（**路径里不要有中文和空格**，老编译器容易出错）。
2. 双击 `player.dev`，Dev-C++ 会自动打开 25 个编译单元（源码 + GLFW + ImGui + glad + cgltf）。
3. 直接按 **F11**（编译并运行）。

工程文件里已经设好了这些，一般不用改：

| 项目 | 值 |
|---|---|
| 包含目录 | `third_party;third_party/glad;third_party/glfw/include;third_party/glfw/src;third_party/imgui;third_party/imgui/backends;src` |
| C++ 参数 | `-std=c++14` |
| C 参数 | `-std=gnu99` |
| 链接参数 | `-static -lopengl32 -lgdi32 -luser32 -lshell32 -ldinput8 -ldxguid -static-libgcc -static-libstdc++` |

如果你在 Dev-C++ 里新建工程自己加文件，**这几个链接库一个都不能少**：
`-lopengl32`（OpenGL）、`-lgdi32 -luser32 -lshell32`（GLFW 用）、`-ldinput8 -ldxguid`（GLFW 的手柄支持）。
忘了 `-ldinput8` 会报一堆 `DirectInput8Create` 未定义。

## 二、双击 build.bat 一键编译

`build.bat` 会自动在下面这些位置找 Dev-C++ 自带的编译器：

```
C:\Program Files (x86)\Dev-Cpp\MinGW64\bin
C:\Program Files\Dev-Cpp\MinGW64\bin
C:\Dev-Cpp\MinGW64\bin
C:\Dev-Cpp\MinGW32\bin
C:\TDM-GCC-64\bin
```

找到就依次编译，最后生成 `player.exe`。找不到就报错让你检查 PATH。

## 三、命令行编译

```
mingw32-make -f Makefile.win
```

或者手动：

```
g++ -std=c++14 -O2 -Ithird_party -Ithird_party/glad -Ithird_party/glfw/include ^
    -Ithird_party/glfw/src -Ithird_party/imgui -Ithird_party/imgui/backends -Isrc ^
    main.cpp src/model.cpp third_party/imgui/*.cpp third_party/imgui/backends/*.cpp ^
    -x c src/cgltf_impl.c third_party/glad/gl.c third_party/glfw/src/*.c ^
    -o player.exe -static -lopengl32 -lgdi32 -luser32 -lshell32 -ldinput8 -ldxguid
```

（glad / GLFW 的 `.c` 用 `gcc -std=gnu99` 编译；`cgltf_impl.cpp` 是 C++ 单元，跟着 g++ 走。）

---

## 四、运行

```
player.exe "D:\models\场景.glb"        路径有空格就用英文双引号
player.exe                             不带参数：读 player.exe 同目录的 box.gltf
player.exe --anim 1 "model.glb"        直接播第 1 个动画（从 0 开始数）
```

打开程序后也可以点右下角「打开模型」，用它自带的文件浏览器选 `.gltf` / `.glb`，双击即打开。

## 五、操作

| 操作 | 效果 |
|---|---|
| 左键拖动 | 平移视角 |
| 右键拖动 | 旋转视角（轨道相机） |
| 滚轮 | 缩放 |
| 点/拖底部进度条 | 跳到任意时间；拖着不放就一直跟着鼠标走 |
| 播放 / 暂停按钮（或空格） | 停在当前位置，再按继续 |
| 重播按钮（或 R） | 回到 0 秒重新播 |
| F | 视角回到模型正中 |

进度条和视角不冲突：鼠标压在界面任何地方时，3D 视角不会跟着动（用的是 ImGui 的 `WantCaptureMouse`）。

## 六、能读到什么

- `.gltf`（JSON）和 `.glb`（二进制）自动判断，看文件头 `glTF` 魔数。
- 节点层级（父子关系、TRS），网格，`pbrMetallicRoughness` 的 `baseColorFactor` 和基础色贴图。
- 动画：translation / rotation / scale 三种通道，LINEAR、STEP、CUBICSPLINE 插值；旋转用四元数 slerp。
- 蒙皮：JOINTS_0 / WEIGHTS_0 + inverseBindMatrices，**在 CPU 上**算顶点（老显卡也扛得住，不用 uniform buffer）。
- 材质双面（`doubleSided`）会被当成双面渲染，避免薄片消失。
- 贴图可以是外部 png 文件，也可以是内嵌的 `data:image/png;base64,...`（Blockbench、网页导出常见）。
  小于 128 像素的贴图按最近邻采样，保持像素风不糊。

不支持：变形目标（morph target / 表情）、KHR_ 那些扩展纹理、骨骼超过 4 影响的顶点（多于 4 个权重的只取前 4 个）。

## 七、为什么用 OpenGL 2.1 而不是 3.3

Win7 那批集显（Intel HD 2000/3000 之类）最高只到 OpenGL 3.1，要 3.3 的核心模式直接开窗失败。
所以这里用 **GL 2.1 + GLSL 1.20**，配合 ImGui 的 opengl2 后端，覆盖面最大。
代价是模型顶点每帧在 CPU 上算蒙皮——对这种规模的模型（几千到几万顶点）完全够用。

启动时控制台会打印 `OpenGL 版本 / 显卡`，如果窗口是黑的，先看这行是不是只有 `1.1`（那就是没装显卡驱动，变成了 GDI 软件渲染）。

## 八、文件说明

| 路径 | 内容 |
|---|---|
| `main.cpp` | 窗口、主循环、视角控制、文件浏览器、信息面板 |
| `src/model.cpp/.h` | cgltf 加载、节点层级、动画采样、CPU 蒙皮、OpenGL 绘制 |
| `src/math3d.h` | 矩阵 / 四元数（列主序，直接喂给 `glUniformMatrix4fv`） |
| `src/camera.h` | 轨道相机 |
| `src/timeline.h` | 播放状态机（播放/暂停/跳转/循环），和界面无关，方便单测 |
| `src/playbar.h` | 底部播放条，全部用 DrawList 画，不依赖字体 |
| `src/cgltf_impl.cpp` | cgltf 的实现单元（单头库只在这里实例化一次；**用 C++ 编译**，见下面第一条常见问题） |
| `third_party/` | GLFW 3.3.9 源码（Win32 子集）、Dear ImGui 1.90.9、glad（GL 2.1 兼容）、cgltf、stb_image |
| `box.gltf` | 样例：纸箱，两个铰链盖，动画 `animation.model.new`，1.5 秒闭合→翻开→闭合 |
| `box_simple.gltf` | 样例：更简单的木箱，单盖翻起，动画 `animation.model.new`，2.6 秒 |
| `skinned.gltf` | 样例：两根骨骼的蒙皮条带，动画 `wave`，用来验证 CPU 蒙皮 |
| `tools/make_samples.py` | 上面两个样例的生成脚本（Python 3，可选） |

## 九、常见问题

**编译报 `[Error] 'for' loop initial declarations are only allowed in C99 or C11 mode`（cgltf.h 里那一堆 `for (cgltf_size i = 0; ...)`）**
Dev-C++ 5.11 自带的 TDM-GCC 默认按 **C89** 编 `.c` 文件，而 cgltf 是 C99 写的。
本包已经修好了：cgltf 的实现单元改名 `src/cgltf_impl.cpp`，交给 g++ 按 `-std=c++14` 编，工程里 C 文件另外加了 `-std=gnu99`。
如果你手上是旧包，两种改法任选：
1. 用新包（重新解压覆盖）；
2. 手动：把 `src/cgltf_impl.c` 改名成 `src/cgltf_impl.cpp`，Dev-C++ 里右键该文件 → 属性 → 勾上「当作 C++ 编译」；或者在「工具 → 编译选项 → 编译器」的「编译时加入以下命令」里填 `-std=gnu99`。

**编译报 `#error "No supported window creation API selected"`（GLFW 的 internal.h 里）**
GLFW 官方只在自己 CMake 构建时才把 `glfw_config.h` 包含进来（靠 `_GLFW_USE_CONFIG_H` 宏），
用 Dev-C++ 或 mingw32-make 直接编源码时这个宏不存在，于是「没有选择平台」。
本包已修好：`third_party/glfw/src/internal.h` 改成无条件包含 `glfw_config.h`，而 `glfw_config.h` 里写死了 `#define _GLFW_WIN32`。
如果你手上是旧包，手动两种改法：
1. 重新下新包覆盖；
2. 或者给 GLFW 那几个 `.c` 加编译宏 `-D_GLFW_WIN32`（等价于 `-D_GLFW_USE_CONFIG_H`）：Dev-C++ 里在「工程 → 工程属性 → 编译器」的 C 参数里加，`build.bat` / `Makefile.win` 里加到 `CFLAGS`。

**编译报 `undefined reference to glXxx`**：没链接 `-lopengl32`，或者没把 `third_party/glad/gl.c` 加进工程。

**编译报 `cannot find -ldinput8`**：Dev-C++ 装的是 32 位版但用的是 64 位库，或反过来；换成对应的 MinGW 版本。

**窗口一闪就退**：控制台会打印原因（找不到 `box.gltf`、文件不是 glTF、着色器编译失败）。程序不会因为读不到模型就崩，会停在「没有模型」窗口让你自己选文件。

**模型很暗**：着色是两盏固定方向灯 + 环境光，没有做 PBR/IBL，暗色材质会显得更暗，用滚轮拉近看更清楚。

**中文界面变成方块**：程序会依次尝试 `C:/Windows/Fonts/msyh.ttc`、`simhei.ttf`、`simsun.ttc`；都没有就自动退回英文标签。Win7 一般自带微软雅黑，正常不会出现。
