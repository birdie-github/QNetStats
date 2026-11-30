#include <QApplication>

#include "projectinfo.h"
#include "qnetstats.h"

int main(int argc, char **argv) {
	const QString appName = QString::fromUtf8(ProjectInfo::Name);
	QApplication::setOrganizationName(appName);
	QApplication::setApplicationName(appName);
	QApplication::setApplicationVersion(QString::fromUtf8(ProjectInfo::Version));
	QApplication::setDesktopFileName(QString::fromUtf8(ProjectInfo::Id));
	QApplication::setQuitOnLastWindowClosed(false);
	QApplication app(argc, argv);
	QNetStats qnetstats;

	return QApplication::exec();
}
