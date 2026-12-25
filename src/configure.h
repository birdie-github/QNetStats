#ifndef CONFIGURE_H
#define CONFIGURE_H

#include <QDialog>
#include <QFont>
#include <QIcon>
#include <QMap>
#include <QString>

struct ViewOptions {
    static constexpr int DefaultUpdateInterval = 500;
    static constexpr int MinUpdateInterval = 100;
    static constexpr int MaxUpdateInterval = 60000;

    // general
    int mUpdateInterval;
    bool mMonitoring;
    bool mNotifications;
    bool mFlashOnDisconnect;
    bool mDisplayTrayIcon;
    bool mDisplayTextStatistics;
    int mTextDigit;
    int mTextDigitPosition;
    bool mTextShowDigit;
    bool mTextShadow;
    bool mTextUseBits;
    QString mTextDigitColor;
    QString mTextUploadColor;
    QString mTextDownloadColor;
    QString mTextBackgroundColor;
    bool mTextTransparentBackground;
    QFont mTextFont;
    // icon view
    QString mTheme;
    // chart view
    QString mChartUplColor;
    QString mChartDldColor;
    QString mChartBgColor;
    bool mChartTransparentBackground;
};

typedef QMap<QString, ViewOptions> OptionsMap;

class QShowEvent;
class QListWidget;
class QListWidgetItem;
class QGroupBox;
class QCheckBox;
class QSpinBox;
class QComboBox;
class ColorButton;
class QPushButton;
class QLabel;

class Configure : public QDialog {
Q_OBJECT
public:
    explicit Configure(QWidget *parent);

    void selectInterface(const QString &interfaceName);
    const OptionsMap &options() const { return mConfig; }

signals:
    void applied();

protected:
    void showEvent(QShowEvent *event) override;

protected slots:

    void changeInterface(QListWidgetItem *item);

    void changeTheme(const QString &theme);

private:
    bool canSaveConfig();
    void refreshInterfacesList(const QString &preferred);
    void setupDialogUi();
    void setupInterfaceControls();
    void setupAppearanceControls();
    void storeCurrentOptions();
    void setupTextStatisticsControls();
    void updateTextStatisticsControls();
    void updateTextStatisticsPreview();

    QListWidget *mInterfaces;
    QPushButton *mRefreshBtn;
    QGroupBox *mConfigurationGroup;
    QCheckBox *mMonitoringInterface;
    QCheckBox *mDisplayTrayIcon;
    QCheckBox *mDisplayNotifications;
    QCheckBox *mFlashOnDisconnect;
    QSpinBox *mUpdateInterval;
    QComboBox *mTheme;
    QLabel *mIconDisconnected;
    QLabel *mIconIdle;
    QLabel *mIconUpload;
    QLabel *mIconDownload;
    QLabel *mIconDuplex;
    QGroupBox *mAppearanceGroup;
    ColorButton *mChartUplColor;
    ColorButton *mChartDldColor;
    ColorButton *mChartBgColor;
    QCheckBox *mChartTransparentBackground;
    QGroupBox *mTextStatisticsGroup;
    QComboBox *mTextDigit;
    QComboBox *mTextDigitPosition;
    QCheckBox *mTextShowDigit;
    QCheckBox *mTextShadow;
    QCheckBox *mTextUseBits;
    ColorButton *mTextDigitColor;
    ColorButton *mTextUploadColor;
    ColorButton *mTextDownloadColor;
    ColorButton *mTextBackgroundColor;
    QCheckBox *mTextTransparentBackground;
    QPushButton *mTextFontButton;
    QLabel *mTextPreview16;
    QLabel *mTextPreview22;
    QFont mSelectedTextFont;
    bool mLoadingOptions = false;
    QString mCurrentItem;
    QString mPendingInterface;
    OptionsMap mConfig;
    QIcon mInterfaceIcon;

private slots:

    void refreshInterfaces();
};

#endif
