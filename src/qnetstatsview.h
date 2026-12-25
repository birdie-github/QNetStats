#ifndef QNETSTATSVIEW_H
#define QNETSTATSVIEW_H

#include <QSystemTrayIcon>
#include <QObject>
#include <QIcon>
#include <QElapsedTimer>
#include <QDateTime>
#include <QPointer>
#include <vector>
#include "configure.h"
#include "platform/platform.h"

struct ChartSnapshot;
struct GlobalPreferences;

class QNetStats;
class Statistics;
class InterfaceHistory;
class QMenu;
class QTimer;
class QAction;
class QMessageBox;

class QNetStatsView : public QObject {
Q_OBJECT

public:
    struct TrafficSnapshot {
        unsigned long long bytesRx = 0;
        unsigned long long bytesTx = 0;
        unsigned long long packetsRx = 0;
        unsigned long long packetsTx = 0;
        double uploadBytesPerSec = 0.0;
        double downloadBytesPerSec = 0.0;
        double uploadPacketsPerSec = 0.0;
        double downloadPacketsPerSec = 0.0;
    };

    QNetStatsView(QNetStats *parent, const QString &interface);
    ~QNetStatsView() override;

    void updateViewOptions();
    void applyPreferences(const GlobalPreferences &prefs);
    void showStatistics();
    void showInterfaceHistory();

    QString interfaceName() const { return mInterface; }
    QString displayName() const;

    /// The current update interval in milliseconds
    inline int updateInterval() const;

    const ViewOptions &viewOptions() const { return mOptions; }
    ChartSnapshot chartSnapshot() const;
    TrafficSnapshot trafficSnapshot(bool osScope) const;

    bool trayIconVisible() const { return mActivityIconDesired || mTextIconDesired; }
    QSystemTrayIcon *visibleTrayIcon() const;
    bool shouldShowActivityIcon() const { return mActivityIconDesired; }
    bool shouldShowTextIcon() const { return mTextIconDesired; }
    bool isTrayIconShown(bool isText) const;
    void hideAndDestroyTrayIcon(bool isText);
    void showRecreatedTrayIcon(bool isText);

signals:
    void chartHistoryChanged(double uploadSpeed, double downloadSpeed, double maxSpeed, bool reset);

private:
    static constexpr int SPEED_BUFFER_SIZE = 10;    // Rolling window size used for speed calculations

    // Latest OS-lifetime byte and packet counters
    unsigned long long mOsBytesRx{}, mOsBytesTx{}, mOsPacketsRx{}, mOsPacketsTx{};
    // Traffic accumulated since application started
    unsigned long long mSessionBytesRx{}, mSessionBytesTx{}, mSessionPacketsRx{}, mSessionPacketsTx{};
    // Traffic deltas for the rolling speed window
    double mDeltaBufferRx[SPEED_BUFFER_SIZE]{}, mDeltaBufferTx[SPEED_BUFFER_SIZE]{};
    double mDeltaBufferPRx[SPEED_BUFFER_SIZE]{}, mDeltaBufferPTx[SPEED_BUFFER_SIZE]{};
    // pointer to current traffic delta buffer position
    int mDeltaBufferPtr{};
    int mSpeedHistoryPtr{};

    // History buffer
    std::vector<double> mSpeedHistoryRx;
    std::vector<double> mSpeedHistoryTx;
    double mMaxSpeed{};
    QString mInterface;                // Current interface

    int historySize() const { return int(mSpeedHistoryRx.size()); }
    inline double calcSpeed(const double *buffer) const;
    QNetStats *mParent;
    InterfaceHistory *mHistory;
    bool mInterfaceExists = false;
    bool mCarrier;                    // Interface carrier is on?
    QSystemTrayIcon *mTrayIcon;
    QSystemTrayIcon *mTextTrayIcon;
    bool mActivityIconDesired = false;
    bool mTextIconDesired = false;
    bool setTrayIconVisible(bool isText, bool visible);
    void configureActivityTrayIcon();
    void configureTextTrayIcon();
    QString mLastUpload, mLastDownload;
    QString mDisplayName;
    bool mRatesAvailable = false;
    QMenu *mContextMenu;
    Statistics *mStatistics;        // Statistics window
    ViewOptions mOptions;            // View options
    // Icons
    QIcon mIconIdle, mIconUpload, mIconDownload, mIconDuplex;
    QIcon *mCurrentIcon{};            // Current state
    QTimer *mWarningTimer;
    QAction *mWarningAction;
    QPointer<QMessageBox> mWarningDialog;
    QDateTime mDisconnectedAt;
    bool mWarningVisible = false;
    QIcon mWarningIcon, mBlankIcon;
    bool warningUsesTextIcon() const;
    void recordDisconnect();
    void updateWarningPresentation();
    QString disconnectDescription() const;
    void showDisconnectWarning();
    void clearDisconnectWarning();
    QTimer *mTimer;                    // Timer
    quint64 mInterfaceIdentity{};
    QElapsedTimer mSampleClock;
    double mSampleSeconds[SPEED_BUFFER_SIZE]{};

    void updateTextTrayIcon(bool force = false);
    void resetSampling();
    Platform::InterfaceSample readInterfaceSample();

    // set up the view.
    void setupTrayIcon();

    void updateStats();

    // Compute the maximum speed stored in the history buffer
    inline void calcMaxSpeed();

private slots:

    void setupView();

    void checkMissingInterface();

    void iconActivated(QSystemTrayIcon::ActivationReason reason);

    void interfaceMissing();
};

void QNetStatsView::calcMaxSpeed() {
    mMaxSpeed = 0.0;
    const int count = historySize();
    for (int i = 0; i < count; ++i) {
        if (mSpeedHistoryRx[i] > mMaxSpeed)
            mMaxSpeed = mSpeedHistoryRx[i];
        if (mSpeedHistoryTx[i] > mMaxSpeed)
            mMaxSpeed = mSpeedHistoryTx[i];
    }
}

double QNetStatsView::calcSpeed(const double *buffer) const {
    double total = 0.0;
    double seconds = 0.0;
    for (int i = 0; i < SPEED_BUFFER_SIZE; ++i) {
        total += buffer[i];
        seconds += mSampleSeconds[i];
    }
    return seconds > 0.0 ? total / seconds : 0.0;
}

int QNetStatsView::updateInterval() const {
    return mOptions.mUpdateInterval;
}

#endif
