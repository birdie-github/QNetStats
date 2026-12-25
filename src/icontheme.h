#ifndef ICONTHEME_H
#define ICONTHEME_H

#include <QIcon>
#include <QString>
#include <QStringList>

struct IconThemeSet {
    QIcon disconnected;
    QIcon idle;
    QIcon upload;
    QIcon download;
    QIcon duplex;
};

namespace IconTheme {
/// Scans built-in and external theme directories, validates all 5 icons per theme,
/// and returns valid theme names sorted by name.
QStringList availableThemes();

/// Loads and validates a single theme (SVG preferred over PNG) without scanning all themes.
/// Falls back to fallback (or Classic) if the requested theme is missing or invalid.
IconThemeSet loadTheme(const QString &name, const QString &fallback = QString());
}

#endif
