# 实验一：OpenGL 基础图形与三维交互模型

## 目录说明

- `demo1/`：基础程序 —— 基于 GLFW 与 OpenGL 创建 640×480 窗口，按逆时针顶点顺序居中绘制白色实心正方形，并在窗口缩放时通过正方形视口保持等比不拉伸。
- `demo2/`：三维交互程序 —— 在模块化封装（`myInit` / `myDisplay` / `myClose`）基础上绘制 6 顶点 8 三角面的彩色菱形八面体晶体，支持双光源固定管线光照、顶点色平滑插值及多方式交互。
- `实验报告.pdf`：完整实验报告（含环境说明、实现原理与运行截图）。

## 构建与运行

### Linux / WSL2 (Ubuntu)

先确保系统已安装编译工具与依赖库：

```bash
sudo apt-get update
sudo apt-get install -y build-essential cmake pkg-config libglfw3-dev libgl1-mesa-dev
```

编译并运行 `demo1`（或将路径替换为 `demo2`）：

```bash
cd demo1
mkdir -p build && cd build
cmake ..
make
./demo1
```

### Windows (MSYS2 UCRT64)

```bash
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-glfw
cd demo2
cmake -B build -G "MinGW Makefiles"
cmake --build build
./build/demo2.exe
```

## Demo 2 交互操作说明

| 操作 | 功能 |
| --- | --- |
| 鼠标左键拖拽 | 绕 X/Y 轴自由旋转晶体，多角度观察 |
| 鼠标滚轮 | 缩放相机观察距离 |
| `W` 键 | 开启 / 关闭三角网格线框叠加显示 |
| `Space` 键 | 开启 / 暂停自动缓慢旋转 |
| `R` 键 | 重置视角与所有显示状态 |
| `ESC` 键 | 退出程序 |
