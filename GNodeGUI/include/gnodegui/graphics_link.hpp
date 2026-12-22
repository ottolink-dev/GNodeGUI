/* Copyright (c) 2024 Otto Link. Distributed under the terms of the GNU General
 * Public License. The full license is in the file LICENSE, distributed with
 * this software. */
#pragma once
#include <array>

#include <QColor>
#include <QGraphicsPathItem>
#include <QPointF>

#include "nlohmann/json.hpp"

#include "gnodegui/fade.hpp"

namespace gngui
{

class GraphicsNode; // forward decl

enum class LinkType
{
  BROKEN_LINE,
  CIRCUIT,
  CUBIC,
  DEPORTED,
  LINEAR,
  QUADRATIC,
  JAGGED
};

class GraphicsLink : public QGraphicsPathItem
{
public:
  GraphicsLink(QColor         color = QColor(0, 0, 0, 0),
               LinkType       link_type = LinkType::CUBIC,
               QGraphicsItem *parent = nullptr);
  ~GraphicsLink() override;

  // --- Serialization

  nlohmann::json json_to() const;

  // --- Getters

  GraphicsNode       *get_node_out() { return this->node_out; }
  const GraphicsNode *get_node_out() const { return this->node_out; }
  GraphicsNode       *get_node_in() { return this->node_in; }
  const GraphicsNode *get_node_in() const { return this->node_in; }
  int                 get_port_out_index() const { return this->port_out_index; }
  int                 get_port_in_index() const { return this->port_in_index; }
  LinkType            get_link_type() const { return this->link_type; }

  // --- Node / Link Management
  void     detach_endnodes();
  void     set_endnodes(GraphicsNode *from,
                        int           port_from_index,
                        GraphicsNode *to,
                        int           port_to_index);
  void     set_endpoints(const QPointF &start_point, const QPointF &end_point);
  void     set_link_type(LinkType new_link_type);
  void     set_pen_style(Qt::PenStyle new_pen_style);
  void     set_port_in_index(int new_index);
  void     set_port_out_index(int new_index);
  LinkType toggle_link_type();
  void     update_path();
  void     update_color();

  static LinkType next_link_type(LinkType current);

protected:
  // --- QGraphicsItem overrides

  QRectF       boundingRect() const override;
  QVariant     itemChange(GraphicsItemChange change, const QVariant &value) override;
  void         hoverEnterEvent(QGraphicsSceneHoverEvent *event) override;
  void         hoverLeaveEvent(QGraphicsSceneHoverEvent *event) override;
  void         paint(QPainter                       *painter,
                     const QStyleOptionGraphicsItem *option,
                     QWidget                        *widget) override;
  QPainterPath shape() const override;

private:
  // --- Members

  static constexpr std::array<LinkType, 7> link_types = {LinkType::BROKEN_LINE,
                                                         LinkType::CIRCUIT,
                                                         LinkType::CUBIC,
                                                         LinkType::DEPORTED,
                                                         LinkType::LINEAR,
                                                         LinkType::QUADRATIC,
                                                         LinkType::JAGGED};

  // visual properties
  QColor       color;
  LinkType     link_type;
  Qt::PenStyle pen_style = Qt::DashLine;
  bool         is_link_hovered = false;

  // motion, 0 at rest and 1 fully in the state named (see Style::Motion)
  Fade hover_t{[this]() { this->update(); }};
  Fade select_t{[this]() { this->update(); }};
  Fade appear_t{[this]() { this->setOpacity(this->appear_t.value()); }, 1.};
  bool has_appeared = false; // the arrival fade runs once

  // node endpoints
  GraphicsNode *node_out = nullptr;
  GraphicsNode *node_in = nullptr;
  int           port_out_index = -1;
  int           port_in_index = -1;
};

} // namespace gngui
