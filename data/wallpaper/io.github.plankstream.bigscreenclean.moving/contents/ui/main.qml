/*
    SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Window
import org.kde.kirigami as Kirigami
import org.kde.plasma.plasmoid

// A picture in layers, back to front, each moving gently in its own way:
//   still    doesn't move
//   drift    sways slowly; layers further forward sway further, so the picture has depth
//   across   slides slowly sideways and comes round again (clouds, mist); its left and right edges should meet
//   twinkle  fades a little and back (stars)
//   glow     brightens and grows a touch and back (the sun, a spotlight)
// Each layer is drawn once at the screen's size and only moved. The movement is slow, a fraction of a pixel
// at a time, so it's worked out a few times a second rather than at the screen's full rate, which keeps the
// work small. It moves only while the home screen is in front (Plasma would go on drawing it behind an app),
// and not at all when Plasma's animations are turned off, or with Still.
WallpaperItem {
    id: root

    readonly property bool moving: !root.configuration.Still && Kirigami.Units.longDuration > 0 && root.visible && root.Window.active
    readonly property var layers: {
        try {
            const list = JSON.parse(root.configuration.Layers);
            return Array.isArray(list) ? list : [];
        } catch (error) {
            return [];
        }
    }
    // Seconds since it started moving; every layer's place follows from it
    property real time: 0

    Timer {
        interval: 66
        repeat: true
        running: root.moving
        property double last: 0
        onRunningChanged: last = 0
        onTriggered: {
            const now = Date.now();
            // A long gap (the computer slept) just carries on from where it was
            root.time += last > 0 ? Math.min(now - last, 1000) / 1000 : 0;
            last = now;
        }
    }

    Rectangle {
        anchors.fill: parent
        color: "black"
    }

    Repeater {
        model: root.layers

        delegate: Item {
            id: layer

            required property var modelData
            required property int index

            readonly property string effect: ["drift", "across", "twinkle", "glow"].includes(modelData.effect) ? modelData.effect : "still"
            readonly property string source: typeof modelData.source === "string" && modelData.source.startsWith("file:") ? modelData.source : ""
            // Waves of a period each, in seconds, so layers keep out of step
            function wave(period: real): real {
                return Math.sin(2 * Math.PI * root.time / period + index * 1.7);
            }

            // Drift: a little larger than the screen, so its edges never show; further forward, further
            readonly property real swayX: width * Math.min(0.022, 0.005 * (index + 1))
            readonly property real driftPeriod: 92 - 8 * Math.min(index, 6)

            anchors.fill: parent

            Image {
                id: picture
                visible: layer.effect !== "across"
                width: layer.width * (layer.effect === "drift" ? 1.06 : 1.0)
                height: layer.height * (layer.effect === "drift" ? 1.06 : 1.0)
                x: (layer.width - width) / 2 + (layer.effect === "drift" ? layer.swayX * layer.wave(layer.driftPeriod) : 0)
                y: (layer.height - height) / 2 + (layer.effect === "drift" ? layer.swayX / 4 * layer.wave(layer.driftPeriod / 2) : 0)
                opacity: layer.effect === "twinkle" ? 0.65 + 0.35 * layer.wave(5 + 1.8 * layer.index)
                       : layer.effect === "glow" ? 0.8 + 0.2 * layer.wave(18 + 4 * layer.index) : 1
                scale: layer.effect === "glow" ? 1.02 + 0.02 * layer.wave(18 + 4 * layer.index) : 1
                source: visible ? layer.source : ""
                sourceSize.width: width
                sourceSize.height: height
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                smooth: true
            }

            // Two side by side, so one comes in as the other goes out
            Row {
                visible: layer.effect === "across"
                x: visible && layer.width > 0 ? -((root.time * layer.width / (240 + 60 * layer.index)) % layer.width) : 0
                Repeater {
                    model: parent.visible ? 2 : 0
                    Image {
                        width: layer.width
                        height: layer.height
                        source: layer.source
                        sourceSize.width: width
                        sourceSize.height: height
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        smooth: true
                    }
                }
            }
        }
    }
}
