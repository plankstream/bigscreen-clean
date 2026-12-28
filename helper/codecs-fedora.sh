#!/bin/sh
# SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Adds the media formats Fedora leaves out (H.264, HEVC, Dolby Digital Plus and others), the way RPM
# Fusion's own guide does: its repositories, its full FFmpeg in place of Fedora's, the rest of the
# multimedia group, and the hardware video drivers for Intel and AMD graphics. Run as root by
# bigscreen-clean-helper; not undone.
set -eu

release=$(rpm -E %fedora)

if ! rpm -q --quiet rpmfusion-free-release || ! rpm -q --quiet rpmfusion-nonfree-release; then
    dnf --assumeyes install \
        "https://mirrors.rpmfusion.org/free/fedora/rpmfusion-free-release-$release.noarch.rpm" \
        "https://mirrors.rpmfusion.org/nonfree/fedora/rpmfusion-nonfree-release-$release.noarch.rpm"
fi

if rpm -q --quiet ffmpeg-free; then
    dnf --assumeyes swap ffmpeg-free ffmpeg --allowerasing
else
    dnf --assumeyes install ffmpeg-libs
fi
dnf --assumeyes update @multimedia --setopt=install_weak_deps=False --exclude=PackageKit-gstreamer-plugin

# Hardware video decoding: Intel's driver comes from RPM Fusion, and AMD's needs Mesa's full build
vendors=$(cat /sys/class/drm/card*/device/vendor 2>/dev/null || true)
case "$vendors" in
    *0x8086*) dnf --assumeyes install intel-media-driver ;;
esac
case "$vendors" in
    *0x1002*)
        if rpm -q --quiet mesa-va-drivers; then
            dnf --assumeyes swap mesa-va-drivers mesa-va-drivers-freeworld
        fi
        if rpm -q --quiet mesa-vdpau-drivers; then
            dnf --assumeyes swap mesa-vdpau-drivers mesa-vdpau-drivers-freeworld
        fi
        ;;
esac
