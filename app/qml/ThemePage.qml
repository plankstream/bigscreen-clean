// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

import org.kde.kirigami as Kirigami
import org.kde.bigscreen.ui as BigscreenUI

import io.github.plankstream.bigscreenclean

// Themes: one folder each, with the colours, wallpaper and sounds they change
StepPage {
    id: root

    step: 6
    heading: i18n("Look")
    explanation: i18n("A theme changes Bigscreen's colours, its wallpaper and the sounds as you move with the remote. Pick one, or keep the look as it is.")

    onNext: root.window.nextStep(root.window.reviewPageComponent)

    T.StackView.onActivated: {
        for (let i = 0; i < themeRepeater.count; i++) {
            if (themeRepeater.itemAt(i).chosen) {
                themeRepeater.itemAt(i).forceActiveFocus();
                return;
            }
        }
        keepDelegate.forceActiveFocus();
    }

    // What a theme changes, in words
    function partsText(parts: var): string {
        const words = {
            colors: i18nc("@item part of a theme", "colours"),
            wallpaper: i18nc("@item part of a theme", "wallpaper"),
            movingWallpaper: i18nc("@item part of a theme", "moving wallpaper"),
            sounds: i18nc("@item part of a theme", "navigation sounds"),
            icons: i18nc("@item part of a theme", "icons")
        };
        return i18nc("@info a list of the parts of a theme", "Changes the %1.", parts.map(part => words[part] ?? part).join(", "));
    }

    component Check: Kirigami.Icon {
        implicitWidth: Kirigami.Units.iconSizes.medium
        implicitHeight: Kirigami.Units.iconSizes.medium
        source: "checkmark"
    }

    BigscreenUI.ButtonDelegate {
        id: keepDelegate

        readonly property bool chosen: Plan.themeChoice === Plan.themeNow

        smallDescription: false
        Layout.fillWidth: true
        icon.name: "preferences-desktop-theme"
        text: i18n("Keep the look as it is")
        description: Plan.themeNow.length > 0 ? i18n("%1 stays, as now.", Plan.themeTitle(Plan.themeNow)) : i18n("Nothing changes.")
        trailing: Check { visible: keepDelegate.chosen }
        onClicked: Plan.themeChoice = Plan.themeNow
    }

    Repeater {
        id: themeRepeater

        model: Plan.revision >= 0 ? Plan.themes : []

        BigscreenUI.ButtonDelegate {
            id: themeDelegate

            required property var modelData
            readonly property bool chosen: Plan.themeChoice === modelData.id && Plan.themeChoice !== Plan.themeNow

            smallDescription: false
            Layout.fillWidth: true
            text: modelData.title
            description: (modelData.id === Plan.themeNow ? i18n("In use now.") + " " : "")
                         + (modelData.description.length > 0 ? modelData.description + " " : "")
                         + root.partsText(modelData.parts)
            onClicked: Plan.themeChoice = modelData.id

            // Its picture, with its colours over it
            leading: Rectangle {
                implicitWidth: Kirigami.Units.gridUnit * 7
                implicitHeight: Kirigami.Units.gridUnit * 4
                radius: Kirigami.Units.cornerRadius
                color: themeDelegate.modelData.swatches?.[0] ?? Kirigami.Theme.alternateBackgroundColor
                clip: true

                Image {
                    anchors.fill: parent
                    visible: source.toString().length > 0
                    source: themeDelegate.modelData.preview ? "file://" + themeDelegate.modelData.preview : ""
                    sourceSize.width: Kirigami.Units.gridUnit * 14
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                }
                Row {
                    anchors.left: parent.left
                    anchors.bottom: parent.bottom
                    anchors.margins: Kirigami.Units.smallSpacing
                    spacing: Kirigami.Units.smallSpacing

                    Repeater {
                        model: themeDelegate.modelData.swatches ?? []

                        Rectangle {
                            required property string modelData
                            width: Kirigami.Units.gridUnit
                            height: width
                            radius: width / 2
                            color: modelData
                            border.width: 1
                            border.color: Qt.rgba(1, 1, 1, 0.6)
                        }
                    }
                }
            }
            trailing: Check { visible: themeDelegate.chosen }
        }
    }

    BigscreenUI.Label {
        Layout.fillWidth: true
        Layout.topMargin: Kirigami.Units.largeSpacing
        text: i18n("The wallpaper changes at once in Plasma Bigscreen, otherwise the next time it starts; the sounds from the next sign-in. To add a theme, put its folder in %1, as the README describes, and open BigScreen-Clean again.", System.themesFolder())
        color: Kirigami.Theme.disabledTextColor
        wrapMode: Text.Wrap
    }
}
