#pragma once

#include <QWidget>

class QDoubleSpinBox;
class QLabel;
class QSlider;

// A labeled slider synchronized with a numeric spin box.
class DoubleSlider : public QWidget {
    Q_OBJECT
public:
    DoubleSlider(const QString& label, double minimum, double maximum, double value,
                 double step = 0.01, int decimals = 2, QWidget* parent = nullptr);

    double value() const;
    void setValue(double value);

signals:
    void valueChanged(double value);

private:
    void setFromSlider(int sliderValue);
    void setFromSpin(double spinValue);

    double minimum_ = 0.0;
    double maximum_ = 1.0;
    double step_ = 0.01;
    int decimals_ = 2;
    bool updating_ = false;

    QLabel* label_ = nullptr;
    QSlider* slider_ = nullptr;
    QDoubleSpinBox* spin_ = nullptr;
};
