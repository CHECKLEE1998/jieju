# 截居

截居是一款 Windows 桌面截图工具，使用 C++17、Qt 6 Widgets 和 CMake。

## 使用

运行 Windows x64 安装程序。覆盖旧版时，请选择原来存放 `Jieju.exe` 的文件夹。也可下载便携 ZIP，解压后双击 `Jieju/Jieju.exe`。[下载最新版](https://github.com/CHECKLEE1998/jieju/releases/latest/download/Jieju-Windows-x64-Setup.exe) [查看所有发布](https://github.com/CHECKLEE1998/jieju/releases)

打开「设置」并点击「检查更新」。发现新版后会自动下载并校验安装包。下载完成后，点击「安装更新」，截居会退出、替换原目录中的程序文件并重新打开。截图历史和快捷键保存在本机用户数据中。

在「设置 → 外观」选择深色或浅色。切换立即生效，下次启动时会保留所选外观。

| 操作 | 快捷键 | 结果 |
| --- | --- | --- |
| 开始截图 | 默认 `Ctrl+Shift+F11` | 程序运行时按全局快捷键进入框选。 |
| 确认 | `Enter` | 松开鼠标后点工具栏的勾，将截图复制到剪贴板、保存到历史并打开预览。 |
| 取消 | `Esc` | 点工具栏的叉、按 `Esc` 或点右键，返回主窗口。 |
| 拾取颜色 | `C` | 查看指针旁的放大预览、坐标和色值。按 `C` 复制色值，按 `Tab` 在 HEX、RGB 和 HSL 间切换。 |
| 贴到桌面 | `P` | 松开鼠标后点图钉或按 `P`，将截图贴到桌面并保存到历史。贴图置顶，可拖动、滚轮缩放。悬停时可点右上角关闭，也可用右键菜单或 `Esc` 关闭。 |
| 复制 | `Ctrl+C` | 将预览中的图片复制到剪贴板。 |
| 保存 PNG | `Ctrl+S` | 选择文件名和保存位置，按原始像素尺寸保存。 |

点首页的设置图标可修改截图快捷键，重启后仍会保留。Windows 上只要程序在运行，最小化或收起到托盘时也能使用。取色气泡中的 X、Y 使用当前屏幕的实际像素坐标。

进入截图后，鼠标下的窗口会自动高亮，单击即可选中。也可以拖动框选当前屏幕的任意区域。确认前可拖动选区内部来移动，拖动边缘或四角来调整大小，也可以点击选区左上角的宽高，输入像素尺寸后按 `Enter` 应用。在选区外拖动可重新框选。拖动时取色气泡会隐藏，松开鼠标后恢复。

鼠标移到截图工具栏的图标上会显示工具名称。框选后可添加文字、矩形、圆形、线条或实心箭头。工具下方可选红、绿、蓝三色，设置字号和粗细。点击选区内的位置后输入文字，按 `Enter` 添加。按住 `Shift` 拖动可绘制正圆。绘制箭头时先点尾部，再点尖端，也可从尾部拖到尖端。当前工具可以直接选中同类标注，指针可以选中任意标注。选中后可重新设置样式、拖动位置、拉动手柄调整大小，或按 `Delete` 删除。确认或贴图时会一起保留标注。

标注用圆环手柄调整大小，外层选区用方形手柄缩放。

点击「提取文字」可离线识别选区中的简体中文和英文。识别结果可以编辑和复制。关掉结果面板即可继续截图。

框选可滚动的内容后，点击「长截图」。把鼠标移回选区，缓慢向下滚动，旁边会实时显示拼接进度。点「完成」可将结果保存到历史。选区外需要留出空间放置预览。

点勾确认或贴到桌面的新截图会写入本机历史，重启后可从首页查看。悬停在条目上时，右侧会出现贴图和删除图标。选中条目后也可按 `P` 贴图或按 `Delete` 删除。有截图时可点击「清空」并确认，删除历史中的所有截图。

按住 `Alt` 点击历史条目，或在列表内拖动框选。选中至少两张后，点底部的「拼接」。图片初始按列表顺序横排或竖排。将一张图拖到另一张图上即可交换位置。点击图片后可拖动手柄等比缩放，点击空白可取消选中。拼接结果保存为一条新记录。

预览区支持滚轮缩放。放大后可拖动图片，双击恢复初始大小。

多张桌面贴图同时显示时，最近选中的贴图有较亮的蓝色边框。点击另一张贴图即可切换高亮。右键点击贴图可提取文字或关闭贴图。

关闭主窗口后可在 Windows 任务栏通知区域找到「截居」。点击托盘图标或再次运行 `Jieju.exe` 都会打开已有主窗口。右键选择「退出」可结束程序。

界面优先使用 Cascadia Mono。Windows 11 支持系统亚克力背景时启用毛玻璃效果，其余环境使用深色渐变。

## 设计

项目遵循 Apple 的设计原则。保留直接的截图入口，使用一致的操作图标，并在指针旁提供即时反馈和键盘提示。[Apple 设计原则](https://developer.apple.com/cn/design/human-interface-guidelines/design-principles)

## 编译

需要 Qt 6.5 或更新版本的 MSVC x64 桌面套件、Visual Studio 2022 或更新版本的 C++ 工具，以及 CMake 3.21 或更新版本。
在 Visual Studio 的开发者 PowerShell 中，将 `$qtDir` 改成实际的 Qt 安装目录后执行：

```powershell
$qtDir = 'C:\Qt\6.8.3\msvc2022_64'
$env:Path = "$qtDir\bin;$env:Path"
cmake -S . -B build -A x64 "-DCMAKE_PREFIX_PATH=$qtDir"
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
.\build\Release\Jieju.exe
```

使用 Visual Studio 2026 时，需选用支持该生成器的 CMake 4.2 或更新版本。

编译时可通过 `-DJIEJU_OCR_RUNTIME_DIR=<目录>` 指定 Tesseract 运行目录。目录中应包含可执行文件、依赖和带有 `chi_sim.traineddata`、`eng.traineddata` 的 `tessdata`。未提供运行目录时，应用会尝试使用系统 PATH 中的 Tesseract。

## 打包与发布

在项目根目录运行 `./package-windows.ps1 -Installer`，生成 `Jieju-Windows-x64-Setup.exe` 和 `Jieju-Windows-x64.zip`。只需便携包时，运行 `./package-windows.ps1`。

脚本从现有构建配置和环境定位 Qt 与 OCR，也可通过 `-QtDir` 和 `-OcrDir` 指定目录。安装程序使用 Windows 自带的 .NET Framework 构建。

发布时递增 `CMakeLists.txt` 中的版本号，使用匹配的 GitHub Release 标签（如 `v0.11.0`），并以原文件名上传安装程序。更新功能通过这个 Release 中的版本号和安装包 SHA-256 校验值识别新版。

## 源码

- `src/app` 管理应用入口、主窗口、托盘和截图流程。
- `src/capture` 读取屏幕、编辑选区、裁剪图像、拾取颜色、添加标注和提取文字。
- `src/history` 管理历史截图文件、缩略图和列表。
- `src/stitching` 管理多图拼接、缩放预览和输出。
- `src/pins` 管理桌面贴图和高亮状态。
- `src/settings` 管理全局快捷键注册和设置窗口。
- `src/update` 管理版本检查、安装包下载与校验。
- `installer` 管理 Windows 安装和原目录升级。
- `src/ui` 提供共享的主题、图标、标题栏和图片预览组件。

截居源码采用 [MIT 许可证](LICENSE)。发布包中的依赖适用各自的[第三方许可](THIRD-PARTY-NOTICES.md)。
