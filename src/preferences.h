#ifndef PREFERENCES_H
#define PREFERENCES_H

#include <QDialog>

class QCheckBox;
class QShowEvent;
class QSpinBox;

struct GlobalPreferences {
	static constexpr int DefaultChartHistorySize = 50;
	static constexpr int MinChartHistorySize = 10;
	static constexpr int MaxChartHistorySize = 1000;

	static constexpr int DefaultChartFrameRate = 30;
	static constexpr int MinChartFrameRate = 1;
	static constexpr int MaxChartFrameRate = 240;

	int mChartHistorySize = DefaultChartHistorySize;
	int mChartFrameRate = DefaultChartFrameRate;
	bool mStartOnLogin = false;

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
	QSpinBox *mChartHistorySize;
	QSpinBox *mChartFrameRate;
};

#endif
