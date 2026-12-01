#include "preferences.h"
#include "projectinfo.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QShowEvent>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTextStream>
#include <QVBoxLayout>
#include <algorithm>

namespace {
#ifdef Q_OS_LINUX
QString linuxAutostartPath() {
	const QString configDir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
	return configDir + QStringLiteral("/autostart/") + QString::fromUtf8(ProjectInfo::Id) + QStringLiteral(".desktop");
}

QString desktopExecEscape(const QString &path) {
	QString escaped = path;
	escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
	escaped.replace(QLatin1Char('"'), QStringLiteral("\\\""));
	escaped.replace(QLatin1Char('$'), QStringLiteral("\\$"));
	escaped.replace(QLatin1Char('`'), QStringLiteral("\\`"));
	return QLatin1Char('"') + escaped + QLatin1Char('"');
}

QString linuxExecTarget() {
	const QString appImage = qEnvironmentVariable("APPIMAGE");
	if (!appImage.isEmpty() && QFileInfo::exists(appImage))
		return appImage;
	return QCoreApplication::applicationFilePath();
}
#elif defined(Q_OS_MACOS)
QString macosLaunchAgentPath() {
	const QString homeDir = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
	return homeDir + QStringLiteral("/Library/LaunchAgents/") + QString::fromUtf8(ProjectInfo::Id) + QStringLiteral(".plist");
}
#endif

QString trayOrderToString(TrayIconOrder order) {
	switch (order) {
	case TrayIconOrder::InterfacesFirst:
		return QStringLiteral("interfaces-first");
	case TrayIconOrder::StatsFirst:
		return QStringLiteral("stats-first");
	case TrayIconOrder::PerInterface:
		return QStringLiteral("per-interface");
	case TrayIconOrder::Automatic:
		break;
	}
	return QStringLiteral("automatic");
}

TrayIconOrder trayOrderFromString(const QString &value) {
	if (value == QLatin1String("interfaces-first"))
		return TrayIconOrder::InterfacesFirst;
	if (value == QLatin1String("stats-first"))
		return TrayIconOrder::StatsFirst;
	if (value == QLatin1String("per-interface"))
		return TrayIconOrder::PerInterface;
	return TrayIconOrder::Automatic;
}
}

GlobalPreferences GlobalPreferences::load() {
	GlobalPreferences prefs;
	QSettings settings;
	settings.beginGroup(QStringLiteral("Preferences"));
	prefs.mChartHistorySize = std::clamp(
		settings.value(QStringLiteral("ChartHistorySize"), DefaultChartHistorySize).toInt(),
		MinChartHistorySize, MaxChartHistorySize);
	prefs.mChartFrameRate = std::clamp(
		settings.value(QStringLiteral("ChartFrameRate"), DefaultChartFrameRate).toInt(),
		MinChartFrameRate, MaxChartFrameRate);
	prefs.mTrayIconOrder = trayOrderFromString(
		settings.value(QStringLiteral("TrayIconOrder"), QStringLiteral("automatic")).toString());
	prefs.mTrayReorderDelayMs = std::clamp(
		settings.value(QStringLiteral("TrayReorderDelayMs"), DefaultTrayReorderDelayMs).toInt(),
		MinTrayReorderDelayMs, MaxTrayReorderDelayMs);
	settings.endGroup();
	prefs.mStartOnLogin = isAutoStartEnabled();
	return prefs;
}

void GlobalPreferences::save() const {
	QSettings settings;
	settings.beginGroup(QStringLiteral("Preferences"));
	settings.setValue(QStringLiteral("ChartHistorySize"), mChartHistorySize);
	settings.setValue(QStringLiteral("ChartFrameRate"), mChartFrameRate);
	settings.setValue(QStringLiteral("TrayIconOrder"), trayOrderToString(mTrayIconOrder));
	settings.setValue(QStringLiteral("TrayReorderDelayMs"), mTrayReorderDelayMs);
	settings.endGroup();
}

bool GlobalPreferences::isAutoStartEnabled() {
#ifdef Q_OS_LINUX
	const QString path = linuxAutostartPath();
	QFile file(path);
	if (!file.exists() || !file.open(QIODevice::ReadOnly | QIODevice::Text))
		return false;
	const QString content = QString::fromUtf8(file.readAll());
	for (const QString &line : content.split(QLatin1Char('\n'))) {
		const QString trimmed = line.trimmed();
		if (trimmed.compare(QStringLiteral("Hidden=true"), Qt::CaseInsensitive) == 0)
			return false;
		if (trimmed.compare(QStringLiteral("X-GNOME-Autostart-enabled=false"), Qt::CaseInsensitive) == 0)
			return false;
	}
	return true;
#elif defined(Q_OS_WIN)
	QSettings runKey(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
		QSettings::NativeFormat);
	return runKey.contains(QString::fromUtf8(ProjectInfo::Name));
#elif defined(Q_OS_MACOS)
	return QFileInfo::exists(macosLaunchAgentPath());
#else
	return false;
#endif
}

bool GlobalPreferences::setAutoStartEnabled(bool enabled, QString *error) {
#ifdef Q_OS_LINUX
	const QString path = linuxAutostartPath();
	if (!enabled) {
		if (!QFileInfo::exists(path) || QFile::remove(path))
			return true;
		if (error)
			*error = QCoreApplication::translate("Preferences", "Could not remove autostart entry '%1'.").arg(path);
		return false;
	}
	if (!QDir().mkpath(QFileInfo(path).path())) {
		if (error)
			*error = QCoreApplication::translate("Preferences", "Could not create directory '%1'.").arg(QFileInfo(path).path());
		return false;
	}
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
		if (error)
			*error = file.errorString();
		return false;
	}
	QTextStream out(&file);
	out << "[Desktop Entry]\n"
		<< "Type=Application\n"
		<< "Name=" << ProjectInfo::Name << "\n"
		<< "Comment=Simple network interface & statistics viewer\n"
		<< "Exec=" << desktopExecEscape(linuxExecTarget()) << "\n"
		<< "Icon=" << ProjectInfo::Id << "\n"
		<< "Terminal=false\n"
		<< "X-GNOME-Autostart-enabled=true\n";
	if (!file.commit()) {
		if (error)
			*error = file.errorString();
		return false;
	}
	return true;
#elif defined(Q_OS_WIN)
	QSettings runKey(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
		QSettings::NativeFormat);
	if (enabled)
		runKey.setValue(QString::fromUtf8(ProjectInfo::Name),
			QStringLiteral("\"%1\"").arg(QDir::toNativeSeparators(QCoreApplication::applicationFilePath())));
	else
		runKey.remove(QString::fromUtf8(ProjectInfo::Name));
	runKey.sync();
	if (runKey.status() != QSettings::NoError) {
		if (error)
			*error = QCoreApplication::translate("Preferences", "Could not update Windows startup registry key.");
		return false;
	}
	return true;
#elif defined(Q_OS_MACOS)
	const QString path = macosLaunchAgentPath();
	if (!enabled) {
		if (!QFileInfo::exists(path) || QFile::remove(path))
			return true;
		if (error)
			*error = QCoreApplication::translate("Preferences", "Could not remove LaunchAgent '%1'.").arg(path);
		return false;
	}
	if (!QDir().mkpath(QFileInfo(path).path())) {
		if (error)
			*error = QCoreApplication::translate("Preferences", "Could not create directory '%1'.").arg(QFileInfo(path).path());
		return false;
	}
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
		if (error)
			*error = file.errorString();
		return false;
	}
	QTextStream out(&file);
	out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		<< "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
		<< "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
		<< "<plist version=\"1.0\">\n"
		<< "<dict>\n"
		<< "\t<key>Label</key>\n"
		<< "\t<string>" << QString::fromUtf8(ProjectInfo::Id).toHtmlEscaped() << "</string>\n"
		<< "\t<key>ProgramArguments</key>\n"
		<< "\t<array>\n"
		<< "\t\t<string>" << QCoreApplication::applicationFilePath().toHtmlEscaped() << "</string>\n"
		<< "\t</array>\n"
		<< "\t<key>RunAtLoad</key>\n"
		<< "\t<true/>\n"
		<< "</dict>\n"
		<< "</plist>\n";
	if (!file.commit()) {
		if (error)
			*error = file.errorString();
		return false;
	}
	return true;
#else
	Q_UNUSED(enabled);
	if (error)
		*error = QCoreApplication::translate("Preferences", "Autostart is not supported on this platform.");
	return false;
#endif
}

Preferences::Preferences(QWidget *parent) : QDialog(parent) {
	setWindowTitle(tr("Preferences - %1").arg(QString::fromUtf8(ProjectInfo::Name)));

	auto *layout = new QVBoxLayout(this);

	auto *generalGroup = new QGroupBox(tr("General"), this);
	auto *generalForm = new QFormLayout(generalGroup);
	mStartOnLogin = new QCheckBox(tr("Start automatically on login"), generalGroup);
	generalForm->addRow(mStartOnLogin);
	mTrayIconOrder = new QComboBox(generalGroup);
	mTrayIconOrder->addItem(tr("Automatic (system default)"), int(TrayIconOrder::Automatic));
	mTrayIconOrder->addItem(tr("Interfaces -> Stats"), int(TrayIconOrder::InterfacesFirst));
	mTrayIconOrder->addItem(tr("Stats -> Interfaces"), int(TrayIconOrder::StatsFirst));
	mTrayIconOrder->addItem(tr("Grouped by interface"), int(TrayIconOrder::PerInterface));
	mTrayIconOrder->setToolTip(tr("Controls the relative order of QNetStats tray icons. Non-automatic modes hide and re-register affected icons when an icon is added or reordered; support depends on the system tray panel."));
	generalForm->addRow(tr("Systray items ordering:"), mTrayIconOrder);
	mTrayReorderDelay = new QSpinBox(generalGroup);
	mTrayReorderDelay->setRange(GlobalPreferences::MinTrayReorderDelayMs, GlobalPreferences::MaxTrayReorderDelayMs);
	mTrayReorderDelay->setSuffix(tr(" ms"));
	mTrayReorderDelay->setToolTip(tr("Delay between tray icon registrations when custom ordering is enabled (default: 100 ms)."));
	generalForm->addRow(tr("Ordering delay:"), mTrayReorderDelay);
	connect(mTrayIconOrder, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
		mTrayReorderDelay->setEnabled(
			static_cast<TrayIconOrder>(mTrayIconOrder->currentData().toInt()) != TrayIconOrder::Automatic);
	});
	layout->addWidget(generalGroup);

	auto *chartGroup = new QGroupBox(tr("Statistics Chart"), this);
	auto *chartForm = new QFormLayout(chartGroup);
	mChartHistorySize = new QSpinBox(chartGroup);
	mChartHistorySize->setRange(GlobalPreferences::MinChartHistorySize, GlobalPreferences::MaxChartHistorySize);
	mChartHistorySize->setSuffix(tr(" samples"));
	mChartHistorySize->setToolTip(tr("Number of traffic samples kept in the chart history (default: 50)."));
	chartForm->addRow(tr("History size:"), mChartHistorySize);

	mChartFrameRate = new QSpinBox(chartGroup);
	mChartFrameRate->setRange(GlobalPreferences::MinChartFrameRate, GlobalPreferences::MaxChartFrameRate);
	mChartFrameRate->setSuffix(tr(" fps"));
	mChartFrameRate->setToolTip(tr("Chart scroll animation refresh rate (default: 30 fps)."));
	chartForm->addRow(tr("Scroll framerate:"), mChartFrameRate);
	layout->addWidget(chartGroup);

	auto *buttons = new QDialogButtonBox(
		QDialogButtonBox::Ok | QDialogButtonBox::Apply | QDialogButtonBox::Cancel, this);
	connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
		applyChanges();
		accept();
	});
	connect(buttons->button(QDialogButtonBox::Apply), &QPushButton::clicked,
		this, &Preferences::applyChanges);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	layout->addWidget(buttons);
}

void Preferences::showEvent(QShowEvent *event) {
	if (!event->spontaneous())
		loadFromSystem();
	QDialog::showEvent(event);
}

void Preferences::loadFromSystem() {
	const GlobalPreferences prefs = GlobalPreferences::load();
	mStartOnLogin->setChecked(prefs.mStartOnLogin);
	const int orderIndex = mTrayIconOrder->findData(int(prefs.mTrayIconOrder));
	mTrayIconOrder->setCurrentIndex(orderIndex >= 0 ? orderIndex : 0);
	mTrayReorderDelay->setValue(prefs.mTrayReorderDelayMs);
	mTrayReorderDelay->setEnabled(prefs.mTrayIconOrder != TrayIconOrder::Automatic);
	mChartHistorySize->setValue(prefs.mChartHistorySize);
	mChartFrameRate->setValue(prefs.mChartFrameRate);
}

GlobalPreferences Preferences::preferences() const {
	GlobalPreferences prefs;
	prefs.mStartOnLogin = mStartOnLogin->isChecked();
	prefs.mTrayIconOrder = static_cast<TrayIconOrder>(mTrayIconOrder->currentData().toInt());
	prefs.mTrayReorderDelayMs = mTrayReorderDelay->value();
	prefs.mChartHistorySize = mChartHistorySize->value();
	prefs.mChartFrameRate = mChartFrameRate->value();
	return prefs;
}

void Preferences::applyChanges() {
	const GlobalPreferences prefs = preferences();
	QString error;
	if (!GlobalPreferences::setAutoStartEnabled(prefs.mStartOnLogin, &error)) {
		QMessageBox::warning(this, tr("Preferences"), error);
		mStartOnLogin->setChecked(GlobalPreferences::isAutoStartEnabled());
	}
	prefs.save();
	emit applied();
}
