#!/usr/bin/env bash
# Build only from committed files. The same command runs locally and on GitHub.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
commit=$(git rev-parse --verify HEAD)
version=$(git show "$commit:CMakeLists.txt" | sed -nE 's/^project\(MokouScreenshot VERSION ([0-9]+\.[0-9]+\.[0-9]+) .*/\1/p')
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo '无法读取项目版本' >&2; exit 1; }
if [[ $# -gt 0 && $1 != "v$version" ]]; then
    echo "标签 $1 与项目版本 v$version 不符" >&2
    exit 1
fi
name="mokou-screenshot-$version"
mkdir -p dist
tmp=$(mktemp -d dist/.package.XXXXXXXX)
trap 'for file in "$tmp"/*; do if [[ -f $file ]]; then unlink "$file"; fi; done; rmdir "$tmp"' EXIT
git show "$commit:docs/CHANGELOG.md" | awk -v version="$version" '
    /^## / { show = ($2 == version) }
    show && !/^## / { print }
' > "$tmp/RELEASE.md"
grep -q '[^[:space:]]' "$tmp/RELEASE.md" || { echo "缺少 $version 的更新说明" >&2; exit 1; }
git archive --format=tar --prefix="$name/" "$commit" | gzip -n -9 > "$tmp/$name.tar.gz"
(cd "$tmp" && sha256sum "$name.tar.gz" > SHA256SUMS && sha256sum --check SHA256SUMS)
mv -- "$tmp/$name.tar.gz" "$tmp/SHA256SUMS" "$tmp/RELEASE.md" dist/
