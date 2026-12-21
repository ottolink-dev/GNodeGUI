/* Copyright (c) 2026 Otto Link. Distributed under the terms of the GNU General
 * Public License. The full license is in the file LICENSE, distributed with
 * this software. */
#pragma once

#include <QWidget>

#include "gnodegui/toolbar_icons.hpp"

namespace gngui
{

/**
 * @class IconButton
 * @brief A widget-based button that renders an IconGlyph directly.
 *
 * Used for overlay toolbar chrome parented to a QGraphicsView so it stays
 * decoupled from scene transforms.
 */
class IconButton : public QWidget
{
  Q_OBJECT

public:
  explicit IconButton(IconGlyph glyph, QWidget *parent = nullptr);

Q_SIGNALS:
  void clicked();

protected:
  void enterEvent(QEnterEvent *event) override;
  void leaveEvent(QEvent *event) override;
  void mousePressEvent(QMouseEvent *event) override;
  void mouseReleaseEvent(QMouseEvent *event) override;
  void paintEvent(QPaintEvent *event) override;

private:
  IconGlyph glyph;
  bool      is_pressed = false;
  float     extra_pen_width = 0.f;
  qreal     opacity_factor = 1.;
};

} // namespace gngui
