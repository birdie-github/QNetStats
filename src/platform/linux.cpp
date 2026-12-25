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
#include <unistd.h>
#include <cstdio>
#include <cstring>
#include <fstream>

namespace {
quint64 readInterfaceIdentity(const QString &sysDevPath) {
	unsigned int index{};
	std::ifstream file((sysDevPath + QStringLiteral("ifindex")).toLatin1());
	if (!(file >> index))
		return 0;
	return index;
}

bool readInterfaceNumValue(const QString &sysDevPath, const char *name, unsigned long long &value) {
	std::ifstream file((sysDevPath + QStringLiteral("statistics/") + QLatin1String(name)).toLatin1());
	return bool(file >> value);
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
	const QString sysDevPath = QStringLiteral("/sys/class/net/") + interfaceName + QLatin1Char('/');
	sample.exists = QFileInfo(sysDevPath).isDir();
	if (!sample.exists)
		return sample;
	const quint64 identity = readInterfaceIdentity(sysDevPath);
	if (identity == 0)
		return sample;
	FILE *file = std::fopen((sysDevPath + QStringLiteral("carrier")).toLatin1(), "r");
	if (file) {
		sample.carrier = std::fgetc(file) == '1';
		std::fclose(file);
	}
	if (sample.carrier) {
		sample.countersAvailable = readInterfaceNumValue(sysDevPath, "rx_bytes", sample.bytesRx) &&
			readInterfaceNumValue(sysDevPath, "tx_bytes", sample.bytesTx) &&
			readInterfaceNumValue(sysDevPath, "rx_packets", sample.packetsRx) &&
			readInterfaceNumValue(sysDevPath, "tx_packets", sample.packetsTx);
	}
	// sysfs counters are separate reads. Preserve the replacement guard around
	// both link state and counters, including unsuccessful counter reads.
	if (readInterfaceIdentity(sysDevPath) != identity)
		return sample;
	sample.identity = identity;
	return sample;
}

bool interfaceIsIgnored(const QString &interfaceName) {
	// Old saved dummyN entries must not return as unavailable interfaces.
	if (!QFileInfo::exists(QStringLiteral("/sys/class/net/") + interfaceName)) {
		static const QRegularExpression dummyName(QStringLiteral("^dummy[0-9]+$"));
		return dummyName.match(interfaceName).hasMatch();
	}
	// Query the driver, so renamed dummy devices are excluded too and VPN,
	// bridge and other virtual interfaces remain eligible for monitoring.
	const QByteArray encoded = interfaceName.toLocal8Bit();
	if (encoded.isEmpty() || encoded.size() >= IFNAMSIZ)
		return false;
	const int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
	if (fd < 0)
		return false;
	struct ifreq request{};
	std::memcpy(request.ifr_name, encoded.constData(), encoded.size());
	struct ethtool_drvinfo info{};
	info.cmd = ETHTOOL_GDRVINFO;
	request.ifr_data = reinterpret_cast<char *>(&info);
	const bool ignored = ioctl(fd, SIOCETHTOOL, &request) == 0 &&
		std::strncmp(info.driver, "dummy", sizeof(info.driver)) == 0;
	::close(fd);
	return ignored;
}

bool isWirelessInterface(const QString &interfaceName) {
	return interfaceName.startsWith(QLatin1String("wlan"));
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
