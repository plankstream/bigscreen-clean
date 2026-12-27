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

    step: 4
    heading: i18n("Apps on the TV")
    explanation: i18n("Switched on shows the app in the Bigscreen launcher. Apps that need a mouse and keyboard are switched off; they stay installed and still show in the desktop session.")

    onNext: root.window.nextStep(root.window.tvAppsPageComponent)

    T.StackView.onActivated: (appRepeater.count > 0 ? appRepeater.itemAt(0) : uninstallDelegate).forceActiveFocus()

    BigscreenUI.Label {
        Layout.fillWidth: true
        text: i18np("%1 app will be hidden", "%1 apps will be hidden", Plan.revision >= 0 ? Plan.hiddenApps().length : 0)
        color: Kirigami.Theme.disabledTextColor
    }

    Repeater {
        id: appRepeater

        model: Plan.revision >= 0 ? Plan.apps : []

        BigscreenUI.SwitchDelegate {
            smallDescription: false
            required property var modelData

            Layout.fillWidth: true
            icon.name: modelData.icon || "application-x-executable"
            text: modelData.name
            description: modelData.tvApp ? i18n("Made for the TV") : (modelData.comment || "")
            checked: !(Plan.hiddenChoices[modelData.id] ?? false)
            onToggled: Plan.setHidden(modelData.id, !checked)
        }
    }

    BigscreenUI.SwitchDelegate {
        smallDescription: false
        id: uninstallDelegate

        Layout.fillWidth: true
        Layout.topMargin: Kirigami.Units.gridUnit
        icon.name: "edit-delete"
        text: i18n("Also uninstall the hidden apps")
        description: i18n("Frees disk space, but they're gone from the desktop session too. You'll see the full list before anything is removed. Parts of Plasma and the system are never removed.")
        checked: Plan.uninstallHidden
        enabled: System.helperAvailable
        onToggled: Plan.uninstallHidden = checked
    }
}
