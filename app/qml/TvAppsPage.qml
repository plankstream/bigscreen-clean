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

    onNext: root.window.nextStep(root.window.reviewPageComponent)

    T.StackView.onActivated: {
        for (let i = 0; i < installRepeater.count; i++) {
            if (installRepeater.itemAt(i).enabled) {
                installRepeater.itemAt(i).forceActiveFocus();
                return;
            }
        }
        root.nextButton.forceActiveFocus();
    }

    Repeater {
        id: installRepeater

        model: Plan.revision >= 0 ? Plan.tvAppInstalls : []

        BigscreenUI.SwitchDelegate {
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
        visible: !System.helperAvailable
        text: i18n("The system part of BigScreen-Clean isn't installed, so apps can't be installed from here.")
        color: Kirigami.Theme.disabledTextColor
        wrapMode: Text.Wrap
    }
}
