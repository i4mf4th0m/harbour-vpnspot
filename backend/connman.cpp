#include "vpnspot.h"

#include <QtDBus>
#include <QHostAddress>
#include <net/if.h>

QList<Profile> profiles()
{
    auto call = QDBusMessage::createMethodCall("net.connman.vpn", "/",
                                               "net.connman.vpn.Manager", "GetConnections");
    const auto reply = QDBusConnection::systemBus().call(call, QDBus::Block, 5000);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.signature() != "a(oa{sv})")
        throw Failure("Cannot read ConnMan VPN profiles: " + reply.errorMessage());
    const auto array = reply.arguments().first().value<QDBusArgument>();
    QList<Profile> result;
    array.beginArray();
    while (!array.atEnd()) {
        QDBusObjectPath path;
        QVariantMap properties;
        array.beginStructure();
        array >> path >> properties;
        array.endStructure();
        result.append(Profile{path.path(), properties.value("Name", path.path()).toString(),
                              properties.value("State").toString() == "ready",
                              properties.value("Index").toInt(),
                              qdbus_cast<QStringList>(properties.value("Nameservers"))});
    }
    array.endArray();
    return result;
}

Tunnel selectedTunnel(const Settings &settings)
{
    for (const Profile &p : profiles()) {
        if (p.path != settings.profile || !p.ready) continue;
        char device[IF_NAMESIZE];
        if (p.index <= 0 || !if_indextoname(p.index, device))
            throw Failure("Selected VPN has no tunnel interface.");
        for (const QString &server : p.dns) {
            const QHostAddress ip(server);
            if (ip.protocol() == QAbstractSocket::IPv4Protocol && ip.toIPv4Address()
                    && !ip.isLoopback() && !ip.isMulticast()
                    && !ip.isInSubnet(QHostAddress::parseSubnet(settings.subnet)))
                return {QString::fromLatin1(device), ip.toString(), unsigned(p.index)};
        }
        throw Failure("The selected VPN has no usable IPv4 DNS server.");
    }
    throw Failure("Connect the selected VPN in Sailfish settings first.");
}
