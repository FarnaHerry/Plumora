#!/usr/bin/env bash
# Run inside a private Xvfb display. Keep test windows and drafts off the user desktop.
set -euo pipefail
app=$(realpath "$1")
export GDK_BACKEND=x11 LIBGL_ALWAYS_SOFTWARE=1
work=$(mktemp -d)
export HOME="$work" XDG_RUNTIME_DIR="$work" XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config"
"$app" &
pid=$!
trap 'kill "$pid" 2>/dev/null || true; wait "$pid" || true; rm -rf -- "$work"' EXIT

wait_for_windows() {
    local count=$1 title=$2
    for _ in {1..100}; do
        kill -0 "$pid"
        mapfile -t windows < <(xdotool search --onlyvisible --name 'Plumora$')
        if (( ${#windows[@]} == count )) && xdotool search --onlyvisible --name "$title" >/dev/null; then
            return 0
        fi
        sleep 0.1
    done
    echo "Expected $count visible windows including $title, found ${#windows[@]}" >&2
    return 1
}

wait_for_windows 1 '^Plumora$'
timeout 10 "$app"
wait_for_windows 2 '^Plumora$'
echo 'Check file activation' > "$work/relaunch.txt"
timeout 10 "$app" "$work/relaunch.txt"
wait_for_windows 2 '^relaunch[.]txt'

# Xvfb runs without a compositor. Both native windows need an X Shape mask.
for id in "${windows[@]}"; do
    LC_ALL=C xwininfo -id "$id" -shape | grep -F 'Window shape extents:'
done
