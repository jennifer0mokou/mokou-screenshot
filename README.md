# Mokou Screenshot

用于 **Fedora KDE Plasma Wayland** 的截图、标注与区域录屏工具。按 **PrtScn** 冻结桌面，框选后继续调整；保存时写入 PNG 并复制图片到剪切板。

[**下载 v0.5.2 源码包**](https://github.com/jennifer0mokou/mokou-screenshot/releases/download/v0.5.2/mokou-screenshot-0.5.2.tar.gz) · [校验文件](https://github.com/jennifer0mokou/mokou-screenshot/releases/download/v0.5.2/SHA256SUMS) · [更新说明](https://github.com/jennifer0mokou/mokou-screenshot/releases/tag/v0.5.2) · [MIT](LICENSE)

![截图编辑与原位文字选择](docs/images/editor.png)

## 功能

- 悬停预览窗口边界，单击选窗或拖动框选。画笔、直线、马赛克、遮挡和文字可重新选择、移动与修改。
- 手动向下滚动，自动拼接重叠画面。支持桌面贴图、托盘截图历史、本地二维码识别与取色。
- 本地 RapidOCR：中英日混合、法语、韩语、俄语；也可切换视觉 AI。
- OCR／译文原位显示、跨框选择复制；长译文就地展开，识图结果直接显示在工具栏旁。
- 横向／纵向拼长图；区域录屏支持 MP4、WebM，系统声音与麦克风按需开启。
- OpenAI 兼容 API，可连接本地模型；翻译复用 OCR 原文，只发送文字。

## 安装

这是源码发行版，适用于 Fedora KDE Plasma Wayland，依赖 Qt ≥ 6.8 和 KPipeWire ≥ 6.7。将页面顶部的源码包和校验文件下载到同一目录，校验通过后再解压。使用 Git 克隆的用户可直接进入仓库根目录。

```bash
sha256sum --check SHA256SUMS
tar -xzf mokou-screenshot-0.5.2.tar.gz
cd mokou-screenshot-0.5.2
```

安装构建依赖。如果正在升级，先从托盘退出旧版。

```bash
sudo dnf install git python3 dbus-daemon gcc-c++ cmake ninja-build extra-cmake-modules \
  qt6-qtbase-devel qt6-qtwayland-devel kf6-kglobalaccel-devel \
  kpipewire-devel layer-shell-qt-devel plasma-wayland-protocols-devel
```

在源码根目录安装并启动。默认安装会联网准备本地 OCR 和二维码识别环境。

```bash
# 本地 OCR 还需要 uv；安装脚本会准备独立的 Python 3.12 和模型
sudo dnf install uv
./scripts/install.sh
~/.local/bin/mokou-screenshot --background
```

不需要本地 OCR 与二维码识别时可运行 `./scripts/install.sh --without-ocr`，随后在设置→OCR 选择视觉 AI。录屏需要 FFmpeg；录音需要其 PulseAudio 输入、Opus／AAC 编码能力和 pactl。详见 [开发与依赖](docs/DEVELOPMENT.md)。

默认安装到 `~/.local`，并启用登录待命。真实屏幕捕获需要安装后的应用权限声明。PrtScn 若被占用，请在 KDE 系统设置→快捷键中调整。

## 使用

| 操作 | 用法 |
| --- | --- |
| 框选／调整 | 拖动框选，Ctrl+A 选整个桌面。拖边框缩放，拖内部移动，方向键微调，Shift 加速 |
| 编辑标注 | S 或右键回到选区，单击选中，拖动或方向键移动，双击或 F2 修改，Delete 删除。Alt 单击轮选重叠标注 |
| 保存／复制 | Enter 保存 PNG 并复制。普通编辑时 Ctrl+C 只复制图片，不写文件 |
| 贴图 | P 将选区钉在桌面。拖动移动，滚轮缩放，Ctrl+滚轮调透明度，右键打开菜单，双击关闭 |
| 托盘 | 左键打开历史，双击记录复制，P 贴图，Delete 移除记录。中键截图，右键打开菜单。正在录屏或滚动截图时，左键结束采集 |
| 滚动截图 | 框住滚动正文，点“滚动”开始。等托盘绿点后慢慢下滚，每次少于半屏。再按截图快捷键或点托盘进入预览，选择保存并复制、仅复制、贴图或返回框选 |
| 二维码 | 框住完整图案和白边，点“二维码”或从“更多”进入。本地解码，只展示文字 |
| 工具 | S 选区、B 画笔、L 直线、M 马赛克涂抹、D 遮挡、T 文字、C 取色 |
| 样式 | 工具旁小菜单直接调整；马赛克直径独立，文字样式与取色倍率自动记住 |
| 文字输入 | Enter 提交文字，下次 Enter 保存截图 |
| 文字阅读 | 选择原文／译文；跨框拖选后 Ctrl+C；“合段”默认清理复制内容中的折行，代码和表格可关闭 |
| 撤销／重做 | Ctrl+Z／Ctrl+Shift+Z |
| 录屏 | 菜单内选择声音；再次按 PrtScn 停止并保存，默认静音 MP4 |
| Esc | 先关闭当前菜单或文字选择，再取消活动识别／截图 |

截图默认保存在系统图片目录下的 `屏幕截图`，录屏保存在系统视频目录下的 `屏幕录制`。例如，系统将图片目录从 `~/图片` 改为 `~/Pictures` 后，下一张截图就会保存到 `~/Pictures/屏幕截图`。已开始的录屏和已有文件留在原处。

在「设置 → 常规与录屏」中，截图和录屏可以分别选择「跟随系统」。手动输入或选择目录后，该项会固定使用这个路径。重新勾选「跟随系统」即可恢复默认。旧版配置中与当前默认路径或主目录下中英文默认路径完全相同的条目按跟随系统处理。

托盘进程持有剪切板；退出会先完成活动录屏的文件封装。

滚动截图和录屏采集实时画面，不含冻结画面上的标注。滚动时避开固定侧栏与动画。重叠不足时回滚一点，再减速下滚。预览随窗口宽度调整，点“原始大小”检查接缝，Esc 返回原框选。

设置 → 常规与录屏可调整窗口预览、操作提示、选区外暗度、贴图不透明度、滚动间隔、PNG 压缩、历史数量和保存通知。历史默认保留最近 20 个已保存文件的路径，首次会查找截图目录中符合本工具命名的 PNG。历史显示修改时间、文件大小和像素尺寸，悬停查看完整路径。清空需再次点击确认。移除、清空或将数量设为 0 都会保留原图。仅复制和临时贴图不会写入历史。

## OCR 与 AI

RapidOCR 在本地识别，模型只在安装时下载。AI 的地址、模型、翻译语言和提示词在设置中填写；Key 只保留在会话内存，也可通过 `MOKOU_API_KEY` 传入。

模型请求由点击触发：视觉 OCR／识图只发送当前选区的合成图，翻译只发送 OCR 原文。识别结果、译文和输入背景不进入导出的 PNG。图片不会为识别而写入临时文件。

[API 接口与提示词](docs/API.md) · [本地 OCR 模型](docs/OCR.md) · [交互说明](docs/INTERACTION.md)

## 更新与卸载

从 0.4.3 升级时，先退出旧版，再按[安装步骤](#安装)运行新版本安装脚本。应用与 OCR worker 的通信格式一同更新，单独替换可执行文件会造成版本不匹配。升级后可以从托盘打开设置，检查保存目录和历史保留数量。

在源码目录运行 `./scripts/uninstall.sh` 可卸载程序。它保留截图、录屏、设置和 OCR 环境，并打印环境位置。

## 开发与许可

[版本记录](docs/CHANGELOG.md) · [文档索引与接手指南](docs/README.md) · [报告问题](https://github.com/jennifer0mokou/mokou-screenshot/issues)

提交改动请参考 [贡献说明](CONTRIBUTING.md)；发布流程见 [发布说明](docs/RELEASING.md)。

自有代码采用 MIT；依赖与生成协议绑定的许可见 [第三方声明](THIRD_PARTY_NOTICES.md)。
