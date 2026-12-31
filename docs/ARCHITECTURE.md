# 架构

## 结构

C++20／Qt 6 Widgets 主进程负责桌面交互，按需启动 Python OCR worker。系统 Qt／KDE／FFmpeg 提供桌面与媒体能力。生产代码编入内部静态库 mokou-core，应用与检查链接同一实现。

| 模块 | 责任 |
| --- | --- |
| main | 程序标识、CLI、单实例 D-Bus、诊断入口；版本来自 CMake |
| application | 托盘、编辑会话、模态窗口、保存、录屏启动协调 |
| capture／windowsnapshot | KWin ScreenShot2 工作区与区域捕获，按需读取 Plasma 窗口边框和堆叠顺序 |
| scrollcapture／scrollimage／scrollwidgets | 采集调度、垂直重叠匹配与分片合成、浮动控制和预览 |
| history／pin | 有限路径索引与异步缩略图，LayerShellQt 贴图 |
| mark／appearance | 标注命中、移动与裁剪，公共图标和界面样式 |
| document | 冻结图像、逻辑坐标、标注、撤销、合成缓存、识别结果 |
| recognition | OCR／翻译／识图的前置配置、调度、取消、结果提交与设置失效 |
| ai | OpenAI 兼容 HTTP 传输、取消、响应解析 |
| ocr／worker.py | 本地模型进程、请求管道、复用和空闲释放 |
| textresult | 坐标与翻译 ID 校验、格式转换 |
| overlay | 每个显示器的框选／绘制交互、阅读层与工具栏布局 |
| editortoolbar | 分组工具栏、子选项、可用状态；通过信号请求操作 |
| annotationinput／textoverlay／readingpanel | 输入标注、统一跨框阅读与就地展开、自动识图卡片 |
| panels | 设置与拼图窗口 |
| imageoutput | PNG 原子保存与同份图像剪切板 |
| recorder／audiocapture | KWin 区域视频、音源查询／录音、最终封装与发布；不用的子进程输出直达空设备 |
| shortcuts／unixsignals | PrtScn 正常注册；系统退出信号转交事件循环 |
| settings | 普通偏好与文件名；Key 为内存字段 |

## 数据流

```text
PrtScn → Capture → Document → Overlay
                           → 裁切合成 → PNG + 剪切板
                           → RecognitionController
                              ├ OCR → 本地 worker／视觉 API → Document 结果
                              ├ 翻译 → 复用 OCR 文字 → 文本 API → Document 译文
                              └ 识图 → 选区图片 API → Document 描述
```

Application 负责协调窗口与会话；RecognitionController 协调识别业务；传输客户端不操作窗口。Overlay 从 Document 绘制，通过信号请求外部操作。

## 图像与坐标

- 编辑坐标采用虚拟桌面逻辑坐标，desktopOrigin 保存全局原点；每个 Overlay 使用显示器偏移。
- KWin 管道请求 1 MiB 容量，内核拒绝时保留默认容量。允许数据先于元数据到达。校验尺寸和行跨度后直接读入帧缓冲区，每次事件最多读 4 MiB。只读 QImage 持有缓冲区直到最后一个引用释放，整帧裁切共享图像。
- 原图保留物理分辨率，裁切时按 image.size／logicalSize 转换。录屏交给 KWin 的仍是全局逻辑坐标。
- 标注以向量保存。按 renderedCount 增量绘制追加的笔画，修改已有笔画时重建合成缓存，未标注时直接返回原图。每笔记录创建时的选区裁切，预览与导出共用 paintMark。
- 马赛克用 QPen 的纹理画笔，沿 QPainterPath 涂抹；采样此前已合成画面，保留先前遮挡。纹理网格固定为约 12 逻辑像素，预览纹理在按下时生成一次。
- 文字标注保存 QFont、颜色和基线；OCR／译文及面板是阅读层。
- 拼图按物理像素布局，预览只分配预览画布，导出才分配完整图像。

拖动选区时重绘新旧遮罩差异、边框、控制点和尺寸提示。连续画笔和马赛克重绘新增线段，取色重绘新旧放大镜区域。结束交互时统一刷新。

历史窗口按当前可见行串行解码缩略图。每次完成后重新检查视口，使用 QPersistentModelIndex 应对加载期间的移除和清空。历史索引只保存路径。

Settings 的 `customImageDirectory` 和 `customVideoDirectory` 为空时，`imageDirectory()` 和 `videoDirectory()` 从 QStandardPaths 获取当前图片或视频目录，再拼接「屏幕截图」或「屏幕录制」。截图提交后台任务前取一次路径，录屏启动时取一次路径，临时目录与最终文件共享这次结果。保存偏好时写入 `storage/explicitDirectories=true`，仅自定义目录保留 `storage/images` 或 `storage/videos`。旧配置没有此标记，读取时把与当前默认值或主目录下图片、Pictures、视频、Videos 对应的完整默认路径匹配的值视为自动，其余保留。

窗口检测复用一条 Plasma 窗口管理协议绑定，仅在截图期间请求堆叠列表和各窗口几何信息，忽略最小化、跳过任务栏及不属于当前桌面或活动的窗口。编辑器只接收裁剪到虚拟桌面的矩形。协议或几何不可用时仍可拖选。

滚动截图调用 CaptureArea。每次匹配只比较上一张有效帧与新帧，跳过两侧与上下固定边缘，预计算相邻行的灰度差，要求带纹理的行能确定唯一向下位移。以相邻两帧重叠区的中线为接缝，保存上一帧尚未输出的行和最新整帧。结束请求到达时先等在途采样处理完，再补采一次，最后统一拼接。匹配和合成移至后台，同一时间只处理一次采样。单边上限 32768 像素，总量上限一亿像素，最多追加 500 段。45 秒没有新增内容会结束采集。预览直接从合成图绘制当前可见部分，避免为整张长图再分配一份预览像素。

## 状态与生命周期

| 所有者 | 状态与规则 |
| --- | --- |
| Document | 内容／选区改变增加 revision 并清除结果；新增标注与撤销／重做共用失效通知 |
| Document | 识别数据私有，通过 setTextBlocks／setDescription／clearTranslations 等更新 |
| Document | resultsChanged 同步阅读层和识图卡片；changed 刷新一般界面，每次编辑一次 |
| RecognitionController | 记录请求 revision；内容变化、模态操作或关闭会话时取消；设置按 OCR／译文／描述分别失效 |
| Application | editorGeneration 隔离旧窗口；recordingRequest 隔离延迟启动 |
| Application | 进入设置／拼图先取消待启动录屏，再进入模态事件循环 |
| Capture | 独立请求代号、超时、文件描述符；迟到回调不进入新请求 |
| ScrollCapture | 每次取消推进代号，忽略过期匹配和合成结果，预览可返回原编辑会话 |
| Application | saving 期间禁用重复操作，后台合成、编码和原子写入，主线程更新历史及剪切板。失败恢复编辑器或预览 |
| Recorder | Idle → Starting → Recording → Finishing → Idle；退出先完成文件 |

录屏编码对象停止前保留临时目录。最终封装写完整临时文件后重命名发布，失败数据保留。静止画面用 setts 延长末包，保留 PTS／DTS，视频不重新编码。

## 修改入口

- 新编辑工具：Document 的 Mark／渲染 + Overlay 交互。
- 新识别业务：RecognitionController；新响应形式先转换为 TextBlock。
- OCR 模型：worker、模型清单、设置语言项及真实语言检查。
- 文字／取色偏好：EditorToolbar → Application 保存 Settings；其余设置：SettingsDialog；影响识别缓存的字段在 recognition.settingsChanged 处理。
- 新桌面后端：Capture／Recorder；沿用文档与编辑层。

交互的布局、选区和键盘规则见 [交互设计](INTERACTION.md)。

当前采用 KDE ScreenShot2、LayerShellQt、KPipeWire 与 screencast 协议 v6。接口参考：[KWin](https://invent.kde.org/plasma/kwin/-/blob/Plasma/6.7/src/plugins/screenshot/screenshotdbusinterface2.cpp)、[screencast](https://invent.kde.org/libraries/plasma-wayland-protocols/-/blob/master/src/protocols/zkde-screencast-unstable-v1.xml)、[KPipeWire](https://invent.kde.org/plasma/kpipewire/-/blob/Plasma/6.7/src/pipewirebaseencodedstream.cpp)。
