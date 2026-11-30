#ifndef ICONTHEME_H
#define ICONTHEME_H

#include <QString>
#include <QStringList>

enum class IconStatus {
	Disconnected,
	Idle,
	Upload,
	Download,
	Duplex
};

namespace IconTheme {
/// Returns sorted theme names discovered from the configured theme roots.
QStringList availableThemes();

/// Resolves name to an available theme, falling back to fallback, Classic, or the first available theme.
QString resolveTheme(const QString &name, const QString &fallback = QString());

/// Returns the resource or file path for the given theme and status icon.
QString iconPath(const QString &theme, IconStatus status);
}

#endif
