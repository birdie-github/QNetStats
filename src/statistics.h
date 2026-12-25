#ifndef STATISTICS_H
#define STATISTICS_H

#include <QByteArray>
#include <QDialog>
#include <QElapsedTimer>
#include <QPoint>
#include <QSize>
#include "preferences.h"

class QNetStatsView;
struct ViewOptions;
class QTimer;
class QShowEvent;
class QHideEvent;
class QKeyEvent;
class Chart;
class QFrame;
class QHBoxLayout;
class QLabel;
class QRadioButton;
class QTabWidget;
class QVBoxLayout;

class Statistics : public QDialog {
Q_OBJECT
public:
    explicit Statistics(QNetStatsView *parent, int chartFrameRate = GlobalPreferences::DefaultChartFrameRate);
    void applyViewOptions(const ViewOptions &options);
    void setChartFrameRate(int fps);

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    QTimer *mDetailsTimer;
    QElapsedTimer mDetailsClock;
    QNetStatsView *mParent;
    Chart *mChartWidget;
    QWidget *mNormalContent;
    QVBoxLayout *mRootLayout;
    QHBoxLayout *mChart;
    QLabel *mMaxSpeed;
    QTabWidget *mTabWidget;
    QFrame *mStatsTable;
    QLabel *mStatsCells[4][6]{};
    QRadioButton *mScopeOs;
    QRadioButton *mScopeSession;
    QLabel *mIP;
    QLabel *mNetmask;
    QLabel *mMAC;
    QLabel *mMTU;
    QLabel *mInterfaceLabel;
    QLabel *mCompactMaxSpeedLabel;
    bool mCompact = false;
    bool mChangingMode = false;
    bool mDragPending = false;
    bool mManualDrag = false;
    QPoint mDragStart;
    QPoint mDragWindowStart;
    QByteArray mNormalGeometry;
    QByteArray mHiddenGeometry;
    QSize mNormalSize;
    QSize mHiddenSize;
    Qt::WindowStates mNormalState = Qt::WindowNoState;
    Qt::WindowStates mHiddenState = Qt::WindowNoState;
    Qt::WindowFlags mNormalFlags;

    void setupDialogUi();
    QWidget *createStatisticsTab();
    QWidget *createDetailsTab();
    void setupStatsTable();
    void setTablePair(int row, int numberColumn, const QString &number, const QString &unit);
    void setCompact(bool compact);
    void showAtCurrentPosition();
    void updateCompactLabels();
    void updateDetailsInterval();

public slots:

    void showWindow();

    void hideWindow();

private slots:

    void updateStatistics();
    void updateInterfaceDetails();

    void updateTabSize(int tabIndex);
};

#endif
