/* Copyright (c) 2024 Otto Link. Distributed under the terms of the GNU General
 * Public License. The full license is in the file LICENSE, distributed with
 * this software. */
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>

#include <QCursor>
#include <QEventLoop>
#include <QKeyEvent>
#include <QMimeData>
#include <QNativeGestureEvent>
#include <QPointer>
#include <QPointingDevice>
#include <QScopeGuard>
#include <QScrollBar>
#include <QTimer>
#include <QToolTip>
#include <QVBoxLayout>

#include "gnodegui/fade.hpp"
#include "gnodegui/graph_viewer.hpp"
#include "gnodegui/graphics_comment.hpp"
#include "gnodegui/graphics_group.hpp"
#include "gnodegui/icon_button.hpp"
#include "gnodegui/logger.hpp"
#include "gnodegui/node_picker_popup.hpp"
#include "gnodegui/style.hpp"
#include "gnodegui/toolbar_icons.hpp"
#include "gnodegui/utils.hpp"

#define MAX_SIZE 40000

namespace gngui
{

namespace
{

LinkEndpoints endpoints(GraphicsLink *link)
{
  return {link->get_node_out()->get_id(),
          link->get_node_out()->get_port_id(link->get_port_out_index()),
          link->get_node_in()->get_id(),
          link->get_node_in()->get_port_id(link->get_port_in_index())};
}

std::string escape_dot_string(const std::string &input)
{
  std::string out;
  out.reserve(input.size());
  for (char c : input)
  {
    if (c == '\\' || c == '"')
      out.push_back('\\');
    out.push_back(c);
  }
  return out;
}

bool is_valid_link_type(int value)
{
  return value >= static_cast<int>(LinkType::BROKEN_LINE) &&
         value <= static_cast<int>(LinkType::JAGGED);
}

} // namespace

GraphViewer::GraphViewer(std::string id, QWidget *parent) : QGraphicsView(parent), id(id)
{
  Logger::log()->trace("GraphViewer::GraphViewer");
  this->setRenderHint(QPainter::Antialiasing);
  this->setRenderHint(QPainter::SmoothPixmapTransform);
  this->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  this->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  this->setDragMode(QGraphicsView::NoDrag);
  this->setFocusPolicy(Qt::StrongFocus);
  this->setAcceptDrops(true);
  // one rect: links clipped to the default's many small ones are slow to draw
  this->setViewportUpdateMode(QGraphicsView::BoundingRectViewportUpdate);

  this->setScene(new QGraphicsScene(this));
  this->scene()->setSceneRect(-MAX_SIZE, -MAX_SIZE, (MAX_SIZE * 2), (MAX_SIZE * 2));

  // the compute time of the nodes being computed runs on screen
  this->compute_time_ticker.setInterval(100);
  this->connect(&this->compute_time_ticker,
                &QTimer::timeout,
                this,
                [this]()
                {
                  // a node deleted meanwhile is no longer computed
                  std::erase_if(this->computing_node_ids,
                                [this](const std::string &node_id)
                                {
                                  auto *node = this->get_graphics_node_by_id(node_id);
                                  if (node)
                                    node->update();
                                  return !node;
                                });

                  if (this->computing_node_ids.empty())
                    this->compute_time_ticker.stop();
                });

  this->setBackgroundBrush(QBrush(GN_STYLE->viewer.color_bg));

  // wheel zoom glides in log-scale so its speed looks even at any zoom
  this->zoom_glide.setEasingCurve(QEasingCurve::OutCubic);
  this->connect(&this->zoom_glide,
                &QVariantAnimation::valueChanged,
                this,
                [this](const QVariant &value)
                { this->zoom_step(std::exp(value.toReal())); });
  this->connect(&this->zoom_glide,
                &QVariantAnimation::finished,
                this,
                [this]() { this->zoom_goal = 0.; });

  // zoom to content glides scale (in log-scale) and center together
  this->fit_glide.setEasingCurve(QEasingCurve::OutCubic);
  this->connect(&this->fit_glide,
                &QVariantAnimation::valueChanged,
                this,
                [this](const QVariant &value)
                {
                  const qreal t = value.toReal();
                  const qreal target = std::exp(
                      this->fit_start_log_scale +
                      (this->fit_end_log_scale - this->fit_start_log_scale) * t);
                  const QPointF center = this->fit_start_center +
                                         (this->fit_end_center - this->fit_start_center) *
                                             t;
                  const qreal current = this->transform().m11();
                  if (current > 0. && target > 0.)
                    this->scale(target / current, target / current);
                  this->centerOn(center);
                });

  if (GN_STYLE->viewer.add_toolbar)
    this->add_toolbar(GN_STYLE->viewer.toolbar_window_pos);
}

GraphViewer::~GraphViewer()
{
  this->stop_view_animations();
  this->compute_time_ticker.stop();
  this->clear();
}

void GraphViewer::add_group()
{
  // around the selected nodes, or a default-sized group at the cursor
  std::vector<QGraphicsItem *> nodes;
  for (QGraphicsItem *item : this->scene()->selectedItems())
    if (dynamic_cast<GraphicsNode *>(item))
      nodes.push_back(item);

  auto *p_group = new GraphicsGroup();
  if (nodes.empty())
  {
    this->add_item(p_group, this->get_mouse_scene_pos());
    return;
  }

  // extra room at the top for the caption
  const qreal pad = 24.;
  this->add_item(p_group);
  p_group->fit_to(compute_bounding_rect(nodes).adjusted(-pad, -2. * pad, pad, pad));
}

void GraphViewer::add_item(QGraphicsItem *item, QPointF scene_pos)
{
  if (!item || !this->scene())
    return;

  item->setPos(scene_pos);
  this->scene()->addItem(item);
}

void GraphViewer::add_link(const std::string      &id_out,
                           const std::string      &port_id_out,
                           const std::string      &to_in,
                           const std::string      &port_id_in,
                           std::optional<LinkType> link_type)
{
  if (!this->scene())
    return;

  GraphicsNode *from_node = this->get_graphics_node_by_id(id_out);
  GraphicsNode *to_node = this->get_graphics_node_by_id(to_in);

  if (from_node && to_node)
  {
    int port_from_index = from_node->get_port_index(port_id_out);
    int port_to_index = to_node->get_port_index(port_id_in);

    // failsafe: an unknown port id (e.g. stale data from an older file) must
    // degrade to a missing link, not crash the port index lookups below
    if (port_from_index < 0 || port_to_index < 0)
    {
      Logger::log()->error(
          "GraphViewer::add_link, unknown port id, link skipped: {}/{} => {}/{}",
          id_out,
          port_id_out,
          to_in,
          port_id_in);
      return;
    }

    QColor         color = get_color_from_data_type(from_node->get_data_type(port_from_index));
    const LinkType resolved_type = link_type.value_or(this->current_link_type);

    GraphicsLink *p_new_link = new GraphicsLink(color, resolved_type);

    p_new_link->set_pen_style(Qt::SolidLine);
    p_new_link->set_endnodes(from_node, port_from_index, to_node, port_to_index);
    p_new_link->update_path();

    // mark those ports as connected
    from_node->set_is_port_connected(port_from_index, p_new_link);
    to_node->set_is_port_connected(port_to_index, p_new_link);

    this->scene()->addItem(p_new_link);
  }
  else
  {
    Logger::log()->error(
        "GraphViewer::add_link, node instance cannot be found, IDs: {} and/or {}",
        id_out,
        to_in);
  }
}

std::string GraphViewer::add_node(NodeProxy         *p_node_proxy,
                                  QPointF            scene_pos,
                                  const std::string &node_id)
{
  if (!p_node_proxy)
  {
    Logger::log()->error("GraphViewer::add_node: p_node_proxy is nullptr");
    return {};
  }

  GraphicsNode *p_node = new GraphicsNode(p_node_proxy);
  this->add_item(p_node, scene_pos);

  p_node->right_clicked = [this](const std::string &clicked_node_id, QPointF pos)
  { this->on_node_right_clicked(clicked_node_id, pos); };

  p_node->double_clicked = [this](const std::string &clicked_node_id)
  { Q_EMIT this->node_double_clicked(clicked_node_id); };

  p_node->connection_started = [this](GraphicsNode *from, int port_index)
  { this->on_connection_started(from, port_index); };

  p_node->persistent_connection_started = [this](GraphicsNode *from, int port_index)
  { this->on_persistent_connection_started(from, port_index); };

  p_node->connection_detached = [this](GraphicsLink *p_link)
  {
    if (p_link && p_link->get_node_out() && p_link->get_node_in())
      this->request_deletion({}, {endpoints(p_link)});
  };

  p_node->connection_finished =
      [this](GraphicsNode *from, int port_from_index, GraphicsNode *to, int port_to_index)
  { this->on_connection_finished(from, port_from_index, to, port_to_index); };

  p_node->connection_dropped =
      [this](GraphicsNode *from, int port_index, QPointF pos)
  { this->on_connection_dropped(from, port_index, pos); };

  p_node->selected = [this](const std::string &selected_node_id)
  {
    if (this->is_selecting_all)
      return;
    Q_EMIT this->node_selected(selected_node_id);
    Q_EMIT this->selection_has_changed();
  };

  p_node->deselected = [this](const std::string &deselected_node_id)
  {
    Q_EMIT this->node_deselected(deselected_node_id);
    Q_EMIT this->selection_has_changed();
  };

  p_node->on_hover_enter = [this, p_node]()
  { Q_EMIT this->node_hovered(p_node->get_id()); };

  p_node->on_hover_leave = [this, p_node]()
  { Q_EMIT this->node_unhovered(p_node->get_id()); };

  // if nothing provided, generate a unique id based on the object address
  std::string nid = node_id.empty() ? std::to_string(reinterpret_cast<uintptr_t>(p_node))
                                    : node_id;

  if (this->nodes_by_id.contains(nid))
    Logger::log()->warn("GraphViewer::add_node: duplicate node id '{}'", nid);

  p_node_proxy->set_id(nid);
  this->nodes_by_id[nid] = p_node;
  return nid;
}

void GraphViewer::add_toolbar(QPoint window_pos)
{
  const float  width = GN_STYLE->viewer.toolbar_width;
  const QColor color = GN_STYLE->viewer.color_toolbar;
  const qreal  pen_width = 1.f;
  const int    padding = (int)(0.2f * width);

  if (this->toolbar_widget)
    delete this->toolbar_widget;

  // the toolbar is made of real widgets parented to the view itself: they take
  // no part in the scene transform, so they cannot drift during pan/zoom. The
  // parent must NOT be the viewport — QGraphicsView scrolls by shifting the
  // viewport's children, which would drag the toolbar along with the canvas.
  this->toolbar_widget = new QWidget(this);
  this->toolbar_widget->setAutoFillBackground(true);
  this->toolbar_widget->setContextMenuPolicy(Qt::PreventContextMenu);

  QPalette palette = this->toolbar_widget->palette();
  palette.setColor(QPalette::Window, QColor(21, 21, 21, 255));
  this->toolbar_widget->setPalette(palette);

  QVBoxLayout *layout = new QVBoxLayout(this->toolbar_widget);
  layout->setContentsMargins(padding, padding, padding, padding);
  layout->setSpacing(padding);

  auto add_icon_button =
      [this, layout, width, color, pen_width](ToolbarIconKind kind) -> IconButton *
  {
    auto *button = new IconButton(make_toolbar_icon_glyph(kind, width, color, pen_width),
                                  this->toolbar_widget);
    layout->addWidget(button);
    return button;
  };

  if (GN_STYLE->viewer.add_group)
  {
    IconButton *group_button = add_icon_button(ToolbarIconKind::Group);
    this->connect(group_button,
                  &IconButton::clicked,
                  this,
                  [this]() { this->add_group(); });
  }

  IconButton *link_type_button = add_icon_button(ToolbarIconKind::LinkType);
  this->connect(link_type_button,
                &IconButton::clicked,
                this,
                [this]() { this->toggle_link_type(); });

  IconButton *reload_button = add_icon_button(ToolbarIconKind::Reload);
  this->connect(reload_button,
                &IconButton::clicked,
                this,
                [this]() { Q_EMIT this->graph_reload_request(); });

  IconButton *fit_content_button = add_icon_button(ToolbarIconKind::FitContent);
  this->connect(fit_content_button,
                &IconButton::clicked,
                this,
                [this]() { this->zoom_to_content(); });

  IconButton *screenshot_button = add_icon_button(ToolbarIconKind::Screenshot);
  this->connect(screenshot_button,
                &IconButton::clicked,
                this,
                [this]() { this->save_screenshot(); });

  IconButton *select_all_button = add_icon_button(ToolbarIconKind::SelectAll);
  this->connect(select_all_button,
                &IconButton::clicked,
                this,
                [this]() { this->select_all(); });

  IconButton *clear_all_button = add_icon_button(ToolbarIconKind::ClearAll);
  this->connect(clear_all_button,
                &IconButton::clicked,
                this,
                [this]() { Q_EMIT this->graph_clear_request(); });

  if (GN_STYLE->viewer.add_new_icon)
  {
    layout->addSpacing(2 * padding);

    IconButton *new_button = add_icon_button(ToolbarIconKind::New);
    this->connect(new_button,
                  &IconButton::clicked,
                  this,
                  [this]() { Q_EMIT this->graph_new_request(); });
  }

  if (GN_STYLE->viewer.add_load_save_icons)
  {
    IconButton *load_button = add_icon_button(ToolbarIconKind::Load);
    this->connect(load_button,
                  &IconButton::clicked,
                  this,
                  [this]() { Q_EMIT this->graph_load_request(); });

    IconButton *save_button = add_icon_button(ToolbarIconKind::Save);
    this->connect(save_button,
                  &IconButton::clicked,
                  this,
                  [this]() { Q_EMIT this->graph_save_as_request(); });
  }

  if (GN_STYLE->viewer.add_import_icon)
  {
    IconButton *import_button = add_icon_button(ToolbarIconKind::Import);
    this->connect(import_button,
                  &IconButton::clicked,
                  this,
                  [this]() { Q_EMIT this->graph_import_request(); });
  }

  IconButton *dots_button = add_icon_button(ToolbarIconKind::Dots);
  this->connect(dots_button,
                &IconButton::clicked,
                this,
                [this]() { Q_EMIT this->graph_settings_request(); });

  if (GN_STYLE->viewer.add_viewport_icon)
  {
    layout->addSpacing(2 * padding);

    IconButton *viewport_button = add_icon_button(ToolbarIconKind::Viewport);
    this->connect(viewport_button,
                  &IconButton::clicked,
                  this,
                  [this]() { Q_EMIT this->viewport_request(); });
  }

  this->toolbar_widget->move(window_pos - QPoint(padding, padding));
  this->toolbar_widget->adjustSize();
  this->toolbar_widget->raise();
  this->toolbar_widget->show();
}

void GraphViewer::clear()
{
  this->clear_connection_state();
  this->computing_node_ids.clear();
  this->compute_time_ticker.stop();
  this->nodes_by_id.clear();

  if (!this->scene())
    return;

  std::vector<QGraphicsItem *> links_to_delete;
  std::vector<QGraphicsItem *> other_items_to_delete;

  for (QGraphicsItem *item : this->scene()->items())
  {
    // child items are owned and deleted by their parent item (e.g.
    // GraphicsNode::proxy_widget); deleting them independently leaves dangling
    // pointers and causes double-frees during teardown
    if (item->parentItem())
      continue;

    item->setSelected(false);
    this->scene()->removeItem(item);

    if (dynamic_cast<GraphicsLink *>(item))
      links_to_delete.push_back(item);
    else
      other_items_to_delete.push_back(item);
  }

  if (this->viewport())
    this->viewport()->update();

  // delete links before nodes for deterministic teardown order
  for (QGraphicsItem *item : links_to_delete)
    clean_delete_graphics_item(item);

  for (QGraphicsItem *item : other_items_to_delete)
    clean_delete_graphics_item(item);

  Q_EMIT this->selection_has_changed();
}

void GraphViewer::contextMenuEvent(QContextMenuEvent *event)
{
  if (std::exchange(this->suppress_next_context_menu, false))
  {
    event->accept();
    return;
  }

  // --- skip this if there is an item under the cursor

  QGraphicsItem *item = this->itemAt(event->pos());

  if (item)
  {
    QGraphicsView::contextMenuEvent(event);
    return;
  }

  // --- if not keep going

  this->execute_new_node_context_menu();

  QGraphicsView::contextMenuEvent(event);
}

void GraphViewer::delete_graphics_link(GraphicsLink *p_link,
                                       bool          link_will_be_replaced,
                                       bool          notify)
{
  if (!is_valid(p_link))
  {
    Logger::log()->error("GraphViewer::delete_graphics_link: invalid link provided.");
    return;
  }

  GraphicsNode *node_out = p_link->get_node_out();
  GraphicsNode *node_in = p_link->get_node_in();
  const int     port_out = p_link->get_port_out_index();
  const int     port_in = p_link->get_port_in_index();

  const std::string node_out_id = node_out ? node_out->get_id() : "";
  const std::string node_in_id = node_in ? node_in->get_id() : "";
  const std::string node_out_port_id = node_out ? node_out->get_port_id(port_out) : "";
  const std::string node_in_port_id = node_in ? node_in->get_port_id(port_in) : "";

  Logger::log()->trace("Deleting link: {}:{} -> {}:{}, will_be_replaced={}",
                       node_out_id,
                       node_out_port_id,
                       node_in_id,
                       node_in_port_id,
                       link_will_be_replaced ? "T" : "F");

  // detach endpoints cleanly and delete the link
  p_link->detach_endnodes();
  clean_delete_graphics_item(p_link);

  // emit signal
  if (notify && node_out && node_in)
    Q_EMIT connection_deleted(node_out_id,
                              node_out_port_id,
                              node_in_id,
                              node_in_port_id,
                              link_will_be_replaced);
}

void GraphViewer::delete_graphics_node(GraphicsNode *p_node, bool notify)
{
  if (!is_valid(p_node))
  {
    Logger::log()->error("GraphViewer::delete_graphics_node: invalid node provided.");
    return;
  }

  if (this->source_node == p_node)
    this->clear_connection_state();
  else if (this->hovered_target_node == p_node)
    this->hovered_target_node = nullptr;

  Logger::log()->trace("GraphicsNode removing, id: {}", p_node->get_id());

  // remove any connected links in O(degree)
  const auto links_copy = p_node->get_attached_links();
  for (GraphicsLink *p_link : links_copy)
    this->delete_graphics_link(p_link, false, notify);

  // update lookup map and delete node
  const std::string deleted_id = p_node->get_id();
  if (auto it = this->nodes_by_id.find(deleted_id);
      it != this->nodes_by_id.end() && it->second == p_node)
  {
    this->nodes_by_id.erase(it);
  }
  this->computing_node_ids.erase(deleted_id);
  if (this->computing_node_ids.empty())
    this->compute_time_ticker.stop();

  clean_delete_graphics_item(p_node);

  if (notify)
    Q_EMIT node_deleted(deleted_id);
}

void GraphViewer::delete_selected_items()
{
  QGraphicsScene *scene = this->scene();
  if (!scene)
    return;

  this->set_enabled(false);
  const auto reenable = qScopeGuard([this]() { this->set_enabled(true); });

  const auto selected_items = scene->selectedItems();

  std::vector<LinkEndpoints>   links_to_delete;
  std::vector<std::string>     nodes_to_delete;
  std::vector<QGraphicsItem *> other_items;

  // Separate items in a single pass
  for (QGraphicsItem *item : selected_items)
  {
    if (auto p_link = dynamic_cast<GraphicsLink *>(item))
    {
      if (p_link->get_node_out() && p_link->get_node_in())
        links_to_delete.push_back(endpoints(p_link));
    }
    else if (auto p_node = dynamic_cast<GraphicsNode *>(item))
      nodes_to_delete.push_back(p_node->get_id());
    else
      other_items.push_back(item);
  }

  // Decorations belong to the view. Delete them before handing control to an
  // editor, which may rebuild the scene and invalidate any remaining pointers.
  for (auto item : other_items)
    clean_delete_graphics_item(item);

  if (!nodes_to_delete.empty() || !links_to_delete.empty())
    this->request_deletion(nodes_to_delete, links_to_delete);

  Q_EMIT this->selection_has_changed();
}

void GraphViewer::deselect_all()
{
  if (!this->scene())
    return;

  for (QGraphicsItem *item : this->scene()->items())
    item->setSelected(false);

  Q_EMIT this->selection_has_changed();
}

void GraphViewer::dragEnterEvent(QDragEnterEvent *event)
{
  if (!event->mimeData()->hasUrls() && event->mimeData()->hasText())
    event->acceptProposedAction();
  else
    event->ignore();
}

void GraphViewer::dragMoveEvent(QDragMoveEvent *event)
{
  if (!event->mimeData()->hasUrls() && event->mimeData()->hasText())
    event->acceptProposedAction();
  else
    event->ignore();
}

void GraphViewer::dropEvent(QDropEvent *event)
{
  if (event->mimeData()->hasUrls() || !event->mimeData()->hasText())
  {
    event->ignore();
    return;
  }

  std::string node_type = event->mimeData()->text().toStdString();

  // convert drop position to scene coordinates
  QPointF scene_pos = this->mapToScene(event->position().toPoint());

  Q_EMIT this->node_type_dropped(node_type, scene_pos);
  Q_EMIT this->new_node_request(node_type, scene_pos);
  event->acceptProposedAction();
}

bool GraphViewer::execute_new_node_context_menu()
{
  // backup mouse position
  const QPointF mouse_scene_pos = this->get_mouse_scene_pos();

  QPointer<GraphViewer>     self(this);
  auto                     *picker = new NodePickerPopup(this->node_inventory,
                                                         QCursor::pos(),
                                                         this);
  QPointer<NodePickerPopup> picker_guard(picker);

  // not exec(): it is modal, and macOS then drops the clicks outside the popup and
  // the release of the one that opened it, which leaves the button held for Qt
  QEventLoop loop;
  QObject::connect(picker, &QDialog::finished, &loop, &QEventLoop::quit);
  QObject::connect(picker, &QObject::destroyed, &loop, &QEventLoop::quit);
  picker->show();
  loop.exec();

  if (!self || !picker_guard)
    return false;

  const bool        accepted = picker->result() == QDialog::Accepted;
  const std::string chosen = picker->get_chosen_node();
  picker->deleteLater();

  if (accepted && !chosen.empty())
  {
    Q_EMIT this->new_node_request(chosen, mouse_scene_pos);
    return true;
  }

  return false;
}

void GraphViewer::export_to_graphviz(const std::string &fname)
{
  // after export: to convert, command line: dot export.dot -Tsvg > output.svg

  Logger::log()->trace("exporting to graphviz format...");

  std::ofstream file(fname);

  if (!file.is_open())
    throw std::runtime_error("Failed to open file: " + fname);

  file << "digraph root {\n";
  file << "label=\"" << "GraphViewer::export_to_graphviz" << "\";\n";
  file << "labelloc=\"t\";\n";
  file << "rankdir=TD;\n";
  file << "ranksep=0.5;\n";
  file << "node [shape=record];\n";

  if (!this->scene())
    return;

  // Output nodes with their labels
  for (QGraphicsItem *item : this->scene()->items())
    if (GraphicsNode *p_node = dynamic_cast<GraphicsNode *>(item))
    {
      const std::string escaped_id = escape_dot_string(p_node->get_id());
      const std::string escaped_caption = escape_dot_string(p_node->get_caption());
      file << "\"" << escaped_id << "\" [label=\"" << escaped_caption << "(" << escaped_id
           << ")\"];\n";
    }

  for (QGraphicsItem *item : this->scene()->items())
    if (GraphicsLink *p_link = dynamic_cast<GraphicsLink *>(item))
    {
      GraphicsNode *node_out = p_link->get_node_out();
      GraphicsNode *node_in = p_link->get_node_in();
      if (!node_out || !node_in)
        continue;

      file << "\"" << escape_dot_string(node_out->get_id()) << "\" -> \""
           << escape_dot_string(node_in->get_id()) << "\" [fontsize=8, label=\""
           << escape_dot_string(node_out->get_port_id(p_link->get_port_out_index()))
           << " - "
           << escape_dot_string(node_in->get_port_id(p_link->get_port_in_index()))
           << "\"];\n";
    }

  file << "}\n";
}

QPointF GraphViewer::get_center() const
{
  if (!this->viewport())
    return QPointF();

  return this->mapToScene(this->viewport()->rect().center());
}

GraphicsNode *GraphViewer::get_graphics_node_by_id(const std::string &node_id)
{
  if (auto it = this->nodes_by_id.find(node_id); it != this->nodes_by_id.end())
    return it->second;

  return nullptr;
}

QRectF GraphViewer::get_bounding_box() const
{
  return this->scene() ? this->scene()->itemsBoundingRect() : QRectF();
}

std::string GraphViewer::get_id() const { return this->id; }

std::vector<GraphicsLink *> GraphViewer::get_links() const
{
  std::vector<GraphicsLink *> links;
  if (!this->scene())
    return links;

  for (QGraphicsItem *item : this->scene()->items())
  {
    if (GraphicsLink *p_link = dynamic_cast<GraphicsLink *>(item))
      links.push_back(p_link);
  }

  return links;
}

QPointF GraphViewer::get_mouse_scene_pos() const
{
  QPoint  global_pos = QCursor::pos();
  QPoint  local_pos = this->mapFromGlobal(global_pos);
  QPointF scene_pos = this->mapToScene(local_pos);
  return scene_pos;
}

std::vector<std::string> GraphViewer::get_selected_node_ids(
    std::vector<QPointF> *p_scene_pos_list)
{
  std::vector<std::string> ids = {};
  if (!this->scene())
    return ids;

  for (QGraphicsItem *item : this->scene()->items())
    if (GraphicsNode *p_node = dynamic_cast<GraphicsNode *>(item))
      if (p_node->isSelected())
      {
        ids.push_back(p_node->get_id());

        // optional, returns node positions
        if (p_scene_pos_list)
          p_scene_pos_list->push_back(p_node->pos());
      }

  return ids;
}

void GraphViewer::json_from(nlohmann::json json, bool clear_existing_content)
{
  if (!json.is_object())
  {
    Logger::log()->error("GraphViewer::json_from: expected a JSON object");
    return;
  }

  // generate graph from json data
  if (clear_existing_content)
  {
    this->clear();

    if (json.contains("id") && json["id"].is_string())
      this->id = json["id"].get<std::string>();

    if (json.contains("current_link_type") &&
        json["current_link_type"].is_number_integer())
    {
      const int raw_type = json["current_link_type"].get<int>();
      if (is_valid_link_type(raw_type))
        this->current_link_type = static_cast<LinkType>(raw_type);
      else
        Logger::log()->warn("GraphViewer::json_from: invalid current_link_type {}",
                            raw_type);
    }
  }

  if (json.contains("groups") && json["groups"].is_array())
  {
    for (const auto &json_group : json["groups"])
    {
      auto *p_group = new GraphicsGroup();
      this->add_item(p_group);
      p_group->json_from(json_group);
    }
  }

  if (json.contains("comments") && json["comments"].is_array())
  {
    for (const auto &json_comment : json["comments"])
    {
      auto *p_comment = new GraphicsComment();
      this->add_item(p_comment);
      p_comment->json_from(json_comment);
    }
  }

  if (json.contains("nodes") && json["nodes"].is_array())
  {
    for (const auto &json_node : json["nodes"])
    {
      // failsafe
      if (!json_node.is_object() || !json_node.contains("id") ||
          !json_node.contains("scene_position.x") ||
          !json_node.contains("scene_position.y"))
      {
        Logger::log()->error(
            "Invalid node entry in JSON (missing required fields). Entry:\n{}",
            json_node.dump(4));
        continue;
      }

      if (!json_node["id"].is_string() || !json_node["scene_position.x"].is_number() ||
          !json_node["scene_position.y"].is_number())
      {
        Logger::log()->error("Invalid node entry in JSON (wrong field types). Entry:\n{}",
                             json_node.dump(4));
        continue;
      }

      // load
      const std::string nid = json_node["id"].get<std::string>();
      const float       x = json_node["scene_position.x"].get<float>();
      const float       y = json_node["scene_position.y"].get<float>();

      // nodes are not generated in this class, it is outsourced to the
      // outter headless nodes manager. THERE IS NO NODE FACTORY AVAILABLE
      Q_EMIT this->new_graphics_node_request(nid, QPointF(x, y));

      if (auto *gn = this->get_graphics_node_by_id(nid))
      {
        gn->json_from(json_node);
        if (json_node.contains("caption") && json_node["caption"].is_string())
          Logger::log()->trace("{}", json_node["caption"].get<std::string>());
        Logger::log()->trace("{}", gn->get_nports());
      }
      else
      {
        Logger::log()->warn("GraphViewer::json_from: graphics node '{}' was not created",
                            nid);
      }
    }
  }

  if (json.contains("links") && json["links"].is_array())
  {
    for (const auto &json_link : json["links"])
    {
      // failsafe
      if (!json_link.is_object() || !json_link.contains("node_out_id") ||
          !json_link.contains("node_in_id") || !json_link.contains("port_out_id") ||
          !json_link.contains("port_in_id") || !json_link["node_out_id"].is_string() ||
          !json_link["node_in_id"].is_string() || !json_link["port_out_id"].is_string() ||
          !json_link["port_in_id"].is_string())
      {
        Logger::log()->error(
            "GraphViewer::json_from: Invalid link entry in JSON (missing or invalid "
            "fields). Graphic link cannot be created. Entry:\n{}",
            json_link.dump(4));
        continue;
      }

      // load
      const std::string node_out_id = json_link["node_out_id"].get<std::string>();
      const std::string node_in_id = json_link["node_in_id"].get<std::string>();
      const std::string port_out_id = json_link["port_out_id"].get<std::string>();
      const std::string port_in_id = json_link["port_in_id"].get<std::string>();

      std::optional<LinkType> link_type;
      if (json_link.contains("link_type") && json_link["link_type"].is_number_integer())
      {
        const int raw_type = json_link["link_type"].get<int>();
        if (is_valid_link_type(raw_type))
          link_type = static_cast<LinkType>(raw_type);
      }

      // the graphic links are generated (but the model connections
      // itself are outsourced to the outter headless nodes manager)
      this->add_link(node_out_id, port_out_id, node_in_id, port_in_id, link_type);
    }
  }
}

nlohmann::json GraphViewer::json_to() const
{
  nlohmann::json json;

  json["id"] = this->id;
  json["current_link_type"] = this->current_link_type;

  std::vector<nlohmann::json> json_node_list = {};
  std::vector<nlohmann::json> json_link_list = {};
  std::vector<nlohmann::json> json_group_list = {};
  std::vector<nlohmann::json> json_comment_list = {};

  if (this->scene())
  {
    for (QGraphicsItem *item : this->scene()->items())
    {
      if (GraphicsNode *p_node = dynamic_cast<GraphicsNode *>(item))
        json_node_list.push_back(p_node->json_to());
      else if (GraphicsLink *p_link = dynamic_cast<GraphicsLink *>(item))
        json_link_list.push_back(p_link->json_to());
      else if (GraphicsGroup *p_group = dynamic_cast<GraphicsGroup *>(item))
        json_group_list.push_back(p_group->json_to());
      else if (GraphicsComment *p_comment = dynamic_cast<GraphicsComment *>(item))
        json_comment_list.push_back(p_comment->json_to());
    }
  }

  json["nodes"] = json_node_list;
  json["links"] = json_link_list;
  json["groups"] = json_group_list;
  json["comments"] = json_comment_list;

  return json;
}

void GraphViewer::keyPressEvent(QKeyEvent *event)
{
  if (event->key() == Qt::Key_Escape && this->is_persistent_connection_active)
  {
    this->clear_connection_state();
    event->accept();
    return;
  }

  if (event->key() == Qt::Key_Shift)
    this->setDragMode(QGraphicsView::RubberBandDrag);

  if (event->key() == Qt::Key_Delete)
  {
    this->delete_selected_items();
    event->accept();
    return;
  }

  const Qt::KeyboardModifiers mods = event->modifiers() & ~Qt::KeypadModifier;

  if (mods == (Qt::ControlModifier | Qt::ShiftModifier) && event->key() == Qt::Key_S)
  {
    Q_EMIT this->graph_save_as_request();
    event->accept();
    return;
  }

  if (mods == Qt::ControlModifier)
  {
    switch (event->key())
    {
    case Qt::Key_A:
      this->select_all();
      event->accept();
      return;
    case Qt::Key_B:
      this->add_item(new GraphicsComment(), this->get_mouse_scene_pos());
      event->accept();
      return;
    case Qt::Key_C:
    {
      std::vector<QPointF>     scene_pos_list;
      std::vector<std::string> id_list = this->get_selected_node_ids(&scene_pos_list);
      if (!id_list.empty())
        Q_EMIT this->nodes_copy_request(id_list, scene_pos_list);
      event->accept();
      return;
    }
    case Qt::Key_D:
    {
      std::vector<QPointF>     scene_pos_list;
      std::vector<std::string> id_list = this->get_selected_node_ids(&scene_pos_list);
      if (!id_list.empty())
        Q_EMIT this->nodes_duplicate_request(id_list, scene_pos_list);
      event->accept();
      return;
    }
    case Qt::Key_G:
      if (GN_STYLE->viewer.add_group)
        this->add_group();
      event->accept();
      return;
    case Qt::Key_I:
      Q_EMIT this->graph_import_request();
      event->accept();
      return;
    case Qt::Key_L:
      this->toggle_link_type();
      event->accept();
      return;
    case Qt::Key_O:
      Q_EMIT this->graph_load_request();
      event->accept();
      return;
    case Qt::Key_P:
      Q_EMIT this->graph_automatic_node_layout_request();
      event->accept();
      return;
    case Qt::Key_Q:
      Q_EMIT this->quit_request();
      event->accept();
      return;
    case Qt::Key_S:
      Q_EMIT this->graph_save_request();
      event->accept();
      return;
    case Qt::Key_V:
      Q_EMIT this->nodes_paste_request();
      event->accept();
      return;
    default:
      break;
    }
  }

  QGraphicsView::keyPressEvent(event);
}

void GraphViewer::keyReleaseEvent(QKeyEvent *event)
{
  if (event->key() == Qt::Key_Shift)
    this->setDragMode(QGraphicsView::NoDrag);

  QGraphicsView::keyReleaseEvent(event);
}

void GraphViewer::mouseMoveEvent(QMouseEvent *event)
{
  // temporary link follows the mouse and updates compatible target port hover
  if (this->temp_link)
    this->update_connection_drag(this->mapToScene(event->pos()));

  QGraphicsView::mouseMoveEvent(event);
}

void GraphViewer::mousePressEvent(QMouseEvent *event)
{
  // a click or a pan takes over from a glide still under way
  this->stop_view_animations();

  if (this->is_persistent_connection_active)
  {
    if (event->button() == Qt::RightButton)
    {
      this->clear_connection_state();
      event->accept();
      return;
    }

    if (event->button() == Qt::LeftButton)
    {
      QGraphicsItem *item = this->itemAt(event->pos());

      if (auto *p_node = dynamic_cast<GraphicsNode *>(item))
      {
        const int port_index = p_node->get_hovered_port_index();
        if (port_index >= 0 && this->source_node)
        {
          this->on_connection_finished(this->source_node,
                                       this->source_port_index,
                                       p_node,
                                       port_index);
          event->accept();
          return;
        }
      }
    }
  }

  if (event->button() == Qt::RightButton)
  {
    QGraphicsItem *item = this->itemAt(event->pos());

    if ((event->modifiers() & Qt::ControlModifier) && item)
    {
      // Ctrl + Right-Click on a link, node or comment to remove it
      if (GraphicsLink *p_link = dynamic_cast<GraphicsLink *>(item))
      {
        if (p_link->get_node_out() && p_link->get_node_in())
          this->request_deletion({}, {endpoints(p_link)});
      }
      else if (GraphicsNode *p_node = dynamic_cast<GraphicsNode *>(item))
        this->request_deletion({p_node->get_id()}, {});
      else if (GraphicsComment *p_comment = dynamic_cast<GraphicsComment *>(item))
        clean_delete_graphics_item(p_comment);

      this->suppress_next_context_menu = true;
      event->accept();
      return;
    }

    this->suppress_next_context_menu = false;
    QToolTip::hideText();
  }

  if (event->button() == Qt::LeftButton)
  {
    if (event->modifiers() & Qt::ShiftModifier)
    {
      this->is_rubber_band_selecting = true;
      this->setDragMode(QGraphicsView::RubberBandDrag);
      Q_EMIT this->rubber_band_selection_started();
    }
    else
    {
      this->setDragMode(QGraphicsView::ScrollHandDrag);
    }
  }

  QGraphicsView::mousePressEvent(event);
}

void GraphViewer::mouseReleaseEvent(QMouseEvent *event)
{
  this->setDragMode(QGraphicsView::NoDrag);
  if (std::exchange(this->is_rubber_band_selecting, false))
    Q_EMIT this->rubber_band_selection_finished();
  QGraphicsView::mouseReleaseEvent(event);
}

void GraphViewer::on_compute_finished(const std::string &node_id)
{
  this->computing_node_ids.erase(node_id);
  if (this->computing_node_ids.empty())
    this->compute_time_ticker.stop();

  if (auto *node = this->get_graphics_node_by_id(node_id))
    node->on_compute_finished();
}

void GraphViewer::on_compute_started(const std::string &node_id)
{
  this->computing_node_ids.insert(node_id);
  if (GN_STYLE->node.show_compute_time && !this->compute_time_ticker.isActive())
    this->compute_time_ticker.start();

  if (auto *node = this->get_graphics_node_by_id(node_id))
    node->on_compute_started();
}

void GraphViewer::on_connection_dropped(GraphicsNode *from,
                                        int           port_index,
                                        QPointF       scene_pos)
{
  if (this->temp_link)
  {
    const std::string node_id = from ? from->get_id() : "";
    const std::string port_id = from ? from->get_port_id(port_index) : "";

    this->clear_connection_state();

    Logger::log()->trace("GraphViewer::on_connection_dropped connection_dropped {}:{}",
                         node_id,
                         port_id);

    Q_EMIT this->connection_dropped(node_id, port_id, scene_pos);
  }
}

void GraphViewer::on_connection_finished(GraphicsNode *from_node,
                                         int           port_from_index,
                                         GraphicsNode *to_node,
                                         int           port_to_index)
{
  if (!this->temp_link || !from_node || !to_node)
    return;

  // End the gesture before handing control to an editor. A rejected request must
  // leave neither a permanent link nor a dangling temporary link in the view.
  this->clear_connection_state();

  const PortType from_type = from_node->get_port_type(port_from_index);
  const PortType to_type = to_node->get_port_type(port_to_index);
  if (from_node == to_node || from_type == to_type)
    return;

  const LinkEndpoints link = from_type == PortType::Output
                                 ? LinkEndpoints{from_node->get_id(),
                                                 from_node->get_port_id(port_from_index),
                                                 to_node->get_id(),
                                                 to_node->get_port_id(port_to_index)}
                                 : LinkEndpoints{to_node->get_id(),
                                                 to_node->get_port_id(port_to_index),
                                                 from_node->get_id(),
                                                 from_node->get_port_id(port_from_index)};
  this->request_connection(link);
}

void GraphViewer::request_connection(const LinkEndpoints &link)
{
  GraphicsNode *node_out = this->get_graphics_node_by_id(link.node_out);
  GraphicsNode *node_in = this->get_graphics_node_by_id(link.node_in);
  if (!node_out || !node_in || node_out == node_in)
    return;

  const int port_out = node_out->get_port_index(link.port_out);
  const int port_in = node_in->get_port_index(link.port_in);
  if (port_out < 0 || port_in < 0 ||
      node_out->get_port_type(port_out) != PortType::Output ||
      node_in->get_port_type(port_in) != PortType::Input)
    return;

  // Legacy behavior: replace the occupied INPUT, regardless of drag direction,
  // then notify the application after the view has changed. An editor override
  // can instead validate the complete replacement before changing either side.
  for (auto *existing : this->get_links())
    if (existing->get_node_in() == node_in && existing->get_port_in_index() == port_in)
    {
      this->delete_graphics_link(existing, true);
      break;
    }

  this->add_link(link.node_out, link.port_out, link.node_in, link.port_in);
  Q_EMIT this->connection_finished(link.node_out,
                                   link.port_out,
                                   link.node_in,
                                   link.port_in);
}

void GraphViewer::request_deletion(const std::vector<std::string>   &node_ids,
                                   const std::vector<LinkEndpoints> &links)
{
  // Resolve each identifier just before use: deleting a node also deletes its
  // incident links, and observers may change the scene during notifications.
  for (const auto &link : links)
    for (auto *existing : this->get_links())
      if (existing->get_node_out() && existing->get_node_in() &&
          endpoints(existing) == link)
      {
        this->delete_graphics_link(existing);
        break;
      }

  for (const auto &node_id : node_ids)
    this->remove_node(node_id);
}

void GraphViewer::on_connection_started(GraphicsNode *from_node, int port_index)
{
  if (!from_node || !this->scene())
    return;

  const auto &port_rects = from_node->get_geometry().port_rects;
  if (port_index < 0 || port_index >= static_cast<int>(port_rects.size()))
    return;

  this->clear_connection_state();

  this->source_node = from_node;
  this->source_port_index = port_index;

  const std::string data_type = from_node->get_data_type(port_index);
  for (auto &[_, node] : this->nodes_by_id)
    if (node)
      node->set_connecting_data_type(data_type);

  const QColor color = get_color_from_data_type(data_type);
  this->temp_link = new GraphicsLink(color, this->current_link_type);

  this->temp_link_start = from_node->scenePos() + port_rects[port_index].center();
  this->temp_link->set_endpoints(this->temp_link_start, this->temp_link_start);
  this->scene()->addItem(this->temp_link);

  Q_EMIT this->connection_started(from_node->get_id(),
                                  from_node->get_port_id(port_index));
}

void GraphViewer::on_persistent_connection_started(GraphicsNode *from_node,
                                                   int           port_index)
{
  this->on_connection_started(from_node, port_index);
  if (!this->temp_link)
    return;

  this->is_persistent_connection_active = true;
  this->temp_link->set_pen_style(Qt::DashLine);
  this->temp_link->setAcceptedMouseButtons(Qt::NoButton);
  this->temp_link->setAcceptHoverEvents(false);
}

void GraphViewer::clear_connection_state()
{
  if (this->temp_link)
  {
    clean_delete_graphics_item(this->temp_link);
    this->temp_link = nullptr;
  }

  if (this->hovered_target_node)
  {
    this->hovered_target_node->reset_is_port_hovered();
    this->hovered_target_node->update();
    this->hovered_target_node = nullptr;
  }

  for (auto &[_, node] : this->nodes_by_id)
    if (node)
      node->set_connecting_data_type({});

  this->source_node = nullptr;
  this->source_port_index = -1;
  this->is_persistent_connection_active = false;
}

void GraphViewer::update_connection_drag(const QPointF &scene_pos)
{
  if (!this->temp_link || !this->scene())
    return;

  this->temp_link->set_endpoints(this->temp_link_start, scene_pos);

  GraphicsNode *target = nullptr;
  for (QGraphicsItem *item : this->scene()->items(scene_pos))
  {
    if (auto *p_node = dynamic_cast<GraphicsNode *>(item))
    {
      if (p_node != this->source_node)
        target = p_node;
      break;
    }
  }

  if (target != this->hovered_target_node)
  {
    if (this->hovered_target_node)
    {
      this->hovered_target_node->reset_is_port_hovered();
      this->hovered_target_node->update();
    }
    this->hovered_target_node = target;
  }

  if (target && this->source_node && this->source_port_index >= 0)
    target->update_port_hover_for_connection(scene_pos,
                                             this->source_node,
                                             this->source_port_index);
}

void GraphViewer::on_node_reload_request(const std::string &node_id)
{
  Logger::log()->trace("GraphViewer::on_node_reload_request {}", node_id);
  Q_EMIT this->node_reload_request(node_id);
}

void GraphViewer::on_node_settings_request(const std::string &node_id)
{
  Logger::log()->trace("GraphViewer::on_node_settings_request {}", node_id);
  Q_EMIT this->node_settings_request(node_id);
}

void GraphViewer::on_node_right_clicked(const std::string &node_id, QPointF scene_pos)
{
  // the right press makes the node the scene's mouse grabber, and the menu
  // opened for it takes the release: without this, the press that closes the
  // menu (e.g. a right-click on another node) would go to this node again
  QTimer::singleShot(0,
                     this,
                     [this]()
                     {
                       if (!this->scene())
                         return;
                       if (QGraphicsItem *grabber = this->scene()->mouseGrabberItem())
                         grabber->ungrabMouse();
                     });

  Q_EMIT this->node_right_clicked(node_id, scene_pos);
}

void GraphViewer::on_update_finished()
{
  if (GN_STYLE->viewer.disable_during_update)
    this->set_enabled(true);

  this->setCursor(Qt::ArrowCursor);
}

void GraphViewer::on_update_started()
{
  this->setCursor(Qt::WaitCursor);

  if (GN_STYLE->viewer.disable_during_update)
    this->set_enabled(false);
}

bool GraphViewer::erase_link(const LinkEndpoints &link)
{
  for (auto *existing : this->get_links())
    if (existing->get_node_out() && existing->get_node_in() &&
        endpoints(existing) == link)
    {
      this->delete_graphics_link(existing, false, false);
      return true;
    }
  return false;
}

bool GraphViewer::erase_node(const std::string &node_id)
{
  if (auto *node = this->get_graphics_node_by_id(node_id))
  {
    this->delete_graphics_node(node, false);
    return true;
  }
  return false;
}

void GraphViewer::remove_link(const std::string &node_out_id,
                              int                port_out,
                              const std::string &node_in_id,
                              int                port_in,
                              bool               link_will_be_replaced)
{
  std::vector<GraphicsLink *> links = this->get_links();
  GraphicsLink               *p_link_to_remove = nullptr;

  for (const auto p_link : links)
  {
    GraphicsNode *p_node_out = p_link->get_node_out();
    GraphicsNode *p_node_in = p_link->get_node_in();

    if (!p_node_out || !p_node_in)
      continue;

    std::string c_out_id = p_node_out->get_id();
    std::string c_in_id = p_node_in->get_id();
    int         c_port_out = p_link->get_port_out_index();
    int         c_port_in = p_link->get_port_in_index();

    if (node_out_id == c_out_id && node_in_id == c_in_id && port_out == c_port_out &&
        port_in == c_port_in)
    {
      p_link_to_remove = p_link;
    }
  }

  if (p_link_to_remove)
    delete_graphics_link(p_link_to_remove, link_will_be_replaced);
}

void GraphViewer::remove_node(const std::string &node_id)
{
  if (!this->scene())
    return;

  auto items = this->scene()->items();

  // in 2 steps, do not mutate "items" while looping
  std::vector<GraphicsNode *> to_remove;

  for (QGraphicsItem *item : items)
    if (GraphicsNode *p_node = dynamic_cast<GraphicsNode *>(item))
      if (p_node->get_id() == node_id)
        to_remove.push_back(p_node);

  for (GraphicsNode *p_node : to_remove)
    this->delete_graphics_node(p_node);
}

void GraphViewer::save_screenshot(const std::string &fname)
{
  const QPixmap pixmap = this->grab();
  if (!pixmap.save(QString::fromStdString(fname)))
    Logger::log()->error("GraphViewer::save_screenshot: failed to save '{}'", fname);
}

void GraphViewer::select_all()
{
  if (!this->scene())
    return;

  // one notification for the whole selection: a node_selected per node would
  // make every viewer switch to (and render) each node in turn
  this->is_selecting_all = true;
  for (QGraphicsItem *item : this->scene()->items())
    item->setSelected(true);
  this->is_selecting_all = false;

  Q_EMIT this->selection_has_changed();
}

void GraphViewer::set_enabled(bool state)
{
  this->setEnabled(state);
  this->setDragMode(QGraphicsView::NoDrag);
}

void GraphViewer::set_node_as_selected(const std::string &node_id)
{
  GraphicsNode *p_node = this->get_graphics_node_by_id(node_id);

  if (p_node)
    p_node->setSelected(true);

  Q_EMIT this->selection_has_changed();
}

void GraphViewer::set_node_inventory(
    const std::map<std::string, std::string> &new_node_inventory)
{
  this->node_inventory = new_node_inventory;
}

void GraphViewer::toggle_link_type()
{
  this->current_link_type = GraphicsLink::next_link_type(this->current_link_type);

  if (!this->scene())
    return;

  for (QGraphicsItem *item : this->scene()->items())
    if (GraphicsLink *p_link = dynamic_cast<GraphicsLink *>(item))
      p_link->set_link_type(this->current_link_type);
}

void GraphViewer::unpin_nodes()
{
  if (!this->scene())
    return;

  for (QGraphicsItem *item : this->scene()->items())
    if (GraphicsNode *p_node = dynamic_cast<GraphicsNode *>(item))
      p_node->set_is_node_pinned(false);
}

void GraphViewer::stop_view_animations()
{
  this->zoom_glide.stop();
  this->zoom_goal = 0.;
  this->fit_glide.stop();
}

bool GraphViewer::viewportEvent(QEvent *event)
{
  // trackpad pinch (macOS), applied directly around the fingers
  auto *gesture = dynamic_cast<QNativeGestureEvent *>(event);
  if (!gesture || gesture->gestureType() != Qt::ZoomNativeGesture)
    return QGraphicsView::viewportEvent(event);

  this->stop_view_animations();
  const qreal current = this->transform().m11();
  this->zoom_anchor = gesture->position().toPoint();
  this->zoom_step(std::clamp(current * (1. + gesture->value()),
                             std::min(this->min_zoom(), current),
                             std::max<qreal>(GN_STYLE->viewer.zoom_max, current)));
  return true;
}

// A touchpad scroll comes in phases or from a device Qt knows as a touchpad. A
// mouse wheel has neither, even when it reports pixel deltas (Linux, high
// resolution wheels), and zooms with a glide.
static bool is_touchpad_scroll(const QWheelEvent *event)
{
  if (event->phase() != Qt::NoScrollPhase)
    return true;

  const QPointingDevice *device = event->pointingDevice();
  return device && device->type() == QInputDevice::DeviceType::TouchPad;
}

void GraphViewer::wheelEvent(QWheelEvent *event)
{
  event->accept();

  const bool touchpad = is_touchpad_scroll(event) && !event->pixelDelta().isNull();

  // touchpad momentum (after the fingers lift) would keep zooming
  const int delta_y = event->angleDelta().y();
  if (delta_y == 0 || event->phase() == Qt::ScrollMomentum)
    return;

  this->fit_glide.stop();

  // 1.2x per wheel notch (120), proportionally less for the small steps of a
  // touchpad; turns that come in during a glide add up on its goal
  const qreal factor = std::pow(1.2, qreal(delta_y) / 120.);
  const qreal current = this->transform().m11();
  const qreal from = this->zoom_goal > 0. ? this->zoom_goal : current;

  // a view already outside the range (e.g. after fitting a tiny graph) may
  // only move back towards it
  const qreal hi = std::max<qreal>(GN_STYLE->viewer.zoom_max, current);
  const qreal lo = std::min(this->min_zoom(), current);
  const qreal target = std::clamp(from * factor, lo, hi);

  if (target == current)
    return;

  this->zoom_anchor = event->position().toPoint();
  this->zoom_glide.stop();

  // a touchpad streams small steps: follow them, a glide per step stutters
  if (touchpad || !Fade::is_enabled() || GN_STYLE->motion.zoom_glide_ms <= 0)
  {
    this->zoom_goal = 0.;
    this->zoom_step(target);
    return;
  }

  this->zoom_goal = target;
  this->zoom_glide.setStartValue(std::log(current));
  this->zoom_glide.setEndValue(std::log(target));
  this->zoom_glide.setDuration(GN_STYLE->motion.zoom_glide_ms);
  this->zoom_glide.start();
}

void GraphViewer::zoom_step(qreal new_scale)
{
  const qreal current = this->transform().m11();
  if (new_scale <= 0. || current <= 0.)
    return;

  // scale, then bring the scene point that was under the anchor back to it
  const QPointF before = this->mapToScene(this->zoom_anchor);
  this->scale(new_scale / current, new_scale / current);
  const QPointF delta = this->mapToScene(this->zoom_anchor) - before;
  this->translate(delta.x(), delta.y());
}

qreal GraphViewer::min_zoom() const
{
  const QRectF bbox = this->get_bounding_box();
  if (bbox.isEmpty())
    return GN_STYLE->viewer.zoom_min;

  const QSizeF view = this->viewport()->size();
  const qreal  fit = 0.8 *
                    std::min(view.width() / bbox.width(), view.height() / bbox.height());
  return std::min<qreal>(GN_STYLE->viewer.zoom_min, fit);
}

void GraphViewer::zoom_to_content()
{
  // a wheel glide still under way would pull the view away from the fit
  this->stop_view_animations();

  QRectF bbox = this->get_bounding_box();
  if (bbox.isEmpty())
    return;

  // add a margin
  float margin_x = 0.3f * bbox.width();
  float margin_y = 0.3f * bbox.height();
  bbox.adjust(-margin_x, -margin_y, margin_x, margin_y);

  const QSizeF view = this->viewport()->size();

  if (!Fade::is_enabled() || GN_STYLE->motion.fit_glide_ms <= 0 || !this->isVisible() ||
      bbox.isEmpty() || view.width() <= 1. || view.height() <= 1.)
  {
    this->fitInView(bbox, Qt::KeepAspectRatio);

    // a graph of one or two nodes would otherwise fill the view
    const qreal scale = this->transform().m11();
    if (scale > GN_STYLE->viewer.zoom_max)
      this->scale(GN_STYLE->viewer.zoom_max / scale, GN_STYLE->viewer.zoom_max / scale);
    return;
  }

  // the same end as fitInView (which keeps a 2 px margin), capped at zoom_max
  const qreal current = this->transform().m11();
  const qreal fit = std::min((view.width() - 4.) / bbox.width(),
                             (view.height() - 4.) / bbox.height());
  const qreal target = std::min<qreal>(GN_STYLE->viewer.zoom_max, fit);

  if (current <= 0. || target <= 0.)
    return;

  this->fit_start_log_scale = std::log(current);
  this->fit_end_log_scale = std::log(target);
  this->fit_start_center = this->mapToScene(this->viewport()->rect().center());
  this->fit_end_center = bbox.center();
  this->fit_glide.setStartValue(0.);
  this->fit_glide.setEndValue(1.);
  this->fit_glide.setDuration(GN_STYLE->motion.fit_glide_ms);
  this->fit_glide.start();
}

void GraphViewer::update_style()
{
  this->setBackgroundBrush(QBrush(GN_STYLE->viewer.color_bg));

  for (GraphicsLink *link : this->get_links())
    link->update_color();

  if (this->scene())
    this->scene()->update();

  if (this->viewport())
    this->viewport()->update();
}

} // namespace gngui
