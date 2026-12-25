#ifndef PLATFORM_H
#define PLATFORM_H

#include <QString>
#include <QtGlobal>

namespace Platform {
struct InterfaceSample {
	bool exists = false;
	bool carrier = false;
	bool countersAvailable = false;
	quint64 identity = 0;
	unsigned long long bytesRx = 0;
	unsigned long long bytesTx = 0;
	unsigned long long packetsRx = 0;
	unsigned long long packetsTx = 0;
	QString displayName;
};

InterfaceSample readInterfaceSample(const QString &interfaceName);
bool interfaceIsIgnored(const QString &interfaceName);
bool isWirelessInterface(const QString &interfaceName);
QString interfaceDisplayName(const QString &interfaceName);

bool isAutoStartEnabled();
bool setAutoStartEnabled(bool enabled, QString *error = nullptr);
}

#endif
