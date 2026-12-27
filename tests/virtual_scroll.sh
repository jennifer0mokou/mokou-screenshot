#!/usr/bin/env bash
# Use a private KWin, session bus and desktop entry. Never capture the host desktop.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
work=$(mktemp -d /tmp/mokou-scroll.XXXXXXXX)
trap 'rm -rf -- "$work"' EXIT
export HOME="$work"
export XDG_RUNTIME_DIR="$work/runtime" XDG_CONFIG_HOME="$work/config"
export XDG_DATA_HOME="$work/share" XDG_CACHE_HOME="$work/cache"
unset WAYLAND_SOCKET DISPLAY WAYLAND_DISPLAY DBUS_SESSION_BUS_ADDRESS MOKOU_API_KEY OPENAI_API_KEY
export XDG_CURRENT_DESKTOP=KDE QT_QPA_PLATFORM=wayland
mkdir -m 700 -p "$work"/{runtime,config,cache,share/applications,bin}
cp "${1:-build}/desktop-check" "$work/bin/desktop-check"
desktop=io.github.fedokou.MokouScreenshot.desktop
sed "s|@CMAKE_INSTALL_PREFIX@/bin/mokou-screenshot|$work/bin/desktop-check|g" \
    "resources/$desktop.in" > "$XDG_DATA_HOME/applications/$desktop"
cat > "$work/run" <<'RUN'
#!/usr/bin/env bash
cd "$(dirname "$0")" || exit 1
export MOKOU_VIRTUAL_SCROLL_TEST=1
kscreen-doctor "output.1.scale.$MOKOU_TEST_SCALE" || exit 1
./bin/desktop-check -platform wayland -nocrashhandler nativeTray nativeWindowSelection nativeScroll >test.log 2>&1
echo "$?" >status
RUN
chmod +x "$work/run"
for scale in 1 1.5; do
    rm -f "$work/status" "$work/test.log"
    export MOKOU_TEST_SCALE=$scale
    if ! timeout 28 dbus-run-session --config-file=tests/dbus-isolated.conf -- \
        kwin_wayland --virtual --width 1500 --height 1200 \
        --no-kactivities --no-global-shortcuts --exit-with-session "$work/run" \
        >"$work/kwin.log" 2>&1 || [[ ! -e "$work/status" ]]; then
        tail -35 "$work/kwin.log"
        exit 1
    fi
    cat "$work/test.log"
    grep -q 'PASS.*nativeTray()' "$work/test.log"
    grep -q 'PASS.*nativeWindowSelection()' "$work/test.log"
    grep -qx 0 "$work/status"
    grep -q 'PASS.*nativeScroll(capture)' "$work/test.log"
    for variant in editor copy pin back; do
        grep -q "PASS.*nativeScroll($variant)" "$work/test.log"
    done
done
