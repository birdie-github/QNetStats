#include <winsock2.h>
// MinGW exposes MIB_IF_ROW2 and GetIfEntry2 only with these definitions.
#include <ws2ipdef.h>
#include <iphlpapi.h>
// The Windows COM headers define this common C++ identifier as a macro.
#ifdef interface
#undef interface
#endif

#include "platform.h"
#include "projectinfo.h"

#include <QCoreApplication>
#include <QDir>
#include <QNetworkInterface>
#include <QSettings>
#include <QUuid>
#include <algorithm>

namespace {
bool readWindowsInterface(const QString &name, MIB_IF_ROW2 &row) {
    row = {};
    // Qt can return a Windows interface name or fall back to the adapter
    // GUID. Resolve both to a LUID, avoiding mutable aliases.
    if (ConvertInterfaceNameToLuidW(reinterpret_cast<const wchar_t *>(name.utf16()),
            &row.InterfaceLuid) != NO_ERROR) {
        const QUuid uuid(name);
        if (uuid.isNull())
            return false;
        GUID guid{};
        guid.Data1 = uuid.data1;
        guid.Data2 = uuid.data2;
        guid.Data3 = uuid.data3;
        std::copy_n(uuid.data4, 8, guid.Data4);
        if (ConvertInterfaceGuidToLuid(&guid, &row.InterfaceLuid) != NO_ERROR)
            return false;
    }
    return GetIfEntry2(&row) == NO_ERROR;
}
}

namespace Platform {
InterfaceSample readInterfaceSample(const QString &interfaceName) {
    InterfaceSample sample;
    MIB_IF_ROW2 row{};
    if (!readWindowsInterface(interfaceName, row))
        return sample;
    // One native row supplies existence, identity, link state and all counters.
    sample.exists = true;
    // Reuse the alias in this row instead of querying Qt from each tooltip
    // update and every animated compact-chart label update.
    sample.displayName = QString::fromWCharArray(row.Alias);
    sample.identity = row.InterfaceLuid.Value;
    sample.carrier = row.OperStatus == IfOperStatusUp;
    sample.bytesRx = row.InOctets;
    sample.bytesTx = row.OutOctets;
    sample.packetsRx = row.InUcastPkts + row.InNUcastPkts;
    sample.packetsTx = row.OutUcastPkts + row.OutNUcastPkts;
    sample.countersAvailable = true;
    return sample;
}

bool interfaceIsIgnored(const QString &interfaceName) {
    Q_UNUSED(interfaceName);
    return false;
}

QString interfaceDisplayName(const QString &interfaceName) {
    const auto iface = QNetworkInterface::interfaceFromName(interfaceName);
    const QString friendlyName = iface.humanReadableName();
    if (!friendlyName.isEmpty())
        return friendlyName;
    return interfaceName;
}

bool isAutoStartEnabled() {
    QSettings runKey(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
        QSettings::NativeFormat);
    return runKey.contains(QString::fromUtf8(ProjectInfo::Name));
}

bool setAutoStartEnabled(bool enabled, QString *error) {
    QSettings runKey(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
        QSettings::NativeFormat);
    if (enabled)
        runKey.setValue(QString::fromUtf8(ProjectInfo::Name),
            QStringLiteral("\"%1\"").arg(QDir::toNativeSeparators(QCoreApplication::applicationFilePath())));
    else
        runKey.remove(QString::fromUtf8(ProjectInfo::Name));
    runKey.sync();
    if (runKey.status() != QSettings::NoError) {
        if (error)
            *error = QCoreApplication::translate("Preferences", "Could not update Windows startup registry key.");
        return false;
    }
    return true;
}
}
