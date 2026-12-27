// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T

import org.kde.bigscreen.ui as BigscreenUI

import io.github.plankstream.bigscreenclean

StepPage {
    id: root

    step: 1
    heading: i18n("Screen and sleep")
    explanation: i18n("Plasma Bigscreen decides when the screen turns off, not the computer's own timers. Video players keep the screen on while something plays.")

    onNext: root.window.nextStep(root.window.couchPageComponent)

    T.StackView.onActivated: screenOffDelegate.forceActiveFocus()

    BigscreenUI.ComboBoxDelegate {
        smallDescription: false
        id: screenOffDelegate

        readonly property var minutes: [15, 30, 60, 120, 0]

        Layout.fillWidth: true
        focus: true
        icon.name: "video-display"
        text: i18n("Turn the screen off")
        model: minutes.map(m => Plan.screenOffText(m))
        currentIndex: Math.max(0, minutes.indexOf(Plan.screenOffMinutes))
        onActivated: index => Plan.screenOffMinutes = minutes[index]
    }
    BigscreenUI.SwitchDelegate {
        smallDescription: false
        Layout.fillWidth: true
        icon.name: "system-lock-screen"
        text: i18n("Lock the screen")
        description: i18n("A locked screen needs a password typed on the TV, so it's off")
        checked: !Plan.noScreenLock
        onToggled: Plan.noScreenLock = !checked
    }
    BigscreenUI.SwitchDelegate {
        smallDescription: false
        Layout.fillWidth: true
        icon.name: "system-suspend"
        text: i18n("Sleep while plugged in")
        description: i18n("Most remotes can't wake a sleeping computer, so it's off")
        checked: !Plan.noSleepOnPower
        onToggled: Plan.noSleepOnPower = !checked
    }
    BigscreenUI.ComboBoxDelegate {
        smallDescription: false
        Layout.fillWidth: true
        visible: Plan.hasLid
        icon.name: "computer-laptop"
        text: i18n("Closing the lid")
        model: [i18n("Keeps running while a TV is plugged in"), i18n("Always keeps running"), i18n("Puts it to sleep")]
        currentIndex: Plan.lidMode
        onActivated: index => Plan.lidMode = index
    }
    BigscreenUI.SwitchDelegate {
        smallDescription: false
        Layout.fillWidth: true
        visible: Plan.hasLid
        icon.name: "video-display"
        text: i18n("Laptop screen with a TV plugged in")
        description: i18n("Off turns the laptop's own screen off while a TV is plugged in, and on again when it's unplugged")
        checked: Plan.laptopScreenWithTv
        onToggled: Plan.laptopScreenWithTv = checked
    }
    BigscreenUI.SwitchDelegate {
        smallDescription: false
        Layout.fillWidth: true
        visible: Plan.battery.supported
        icon.name: "battery-080"
        text: i18n("Battery: stop charging at 80%")
        description: Plan.batteryLimitDone ? i18n("Already so")
            : i18n("Plugged in all the time, a battery kept full wears out fastest. Now it charges to %1%.", Plan.battery.limit)
        checked: Plan.batteryLimitOn || Plan.batteryLimitDone
        enabled: !Plan.batteryLimitDone && System.helperAvailable
        onToggled: Plan.batteryLimitOn = checked
    }
    BigscreenUI.SwitchDelegate {
        smallDescription: false
        Layout.fillWidth: true
        icon.name: "audio-speakers"
        text: i18n("Sound through the TV")
        description: {
            if (Plan.tvSound === null) {
                return i18n("No TV with sound is plugged into HDMI now");
            }
            if (Plan.tvSoundDone) {
                return i18n("Already so");
            }
            return i18n("Plays sound on the TV over HDMI, and keeps it ready so short sounds and the start of videos aren't cut off");
        }
        checked: Plan.tvSound !== null && (Plan.tvSoundOn || Plan.tvSoundDone)
        enabled: Plan.tvSound !== null && !Plan.tvSoundDone
        onToggled: Plan.tvSoundOn = checked
    }
    BigscreenUI.SwitchDelegate {
        smallDescription: false
        Layout.fillWidth: true
        icon.name: "media-playback-pause"
        text: i18n("Only one app plays at a time")
        description: i18n("Starting a video or music in one app pauses the others, so two don't play over each other")
        checked: Plan.onePlayerAtATime
        onToggled: Plan.onePlayerAtATime = checked
    }
    BigscreenUI.SwitchDelegate {
        smallDescription: false
        Layout.fillWidth: true
        icon.name: "preferences-system-power-management"
        text: i18n("Only Plasma acts on idle")
        description: i18n("Stops the system's own idle timer from acting behind Plasma's back. From the next start.")
        checked: Plan.onlyPlasmaOnIdle
        enabled: System.helperAvailable
        onToggled: Plan.onlyPlasmaOnIdle = checked
    }
}
