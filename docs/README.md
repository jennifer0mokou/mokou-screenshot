# 文档索引

| 文档 | 内容 |
| --- | --- |
| [用户指南](../README.md) | 功能、安装、日常使用与数据行为 |
| [开发说明](DEVELOPMENT.md) | 依赖、构建、检查、调试与安装目录 |
| [架构](ARCHITECTURE.md) | 模块职责、数据流、状态与扩展位置 |
| [交互设计](INTERACTION.md) | 工具栏、绘图、跨框选字与键盘优先级 |
| [API](API.md) | 视觉输入、文本翻译、坐标与返回协议 |
| [本地 OCR](OCR.md) | 独立环境、模型、语言与 worker 协议 |
| [验证记录](VERIFICATION.md) | 当前版本的验证范围和限制 |
| [发布说明](RELEASING.md) | 版本、CI、源码包与 GitHub Release |
| [版本记录](CHANGELOG.md) | 各版本可见变更 |
| [贡献说明](../CONTRIBUTING.md) | 代码约定和提交内容 |
| [第三方许可](../THIRD_PARTY_NOTICES.md) | 系统库、生成协议和 OCR 依赖 |

## 接手项目

1. 先看[工程约定](../AGENTS.md)和[模块职责](ARCHITECTURE.md)。用 `git status -sb` 和 `git log -1 --oneline` 核对工作区与当前提交。版本号以 [CMakeLists.txt](../CMakeLists.txt) 为准。
2. 按[开发说明](DEVELOPMENT.md)构建并运行 CTest。涉及窗口、托盘和滚动时再跑独立 KWin 检查。真实模型、实机交互和离屏测试各自的覆盖范围见[验证记录](VERIFICATION.md)。
3. 改动行为时同步对应主题文档和验证记录。准备发布时按[发布流程](RELEASING.md)核对标签、源码包和下载链接。历史版本的测试数据保留原版本标记。

[最新正式版](https://github.com/jennifer0mokou/mokou-screenshot/releases/latest) · [构建记录](https://github.com/jennifer0mokou/mokou-screenshot/actions/workflows/ci.yml) · [问题跟踪](https://github.com/jennifer0mokou/mokou-screenshot/issues)
