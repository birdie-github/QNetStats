#include "icontheme.h"

#include <QDir>

namespace {
QStringList themeSearchRoots() {
	// External user theme directories can be prepended here to override or extend embedded themes.
	return {QStringLiteral(":/resources/embedded/themes")};
}

QString statusFileName(IconStatus status) {
	switch (status) {
	case IconStatus::Disconnected:
		return QStringLiteral("disconnected.png");
	case IconStatus::Idle:
		return QStringLiteral("idle.png");
	case IconStatus::Upload:
		return QStringLiteral("upload.png");
	case IconStatus::Download:
		return QStringLiteral("download.png");
	case IconStatus::Duplex:
		return QStringLiteral("duplex.png");
	}
	return QStringLiteral("idle.png");
}

QString themeRootPath(const QString &theme) {
	if (theme.isEmpty())
		return QString();
	for (const QString &root : themeSearchRoots()) {
		const QString candidate = root + QLatin1Char('/') + theme;
		if (QDir(candidate).exists())
			return candidate;
	}
	return QString();
}
}

namespace IconTheme {
QStringList availableThemes() {
	QStringList themes;
	for (const QString &root : themeSearchRoots()) {
		const QStringList entries = QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
		for (const QString &entry : entries) {
			if (!themes.contains(entry))
				themes.append(entry);
		}
	}
	themes.sort();
	return themes;
}

QString resolveTheme(const QString &name, const QString &fallback) {
	const QStringList themes = availableThemes();
	if (themes.isEmpty())
		return QString();
	if (!name.isEmpty() && themes.contains(name))
		return name;
	if (!fallback.isEmpty() && themes.contains(fallback))
		return fallback;
	const QString defaultTheme = QStringLiteral("Classic");
	if (themes.contains(defaultTheme))
		return defaultTheme;
	return themes.first();
}

QString iconPath(const QString &theme, IconStatus status) {
	const QString resolved = resolveTheme(theme);
	const QString root = themeRootPath(resolved);
	if (root.isEmpty())
		return QString();
	return root + QLatin1Char('/') + statusFileName(status);
}
}
