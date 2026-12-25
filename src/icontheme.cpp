#include "icontheme.h"
#include "projectinfo.h"

#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QSet>
#include <QStandardPaths>
#include <QSvgRenderer>

namespace {
QString embeddedThemesRoot() {
    return QString::fromUtf8(ProjectInfo::EmbeddedThemesPath);
}

QStringList builtInThemes() {
    return QDir(embeddedThemesRoot()).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
}

QStringList externalThemeRoots() {
    QStringList roots;
    const QStringList dataLocations = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    const QString themesSubdir = QString::fromUtf8(ProjectInfo::ExternalThemesSubdir);
    for (const QString &location : dataLocations) {
        const QString candidate = QDir::cleanPath(location + themesSubdir);
        if (!roots.contains(candidate))
            roots.append(candidate);
    }
    return roots;
}

QString findIconFile(const QString &themeDir, const QString &stem) {
    const QString svgPath = themeDir + QLatin1Char('/') + stem + QStringLiteral(".svg");
    if (QFileInfo::exists(svgPath))
        return svgPath;
    const QString pngPath = themeDir + QLatin1Char('/') + stem + QStringLiteral(".png");
    if (QFileInfo::exists(pngPath))
        return pngPath;
    return QString();
}

bool validateAndLoadIcon(const QString &path, QIcon *out, QString *error) {
    if (path.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive)) {
        QSvgRenderer renderer(path);
        if (!renderer.isValid() || renderer.defaultSize().isEmpty()) {
            *error = QStringLiteral("invalid SVG '%1'").arg(path);
            return false;
        }
        const QIcon icon(path);
        if (icon.pixmap(22, 22).isNull()) {
            *error = QStringLiteral("could not render SVG '%1'").arg(path);
            return false;
        }
        *out = icon;
        return true;
    }

    const QImage image(path);
    if (image.isNull()) {
        *error = QStringLiteral("invalid PNG '%1'").arg(path);
        return false;
    }
    *out = QIcon(path);
    return true;
}

bool loadThemeFromDir(const QString &dirPath, IconThemeSet *out, QString *error) {
    IconThemeSet loaded;
    const struct {
        const char *stem;
        QIcon *target;
    } slotsList[] = {
        {"disconnected", &loaded.disconnected},
        {"idle", &loaded.idle},
        {"upload", &loaded.upload},
        {"download", &loaded.download},
        {"duplex", &loaded.duplex},
    };
    for (const auto &slot : slotsList) {
        const QString stem = QString::fromLatin1(slot.stem);
        const QString path = findIconFile(dirPath, stem);
        if (path.isEmpty()) {
            *error = QStringLiteral("missing '%1.svg' or '%1.png'").arg(stem);
            return false;
        }
        if (!validateAndLoadIcon(path, slot.target, error))
            return false;
    }
    *out = loaded;
    return true;
}

bool tryLoadNamedTheme(const QString &name, const QStringList &builtIns, IconThemeSet *out, QString *error) {
    if (name.isEmpty()) {
        *error = QStringLiteral("empty theme name");
        return false;
    }
    if (name == QLatin1String(".") || name == QLatin1String("..")
            || name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\'))) {
        *error = QStringLiteral("invalid theme name");
        return false;
    }
    if (builtIns.contains(name, Qt::CaseSensitive))
        return loadThemeFromDir(embeddedThemesRoot() + QLatin1Char('/') + name, out, error);
    if (builtIns.contains(name, Qt::CaseInsensitive)) {
        *error = QStringLiteral("conflicts with a built-in theme");
        return false;
    }
    for (const QString &root : externalThemeRoots()) {
        const QString dirPath = root + QLatin1Char('/') + name;
        if (QDir(dirPath).exists())
            return loadThemeFromDir(dirPath, out, error);
    }
    *error = QStringLiteral("theme directory not found");
    return false;
}
}

namespace IconTheme {
QStringList availableThemes() {
    const QStringList builtIns = builtInThemes();
    QStringList themes;
    QString error;
    IconThemeSet set;

    for (const QString &name : builtIns) {
        if (loadThemeFromDir(embeddedThemesRoot() + QLatin1Char('/') + name, &set, &error))
            themes.append(name);
        else
            qWarning("%s: built-in theme '%s' is invalid: %s", ProjectInfo::Name, qPrintable(name), qPrintable(error));
    }

    QSet<QString> seenExternal;
    for (const QString &root : externalThemeRoots()) {
        const QStringList entries = QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QString &entry : entries) {
            const QString dirPath = root + QLatin1Char('/') + entry;
            if (builtIns.contains(entry, Qt::CaseInsensitive)) {
                qWarning("%s: ignoring external theme '%s' at '%s' (conflicts with built-in theme)",
                    ProjectInfo::Name, qPrintable(entry), qPrintable(dirPath));
                continue;
            }
            if (seenExternal.contains(entry))
                continue;
            seenExternal.insert(entry);
            if (!loadThemeFromDir(dirPath, &set, &error)) {
                qWarning("%s: ignoring invalid theme '%s' at '%s' (%s)",
                    ProjectInfo::Name, qPrintable(entry), qPrintable(dirPath), qPrintable(error));
                continue;
            }
            themes.append(entry);
        }
    }

    themes.sort();
    return themes;
}

IconThemeSet loadTheme(const QString &name, const QString &fallback) {
    const QStringList builtIns = builtInThemes();
    IconThemeSet set;
    QString error;

    if (tryLoadNamedTheme(name, builtIns, &set, &error))
        return set;

    const QString defaultName = QStringLiteral("Classic");
    const QString effectiveFallback = !fallback.isEmpty() && fallback != name ? fallback : defaultName;
    if (!name.isEmpty()) {
        qWarning("%s: could not load theme '%s' (%s); falling back to '%s'",
            ProjectInfo::Name, qPrintable(name), qPrintable(error), qPrintable(effectiveFallback));
    }

    if (tryLoadNamedTheme(effectiveFallback, builtIns, &set, &error))
        return set;

    if (effectiveFallback != defaultName) {
        qWarning("%s: fallback theme '%s' could not be loaded (%s); falling back to '%s'",
            ProjectInfo::Name, qPrintable(effectiveFallback), qPrintable(error), qPrintable(defaultName));
        if (tryLoadNamedTheme(defaultName, builtIns, &set, &error))
            return set;
    }

    return set;
}
}
