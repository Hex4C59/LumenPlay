#pragma once

#include <QSlider>
#include <QMouseEvent>

class CustomSlider : public QSlider
{
    Q_OBJECT

public:
    static constexpr int MaxValue = 65536;

    CustomSlider(QWidget* parent);
    ~CustomSlider();

    bool isPressed() const { return mIsPressed; }

protected:
    void mousePressEvent(QMouseEvent *ev);//重写QSlider的mousePressEvent事件
    void mouseReleaseEvent(QMouseEvent *ev);
    void mouseMoveEvent(QMouseEvent *ev);
signals:
    void SigCustomSliderValueChanged();//拖拽或点击引起值变化时触发
    void SigCustomSliderReleased();//鼠标松开确认新位置时触发

private:
    void SetValueFromMouseEvent(QMouseEvent *ev);

    bool mIsPressed = false;
};
