#include "chart.h"
#include <QPainter>
#include <QBrush>
#include <QEvent>
#include <QFontMetrics>
#include <QLocale>
#include <QMouseEvent>
#include <QPen>
#include <QPolygonF>
#include <QPainterPath>
#include <QTimer>
#include <QShowEvent>
#include <QHideEvent>
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace {
QPoint mouseLocalPos(const QMouseEvent *event) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return event->position().toPoint();
#else
    return event->pos();
#endif
}

QString formatChartRate(const QLocale &locale, double bytesPerSec) {
    qint64 clamped = 0;
    if (std::isfinite(bytesPerSec) && bytesPerSec > 0.0) {
        constexpr double maxVal = 9223372036854774784.0;
        clamped = bytesPerSec >= maxVal
            ? std::numeric_limits<qint64>::max()
            : static_cast<qint64>(std::llround(bytesPerSec));
    }
    return locale.formattedDataSize(clamped) + QStringLiteral("/s");
}

QString formatRelativeAge(const QLocale &locale, qint64 ageMs) {
    if (ageMs <= 0)
        return Chart::tr("Now");
    if (ageMs < 60000) {
        if (ageMs % 1000 == 0)
            return Chart::tr("-%1s").arg(ageMs / 1000);
        return Chart::tr("-%1s").arg(locale.toString(ageMs / 1000.0, 'f', 1));
    }
    const qint64 totalSec = (ageMs + 500) / 1000;
    const qint64 hours = totalSec / 3600;
    const qint64 minutes = (totalSec % 3600) / 60;
    const qint64 seconds = totalSec % 60;
    if (hours > 0)
        return Chart::tr("-%1h %2m %3s").arg(hours).arg(minutes, 2, 10, QLatin1Char('0')).arg(seconds, 2, 10, QLatin1Char('0'));
    return Chart::tr("-%1m %2s").arg(minutes).arg(seconds, 2, 10, QLatin1Char('0'));
}

QPainterPath roundedTrace(const QPolygonF &points) {
    QPainterPath path;
    if (points.isEmpty())
        return path;
    path.moveTo(points.first());
    if (points.size() < 2)
        return path;

    QVector<double> slopes(points.size() - 1);
    for (int i = 0; i < slopes.size(); ++i) {
        const double width = points[i + 1].x() - points[i].x();
        slopes[i] = width > 0.0 ? (points[i + 1].y() - points[i].y()) / width : 0.0;
    }
    QVector<double> tangents(points.size(), 0.0);
    tangents.first() = slopes.first();
    tangents.last() = slopes.last();
    for (int i = 1; i < points.size() - 1; ++i) {
        const double before = slopes[i - 1], after = slopes[i];
        // Flatten peaks and troughs. Else limit the shared tangent to both
        // adjacent slopes, keeping each curve inside its measured endpoints.
        if ((before > 0.0 && after > 0.0) || (before < 0.0 && after < 0.0))
            tangents[i] = std::copysign(std::min(std::abs(before), std::abs(after)), before);
    }
    for (int i = 0; i < points.size() - 1; ++i) {
        const QPointF &start = points[i], &end = points[i + 1];
        const double third = (end.x() - start.x()) / 3.0;
        if (third <= 0.0) {
            // Very narrow charts can put adjacent samples on the same pixel.
            path.lineTo(end);
            continue;
        }
        path.cubicTo(QPointF(start.x() + third, start.y() + tangents[i] * third),
            QPointF(end.x() - third, end.y() - tangents[i + 1] * third), end);
    }
    return path;
}
}

Chart::Chart(const ViewOptions &options, std::function<ChartSnapshot()> historyProvider, int frameRate)
    : QWidget(),
      mHistoryProvider(std::move(historyProvider)),
      mFrameTimer(new QTimer(this)) {
    setMouseTracking(true);
    setAppearance(options);
    setFrameRate(frameRate);
    mFrameTimer->setTimerType(Qt::PreciseTimer);
    connect(mFrameTimer, &QTimer::timeout, this, [this]() {
        emit maximumSpeedChanged(displayedMaximumSpeed());
        update();
        if (animationProgress() >= 1.0)
            mFrameTimer->stop();
    });
    snapshotHistory();
}

void Chart::setAppearance(const ViewOptions &options) {
    mUploadColor = QColor(options.mChartUplColor);
    mDownloadColor = QColor(options.mChartDldColor);
    mBackgroundColor = QColor(options.mChartBgColor);
    mTransparentBackground = options.mChartTransparentBackground;
    mUpdateIntervalMs = options.mUpdateInterval;
    update();
}

void Chart::setFrameRate(int fps) {
    const int clamped = std::clamp(fps, GlobalPreferences::MinChartFrameRate, GlobalPreferences::MaxChartFrameRate);
    mFrameTimer->setInterval(std::max(1, int(std::lround(1000.0 / clamped))));
}

void Chart::setOverlayTopInset(int pixels) {
    const int clamped = std::max(0, pixels);
    if (mOverlayTopInset == clamped)
        return;
    mOverlayTopInset = clamped;
    if (mHoverActive)
        update();
}

void Chart::clearHover() {
    if (!mHoverActive)
        return;
    mHoverActive = false;
    update();
}

double Chart::animationProgress() const {
    return mAnimationClock.isValid()
        ? std::min(1.0, double(mAnimationClock.elapsed()) / mAnimationDuration) : 1.0;
}

double Chart::displayedMaximumSpeed() const {
    return mScaleStart + (mScaleTarget - mScaleStart) * animationProgress();
}

void Chart::snapshotHistory() {
    mFrameTimer->stop();
    mAnimationClock.invalidate();
    mScrollStart = 0.0;
    const ChartSnapshot snapshot = mHistoryProvider ? mHistoryProvider() : ChartSnapshot{};
    mUpload = snapshot.upload;
    mDownload = snapshot.download;
    mBufferSize = int(std::min(mUpload.size(), mDownload.size()));
    mUpload.resize(mBufferSize);
    mDownload.resize(mBufferSize);
    mNewestSample = mBufferSize > 0 ? quint64(mBufferSize - 1) : 0;
    mScaleStart = mScaleTarget = snapshot.maxSpeed;
    emit maximumSpeedChanged(mScaleTarget);
    update();
}

void Chart::sampleUpdated(double uploadSpeed, double downloadSpeed, double maxSpeed, bool reset) {
    if (!isVisible() || window()->isMinimized())
        return; // showEvent takes a fresh snapshot instead of replaying hidden samples.
    if (reset || mUpload.size() < mBufferSize) {
        snapshotHistory();
        return;
    }

    // Preserve the current scroll position if a sample arrives before the
    // previous transition finishes. Appending adds one interval of delay.
    const double remaining = mScrollStart * (1.0 - animationProgress());
    mScaleStart = displayedMaximumSpeed();
    mScaleTarget = maxSpeed;
    mScrollStart = remaining + 1.0;
    ++mNewestSample;
    mUpload.append(uploadSpeed);
    mDownload.append(downloadSpeed);
    const int retained = mBufferSize + int(std::ceil(mScrollStart));
    if (mUpload.size() > retained) {
        const int excess = mUpload.size() - retained;
        mUpload.remove(0, excess);
        mDownload.remove(0, excess);
    }
    mAnimationDuration = std::max(1, mUpdateIntervalMs);
    mAnimationClock.start();
    if (!mFrameTimer->isActive())
        mFrameTimer->start();
    update();
}

void Chart::showEvent(QShowEvent *event) {
    snapshotHistory();
    QWidget::showEvent(event);
}

void Chart::hideEvent(QHideEvent *event) {
    mFrameTimer->stop();
    mHoverActive = false;
    QWidget::hideEvent(event);
}

void Chart::mouseMoveEvent(QMouseEvent *event) {
    if (event->buttons() != Qt::NoButton) {
        clearHover();
        QWidget::mouseMoveEvent(event);
        return;
    }
    const int x = mouseLocalPos(event).x();
    if (!mHoverActive) {
        mHoverActive = true;
        mHoverXPos = x;
        mHudOnRight = (x < width() / 2);
        update();
    } else if (x != mHoverXPos) {
        mHoverXPos = x;
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void Chart::mousePressEvent(QMouseEvent *event) {
    clearHover();
    QWidget::mousePressEvent(event);
}

void Chart::leaveEvent(QEvent *event) {
    clearHover();
    QWidget::leaveEvent(event);
}

void Chart::paintEvent(QPaintEvent *event) {
    Q_UNUSED(event);
    QPainter paint(this);
    paint.setBackground(mBackgroundColor);
    paint.setBackgroundMode(mTransparentBackground ? Qt::TransparentMode : Qt::OpaqueMode);
    QBrush brush(QColor(0x33, 0x33, 0x33), Qt::BrushStyle::CrossPattern);
    paint.fillRect(0, 0, width(), height(), brush);

    const double progress = animationProgress();
    const double maximum = mScaleStart + (mScaleTarget - mScaleStart) * progress;
    if (mBufferSize < 2 || mUpload.size() < 2 || width() <= 1 || height() <= 1)
        return;

    const double right = width() - 1;
    const double chartHeight = height() - 1;
    const double spacing = right / (mBufferSize - 1);
    const double remaining = mScrollStart * (1.0 - progress);
    const double ratio = devicePixelRatioF();
    // Give each sample a stable pixel position. Scroll the whole trace by an
    // integer number of device pixels, instead of changing every segment's
    // subpixel coverage on every frame. This also works with fractional DPI.
    const double origin = std::round((double(mNewestSample) - remaining) * spacing * ratio);
    const int sampleCount = int(mUpload.size());

    int hoverIndex = -1;
    double hoverDistance = std::numeric_limits<double>::max();
    double hoverX = 0.0;
    double hoverUploadY = chartHeight;
    double hoverDownloadY = chartHeight;

    QPolygonF upload, download;
    if (maximum > 0.0) {
        upload.reserve(sampleCount);
        download.reserve(sampleCount);
    }

    for (int i = 0; i < sampleCount; ++i) {
        const double sample = double(mNewestSample) - (sampleCount - 1 - i);
        const double xPhys = std::round(right * ratio) + std::round(sample * spacing * ratio) - origin;
        const double uploadYPhys = maximum > 0.0
            ? std::round(chartHeight * (1.0 - mUpload[i] / maximum) * ratio)
            : std::round(chartHeight * ratio);
        const double downloadYPhys = maximum > 0.0
            ? std::round(chartHeight * (1.0 - mDownload[i] / maximum) * ratio)
            : std::round(chartHeight * ratio);

        if (maximum > 0.0) {
            upload.append(QPointF(xPhys, uploadYPhys));
            download.append(QPointF(xPhys, downloadYPhys));
        }

        if (mHoverActive) {
            const double xLogical = xPhys / ratio;
            if (xLogical >= -0.5 && xLogical <= right + 0.5) {
                const double dist = std::abs(xLogical - mHoverXPos);
                if (dist <= hoverDistance) {
                    hoverDistance = dist;
                    hoverIndex = i;
                    hoverX = std::clamp(xLogical, 0.0, right);
                    hoverUploadY = std::clamp(uploadYPhys / ratio, 0.0, chartHeight);
                    hoverDownloadY = std::clamp(downloadYPhys / ratio, 0.0, chartHeight);
                }
            }
        }
    }

    paint.setClipRect(rect());
    if (maximum > 0.0) {
        paint.save();
        paint.setRenderHint(QPainter::Antialiasing, false);
        paint.scale(1.0 / ratio, 1.0 / ratio);
        QPen pen(mDownloadColor);
        pen.setWidth(1);
        pen.setCosmetic(true);
        paint.setPen(pen);
        paint.drawPath(roundedTrace(download));
        pen.setColor(mUploadColor);
        paint.setPen(pen);
        paint.drawPath(roundedTrace(upload));
        paint.restore();
    }

    if (!mHoverActive || hoverIndex < 0)
        return;

    const QColor effectiveBg = mTransparentBackground ? palette().color(QPalette::Window) : mBackgroundColor;
    const bool darkBg = qGray(effectiveBg.rgb()) < 128;

    // Vertical crosshair snapped to the nearest measured sample.
    paint.save();
    paint.setRenderHint(QPainter::Antialiasing, false);
    QPen crosshairPen(darkBg ? QColor(255, 255, 255, 115) : QColor(0, 0, 0, 115));
    crosshairPen.setWidth(1);
    crosshairPen.setCosmetic(true);
    crosshairPen.setStyle(Qt::DashLine);
    paint.setPen(crosshairPen);
    paint.drawLine(QPointF(hoverX, 0.0), QPointF(hoverX, chartHeight));

    // Sample markers on the RX and TX traces.
    paint.setRenderHint(QPainter::Antialiasing, true);
    const QColor ringColor = darkBg ? QColor(18, 18, 22, 230) : QColor(255, 255, 255, 235);
    QPen markerPen(ringColor);
    markerPen.setWidthF(1.25);
    paint.setPen(markerPen);
    constexpr double dotRadius = 3.5;
    paint.setBrush(mDownloadColor);
    paint.drawEllipse(QPointF(hoverX, hoverDownloadY), dotRadius, dotRadius);
    paint.setBrush(mUploadColor);
    paint.drawEllipse(QPointF(hoverX, hoverUploadY), dotRadius, dotRadius);

    // Corner-anchored translucent HUD callout with fixed width and smart dodge.
    const QLocale loc = locale();
    const qint64 stepsAgo = qint64(sampleCount - 1 - hoverIndex);
    const QString timeText = formatRelativeAge(loc, stepsAgo * mUpdateIntervalMs);
    const QString rxLabel = tr("RX");
    const QString txLabel = tr("TX");
    const QString rxValue = formatChartRate(loc, mDownload[hoverIndex]);
    const QString txValue = formatChartRate(loc, mUpload[hoverIndex]);

    const QFont hudFont = font();
    paint.setFont(hudFont);
    const QFontMetrics metrics(hudFont);
    const int lineHeight = metrics.height();
    constexpr int padX = 8;
    constexpr int padY = 5;
    constexpr int rowGap = 2;
    constexpr int swatchSize = 7;
    constexpr int swatchGap = 5;
    constexpr int valueGap = 10;
    constexpr int margin = 6;
    constexpr int dodgePad = 16;

    const int labelWidth = std::max(metrics.horizontalAdvance(rxLabel), metrics.horizontalAdvance(txLabel));
    const int minValueWidth = metrics.horizontalAdvance(QStringLiteral("999.99 MiB/s"));
    const int valueWidth = std::max({minValueWidth, metrics.horizontalAdvance(rxValue), metrics.horizontalAdvance(txValue)});
    const int dataRowWidth = swatchSize + swatchGap + labelWidth + valueGap + valueWidth;
    const int timeWidth = metrics.horizontalAdvance(timeText);

    const int fullHeight = padY * 2 + lineHeight * 3 + rowGap * 2;
    const int compactHeight = padY * 2 + lineHeight * 2 + rowGap;
    const int availableHeight = height() - mOverlayTopInset - margin * 2;
    const bool showTime = (availableHeight >= fullHeight) || (height() - margin * 2 >= fullHeight && mOverlayTopInset == 0);
    const int cardHeight = showTime ? fullHeight : compactHeight;
    const int cardWidth = padX * 2 + (showTime ? std::max(dataRowWidth, timeWidth) : dataRowWidth);

    const int leftEdgeLimit = margin + cardWidth + dodgePad;
    const int rightEdgeLimit = width() - margin - cardWidth - dodgePad;
    if (leftEdgeLimit < rightEdgeLimit) {
        if (!mHudOnRight && hoverX < leftEdgeLimit)
            mHudOnRight = true;
        else if (mHudOnRight && hoverX > rightEdgeLimit)
            mHudOnRight = false;
    } else {
        const int center = width() / 2;
        if (!mHudOnRight && hoverX < center - dodgePad)
            mHudOnRight = true;
        else if (mHudOnRight && hoverX > center + dodgePad)
            mHudOnRight = false;
    }

    const int cardX = mHudOnRight
        ? std::max(margin, width() - cardWidth - margin)
        : margin;
    const int cardY = (mOverlayTopInset + margin + cardHeight + margin <= height())
        ? (mOverlayTopInset + margin)
        : margin;

    const QRectF cardRect(cardX + 0.5, cardY + 0.5, cardWidth - 1.0, cardHeight - 1.0);
    paint.setPen(QPen(QColor(255, 255, 255, 50), 1.0));
    paint.setBrush(QColor(22, 22, 26, 215));
    paint.drawRoundedRect(cardRect, 5.0, 5.0);

    int rowY = cardY + padY;
    const int contentLeft = cardX + padX;
    const int contentRight = cardX + cardWidth - padX;

    if (showTime) {
        paint.setPen(QColor(180, 184, 194));
        paint.drawText(QRect(contentLeft, rowY, contentRight - contentLeft, lineHeight),
            Qt::AlignLeft | Qt::AlignVCenter, timeText);
        rowY += lineHeight + rowGap;
    }

    const auto drawMetricRow = [&](const QColor &color, const QString &label, const QString &value) {
        const double swatchY = rowY + (lineHeight - swatchSize) / 2.0;
        paint.setPen(Qt::NoPen);
        paint.setBrush(color);
        paint.drawEllipse(QRectF(contentLeft, swatchY, swatchSize, swatchSize));
        paint.setPen(QColor(208, 212, 220));
        paint.drawText(QRect(contentLeft + swatchSize + swatchGap, rowY, labelWidth, lineHeight),
            Qt::AlignLeft | Qt::AlignVCenter, label);
        paint.setPen(QColor(248, 249, 252));
        paint.drawText(QRect(contentLeft + swatchSize + swatchGap + labelWidth + valueGap, rowY,
            contentRight - (contentLeft + swatchSize + swatchGap + labelWidth + valueGap), lineHeight),
            Qt::AlignRight | Qt::AlignVCenter, value);
        rowY += lineHeight + rowGap;
    };

    drawMetricRow(mDownloadColor, rxLabel, rxValue);
    drawMetricRow(mUploadColor, txLabel, txValue);
    paint.restore();
}
