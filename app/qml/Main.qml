// SPDX-FileCopyrightText: 2026 BigScreen-Clean contributors
// SPDX-License-Identifier: GPL-2.0-or-later

import QtQuick
import QtCore

import org.kde.bigscreen.ui as BigscreenUI

BigscreenUI.ApplicationWindow {
    id: root

    width: 1280
    height: 720
    minimumWidth: 600
    minimumHeight: 500
    visible: true
    title: i18n("BigScreen-Clean")

    Settings {
        id: settings
        category: "General"
        property bool firstRunDone: false
    }

    // Opening it once is enough for it not to open by itself again
    function finishFirstRun(): void {
        settings.firstRunDone = true;
        settings.sync();
    }

    function nextStep(component: Component): void {
        pageStack.push(component);
    }

    readonly property list<BigscreenUI.Page> pages: [
        WelcomePage { id: welcomePage }
    ]
    initialPage: welcomePage

    readonly property Component screenPageComponent: ScreenPage {}
    readonly property Component couchPageComponent: CouchPage {}
    readonly property Component servicesPageComponent: ServicesPage {}
    readonly property Component appsPageComponent: AppsPage {}
    readonly property Component tvAppsPageComponent: TvAppsPage {}
    readonly property Component themePageComponent: ThemePage {}
    readonly property Component reviewPageComponent: ReviewPage {}

    Component.onCompleted: {
        Plan.load();
        finishFirstRun();
    }
}
