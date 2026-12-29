#!/bin/sh
# Installs Plasma Bigscreen and the Plank apps on Kalpa, then restarts.
# Run: sudo sh install-kalpa.sh
# After the restart, choose Plasma Bigscreen on the login screen; BigScreen-Clean does the rest.
set -e
R=https://download.opensuse.org/repositories/home:/nhaas1234:/PlankStream/openSUSE_Tumbleweed/
transactional-update -n --continue run sh -c "zypper -n lr plank-stream >/dev/null 2>&1 || zypper -n ar -f $R plank-stream
zypper -n --gpg-auto-import-keys in plasma6-bigscreen bigscreen-clean plank-stream planksecurity planknotify planksaver"
reboot
