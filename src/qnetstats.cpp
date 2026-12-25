#include "qnetstats.h"
#include "qnetstatsview.h"
#include "aboutdialog.h"
#include "configure.h"
#include "platform/platform.h"
#include "preferences.h"
#include "projectinfo.h"

#include <QApplication>
#include <QAction>
#include <QDesktopServices>
#include <QMenu>
#include <QUrl>
#include <QNetworkInterface>
#include <QSettings>
#include <QMessageBox>
#include <QListWidget>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QTimer>
#include <QFontDatabase>
#include <QColor>
#include <QSet>
#include <algorithm>
#include <utility>

namespace {
ViewOptions defaultInterfaceOptions(const QString &name) {
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setBold(true);
    ViewOptions defaults;
    defaults.mUpdateInterval = ViewOptions::DefaultUpdateInterval;
    defaults.mMonitoring = true;
    defaults.mNotifications = true;
    defaults.mFlashOnDisconnect = false;
    defaults.mDisplayTrayIcon = true;
    defaults.mDisplayTextStatistics = false;
    defaults.mTextDigit = 0;
    defaults.mTextDigitPosition = 0;
    defaults.mTextShowDigit = true;
    defaults.mTextShadow = false;
    defaults.mTextUseBits = false;
    defaults.mTextDigitColor = "#ffd700";
    defaults.mTextUploadColor = "#FF0000";
    defaults.mTextDownloadColor = "#00FF00";
    defaults.mTextBackgroundColor = "#202020";
    defaults.mTextTransparentBackground = false;
    defaults.mTextFont = font;
    defaults.mTheme = QNetStats::defaultThemeForInterface(name);
    defaults.mChartUplColor = "#FF0000";
    defaults.mChartDldColor = "#00FF00";
    defaults.mChartBgColor = "#000000";
    defaults.mChartTransparentBackground = false;
    return defaults;
}

template<typename T>
void saveOverride(QSettings &settings, const char *key, const T &value, const T &defaultValue) {
    if (value == defaultValue)
        settings.remove(key);
    else
        settings.setValue(key, QVariant::fromValue(value));
}

void saveColorOverride(QSettings &settings, const char *key,
        const QString &value, const QString &defaultValue) {
    if (QColor(value) == QColor(defaultValue))
        settings.remove(key);
    else
        settings.setValue(key, value);
}
}

QNetStats::QNetStats(QObject *parent) : QObject(parent) {
    const GlobalPreferences prefs = GlobalPreferences::load();
    mTrayIconOrder = prefs.mTrayIconOrder;
    mTrayReorderDelayMs = prefs.mTrayReorderDelayMs;
    // read the current views from config file
    QSettings settings;
    QStringList views = settings.value("CurrentViews", QStringList()).toStringList();

    const QStringList savedViews = views;
    views.erase(std::remove_if(views.begin(), views.end(), &QNetStats::interfaceIsIgnored), views.end());
    if (views != savedViews)
        settings.setValue("CurrentViews", views);
    views.removeDuplicates();
    views.sort();
    QSet<int> digits;
    for (const QString &name : views) {
        ViewOptions opts;
        readInterfaceConfig(name, &opts);
        if (!opts.mDisplayTextStatistics)
            continue;
        int digit = opts.mTextDigit;
        if (digits.contains(digit)) {
            for (digit = 0; digit < 10 && digits.contains(digit); ++digit) {}
            settings.beginGroup(name);
            if (digit < 10)
                saveOverride(settings, "TextStatisticsDigit", digit, defaultInterfaceOptions(name).mTextDigit);
            else
                saveOverride(settings, "DisplayTextStatistics", false, defaultInterfaceOptions(name).mDisplayTextStatistics);
            settings.endGroup();
        }
        if (digit < 10)
            digits.insert(digit);
    }

    setup();
    if (views.empty()) {    // no views... =/, display the configuration dialog
        mConfigure->show();
    } else {
        // start the views
        for (const QString &name : views) {
            auto *view = new QNetStatsView(this, name);
            mViews[name] = view;
        }
    }
    checkTrayIconsAvailable();
}

QNetStats::~QNetStats() {
    const TrayIconMap views = mViews;
    mViews.clear();
    for (QNetStatsView *view : views)
        delete view;
    if (mBackupTrayIcon)
        mBackupTrayIcon->setContextMenu(nullptr);
    delete mBackupContextMenu;
    delete mAboutDialog;
    delete mPreferences;
    delete mConfigure;
    delete mFallbackWindow;
}

bool QNetStats::TrayIconSlot::operator==(const TrayIconSlot &other) const {
    return view == other.view && isText == other.isText;
}

void QNetStats::populateCommonMenu(QMenu *menu, std::function<QString()> selectedInterface) {
    addInterfaceHistoryMenu(menu);
    menu->addAction(tr("Configure Interfaces"), this, [this, selectedInterface = std::move(selectedInterface)]() {
        showConfigure(selectedInterface ? selectedInterface() : QString());
    });
    menu->addAction(tr("Preferences"), this, &QNetStats::showPreferences);
    menu->addAction(tr("About"), this, &QNetStats::showAbout);
    menu->addAction(tr("Quit"), this, []() { QApplication::quit(); });
}

void QNetStats::addInterfaceHistoryMenu(QMenu *menu) {
    auto *history = menu->addMenu(tr("Interface History"));
    connect(history, &QMenu::aboutToShow, this, [this, history]() {
        history->clear();
        QStringList names = mViews.keys();
        names.sort();
        for (const QString &name : names) {
            auto *view = mViews.value(name);
            QString label = view->displayName();
            label.replace(QLatin1Char('&'), QStringLiteral("&&"));
            history->addAction(label, view, &QNetStatsView::showInterfaceHistory);
        }
    });
}

void QNetStats::checkTrayIconsAvailable() {
    updateFallbackWindow();
    mBackupStatisticsMenu->clear();
    QStringList names = mViews.keys();
    names.sort();
    bool anyVisible = false;
    for (const QString &name : names) {
        auto *view = mViews.value(name);
        mBackupStatisticsMenu->addAction(view->displayName(), view, &QNetStatsView::showStatistics);
        anyVisible |= view->trayIconVisible();
    }
    mBackupStatisticsMenu->setEnabled(!names.isEmpty());
    mBackupTrayIcon->setVisible(!anyVisible);
    syncTrayIconOrder(false);
}

void QNetStats::setup() {
#ifdef QNETSTATS_ENABLE_DONATION_BUTTON
    mDonationAction = new QAction(this);
    connect(mDonationAction, &QAction::triggered, this, []() {
        if (!QDesktopServices::openUrl(QUrl(QStringLiteral("https://ko-fi.com/artemstashkinov"))))
            QMessageBox::warning(nullptr, tr("Open donation page"),
                tr("Could not open the donation page in your web browser."));
    });
#endif
    mConfigure = new Configure(nullptr);
    mPreferences = new Preferences(nullptr);
    connect(mPreferences, &Preferences::applied, this, &QNetStats::preferencesApply);
    mReorderTimer = new QTimer(this);
    mReorderTimer->setSingleShot(true);
    connect(mReorderTimer, &QTimer::timeout, this, &QNetStats::stepTrayReorder);
    setupBackupTrayIcon();
    setupFallbackWindow();

    if (QNetworkInterface::allInterfaces().empty()) {
        QMessageBox msg;
        msg.setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        msg.setIcon(QMessageBox::Icon::Warning);
        msg.setText("Warning:");
        msg.setInformativeText("Could not find any network interfaces!");
        msg.exec();
    }

    connect(mConfigure, &Configure::applied, this, &QNetStats::configApply);
}

void QNetStats::setupBackupTrayIcon() {
    mBackupTrayIcon = new QSystemTrayIcon(
        QIcon(QString::fromUtf8(ProjectInfo::EmbeddedIconsPath) + QStringLiteral("/interface_missing.png")), this);
    mBackupTrayIcon->setToolTip(tr("%1 — Configure Interfaces").arg(QString::fromUtf8(ProjectInfo::Name)));
    mBackupContextMenu = new QMenu;
    mBackupStatisticsMenu = mBackupContextMenu->addMenu(tr("Statistics"));
    populateCommonMenu(mBackupContextMenu);
    mBackupTrayIcon->setContextMenu(mBackupContextMenu);

#ifndef Q_OS_MACOS
    connect(mBackupTrayIcon, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason != QSystemTrayIcon::Trigger)
            return;
        if (mConfigure->isVisible()) {
            mConfigure->hide();
            return;
        }
        mConfigure->show();
    });
#endif
}

void QNetStats::setupFallbackWindow() {
    mFallbackWindow = new QDialog;
    mFallbackWindow->setWindowTitle(QString::fromUtf8(ProjectInfo::Name));
    auto *layout = new QVBoxLayout(mFallbackWindow);
    auto *notice = new QLabel(tr("No system tray is available. Select an interface to view its statistics."), mFallbackWindow);
    notice->setWordWrap(true);
    layout->addWidget(notice);
    mFallbackInterfaces = new QListWidget(mFallbackWindow);
    layout->addWidget(mFallbackInterfaces);

    auto *buttons = new QHBoxLayout;
    mFallbackStatistics = new QPushButton(tr("Statistics"), mFallbackWindow);
    mFallbackStatistics->setEnabled(false);
    mFallbackStatistics->setDefault(true);
    auto *menuButton = new QPushButton(tr("Menu"), mFallbackWindow);
    auto *fallbackMenu = new QMenu(menuButton);
    populateCommonMenu(fallbackMenu, [this]() {
        const auto *item = mFallbackInterfaces->currentItem();
        return item ? item->data(Qt::UserRole).toString() : QString();
    });
    menuButton->setMenu(fallbackMenu);
    buttons->addWidget(mFallbackStatistics);
    buttons->addStretch();
    buttons->addWidget(menuButton);
    layout->addLayout(buttons);

    connect(mFallbackStatistics, &QPushButton::clicked, this, &QNetStats::showSelectedStatistics);
    connect(mFallbackInterfaces, &QListWidget::itemActivated, this, &QNetStats::showSelectedStatistics);
    connect(mFallbackInterfaces, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *item) {
        mFallbackStatistics->setEnabled(item != nullptr);
    });
    connect(mFallbackWindow, &QDialog::rejected, this, []() {
        if (!QSystemTrayIcon::isSystemTrayAvailable())
            QApplication::quit();
    });

    // Qt exposes tray availability as a query, without an availability-change signal.
    auto *timer = new QTimer(this);
    timer->setInterval(1000);
    connect(timer, &QTimer::timeout, this, &QNetStats::updateFallbackWindow);
    timer->start();
}

void QNetStats::updateFallbackWindow() {
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        mFallbackWindow->hide();
        return;
    }

    QStringList names = mViews.keys();
    names.sort();
    QStringList displayed;
    for (int i = 0; i < mFallbackInterfaces->count(); ++i)
        displayed.append(mFallbackInterfaces->item(i)->data(Qt::UserRole).toString());
    if (names != displayed) {
        const auto *selected = mFallbackInterfaces->currentItem();
        const QString selectedName = selected ? selected->data(Qt::UserRole).toString() : QString();
        const QSignalBlocker blocker(mFallbackInterfaces);
        mFallbackInterfaces->clear();
        QListWidgetItem *current = nullptr;
        for (const QString &name : names) {
            auto *item = new QListWidgetItem(interfaceDisplayName(name), mFallbackInterfaces);
            item->setData(Qt::UserRole, name);
            item->setToolTip(name);
            if (name == selectedName)
                current = item;
        }
        if (current)
            mFallbackInterfaces->setCurrentItem(current);
        else if (!names.isEmpty())
            mFallbackInterfaces->setCurrentRow(0);
    }
    mFallbackStatistics->setEnabled(mFallbackInterfaces->currentItem() != nullptr);
    if (!mFallbackWindow->isVisible())
        mFallbackWindow->show();
}

void QNetStats::showSelectedStatistics() {
    const auto *item = mFallbackInterfaces->currentItem();
    if (!item)
        return;
    auto *view = mViews.value(item->data(Qt::UserRole).toString(), nullptr);
    if (view)
        view->showStatistics();
}

void QNetStats::showConfigure(const QString &interfaceName) {
    mConfigure->selectInterface(interfaceName);
    mConfigure->show();
    mConfigure->raise();
    mConfigure->activateWindow();
}

void QNetStats::showPreferences() {
    mPreferences->show();
    mPreferences->raise();
    mPreferences->activateWindow();
}

void QNetStats::preferencesApply() {
    const GlobalPreferences prefs = mPreferences->preferences();
    const bool orderChanged = prefs.mTrayIconOrder != mTrayIconOrder;
    mTrayIconOrder = prefs.mTrayIconOrder;
    mTrayReorderDelayMs = prefs.mTrayReorderDelayMs;
    for (auto *view : mViews)
        view->applyPreferences(prefs);
    if (orderChanged)
        syncTrayIconOrder(true);
}

void QNetStats::syncTrayIconOrder(bool force) {
    if (mTrayIconOrder == TrayIconOrder::Automatic) {
        mReorderTimer->stop();
        mPendingShowIcons.clear();
        mLastOrderedIcons.clear();
        for (auto *view : mViews) {
            if (view->shouldShowActivityIcon() && !view->isTrayIconShown(false))
                view->showRecreatedTrayIcon(false);
            if (view->shouldShowTextIcon() && !view->isTrayIconShown(true))
                view->showRecreatedTrayIcon(true);
        }
        return;
    }

    QStringList names = mViews.keys();
    names.sort();
    QList<TrayIconSlot> desired;
    auto appendSlot = [&desired](QNetStatsView *view, bool isText) {
        if (isText ? view->shouldShowTextIcon() : view->shouldShowActivityIcon())
            desired.append({view, isText});
    };
    if (mTrayIconOrder == TrayIconOrder::InterfacesFirst) {
        for (const QString &name : names)
            appendSlot(mViews.value(name), false);
        for (const QString &name : names)
            appendSlot(mViews.value(name), true);
    } else if (mTrayIconOrder == TrayIconOrder::StatsFirst) {
        for (const QString &name : names)
            appendSlot(mViews.value(name), true);
        for (const QString &name : names)
            appendSlot(mViews.value(name), false);
    } else {
        for (const QString &name : names) {
            QNetStatsView *view = mViews.value(name);
            appendSlot(view, false);
            appendSlot(view, true);
        }
    }

    QList<TrayIconSlot> current;
    for (const TrayIconSlot &slot : mLastOrderedIcons) {
        if (slot.view && desired.contains(slot) && slot.view->isTrayIconShown(slot.isText))
            current.append(slot);
    }

    int keep = 0;
    if (!force) {
        while (keep < current.size() && keep < desired.size() && current[keep] == desired[keep])
            ++keep;
    }

    if (keep == desired.size() && current.size() == desired.size() && !mReorderTimer->isActive()) {
        mLastOrderedIcons = desired;
        return;
    }

    mReorderTimer->stop();
    mPendingShowIcons.clear();

    bool hidAny = false;
    for (int i = keep; i < current.size(); ++i) {
        if (current[i].view && current[i].view->isTrayIconShown(current[i].isText)) {
            current[i].view->hideAndDestroyTrayIcon(current[i].isText);
            hidAny = true;
        }
    }
    for (int i = keep; i < desired.size(); ++i) {
        const TrayIconSlot &slot = desired[i];
        if (slot.view && slot.view->isTrayIconShown(slot.isText)) {
            slot.view->hideAndDestroyTrayIcon(slot.isText);
            hidAny = true;
        }
        mPendingShowIcons.append(slot);
    }

    mLastOrderedIcons = desired.mid(0, keep);
    if (!mPendingShowIcons.isEmpty()) {
        if (hidAny)
            mReorderTimer->start(mTrayReorderDelayMs);
        else
            stepTrayReorder();
    }
}

void QNetStats::stepTrayReorder() {
    while (!mPendingShowIcons.isEmpty()) {
        const TrayIconSlot slot = mPendingShowIcons.takeFirst();
        if (!slot.view)
            continue;
        const bool wanted = slot.isText ? slot.view->shouldShowTextIcon() : slot.view->shouldShowActivityIcon();
        if (!wanted)
            continue;
        slot.view->showRecreatedTrayIcon(slot.isText);
        mLastOrderedIcons.append(slot);
        if (!mPendingShowIcons.isEmpty())
            mReorderTimer->start(mTrayReorderDelayMs);
        return;
    }
}

void QNetStats::showAbout() {
    if (mAboutDialog) {
        mAboutDialog->showNormal();
        mAboutDialog->raise();
        mAboutDialog->activateWindow();
        return;
    }
    mAboutDialog = createAboutDialog(nullptr, mDonationAction);
    connect(mAboutDialog, &QDialog::finished, mAboutDialog, &QObject::deleteLater);
    mAboutDialog->show();
    mAboutDialog->raise();
    mAboutDialog->activateWindow();
}

QString QNetStats::defaultThemeForInterface(const QString &name) {
    if (name.startsWith(QLatin1String("wlan")) ||
            QNetworkInterface::interfaceFromName(name).type() == QNetworkInterface::Wifi)
        return QStringLiteral("Wireless");
    return QStringLiteral("Classic");
}

QString QNetStats::interfaceDisplayName(const QString &name) {
    return Platform::interfaceDisplayName(name);
}

bool QNetStats::interfaceIsIgnored(const QString &name) {
    return Platform::interfaceIsIgnored(name);
}

void QNetStats::readInterfaceConfig(const QString &ifName, ViewOptions *opts) {
    QSettings settings;
    const ViewOptions defaults = defaultInterfaceOptions(ifName);
    settings.beginGroup(ifName);
    opts->mUpdateInterval = settings.value("UpdateInterval", defaults.mUpdateInterval).toInt();
    if (opts->mUpdateInterval <= 0)
        opts->mUpdateInterval = defaults.mUpdateInterval;
    opts->mMonitoring = settings.value("Monitoring", defaults.mMonitoring).toBool();
    opts->mNotifications = settings.value("DisplayNotifications", defaults.mNotifications).toBool();
    opts->mFlashOnDisconnect = settings.value("FlashOnDisconnect", defaults.mFlashOnDisconnect).toBool();
    opts->mDisplayTrayIcon = settings.value("DisplayTrayIcon", defaults.mDisplayTrayIcon).toBool();
    opts->mDisplayTextStatistics = settings.value("DisplayTextStatistics", defaults.mDisplayTextStatistics).toBool();
    opts->mTextDigit = std::clamp(settings.value("TextStatisticsDigit", defaults.mTextDigit).toInt(), 0, 9);
    opts->mTextDigitPosition = std::clamp(settings.value("TextStatisticsDigitPosition", defaults.mTextDigitPosition).toInt(), 0, 3);
    opts->mTextShowDigit = settings.value("TextStatisticsShowDigit", defaults.mTextShowDigit).toBool();
    opts->mTextShadow = settings.value("TextStatisticsShadow", defaults.mTextShadow).toBool();
    opts->mTextUseBits = settings.value("TextStatisticsUseBits", defaults.mTextUseBits).toBool();
    opts->mTextDigitColor = settings.value("TextStatisticsDigitColor", defaults.mTextDigitColor).toString();
    opts->mTextUploadColor = settings.value("TextStatisticsUploadColor", defaults.mTextUploadColor).toString();
    opts->mTextDownloadColor = settings.value("TextStatisticsDownloadColor", defaults.mTextDownloadColor).toString();
    opts->mTextBackgroundColor = settings.value("TextStatisticsBackgroundColor", defaults.mTextBackgroundColor).toString();
    opts->mTextTransparentBackground = settings.value("TextStatisticsTransparentBackground", defaults.mTextTransparentBackground).toBool();
    opts->mTextFont = settings.value("TextStatisticsFont", QVariant::fromValue(defaults.mTextFont)).value<QFont>();
    opts->mTheme = settings.value("Theme", defaults.mTheme).toString();
    if (opts->mTheme.isEmpty())
        opts->mTheme = defaults.mTheme;
    opts->mChartUplColor = settings.value("ChartUplColor", defaults.mChartUplColor).toString();
    opts->mChartDldColor = settings.value("ChartDldColor", defaults.mChartDldColor).toString();
    opts->mChartBgColor = settings.value("ChartBgColor", defaults.mChartBgColor).toString();
    opts->mChartTransparentBackground = settings.value("ChartUseTransparentBackground", defaults.mChartTransparentBackground).toBool();
    settings.endGroup();
}

void QNetStats::configApply() {
    saveConfig(mConfigure->options());
}

void QNetStats::saveConfig(const OptionsMap &options) {
    QSettings settings;

    for (OptionsMap::ConstIterator i = options.begin(); i != options.end(); ++i) {
        if (interfaceIsIgnored(i.key())) {
            delete mViews.take(i.key());
            continue;
        }
        TrayIconMap::Iterator trayIcon = mViews.find(i.key());
        const ViewOptions &opt = i.value();

        const ViewOptions defaults = defaultInterfaceOptions(i.key());
        settings.beginGroup(i.key());
        saveOverride(settings, "UpdateInterval", opt.mUpdateInterval, defaults.mUpdateInterval);
        saveOverride(settings, "Monitoring", opt.mMonitoring, defaults.mMonitoring);
        saveOverride(settings, "DisplayNotifications", opt.mNotifications, defaults.mNotifications);
        saveOverride(settings, "FlashOnDisconnect", opt.mFlashOnDisconnect, defaults.mFlashOnDisconnect);
        saveOverride(settings, "DisplayTrayIcon", opt.mDisplayTrayIcon, defaults.mDisplayTrayIcon);
        saveOverride(settings, "DisplayTextStatistics", opt.mDisplayTextStatistics, defaults.mDisplayTextStatistics);
        saveOverride(settings, "TextStatisticsDigit", opt.mTextDigit, defaults.mTextDigit);
        saveOverride(settings, "TextStatisticsDigitPosition", opt.mTextDigitPosition, defaults.mTextDigitPosition);
        saveOverride(settings, "TextStatisticsShowDigit", opt.mTextShowDigit, defaults.mTextShowDigit);
        saveOverride(settings, "TextStatisticsShadow", opt.mTextShadow, defaults.mTextShadow);
        saveOverride(settings, "TextStatisticsUseBits", opt.mTextUseBits, defaults.mTextUseBits);
        saveColorOverride(settings, "TextStatisticsDigitColor", opt.mTextDigitColor, defaults.mTextDigitColor);
        saveColorOverride(settings, "TextStatisticsUploadColor", opt.mTextUploadColor, defaults.mTextUploadColor);
        saveColorOverride(settings, "TextStatisticsDownloadColor", opt.mTextDownloadColor, defaults.mTextDownloadColor);
        saveColorOverride(settings, "TextStatisticsBackgroundColor", opt.mTextBackgroundColor, defaults.mTextBackgroundColor);
        saveOverride(settings, "TextStatisticsTransparentBackground", opt.mTextTransparentBackground, defaults.mTextTransparentBackground);
        saveOverride(settings, "TextStatisticsFont", opt.mTextFont, defaults.mTextFont);
        saveOverride(settings, "Theme", opt.mTheme, defaults.mTheme);
        saveColorOverride(settings, "ChartUplColor", opt.mChartUplColor, defaults.mChartUplColor);
        saveColorOverride(settings, "ChartDldColor", opt.mChartDldColor, defaults.mChartDldColor);
        saveColorOverride(settings, "ChartBgColor", opt.mChartBgColor, defaults.mChartBgColor);
        saveOverride(settings, "ChartUseTransparentBackground", opt.mChartTransparentBackground, defaults.mChartTransparentBackground);
        settings.remove("TextStatisticsDigitMode");
        settings.remove("TextStatisticsColor");
        settings.endGroup();

        if (opt.mMonitoring) {    // check if we are already monitoring this interface.
            if (trayIcon == mViews.end()) { // new interface!
                auto *view = new QNetStatsView(this, i.key());
                mViews[i.key()] = view;
            } else
                trayIcon.value()->updateViewOptions();
        } else {
            // Check if a tray icon exist and remove then!
            if (trayIcon != mViews.end()) {
                delete trayIcon.value();
                mViews.erase(trayIcon);
            }
        }
    }

    settings.setValue("CurrentViews", QStringList(mViews.keys()));
    checkTrayIconsAvailable();
}

void QNetStats::showInterfaceNotification(const QNetStatsView *source, const QString &message,
        QSystemTrayIcon::MessageIcon icon, int milliseconds) {
    // Notifications remain independent of either interface icon switch.
    QSystemTrayIcon *target = source ? source->visibleTrayIcon() : nullptr;
    if (!target) {
        target = mBackupTrayIcon;
        for (auto *tray : findChildren<QSystemTrayIcon *>()) {
            if (tray->isVisible()) {
                target = tray;
                break;
            }
        }
    }
    target->showMessage(QString::fromUtf8(ProjectInfo::Name), message, icon, milliseconds);
}
