#include "platform.h"
#include "projectinfo.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTextStream>

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <net/if.h>
#include <net/route.h>
#include <net/if_media.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <cerrno>
#include <cstddef>
#include <cstring>
#include <vector>

namespace {
bool readMacInterface(unsigned int index, if_msghdr2 &result) {
    int mib[] = {CTL_NET, PF_ROUTE, 0, 0, NET_RT_IFLIST2, static_cast<int>(index)};
    // Address changes can grow the result between the size query and read.
    for (int attempt = 0; attempt < 3; ++attempt) {
        size_t size = 0;
        if (sysctl(mib, 6, nullptr, &size, nullptr, 0) != 0 || size == 0)
            return false;
        std::vector<unsigned char> buffer(size);
        if (sysctl(mib, 6, buffer.data(), &size, nullptr, 0) != 0) {
            if (errno == ENOMEM)
                continue;
            return false;
        }
        if (size > buffer.size())
            return false;
        for (size_t offset = 0; size - offset >= 4;) {
            const unsigned char *message = buffer.data() + offset;
            unsigned short length = 0;
            std::memcpy(&length, message, sizeof(length));
            if (length < 4 || length > size - offset)
                return false;
            if (message[2] == RTM_VERSION && message[3] == RTM_IFINFO2) {
                if (length < sizeof(if_msghdr2))
                    return false;
                // Routing messages need not be aligned for direct struct access.
                if_msghdr2 row{};
                std::memcpy(&row, message, sizeof(row));
                if (row.ifm_index == index) {
                    result = row;
                    return true;
                }
            }
            offset += length;
        }
        return false;
    }
    return false;
}

QString macosLaunchAgentPath() {
    const QString homeDir = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    return homeDir + QStringLiteral("/Library/LaunchAgents/") + QString::fromUtf8(ProjectInfo::Id) + QStringLiteral(".plist");
}
}

namespace Platform {
InterfaceSample readInterfaceSample(const QString &interfaceName) {
    InterfaceSample sample;
    const QByteArray encoded = interfaceName.toLocal8Bit();
    const unsigned int index = if_nametoindex(encoded.constData());
    sample.exists = index != 0;
    if (!sample.exists)
        return sample;
    if_msghdr2 row{};
    if (!readMacInterface(index, row))
        return sample; // Query failure is not evidence of a down or missing link.
    sample.carrier = (row.ifm_flags & IFF_UP) && (row.ifm_flags & IFF_RUNNING);
    // Physical links can retain up/running flags while disconnected. Virtual
    // interfaces without media status retain the flags from the native row.
    if (sample.carrier && !encoded.isEmpty() && encoded.size() < IFNAMSIZ) {
        const int fd = socket(AF_INET, SOCK_DGRAM, 0);
        if (fd >= 0) {
            struct ifmediareq request{};
            std::memcpy(request.ifm_name, encoded.constData(), encoded.size());
            if (ioctl(fd, SIOCGIFMEDIA, &request) == 0 && (request.ifm_status & IFM_AVALID))
                sample.carrier = request.ifm_status & IFM_ACTIVE;
            ::close(fd);
        }
    }
    if (if_nametoindex(encoded.constData()) != index)
        return sample; // Do not commit a snapshot spanning an interface replacement.
    sample.identity = row.ifm_index;
    sample.bytesRx = row.ifm_data.ifi_ibytes;
    sample.bytesTx = row.ifm_data.ifi_obytes;
    sample.packetsRx = row.ifm_data.ifi_ipackets;
    sample.packetsTx = row.ifm_data.ifi_opackets;
    sample.countersAvailable = true;
    return sample;
}

bool interfaceIsIgnored(const QString &interfaceName) {
    Q_UNUSED(interfaceName);
    return false;
}

QString interfaceDisplayName(const QString &interfaceName) {
    return interfaceName;
}

bool isAutoStartEnabled() {
    return QFileInfo::exists(macosLaunchAgentPath());
}

bool setAutoStartEnabled(bool enabled, QString *error) {
    const QString path = macosLaunchAgentPath();
    if (!enabled) {
        if (!QFileInfo::exists(path) || QFile::remove(path))
            return true;
        if (error)
            *error = QCoreApplication::translate("Preferences", "Could not remove LaunchAgent '%1'.").arg(path);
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
    out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        << "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
        << "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
        << "<plist version=\"1.0\">\n"
        << "<dict>\n"
        << "\t<key>Label</key>\n"
        << "\t<string>" << QString::fromUtf8(ProjectInfo::Id).toHtmlEscaped() << "</string>\n"
        << "\t<key>ProgramArguments</key>\n"
        << "\t<array>\n"
        << "\t\t<string>" << QCoreApplication::applicationFilePath().toHtmlEscaped() << "</string>\n"
        << "\t</array>\n"
        << "\t<key>RunAtLoad</key>\n"
        << "\t<true/>\n"
        << "</dict>\n"
        << "</plist>\n";
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}
}
