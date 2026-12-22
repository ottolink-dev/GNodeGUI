/* Copyright (c) 2026 Otto Link. Distributed under the terms of the GNU General
 * Public License. The full license is in the file LICENSE, distributed with
 * this software. */
#include <cmath>
#include <numbers>

#include "gnodegui/toolbar_icons.hpp"

namespace gngui
{

IconGlyph make_toolbar_icon_glyph(ToolbarIconKind kind,
                                  float           width,
                                  const QColor   &color,
                                  float           pen_width)
{
  IconGlyph glyph;
  glyph.width = width;
  glyph.pen = QPen(color);
  glyph.pen.setWidthF(pen_width);
  glyph.pen.setCapStyle(Qt::RoundCap);

  QPainterPath &path = glyph.path;
  const float   lm = 0.5f * width;

  switch (kind)
  {
  case ToolbarIconKind::ClearAll:
  {
    const float  dx = 0.2f * width;
    const QRectF rect(0.f, 0.f, width, width);
    path.addRoundedRect(rect, 0.2f * width, 0.2f * width);
    path.moveTo(lm - dx, lm - dx);
    path.lineTo(lm + dx, lm + dx);
    path.moveTo(lm - dx, lm + dx);
    path.lineTo(lm + dx, lm - dx);
    glyph.tooltip = QStringLiteral("Clear all");
    break;
  }

  case ToolbarIconKind::Dots:
  {
    const float  radius = 0.07f * width;
    const float  dx = width / 4.f;
    const QRectF rect(0.f, 0.f, width, width);
    glyph.brush = QBrush(color);
    path.addRoundedRect(rect, 0.05f * width, 0.05f * width);
    path.addEllipse(QPointF(dx, lm), radius, radius);
    path.addEllipse(QPointF(2.f * dx, lm), radius, radius);
    path.addEllipse(QPointF(3.f * dx, lm), radius, radius);
    glyph.tooltip = QStringLiteral("More...");
    break;
  }

  case ToolbarIconKind::FitContent:
  {
    const float  lx = 0.4f * width;
    const float  dx = 0.5f * (width - lx);
    const float  dm = 0.3f * lx;
    const QRectF rect(dx, dx, lx, lx);
    path.addRoundedRect(rect, 0.05f * width, 0.05f * width);
    path.moveTo(lm - dm, dm);
    path.lineTo(lm, 0.f);
    path.lineTo(lm + dm, dm);
    path.moveTo(dm, lm - dm);
    path.lineTo(0.f, lm);
    path.lineTo(dm, lm + dm);
    path.moveTo(lm - dm, width - dm);
    path.lineTo(lm, width);
    path.lineTo(lm + dm, width - dm);
    path.moveTo(width - dm, lm - dm);
    path.lineTo(width, lm);
    path.lineTo(width - dm, lm + dm);
    glyph.tooltip = QStringLiteral("Fit content");
    break;
  }

  case ToolbarIconKind::Group:
  {
    const float  dx = 0.15f * width;
    const float  lx = 0.3f * width;
    const QRectF rect(0.f, 0.f, width, width);
    path.addRoundedRect(rect, 0.2f * width, 0.2f * width);
    path.addRect(QRectF(dx, dx, lx, lx));
    path.addRect(QRectF(width - dx - lx, dx, lx, lx));
    path.addRect(QRectF(dx, width - dx - lx, lx, lx));
    glyph.tooltip = QStringLiteral("Group");
    break;
  }

  case ToolbarIconKind::Import:
  {
    const float  dx = 0.15f * width;
    const QRectF rect(0.f, 0.f, width, width);
    path.addRoundedRect(rect, 0.05f * width, 0.05f * width);
    path.moveTo(lm - dx, lm - dx);
    path.lineTo(lm + dx, lm);
    path.moveTo(lm - dx, lm + dx);
    path.lineTo(lm + dx, lm);
    glyph.tooltip = QStringLiteral("Import");
    break;
  }

  case ToolbarIconKind::LinkType:
  {
    const float  dx = 0.2f * width;
    const QRectF rect(0.f, 0.f, width, width);
    path.addRoundedRect(rect, 0.2f * width, 0.2f * width);
    path.moveTo(dx, lm);
    path.lineTo(2.f * dx, lm);
    path.lineTo(width - 2.f * dx, dx);
    path.lineTo(width - dx, dx);
    path.moveTo(dx, lm);
    path.lineTo(2.f * dx, lm);
    path.lineTo(width - 2.f * dx, width - dx);
    path.lineTo(width - dx, width - dx);
    glyph.tooltip = QStringLiteral("Toggle link type");
    break;
  }

  case ToolbarIconKind::Load:
  {
    const float dx = 0.1f * width;
    path.moveTo(0.f, width - dx);
    path.lineTo(0.f, width);
    path.lineTo(width, width);
    path.lineTo(width, width - dx);
    path.moveTo(lm, width - 2.f * dx);
    path.lineTo(lm, lm - dx);
    path.lineTo(lm + 2.f * dx, lm + dx);
    path.moveTo(lm, lm - dx);
    path.lineTo(lm - 2.f * dx, lm + dx);
    path.moveTo(dx, 2.f * dx);
    path.lineTo(width - dx, 2.f * dx);
    glyph.tooltip = QStringLiteral("Load");
    break;
  }

  case ToolbarIconKind::New:
  {
    const float  dx = 0.15f * width;
    const QRectF rect(0.f, 0.f, width, width);
    path.addRoundedRect(rect, 0.05f * width, 0.05f * width);
    path.moveTo(lm - dx, lm);
    path.lineTo(lm + dx, lm);
    path.moveTo(lm, lm - dx);
    path.lineTo(lm, lm + dx);
    glyph.tooltip = QStringLiteral("New");
    break;
  }

  case ToolbarIconKind::Reload:
  {
    const float  padding = 0.15f * width;
    const float  radius = 0.5f * width - padding;
    const QRectF circle_rect(padding, padding, 2.f * radius, 2.f * radius);
    const float  angle = 20.f;
    path.arcMoveTo(circle_rect, angle);
    path.arcTo(circle_rect, angle, 360.f - 2.f * angle);

    const float  arrow_size = 0.4f * radius;
    QPainterPath arrow_head;
    arrow_head.arcMoveTo(circle_rect, angle);
    QPointF pos = arrow_head.currentPosition();
    pos += QPointF(0.25f * pen_width, 0.25f * pen_width);

    const float alpha = (45.f - angle - 8.f) / 180.f * std::numbers::pi_v<float>;
    const float ca = arrow_size * std::cos(alpha);
    const float sa = arrow_size * std::sin(alpha);
    arrow_head.moveTo(pos.x() - ca, pos.y() - sa);
    arrow_head.lineTo(pos.x(), pos.y());
    arrow_head.lineTo(pos.x() + sa, pos.y() - ca);
    path.addPath(arrow_head);
    glyph.tooltip = QStringLiteral("Reload");
    break;
  }

  case ToolbarIconKind::Save:
  {
    const float dx = 0.1f * width;
    path.moveTo(0.f, width - dx);
    path.lineTo(0.f, width);
    path.lineTo(width, width);
    path.lineTo(width, width - dx);
    path.moveTo(lm, lm - dx);
    path.lineTo(lm, width - 2.f * dx);
    path.lineTo(lm + 2.f * dx, width - 4.f * dx);
    path.moveTo(lm, width - 2.f * dx);
    path.lineTo(lm - 2.f * dx, width - 4.f * dx);
    path.moveTo(dx, width - dx);
    path.lineTo(width - dx, width - dx);
    glyph.tooltip = QStringLiteral("Save as");
    break;
  }

  case ToolbarIconKind::Screenshot:
  {
    const QRectF rect(0.f, 0.f, width, width);
    path.addRoundedRect(rect, 0.2f * width, 0.2f * width);
    path.addEllipse(rect.center(), 0.2f * width, 0.2f * width);
    glyph.tooltip = QStringLiteral("Screenshot");
    break;
  }

  case ToolbarIconKind::SelectAll:
  {
    glyph.pen.setStyle(Qt::DashLine);
    const QRectF rect(0.f, 0.f, width, width);
    path.addRoundedRect(rect, 0.2f * width, 0.2f * width);
    glyph.tooltip = QStringLiteral("Select all");
    break;
  }

  case ToolbarIconKind::Viewport:
  {
    const float dx = 0.3f * width;
    const float angle = 30.f / 180.f * std::numbers::pi_v<float>;
    const float ca = std::cos(angle);
    const float sa = std::sin(angle);
    const float ratio = 0.5f;

    path.moveTo(lm, lm);
    path.lineTo(lm, lm + dx);
    path.moveTo(lm, lm);
    path.lineTo(lm + dx * ca, lm - dx * sa);
    path.moveTo(lm, lm);
    path.lineTo(lm - dx * ca, lm - dx * sa);

    path.lineTo(lm, lm - dx * ca);
    path.lineTo(lm + dx * ca, lm - dx * sa);
    path.lineTo(lm + dx * ca, lm - dx * sa + dx);
    path.lineTo(lm, lm + dx);
    path.lineTo(lm - dx * ca, lm - dx * sa + dx);
    path.lineTo(lm - dx * ca, lm - dx * sa);
    path.lineTo(lm, lm - dx * ca);

    path.moveTo(lm, 0.f);
    path.lineTo(lm, lm - ratio * dx * ca);
    path.moveTo(lm + ratio * dx * ca, lm + ratio * dx * sa);
    path.lineTo(lm + (1.f + ratio) * dx * ca, lm + (1.f + ratio) * dx * sa);
    path.moveTo(lm - ratio * dx * ca, lm + ratio * dx * sa);
    path.lineTo(lm - (1.f + ratio) * dx * ca, lm + (1.f + ratio) * dx * sa);

    path.translate(0.f, 0.1f * width);
    path.addRoundedRect(QRectF(0.f, 0.f, width, width), 0.05f * width, 0.05f * width);
    glyph.tooltip = QStringLiteral("Viewport");
    break;
  }
  }

  return glyph;
}

} // namespace gngui
