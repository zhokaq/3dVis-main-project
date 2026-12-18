#include "doubleslider.hpp"

#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSlider>

#include <algorithm>
#include <cmath>

DoubleSlider::DoubleSlider(const QString& label, double minimum, double maximum, double value,
                           double step, int decimals, QWidget* parent)
    : QWidget(parent), minimum_(minimum), maximum_(maximum), step_(step), decimals_(decimals) {
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    label_ = new QLabel(label, this);
    label_->setMinimumWidth(112);
    layout->addWidget(label_);

    slider_ = new QSlider(Qt::Horizontal, this);
    const int steps = std::max(1, static_cast<int>(std::lround((maximum_ - minimum_) / step_)));
    slider_->setRange(0, steps);
    slider_->setPageStep(std::max(1, steps / 10));
    layout->addWidget(slider_, 1);

    spin_ = new QDoubleSpinBox(this);
    spin_->setDecimals(decimals_);
    spin_->setRange(minimum_, maximum_);
    spin_->setSingleStep(step_);
    spin_->setKeyboardTracking(false);
    spin_->setFixedWidth(76);
    layout->addWidget(spin_);

    setValue(value);

    connect(slider_, &QSlider::valueChanged, this, &DoubleSlider::setFromSlider);
    connect(spin_, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
            &DoubleSlider::setFromSpin);
}

double DoubleSlider::value() const { return spin_->value(); }

void DoubleSlider::setValue(double value) {
    updating_ = true;
    const double clamped = std::clamp(value, minimum_, maximum_);
    const int steps = std::max(1, static_cast<int>(std::lround((maximum_ - minimum_) / step_)));
    const int idx = std::clamp(static_cast<int>(std::lround((clamped - minimum_) / step_)), 0,
                               steps);
    const double snapped = std::clamp(minimum_ + idx * step_, minimum_, maximum_);
    {
        QSignalBlocker blockSlider(slider_);
        QSignalBlocker blockSpin(spin_);
        slider_->setValue(idx);
        spin_->setValue(snapped);
    }
    updating_ = false;
}

void DoubleSlider::setFromSlider(int sliderValue) {
    if (updating_) return;
    const double v = std::clamp(minimum_ + sliderValue * step_, minimum_, maximum_);
    {
        QSignalBlocker blockSpin(spin_);
        spin_->setValue(v);
    }
    emit valueChanged(spin_->value());
}

void DoubleSlider::setFromSpin(double spinValue) {
    if (updating_) return;
    const int steps = std::max(1, static_cast<int>(std::lround((maximum_ - minimum_) / step_)));
    const int idx =
        std::clamp(static_cast<int>(std::lround((spinValue - minimum_) / step_)), 0, steps);
    {
        QSignalBlocker blockSlider(slider_);
        slider_->setValue(idx);
    }
    emit valueChanged(spin_->value());
}
