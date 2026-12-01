#ifndef QNETSTATS_H
#define QNETSTATS_H

#include "configure.h"
#include <QHash>
#include <QPointer>
#include <QSystemTrayIcon>

class QNetStatsView;
class QListWidget;
class QPushButton;
class QMenu;
class QAction;
class Preferences;

class QNetStats : public QDialog {
Q_OBJECT
public:
	QNetStats();
	~QNetStats() override;

	static QString interfaceDisplayName(const QString &name);
	static bool interfaceIsIgnored(const QString &name);
	static QString defaultThemeForInterface(const QString &name);

	static void readInterfaceConfig(const QString &ifName, ViewOptions *opts);

	void checkTrayIconsAvailable();
	void addInterfaceHistoryMenu(QMenu *menu);
	void showInterfaceNotification(const QString &message,
		QSystemTrayIcon::MessageIcon icon, int milliseconds);

public slots:

	void showConfigure();
	void showPreferences();
	void showAbout();

	/// Configure dialog Apply button
	void configApply();

	/// Preferences dialog Apply/OK
	void preferencesApply();

private:
	typedef QHash<QString, QNetStatsView *> TrayIconMap;
	QSystemTrayIcon *mBackupTrayIcon;
	QMenu *mBackupStatisticsMenu;
	TrayIconMap mViews;
	Configure *mConfigure;
	Preferences *mPreferences = nullptr;
	QDialog *mFallbackWindow;
	QListWidget *mFallbackInterfaces;
	QPushButton *mFallbackStatistics;
	QAction *mDonationAction = nullptr;
	QPointer<QDialog> mAboutDialog;

	void setup();

	void setupBackupTrayIcon();
	void setupFallbackWindow();
	void updateFallbackWindow();
	void showSelectedStatistics();

	void saveConfig(const OptionsMap &options);
};

#endif
