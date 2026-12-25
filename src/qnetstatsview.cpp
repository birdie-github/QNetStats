#include <QtGlobal>
#include <algorithm>
#include <QApplication>
#include <QTimer>
#include <QMenu>
#include <QAction>
#include <QMessageBox>
#include <QAbstractButton>
#include <QPushButton>
#include <QPainter>
#include <QPixmap>
#include <QPolygonF>
#include "qnetstatsview.h"
#include "chart.h"
#include "qnetstats.h"
#include "icontheme.h"
#include "preferences.h"
#include "projectinfo.h"
#include "statistics.h"
#include "interfacehistory.h"
#include "textstatistics.h"
#include <QLocale>

namespace {
QIcon disconnectIcon(bool warning) {
    QIcon icon;
    for (int size : {16, 22, 32, 44, 48, 64, 96, 128}) {
        QPixmap image(size, size);
        image.fill(Qt::transparent);
        if (warning) {
            QPainter painter(&image);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setWindow(0, 0, 64, 64);
            QPolygonF triangle;
            triangle << QPointF(32, 4) << QPointF(61, 58) << QPointF(3, 58);
            painter.setPen(QPen(Qt::black, 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter.setBrush(QColor(255, 210, 0));
            painter.drawPolygon(triangle);
            painter.setPen(Qt::NoPen);
            painter.setBrush(Qt::black);
            painter.drawRoundedRect(QRectF(29, 22, 6, 20), 2, 2);
            painter.drawEllipse(QRectF(29, 47, 6, 6));
        }
        icon.addPixmap(image);
    }
    return icon;
}
}

QNetStatsView::QNetStatsView(QNetStats *parent, const QString &interface)
        : QObject(parent), mParent(parent) {
    mInterface = interface;
    mCarrier = false;

    const GlobalPreferences prefs = GlobalPreferences::load();
    mSpeedHistoryRx.assign(prefs.mChartHistorySize, 0.0);
    mSpeedHistoryTx.assign(prefs.mChartHistorySize, 0.0);

    QNetStats::readInterfaceConfig(interface, &mOptions);
    mHistory = new InterfaceHistory(this);
    mTimer = new QTimer(this);
    mTrayIcon = new QSystemTrayIcon(this);
    mTextTrayIcon = new QSystemTrayIcon(this);
    mContextMenu = new QMenu;
    mWarningTimer = new QTimer(this);
    mWarningTimer->setSingleShot(true);
    mWarningTimer->setTimerType(Qt::PreciseTimer);
    connect(mWarningTimer, &QTimer::timeout, this, [this]() {
        mWarningVisible = !mWarningVisible;
        updateWarningPresentation();
        mWarningTimer->start(mWarningVisible ? 2000 : 1000);
    });
    // The menu also provides acknowledgement on macOS, where a click opens it.
    mWarningAction = mContextMenu->addAction(tr("Review disconnect warning"),
        this, &QNetStatsView::showDisconnectWarning);
    mWarningAction->setVisible(false);
#ifdef Q_OS_MACOS
    mContextMenu->addAction(tr("Statistics"), this, &QNetStatsView::showStatistics);
#endif
    parent->populateCommonMenu(mContextMenu, [name = mInterface]() { return name; });

    setupView();
    mStatistics = new Statistics(this, prefs.mChartFrameRate);
    setupTrayIcon();

    mTimer->start(mOptions.mUpdateInterval);
    connect(mTrayIcon, &QSystemTrayIcon::activated, this, &QNetStatsView::iconActivated);
    connect(mTextTrayIcon, &QSystemTrayIcon::activated, this, &QNetStatsView::iconActivated);
}

QNetStatsView::~QNetStatsView() {
    if (mTrayIcon)
        mTrayIcon->setContextMenu(nullptr);
    if (mTextTrayIcon)
        mTextTrayIcon->setContextMenu(nullptr);
    delete mContextMenu;
    delete mStatistics;
    if (mWarningDialog) {
        mWarningDialog->disconnect(this);
        delete mWarningDialog;
    }
}

void QNetStatsView::setupView() {
    const Platform::InterfaceSample sample = readInterfaceSample();
    mInterfaceExists = sample.exists;
    mCarrier = sample.identity != 0 && sample.carrier;
    if (!sample.exists || sample.identity != 0)
        mHistory->observe(mCarrier);
    if (sample.exists && sample.identity != 0 && sample.carrier && sample.countersAvailable) {
        mInterfaceIdentity = sample.identity;
        mOsBytesRx = sample.bytesRx;
        mOsBytesTx = sample.bytesTx;
        mOsPacketsRx = sample.packetsRx;
        mOsPacketsTx = sample.packetsTx;
    }
    if (!sample.exists) {
        connect(mTimer, &QTimer::timeout, this, &QNetStatsView::checkMissingInterface);
        return;
    }
    connect(mTimer, &QTimer::timeout, this, &QNetStatsView::updateStats);
}

void QNetStatsView::setupTrayIcon() {
    // Load Icons
    const IconThemeSet icons = IconTheme::loadTheme(
        mOptions.mTheme, QNetStats::defaultThemeForInterface(mInterface));
    mIconIdle = icons.idle;
    mIconUpload = icons.upload;
    mIconDownload = icons.download;
    mIconDuplex = icons.duplex;
    mCurrentIcon = &mIconIdle;
    configureActivityTrayIcon();
    const bool activityWarning = !mDisconnectedAt.isNull() && !warningUsesTextIcon();
    const bool textWarning = !mDisconnectedAt.isNull() && warningUsesTextIcon();
    setTrayIconVisible(false, activityWarning || (mOptions.mDisplayTrayIcon && mCarrier && mInterfaceExists));
    configureTextTrayIcon();
    setTrayIconVisible(true, textWarning || (mOptions.mDisplayTextStatistics && mCarrier && mInterfaceExists));
    updateWarningPresentation();
}

void QNetStatsView::configureActivityTrayIcon() {
    mTrayIcon->setContextMenu(mContextMenu);
    if (mDisconnectedAt.isNull() || warningUsesTextIcon()) {
        mTrayIcon->setToolTip(QString("Monitoring %1").arg(displayName()));
        mTrayIcon->setIcon(*mCurrentIcon);
    }
}

void QNetStatsView::configureTextTrayIcon() {
    mTextTrayIcon->setContextMenu(mContextMenu);
    updateTextTrayIcon(true);
}

bool QNetStatsView::isTrayIconShown(bool isText) const {
    const QSystemTrayIcon *slot = isText ? mTextTrayIcon : mTrayIcon;
    return slot && slot->isVisible();
}

QSystemTrayIcon *QNetStatsView::visibleTrayIcon() const {
    if (mTrayIcon && mTrayIcon->isVisible())
        return mTrayIcon;
    if (mTextTrayIcon && mTextTrayIcon->isVisible())
        return mTextTrayIcon;
    return nullptr;
}

void QNetStatsView::hideAndDestroyTrayIcon(bool isText) {
    QSystemTrayIcon *&slot = isText ? mTextTrayIcon : mTrayIcon;
    slot->hide();
    delete slot;
    slot = new QSystemTrayIcon(this);
    slot->setContextMenu(mContextMenu);
    connect(slot, &QSystemTrayIcon::activated, this, &QNetStatsView::iconActivated);
}

void QNetStatsView::showRecreatedTrayIcon(bool isText) {
    if (isText) {
        configureTextTrayIcon();
        updateWarningPresentation();
        if (mTextIconDesired)
            mTextTrayIcon->show();
    } else {
        configureActivityTrayIcon();
        updateWarningPresentation();
        if (mActivityIconDesired)
            mTrayIcon->show();
    }
}

bool QNetStatsView::setTrayIconVisible(bool isText, bool visible) {
    bool &desired = isText ? mTextIconDesired : mActivityIconDesired;
    const bool changed = (desired != visible);
    desired = visible;
    QSystemTrayIcon *slot = isText ? mTextTrayIcon : mTrayIcon;
    if (!visible) {
        slot->hide();
    } else if (mParent->trayIconOrder() == TrayIconOrder::Automatic) {
        if (!slot->isVisible())
            slot->show();
    }
    return changed;
}

bool QNetStatsView::warningUsesTextIcon() const {
    return !mOptions.mDisplayTrayIcon && mOptions.mDisplayTextStatistics;
}

void QNetStatsView::recordDisconnect() {
    // Only a transition from an observed connected state arms the warning.
    // Keep the first detection time until acknowledgement or reconnection.
    if (!mOptions.mFlashOnDisconnect || !mCarrier || !mDisconnectedAt.isNull())
        return;
    if (mWarningIcon.isNull()) {
        mWarningIcon = disconnectIcon(true);
        mBlankIcon = disconnectIcon(false);
    }
    mDisconnectedAt = QDateTime::currentDateTime();
    mWarningVisible = true;
    mWarningAction->setVisible(true);
    mWarningTimer->start(2000);
    updateWarningPresentation();
    mParent->checkTrayIconsAvailable();
}

QString QNetStatsView::disconnectDescription() const {
    const QString status = !mInterfaceExists ? tr("Missing")
        : mCarrier ? tr("Connected") : tr("Disconnected");
    return tr("Interface: %1\nDetected: %2\nCurrent status: %3")
        .arg(displayName(), QLocale().toString(mDisconnectedAt, QLocale::ShortFormat), status);
}

void QNetStatsView::updateWarningPresentation() {
    if (mDisconnectedAt.isNull())
        return;
    QSystemTrayIcon *target = warningUsesTextIcon() ? mTextTrayIcon : mTrayIcon;
    const QIcon &icon = mWarningVisible ? mWarningIcon : mBlankIcon;
    if (target->icon().cacheKey() != icon.cacheKey())
        target->setIcon(icon);
    const QString description = disconnectDescription();
    const QString tooltip = tr("Unacknowledged disconnect\n%1").arg(description);
    if (target->toolTip() != tooltip)
        target->setToolTip(tooltip);
    // Leave the icon registered during the blank phase, including while down.
    setTrayIconVisible(warningUsesTextIcon(), true);
    if (mWarningDialog)
        mWarningDialog->setInformativeText(description);
}

void QNetStatsView::showDisconnectWarning() {
    if (mDisconnectedAt.isNull())
        return;
    if (mWarningDialog) {
        mWarningDialog->showNormal();
        mWarningDialog->raise();
        mWarningDialog->activateWindow();
        return;
    }
    auto *dialog = new QMessageBox(QMessageBox::Warning, tr("Interface disconnected"),
        tr("A disconnect was detected."), QMessageBox::NoButton, nullptr);
    mWarningDialog = dialog;
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowModality(Qt::NonModal);
    dialog->setTextFormat(Qt::PlainText);
    dialog->setInformativeText(disconnectDescription());
    auto *acknowledge = dialog->addButton(tr("Acknowledge"), QMessageBox::AcceptRole);
    dialog->addButton(QMessageBox::Close);
    connect(dialog, &QDialog::finished, this, [this, dialog, acknowledge](int) {
        mWarningDialog = nullptr;
        if (dialog->clickedButton() == acknowledge)
            clearDisconnectWarning();
    });
    // No nested event loop: monitoring can be disabled and the view destroyed.
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}

void QNetStatsView::clearDisconnectWarning() {
    if (mDisconnectedAt.isNull())
        return;
    mDisconnectedAt = QDateTime();
    mWarningTimer->stop();
    mWarningAction->setVisible(false);
    if (mWarningDialog)
        mWarningDialog->close();
    setupTrayIcon();
    mParent->checkTrayIconsAvailable();
}

void QNetStatsView::checkMissingInterface() {
    const Platform::InterfaceSample sample = readInterfaceSample();
    mInterfaceExists = sample.exists;
    if (sample.exists) {
        mCarrier = sample.identity != 0 && sample.carrier;
        if (sample.identity != 0) {
            mHistory->observe(mCarrier);
            if (mCarrier)
                clearDisconnectWarning();
        }
        if (mDisconnectedAt.isNull() || warningUsesTextIcon())
            setTrayIconVisible(false, mCarrier && mOptions.mDisplayTrayIcon);
        if (mDisconnectedAt.isNull() || !warningUsesTextIcon())
            setTrayIconVisible(true, mCarrier && mOptions.mDisplayTextStatistics);
        updateWarningPresentation();
        disconnect(mTimer, &QTimer::timeout, this, &QNetStatsView::checkMissingInterface);
        connect(mTimer, &QTimer::timeout, this, &QNetStatsView::updateStats);
        mParent->checkTrayIconsAvailable();
        if (mOptions.mNotifications)
            mParent->showInterfaceNotification(this, QString("Interface %1 reappeared!").arg(displayName()),
                                   QSystemTrayIcon::Information,
                                   3000);
    }
}

void QNetStatsView::interfaceMissing() {
    mHistory->observe(false);
    recordDisconnect();
    mInterfaceExists = false;
    mCarrier = false;
    mInterfaceIdentity = 0;
    mOsBytesRx = mOsBytesTx = mOsPacketsRx = mOsPacketsTx = 0;
    resetSampling();
    if (mDisconnectedAt.isNull() || warningUsesTextIcon())
        setTrayIconVisible(false, false);
    if (mDisconnectedAt.isNull() || !warningUsesTextIcon())
        setTrayIconVisible(true, false);
    updateWarningPresentation();
    disconnect(mTimer, &QTimer::timeout, this, &QNetStatsView::updateStats);
    connect(mTimer, &QTimer::timeout, this, &QNetStatsView::checkMissingInterface);
    mParent->checkTrayIconsAvailable();
    if (mOptions.mNotifications)
        mParent->showInterfaceNotification(this, QString("Interface %1 disappeared!").arg(displayName()),
                               QSystemTrayIcon::Information,
                               3000);
}

void QNetStatsView::updateViewOptions() {
    QNetStats::readInterfaceConfig(mInterface, &mOptions);
    mTimer->setInterval(mOptions.mUpdateInterval);
    mStatistics->applyViewOptions(mOptions);
    if (!mOptions.mFlashOnDisconnect)
        clearDisconnectWarning();
    setupTrayIcon();
}

void QNetStatsView::applyPreferences(const GlobalPreferences &prefs) {
    const int newSize = std::clamp(prefs.mChartHistorySize,
        GlobalPreferences::MinChartHistorySize, GlobalPreferences::MaxChartHistorySize);
    const int oldSize = historySize();
    if (newSize != oldSize) {
        std::vector<double> nextRx(newSize, 0.0);
        std::vector<double> nextTx(newSize, 0.0);
        const int count = std::min(oldSize, newSize);
        for (int i = 0; i < count; ++i) {
            const int oldIdx = (mSpeedHistoryPtr + oldSize - count + 1 + i) % oldSize;
            const int newIdx = newSize - count + i;
            nextRx[newIdx] = mSpeedHistoryRx[oldIdx];
            nextTx[newIdx] = mSpeedHistoryTx[oldIdx];
        }
        mSpeedHistoryRx = std::move(nextRx);
        mSpeedHistoryTx = std::move(nextTx);
        mSpeedHistoryPtr = newSize - 1;
        calcMaxSpeed();
        emit chartHistoryChanged(mSpeedHistoryTx[mSpeedHistoryPtr], mSpeedHistoryRx[mSpeedHistoryPtr], mMaxSpeed, true);
    }
    mStatistics->setChartFrameRate(prefs.mChartFrameRate);
}

void QNetStatsView::updateStats() {
    const Platform::InterfaceSample sample = readInterfaceSample();
    mInterfaceExists = sample.exists;
    if (!sample.exists) {
        interfaceMissing();
        return;
    }

    if (sample.identity == 0) {
        resetSampling();
        return;
    }

    mHistory->observe(sample.carrier);
    if (!sample.carrier) { // carrier down
        resetSampling();
        const bool carrierWasUp = mCarrier;
        if (carrierWasUp) {
            recordDisconnect();
            mCarrier = false;
        }
        bool visibilityChanged = false;
        if (mActivityIconDesired && (mDisconnectedAt.isNull() || warningUsesTextIcon()))
            visibilityChanged |= setTrayIconVisible(false, false);
        if (mTextIconDesired && (mDisconnectedAt.isNull() || !warningUsesTextIcon()))
            visibilityChanged |= setTrayIconVisible(true, false);
        if (visibilityChanged)
            mParent->checkTrayIconsAvailable();
        updateWarningPresentation();
        if (carrierWasUp && mOptions.mNotifications)
            mParent->showInterfaceNotification(this, QString("Interface %1 is down!").arg(displayName()),
                                   QSystemTrayIcon::Information,
                                   3000);
        return;
    }
    const bool carrierWasDown = !mCarrier;
    mCarrier = true;
    clearDisconnectWarning();
    bool visibilityChanged = false;
    if (mOptions.mDisplayTrayIcon && !mActivityIconDesired)
        visibilityChanged |= setTrayIconVisible(false, true);
    if (mOptions.mDisplayTextStatistics && !mTextIconDesired)
        visibilityChanged |= setTrayIconVisible(true, true);
    if (visibilityChanged)
        mParent->checkTrayIconsAvailable();
    if (carrierWasDown)
        updateWarningPresentation();
    if (carrierWasDown && mOptions.mNotifications)
        mParent->showInterfaceNotification(this, QString("Interface %1 is up!").arg(displayName()),
                               QSystemTrayIcon::Information,
                               3000);

    if (!sample.countersAvailable) {
        resetSampling();
        return;
    }
    const quint64 interfaceIdentity = sample.identity;
    const auto brx = sample.bytesRx, btx = sample.bytesTx;
    const auto prx = sample.packetsRx, ptx = sample.packetsTx;
    const bool newInterface = interfaceIdentity != mInterfaceIdentity;
    const bool countersReset = brx < mOsBytesRx || btx < mOsBytesTx || prx < mOsPacketsRx || ptx < mOsPacketsTx;
    if (newInterface || countersReset)
        resetSampling();

    const bool hadPreviousSample = mSampleClock.isValid();
    if (hadPreviousSample) {
        const qint64 elapsedNs = mSampleClock.nsecsElapsed();
        if (elapsedNs <= 0)
            return;
        const double elapsedSeconds = double(elapsedNs) / 1000000000.0;
        if (++mDeltaBufferPtr == SPEED_BUFFER_SIZE)
            mDeltaBufferPtr = 0;
        if (++mSpeedHistoryPtr >= historySize())
            mSpeedHistoryPtr = 0;

        mSampleSeconds[mDeltaBufferPtr] = elapsedSeconds;
        mDeltaBufferTx[mDeltaBufferPtr] = btx - mOsBytesTx;
        mDeltaBufferRx[mDeltaBufferPtr] = brx - mOsBytesRx;
        mDeltaBufferPTx[mDeltaBufferPtr] = ptx - mOsPacketsTx;
        mDeltaBufferPRx[mDeltaBufferPtr] = prx - mOsPacketsRx;
        mRatesAvailable = true;
        mSpeedHistoryRx[mSpeedHistoryPtr] = calcSpeed(mDeltaBufferRx);
        mSpeedHistoryTx[mSpeedHistoryPtr] = calcSpeed(mDeltaBufferTx);
        calcMaxSpeed();
    }
    mSampleClock.start();

    QIcon *newIcon;
    if (newInterface) {
        newIcon = &mIconIdle;
    } else if (brx == mOsBytesRx) {
        if (btx == mOsBytesTx)
            newIcon = &mIconIdle;
        else
            newIcon = &mIconUpload;
    } else {
        if (btx == mOsBytesTx)
            newIcon = &mIconDownload;
        else
            newIcon = &mIconDuplex;
    }

    if (newIcon != mCurrentIcon) {
        mCurrentIcon = newIcon;
        if (mDisconnectedAt.isNull() || warningUsesTextIcon())
            mTrayIcon->setIcon(*mCurrentIcon);
    }

    // Accumulate only traffic observed after the first baseline sample of each interface lifetime.
    if (!newInterface) {
        mSessionBytesRx += brx < mOsBytesRx ? brx : brx - mOsBytesRx;
        mSessionBytesTx += btx < mOsBytesTx ? btx : btx - mOsBytesTx;
        mSessionPacketsRx += prx < mOsPacketsRx ? prx : prx - mOsPacketsRx;
        mSessionPacketsTx += ptx < mOsPacketsTx ? ptx : ptx - mOsPacketsTx;
    }
    mInterfaceIdentity = interfaceIdentity;

    mOsBytesRx = brx;
    mOsBytesTx = btx;
    mOsPacketsRx = prx;
    mOsPacketsTx = ptx;
    updateTextTrayIcon();
    emit chartHistoryChanged(mSpeedHistoryTx[mSpeedHistoryPtr], mSpeedHistoryRx[mSpeedHistoryPtr], mMaxSpeed, !hadPreviousSample);
}

QString QNetStatsView::displayName() const {
    return mDisplayName.isEmpty() ? mInterface : mDisplayName;
}

ChartSnapshot QNetStatsView::chartSnapshot() const {
    ChartSnapshot snapshot;
    const int count = historySize();
    snapshot.upload.reserve(count);
    snapshot.download.reserve(count);
    for (int i = 1; i <= count; ++i) {
        const int index = (mSpeedHistoryPtr + i) % count;
        snapshot.upload.append(mSpeedHistoryTx[index]);
        snapshot.download.append(mSpeedHistoryRx[index]);
    }
    snapshot.maxSpeed = mMaxSpeed;
    return snapshot;
}

QNetStatsView::TrafficSnapshot QNetStatsView::trafficSnapshot(bool osScope) const {
    TrafficSnapshot stats;
    stats.bytesRx = osScope ? mOsBytesRx : mSessionBytesRx;
    stats.bytesTx = osScope ? mOsBytesTx : mSessionBytesTx;
    stats.packetsRx = osScope ? mOsPacketsRx : mSessionPacketsRx;
    stats.packetsTx = osScope ? mOsPacketsTx : mSessionPacketsTx;
    if (!mSpeedHistoryTx.empty()) {
        stats.uploadBytesPerSec = mSpeedHistoryTx[mSpeedHistoryPtr];
        stats.downloadBytesPerSec = mSpeedHistoryRx[mSpeedHistoryPtr];
    }
    stats.uploadPacketsPerSec = calcSpeed(mDeltaBufferPTx);
    stats.downloadPacketsPerSec = calcSpeed(mDeltaBufferPRx);
    return stats;
}

Platform::InterfaceSample QNetStatsView::readInterfaceSample() {
    const Platform::InterfaceSample sample = Platform::readInterfaceSample(mInterface);
    if (!sample.displayName.isEmpty())
        mDisplayName = sample.displayName;
    return sample;
}

void QNetStatsView::resetSampling() {
    mRatesAvailable = false;
    mSampleClock.invalidate();
    mDeltaBufferPtr = 0;
    std::fill_n(mSampleSeconds, SPEED_BUFFER_SIZE, 0.0);
    std::fill_n(mDeltaBufferRx, SPEED_BUFFER_SIZE, 0.0);
    std::fill_n(mDeltaBufferTx, SPEED_BUFFER_SIZE, 0.0);
    std::fill_n(mDeltaBufferPRx, SPEED_BUFFER_SIZE, 0.0);
    std::fill_n(mDeltaBufferPTx, SPEED_BUFFER_SIZE, 0.0);
    mSpeedHistoryRx[mSpeedHistoryPtr] = 0.0;
    mSpeedHistoryTx[mSpeedHistoryPtr] = 0.0;
    calcMaxSpeed();
    updateTextTrayIcon();
    emit chartHistoryChanged(mSpeedHistoryTx[mSpeedHistoryPtr], mSpeedHistoryRx[mSpeedHistoryPtr], mMaxSpeed, true);
}

void QNetStatsView::showInterfaceHistory() {
    mHistory->showWindow(displayName());
}

void QNetStatsView::showStatistics() {
    mStatistics->showWindow();
    mStatistics->raise();
    mStatistics->activateWindow();
}

void QNetStatsView::iconActivated(QSystemTrayIcon::ActivationReason reason) {
#ifdef Q_OS_MACOS
    // Cocoa opens the context menu on mouse press; use its Statistics action.
    Q_UNUSED(reason);
#else
    if (reason == QSystemTrayIcon::ActivationReason::Trigger) {
        if (!mDisconnectedAt.isNull())
            showDisconnectWarning();
        else if (mStatistics->isVisible())
            mStatistics->hideWindow();
        else
            showStatistics();
    }
#endif
}

void QNetStatsView::updateTextTrayIcon(bool force) {
    if (!mOptions.mDisplayTextStatistics || (!mDisconnectedAt.isNull() && warningUsesTextIcon()))
        return;
    // Text statistics use only the latest counter interval, without smoothing.
    const double seconds = mSampleSeconds[mDeltaBufferPtr];
    const double upload = seconds > 0.0 ? mDeltaBufferTx[mDeltaBufferPtr] / seconds : 0.0;
    const double download = seconds > 0.0 ? mDeltaBufferRx[mDeltaBufferPtr] / seconds : 0.0;
    const QString upl = mRatesAvailable ? formatShortRate(upload, mOptions.mTextUseBits) : QString("-");
    const QString dld = mRatesAvailable ? formatShortRate(download, mOptions.mTextUseBits) : QString("-");
    if (force || upl != mLastUpload || dld != mLastDownload) {
        mTextTrayIcon->setIcon(textStatisticsIcon(mOptions, upl, dld));
        mLastUpload = upl;
        mLastDownload = dld;
    }
    const double multiplier = mOptions.mTextUseBits ? 8.0 : 1.0;
    const QString rateTemplate = mOptions.mTextUseBits
        ? tr("Upload: %1 bits/s\nDownload: %2 bits/s")
        : tr("Upload: %1 bytes/s\nDownload: %2 bytes/s");
    const QString rates = mRatesAvailable
        ? rateTemplate.arg(QLocale().toString(upload * multiplier, 'f', 1),
            QLocale().toString(download * multiplier, 'f', 1))
        : tr("Traffic statistics unavailable");
    mTextTrayIcon->setToolTip(QString("%1: %2\n%3")
        .arg(mOptions.mTextDigit).arg(displayName(), rates));
}
