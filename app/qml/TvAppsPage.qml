// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

import org.kde.kirigami as Kirigami
import org.kde.bigscreen.ui as BigscreenUI

import io.github.plankstream.bigscreenclean

StepPage {
    id: root

    step: 5
    heading: i18n("Apps for the TV")
    explanation: i18n("Apps made for the remote. Switched on installs it when you apply, which can take several minutes. Apps already installed show as installed.")

    onNext: root.window.nextStep(root.window.themePageComponent)

    T.StackView.onActivated: {
        for (let i = 0; i < installRepeater.count; i++) {
            if (installRepeater.itemAt(i).enabled) {
                installRepeater.itemAt(i).forceActiveFocus();
                return;
            }
        }
        root.nextButton.forceActiveFocus();
    }

    // Formats the distribution leaves out, which many videos need
    BigscreenUI.SwitchDelegate {
        smallDescription: false
        Layout.fillWidth: true
        visible: Plan.codecsPossible
        icon.name: "video-x-generic"
        text: i18n("Video codecs")
        description: Plan.codecsMissing.length === 0
            ? i18n("Installed")
            : i18n("Adds %1 from %2, which many videos and the media server need. Undo leaves them.",
                   Plan.codecsMissing.join(", "), System.profile.codecs?.source ?? "")
        enabled: System.helperAvailable && Plan.codecsMissing.length > 0
        checked: Plan.codecsMissing.length === 0 || Plan.codecsOn
        onToggled: Plan.codecsOn = checked
    }

    Repeater {
        id: installRepeater

        model: Plan.revision >= 0 ? Plan.tvAppInstalls.filter(app => !app.hidden) : []

        BigscreenUI.SwitchDelegate {
            smallDescription: false
            required property var modelData

            Layout.fillWidth: true
            icon.name: modelData.icon || "application-x-executable"
            text: modelData.title
            description: {
                if (modelData.installed) {
                    return i18n("Installed");
                }
                if (!modelData.available) {
                    return i18n("Not in this computer's software sources");
                }
                return modelData.description;
            }
            enabled: System.helperAvailable && !modelData.installed && modelData.available
            checked: modelData.installed || (Plan.installChoices[modelData.id] ?? false)
            onToggled: Plan.setInstall(modelData.id, checked)
        }
    }

    BigscreenUI.Label {
        Layout.fillWidth: true
        Layout.topMargin: Kirigami.Units.gridUnit
        visible: Plan.streamingBrowser !== null || streamingRepeater.count > 0
        text: i18n("Streaming services")
        type: BigscreenUI.Label.Section
        wrapMode: Text.Wrap
    }
    BigscreenUI.Label {
        Layout.fillWidth: true
        Layout.bottomMargin: Kirigami.Units.smallSpacing
        visible: Plan.streamingBrowser !== null || streamingRepeater.count > 0
        text: (Plan.streamingPossible
              ? i18n("Each one switched on gets a tile that opens the service's website full screen in Google Chrome, which is installed if it isn't already. Sign in once per service. Where the remote's arrows don't get far enough on a website, a mouse, an air mouse or KDE Connect helps. On Linux the services limit the picture, often to 720p and sometimes lower, as they keep higher quality for devices with hardware copy protection; YouTube and your own media aren't limited.")
              : i18n("These need Google Chrome from Flathub, which can't be installed from here."))
              + " " + i18n("To add another service, put a file for it in %1, as the README describes, and open BigScreen-Clean again.", System.streamingFolder())
        color: Kirigami.Theme.disabledTextColor
        wrapMode: Text.Wrap
    }

    Repeater {
        id: streamingRepeater

        model: Plan.revision >= 0 ? Plan.streamingServices : []

        BigscreenUI.SwitchDelegate {
            smallDescription: false
            required property var modelData

            Layout.fillWidth: true
            icon.name: modelData.icon || "video-television"
            text: modelData.title
            description: modelData.missing ? i18n("Its file was taken away. Switch off to remove the tile.")
                       : modelData.on ? i18n("Has a tile. Switch off to remove it.") : ""
            enabled: modelData.on || (Plan.streamingPossible && !modelData.missing)
            checked: Plan.streamingChoices[modelData.id] ?? false
            onToggled: Plan.setStreaming(modelData.id, checked)
        }
    }

    BigscreenUI.SwitchDelegate {
        smallDescription: false
        Layout.fillWidth: true
        visible: streamingRepeater.count > 0
        enabled: Plan.streamingPossible || Plan.streamingServices.some(service => service.on)
        icon.name: "input-tvremote-symbolic"
        text: i18n("Move with the remote's arrows on the websites")
        description: i18n("The arrows move a highlight between each website's buttons and tiles, and OK clicks the one highlighted (Chrome's spatial navigation). Most websites go along; on some the highlight is hard to see or skips things.")
        checked: Plan.remoteArrowsOn
        onToggled: Plan.remoteArrowsOn = checked
    }

    BigscreenUI.SwitchDelegate {
        smallDescription: false
        Layout.fillWidth: true
        visible: streamingRepeater.count > 0 && Plan.auraApp !== null
        enabled: Plan.auraPossible
        icon.name: "org.kde.aura-browser"
        text: i18n("Open streaming services in Aura Browser")
        description: Plan.auraPossible
            ? i18n("Aura is made for the remote: the arrows move a pointer over the website, and OK clicks. Protected video plays with the copy protection (Widevine) from Google Chrome, which stays installed for it. Without it, the tiles open in Chrome. Aura is installed if needed. A service that refuses Aura can be switched back here.")
            : i18n("Aura Browser can't be installed on this computer.")
        checked: Plan.streamingInAura
        onToggled: Plan.streamingInAura = checked
    }

    BigscreenUI.SwitchDelegate {
        smallDescription: false
        Layout.fillWidth: true
        Layout.topMargin: Kirigami.Units.gridUnit
        icon.name: "starred-symbolic"
        text: i18n("Put these on the home screen's Favorites row")
        description: i18n("The apps and streaming services switched on above, first on the home screen. They show there the next time you log in. Change them later with Edit Home Screen.")
        checked: Plan.addToFavorites
        onToggled: Plan.addToFavorites = checked
    }

    BigscreenUI.Label {
        Layout.fillWidth: true
        visible: !System.helperAvailable
        text: i18n("The system part of BigScreen-Clean isn't installed, so apps can't be installed from here.")
        color: Kirigami.Theme.disabledTextColor
        wrapMode: Text.Wrap
    }
}
