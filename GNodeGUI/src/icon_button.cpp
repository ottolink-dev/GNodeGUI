/* Copyright (c) 2026 Otto Link. Distributed under the terms of the GNU General
 * Public License. The full license is in the file LICENSE, distributed with
 * this software. */
#include <cmath>
#include <utility>

#include <QGraphicsDropShadowEffect>
#include <QMouseEvent>
#include <QPainter>

#include "gnodegui/icon_button.hpp"

namespace gngui
{

IconButton::IconButton(IconGlyph glyph, QWidget *parent)
    : QWidget(parent), glyph(std::move(glyph))
{
  const int size = static_cast<int>(
      std::ceil(this->glyph.width + 2.f * this->glyph.pen.widthF()));
  this->setFixedSize(size, size);
  this->setToolTip(this->glyph.tooltip);
  this->setCursor(Qt::PointingHandCursor);

  auto *effect = new QGraphicsDropShadowEffect(this);
  effect->setOffset(4, 4);
  effect->setBlurRadius(20);
  effect->setColor(Qt::black);
  this->setGraphicsEffect(effect);
}

void IconButton::enterEvent(QEnterEvent *event)
{
  this->opacity_factor = 0.5;
  this->update();
  QWidget::enterEvent(event);
}

void IconButton::leaveEvent(QEvent *event)
{
  this->opacity_factor = 1.;
  this->extra_pen_width = 0.f;
  this->is_pressed = false;
  this->update();
  QWidget::leaveEvent(event);
}

void IconButton::mousePressEvent(QMouseEvent *event)
{
  if (event->button() == Qt::LeftButton)
  {
    this->is_pressed = true;
    this->extra_pen_width = 1.f;
    this->update();
  }
  QWidget::mousePressEvent(event);
}

void IconButton::mouseReleaseEvent(QMouseEvent *event)
{
  const bool should_emit = this->is_pressed && event->button() == Qt::LeftButton &&
                           this->rect().contains(event->pos());
  this->is_pressed = false;
  this->extra_pen_width = 0.f;
  this->update();

  if (should_emit)
    Q_EMIT this->clicked();

  QWidget::mouseReleaseEvent(event);
}

void IconButton::paintEvent(QPaintEvent *event)
{
  Q_UNUSED(event);

  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setOpacity(this->opacity_factor);

  QPen pen = this->glyph.pen;
  pen.setWidthF(pen.widthF() + this->extra_pen_width);
  painter.setPen(pen);
  painter.setBrush(this->glyph.brush);
  painter.drawPath(this->glyph.path);
}

} // namespace gngui
