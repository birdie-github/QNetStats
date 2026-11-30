#ifndef ABOUTDIALOG_H
#define ABOUTDIALOG_H

class QAction;
class QDialog;
class QWidget;

QDialog *createAboutDialog(QWidget *parent = nullptr, QAction *donationAction = nullptr);

#endif
