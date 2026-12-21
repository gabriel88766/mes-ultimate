#include "video_widget.hpp"

#include <QPainter>
#include <QPaintEvent>

VideoWidget::VideoWidget(QWidget *parent) : QWidget(parent) {
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent);
}

void VideoWidget::setImage(const QImage &newImage) {
    image = newImage;
    update();
}

QSize VideoWidget::sizeHint() const {
    return QSize(768, 720);
}

void VideoWidget::paintEvent(QPaintEvent *event) {
    (void)event;
    QPainter painter(this);
    painter.fillRect(rect(), Qt::black);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
    if (image.isNull()) {
        return;
    }
    int width = this->width();
    int height = this->height();
    int scaleX = width / image.width();
    int scaleY = height / image.height();
    int scale = scaleX < scaleY ? scaleX : scaleY;
    if (scale < 1) {
        scale = 1;
    }
    int drawWidth = image.width() * scale;
    int drawHeight = image.height() * scale;
    QRect target((width - drawWidth) / 2, (height - drawHeight) / 2, drawWidth, drawHeight);
    painter.drawImage(target, image);
}
