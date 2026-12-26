#include "customslider.h"

CustomSlider::CustomSlider(QWidget *parent)
    : QSlider(parent)
{
    this->setMaximum(MaxValue);
}

CustomSlider::~CustomSlider()
{
}

void CustomSlider::SetValueFromMouseEvent(QMouseEvent *ev)
{
    if (width() <= 0)
    {
        return;
    }
    const double pos = qBound(0.0, ev->position().x() / static_cast<double>(width()), 1.0);
    setValue(static_cast<int>(pos * (maximum() - minimum()) + minimum()));
}

void CustomSlider::mousePressEvent(QMouseEvent *ev)
{
    //注意应先调用父类的鼠标点击处理事件，这样可以不影响拖动的情况
    QSlider::mousePressEvent(ev);
    mIsPressed = true;
    SetValueFromMouseEvent(ev);

    emit SigCustomSliderValueChanged();
}

void CustomSlider::mouseReleaseEvent(QMouseEvent *ev)
{
    QSlider::mouseReleaseEvent(ev);

    if (mIsPressed)
    {
        SetValueFromMouseEvent(ev);
        mIsPressed = false;
        emit SigCustomSliderReleased();
    }
}

void CustomSlider::mouseMoveEvent(QMouseEvent *ev)
{
    QSlider::mouseMoveEvent(ev);
    if (mIsPressed)
    {
        SetValueFromMouseEvent(ev);
        emit SigCustomSliderValueChanged();
    }
}
