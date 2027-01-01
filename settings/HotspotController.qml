import QtQuick 2.0
import org.nemomobile.dbus 2.0

DBusInterface {
    id: controller
    bus: DBus.SystemBus
    service: "org.sailfishos.VpnSpot"
    path: "/org/sailfishos/VpnSpot"
    iface: "org.sailfishos.VpnSpot"

    property var snapshot: ({ settings: {}, profiles: [], clients: [], log: [], state: "unknown" })
    property bool loading: false
    property bool pending: false
    property bool connected: false
    property string errorText: ""
    readonly property bool editable: connected && !pending &&
                                     (snapshot.state === "stopped" || snapshot.state === "error")

    function refresh() {
        if (loading || pending) return
        loading = true
        typedCall("Snapshot", [], function(reply) {
            loading = false
            connected = true
            snapshot = JSON.parse(reply)
        }, function() {
            loading = false
            connected = false
        })
    }

    function request(method, args, done) {
        if (pending) return
        pending = true
        errorText = ""
        typedCall(method, args, function(message) {
            pending = false
            errorText = message
            refresh()
            if (!message && done) done()
        }, function() {
            pending = false
            errorText = qsTr("The hotspot service could not process the request.")
            refresh()
        })
    }

    function configure(values, done) {
        request("Configure", [{type: "s", value: JSON.stringify(values)}], done)
    }

    function readPassword(done, failed) {
        if (!typedCall("HotspotPassword", [], done, failed)) failed()
    }
}
