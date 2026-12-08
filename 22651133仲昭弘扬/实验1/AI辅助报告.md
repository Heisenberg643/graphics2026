### ① 登录 GitHub，Fork 课程仓库

登录 GitHub，打开[课程仓库](https://github.com/blighli/graphics2026)，点 **Fork → Create fork**，仓库名保留 `graphics2026`。

看左上角的仓库名。老师的仓库显示 `blighli / graphics2026`；Fork 成功后，斜杠前面会变成自己的用户名。这份副本用来接收你上传的作业。已经 Fork 过就打开自己的副本。

### ② 把自己的仓库下载到电脑

在**自己的仓库网页**点 **Code → HTTPS**，复制地址。用资源管理器打开准备存放作业的文件夹，点地址栏，输入下面一行并按回车。

```text
cmd
```

命令提示符会直接开在选好的文件夹里。以下 CMD 示例中，`rem` 开头的行是注释，手动操作时只需输入它下面的命令。

```cmd
rem 检查 Git 是否可用，看到版本号再继续
git --version

rem 输入 git clone 和一个空格，粘贴自己复制的 HTTPS 地址，再按回车
rem 下面以 lin-demo 为例，执行时请使用自己的仓库地址
git clone https://github.com/lin-demo/graphics2026.git

rem 下载完成后，进入刚生成的仓库目录
cd graphics2026

rem 核对 origin 后面的用户名和仓库名是否与自己的 Fork 一致
git remote -v
```

如果第一行提示找不到 Git，先安装 [Git for Windows](https://git-scm.com/downloads/win)，重新打开 CMD。已经下载过仓库时，在已有仓库目录打开 CMD，直接执行块中的最后一条命令。

### ③ 建立作业分支，放好项目文件

在仓库目录执行：

```cmd
rem 首次做作业：创建 hw01 分支，并切换到它
git switch -c hw01

rem 查看当前分支，应显示 hw01
git branch --show-current
```

以后从其他分支回来继续做这次作业时：

```cmd
rem 切换到已经存在的 hw01 分支
git switch hw01
```

打开 VS Code，点 **文件 → 打开文件夹**，选择刚下载的 `graphics2026`。在左侧新建以自己的“学号姓名”命名的文件夹，再在里面建 `实验1`。源码和配置按下面的位置放置：

```text
学号姓名/
└── 实验1/
    ├── rectangle/
    │   ├── main.c
    │   └── CMakeLists.txt
    └── triangle/
        ├── main.c
        └── CMakeLists.txt
```

每个程序有自己的源码和构建配置。如果拿到的是代码文本，右键对应目录 → **新建文件**，按图中名称命名，粘贴对应内容，按 **Ctrl+S** 保存。已有这些文件就直接使用。

### ④ 检查电脑上的编译工具

```cmd
rem GCC 编译 C 源码。确认版本，并检查目标是否为 x86_64-w64-mingw32
gcc --version
gcc -dumpmachine

rem CMake 读取工程配置，Ninja 按生成的规则构建。分别查看版本
cmake --version
ninja --version
```

三种工具都能找到，且 GCC 面向 64 位 Windows，就继续第⑤步。

只缺 CMake 或 Ninja 时，执行对应的一行，装完重新打开 CMD 检查版本：

```cmd
rem 缺 CMake 时执行
winget install --id Kitware.CMake -e

rem 缺 Ninja 时执行
winget install --id Ninja-build.Ninja -e
```

缺 GCC 时，可按 [MSYS2 安装说明](https://www.msys2.org/) 安装 64 位工具链。在安装器打开的 **UCRT64** 窗口运行：

```bash
# 在 MSYS2 UCRT64 中安装 64 位 GCC
pacman -S mingw-w64-ucrt-x86_64-gcc
```

安装后在 Windows 搜索“编辑帐户的环境变量”，选用户变量 **Path → 编辑 → 新建**，填入 MSYS2 安装目录下的 `ucrt64\bin` 完整路径。重新打开 CMD，检查 GCC 版本：

```cmd
rem 回到新开的 CMD，确认能找到刚装好的编译器
gcc --version
```

### ⑤ 下载 GLFW，找到要交给 CMake 的目录

在 [GLFW 下载页](https://www.glfw.org/download.html) 选 **64-bit Windows binaries**，解压到自己存放开发工具的位置。找到同时包含 `include` 和 `lib-mingw-w64` 的那一层。打开确认里面分别有 `include\GLFW\glfw3.h` 和 `lib-mingw-w64\libglfw3.a`。已有这两个文件就用现有目录。

回到同时看得到两个文件夹的那一层，点地址栏复制路径。下面用 `D:\tools\glfw` 举例，**执行配置命令时，将这一段换成刚复制的实际路径，保留命令里的双引号**。

### ⑥ 配置、编译并运行蓝色方块

打开自己的 **实验1** 文件夹，确认能同时看到 `rectangle` 和 `triangle`。在地址栏输入下面一行，按回车：

```text
cmd
```

下面两节都在这个 CMD 窗口操作。

```cmd
rem 配置：从 rectangle 读取源码，在 build\rectangle 生成构建规则
rem 把 D:\tools\glfw 换成第⑤步复制的 GLFW 路径，保留双引号
cmake -S rectangle -B build\rectangle -G Ninja -DCMAKE_C_COMPILER=gcc "-DGLFW_ROOT=D:\tools\glfw"

rem 看到 Generating done 后，编译刚配置的工程
cmake --build build\rectangle

rem 编译成功后，打开生成的方块程序
build\rectangle\rectangle.exe
```

窗口中央应出现蓝色正方形。按 **Win+Shift+S** 截取程序窗口，点截图通知保存图片，再关闭方块窗口。以后只改源码，保存后重新执行编译和运行两行即可。`ninja: no work to do` 表示已有程序是最新版。

如果 GCC 报 `Cannot create temporary file`，就在当前 CMD 创建一个可写的临时目录，让编译器使用它，再重试失败的步骤。这两项设置只对当前 CMD 生效：

```cmd
rem 在当前实验目录下创建临时文件夹
mkdir build\gcc-temp

rem %CD% 是当前目录的完整路径，让 GCC 在这里写临时文件
set "TMP=%CD%\build\gcc-temp"
set "TEMP=%TMP%"
```

### ⑦ 配置、编译并运行彩色三角形

仍在 **实验1** 目录执行。把源码目录和构建目录分别指向 `triangle`、`build\triangle`，GLFW 路径仍填自己的。出现 `source does not match` 时，先核对源码和构建目录是否属于同一个程序。

```cmd
rem 配置三角形自己的构建目录，GLFW 路径仍要替换成自己的
cmake -S triangle -B build\triangle -G Ninja -DCMAKE_C_COMPILER=gcc "-DGLFW_ROOT=D:\tools\glfw"

rem 编译 triangle 工程
cmake --build build\triangle

rem 启动程序，检查鼠标拖动效果
build\triangle\triangle.exe
```

先截初始画面。在红色顶点附近按住鼠标左键，绕中心拖动到右侧、下方，各截一张。三次截图保留相同的窗口大小，方便比较重心位置和旋转方向。

### ⑧ 整理截图，导出实验报告

用 Word 或 WPS 新建文档。第一节写实际使用的系统、工具版本和编译方法；第二节放方块截图；第三节按拖动顺序放三角形截图。每张图下写一句观察结果。截图保留程序画面，裁去桌面、账号和本机路径。

导出为 PDF，保存在 `实验1` 下，命名为 `实验报告.pdf`。打开 PDF，检查图片和页序。

### ⑨ 选中要交的文件，提交并上传

仍在 **实验1** 目录执行。运行到文件清单时先停下来核对，再提交。

```cmd
rem 查看当前有哪些文件发生了变化
git status --short

rem 选中两份源码、两份构建配置和一份 PDF
git add -- rectangle/main.c rectangle/CMakeLists.txt
git add -- triangle/main.c triangle/CMakeLists.txt
git add -- "实验报告.pdf"

rem 检查将提交的清单，应只有上面五个文件
git diff --cached --name-only

rem 确认清单正确后，把这次改动记录到本地分支
git commit -m "提交实验一的两个 OpenGL 程序和报告"

rem 将本地 hw01 分支上传到自己的 Fork
git push -u origin hw01
```

首次提交若提示 `Author identity unknown`，先把下面引号里的内容换成自己的显示名和提交邮箱。若希望隐藏私人邮箱，可从 GitHub **Settings → Emails** 复制自己的 noreply 地址。

```cmd
rem 填入希望出现在这次仓库提交记录中的作者信息
git config user.name "你的显示名"
git config user.email "你的提交邮箱"
```

设置好后，重新执行上面的提交和推送命令。首次推送若弹出登录页，选择 Fork 时使用的账号。

### ⑩ 向老师的仓库发起 Pull Request

打开自己 Fork 的仓库，切到 `hw01`，确认能看到上传的作业。点 **Compare & pull request**。如果没有提示，打开课程仓库的 **Pull requests → New pull request → compare across forks**。

- **base repository / base** 选 `blighli/graphics2026` 和 `main`，表示作业交到哪里。
- **head repository / compare** 选自己的仓库和 `hw01`，表示改动从哪里来。

核对文件差异，填写标题，点 **Create pull request**。看到课程仓库下带编号的 PR 页面，保存链接。这就是本次提交记录。以后补图或改报告，在原来的 `hw01` 分支选中改动、重新提交并推送，同一个 PR 会更新。
