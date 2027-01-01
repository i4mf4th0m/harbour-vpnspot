#include "vpnspot.h"

#include <QtDBus>
#include <QCoreApplication>
#include <QDateTime>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>
#include <csignal>
#include <cstdio>
#include <sys/stat.h>
#include <systemd/sd-login.h>
#include <time.h>
#include <unistd.h>

namespace {
volatile sig_atomic_t stopping = 0;
void onSignal(int) { stopping = 1; }
const QString busName = "org.sailfishos.VpnSpot";
const QString busPath = "/org/sailfishos/VpnSpot";

qint64 bootSeconds()
{
    timespec now{};
    clock_gettime(CLOCK_BOOTTIME, &now);
    return now.tv_sec;
}
}

bool stopRequested() { return stopping != 0; }

class Service : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.sailfishos.VpnSpot")
public:
    Service()
    {
        worker.setProcessChannelMode(QProcess::MergedChannels);
        connect(&worker, &QProcess::readyReadStandardOutput, this, &Service::readOutput);
        connect(&worker, static_cast<void(QProcess::*)(int,QProcess::ExitStatus)>(&QProcess::finished),
                this, [this](int code, QProcess::ExitStatus status) {
            readOutput();
            const bool stoppedBeforeSetup = state == "stopping" && status == QProcess::CrashExit && code == SIGTERM;
            state = (status == QProcess::NormalExit && code == 0) || stoppedBeforeSetup ? "stopped" : "error";
            deadline = 0;
            clients.clear();
            associated.clear();
            dhcpAddresses.clear();
            hostnames.clear();
            record(state == "error" ? "Sharing failed; see preceding messages." : "Sharing stopped.");
            emit HotspotChanged();
            if (stopRequested()) QCoreApplication::quit();
        });
        connect(&timer, &QTimer::timeout, this, &Service::tick);
        timer.start(500);
    }

signals:
    void HotspotChanged();   // no data: listeners call Snapshot()

public slots:
    QString Snapshot()
    {
        if (!authorize()) return {};
        QJsonArray list;
        QString warning;
        try {
            for (const Profile &p : profiles())
                list.append(QJsonObject{{"path",p.path},{"name",p.name},{"ready",p.ready}});
        } catch (const Failure &e) { warning = QString::fromUtf8(e.what()); }
        const QJsonObject data{{"profiles",list},{"warning",warning},{"state",state},
                               {"settings",settings.publicValues()},
                               {"clients",QJsonArray::fromStringList(clients)},
                               {"log",QJsonArray::fromStringList(log)}};
        return QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact));
    }

    QString HotspotPassword()
    {
        if (!authorize()) return {};
        return settings.passphrase;
    }

    QString Configure(const QString &payload)
    {
        if (!authorize()) return {};
        const auto doc = QJsonDocument::fromJson(payload.toUtf8());
        if (!doc.isObject()) return "Invalid settings request.";
        // The worker has already configured WPA by the time it reports running.
        // Save a password-only change for the next start without interrupting clients.
        if (worker.state() != QProcess::NotRunning &&
                !(state == "running" && doc.object().keys() == QStringList{"password"}))
            return "Stop sharing before changing these settings.";
        try {
            Settings next = settings;
            next.update(doc.object());
            next.save();
            settings = next;
            emit HotspotChanged();
        } catch (const Failure &e) { return QString::fromUtf8(e.what()); }
        return {};
    }

    QString Start()
    {
        if (!authorize()) return {};
        if (stopRequested()) return "Service is shutting down.";
        if (worker.state() != QProcess::NotRunning) return "Hotspot already starting or running.";
        if (settings.profile.isEmpty() || settings.psk.isEmpty())
            return "Select a VPN and set a hotspot password first.";
        try {
            selectedTunnel(settings);
            state = "starting";
            worker.start(QCoreApplication::applicationFilePath(), QStringList{"--wifi"});
            if (!worker.waitForStarted(3000)) throw Failure("Cannot start Wi-Fi worker.");
            record("Starting Wi-Fi sharing.");
            emit HotspotChanged();
        } catch (const Failure &e) {
            state = "error";
            emit HotspotChanged();
            record(QString::fromUtf8(e.what()));
            return QString::fromUtf8(e.what());
        }
        return {};
    }

    QString Stop()
    {
        if (authorize()) stopWorker();
        return {};
    }

private:
    Settings settings = Settings::load();
    QString state = "stopped";
    QProcess worker;
    QTimer timer;
    QStringList log, clients, associated;
    QHash<QString, QString> dhcpAddresses, hostnames;
    qint64 deadline = 0, nextStationCheck = 0;

    bool authorize()
    {
        const auto uid = connection().interface()->serviceUid(message().service());
        uid_t active;
        if (uid.isValid() && (uid.value() == 0
                || (sd_seat_get_active("seat0", nullptr, &active) >= 0 && active == uid.value())))
            return true;
        sendErrorReply(QDBusError::AccessDenied, "Only the active device user may control the hotspot.");
        return false;
    }
    void record(const QString &line)
    {
        log.append(QTime::currentTime().toString("HH:mm:ss ") + line);
        if (log.size() > 150) log.removeFirst();
    }
    void readOutput()
    {
        while (worker.canReadLine()) {
            const auto line = QString::fromLocal8Bit(worker.readLine()).trimmed();
            if (line == "VPNSPOT_READY") {
                if (state == "starting") {
                    state = "running";
                    deadline = settings.hours ? bootSeconds() + settings.hours * 3600 : 0;
                    record("Wi-Fi sharing active.");
                    emit HotspotChanged();
                }
            } else if (line.startsWith("VPNSPOT_STA ")) {
                const auto fields = line.split(' ');
                if (fields.size() == 3 && QRegularExpression("^([0-9a-f]{2}:){5}[0-9a-f]{2}$").match(fields[2]).hasMatch()) {
                    if (fields[1] == "CONNECTED" && !associated.contains(fields[2])) associated.append(fields[2]);
                    if (fields[1] == "DISCONNECTED") associated.removeAll(fields[2]);
                    record("Station " + fields[2] + ": " + fields[1]);
                }
            } else if (!line.isEmpty()) {
                // dnsmasq's DHCPACK includes the leased IPv4 and optional client-supplied name.
                static const QRegularExpression ack("\\bDHCPACK\\(vpnspot0\\)\\s+([0-9.]+)\\s+([0-9a-fA-F:]{17})(?:\\s+(\\S+))?");
                const auto match = ack.match(line);
                if (match.hasMatch()) {
                    const QString mac = match.captured(2).toLower();
                    dhcpAddresses.insert(mac, match.captured(1));
                    hostnames.insert(mac, match.captured(3));
                }
                record(line);
            }
        }
    }
    void stopWorker()
    {
        if (worker.state() != QProcess::NotRunning && state != "stopping") {
            state = "stopping";
            worker.terminate();
            emit HotspotChanged();
        }
    }
    void tick()
    {
        if (stopRequested()) {
            if (worker.state() == QProcess::NotRunning) QCoreApplication::quit();
            else stopWorker();
            return;
        }
        if (state != "running") return;
        const auto now = bootSeconds();
        if (deadline && now >= deadline) {
            record("Time limit reached.");
            stopWorker();
            return;
        }
        if (now < nextStationCheck) return;
        nextStationCheck = now + 2;
        QStringList observed = associated;
        try {
            const auto stations = command("iw", {"dev","vpnspot0","station","dump"}, 2000);
            auto matches = QRegularExpression("^Station ([0-9a-fA-F:]{17})(?:\\s|$)",
                         QRegularExpression::MultilineOption).globalMatch(stations);
            while (matches.hasNext()) observed.append(matches.next().captured(1).toLower());
        } catch (const Failure &) { /* The interface can disappear during teardown. */ }
        observed.removeDuplicates();
        clients.clear();
        if (observed.isEmpty()) return;
        auto addresses = dhcpAddresses;
        try {
            const auto neighbors = command("ip", {"-4","neigh","show","dev","vpnspot0"}, 2000);
            for (const auto &line : neighbors.split('\n')) {
                const auto fields = line.simplified().split(' ');
                const int lladdr = fields.indexOf("lladdr");
                if (lladdr < 0 || lladdr + 1 >= fields.size()) continue;
                if (!fields.contains("FAILED") && !fields.contains("INCOMPLETE"))
                    addresses.insert(fields[lladdr + 1].toLower(), fields.first());
            }
        } catch (const Failure &) { /* MAC addresses remain useful without IPv4 information. */ }
        for (const QString &mac : observed) {
            QStringList parts;
            const auto hostname = hostnames.value(mac);
            if (!hostname.isEmpty() && hostname != "*") parts << hostname;
            if (addresses.contains(mac)) parts << addresses.value(mac);
            parts << mac;
            clients << parts.join(" · ");
        }
    }
};

int main(int argc, char **argv)
{
    umask(0077);
    std::signal(SIGTERM, onSignal);
    std::signal(SIGINT, onSignal);
    std::signal(SIGHUP, onSignal);
    QCoreApplication app(argc, argv);
    try {
        if (app.arguments().mid(1) == QStringList{"--wifi"}) return runWifi(Settings::load());
        if (argc != 1) throw Failure("Unexpected arguments.");
        Service service;
        auto bus = QDBusConnection::systemBus();
        if (!bus.registerObject(busPath, &service, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals)
                || !bus.registerService(busName))
            throw Failure("Cannot register hotspot service: " + bus.lastError().message());
        return app.exec();
    } catch (const std::exception &e) {
        fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}

#include "main.moc"
