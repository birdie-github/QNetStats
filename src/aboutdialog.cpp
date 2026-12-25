#include "aboutdialog.h"
#include "projectinfo.h"
#ifdef QNETSTATS_ENABLE_DONATION_BUTTON
#include "donatebutton.h"
#endif

#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

QDialog *createAboutDialog(QWidget *parent, QAction *donationAction) {
    auto *dialog = new QDialog(parent);
    dialog->setWindowTitle(QCoreApplication::translate("QNetStats", "About %1")
        .arg(QString::fromUtf8(ProjectInfo::Name)));
    dialog->setWindowFlag(Qt::WindowContextHelpButtonHint, false);

    auto *layout = new QVBoxLayout(dialog);
    layout->setSpacing(dialog->fontMetrics().height());

    auto *header = new QHBoxLayout;
    auto *icon = new QLabel(dialog);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    icon->setPixmap(QApplication::windowIcon().pixmap(QSize(64, 64), dialog->devicePixelRatioF()));
#else
    icon->setPixmap(QApplication::windowIcon().pixmap(QSize(64, 64)));
#endif
    header->addWidget(icon, 0, Qt::AlignTop);

    auto *identity = new QVBoxLayout;
    auto *title = new QLabel(QCoreApplication::applicationName(), dialog);
    title->setTextFormat(Qt::PlainText);
    QFont titleFont = title->font();
    titleFont.setBold(true);
    if (titleFont.pointSizeF() > 0)
        titleFont.setPointSizeF(titleFont.pointSizeF() * 1.3);
    else
        titleFont.setPixelSize(qRound(titleFont.pixelSize() * 1.3));
    title->setFont(titleFont);
    identity->addWidget(title);
    identity->addWidget(new QLabel(QCoreApplication::translate("QNetStats", "Version %1 · Qt %2")
        .arg(QCoreApplication::applicationVersion(), QString::fromLatin1(qVersion())), dialog));
    header->addLayout(identity, 1);
    layout->addLayout(header);

    const auto paragraph = [dialog, layout](const QString &content, bool rich = false) {
        auto *label = new QLabel(content, dialog);
        label->setTextFormat(rich ? Qt::RichText : Qt::PlainText);
        label->setWordWrap(true);
        label->setTextInteractionFlags(Qt::TextBrowserInteraction);
        label->setOpenExternalLinks(true);
        layout->addWidget(label);
    };

    paragraph(QCoreApplication::translate("QNetStats", "A simple network interface and statistics viewer."));
    paragraph(QStringLiteral("<a href=\"%1\">%2</a>")
        .arg(QString::fromUtf8(ProjectInfo::Repository).toHtmlEscaped(),
            QCoreApplication::translate("QNetStats", "Project website").toHtmlEscaped()), true);
    paragraph(QCoreApplication::translate("QNetStats", "Based on <a href=\"%1\">KNetStats</a> by Hugo Parente Lima.")
        .arg(QString::fromUtf8(ProjectInfo::OriginalProject).toHtmlEscaped()), true);
    paragraph(QString::fromUtf8(ProjectInfo::Copyright));

    auto *credits = new QLabel(QCoreApplication::translate("QNetStats", "License"), dialog);
    QFont creditsFont = credits->font();
    creditsFont.setBold(true);
    credits->setFont(creditsFont);
    layout->addWidget(credits);
    paragraph(QCoreApplication::translate("QNetStats", "Application code is licensed under GNU GPL version 2; see COPYING."));

    auto *footer = new QHBoxLayout;
#ifdef QNETSTATS_ENABLE_DONATION_BUTTON
    if (donationAction) {
        auto *donate = new DonateButton(dialog);
        footer->addWidget(donate);
        QObject::connect(donate, &QPushButton::clicked, donationAction, &QAction::trigger);
    }
#else
    Q_UNUSED(donationAction);
#endif
    footer->addStretch();
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    footer->addWidget(buttons);
    layout->addLayout(footer);

    return dialog;
}
