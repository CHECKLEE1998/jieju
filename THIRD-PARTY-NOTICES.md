# 第三方组件

- 截居通过 DLL 动态加载 Qt Base、Qt SVG 及 Qt 插件。Qt 作者版权与适用的 LGPL-3.0、GPL-3.0 许可随包放在 `licenses`。对应版本的源代码可从 Qt 下载目录获取，安装目录内的 Qt DLL 和插件可由用户自行替换。构建和部署适用的版本记录在随包附带的本文末尾。[Qt 源码归档](https://download.qt.io/archive/qt/)
- OCR 由 Tesseract 在本机进程中完成。发布包的 `ocr/licenses` 包含其运行库许可，`ocr/packages.json` 记录组件的原始包和版本。[Tesseract 源码](https://github.com/tesseract-ocr/tesseract) [MSYS2 源码包](https://repo.msys2.org/mingw/sources/) [Tesseract 语言数据](https://github.com/tesseract-ocr/tessdata_fast)
- Windows 包随附 Microsoft Visual C++ 运行库。该运行库适用微软的再发行条款。[Visual C++ 运行库分发说明](https://learn.microsoft.com/cpp/windows/redistributing-visual-cpp-files)
