import QtQuick 2.0
import Sailfish.Silica 1.0
import com.jolla.settings 1.0
import com.jolla.settings.system 1.0
import org.nemomobile.dbus 2.0

SettingsToggle {
    id: root

    property string sharingState: "unknown"
    property bool configured: false
    property bool pending: false
    readonly property bool sharing: sharingState === "running"
    readonly property bool changing: sharingState === "starting" || sharingState === "stopping"

    function applySnapshot(reply) {
        var data = JSON.parse(reply)
        configured = data.settings.hasPassword && data.profiles.some(function(profile) {
            return profile.path === data.settings.profile
        })
        sharingState = data.state
    }

    function refresh(done) {
        function failed() {
            configured = false
            sharingState = "unknown"
            if (done) done()
        }
        if (!backend.typedCall("Snapshot", [], function(reply) {
            applySnapshot(reply)
            if (done) done()
        }, failed)) failed()
    }

    function send(method) {
        function finished(message) {
            pending = false
            // The app shows why the hotspot could not be started.
            if (message) ui.call("showApp", [])
            refresh()
        }
        if (!backend.typedCall(method, [], finished, function() { finished("failed") }))
            finished("failed")
    }

    name: "VPNspot"
    icon.source: "/usr/share/harbour-vpnspot/icons/vpnspot-" +
                 (sharing ? "green" : changing || configured ? "yellow" : "red") + ".svg"
    checked: sharing
    active: sharing
    busy: pending || changing

    onToggled: {
        if (pending) return
        pending = true
        // Act on the current state, not on what was shown last.
        refresh(function() {
            if (sharingState === "running" || sharingState === "starting") {
                send("Stop")
            } else if (sharingState === "stopping") {
                pending = false
            } else if (!configured) {
                pending = false
                ui.call("showApp", [])
            } else {
                send("Start")
            }
        })
    }

    menu: ContextMenu {
        MenuItem {
            text: qsTr("VPNspot settings")
            onClicked: ui.call("showSettings", [])
        }
    }

    DBusInterface {
        id: backend
        bus: DBus.SystemBus
        service: "org.sailfishos.VpnSpot"
        path: "/org/sailfishos/VpnSpot"
        iface: "org.sailfishos.VpnSpot"
        signalsEnabled: true

        function hotspotChanged() { root.refresh() }
    }

    DBusInterface {
        id: ui
        bus: DBus.SessionBus
        service: "org.sailfishos.VpnSpotUi"
        path: "/org/sailfishos/VpnSpotUi"
        iface: "org.sailfishos.VpnSpotUi"
    }

    Component.onCompleted: refresh()
}
