#pragma once
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "gnodegui/node_proxy.hpp"

namespace gngui_test
{

struct PortDef
{
  std::string     caption;
  gngui::PortType type = gngui::PortType::Input;
  std::string     data_type = "float";
};

class SimpleProxy : public gngui::NodeProxy
{
public:
  explicit SimpleProxy(std::string caption = "Test", std::string id = {})
      : id(std::move(id)), caption(std::move(caption))
  {
  }

  std::string get_id() const override { return this->id; }
  void        set_id(const std::string &value) override { this->id = value; }
  std::string get_caption() const override { return this->caption; }
  std::string get_category() const override { return "Test"; }
  std::string get_comment() const override { return this->comment; }
  std::string get_tool_tip_text() const override { return this->tooltip; }
  int         get_nports() const override { return 2; }
  std::string get_port_caption(int port) const override { return port ? "out" : "in"; }
  gngui::PortType get_port_type(int port) const override
  {
    return port ? gngui::PortType::Output : gngui::PortType::Input;
  }
  std::string get_data_type(int) const override { return this->data_type; }
  void       *get_data_ref(int) const override { return nullptr; }

  void set_comment(const std::string &value)
  {
    this->comment = value;
    Q_EMIT this->comment_changed();
  }

  std::string id;
  std::string caption;
  std::string comment;
  std::string tooltip = "Tooltip";
  std::string data_type = "float";
};

class DynamicProxy : public gngui::NodeProxy
{
public:
  std::string get_id() const override { return this->id; }
  void        set_id(const std::string &value) override { this->id = value; }
  std::string get_caption() const override { return "DynamicTest"; }
  std::string get_category() const override { return "Test"; }
  std::string get_tool_tip_text() const override { return {}; }
  int         get_nports() const override { return static_cast<int>(this->ports.size()); }
  std::string get_port_caption(int port) const override
  {
    return this->ports[port].caption;
  }
  gngui::PortType get_port_type(int port) const override
  {
    return this->ports[port].type;
  }
  std::string get_data_type(int port) const override
  {
    return this->ports[port].data_type;
  }
  void *get_data_ref(int) const override { return nullptr; }

  std::unordered_map<std::string, std::string> consume_port_renames() override
  {
    return std::exchange(this->pending_renames, {});
  }

  void set_ports(const std::vector<PortDef> &new_ports)
  {
    this->ports = new_ports;
    Q_EMIT this->ports_changed();
  }

  std::vector<PortDef>                         ports;
  std::unordered_map<std::string, std::string> pending_renames;

private:
  std::string id;
};

} // namespace gngui_test
