#ifndef QNETSTATSVIEW_H
#define QNETSTATSVIEW_H

#include <QSystemTrayIcon>
#include <QWidget>
#include <QIcon>
#include <QElapsedTimer>
#include <QDateTime>
#include <QPointer>
#include <vector>
#include "configure.h"

struct GlobalPreferences;

class QNetStats;
class Statistics;
class InterfaceHistory;
class QMenu;
class QTimer;
class QAction;
class QMessageBox;

class QNetStatsView : public QWidget {
Q_OBJECT

public:
	enum BUFFER_SIZES {
		SPEED_BUFFER_SIZE = 10    // Tamanho do buffer usado para calcular a velocidade
	};

	//	Rx e Tx to bytes and packets
	unsigned long long mBRx{}, mBTx{}, mPRx{}, mPTx{};
	// Statistics
	unsigned long long mTotalBytesRx{}, mTotalBytesTx{}, mTotalPktRx{}, mTotalPktTx{};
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

	QNetStatsView(QNetStats *parent, const QString &interface);
	~QNetStatsView() override;

	void updateViewOptions();
	void applyPreferences(const GlobalPreferences &prefs);
	int historySize() const { return int(mSpeedHistoryRx.size()); }
	void showStatistics();
	void showInterfaceHistory();

	QString displayName() const;

	///	The current Update Interval in miliseconds
	inline int updateInterval() const;

	const ViewOptions *getViewOptions() const { return &mOptions; }

	// Calculate a rate from traffic deltas and their measured durations.
	inline double calcSpeed(const double *buffer) const;

	bool trayIconVisible() const { return mActivityIconDesired || mTextIconDesired; }
	bool shouldShowActivityIcon() const { return mActivityIconDesired; }
	bool shouldShowTextIcon() const { return mTextIconDesired; }
	bool isTrayIconShown(bool isText) const;
	void hideAndDestroyTrayIcon(bool isText);
	void showRecreatedTrayIcon(bool isText);

signals:
	void chartHistoryChanged(bool reset);

private:
	QNetStats *mParent;
	InterfaceHistory *mHistory;
#ifdef Q_OS_LINUX
	QString mSysDevPath;            // Path to the Linux device.
#endif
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
	struct InterfaceSample {
		bool exists = false;
		bool carrier = false;
		bool countersAvailable = false;
		quint64 identity = 0;
		unsigned long long bytesRx = 0, bytesTx = 0, packetsRx = 0, packetsTx = 0;
	};
	InterfaceSample readInterfaceSample();
#ifdef Q_OS_LINUX
	quint64 readInterfaceIdentity() const;
	bool readInterfaceNumValue(const char *name, unsigned long long &value) const;
#endif

	// set up the view.
	void setupTrayIcon();

	void updateStats();

	// calc tha max. speed stored in the history buffer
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
