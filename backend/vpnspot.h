#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <stdexcept>

class Failure : public std::runtime_error {
public:
    explicit Failure(const QString &message) : std::runtime_error(message.toStdString()) {}
};

struct Settings {
    QString profile, ssid = "JollAP", subnet = "172.27.43.0/24", psk, passphrase;
    int hours = 0;
    static Settings load();
    void save() const;
    void update(const QJsonObject &patch);
    QJsonObject publicValues() const;
};

struct Profile {
    QString path, name;
    bool ready;
    int index;
    QStringList dns;
};

struct Tunnel {
    QString device, dns;
    unsigned index;
    bool operator==(const Tunnel &other) const {
        return index == other.index && device == other.device && dns == other.dns;
    }
};

QList<Profile> profiles();
Tunnel selectedTunnel(const Settings &settings);
QString command(const QString &program, const QStringList &args, int timeout = 5000);
bool stopRequested();
int runWifi(const Settings &settings);
