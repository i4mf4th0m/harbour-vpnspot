#include "vpnspot.h"

#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <openssl/evp.h>

namespace {
const QString directory = "/var/lib/harbour-vpnspot";
const QString filename = directory + "/settings.json";

bool privateSubnet(const QString &cidr)
{
    const QString ip = cidr.section('/', 0, 0);
    const QHostAddress address(ip);
    return address.protocol() == QAbstractSocket::IPv4Protocol
            && cidr == address.toString() + "/24"
            && (address.toIPv4Address() & 255) == 0
            && (address.isInSubnet(QHostAddress("10.0.0.0"), 8)
                || address.isInSubnet(QHostAddress("172.16.0.0"), 12)
                || address.isInSubnet(QHostAddress("192.168.0.0"), 16));
}
}

QJsonObject Settings::publicValues() const
{
    return {{"profile", profile}, {"ssid", ssid}, {"subnet", subnet},
            {"hours", hours}, {"hasPassword", !psk.isEmpty()}};
}

void Settings::update(const QJsonObject &patch)
{
    const QString previousSsid = ssid;
    QString password;
    for (auto it = patch.begin(); it != patch.end(); ++it) {
        if (it.key() == "hours") {
            hours = it.value().toInt(-1);
            if (hours < 0 || hours > 24)
                throw Failure("Select 0 to 24 whole hours.");
            continue;
        }
        if (!it.value().isString())
            throw Failure("Expected a text setting.");
        const QString value = it.value().toString();
        if (it.key() == "ssid") ssid = value;
        else if (it.key() == "profile") profile = value;
        else if (it.key() == "subnet") subnet = value;
        else if (it.key() == "password") password = value;
        else throw Failure("Unknown setting.");
    }
    if (!profile.isEmpty() && !QRegularExpression("^(/[A-Za-z0-9_]+)+\\z").match(profile).hasMatch())
        throw Failure("Invalid VPN profile path.");
    const QByteArray salt = ssid.toUtf8();
    if (salt.isEmpty() || salt.size() > 32 || QRegularExpression("[\\p{C}]",
            QRegularExpression::UseUnicodePropertiesOption).match(ssid).hasMatch())
        throw Failure("Enter a printable SSID of 1–32 bytes.");
    if (!privateSubnet(subnet))
        throw Failure("Enter a private IPv4 /24 network, e.g. 172.27.43.0/24.");
    if (patch.contains("password") && password.isEmpty())
        throw Failure("Use 8–63 printable ASCII characters for the password.");
    if (password.isEmpty() && previousSsid != ssid) password = passphrase;
    if (password.isEmpty()) {
        if (previousSsid != ssid && !psk.isEmpty())
            throw Failure("Re-enter the password when changing the SSID.");
        return;
    }
    if (!QRegularExpression("^[ -~]{8,63}\\z").match(password).hasMatch())
        throw Failure("Use 8–63 printable ASCII characters for the password.");
    const QByteArray pass = password.toLatin1();
    unsigned char key[32];
    if (!PKCS5_PBKDF2_HMAC_SHA1(pass.constData(), pass.size(),
            reinterpret_cast<const unsigned char *>(salt.constData()), salt.size(), 4096, sizeof key, key))
        throw Failure("Cannot derive WPA key.");
    psk = QByteArray(reinterpret_cast<const char *>(key), sizeof key).toHex();
    passphrase = password;
}

Settings Settings::load()
{
    QFile file(filename);
    Settings result;
    if (!file.exists()) return result;
    if (!file.open(QIODevice::ReadOnly)) throw Failure(file.errorString());
    const auto doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) throw Failure("Invalid settings file.");
    auto fields = doc.object();
    const QString key = fields.take("psk").toString();
    const QString password = fields.take("passphrase").toString();
    result.update(fields);
    if (!key.isEmpty() && !QRegularExpression("^[a-fA-F0-9]{64}\\z").match(key).hasMatch())
        throw Failure("Invalid stored WPA key.");
    result.psk = key;
    result.passphrase = password;
    return result;
}

void Settings::save() const
{
    if (!QDir().mkpath(directory)) throw Failure("Cannot create settings directory.");
    auto fields = publicValues();
    fields.remove("hasPassword");
    fields.insert("psk", psk);
    if (!passphrase.isEmpty()) fields.insert("passphrase", passphrase);
    QSaveFile file(filename);
    const auto contents = QJsonDocument(fields).toJson();
    if (!file.open(QIODevice::WriteOnly)
            || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)
            || file.write(contents) != contents.size() || !file.commit())
        throw Failure("Cannot save hotspot settings: " + file.errorString());
}
