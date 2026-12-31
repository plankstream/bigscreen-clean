#!/bin/sh
# SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Opens a streaming service's website in Aura Browser, which is made for the remote, with Widevine (the copy
# protection most services use) borrowed from Google Chrome from Flathub. Chrome's folder changes with each of
# its updates, so Widevine is looked up at every start. Without it, or without Aura, the website opens in
# Chrome as before.
#
# usage: bigscreen-clean-aura-stream CHROME-APP URL [Chrome's options, for when Aura can't be used]

chrome=$1
url=$2
shift 2

widevine=""
location=$(flatpak info --show-location "$chrome" 2>/dev/null)
if [ -n "$location" ]; then
    widevine=$(find "$location/files" -name libwidevinecdm.so -print -quit 2>/dev/null)
fi
if [ -z "$widevine" ] || ! command -v aura-browser >/dev/null 2>&1; then
    exec flatpak run "$chrome" "--app=$url" --start-fullscreen --password-store=basic "$@"
fi

# Aura runs once: starting it again hands the page to the one open. One started without Widevine (from its
# own tile, say) can't play these websites, so it's closed and started again with it
for pid in $(pgrep -u "$(id -u)" -x aura-browser); do
    if ! tr '\0' '\n' < "/proc/$pid/environ" 2>/dev/null | grep -q -F -- "--widevine-path=$widevine"; then
        kill -TERM "$pid" 2>/dev/null
        for _ in 1 2 3 4 5 6 7 8 9 10; do
            kill -0 "$pid" 2>/dev/null || break
            sleep 0.5
        done
    fi
done

export QTWEBENGINE_CHROMIUM_FLAGS="${QTWEBENGINE_CHROMIUM_FLAGS:+$QTWEBENGINE_CHROMIUM_FLAGS }--widevine-path=$widevine"
exec aura-browser "$url"
