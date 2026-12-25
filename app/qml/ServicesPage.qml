// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

import org.kde.bigscreen.ui as BigscreenUI

import io.github.plankstream.bigscreenclean

StepPage {
    id: root

    step: 3
    heading: i18n("Services and speed")
    explanation: i18n("Turn off what's running that a TV doesn't need. Only services that are on now are listed; switched on means it will be turned off.")

    onNext: root.window.nextStep(root.window.appsPageComponent)

    T.StackView.onActivated: (serviceRepeater.count > 0 ? serviceRepeater.itemAt(0) : indexingDelegate).forceActiveFocus()

    Repeater {
        id: serviceRepeater

        model: Plan.revision >= 0 ? Plan.services : []

        BigscreenUI.SwitchDelegate {
            required property var modelData

            Layout.fillWidth: true
            icon.name: "system-run"
            text: i18nc("@option:check service name", "Turn off: %1", modelData.title)
            description: modelData.description
            checked: Plan.serviceChoices[modelData.id] ?? false
            enabled: System.helperAvailable
            onToggled: Plan.setService(modelData.id, checked)
        }
    }
    BigscreenUI.SwitchDelegate {
        id: indexingDelegate

        Layout.fillWidth: true
        visible: Plan.fileIndexingOn
        icon.name: "baloo"
        text: i18n("Turn off: File indexing")
        description: i18n("Reads every file to make searching inside them fast. A TV rarely searches files, and the disk and processor are freed.")
        checked: Plan.fileIndexingOff
        onToggled: Plan.fileIndexingOff = checked
    }
    BigscreenUI.SwitchDelegate {
        Layout.fillWidth: true
        icon.name: "speedometer"
        text: i18n("Full performance while plugged in")
        description: i18n("Smoother menus and video, using a little more power")
        checked: Plan.performanceProfile
        onToggled: Plan.performanceProfile = checked
    }
}
