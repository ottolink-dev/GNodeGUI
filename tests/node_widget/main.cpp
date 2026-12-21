#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QSignalSpy>
#include <QtTest>

#include "common/test_proxies.hpp"
#include "gnodegui/graph_viewer.hpp"
#include "gnodegui/graphics_comment.hpp"
#include "gnodegui/graphics_node.hpp"
#include "gnodegui/style.hpp"
#include "gnodegui/utils.hpp"

using gngui_test::SimpleProxy;

class NodeWidgetTest : public QObject
{
  Q_OBJECT

private Q_SLOTS:
  void initTestCase()
  {
    GN_STYLE->viewer.add_toolbar = false;
    qRegisterMetaType<std::string>();
  }

  void widget_lifecycle_and_getter()
  {
    auto *proxy = new SimpleProxy("WidgetNode", "simple_node");
    auto *node = new gngui::GraphicsNode(proxy);

    // Initially no widget attached
    QCOMPARE(node->get_widget(), nullptr);

    // Attach a widget
    QPointer<QLabel> label = new QLabel("Hello Node");
    node->set_widget(label, QSize(100, 30));

    QCOMPARE(node->get_widget(), label.data());
    QVERIFY(node->get_geometry().full_width > 0);
    QVERIFY(node->get_geometry().full_height > 0);

    // Replace with a new widget
    QPointer<QPushButton> button = new QPushButton("Click Me");
    node->set_widget(button, QSize(120, 40));

    QCOMPARE(node->get_widget(), button.data());

    // Visibility toggle
    node->set_widget_visibility(false);
    QVERIFY(!button->isVisible());

    node->set_widget_visibility(true);
    QVERIFY(button->isVisible());

    delete node;
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    // Both replaced and final attached widgets must be cleaned up (no leak)
    QVERIFY(label.isNull());
    QVERIFY(button.isNull());

    delete proxy;
  }

  void widget_attached_while_hidden_stays_hidden()
  {
    auto *proxy = new SimpleProxy("HiddenWidgetNode", "hidden_node");
    auto *node = new gngui::GraphicsNode(proxy);
    node->set_widget_visibility(false);

    QPointer<QLabel> label = new QLabel("Hidden");
    node->set_widget(label, QSize(80, 24));

    QVERIFY(!label->isVisible());

    delete node;
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(label.isNull());
    delete proxy;
  }

  void proxy_signal_after_node_destruction_is_safe()
  {
    auto *proxy = new SimpleProxy("Ephemeral", "ephemeral");
    auto *node = new gngui::GraphicsNode(proxy);

    delete node;

    // Must not use-after-free when the surviving proxy emits signals
    Q_EMIT proxy->ports_changed();
    Q_EMIT proxy->comment_changed();

    delete proxy;
  }

  void long_caption_expands_body_and_header()
  {
    auto *proxy = new SimpleProxy(
        "A very long node caption that exceeds the default width significantly",
        "long_caption");
    auto *node = new gngui::GraphicsNode(proxy);

    const auto &geo = node->get_geometry();
    QVERIFY(geo.body_rect.width() > GN_STYLE->node.width);
    QCOMPARE(geo.header_rect.width(), geo.body_rect.width());
    QVERIFY(std::abs(geo.body_rect.right() -
                     (geo.full_width - 2. * GN_STYLE->node.port_radius)) <= 1.5);

    delete node;
    delete proxy;
  }

  void comment_change_updates_geometry_including_clear()
  {
    auto *proxy = new SimpleProxy("Commented", "commented");
    auto *node = new gngui::GraphicsNode(proxy);
    const int base_height = node->get_geometry().full_height;

    proxy->set_comment("Line one of a multi-word comment that wraps inside the node.");
    const int expanded_height = node->get_geometry().full_height;
    QVERIFY(expanded_height > base_height);

    proxy->set_comment({});
    QCOMPARE(node->get_geometry().full_height, base_height);

    delete node;
    delete proxy;
  }

  void graphics_comment_wraps_within_padded_width()
  {
    gngui::GraphicsComment comment;
    const std::string      text =
        "The quick brown fox jumps over the lazy dog repeatedly to force wrapping.";
    comment.set_comment_text(text);

    const float  padding = 2.f * GN_STYLE->comment.rounding_radius;
    const int    text_width = static_cast<int>(GN_STYLE->comment.width - 2.f * padding);
    QFontMetrics fm(QApplication::font());
    const QRect  expected = fm.boundingRect(
        QRect(0, 0, text_width, INT_MAX),
        Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
        QString::fromStdString(text));

    QVERIFY(comment.rect().height() >= expected.height() + 2.f * padding - 0.5f);
  }

  void port_bounds_check()
  {
    auto *proxy = new SimpleProxy("WidgetNode", "simple_node");
    auto *node = new gngui::GraphicsNode(proxy);

    // In-bounds checks
    QVERIFY(node->is_port_available(0)); // Input port, not connected
    QVERIFY(node->is_port_available(1)); // Output port, always available

    // Out-of-bounds checks should safely return false, no crash/assertion
    QVERIFY(!node->is_port_available(-1));
    QVERIFY(!node->is_port_available(2));
    QVERIFY(!node->is_port_available(99));

    // set_is_port_connected out-of-bounds should safely do nothing
    node->set_is_port_connected(-1, nullptr);
    node->set_is_port_connected(99, nullptr);

    delete node;
    delete proxy;
  }

  void clean_delete_unparented()
  {
    auto *proxy = new SimpleProxy("WidgetNode", "simple_node");
    auto *node = new gngui::GraphicsNode(proxy);

    gngui::clean_delete_graphics_item(node);

    delete proxy;
  }

  void graph_viewer_owns_scene_and_destroys_links_safely()
  {
    auto *viewer = new gngui::GraphViewer();
    auto *p1 = new SimpleProxy("A", "a");
    auto *p2 = new SimpleProxy("B", "b");
    p1->setParent(viewer);
    p2->setParent(viewer);

    viewer->add_node(p1, QPointF(0, 0), "a");
    viewer->add_node(p2, QPointF(300, 0), "b");
    viewer->add_link("a", "out", "b", "in");

    // No manual scene()->setParent(this) workaround required
    QCOMPARE(viewer->scene()->parent(), viewer);
    delete viewer;
  }
};

QTEST_MAIN(NodeWidgetTest)
#include "main.moc"
