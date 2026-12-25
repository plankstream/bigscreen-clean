// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

import org.kde.bigscreen.ui as BigscreenUI

import io.github.plankstream.bigscreenclean

StepPage {
    id: root

    step: 2
    heading: i18n("From the couch")
    explanation: i18n("Start-up and input for a remote, a game controller or a phone, with no keyboard needed.")

    onNext: root.window.nextStep(root.window.servicesPageComponent)

    T.StackView.onActivated: autologinDelegate.forceActiveFocus()

    BigscreenUI.SwitchDelegate {
        id: autologinDelegate

        Layout.fillWidth: true
        focus: true
        icon.name: "system-log-out"
        text: i18n("Start straight into Plasma Bigscreen")
        description: i18n("No sign-in screen at start-up. Anyone who turns it on is signed in as %1. A Wi-Fi password kept in the wallet may then be asked for once; saving the network for all users avoids it.", System.userName)
        checked: Plan.autologin
        enabled: System.helperAvailable
        onToggled: Plan.autologin = checked
    }
    BigscreenUI.SwitchDelegate {
        Layout.fillWidth: true
        icon.name: "preferences-system-bluetooth"
        text: i18n("Turn Bluetooth on at start-up")
        description: Plan.bluetoothOn ? i18n("Already on") : i18n("So Bluetooth remotes and controllers reconnect by themselves")
        checked: Plan.bluetoothAtStart
        onToggled: Plan.bluetoothAtStart = checked
    }
    BigscreenUI.ButtonDelegate {
        Layout.fillWidth: true
        icon.name: "input-gamepad"
        text: i18n("Remote and controller settings")
        description: i18n("Pair controllers, the TV's own remote over HDMI (CEC) and the phone app, in Bigscreen Settings")
        onClicked: System.run("plasma-bigscreen-settings", [], () => {})
    }
}
