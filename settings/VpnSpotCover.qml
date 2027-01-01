import QtQuick 2.0
import Sailfish.Silica 1.0

CoverBackground {
    id: cover
    HotspotController { id: backend }
    Timer {
        interval: 3000
        repeat: true
        triggeredOnStart: true
        running: cover.status === Cover.Active
        onTriggered: backend.refresh()
    }

    Column {
        anchors.centerIn: parent
        width: parent.width - 2 * Theme.paddingSmall
        spacing: Theme.paddingSmall

        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "VPNspot"
            color: Theme.highlightColor
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: Theme.fontSizeSmall
            text: {
                if (!backend.connected) return qsTr("Unavailable")
                switch (backend.snapshot.state) {
                case "running": return qsTr("Active")
                case "starting": return qsTr("Starting…")
                case "stopping": return qsTr("Stopping…")
                case "stopped": return qsTr("Inactive")
                case "error": return qsTr("Error")
                default: return qsTr("Unavailable")
                }
            }
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: Theme.fontSizeSmall
            text: qsTr("Clients: %1").arg(backend.connected ? backend.snapshot.clients.length : "—")
        }
    }
}
