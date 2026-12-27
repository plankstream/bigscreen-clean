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
        smallDescription: false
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
        smallDescription: false
        Layout.fillWidth: true
        visible: Plan.wallet.enabled
        icon.name: "kwalletmanager"
        text: i18n("Open saved passwords without asking")
        description: {
            if (Plan.walletDone) {
                return i18n("Already so");
            }
            const what = i18n("KDE's wallet keeps Wi-Fi and app passwords. With no password it never asks for one on the TV, but anyone using this computer can see them.");
            if (!Plan.wallet.exists) {
                return what;
            }
            return Plan.wallet.unlocked ? i18n("%1 The passwords in it now move over. The old wallet is kept, and Undo brings it back.", what)
                                        : i18n("%1 It's locked now, so the passwords in it stay behind: open it below first to move them. The old wallet is kept, and Undo brings it back.", what);
        }
        checked: Plan.walletOpenOn || Plan.walletDone
        enabled: !Plan.walletDone
        onToggled: Plan.walletOpenOn = checked
    }
    BigscreenUI.ButtonDelegate {
        smallDescription: false
        Layout.fillWidth: true
        visible: Plan.wallet.enabled && Plan.wallet.exists && !Plan.wallet.unlocked && !Plan.walletDone
        icon.name: "unlock"
        text: i18n("Open the wallet")
        description: i18n("Asks for its password once, so the passwords in it move to the new wallet")
        onClicked: {
            System.unlockWallet();
            walletCheck.start();
        }

        // Until the password is given
        Timer {
            id: walletCheck

            interval: 2000
            repeat: true
            onTriggered: {
                const now = System.walletState();
                if (now.unlocked) {
                    stop();
                    Plan.wallet = now;
                    Plan.walletOpenOn = true;
                }
            }
        }
    }
    BigscreenUI.SwitchDelegate {
        smallDescription: false
        Layout.fillWidth: true
        icon.name: "preferences-system-bluetooth"
        text: i18n("Turn Bluetooth on at start-up")
        description: Plan.bluetoothOn ? i18n("Already on") : i18n("So Bluetooth remotes and controllers reconnect by themselves")
        checked: Plan.bluetoothAtStart
        onToggled: Plan.bluetoothAtStart = checked
    }
    BigscreenUI.SwitchDelegate {
        smallDescription: false
        Layout.fillWidth: true
        visible: Plan.keyboard !== null
        icon.name: "input-keyboard-virtual"
        text: i18n("On-screen keyboard")
        description: {
            if (Plan.keyboardDone) {
                return i18n("Already on: the home overlay's On-screen Keyboard button opens it, and Home closes it");
            }
            const what = i18n("For typing with the remote: the home overlay's On-screen Keyboard button opens it, and Home closes it.");
            if (Plan.keyboardInstalled) {
                return what;
            }
            return System.helperAvailable ? i18n("%1 KDE's Plasma Keyboard is installed for it.", what)
                                          : i18n("%1 It needs the %2 package, which the system part of BigScreen-Clean installs.", what, Plan.keyboard.package);
        }
        checked: Plan.keyboardOn || Plan.keyboardDone
        enabled: !Plan.keyboardDone && (Plan.keyboardInstalled || System.helperAvailable)
        onToggled: Plan.keyboardOn = checked
    }
    BigscreenUI.ButtonDelegate {
        smallDescription: false
        Layout.fillWidth: true
        icon.name: "input-gamepad"
        text: i18n("Remote and controller settings")
        description: i18n("Pair controllers, the TV's own remote over HDMI (CEC) and the phone app, in Bigscreen Settings")
        onClicked: System.run("plasma-bigscreen-settings", [], () => {})
    }
}
