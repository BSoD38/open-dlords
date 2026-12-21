#pragma once

#include <span>
#include <string>

int cmd_level(std::span<const std::string> args);
int cmd_levelents(std::span<const std::string> args);
int cmd_levelobj(std::span<const std::string> args);
