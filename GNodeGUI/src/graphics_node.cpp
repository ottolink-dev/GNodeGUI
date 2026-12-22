/* Copyright (c) 2024 Otto Link. Distributed under the terms of the GNU General
 * Public License. The full license is in the file LICENSE, distributed with
 * this software. */
#include <algorithm>
#include <utility>

#include <QApplication>
#include <QGraphicsPixmapItem>
#include <QGraphicsProxyWidget>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QPainter>
#include <QStyleOptionGraphicsItem>

#include "gnodegui/graphics_link.hpp"
#include "gnodegui/graphics_node.hpp"
#include "gnodegui/logger.hpp"
#include "gnodegui/style.hpp"
#include "gnodegui/utils.hpp"

namespace gngui
{

namespace
{

constexpr int   status_icon_size = 16;
constexpr float status_icon_step = 18.f;
constexpr float status_icon_half_height = 8.f;

class WidgetResizeFilter : public QObject
{
public:
  explicit WidgetResizeFilter(GraphicsNode *owner, QObject *parent = nullptr)
      : QObject(parent), owner(owner)
  {
  }

  void clear_owner() { this->owner = nullptr; }

protected:
  bool eventFilter(QObject *watched, QEvent *event) override
  {
    if (this->owner && (event->type() == QEvent::Resize ||
                        event->type() == QEvent::Show ||
                        event->type() == QEvent::Hide))
    {
      this->owner->refresh_geometry();
    }

    return QObject::eventFilter(watched, event);
  }

private:
  GraphicsNode *owner;
};

} // namespace

GraphicsNode::GraphicsNode(QPointer<NodeProxy> p_proxy, QGraphicsItem *parent)
    : QGraphicsRectItem(parent), p_proxy(p_proxy)
{
  if (!this->p_proxy)
  {
    Logger::log()->error("GraphicsNode::GraphicsNode: input p_proxy is nullptr");
    return;
  }

  // item flags
  this->setFlag(QGraphicsItem::ItemIsSelectable, true);
  this->setFlag(QGraphicsItem::ItemIsMovable, true);
  this->setFlag(QGraphicsItem::ItemDoesntPropagateOpacityToChildren, false);
  this->setFlag(QGraphicsItem::ItemIsFocusable, true);
  this->setFlag(QGraphicsItem::ItemClipsChildrenToShape, false);
  this->setFlag(QGraphicsItem::ItemSendsScenePositionChanges, true);

  this->setAcceptHoverEvents(true);
  this->setOpacity(1.f);
  this->setZValue(0);

  this->update_tooltip();

  // initialize port states
  this->is_port_hovered.resize(this->get_nports(), false);
  this->connected_link_ref.resize(this->get_nports(), nullptr);

  // geometry
  this->update_geometry();

  // connect proxy signals
  this->connect_proxy_signals();
}

GraphicsNode::~GraphicsNode()
{
  Logger::log()->debug("GraphicsNode::~GraphicsNode: {}", this->get_id());

  // disconnect before tearing down so a surviving NodeProxy cannot call into this
  this->disconnect_proxy_signals();

  // stop interactions
  this->setEnabled(false);
  this->setAcceptHoverEvents(false);
  this->setAcceptedMouseButtons(Qt::NoButton);

  // detach all incident links so ~GraphicsLink never dereferences a destroyed node
  auto links_copy = this->attached_links;
  for (GraphicsLink *p_link : links_copy)
    p_link->detach_endnodes();

  // destroy proxy widget and its owned QWidget safely
  this->detach_proxy_widget();
}

void GraphicsNode::add_attached_link(GraphicsLink *p_link)
{
  if (!p_link)
    return;

  if (std::find(this->attached_links.begin(), this->attached_links.end(), p_link) ==
      this->attached_links.end())
  {
    this->attached_links.push_back(p_link);
  }
}

void GraphicsNode::connect_proxy_signals()
{
  if (!this->p_proxy)
    return;

  this->proxy_ports_changed_connection = QObject::connect(this->p_proxy.data(),
                                                          &NodeProxy::ports_changed,
                                                          [this]()
                                                          { this->on_ports_changed(); });

  this->proxy_comment_changed_connection = QObject::connect(
      this->p_proxy.data(),
      &NodeProxy::comment_changed,
      [this]() { this->refresh_geometry(); });
}

void GraphicsNode::detach_proxy_widget()
{
  if (!this->proxy_widget)
    return;

  QGraphicsProxyWidget *old_proxy = std::exchange(this->proxy_widget, nullptr);
  QWidget              *old_widget = old_proxy->widget();

  if (this->widget_resize_filter)
  {
    static_cast<WidgetResizeFilter *>(this->widget_resize_filter)->clear_owner();
    if (old_widget)
      old_widget->removeEventFilter(this->widget_resize_filter);
    this->widget_resize_filter = nullptr;
  }

  old_proxy->setWidget(nullptr);
  old_proxy->setVisible(false);
  old_proxy->setParentItem(nullptr);
  if (old_proxy->scene())
    old_proxy->scene()->removeItem(old_proxy);

  if (old_widget)
    old_widget->deleteLater();
  old_proxy->deleteLater();
}

void GraphicsNode::disconnect_proxy_signals()
{
  if (this->proxy_ports_changed_connection)
    QObject::disconnect(this->proxy_ports_changed_connection);
  if (this->proxy_comment_changed_connection)
    QObject::disconnect(this->proxy_comment_changed_connection);
}

const std::vector<GraphicsLink *> &GraphicsNode::get_attached_links() const
{
  return this->attached_links;
}

std::string GraphicsNode::get_caption() const
{
  if (!this->p_proxy)
    return std::string();

  return this->p_proxy->get_caption();
}

std::string GraphicsNode::get_category() const
{
  if (!this->p_proxy)
    return std::string();

  return this->p_proxy->get_category();
}

std::vector<std::string> GraphicsNode::get_category_splitted(char delimiter) const
{
  return split_string(this->get_category(), delimiter);
}

std::string GraphicsNode::get_data_type(int port_index) const
{
  if (!this->p_proxy)
    return std::string();

  return this->p_proxy->get_data_type(port_index);
}

const GraphicsNodeGeometry &GraphicsNode::get_geometry() const { return this->geometry; }

int GraphicsNode::get_hovered_port_index() const
{
  auto it = std::find(this->is_port_hovered.begin(), this->is_port_hovered.end(), true);

  // if found, calculate the index; otherwise, return -1
  if (it != this->is_port_hovered.end())
  {
    int index = std::distance(this->is_port_hovered.begin(), it);
    return index;
  }
  else
    return -1;
}

std::string GraphicsNode::get_id() const
{
  if (!this->p_proxy)
    return std::string();

  return this->p_proxy->get_id();
}

std::string GraphicsNode::get_main_category() const
{
  const std::string node_category = this->get_category();
  const size_t      pos = node_category.find('/');
  return pos == std::string::npos ? node_category : node_category.substr(0, pos);
}

int GraphicsNode::get_nports() const
{
  if (!this->p_proxy)
    return 0;

  return this->p_proxy->get_nports();
}

std::string GraphicsNode::get_port_caption(int port_index) const
{
  if (!this->p_proxy)
    return std::string();

  return this->p_proxy->get_port_caption(port_index);
}

std::string GraphicsNode::get_port_id(int port_index) const
{
  if (!this->p_proxy)
    return std::string();

  return this->p_proxy->get_port_id(port_index);
}

int GraphicsNode::get_port_index(const std::string &id) const
{
  for (int k = 0; k < this->get_nports(); k++)
    if (this->get_port_id(k) == id)
      return k;

  return -1;
}

PortType GraphicsNode::get_port_type(int port_index) const
{
  if (!this->p_proxy)
    return PortType::Output;

  return this->p_proxy->get_port_type(port_index);
}

NodeProxy *GraphicsNode::get_proxy_ref() { return this->p_proxy; }

const NodeProxy *GraphicsNode::get_proxy_ref() const { return this->p_proxy; }

QSizeF GraphicsNode::get_widget_size() const
{
  if (this->proxy_widget && this->is_widget_visible)
  {
    if (QWidget *widget = this->proxy_widget->widget())
    {
      if (widget->isVisible())
        return widget->size();
    }
  }

  return QSizeF(0.f, 0.f);
}

void GraphicsNode::hoverEnterEvent(QGraphicsSceneHoverEvent *event)
{
  this->is_node_hovered = true;
  this->hover_t.to(1., GN_STYLE->motion.node_hover_in_ms);
  this->update();
  if (this->on_hover_enter)
    this->on_hover_enter();

  QGraphicsRectItem::hoverEnterEvent(event);
}

void GraphicsNode::hoverLeaveEvent(QGraphicsSceneHoverEvent *event)
{
  this->is_node_hovered = false;
  this->reset_is_port_hovered();
  this->hover_t.to(0., GN_STYLE->motion.node_hover_out_ms);
  this->setCursor(Qt::ArrowCursor);
  this->update();
  if (this->on_hover_leave)
    this->on_hover_leave();

  QGraphicsRectItem::hoverLeaveEvent(event);
}

void GraphicsNode::hoverMoveEvent(QGraphicsSceneHoverEvent *event)
{
  QPointF pos = event->pos();
  QPointF scene_pos = this->mapToScene(pos);
  QPointF item_pos = scene_pos - this->scenePos();

  if (this->update_is_port_hovered(item_pos))
    this->update();

  QGraphicsRectItem::hoverMoveEvent(event);
}

bool GraphicsNode::is_port_available(int port_index) const
{
  if (port_index < 0 || port_index >= this->get_nports())
    return false;

  if (this->get_port_type(port_index) == PortType::Output)
    return true;

  if (port_index < static_cast<int>(this->connected_link_ref.size()))
    return !this->connected_link_ref[port_index];

  return true;
}

QVariant GraphicsNode::itemChange(GraphicsItemChange change, const QVariant &value)
{
  if (change == QGraphicsItem::ItemSelectedHasChanged)
  {
    const bool new_selection_state = value.toBool();

    // the ring lands decelerating and lets go a little faster
    if (new_selection_state)
      this->select_t.to(1., GN_STYLE->motion.node_select_in_ms, QEasingCurve::OutCubic);
    else
      this->select_t.to(0., GN_STYLE->motion.node_select_out_ms, QEasingCurve::OutCubic);

    if (new_selection_state)
    {
      if (this->selected)
        this->selected(this->get_id());
    }
    else
    {
      if (this->deselected)
        this->deselected(this->get_id());
    }
  }

  if (change == QGraphicsItem::ItemPositionHasChanged)
  {
    this->update_links();
  }

  // a node added to a graph someone is looking at fades in rather than
  // popping onto the canvas; a graph built while no view shows it (start-up,
  // a headless render) is simply there
  if (change == QGraphicsItem::ItemSceneHasChanged && this->scene() &&
      !std::exchange(this->has_appeared, true))
  {
    const auto views = this->scene()->views();
    if (!views.isEmpty() && views.first() && views.first()->isVisible())
    {
      this->appear_t.set(0.);
      this->appear_t.to(1., GN_STYLE->motion.node_appear_ms);
    }
  }

  return QGraphicsItem::itemChange(change, value);
}

void GraphicsNode::json_from(const nlohmann::json &json)
{
  bool widget_visible = this->is_widget_visible;
  json_safe_get(json, "is_widget_visible", widget_visible);
  this->set_widget_visibility(widget_visible);

  json_safe_get(json, "is_node_pinned", this->is_node_pinned);
  this->pin_t.set(this->is_node_pinned ? 1. : 0.);

  float x = 0;
  float y = 0;
  json_safe_get(json, "scene_position.x", x);
  json_safe_get(json, "scene_position.y", y);
  this->setPos(QPointF(x, y));
  this->update();
}

nlohmann::json GraphicsNode::json_to() const
{
  nlohmann::json json;

  json["is_widget_visible"] = this->is_widget_visible;
  json["is_node_pinned"] = this->is_node_pinned;
  json["scene_position.x"] = this->scenePos().x();
  json["scene_position.y"] = this->scenePos().y();

  // for info only
  {
    json["id"] = this->get_id();
    json["caption"] = this->get_caption();
  }

  return json;
}

void GraphicsNode::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
{
  // connection-drag target hover is coordinated by GraphViewer without N^2 event filters
  QGraphicsItem::mouseMoveEvent(event);
}

void GraphicsNode::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
  if (event->button() == Qt::LeftButton)
  {
    int hovered_port_index = this->get_hovered_port_index();

    // Ctrl+click on an output selects every link leaving it
    if (hovered_port_index >= 0 && (event->modifiers() & Qt::ControlModifier) &&
        this->get_port_type(hovered_port_index) == PortType::Output && this->scene())
    {
      this->scene()->clearSelection();
      for (GraphicsLink *p_link : this->attached_links)
        if (p_link->get_node_out() == this &&
            p_link->get_port_out_index() == hovered_port_index)
          p_link->setSelected(true);
      this->is_port_pressed = true;
      event->accept();
      return;
    }

    if (hovered_port_index >= 0 && this->is_port_available(hovered_port_index))
    {
      if ((event->modifiers() & Qt::ShiftModifier) && this->persistent_connection_started)
      {
        this->persistent_connection_started(this, hovered_port_index);
        event->accept();
        return;
      }

      Logger::log()->trace("GraphicsNode::mousePressEvent: connection_started {}:{}",
                           this->get_id(),
                           hovered_port_index);

      this->has_connection_started = true;
      this->setFlag(QGraphicsItem::ItemIsMovable, false);
      this->node_from = this;
      this->port_index_from = hovered_port_index;
      this->data_type_connecting = this->get_data_type(hovered_port_index);
      if (this->connection_started)
        this->connection_started(this, hovered_port_index);

      // accepted without the base handler, which would also select the node
      this->is_port_pressed = true;
      event->accept();
      return;
    }
    else if (hovered_port_index >= 0 &&
             this->get_port_type(hovered_port_index) == PortType::Input &&
             hovered_port_index < static_cast<int>(this->connected_link_ref.size()) &&
             this->connected_link_ref[hovered_port_index])
    {
      GraphicsLink *existing_link = this->connected_link_ref[hovered_port_index];
      GraphicsNode *out_node = existing_link->get_node_out();
      int           out_port_index = existing_link->get_port_out_index();

      if (out_node && out_port_index >= 0)
      {
        Logger::log()->trace("GraphicsNode::mousePressEvent: connection_detached {}:{}",
                             this->get_id(),
                             hovered_port_index);

        if (this->connection_detached)
          this->connection_detached(existing_link);

        this->has_connection_started = true;
        this->setFlag(QGraphicsItem::ItemIsMovable, false);
        this->node_from = out_node;
        this->port_index_from = out_port_index;
        this->data_type_connecting = out_node->get_data_type(out_port_index);
        if (this->connection_started)
          this->connection_started(out_node, out_port_index);

        // accepted without the base handler, which would also select the node
        this->is_port_pressed = true;
        event->accept();
        return;
      }
    }
    else
    {
      this->is_node_dragged = true;
      this->drag_t.to(1., GN_STYLE->motion.node_drag_in_ms, QEasingCurve::OutCubic);
    }
  }

  else if (event->button() == Qt::RightButton)
  {
    QPointF pos = event->pos();
    QPointF scene_pos = this->mapToScene(pos);
    if (this->right_clicked)
      this->right_clicked(this->get_id(), scene_pos);
  }

  QGraphicsRectItem::mousePressEvent(event);
}

void GraphicsNode::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
  if (event->button() == Qt::LeftButton)
  {
    if (this->is_node_dragged)
    {
      this->is_node_dragged = false;
      this->drag_t.to(0., GN_STYLE->motion.node_drag_out_ms, QEasingCurve::OutCubic);
    }
    else if (this->has_connection_started)
    {
      GraphicsNode *source_node = this->node_from ? this->node_from : this;
      bool          is_dropped = true;

      if (this->scene())
      {
        const QList<QGraphicsItem *> items_under_mouse = this->scene()->items(
            event->scenePos());

        for (QGraphicsItem *item : items_under_mouse)
        {
          if (GraphicsNode *p_target_node = dynamic_cast<GraphicsNode *>(item))
          {
            const int hovered_port_index = p_target_node->get_hovered_port_index();
            if (hovered_port_index >= 0 && p_target_node != source_node)
            {
              Logger::log()->trace(
                  "GraphicsNode::mouseReleaseEvent: connection_finished {}:{}",
                  p_target_node->get_id(),
                  hovered_port_index);

              if (this->connection_finished)
                this->connection_finished(source_node,
                                          this->port_index_from,
                                          p_target_node,
                                          hovered_port_index);

              is_dropped = false;
              break;
            }
            else
            {
              is_dropped = true;
              break;
            }
          }
        }
      }

      this->reset_is_port_hovered();
      this->data_type_connecting.clear();
      this->update();

      if (is_dropped)
      {
        Logger::log()->trace("GraphicsNode::mouseReleaseEvent connection_dropped {}",
                             source_node->get_id());

        if (this->connection_dropped)
          this->connection_dropped(source_node, this->port_index_from, event->scenePos());
      }

      this->has_connection_started = false;
      this->node_from = nullptr;
      this->setFlag(QGraphicsItem::ItemIsMovable, true);
    }
  }

  // the base handler would select the node when the press was on a port
  if (std::exchange(this->is_port_pressed, false))
    return;

  QGraphicsRectItem::mouseReleaseEvent(event);
}

void GraphicsNode::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event)
{
  if (event->button() == Qt::LeftButton)
  {
    int hovered_port_index = this->get_hovered_port_index();

    if (hovered_port_index >= 0 && this->is_port_available(hovered_port_index) &&
        this->persistent_connection_started)
    {
      // cancel any drag state started by the second click's mousePressEvent
      this->has_connection_started = false;
      this->is_port_pressed = false;
      this->setFlag(QGraphicsItem::ItemIsMovable, true);

      this->persistent_connection_started(this, hovered_port_index);
      event->accept();
      return;
    }

    if (this->double_clicked)
    {
      this->double_clicked(this->get_id());
      event->accept();
      return;
    }
  }

  QGraphicsRectItem::mouseDoubleClickEvent(event);
}

void GraphicsNode::update_compute_footer()
{
  if (GN_STYLE->node.show_compute_time && this->footer.isEmpty() &&
      this->geometry.footer_rect.height() == 0.f)
  {
    this->update_geometry();
  }
}

void GraphicsNode::on_compute_finished()
{
  Logger::log()->trace("GraphicsNode::on_compute_finished, node {}", this->get_caption());
  this->is_node_computing = false;
  this->compute_ms = this->compute_clock.isValid() ? this->compute_clock.elapsed() : -1;
  this->compute_t.to(0., GN_STYLE->motion.node_compute_out_ms, QEasingCurve::OutQuad);

  this->update_compute_footer();
  this->update();
}

void GraphicsNode::on_compute_started()
{
  Logger::log()->trace("GraphicsNode::on_compute_started, node {}", this->get_caption());
  this->is_node_computing = true;
  this->compute_clock.start();
  this->compute_t.to(1., GN_STYLE->motion.node_compute_in_ms);

  this->update_compute_footer();
  this->update();
}

void GraphicsNode::on_ports_changed()
{
  Logger::log()->trace("GraphicsNode::on_ports_changed, node {}", this->get_caption());

  if (!this->p_proxy)
    return;

  // collect existing links attached to this node using previously known port ids
  struct AttachedLinkInfo
  {
    GraphicsLink *link = nullptr;
    bool          is_out = false;
    std::string   port_id;
  };

  std::vector<AttachedLinkInfo> attached_info;

  for (GraphicsLink *p_link : this->attached_links)
  {
    if (p_link->get_node_out() == this)
    {
      const int port_idx = p_link->get_port_out_index();
      if (port_idx >= 0 && port_idx < static_cast<int>(this->known_port_ids.size()))
        attached_info.push_back({p_link, true, this->known_port_ids[port_idx]});
    }

    if (p_link->get_node_in() == this)
    {
      const int port_idx = p_link->get_port_in_index();
      if (port_idx >= 0 && port_idx < static_cast<int>(this->known_port_ids.size()))
        attached_info.push_back({p_link, false, this->known_port_ids[port_idx]});
    }
  }

  // consume renames, rebuild geometry, and clear connected_link_ref cleanly
  const auto renamed_ports = this->p_proxy->consume_port_renames();
  this->update_geometry();
  this->connected_link_ref.assign(this->get_nports(), nullptr);

  struct SurvivingLink
  {
    GraphicsLink *link = nullptr;
    bool          is_out = false;
    int           new_port_index = -1;
  };

  std::vector<SurvivingLink>  surviving_links;
  std::vector<GraphicsLink *> links_to_delete;

  for (const auto &info : attached_info)
  {
    std::string target_port_id = info.port_id;
    if (auto it = renamed_ports.find(info.port_id); it != renamed_ports.end())
      target_port_id = it->second;

    const int new_port_index = this->get_port_index(target_port_id);

    // check if port still exists, has the expected direction, and matches data type
    bool is_valid_port = (new_port_index >= 0);
    if (is_valid_port)
    {
      const PortType expected_type = info.is_out ? PortType::Output : PortType::Input;
      if (this->get_port_type(new_port_index) != expected_type)
      {
        is_valid_port = false;
      }
      else
      {
        GraphicsNode *other_node = info.is_out ? info.link->get_node_in()
                                               : info.link->get_node_out();
        const int     other_port = info.is_out ? info.link->get_port_in_index()
                                               : info.link->get_port_out_index();
        if (other_node &&
            other_node->get_data_type(other_port) != this->get_data_type(new_port_index))
        {
          is_valid_port = false;
        }
      }
    }

    if (is_valid_port)
    {
      surviving_links.push_back({info.link, info.is_out, new_port_index});
    }
    else if (std::find(links_to_delete.begin(), links_to_delete.end(), info.link) ==
             links_to_delete.end())
    {
      links_to_delete.push_back(info.link);
    }
  }

  // delete removed links before assigning surviving ones so stale port indices
  // cannot clobber a surviving link reassigned to the same index
  for (GraphicsLink *link : links_to_delete)
  {
    link->detach_endnodes();
    clean_delete_graphics_item(link);
  }

  for (const auto &entry : surviving_links)
  {
    if (std::find(links_to_delete.begin(), links_to_delete.end(), entry.link) !=
        links_to_delete.end())
      continue;

    if (entry.is_out)
      entry.link->set_port_out_index(entry.new_port_index);
    else
      entry.link->set_port_in_index(entry.new_port_index);

    this->set_is_port_connected(entry.new_port_index, entry.link);
  }

  // refresh curves and visual state
  this->update_links();
  this->update();
}

void GraphicsNode::set_footer(const QString &text, const QColor &color)
{
  if (text == this->footer && color == this->footer_color)
    return;

  // the line comes and goes with the text
  const bool relayout = text.isEmpty() != this->footer.isEmpty();

  this->footer = text;
  this->footer_color = color;
  if (relayout)
    this->update_geometry();
  this->update();
}

void GraphicsNode::set_status_icons(const std::vector<StatusIcon> &icons)
{
  for (QGraphicsItem *item : this->status_icon_items)
  {
    delete item;
  }
  this->status_icon_items.clear();

  for (const auto &entry : icons)
  {
    auto *pixmap_item = new QGraphicsPixmapItem(this);
    pixmap_item->setPixmap(entry.icon.pixmap(status_icon_size, status_icon_size));
    if (!entry.tooltip.isEmpty())
      pixmap_item->setToolTip(entry.tooltip);
    this->status_icon_items.push_back(pixmap_item);
  }

  this->update_geometry();
  this->update();
}

QRectF GraphicsNode::boundingRect() const
{
  // what is drawn past the body: the selection ring and its aura, which start
  // a little further out, the pinned halo, the shadow at its most lifted and a
  // hovered port. The body reaches the node rect at the bottom.
  const Style::Node &style = GN_STYLE->node;
  const qreal        travel = GN_STYLE->motion.node_select_travel;

  const qreal ring = 0.5 * style.pen_width_selected + travel;
  const qreal aura = style.select_aura_offset + travel + 0.5 * style.select_aura_width;
  const qreal halo = style.pin_halo_offset + GN_STYLE->motion.node_pin_travel +
                     0.5 * style.pin_halo_width;
  const qreal port = GN_STYLE->motion.port_hover_growth * style.port_radius;

  qreal shadow = 0.;
  if (style.shadow_layers > 0)
  {
    const int   n = style.shadow_layers;
    const qreal lift = 1. + style.shadow_drag_lift;
    shadow = n * (style.shadow_spread +
                  (style.shadow_spread_lifted - style.shadow_spread) * lift) +
             style.shadow_offset + style.shadow_offset_step * (n - 1) +
             style.shadow_offset_lifted * lift;
  }

  const qreal m = 1. + std::max({ring, aura, halo, port, shadow});
  return QGraphicsRectItem::boundingRect().adjusted(-m, -m, m, m);
}

void GraphicsNode::paint(QPainter                       *painter,
                         const QStyleOptionGraphicsItem *option,
                         QWidget * /* widget */)
{
  if (!this->p_proxy)
    return;

  const qreal lod = option->levelOfDetailFromTransform(painter->worldTransform());

  painter->save();

  const Style::Node &style = GN_STYLE->node;
  const qreal        hover = this->hover_t.value();
  const qreal        chosen = this->select_t.value();
  const qreal        busy = this->compute_t.value();
  const qreal        pinned = this->pin_t.value();
  const qreal        dragged = this->drag_t.value();
  const QRectF       body = this->geometry.body_rect;
  const qreal        radius = style.rounding_radius;

  // --- Shadow: a few stacked rounded rects rather than a blur. It lifts a
  // little under the pointer or when selected, and more while dragged.

  if (style.shadow_layers > 0 && lod > style.shadow_min_lod)
  {
    const int   n = style.shadow_layers;
    const qreal lift = std::max(hover, chosen) + style.shadow_drag_lift * dragged;
    const qreal alpha = style.shadow_alpha +
                        (style.shadow_alpha_lifted - style.shadow_alpha) * lift;
    const qreal spread = style.shadow_spread +
                         (style.shadow_spread_lifted - style.shadow_spread) * lift;

    painter->setPen(Qt::NoPen);

    for (int i = n; i >= 1; i--) // outermost first
    {
      const qreal weight = n > 1 ? 1. - (1. - style.shadow_falloff) * (i - 1) / (n - 1)
                                 : 1.;
      const qreal grow = i * spread;
      const qreal drop = style.shadow_offset + style.shadow_offset_step * (i - 1) +
                         style.shadow_offset_lifted * lift;

      QColor color = style.shadow_color;
      color.setAlphaF(std::clamp(color.alphaF() * alpha * weight, 0., 1.));
      painter->setBrush(color);
      painter->drawRoundedRect(body.adjusted(-grow, -grow + drop, grow, grow + drop),
                               radius + grow,
                               radius + grow);
    }
  }

  // --- Background rectangle

  painter->setBrush(QBrush(style.color_bg));
  painter->setPen(Qt::NoPen);
  painter->drawRoundedRect(body, radius, radius);

  // --- Pinned: a thin halo off the body, easing into place

  if (pinned > 0.)
  {
    QColor halo = style.color_pinned;
    halo.setAlphaF(halo.alphaF() * style.pin_halo_alpha * pinned);

    painter->setBrush(Qt::NoBrush);
    painter->setPen(QPen(halo, style.pin_halo_width));

    const qreal w = style.pin_halo_offset +
                    GN_STYLE->motion.node_pin_travel * (1. - pinned);
    painter->drawRoundedRect(body.adjusted(-w, -w, w, w), radius + w, radius + w);
  }

  // --- Caption

  // the caption takes the selection color along with the ring
  const QColor caption_color = blend(style.color_caption, style.color_selected, chosen);

  painter->setPen(caption_color);
  painter->drawText(this->geometry.caption_pos, this->get_caption().c_str());

  // --- Header

  std::string main_category = this->get_main_category();
  QColor      header_color = style.color_bg_light;

  if (style.color_category.contains(main_category))
    header_color = style.color_category.at(main_category);

  painter->setPen(Qt::NoPen);
  QPainterPath path;
  QRectF       rect = this->geometry.header_rect;

  path.moveTo(rect.left(), rect.bottom());
  path.lineTo(rect.left(), rect.top() + radius);
  path.arcTo(rect.left(), rect.top(), radius * 2, radius * 2, 180, -90);
  path.lineTo(rect.right() - radius, rect.top());
  path.arcTo(rect.right() - radius * 2, rect.top(), radius * 2, radius * 2, 90, -90);
  path.lineTo(rect.right(), rect.bottom());
  path.closeSubpath();

  // solid at rest, hatched while computing; the two cross-fade
  if (busy < 1.)
  {
    QColor solid = header_color;
    solid.setAlphaF(solid.alphaF() * (1. - busy));
    painter->setBrush(solid);
    painter->drawPath(path);
  }

  if (busy > 0.)
  {
    QColor hatch = header_color;
    hatch.setAlphaF(hatch.alphaF() * busy);
    painter->setBrush(QBrush(hatch, Qt::BDiagPattern));
    painter->drawPath(path);
  }

  // --- Icon ahead of the caption, when the application draws them

  if (GN_STYLE->icon_painter && !this->geometry.caption_icon_rect.isEmpty())
  {
    painter->save();
    GN_STYLE->icon_painter(painter,
                           this->geometry.caption_icon_rect,
                           blend(caption_color, header_color, style.icon_tint),
                           this->get_caption());
    painter->restore();
  }

  // --- Border

  // the border travels between its resting and hovered color and width
  const QColor border_color = blend(style.color_border,
                                    style.color_border_hovered,
                                    hover);
  const qreal  border_width = style.pen_width +
                             (style.pen_width_hovered - style.pen_width) * hover;

  painter->setBrush(Qt::NoBrush);
  painter->setPen(QPen(border_color, border_width));
  painter->drawRoundedRect(body, radius, radius);

  // the selection ring arrives from a few pixels out and lands on the border,
  // with a faint wider ring around it so the node reads as selected where
  // the ring crosses a busy part of the graph
  if (chosen > 0.)
  {
    const qreal off = GN_STYLE->motion.node_select_travel * (1. - chosen);

    if (style.select_aura_alpha > 0.f)
    {
      const qreal a = style.select_aura_offset + off;

      QColor aura = style.color_selected;
      aura.setAlphaF(aura.alphaF() * style.select_aura_alpha * chosen);
      painter->setPen(QPen(aura, style.select_aura_width));
      painter->drawRoundedRect(body.adjusted(-a, -a, a, a), radius + a, radius + a);
    }

    QColor ring = style.color_selected;
    ring.setAlphaF(ring.alphaF() * chosen);
    painter->setPen(QPen(ring, style.pen_width_selected));
    painter->drawRoundedRect(body.adjusted(-off, -off, off, off),
                             radius + off,
                             radius + off);
  }

  // --- Ports

  const int port_count = std::min({this->p_proxy->get_nports(),
                                   static_cast<int>(this->geometry.port_label_rects.size()),
                                   static_cast<int>(this->geometry.port_rects.size()),
                                   static_cast<int>(this->is_port_hovered.size())});

  for (int k = 0; k < port_count; k++)
  {
    // Set alignment based on port type (IN/OUT)
    int align_flag = (this->get_port_type(k) == PortType::Input) ? Qt::AlignLeft
                                                                 : Qt::AlignRight;

    // how far this port has answered the pointer, 0..1
    const qreal heat = this->port_heat(k);

    // Draw port labels
    painter->setPen(blend(style.color_port_label, style.color_port_hovered, heat));
    painter->drawText(this->geometry.port_label_rects[k],
                      align_flag,
                      this->get_port_caption(k).c_str());

    // At rest a port is a dot of its data color seated in the body's edge,
    // ringed in the body color. Under the pointer it grows a little and the
    // ring turns bright and keeps a couple of screen pixels when zoomed out
    // (capped to stay inside the node rect)
    const qreal hot_width = std::max(qreal(style.port_ring_width),
                                     std::min(2. / lod, 8.));
    painter->setPen(
        QPen(blend(style.color_bg, style.color_port_hovered, heat),
             style.port_ring_width + (hot_width - style.port_ring_width) * heat));

    // Set port brush based on data type compatibility
    std::string data_type = this->get_data_type(k);
    float       port_radius = style.port_radius;
    if (!this->data_type_connecting.empty() && data_type != this->data_type_connecting)
    {
      painter->setBrush(style.color_port_not_selectable);
      port_radius = style.port_radius_not_selectable;
    }
    else
      painter->setBrush(get_color_from_data_type(data_type));

    // Draw the port as a circle (ellipse with equal width and height)
    const qreal r = std::max(0.f, port_radius - style.port_dot_inset) *
                    (1. + GN_STYLE->motion.port_hover_growth * heat);
    painter->drawEllipse(this->geometry.port_rects[k].center(), r, r);
  }

  // --- Comment

  if (!this->current_comment.empty())
  {
    painter->setPen(GN_STYLE->node.color_comment);
    painter->drawText(this->geometry.comment_rect,
                      Qt::TextWordWrap | Qt::AlignLeft | Qt::AlignTop,
                      QString::fromStdString(this->current_comment));
  }

  // --- Footer and compute time, under the node body

  if (!this->footer.isEmpty())
  {
    QRectF text_rect = this->geometry.footer_rect;
    if (!this->status_icon_items.empty())
    {
      const float icon_width_total = this->status_icon_items.size() * status_icon_step;
      text_rect.adjust(icon_width_total, 0.f, 0.f, 0.f);
    }

    painter->setPen(this->footer_color.isValid() ? this->footer_color
                                                 : GN_STYLE->node.color_footer);
    painter->drawText(text_rect, Qt::AlignLeft | Qt::AlignVCenter, this->footer);
  }

  if (GN_STYLE->node.show_compute_time &&
      (this->is_node_computing || this->compute_ms >= 0))
  {
    const qint64  ms = this->is_node_computing ? this->compute_clock.elapsed()
                                               : this->compute_ms;
    const QString text = ms < 1000 ? QString("%1 ms").arg(ms)
                                   : QString("%1 s").arg(ms / 1000., 0, 'f', 1);

    QColor color = GN_STYLE->node.color_caption;
    color.setAlphaF(0.55f);
    painter->setPen(color);
    painter->drawText(this->geometry.footer_rect,
                      Qt::AlignRight | Qt::AlignVCenter,
                      text);
  }

  painter->restore();
}

void GraphicsNode::remove_attached_link(GraphicsLink *p_link)
{
  std::erase(this->attached_links, p_link);
}

void GraphicsNode::refresh_geometry()
{
  if (!this->p_proxy)
    return;

  if (this->current_widget_size != this->get_widget_size() ||
      this->current_comment != this->p_proxy->get_comment())
  {
    this->update_geometry();
    this->update_links();
    this->update();
  }
}

void GraphicsNode::set_connecting_data_type(const std::string &data_type)
{
  if (this->data_type_connecting == data_type)
    return;

  this->data_type_connecting = data_type;
  this->update();
}

void GraphicsNode::set_is_node_pinned(bool new_state)
{
  this->is_node_pinned = new_state;
  if (new_state)
    this->pin_t.to(1., GN_STYLE->motion.node_pin_in_ms, QEasingCurve::OutCubic);
  else
    this->pin_t.to(0., GN_STYLE->motion.node_pin_out_ms, QEasingCurve::OutCubic);
  this->update();
}

void GraphicsNode::set_is_port_connected(int port_index, GraphicsLink *p_link)
{
  if (port_index >= 0 && port_index < static_cast<int>(this->connected_link_ref.size()))
  {
    this->connected_link_ref[port_index] = p_link;
  }
}

void GraphicsNode::reset_is_port_hovered()
{
  this->is_port_hovered.assign(this->is_port_hovered.size(), false);
  this->port_t.to(0., GN_STYLE->motion.port_hover_out_ms);
}

void GraphicsNode::on_appear_tick()
{
  const qreal t = std::clamp(this->appear_t.value(), qreal(0), qreal(1));
  const qreal s0 = GN_STYLE->motion.node_appear_scale;

  this->setOpacity(t);
  this->setTransformOriginPoint(this->boundingRect().center());
  this->setScale(s0 + (1. - s0) * t);
}

qreal GraphicsNode::port_heat(int port_index) const
{
  if (port_index < 0 || port_index >= int(this->is_port_hovered.size()))
    return 0.;

  // the port the animation belongs to follows it, also on the way out
  if (port_index == this->hot_port)
    return (this->is_port_hovered[port_index] || this->port_t.target() == 0.)
               ? this->port_t.value()
               : 0.;

  return this->is_port_hovered[port_index] ? 1. : 0.;
}

void GraphicsNode::set_p_proxy(QPointer<NodeProxy> new_p_proxy)
{
  this->disconnect_proxy_signals();
  this->p_proxy = new_p_proxy;
  this->update_tooltip();
  this->connect_proxy_signals();
  this->on_ports_changed();
}

void GraphicsNode::set_widget(QWidget *new_widget, QSize new_widget_size)
{
  Logger::log()->debug("GraphicsNode::set_widget");

  if (!this->p_proxy || !new_widget)
    return;

  // erase current parenting
  if (new_widget->parentWidget())
    new_widget->setParent(nullptr);

  // clean-up existing container
  this->detach_proxy_widget();

  // eventually set widget
  this->proxy_widget = new QGraphicsProxyWidget(this);
  this->proxy_widget->setWidget(new_widget);

  if (!new_widget_size.isValid())
    new_widget_size = new_widget->sizeHint();
  this->proxy_widget->resize(new_widget_size);

  this->proxy_widget->setVisible(this->is_widget_visible);
  new_widget->setVisible(this->is_widget_visible);

  auto *filter = new WidgetResizeFilter(this, new_widget);
  new_widget->installEventFilter(filter);
  this->widget_resize_filter = filter;

  // update the geometry
  this->update_geometry();
  this->proxy_widget->setPos(this->geometry.widget_pos);
  this->update();
}

void GraphicsNode::set_widget_visibility(bool is_visible)
{
  this->is_widget_visible = is_visible;

  if (this->proxy_widget)
  {
    this->proxy_widget->setVisible(is_visible);
    if (QWidget *widget = this->proxy_widget->widget())
      widget->setVisible(is_visible);
  }

  this->update_geometry();
  this->update();
}

QWidget *GraphicsNode::get_widget() const
{
  return this->proxy_widget ? this->proxy_widget->widget() : nullptr;
}

void GraphicsNode::update_tooltip()
{
  if (!this->p_proxy)
  {
    this->setToolTip({});
    return;
  }

  this->setToolTip(QString::fromStdString(this->p_proxy->get_tool_tip_text()));
}

void GraphicsNode::update_geometry()
{
  if (!this->p_proxy)
    return;

  // determine widget size (if any) and cache comment outside paint()
  QSizeF widget_size = this->get_widget_size();
  this->current_widget_size = widget_size;
  this->current_comment = this->p_proxy->get_comment();

  const bool has_footer = !this->footer.isEmpty() || !this->status_icon_items.empty() ||
                          (GN_STYLE->node.show_compute_time &&
                           (this->is_node_computing || this->compute_ms >= 0));

  // geometry
  this->geometry = GraphicsNodeGeometry(this->p_proxy, widget_size, has_footer);
  this->setRect(0.f, 0.f, this->geometry.full_width, this->geometry.full_height);

  // keep port state arrays in sync with dynamic ports (e.g. SubGraph)
  this->is_port_hovered.resize(this->get_nports(), false);
  this->connected_link_ref.resize(this->get_nports(), nullptr);

  // keep known port IDs in sync
  this->known_port_ids.clear();
  this->known_port_ids.reserve(this->get_nports());
  for (int k = 0; k < this->get_nports(); ++k)
    this->known_port_ids.push_back(this->get_port_id(k));

  // position status icons at the bottom-left in the footer row
  float       current_x = this->geometry.footer_rect.left();
  const float icon_y = this->geometry.footer_rect.center().y() - status_icon_half_height;
  for (QGraphicsItem *item : this->status_icon_items)
  {
    item->setPos(current_x, icon_y);
    current_x += status_icon_step;
  }

  // update embedded widget position
  if (this->proxy_widget)
  {
    this->proxy_widget->setPos(this->geometry.widget_pos);
  }
}

void GraphicsNode::update_port_hover_for_connection(const QPointF      &scene_pos,
                                                    const GraphicsNode *source_node,
                                                    int                 source_port_index)
{
  if (!source_node || source_port_index < 0 || !this->p_proxy)
    return;

  const QPointF item_pos = scene_pos - this->scenePos();
  bool          changed = this->update_is_port_hovered(item_pos);

  const PortType    from_ptype = source_node->get_port_type(source_port_index);
  const std::string from_pdata = source_node->get_data_type(source_port_index);

  const int port_count = std::min(this->get_nports(),
                                  static_cast<int>(this->is_port_hovered.size()));
  for (int k = 0; k < port_count; k++)
  {
    if (this->is_port_hovered[k])
    {
      const PortType    to_ptype = this->get_port_type(k);
      const std::string to_pdata = this->get_data_type(k);
      if (from_ptype == to_ptype || from_pdata != to_pdata)
      {
        this->is_port_hovered[k] = false;
        changed = true;
      }
    }
  }

  if (changed)
    this->update();
}

bool GraphicsNode::update_is_port_hovered(QPointF item_pos)
{
  // the nearest port within reach. Zoomed out, a port is only a couple of
  // pixels wide on screen, so the reach grows to a few pixels, but never
  // past a quarter of the node so the body can still be dragged
  qreal scale = 1.;
  if (this->scene() && !this->scene()->views().isEmpty())
    scale = this->scene()->views().first()->transform().m11();

  qreal reach = std::clamp<qreal>(
      5. / scale,
      GN_STYLE->node.port_radius,
      std::max<qreal>(GN_STYLE->node.port_radius,
                      0.25 * this->geometry.body_rect.width()));
  int hovered = -1;

  for (size_t k = 0; k < this->geometry.port_rects.size(); k++)
  {
    const qreal distance = QLineF(item_pos, this->geometry.port_rects[k].center())
                               .length();
    if (distance <= reach)
    {
      reach = distance;
      hovered = int(k);
    }
  }

  if (hovered >= 0)
  {
    if (hovered != this->hot_port)
    {
      this->hot_port = hovered;
      this->port_t.set(0.);
    }
    this->port_t.to(1., GN_STYLE->motion.port_hover_in_ms);
  }
  else
    this->port_t.to(0., GN_STYLE->motion.port_hover_out_ms);

  bool changed = false;
  for (size_t k = 0; k < this->is_port_hovered.size(); k++)
    if (this->is_port_hovered[k] != (int(k) == hovered))
    {
      this->is_port_hovered[k] = int(k) == hovered;
      changed = true;
    }

  return changed;
}

void GraphicsNode::update_links()
{
  for (GraphicsLink *p_link : this->attached_links)
    p_link->update_path();
}

// --- helper

bool is_valid(GraphicsNode *node) { return node && node->scene() != nullptr; }

bool is_valid(GraphicsLink *link) { return link && link->scene() != nullptr; }

} // namespace gngui
