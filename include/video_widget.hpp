#pragma once

#include <QImage>
#include <QWidget>

class VideoWidget : public QWidget {
public:
    VideoWidget(QWidget *parent = 0);
    void setImage(const QImage &newImage);
    QSize sizeHint() const;

protected:
    void paintEvent(QPaintEvent *event);

private:
    QImage image;
};
