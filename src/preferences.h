#ifndef PREFERENCES_H
#define PREFERENCES_H

#include <QDialog>

class QCheckBox;
class QComboBox;
class QShowEvent;
class QSpinBox;

enum class TrayIconOrder {
    Automatic = 0,
    InterfacesFirst = 1,
    StatsFirst = 2,
    PerInterface = 3
};

struct GlobalPreferences {
    static constexpr int DefaultChartHistorySize = 50;
    static constexpr int MinChartHistorySize = 10;
    static constexpr int MaxChartHistorySize = 1000;

    static constexpr int DefaultChartFrameRate = 30;
    static constexpr int MinChartFrameRate = 1;
    static constexpr int MaxChartFrameRate = 240;

    static constexpr int DefaultTrayReorderDelayMs = 100;
    static constexpr int MinTrayReorderDelayMs = 50;
    static constexpr int MaxTrayReorderDelayMs = 999;

    int mChartHistorySize = DefaultChartHistorySize;
    int mChartFrameRate = DefaultChartFrameRate;
    bool mStartOnLogin = false;
    TrayIconOrder mTrayIconOrder = TrayIconOrder::Automatic;
    int mTrayReorderDelayMs = DefaultTrayReorderDelayMs;

    static GlobalPreferences load();
    static bool isAutoStartEnabled();
    static bool setAutoStartEnabled(bool enabled, QString *error = nullptr);
    void save() const;
};

class Preferences final : public QDialog {
Q_OBJECT
public:
    explicit Preferences(QWidget *parent = nullptr);

    GlobalPreferences preferences() const;

signals:
    void applied();

protected:
    void showEvent(QShowEvent *event) override;

private:
    void loadFromSystem();
    void applyChanges();

    QCheckBox *mStartOnLogin;
    QComboBox *mTrayIconOrder;
    QSpinBox *mTrayReorderDelay;
    QSpinBox *mChartHistorySize;
    QSpinBox *mChartFrameRate;
};

#endif
