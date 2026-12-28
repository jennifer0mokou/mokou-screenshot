# 源码发布

目标为 [jennifer0mokou/mokou-screenshot](https://github.com/jennifer0mokou/mokou-screenshot/releases)。发布物包含源码包和 `SHA256SUMS`。安装时再获取 OCR 模型和 Python 环境。

## 准备和检查

1. 更新 [CMake 版本](../CMakeLists.txt)、[下载和安装说明](../README.md)、[验证记录](VERIFICATION.md)。在[版本记录](CHANGELOG.md)最上方用 `## 版本号 · 日期` 新增一节。该节正文直接用于 GitHub Release，子标题用三级标题。比较上次公开版本，写清使用方式、限制和升级注意事项，链接指向本次标签。
2. 按[开发说明](DEVELOPMENT.md)编译并运行检查。查看 `git diff --cached --check` 和 `git diff --cached --stat` 后提交。打包脚本从 HEAD 读取版本、正文和源码，忽略未提交内容。
3. 在仓库根目录运行以下命令，检查 `dist/RELEASE.md`、归档清单和校验结果。源码包内不应出现构建目录、个人截图、模型、密钥或本机配置。

```bash
./scripts/package.sh
(cd dist && sha256sum --check SHA256SUMS)
version=$(git show HEAD:CMakeLists.txt | awk '/^project\(MokouScreenshot VERSION / {print $3}')
tar -tzf "dist/mokou-screenshot-$version.tar.gz"
git push origin main
```

## 发布

确认 [main 的 Fedora 检查](https://github.com/jennifer0mokou/mokou-screenshot/actions/workflows/ci.yml)成功，且本地 HEAD 与远端 main 一致。以下命令会发起公开发布，仅在确定发布该版本时执行。标签名和附注标题须完全匹配。

```bash
tag="v$version"
git tag -a "$tag" -m "Publish Mokou Screenshot $tag" HEAD
git push origin "refs/tags/$tag"
```

[工作流](../.github/workflows/ci.yml)对新建的版本标签重新执行 Fedora 构建、测试和安装检查。通过后，发布任务核对附注、提交和项目版本，运行[打包脚本](../scripts/package.sh)，上传源码包和校验文件。分支、PR、轻量标签或其他标题的标签不会创建 Release。只有发布任务使用仓库内容写权限。

## 验收与恢复

- 核对远端标签指向的提交、工作流的发布步骤和[最新正式版](https://github.com/jennifer0mokou/mokou-screenshot/releases/latest)。检查标题、正文和两个附件。下载到空目录后运行 `sha256sum --check SHA256SUMS`，解包并重新构建。
- 发布失败时先排查对应任务和是否已有草稿。临时故障可重跑失败任务。已有草稿时核实标签与附件后从 GitHub 发布页补齐。不要移动已公开的标签，有内容变化时用新版本修正。
