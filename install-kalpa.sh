#!/bin/sh
# Installs Plasma Bigscreen and the Plank apps on Kalpa, then restarts.
# Run: sudo sh install-kalpa.sh [--cockpit]
# --cockpit also installs Cockpit with the apps' pages, at https://<this computer>:9090
# After the restart, choose Plasma Bigscreen on the login screen; BigScreen-Clean does the rest.
set -e
R=https://download.opensuse.org/repositories/home:/nhaas1234:/PlankStream/openSUSE_Tumbleweed/
P="plasma6-bigscreen bigscreen-clean plank-stream planksecurity planknotify planksaver"
E=true
[ "$1" = --cockpit ] && P="$P cockpit cockpit-bigscreen-clean cockpit-planknotify cockpit-planksaver cockpit-planksecurity" && E="systemctl enable cockpit.socket"
transactional-update -n --continue run sh -c "zypper -n lr plank-stream >/dev/null 2>&1 || zypper -n ar -f $R plank-stream
zypper -n --gpg-auto-import-keys in $P && $E"
reboot
