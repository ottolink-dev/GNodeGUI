/* Copyright (c) 2024 Otto Link. Distributed under the terms of the GNU General
 * Public License. The full license is in the file LICENSE, distributed with
 * this software. */
#include <algorithm>
#include <cmath>
#include <utility>

#include <QGraphicsScene>
#include <QGraphicsView>
#include <QPainter>
#include <QPainterPath>
#include <QPen>

#include "gnodegui/graphics_link.hpp"
#include "gnodegui/graphics_node.hpp"
#include "gnodegui/logger.hpp"
#include "gnodegui/style.hpp"
#include "gnodegui/utils.hpp"

namespace gngui
{

GraphicsLink::GraphicsLink(QColor color, LinkType link_type, QGraphicsItem *parent)
    : QGraphicsPathItem(parent), color(color), link_type(link_type)
{
  // item flags

  this->setFlag(QGraphicsItem::ItemIsSelectable, true);
  this->setFlag(QGraphicsItem::ItemIsMovable, false);
  this->setAcceptHoverEvents(true);

  if (this->color == QColor(0, 0, 0, 0))
    this->color = GN_STYLE->link.color_default;

  this->setPen(QPen(this->color, GN_STYLE->link.pen_width));
  this->setZValue(-1);
}

GraphicsLink::~GraphicsLink() { this->detach_endnodes(); }

void GraphicsLink::detach_endnodes()
{
  GraphicsNode *out = std::exchange(this->node_out, nullptr);
  GraphicsNode *in = std::exchange(this->node_in, nullptr);
  const int     out_port = std::exchange(this->port_out_index, -1);
  const int     in_port = std::exchange(this->port_in_index, -1);

  if (out)
  {
    out->remove_attached_link(this);
    if (out_port >= 0)
      out->set_is_port_connected(out_port, nullptr);
  }

  if (in)
  {
    in->remove_attached_link(this);
    if (in_port >= 0)
      in->set_is_port_connected(in_port, nullptr);
  }
}

QRectF GraphicsLink::boundingRect() const
{
  // room for the tips and for the widest stroke with its soft underlay
  const qreal m = std::max<qreal>(GN_STYLE->link.port_tip_radius,
                                  0.5 * (std::max(GN_STYLE->link.pen_width_selected,
                                                  GN_STYLE->link.pen_width_hovered) +
                                         GN_STYLE->link.underlay_width) +
                                      1.);
  return this->path().boundingRect().adjusted(-m, -m, m, m);
}

QVariant GraphicsLink::itemChange(GraphicsItemChange change, const QVariant &value)
{
  if (change == QGraphicsItem::ItemSelectedHasChanged)
  {
    if (value.toBool())
      this->select_t.to(1., GN_STYLE->motion.link_select_in_ms);
    else
      this->select_t.to(0., GN_STYLE->motion.link_select_out_ms);
  }

  // a link drawn into a graph someone is looking at fades in, like nodes
  if (change == QGraphicsItem::ItemSceneHasChanged && this->scene() &&
      !std::exchange(this->has_appeared, true))
  {
    const auto views = this->scene()->views();
    if (!views.isEmpty() && views.first() && views.first()->isVisible())
    {
      this->appear_t.set(0.);
      this->appear_t.to(1., GN_STYLE->motion.link_appear_ms);
    }
  }

  return QGraphicsPathItem::itemChange(change, value);
}

void GraphicsLink::hoverEnterEvent(QGraphicsSceneHoverEvent *event)
{
  this->is_link_hovered = true;
  this->hover_t.to(1., GN_STYLE->motion.link_hover_in_ms);
  this->setCursor(Qt::PointingHandCursor);
  this->update();

  QGraphicsPathItem::hoverEnterEvent(event);
}

void GraphicsLink::hoverLeaveEvent(QGraphicsSceneHoverEvent *event)
{
  this->is_link_hovered = false;
  this->hover_t.to(0., GN_STYLE->motion.link_hover_out_ms);
  this->setCursor(Qt::ArrowCursor);
  this->update();

  QGraphicsPathItem::hoverLeaveEvent(event);
}

nlohmann::json GraphicsLink::json_to() const
{
  nlohmann::json json;

  if (is_valid(this->node_out))
  {
    json["node_out_id"] = this->node_out->get_id();
    json["port_out_id"] = this->node_out->get_port_id(this->port_out_index);
  }

  if (is_valid(this->node_in))
  {
    json["node_in_id"] = this->node_in->get_id();
    json["port_in_id"] = this->node_in->get_port_id(this->port_in_index);
  }

  json["link_type"] = this->link_type;

  return json;
}

void GraphicsLink::paint(QPainter                       *painter,
                         const QStyleOptionGraphicsItem *option,
                         QWidget                        *widget)
{
  Q_UNUSED(option);
  Q_UNUSED(widget);

  painter->save();

  // color and width travel between their resting, selected and hovered values
  // (hovered wins over selected, as before)
  const qreal hover = this->hover_t.value();
  const qreal chosen = this->select_t.value();

  const QColor pcolor = blend(this->color, GN_STYLE->link.color_selected, chosen);
  qreal        pwidth = GN_STYLE->link.pen_width +
                 (GN_STYLE->link.pen_width_selected - GN_STYLE->link.pen_width) * chosen;
  pwidth += (GN_STYLE->link.pen_width_hovered - pwidth) * hover;

  // a soft wider stroke under a link that is pointed at or selected, so it
  // stands out of a bundle without changing color
  const qreal lit = std::max(hover, chosen);
  if (lit > 0. && GN_STYLE->link.underlay_alpha > 0.f && this->pen_style == Qt::SolidLine)
  {
    QColor under = pcolor;
    under.setAlphaF(under.alphaF() * GN_STYLE->link.underlay_alpha * lit);
    QPen soft(under, pwidth + GN_STYLE->link.underlay_width);
    soft.setCapStyle(Qt::RoundCap);
    painter->setPen(soft);
    painter->setBrush(Qt::NoBrush);
    painter->drawPath(this->path());
  }

  // link
  QPen pen(pcolor);
  pen.setWidthF(pwidth); // widths are fractional: 1.5 is not 1
  pen.setStyle(this->pen_style);
  pen.setCapStyle(Qt::RoundCap);
  painter->setPen(pen);
  painter->setBrush(Qt::NoBrush);

  // draw path
  painter->drawPath(this->path());

  // port tips
  if (this->path().elementCount() > 0)
  {
    QPointF start_point = this->path().elementAt(0);
    QPointF end_point = this->path().elementAt(this->path().elementCount() - 1);

    painter->setBrush(pcolor);
    painter->drawEllipse(start_point,
                         GN_STYLE->link.port_tip_radius,
                         GN_STYLE->link.port_tip_radius);
    painter->drawEllipse(end_point,
                         GN_STYLE->link.port_tip_radius,
                         GN_STYLE->link.port_tip_radius);
  }

  painter->restore();
}

void GraphicsLink::set_endnodes(GraphicsNode *from,
                                int           port_from_index,
                                GraphicsNode *to,
                                int           port_to_index)
{
  this->detach_endnodes();

  if (!from || !to)
  {
    Logger::log()->warn("GraphicsLink::set_endnodes: invalid nodes provided.");
    return;
  }

  // put the ports in the right order (from output to input)
  if (from->get_port_type(port_from_index) == PortType::Output)
  {
    this->node_out = from;
    this->port_out_index = port_from_index;
    this->node_in = to;
    this->port_in_index = port_to_index;
  }
  else
  {
    this->node_in = from;
    this->port_in_index = port_from_index;
    this->node_out = to;
    this->port_out_index = port_to_index;
  }

  this->node_out->add_attached_link(this);
  if (this->node_in != this->node_out)
    this->node_in->add_attached_link(this);
}

void GraphicsLink::set_endpoints(const QPointF &start_point, const QPointF &end_point)
{
  QPainterPath new_path(start_point);

  if (this->link_type == LinkType::BROKEN_LINE)
  {
    float dx = std::copysign(20.f, end_point.x() - start_point.x());
    new_path.lineTo(QPointF(start_point.x() + dx, start_point.y()));
    new_path.lineTo(QPointF(end_point.x() - dx, end_point.y()));
    new_path.lineTo(end_point);
  }
  else if (this->link_type == LinkType::CIRCUIT)
  {
    QPointF mid_point = 0.5f * (start_point + end_point);
    new_path.lineTo(QPointF(mid_point.x(), start_point.y()));
    new_path.lineTo(QPointF(mid_point.x(), end_point.y()));
    new_path.lineTo(end_point);
  }
  else if (this->link_type == LinkType::CUBIC)
  {
    float   dx = std::abs(end_point.x() - start_point.x()) * GN_STYLE->link.curvature;
    QPointF control_point1(start_point.x() + dx, start_point.y());
    QPointF control_point2(end_point.x() - dx, end_point.y());
    new_path.cubicTo(control_point1, control_point2, end_point);
  }
  else if (this->link_type == LinkType::DEPORTED)
  {
    QPointF mid_point = QPointF(0.5f * (start_point.x() + end_point.x()),
                                start_point.y());
    new_path.lineTo(mid_point);

    float   dx = std::abs(end_point.x() - mid_point.x()) * GN_STYLE->link.curvature;
    QPointF control_point1(mid_point.x() + dx, mid_point.y());
    QPointF control_point2(end_point.x() - dx, end_point.y());
    new_path.cubicTo(control_point1, control_point2, end_point);
  }
  else if (this->link_type == LinkType::LINEAR)
  {
    new_path.lineTo(end_point);
  }
  else if (this->link_type == LinkType::QUADRATIC)
  {
    QPointF control_point((start_point.x() + end_point.x()) * 0.5f,
                          std::min(start_point.y(), end_point.y()) - 20.f);
    new_path.quadTo(control_point, end_point);
  }
  else if (this->link_type == LinkType::JAGGED)
  {
    int segments = 6; // number of zig-zag segments
    for (int i = 1; i <= segments; ++i)
    {
      float t = float(i) / segments;
      float x = start_point.x() + t * (end_point.x() - start_point.x());
      float y = start_point.y() + t * (end_point.y() - start_point.y()) +
                ((i % 2 == 0) ? -10.f : 10.f); // alternate up/down
      new_path.lineTo(QPointF(x, y));
    }
    new_path.lineTo(end_point);
  }

  this->setPath(new_path);
}

void GraphicsLink::set_link_type(LinkType new_link_type)
{
  this->link_type = new_link_type;
  this->update_path();
}

void GraphicsLink::set_pen_style(Qt::PenStyle new_pen_style)
{
  this->pen_style = new_pen_style;
  this->update();
}

void GraphicsLink::set_port_in_index(int new_index) { this->port_in_index = new_index; }

void GraphicsLink::set_port_out_index(int new_index) { this->port_out_index = new_index; }

QPainterPath GraphicsLink::shape() const
{
  QPainterPathStroker stroker;
  stroker.setWidth(40);
  return stroker.createStroke(path());
}

LinkType GraphicsLink::next_link_type(LinkType current)
{
  auto it = std::find(link_types.begin(), link_types.end(), current);
  if (it == link_types.end())
    return link_types.front();

  const size_t index = (std::distance(link_types.begin(), it) + 1) % link_types.size();
  return link_types[index];
}

LinkType GraphicsLink::toggle_link_type()
{
  const LinkType next = GraphicsLink::next_link_type(this->link_type);
  this->set_link_type(next);
  return next;
}

void GraphicsLink::update_path()
{
  // update path (only established ones, not the temporary one)
  if (is_valid(this->node_out) && is_valid(this->node_in))
  {
    const auto &out_rects = this->node_out->get_geometry().port_rects;
    const auto &in_rects = this->node_in->get_geometry().port_rects;

    if (this->port_out_index < 0 ||
        this->port_out_index >= static_cast<int>(out_rects.size()))
      return;
    if (this->port_in_index < 0 ||
        this->port_in_index >= static_cast<int>(in_rects.size()))
      return;

    const QPointF start_point = this->node_out->scenePos() +
                                out_rects[this->port_out_index].center();
    const QPointF end_point = this->node_in->scenePos() +
                              in_rects[this->port_in_index].center();

    this->set_endpoints(start_point, end_point);
  }

  this->update();
}

void GraphicsLink::update_color()
{
  if (is_valid(this->node_out) && port_out_index >= 0)
  {
    std::string data_type = this->node_out->get_data_type(port_out_index);
    this->color = get_color_from_data_type(data_type);
  }
  else
  {
    this->color = GN_STYLE->link.color_default;
  }

  this->update();
}

} // namespace gngui
