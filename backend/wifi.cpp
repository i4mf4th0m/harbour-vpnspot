#include "vpnspot.h"

#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>
#include <QThread>
#include <cstdio>
#include <cerrno>
#include <functional>
#include <net/if.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

QString command(const QString &program, const QStringList &args, int timeout)
{
    QProcess process;
    process.start(program, args);
    if (!process.waitForStarted(timeout)) throw Failure("Cannot start " + program);
    if (!process.waitForFinished(timeout)) {
        process.kill();
        process.waitForFinished();
        throw Failure(program + " timed out.");
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        throw Failure(program + ": " + QString::fromLocal8Bit(process.readAllStandardError()).trimmed());
    return QString::fromLocal8Bit(process.readAllStandardOutput()).trimmed();
}

namespace {
const QString ap = "vpnspot0", sta = "wlan0", table = "2743";

QString readFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) throw Failure("Cannot read " + path);
    return QString::fromLatin1(file.readAll()).trimmed();
}

void setForwarding(const QString &iface, char value)
{
    QFile file("/proc/sys/net/ipv4/conf/" + iface + "/forwarding");
    if (!file.open(QIODevice::WriteOnly) || file.write(&value, 1) != 1 || !file.flush())
        throw Failure("Cannot set forwarding on " + iface);
}

QString capture(const QString &text, const QString &pattern, const QString &error)
{
    auto match = QRegularExpression(pattern, QRegularExpression::MultilineOption).match(text);
    if (!match.hasMatch()) throw Failure(error);
    return match.captured(1);
}

void checkStop()
{
    if (stopRequested()) throw Failure("Stop requested.");
}

void pause(int milliseconds)
{
    for (int i = 0; i < milliseconds; i += 100) {
        checkStop();
        QThread::msleep(100);
    }
}

class ReplyTimeout : public Failure {
public:
    ReplyTimeout() : Failure("System supplicant did not reply.") {}
};

// Use a new local address after a timeout so a late reply cannot be mistaken
// for the response to the next command. Events use a separate attached socket.
class Supplicant {
    QTemporaryDir directory{"/run/vpnspot-XXXXXX"};
    int fd = -1;
    unsigned serial = 0;
    QByteArray path;
public:
    ~Supplicant() { if (fd >= 0) ::close(fd); }
    void open()
    {
        if (!directory.isValid()) throw Failure("Cannot create supplicant socket directory.");
        if (fd >= 0) { ::close(fd); ::unlink(path.constData()); }
        fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
        sockaddr_un local{};
        local.sun_family = AF_UNIX;
        path = QFile::encodeName(directory.path() + "/" + QString::number(++serial));
        qstrncpy(local.sun_path, path.constData(), sizeof local.sun_path);
        timeval timeout{2, 0};
        if (fd < 0 || setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout) < 0
                || bind(fd, reinterpret_cast<sockaddr *>(&local), sizeof local) < 0)
            throw Failure("Cannot open local supplicant control socket.");
    }
    QByteArray request(const QByteArray &message)
    {
        sockaddr_un remote{};
        remote.sun_family = AF_UNIX;
        qstrncpy(remote.sun_path, "/var/run/wpa_supplicant/vpnspot0", sizeof remote.sun_path);
        if (sendto(fd, message.constData(), message.size(), 0,
                   reinterpret_cast<sockaddr *>(&remote), sizeof remote) != message.size())
            throw Failure("System supplicant control socket unavailable.");
        char reply[8192];
        const ssize_t size = recv(fd, reply, sizeof reply, 0);
        if (size < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            open();
            throw ReplyTimeout();
        }
        if (size <= 0) throw Failure("Cannot read supplicant response.");
        return QByteArray(reply, int(size)).trimmed();
    }
    QByteArray nextEvent()
    {
        char buffer[8192];
        const auto n = recv(fd, buffer, sizeof buffer, MSG_DONTWAIT);
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return {};
        if (n <= 0) throw Failure("Cannot read AP events.");
        return QByteArray(buffer, int(n)).trimmed();
    }
    void requireOk(const QByteArray &message)
    {
        if (request(message) != "OK") throw Failure("Supplicant rejected " + message.split(' ').first());
    }
};

struct Cmd {
    QString program;
    QStringList args;
    void run() const { command(program, args); }
};

class Wifi {
public:
    explicit Wifi(const Settings &settings) : cfg(settings), vpn(selectedTunnel(cfg)) {}
    void start();
    void monitor();
    bool cleanup();
private:
    Settings cfg;
    Tunnel vpn;
    Supplicant wpa, events;
    bool attached = false;
    QProcess dhcp;
    unsigned index = 0;
    QByteArray network;
    QList<Cmd> guards, sharing;
    bool changedForwarding = false;
    bool ownsAp() const { return index && if_nametoindex("vpnspot0") == index; }
    void routePreflight();
    void activateAp(const QString &frequency);
    bool ready();
    void readEvents();
    void configureSharing();
    void rule(QList<Cmd> &undo, const QString &tool, const QStringList &prefix,
              const QString &add, const QString &del, const QStringList &rest);
};

void Wifi::rule(QList<Cmd> &undo, const QString &tool, const QStringList &prefix,
                const QString &add, const QString &del, const QStringList &rest)
{
    checkStop();
    command(tool, prefix + QStringList{add} + rest);
    undo.prepend(Cmd{tool, prefix + QStringList{del} + rest});
}

void Wifi::routePreflight()
{
    if (vpn.device == ap || vpn.device == sta) throw Failure("Unexpected VPN interface.");
    const auto routes = command("ip", {"-4","route","show","table","all"});
    const auto rules = command("ip", {"-4","rule","show"});
    if (QRegularExpression("(^|\\n)1:|\\blookup 2743\\b").match(rules).hasMatch()
            || QRegularExpression("\\btable 2743\\b").match(routes).hasMatch())
        throw Failure("Routing table 2743 or policy priority 1 is already occupied.");
    const auto pool = QHostAddress::parseSubnet(cfg.subnet);
    for (const QString &line : routes.split('\n')) {
        for (const QString &token : line.simplified().split(' ').mid(0, 2)) {
            const auto route = QHostAddress::parseSubnet(token);
            if (route.first.protocol() != QAbstractSocket::IPv4Protocol) continue;
            if (route.second > 1 && (pool.first.isInSubnet(route) || route.first.isInSubnet(pool)))
                throw Failure("AP subnet overlaps route: " + line);
            break;
        }
    }
}

QString nextMac()
{
    const QString initial = readFile("/sys/class/net/" + ap + "/address");
    if (!QRegularExpression("^([0-9a-f]{2}:){5}[0-9a-f]{2}$").match(initial).hasMatch())
        throw Failure("Cannot read initial AP MAC.");
    const int last = initial.right(2).toInt(nullptr, 16);
    QSet<QString> occupied;
    for (const QString &name : QDir("/sys/class/net").entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        occupied.insert(readFile("/sys/class/net/" + name + "/address").toLower());
    for (int offset = 1; offset <= 255; ++offset) {
        const auto candidate = initial.left(15) + QString("%1").arg((last + offset) % 256, 2, 16, QChar('0'));
        if (!occupied.contains(candidate)) return candidate;
    }
    throw Failure("No free AP MAC address.");
}

bool Wifi::ready()
{
    const auto status = wpa.request("STATUS").split('\n');
    return status.contains("mode=AP") && status.contains("wpa_state=COMPLETED")
            && status.contains("id=" + network);
}

void Wifi::readEvents()
{
    if (!attached) return;
    static const QRegularExpression station("^<\\d+>AP-STA-(CONNECTED|DISCONNECTED) ([0-9a-fA-F:]{17})(?:\\s|$)");
    for (QByteArray event = events.nextEvent(); !event.isEmpty(); event = events.nextEvent()) {
        const auto match = station.match(QString::fromLatin1(event));
        if (match.hasMatch()) {
            printf("VPNSPOT_STA %s %s\n", qPrintable(match.captured(1)), qPrintable(match.captured(2).toLower()));
        } else if (event.endsWith(">AP-ENABLED")) {
            puts("Supplicant reported AP-ENABLED.");
        }
    }
    fflush(stdout);
}

void Wifi::activateAp(const QString &frequency)
{
    wpa.open();
    for (int attempt = 0; ; ++attempt) {
        try { if (wpa.request("PING") == "PONG") break; }
        catch (const Failure &) { /* The system creates the control socket asynchronously. */ }
        if (attempt == 10) throw Failure("System supplicant did not claim " + ap);
        pause(1000);
    }
    const auto id = wpa.request("ADD_NETWORK");
    if (!QRegularExpression("^[0-9]+$").match(QString::fromLatin1(id)).hasMatch())
        throw Failure("Cannot create AP profile.");
    network = id;
    auto set = [&](const QByteArray &field, const QByteArray &value) {
        checkStop();
        wpa.requireOk("SET_NETWORK " + network + " " + field + " " + value);
    };
    set("mode","2");
    set("frequency",frequency.toLatin1());
    set("key_mgmt","WPA-PSK");
    set("proto","RSN");
    set("pairwise","CCMP");
    set("group","CCMP");
    set("ieee80211w","0");
    set("ssid",cfg.ssid.toUtf8().toHex());
    set("psk",cfg.psk.toLatin1());
    try {
        events.open();
        attached = events.request("ATTACH") == "OK";
    } catch (const Failure &) { attached = false; }
    if (!attached) fprintf(stderr, "Station events unavailable; using iw station dump.\n");
    wpa.requireOk("SELECT_NETWORK " + network);
    for (int attempt = 0; !ready(); ++attempt) {
        if (attempt == 15) throw Failure("AP profile did not become ready.");
        pause(1000);
    }
    readEvents();
    fprintf(stderr, "AP profile selected and completed at %s MHz.\n", qPrintable(frequency));
}

void Wifi::start()
{
    routePreflight();
    const auto frequency = capture(command("iw", {"dev",sta,"link"}),
            "^\\s*freq:\\s*(\\d+)(?:\\.0+)?\\s*$", "Connect wlan0 to Wi-Fi first.");
    const auto phy = capture(command("iw", {"dev",sta,"info"}), "^\\s*wiphy (\\d+)\\s*$",
                             "Cannot identify STA radio.");
    if (if_nametoindex("vpnspot0")) throw Failure("vpnspot0 already exists; leaving it untouched.");
    checkStop();
    command("iw", {"phy","phy"+phy,"interface","add",ap,"type","__ap"});
    index = if_nametoindex("vpnspot0");
    if (!index) throw Failure("AP disappeared after creation.");
    for (const QString &tool : QStringList{"iptables","ip6tables"})
        for (const QString &chain : QStringList{"INPUT","FORWARD"})
            rule(guards, tool, {}, "-I", "-D", {chain,"-i",ap,"-j","DROP"});
    const auto mac = nextMac();
    command("ip", {"link","set",ap,"down"});
    command("ip", {"link","set",ap,"address",mac});
    command("ip", {"link","set",ap,"up"});
    activateAp(frequency);
    configureSharing();
}

void Wifi::configureSharing()
{
    if (!(selectedTunnel(cfg) == vpn)) throw Failure("VPN changed during AP setup.");
    const QString prefix = cfg.subnet.section('.', 0, 2);
    const QString gateway = prefix + ".1";
    command("ip", {"-4","addr","add",gateway+"/24","dev",ap});
    rule(sharing,"ip",{"-4","route"},"add","del",{"unreachable","default","metric","32760","table",table});
    rule(sharing,"ip",{"-4","route"},"add","del",{"default","dev",vpn.device,"metric","10","table",table});
    rule(sharing,"ip",{"-4","rule"},"add","del",{"priority","1","iif",ap,"lookup",table});
    rule(sharing,"iptables",{"-t","nat"},"-I","-D",{"POSTROUTING","-s",cfg.subnet,"-o",vpn.device,"-j","MASQUERADE"});
    rule(sharing,"iptables",{},"-I","-D",{"INPUT","-i",ap,"-p","udp","--sport","68","--dport","67","-j","ACCEPT"});
    rule(sharing,"iptables",{},"-I","-D",{"FORWARD","-i",vpn.device,"-o",ap,"-d",cfg.subnet,
         "-m","conntrack","--ctstate","ESTABLISHED,RELATED","-j","ACCEPT"});
    rule(sharing,"iptables",{},"-I","-D",{"FORWARD","-i",ap,"-s",cfg.subnet,"-o",vpn.device,"-j","ACCEPT"});
    setForwarding(ap, '1');
    if (readFile("/proc/sys/net/ipv4/conf/"+vpn.device+"/forwarding") == "0") {
        setForwarding(vpn.device, '1');
        changedForwarding = true;
    }
    dhcp.setProcessChannelMode(QProcess::ForwardedChannels);
    dhcp.start("dnsmasq", {"--keep-in-foreground","--conf-file=/dev/null","--port=0","--log-facility=-","--interface="+ap,
               "--except-interface=lo","--bind-interfaces","--pid-file=","--leasefile-ro",
               "--dhcp-range="+prefix+".100,"+prefix+".200,255.255.255.0,12h",
               "--dhcp-option=3,"+gateway,"--dhcp-option=6,"+vpn.dns});
    if (!dhcp.waitForStarted(5000) || dhcp.waitForFinished(100))
        throw Failure("dnsmasq failed to start.");
    if (!(selectedTunnel(cfg) == vpn)) throw Failure("VPN changed during startup.");
}

void Wifi::monitor()
{
    puts("VPNSPOT_READY");
    fflush(stdout);
    int missed = 0;
    while (!stopRequested()) {
        pause(3000);
        if (!ownsAp()) throw Failure("AP interface lost.");
        if (!command("iw", {"dev",sta,"link"}).startsWith("Connected to ")) throw Failure("STA disconnected.");
        if (dhcp.waitForFinished(1) || dhcp.state() == QProcess::NotRunning) throw Failure("dnsmasq stopped.");
        if (!(selectedTunnel(cfg) == vpn)) throw Failure("VPN disconnected or changed.");
        readEvents();
        try {
            if (!ready()) throw Failure("AP profile lost.");
            missed = 0;
        } catch (const ReplyTimeout &) {
            fprintf(stderr, "AP STATUS reply timed out (%d/3).\n", ++missed);
            if (missed >= 3) throw;
        }
    }
}

bool Wifi::cleanup()
{
    bool clean = true;
    auto attempt = [&](const std::function<void()> &action) {
        try { action(); }
        catch (const Failure &e) { fprintf(stderr, "Cleanup: %s\n", e.what()); clean = false; }
    };
    if (dhcp.state() != QProcess::NotRunning) {
        dhcp.terminate();
        if (!dhcp.waitForFinished(2000)) { dhcp.kill(); dhcp.waitForFinished(); }
    }
    if (ownsAp() && !network.isEmpty()) {
        attempt([&]{ wpa.request("DISABLE_NETWORK " + network); });
        attempt([&]{ wpa.request("REMOVE_NETWORK " + network); });
    }
    // On this driver deleting a managed, down interface can return EINVAL.
    if (ownsAp()) attempt([&]{ command("ip", {"link","set",ap,"down"}); });
    if (ownsAp()) attempt([&]{ command("iw", {"dev",ap,"set","type","__ap"}); });
    if (ownsAp()) attempt([&]{ command("iw", {"dev",ap,"del"}); });
    for (const auto &cmd : sharing) attempt([&]{ cmd.run(); });
    if (changedForwarding && if_nametoindex(vpn.device.toLatin1().constData()) == vpn.index)
        attempt([&]{ setForwarding(vpn.device, '0'); });
    if (ownsAp()) {
        fprintf(stderr, "Cannot remove vpnspot0; keeping AP DROP rules.\n");
        return false;
    }
    for (const auto &cmd : guards) attempt([&]{ cmd.run(); });
    return clean;
}
}

int runWifi(const Settings &settings)
{
    if (settings.psk.isEmpty() || settings.profile.isEmpty()) throw Failure("VPN and password required.");
    Wifi wifi(settings);
    int status = 0;
    try {
        wifi.start();
        wifi.monitor();
    } catch (const Failure &error) {
        if (!stopRequested()) { fprintf(stderr, "%s\n", error.what()); status = 1; }
    }
    return wifi.cleanup() ? status : 1;
}
