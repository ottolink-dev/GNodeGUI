/* Copyright (c) 2024 Otto Link. Distributed under the terms of the GNU General
 * Public License. The full license is in the file LICENSE, distributed with
 * this software. */
#include "gnodegui/logger.hpp"

namespace gngui
{

std::shared_ptr<spdlog::logger> &Logger::log()
{
  static std::shared_ptr<spdlog::logger> instance = []()
  {
    auto logger = spdlog::stdout_color_mt("console_gnodegui");
    logger->set_pattern("[gngui-] [%H:%M:%S] [%^---%L---%$] %v");
    logger->set_level(spdlog::level::info);
    return logger;
  }();

  return instance;
}

} // namespace gngui
