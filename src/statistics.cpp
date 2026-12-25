#include "statistics.h"
#include "chart.h"
#include "projectinfo.h"
#include "qnetstatsview.h"
#include <QApplication>
#include <QDialogButtonBox>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QHostAddress>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QNetworkInterface>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QShowEvent>
#include <QStringList>
#include <QStyle>
#include <QStyleOptionTabWidgetFrame>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace {
bool isWayland() {
    return QGuiApplication::platformName().startsWith(QLatin1String("wayland"));
}

QPoint mouseGlobalPosition(const QMouseEvent *event) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return event->globalPosition().toPoint();
#else
    return event->globalPos();
#endif
}

QPoint mouseLocalPosition(const QMouseEvent *event) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return event->position().toPoint();
#else
    return event->pos();
#endif
}

std::pair<QString, QString> splitFormattedSize(const QString &formatted, const QString &unitSuffix = QString()) {
    const int sep = formatted.lastIndexOf(QLatin1Char(' '));
    if (sep < 0)
        return {formatted, unitSuffix};
    return {formatted.left(sep), formatted.mid(sep + 1) + unitSuffix};
}

qint64 clampToInt64(double value) {
    if (!std::isfinite(value) || value <= 0.0)
        return 0;
    constexpr double maxVal = 9223372036854774784.0;
    if (value >= maxVal)
        return std::numeric_limits<qint64>::max();
    return static_cast<qint64>(std::llround(value));
}

qint64 clampToInt64(unsigned long long value) {
    const auto limit = static_cast<unsigned long long>(std::numeric_limits<qint64>::max());
    return static_cast<qint64>(std::min(value, limit));
}

class StatsTableFrame final : public QFrame {
public:
    explicit StatsTableFrame(QWidget *parent = nullptr) : QFrame(parent) {
        setFrameShape(QFrame::StyledPanel);
        setFrameShadow(QFrame::Sunken);
        setBackgroundRole(QPalette::Base);
        setAutoFillBackground(true);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    void setGrid(QGridLayout *grid) { mGrid = grid; }

protected:
    void paintEvent(QPaintEvent *event) override {
        if (mGrid) {
            QPainter painter(this);
            const QRect content = contentsRect();
            painter.setClipRect(content);
            const QBrush altBrush = palette().alternateBase();
            for (int row : {1, 3}) {
                const QRect cell = mGrid->cellRect(row, 0);
                if (cell.isValid())
                    painter.fillRect(QRect(content.left(), cell.top(), content.width(), cell.height()), altBrush);
            }
        }
        QFrame::paintEvent(event);
    }

private:
    QGridLayout *mGrid = nullptr;
};

class FitTabWidget final : public QTabWidget {
public:
    using QTabWidget::QTabWidget;

    QSize sizeHint() const override {
        const QWidget *page = currentWidget();
        if (!page)
            return QTabWidget::sizeHint();
        QStyleOptionTabWidgetFrame opt;
        initStyleOption(&opt);
        const QRect full(0, 0, qMax(400, width()), 400);
        opt.rect = full;
        const QRect contents = style()->subElementRect(QStyle::SE_TabWidgetTabContents, &opt, this);
        const int chromeHeight = full.height() - contents.height();
        const QSize base = QTabWidget::sizeHint();
        return QSize(base.width(), page->sizeHint().height() + chromeHeight);
    }

    QSize minimumSizeHint() const override {
        return QSize(QTabWidget::minimumSizeHint().width(), sizeHint().height());
    }
};
}

Statistics::Statistics(QNetStatsView *parent, int chartFrameRate)
        : QDialog(nullptr), mParent(parent) {

    setupDialogUi();
    this->setWindowTitle(tr("Monitoring Interface %1 - %2").arg(parent->displayName(), QString::fromUtf8(ProjectInfo::Name)));

    auto *chart = new Chart(parent->getViewOptions(), parent->mSpeedHistoryTx.data(), parent->mSpeedHistoryRx.data(),
                            &parent->mMaxSpeed,
                            &parent->mSpeedHistoryPtr, parent->historySize(), chartFrameRate);
    mChart->addWidget(chart);
    mChartWidget = chart;
    chart->installEventFilter(this);
    chart->setToolTip(tr("Double-click for compact chart mode"));

    mInterfaceLabel = new QLabel(parent->displayName(), chart);
    mInterfaceLabel->setFont(font());
    mInterfaceLabel->setAutoFillBackground(true);
    mInterfaceLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    mInterfaceLabel->adjustSize();
    mInterfaceLabel->hide();
    mCompactMaxSpeedLabel = new QLabel(chart);
    mCompactMaxSpeedLabel->setFont(font());
    mCompactMaxSpeedLabel->setAutoFillBackground(true);
    mCompactMaxSpeedLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    mCompactMaxSpeedLabel->hide();
    this->update();

    mDetailsTimer = new QTimer(this);
    mDetailsTimer->setSingleShot(true);
    mDetailsTimer->setTimerType(Qt::PreciseTimer);
    connect(mTabWidget, &QTabWidget::currentChanged, this, &Statistics::updateTabSize);
    updateTabSize(mTabWidget->currentIndex());
    connect(mDetailsTimer, &QTimer::timeout, this, &Statistics::updateInterfaceDetails);
    connect(parent, &QNetStatsView::chartHistoryChanged, this, [this]() {
        if (isVisible())
            updateStatistics();
    });
    connect(parent, &QNetStatsView::chartHistoryChanged, chart, &Chart::sampleUpdated);
    connect(chart, &Chart::maximumSpeedChanged, this, [this](double speed) {
        mMaxSpeed->setText(locale().formattedDataSize(clampToInt64(speed)) + "/s");
        updateCompactLabels();
    });
    connect(mScopeOs, &QRadioButton::toggled, this, [this](bool osChecked) {
        QSettings settings;
        settings.beginGroup(QStringLiteral("Preferences"));
        settings.setValue(QStringLiteral("StatisticsScopeSession"), !osChecked);
        settings.endGroup();
        updateStatistics();
    });
}

void Statistics::setupDialogUi() {
    resize(459, 462);

    mNormalContent = new QWidget(this);
    auto *normalLayout = new QVBoxLayout(mNormalContent);

    auto *chartGrid = new QGridLayout;
    chartGrid->setSpacing(6);
    QFont scaleFont = font();
    if (scaleFont.pointSizeF() > 0)
        scaleFont.setPointSizeF(qMax(6.0, scaleFont.pointSizeF() * 0.85));
    else if (scaleFont.pixelSize() > 0)
        scaleFont.setPixelSize(qMax(8, qRound(scaleFont.pixelSize() * 0.85)));

    mMaxSpeed = new QLabel(tr("? KB/s"), mNormalContent);
    mMaxSpeed->setFont(scaleFont);
    mMaxSpeed->setAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
    chartGrid->addWidget(mMaxSpeed, 0, 0);
    chartGrid->setRowStretch(1, 1);

    auto *minSpeed = new QLabel(tr("0 KB/s"), mNormalContent);
    minSpeed->setFont(scaleFont);
    minSpeed->setAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
    chartGrid->addWidget(minSpeed, 2, 0);

    auto *chartHolder = new QWidget(mNormalContent);
    chartHolder->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    mChart = new QHBoxLayout(chartHolder);
    mChart->setContentsMargins(0, 0, 0, 0);
    mChart->setSpacing(0);
    chartGrid->addWidget(chartHolder, 0, 1, 3, 1);
    chartGrid->setColumnStretch(1, 1);
    normalLayout->addLayout(chartGrid, 1);

    mTabWidget = new FitTabWidget(mNormalContent);
    mTabWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);
    mTabWidget->addTab(createStatisticsTab(), tr("&Statistics"));
    mTabWidget->addTab(createDetailsTab(), tr("Deta&ils"));
    normalLayout->addWidget(mTabWidget);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, mNormalContent);
    if (auto *closeButton = buttons->button(QDialogButtonBox::Close)) {
        closeButton->setAutoDefault(false);
        setTabOrder(mTabWidget, closeButton);
    }
    connect(buttons, &QDialogButtonBox::rejected, this, &Statistics::hideWindow);
    normalLayout->addWidget(buttons);

    mRootLayout = new QVBoxLayout(this);
    mRootLayout->setContentsMargins(0, 0, 0, 0);
    mRootLayout->setSpacing(0);
    mRootLayout->addWidget(mNormalContent);
}

QWidget *Statistics::createStatisticsTab() {
    auto *tab = new QWidget(mTabWidget);
    auto *layout = new QVBoxLayout(tab);

    mStatsTable = new StatsTableFrame(tab);
    setupStatsTable();
    layout->addWidget(mStatsTable);

    auto *scopeRow = new QHBoxLayout;
    mScopeOs = new QRadioButton(tr("Entire interface lifetime (OS)"), tab);
    mScopeSession = new QRadioButton(tr("Since application started"), tab);
    const bool sessionScope = QSettings().value(QStringLiteral("Preferences/StatisticsScopeSession"), false).toBool();
    mScopeSession->setChecked(sessionScope);
    mScopeOs->setChecked(!sessionScope);
    scopeRow->addWidget(mScopeOs);
    scopeRow->addWidget(mScopeSession);
    scopeRow->addStretch();
    layout->addLayout(scopeRow);
    layout->addStretch();
    return tab;
}

QWidget *Statistics::createDetailsTab() {
    auto *tab = new QWidget(mTabWidget);
    auto *layout = new QGridLayout(tab);
    const QString labels[] = {tr("IP:"), tr("Netmask:"), tr("MAC:"), tr("MTU:")};
    QLabel **targets[] = {&mIP, &mNetmask, &mMAC, &mMTU};

    for (int row = 0; row < 4; ++row) {
        layout->addWidget(new QLabel(labels[row], tab), row, 0);
        auto *value = new QLabel(tab);
        value->setAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
        value->setMargin(1);
        *targets[row] = value;
        layout->addWidget(value, row, 2);
    }
    layout->setColumnStretch(1, 1);
    layout->setRowStretch(4, 1);
    return tab;
}

void Statistics::setupStatsTable() {
    auto *grid = new QGridLayout(mStatsTable);
    grid->setContentsMargins(6, 0, 6, 0);
    grid->setHorizontalSpacing(4);
    grid->setVerticalSpacing(0);
    grid->setColumnStretch(0, 1);
    grid->setColumnMinimumWidth(3, 16);
    static_cast<StatsTableFrame *>(mStatsTable)->setGrid(grid);

    const int rowHeight = qMax(mStatsTable->fontMetrics().height() + 8, 22);
    const QString labels[] = {
        tr("Received:"),
        tr("Transmitted:"),
        tr("Upload speed:"),
        tr("Download speed:")
    };
    const Qt::Alignment alignments[] = {
        Qt::AlignLeft | Qt::AlignVCenter,
        Qt::AlignRight | Qt::AlignVCenter,
        Qt::AlignLeft | Qt::AlignVCenter,
        Qt::AlignLeft | Qt::AlignVCenter,
        Qt::AlignRight | Qt::AlignVCenter,
        Qt::AlignLeft | Qt::AlignVCenter
    };
    for (int row = 0; row < 4; ++row) {
        grid->setRowMinimumHeight(row, rowHeight);
        for (int col = 0; col < 6; ++col) {
            if (col == 3)
                continue;
            auto *label = new QLabel(col == 0 ? labels[row] : QString(), mStatsTable);
            label->setAlignment(alignments[col]);
            label->setMinimumHeight(rowHeight);
            mStatsCells[row][col] = label;
            grid->addWidget(label, row, col);
        }
    }
}

void Statistics::setTablePair(int row, int numberColumn, const QString &number, const QString &unit) {
    mStatsCells[row][numberColumn]->setText(number);
    mStatsCells[row][numberColumn + 1]->setText(unit);
}

void Statistics::updateStatistics() {
    mMaxSpeed->setText(this->locale().formattedDataSize(clampToInt64(mChartWidget->displayedMaximumSpeed())) + "/s");
    if (mCompact)
        updateCompactLabels();

    const bool osScope = mScopeOs->isChecked();
    const auto rxBytes = osScope ? mParent->mOsBytesRx : mParent->mSessionBytesRx;
    const auto txBytes = osScope ? mParent->mOsBytesTx : mParent->mSessionBytesTx;
    const auto rxPkts = osScope ? mParent->mOsPacketsRx : mParent->mSessionPacketsRx;
    const auto txPkts = osScope ? mParent->mOsPacketsTx : mParent->mSessionPacketsTx;

    const auto loc = locale();
    const auto rxData = splitFormattedSize(loc.formattedDataSize(clampToInt64(rxBytes)));
    const auto txData = splitFormattedSize(loc.formattedDataSize(clampToInt64(txBytes)));
    const auto upData = splitFormattedSize(
        loc.formattedDataSize(clampToInt64(mParent->mSpeedHistoryTx[mParent->mSpeedHistoryPtr])),
        QStringLiteral("/s"));
    const auto downData = splitFormattedSize(
        loc.formattedDataSize(clampToInt64(mParent->mSpeedHistoryRx[mParent->mSpeedHistoryPtr])),
        QStringLiteral("/s"));

    setTablePair(0, 1, rxData.first, rxData.second);
    setTablePair(0, 4, loc.toString(static_cast<qulonglong>(rxPkts)), tr("pkts"));
    setTablePair(1, 1, txData.first, txData.second);
    setTablePair(1, 4, loc.toString(static_cast<qulonglong>(txPkts)), tr("pkts"));
    setTablePair(2, 1, upData.first, upData.second);
    setTablePair(2, 4, loc.toString(mParent->calcSpeed(mParent->mDeltaBufferPTx), 'f', 1), tr("pkts/s"));
    setTablePair(3, 1, downData.first, downData.second);
    setTablePair(3, 4, loc.toString(mParent->calcSpeed(mParent->mDeltaBufferPRx), 'f', 1), tr("pkts/s"));
}

void Statistics::updateInterfaceDetails() {
    const int interval = qMax(2000, mParent->updateInterval());
    if (mDetailsClock.isValid()) {
        const qint64 remaining = interval - mDetailsClock.elapsed();
        if (remaining > 0) {
            mDetailsTimer->start(int(remaining));
            return;
        }
    }
    // Reopening the window or applying options also respects the last refresh.
    const auto interface = QNetworkInterface::interfaceFromName(mParent->mInterface);
    mDetailsClock.start();
    mDetailsTimer->start(interval);
    setWindowTitle(tr("Monitoring Interface %1 - %2").arg(mParent->displayName(), QString::fromUtf8(ProjectInfo::Name)));
    mMTU->setNum(interface.maximumTransmissionUnit());
    mMAC->setText(interface.hardwareAddress());
    if (interface.flags() & QNetworkInterface::IsRunning) {
        QStringList ips, netmasks;
        for (const QNetworkAddressEntry &addr: interface.addressEntries()) {
            ips.append(addr.ip().toString());
            netmasks.append(addr.netmask().toString());
        }
        mIP->setText(ips.join(QLatin1Char('\n')));
        mNetmask->setText(netmasks.join(QLatin1Char('\n')));
        return;
    }
    mIP->setText("Not Connected");
    mNetmask->setText("Not Connected");
    if (!interface.isValid()) {
        mMTU->setText("N/A");
        mMAC->setText("N/A");
    }
}

void Statistics::updateCompactLabels() {
    // Use exactly the same scale value and formatting as the normal view.
    mCompactMaxSpeedLabel->setText(mMaxSpeed->text());
    const int availableWidth = qMax(0, mChartWidget->width() - 12);
    const QSize speedSize = mCompactMaxSpeedLabel->sizeHint();
    mCompactMaxSpeedLabel->resize(qMin(speedSize.width(), availableWidth), speedSize.height());
    mCompactMaxSpeedLabel->move(6, 4);

    // Keep the scale readable when space is tight; shorten the interface name
    // rather than allowing the two labels to overlap.
    const int nameWidth = qMax(0, availableWidth - mCompactMaxSpeedLabel->width() - 6);
    mInterfaceLabel->setText(mInterfaceLabel->fontMetrics().elidedText(mParent->displayName(), Qt::ElideRight, nameWidth));
    const QSize nameSize = mInterfaceLabel->sizeHint();
    mInterfaceLabel->resize(qMin(nameSize.width(), nameWidth), nameSize.height());
    mInterfaceLabel->move(qMax(6, mChartWidget->width() - mInterfaceLabel->width() - 6), 4);
}

void Statistics::updateTabSize(int tabIndex) {
    if (tabIndex == -1)
        return;
    for (int i = 0; i < mTabWidget->count(); i++) {
        if (i != tabIndex) {
            QWidget *page = mTabWidget->widget(i);
            page->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
            page->setMaximumHeight(0);
        }
    }

    QWidget *active = mTabWidget->widget(tabIndex);
    active->setMaximumHeight(QWIDGETSIZE_MAX);
    active->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    active->adjustSize();
    mTabWidget->updateGeometry();
}

void Statistics::updateDetailsInterval() {
    if (isVisible())
        updateInterfaceDetails();
}

void Statistics::setChartHistorySource(const double *uploadBuffer, const double *downloadBuffer, int bufferSize) {
    mChartWidget->setHistorySource(uploadBuffer, downloadBuffer, bufferSize);
}

void Statistics::setChartFrameRate(int fps) {
    mChartWidget->setFrameRate(fps);
}

void Statistics::showEvent(QShowEvent *event) {
    updateStatistics();
    updateInterfaceDetails();
    updateTabSize(mTabWidget->currentIndex());
    QDialog::showEvent(event);
}

void Statistics::hideEvent(QHideEvent *event) {
    // Window-flag changes also hide the dialog. They are mode transitions,
    // not a request to remember the intermediate layout or window state.
    if (!event->spontaneous() && !mChangingMode) {
        if (isWayland()) {
            mHiddenSize = size();
            mHiddenState = windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen);
        } else {
            mHiddenGeometry = saveGeometry();
        }
    }
    mDetailsTimer->stop();
    mDragPending = false;
    mManualDrag = false;
    QDialog::hideEvent(event);
}

void Statistics::showWindow() {
    if (isVisible())
        return;
    if (isWayland()) {
        if (mHiddenSize.isValid()) {
            resize(mHiddenSize);
            setWindowState(mHiddenState);
        }
        show();
        return;
    }
    if (mHiddenGeometry.isEmpty()) {
        show();
        return;
    }
    restoreGeometry(mHiddenGeometry);
    showAtCurrentPosition();
}

void Statistics::showAtCurrentPosition() {
    if (isWayland()) {
        show();
        return;
    }
    const QPoint framePosition = pos();
    // A move performed by the window manager does not mark the QWidget as
    // explicitly positioned. Without this, QDialog may reposition on show.
    setAttribute(Qt::WA_Moved);
    show();
    // Send an explicit placement request after mapping as well. Use frame
    // coordinates so the classic window's title bar does not introduce drift.
    if (windowHandle() && !(windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen | Qt::WindowMinimized)))
        windowHandle()->setFramePosition(framePosition);
}

void Statistics::hideWindow() {
    this->hide();
}

void Statistics::setCompact(bool compact) {
    if (mCompact == compact)
        return;

    const bool wayland = isWayland();
    const bool wasVisible = isVisible();
    mChangingMode = true;
    mHiddenGeometry.clear();
    mHiddenSize = QSize();
    mHiddenState = Qt::WindowNoState;
    mDragPending = false;
    mManualDrag = false;
    if (compact) {
        if (wayland) {
            mNormalSize = size();
            mNormalState = windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen);
        } else {
            mNormalGeometry = saveGeometry();
        }
        mNormalFlags = windowFlags();
        const QSize chartSize = mChartWidget->size();
        const QRect chartGeometry(wayland ? QPoint() : mChartWidget->mapToGlobal(QPoint(0, 0)), chartSize);
        mCompact = true;
        mChart->removeWidget(mChartWidget);
        mNormalContent->hide();
        mRootLayout->addWidget(mChartWidget);
        updateCompactLabels();
        mInterfaceLabel->show();
        mInterfaceLabel->raise();
        mCompactMaxSpeedLabel->show();
        mCompactMaxSpeedLabel->raise();
        setWindowFlags(mNormalFlags | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        setWindowState(Qt::WindowNoState);
        mRootLayout->activate();
        if (wayland)
            resize(chartSize);
        else
            setGeometry(chartGeometry);
        mChartWidget->setToolTip(tr("Drag to move; double-click or press Escape to restore"));
    } else {
        mCompact = false;
        mInterfaceLabel->hide();
        mCompactMaxSpeedLabel->hide();
        mRootLayout->removeWidget(mChartWidget);
        mChart->addWidget(mChartWidget);
        mNormalContent->show();
        setWindowFlags(mNormalFlags);
        mRootLayout->activate();
        if (wayland) {
            resize(mNormalSize);
            setWindowState(mNormalState);
        } else {
            restoreGeometry(mNormalGeometry);
        }
        mChartWidget->setToolTip(tr("Double-click for compact chart mode"));
    }
    // Changing window flags hides the dialog, and reparenting hides the chart.
    mChartWidget->show();
    if (wasVisible)
        showAtCurrentPosition();
    mChangingMode = false;
}

void Statistics::keyPressEvent(QKeyEvent *event) {
    if (mCompact && event->key() == Qt::Key_Escape) {
        setCompact(false);
        event->accept();
        return;
    }
    QDialog::keyPressEvent(event);
}

bool Statistics::eventFilter(QObject *object, QEvent *event) {
    if (object != mChartWidget)
        return QDialog::eventFilter(object, event);

    if (mCompact && event->type() == QEvent::Resize)
        updateCompactLabels();

    if (event->type() == QEvent::MouseButtonDblClick) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::LeftButton) {
            setCompact(!mCompact);
            return true;
        }
    }
    if (!mCompact)
        return QDialog::eventFilter(object, event);

    if (event->type() == QEvent::MouseButtonPress) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::LeftButton) {
            const bool wayland = isWayland();
            mDragPending = true;
            mManualDrag = false;
            mDragStart = wayland ? mouseLocalPosition(mouse) : mouseGlobalPosition(mouse);
            mDragWindowStart = wayland ? QPoint() : pos();
            return true;
        }
    } else if (event->type() == QEvent::MouseMove) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if ((mDragPending || mManualDrag) && (mouse->buttons() & Qt::LeftButton)) {
            const bool wayland = isWayland();
            const QPoint currentPos = wayland ? mouseLocalPosition(mouse) : mouseGlobalPosition(mouse);
            const QPoint delta = currentPos - mDragStart;
            if (mDragPending && delta.manhattanLength() >= QApplication::startDragDistance()) {
                mDragPending = false;
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
                if (windowHandle() && windowHandle()->startSystemMove())
                    return true;
#endif
                if (!wayland)
                    mManualDrag = true;
            }
            if (mManualDrag)
                move(mDragWindowStart + delta);
            return true;
        }
    } else if (event->type() == QEvent::MouseButtonRelease) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::LeftButton) {
            mDragPending = false;
            mManualDrag = false;
            return true;
        }
    }
    return QDialog::eventFilter(object, event);
}
