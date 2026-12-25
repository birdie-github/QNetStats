#ifndef QNETSTATS_H
#define QNETSTATS_H

#include "configure.h"
#include "preferences.h"
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSystemTrayIcon>
#include <functional>

class QNetStatsView;
class QDialog;
class QListWidget;
class QPushButton;
class QMenu;
class QAction;
class QTimer;

class QNetStats : public QObject {
Q_OBJECT
public:
    explicit QNetStats(QObject *parent = nullptr);
    ~QNetStats() override;

    static QString interfaceDisplayName(const QString &name);
    static bool interfaceIsIgnored(const QString &name);
    static QString defaultThemeForInterface(const QString &name);

    static void readInterfaceConfig(const QString &ifName, ViewOptions *opts);

    void checkTrayIconsAvailable();
    TrayIconOrder trayIconOrder() const { return mTrayIconOrder; }
    void populateCommonMenu(QMenu *menu, std::function<QString()> selectedInterface = {});
    void showInterfaceNotification(const QNetStatsView *source, const QString &message,
        QSystemTrayIcon::MessageIcon icon, int milliseconds);

public slots:

    void showConfigure(const QString &interfaceName = QString());
    void showPreferences();
    void showAbout();

    /// Configure dialog Apply button
    void configApply();

    /// Preferences dialog Apply/OK
    void preferencesApply();

private:
    struct TrayIconSlot {
        QPointer<QNetStatsView> view;
        bool isText = false;
        bool operator==(const TrayIconSlot &other) const;
    };

    typedef QHash<QString, QNetStatsView *> TrayIconMap;
    QSystemTrayIcon *mBackupTrayIcon = nullptr;
    QMenu *mBackupContextMenu = nullptr;
    QMenu *mBackupStatisticsMenu = nullptr;
    TrayIconMap mViews;
    Configure *mConfigure = nullptr;
    Preferences *mPreferences = nullptr;
    QDialog *mFallbackWindow = nullptr;
    QListWidget *mFallbackInterfaces = nullptr;
    QPushButton *mFallbackStatistics = nullptr;
    QAction *mDonationAction = nullptr;
    QPointer<QDialog> mAboutDialog;
    TrayIconOrder mTrayIconOrder = TrayIconOrder::Automatic;
    int mTrayReorderDelayMs = GlobalPreferences::DefaultTrayReorderDelayMs;
    QTimer *mReorderTimer = nullptr;
    QList<TrayIconSlot> mLastOrderedIcons;
    QList<TrayIconSlot> mPendingShowIcons;

    void setup();

    void addInterfaceHistoryMenu(QMenu *menu);
    void setupBackupTrayIcon();
    void setupFallbackWindow();
    void updateFallbackWindow();
    void showSelectedStatistics();
    void syncTrayIconOrder(bool force = false);
    void stepTrayReorder();

    void saveConfig(const OptionsMap &options);
};

#endif
