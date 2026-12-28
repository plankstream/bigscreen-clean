#!/bin/sh
# SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Adds the media formats openSUSE leaves out on its read-only systems (Kalpa, Aeon, MicroOS), the way
# "opi codecs" does on the others: the Packman repository and its full FFmpeg and GStreamer codecs,
# and the openh264 repository's H.264 plugins. opi can't change a read-only system, so this does the
# same inside a new snapshot, built on the newest one so a pending update is kept; it takes effect
# at the next start. Run as root by bigscreen-clean-helper; not undone.
set -eu

# The snapshot has its own /tmp and the like, so this script's text goes in rather than its path
if [ "${1-}" != "--in-snapshot" ]; then
    exec transactional-update --non-interactive --continue --drop-if-no-change run /bin/sh -c "$(cat "$0")" "$0" --in-snapshot
fi

# The same project names Packman and openh264 use; Slowroll has its own, Tumbleweed is the rest
project=openSUSE_Tumbleweed
if grep -qE '^ID(_LIKE)?=.*slowroll' /etc/os-release; then
    project=openSUSE_Slowroll
fi

# The mirror and signing key opi uses
if ! zypper --non-interactive lr -u | grep -q '/packman/'; then
    zypper --non-interactive addrepo --refresh --priority 70 --name Packman \
        "https://ftp.fau.de/packman/suse/$project/" packman
fi
if ! zypper --non-interactive lr -u | grep -q 'codecs.opensuse.org/openh264'; then
    zypper --non-interactive addrepo --refresh --name "Open H.264 Codec (openSUSE)" \
        "http://codecs.opensuse.org/openh264/$project/" repo-openh264
fi
zypper --non-interactive --gpg-auto-import-keys refresh

zypper --non-interactive dist-upgrade --from packman --allow-downgrade --allow-vendor-change
zypper --non-interactive install --from packman --allow-vendor-change \
    ffmpeg 'ffmpeg>=5' libavcodec-full gstreamer-plugins-bad-codecs gstreamer-plugins-ugly-codecs \
    gstreamer-plugins-libav libfdk-aac2 pipewire-aptx
zypper --non-interactive install \
    gstreamer-plugins-good gstreamer-plugins-good-extra gstreamer-plugins-bad gstreamer-plugins-ugly dav1d \
    mozilla-openh264 'libgstopenh264.so()(64bit)'
