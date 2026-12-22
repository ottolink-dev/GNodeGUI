/* Copyright (c) 2024 Otto Link. Distributed under the terms of the GNU General
 * Public License. The full license is in the file LICENSE, distributed with
 * this software. */
#pragma once
#include <functional>
#include <string>
#include <vector>

#include <QColor>
#include <QElapsedTimer>
#include <QEvent>
#include <QGraphicsRectItem>
#include <QIcon>
#include <QPointer>
#include <QString>
#include <QWidget>

#include "nlohmann/json.hpp"

#include "gnodegui/fade.hpp"
#include "gnodegui/graphics_node_geometry.hpp"
#include "gnodegui/node_proxy.hpp"

namespace gngui
{

class GraphicsLink; // forward decl

class GraphicsNode : public QGraphicsRectItem
{
public:
  GraphicsNode(QPointer<NodeProxy> p_proxy, QGraphicsItem *parent = nullptr);
  ~GraphicsNode() override;

  // --- Serialization

  void           json_from(const nlohmann::json &json);
  nlohmann::json json_to() const;

  // --- Getters

  const std::vector<GraphicsLink *> &get_attached_links() const;
  std::string                        get_caption() const;
  std::string                        get_category() const;
  std::vector<std::string>           get_category_splitted(char delimiter = '/') const;
  std::string                        get_data_type(int port_index) const;
  const GraphicsNodeGeometry        &get_geometry() const;
  int                                get_hovered_port_index() const;
  std::string                        get_id() const;
  std::string                        get_main_category() const;
  int                                get_nports() const;
  std::string                        get_port_caption(int port_index) const;
  std::string                        get_port_id(int port_index) const;
  int                                get_port_index(const std::string &id) const;
  PortType                           get_port_type(int port_index) const;
  NodeProxy                         *get_proxy_ref();
  const NodeProxy                   *get_proxy_ref() const;
  QWidget                           *get_widget() const;
  bool                               is_port_available(int port_index) const;

  // --- Setters

  void set_connecting_data_type(const std::string &data_type);
  void set_is_node_pinned(bool new_state);
  void set_is_port_connected(int port_index, GraphicsLink *p_link);
  void set_p_proxy(QPointer<NodeProxy> new_p_proxy);

  void set_widget(QWidget *new_widget, QSize widget_size = QSize());
  void set_widget_visibility(bool is_visible);

  // --- Link bookkeeping (called by GraphicsLink)

  void add_attached_link(GraphicsLink *p_link);
  void remove_attached_link(GraphicsLink *p_link);

  // --- UI

  void refresh_geometry();
  void reset_is_port_hovered();
  void update_geometry();
  void update_port_hover_for_connection(const QPointF      &scene_pos,
                                        const GraphicsNode *source_node,
                                        int                 source_port_index);

  // --- "slots" equivalent
  void on_compute_finished();
  void on_compute_started();
  void on_ports_changed();

  // a short text on a line under the node (none when empty), in the style's
  // footer colour unless one is given
  void set_footer(const QString &text, const QColor &color = QColor());

  // status icons on the bottom-left under the node body
  struct StatusIcon
  {
    QIcon   icon;
    QString tooltip;
  };
  void set_status_icons(const std::vector<StatusIcon> &icons);

  // --- Callbacks - "signals" equivalent
  std::function<void(GraphicsNode *from, int port_index, QPointF scene_pos)>
      connection_dropped;
  std::function<
      void(GraphicsNode *from, int port_from_index, GraphicsNode *to, int port_to_index)>
                                                          connection_finished;
  std::function<void(GraphicsNode *from, int port_index)> connection_started;
  std::function<void(GraphicsNode *from, int port_index)> persistent_connection_started;
  std::function<void(GraphicsLink *link)>                 connection_detached;
  std::function<void(const std::string &id)>              selected;
  std::function<void(const std::string &id)>              deselected;
  std::function<void(const std::string &id, QPointF scene_pos)> right_clicked;
  std::function<void(const std::string &id)>                    double_clicked;

protected:
  // --- Qt methods override

  void hoverEnterEvent(QGraphicsSceneHoverEvent *event) override;
  void hoverLeaveEvent(QGraphicsSceneHoverEvent *event) override;

public:
  std::function<void()> on_hover_enter;
  std::function<void()> on_hover_leave;

protected:
  void     hoverMoveEvent(QGraphicsSceneHoverEvent *event) override;
  QRectF   boundingRect() const override;
  QVariant itemChange(GraphicsItemChange change, const QVariant &value) override;
  void     mouseMoveEvent(QGraphicsSceneMouseEvent *event) override;
  void     mousePressEvent(QGraphicsSceneMouseEvent *event) override;
  void     mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;
  void     mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override;

  virtual void paint(QPainter                       *painter,
                     const QStyleOptionGraphicsItem *option,
                     QWidget                        *widget) override;

private:
  void   connect_proxy_signals();
  void   detach_proxy_widget();
  void   disconnect_proxy_signals();
  QSizeF get_widget_size() const;
  void   update_compute_footer();
  void   update_tooltip();

  // --- Hover state

  bool update_is_port_hovered(QPointF scene_pos);
  void update_links();

  // --- Members

  QPointer<NodeProxy>          p_proxy;
  QMetaObject::Connection      proxy_ports_changed_connection;
  QMetaObject::Connection      proxy_comment_changed_connection;
  GraphicsNodeGeometry         geometry;
  std::string                  current_comment;
  QSizeF                       current_widget_size;
  bool                         is_node_dragged = false;
  bool                         is_node_hovered = false;
  bool                         is_node_pinned = false;
  std::vector<bool>            is_port_hovered;
  std::vector<GraphicsLink *>  connected_link_ref; // indexed by port, owned by GraphViewer
  std::vector<GraphicsLink *>  attached_links;     // adjacency list, owned by GraphViewer
  std::vector<std::string>     known_port_ids;
  bool                         is_node_computing = false;
  QElapsedTimer                compute_clock;   // started with the computation
  qint64                       compute_ms = -1; // last computation, -1 if none
  QString                      footer;          // see set_footer()
  QColor                       footer_color;
  std::vector<QGraphicsItem *> status_icon_items;
  bool                         is_widget_visible = true;
  bool                         has_connection_started = false;
  bool                         is_port_pressed = false;
  GraphicsNode                *node_from = nullptr;
  int                          port_index_from = -1;
  std::string                  data_type_connecting = "";
  QGraphicsProxyWidget        *proxy_widget = nullptr; // owned by this
  QObject                     *widget_resize_filter = nullptr;

  // --- Motion: each is 0 at rest and 1 fully in the state it names, the
  // painter blends between the two looks (durations in Style::Motion)

  qreal port_heat(int port_index) const;
  void  on_appear_tick();

  Fade hover_t{[this]() { this->update(); }};   // pointer over the node
  Fade select_t{[this]() { this->update(); }};  // selected
  Fade compute_t{[this]() { this->update(); }}; // computing
  Fade pin_t{[this]() { this->update(); }};     // pinned
  Fade port_t{[this]() { this->update(); }};    // the port under the pointer
  Fade drag_t{[this]() { this->update(); }};    // dragged, lifts the shadow
  Fade appear_t{[this]() { this->on_appear_tick(); }, 1.};
  int  hot_port = -1;        // the port port_t belongs to
  bool has_appeared = false; // the arrival fade runs once
};

// --- helper

bool is_valid(GraphicsNode *node);
bool is_valid(GraphicsLink *link);

} // namespace gngui
