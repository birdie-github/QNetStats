#include "platform.h"
#include "projectinfo.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTextStream>

#include <net/if.h>
#include <linux/ethtool.h>
#include <linux/sockios.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#include <cstdlib>
#include <cstring>

namespace {
class ScopedFd {
public:
    explicit ScopedFd(int fd) : mFd(fd) {}
    ~ScopedFd() {
        if (mFd >= 0)
            ::close(mFd);
    }
    ScopedFd(const ScopedFd &) = delete;
    ScopedFd &operator=(const ScopedFd &) = delete;

    int get() const { return mFd; }
    bool isValid() const { return mFd >= 0; }

private:
    int mFd;
};

bool readSysfsUInt(int dirFd, const char *relPath, unsigned long long &value) {
    const ScopedFd fd(::openat(dirFd, relPath, O_RDONLY | O_CLOEXEC));
    if (!fd.isValid())
        return false;
    char buf[32];
    ssize_t n = 0;
    do {
        n = ::read(fd.get(), buf, sizeof(buf) - 1);
    } while (n < 0 && errno == EINTR);
    if (n <= 0)
        return false;
    buf[n] = '\0';
    if (buf[0] < '0' || buf[0] > '9')
        return false;
    char *end = nullptr;
    errno = 0;
    const unsigned long long parsed = std::strtoull(buf, &end, 10);
    if (end == buf || errno == ERANGE)
        return false;
    value = parsed;
    return true;
}

QString linuxAutostartPath() {
    const QString configDir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    return configDir + QStringLiteral("/autostart/") + QString::fromUtf8(ProjectInfo::Id) + QStringLiteral(".desktop");
}

QString desktopExecEscape(const QString &path) {
    QString escaped = path;
    escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    escaped.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    escaped.replace(QLatin1Char('$'), QStringLiteral("\\$"));
    escaped.replace(QLatin1Char('`'), QStringLiteral("\\`"));
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

QString linuxExecTarget() {
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    if (!appImage.isEmpty() && QFileInfo::exists(appImage))
        return appImage;
    return QCoreApplication::applicationFilePath();
}
}

namespace Platform {
InterfaceSample readInterfaceSample(const QString &interfaceName) {
    InterfaceSample sample;
    const QByteArray sysDevPath = QByteArrayLiteral("/sys/class/net/") + interfaceName.toLocal8Bit();
    const ScopedFd dirFd(::open(sysDevPath.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    sample.exists = dirFd.isValid();
    if (!sample.exists)
        return sample;
    unsigned long long identity = 0;
    if (!readSysfsUInt(dirFd.get(), "ifindex", identity) || identity == 0)
        return sample;
    unsigned long long carrier = 0;
    sample.carrier = readSysfsUInt(dirFd.get(), "carrier", carrier) && carrier == 1;
    if (sample.carrier) {
        sample.countersAvailable = readSysfsUInt(dirFd.get(), "statistics/rx_bytes", sample.bytesRx) &&
            readSysfsUInt(dirFd.get(), "statistics/tx_bytes", sample.bytesTx) &&
            readSysfsUInt(dirFd.get(), "statistics/rx_packets", sample.packetsRx) &&
            readSysfsUInt(dirFd.get(), "statistics/tx_packets", sample.packetsTx);
    }
    // sysfs counters are separate reads. Preserve the replacement guard around
    // both link state and counters, including unsuccessful counter reads.
    unsigned long long recheck = 0;
    if (!readSysfsUInt(dirFd.get(), "ifindex", recheck) || recheck != identity)
        return sample;
    sample.identity = identity;
    return sample;
}

bool interfaceIsIgnored(const QString &interfaceName) {
    // Old saved dummyN entries must not return as unavailable interfaces.
    const QByteArray encoded = interfaceName.toLocal8Bit();
    const QByteArray sysDevPath = QByteArrayLiteral("/sys/class/net/") + encoded;
    if (::access(sysDevPath.constData(), F_OK) != 0) {
        static const QRegularExpression dummyName(QStringLiteral("^dummy[0-9]+$"));
        return dummyName.match(interfaceName).hasMatch();
    }
    // Query the driver, so renamed dummy devices are excluded too and VPN,
    // bridge and other virtual interfaces remain eligible for monitoring.
    if (encoded.isEmpty() || encoded.size() >= IFNAMSIZ)
        return false;
    const ScopedFd fd(::socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0));
    if (!fd.isValid())
        return false;
    struct ifreq request{};
    std::memcpy(request.ifr_name, encoded.constData(), encoded.size());
    struct ethtool_drvinfo info{};
    info.cmd = ETHTOOL_GDRVINFO;
    request.ifr_data = reinterpret_cast<char *>(&info);
    return ::ioctl(fd.get(), SIOCETHTOOL, &request) == 0 &&
        std::strncmp(info.driver, "dummy", sizeof(info.driver)) == 0;
}

QString interfaceDisplayName(const QString &interfaceName) {
    return interfaceName;
}

bool isAutoStartEnabled() {
    const QString path = linuxAutostartPath();
    QFile file(path);
    if (!file.exists() || !file.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;
    const QString content = QString::fromUtf8(file.readAll());
    for (const QString &line : content.split(QLatin1Char('\n'))) {
        const QString trimmed = line.trimmed();
        if (trimmed.compare(QStringLiteral("Hidden=true"), Qt::CaseInsensitive) == 0)
            return false;
        if (trimmed.compare(QStringLiteral("X-GNOME-Autostart-enabled=false"), Qt::CaseInsensitive) == 0)
            return false;
    }
    return true;
}

bool setAutoStartEnabled(bool enabled, QString *error) {
    const QString path = linuxAutostartPath();
    if (!enabled) {
        if (!QFileInfo::exists(path) || QFile::remove(path))
            return true;
        if (error)
            *error = QCoreApplication::translate("Preferences", "Could not remove autostart entry '%1'.").arg(path);
        return false;
    }
    if (!QDir().mkpath(QFileInfo(path).path())) {
        if (error)
            *error = QCoreApplication::translate("Preferences", "Could not create directory '%1'.").arg(QFileInfo(path).path());
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    QTextStream out(&file);
    out << "[Desktop Entry]\n"
        << "Type=Application\n"
        << "Name=" << ProjectInfo::Name << "\n"
        << "Comment=Simple network interface & statistics viewer\n"
        << "Exec=" << desktopExecEscape(linuxExecTarget()) << "\n"
        << "Icon=" << ProjectInfo::Id << "\n"
        << "Terminal=false\n"
        << "X-GNOME-Autostart-enabled=true\n";
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}
}
