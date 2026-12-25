#ifndef CHART_H
#define CHART_H

#include <QColor>
#include <QElapsedTimer>
#include <QVector>
#include <QWidget>
#include <functional>
#include "configure.h"
#include "preferences.h"

class QEvent;
class QMouseEvent;
class QPaintEvent;
class QShowEvent;
class QHideEvent;
class QTimer;

struct ChartSnapshot {
    QVector<double> upload;
    QVector<double> download;
    double maxSpeed = 0.0;
};

class Chart : public QWidget {
Q_OBJECT
public:
    Chart(const ViewOptions &options, std::function<ChartSnapshot()> historyProvider,
          int frameRate = GlobalPreferences::DefaultChartFrameRate);
    void setAppearance(const ViewOptions &options);
    void setFrameRate(int fps);
    void setOverlayTopInset(int pixels);
    void clearHover();
    void sampleUpdated(double uploadSpeed, double downloadSpeed, double maxSpeed, bool reset);
    double displayedMaximumSpeed() const;

signals:
    void maximumSpeedChanged(double speed);

protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    std::function<ChartSnapshot()> mHistoryProvider;
    QColor mUploadColor;
    QColor mDownloadColor;
    QColor mBackgroundColor;
    bool mTransparentBackground = false;
    int mUpdateIntervalMs = ViewOptions::DefaultUpdateInterval;
    int mBufferSize = 0;
    quint64 mNewestSample = 0;
    QVector<double> mUpload, mDownload;
    QTimer *mFrameTimer;
    QElapsedTimer mAnimationClock;
    double mScrollStart = 0.0;
    double mScaleStart = 0.0, mScaleTarget = 0.0;
    int mAnimationDuration = 1;
    bool mHoverActive = false;
    int mHoverXPos = 0;
    bool mHudOnRight = false;
    int mOverlayTopInset = 0;

    double animationProgress() const;
    void snapshotHistory();
};

#endif
