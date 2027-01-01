import QtQuick 2.0
import Sailfish.Silica 1.0
import org.nemomobile.dbus 2.0

ApplicationWindow {
    id: app

    property bool settingsRequested: false

    initialPage: Qt.resolvedUrl("file:///usr/share/jolla-settings/pages/vpnspot/VpnSpotPage.qml")
    cover: Qt.resolvedUrl("file:///usr/share/jolla-settings/pages/vpnspot/VpnSpotCover.qml")

    // Used by the Top Menu shortcut; D-Bus activation starts the app if needed.
    DBusAdaptor {
        service: "org.sailfishos.VpnSpotUi"
        path: "/org/sailfishos/VpnSpotUi"
        iface: "org.sailfishos.VpnSpotUi"

        function showApp() { app.activate() }
        function showSettings() {
            app.settingsRequested = true
            app.activate()
        }
    }

    // The main page and the service data may not be ready right after launch.
    Timer {
        interval: 200
        repeat: true
        running: app.settingsRequested
        onTriggered: {
            var main = pageStack.find(function(page) { return page.objectName === "vpnSpotMain" })
            if (!main || pageStack.busy) return
            if (pageStack.currentPage.objectName === "vpnSpotSettings") {
                app.settingsRequested = false
                return
            }
            if (!main.controller.connected) {
                main.controller.refresh()
                return
            }
            app.settingsRequested = false
            if (pageStack.currentPage !== main) pageStack.pop(main, PageStackAction.Immediate)
            pageStack.push(Qt.resolvedUrl("file:///usr/share/jolla-settings/pages/vpnspot/HotspotSettings.qml"),
                           {backend: main.controller}, PageStackAction.Immediate)
        }
    }
}
