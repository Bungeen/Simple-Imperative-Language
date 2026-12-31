#pragma once

#include <vector>

#include "command.h"

class Stmt;

std::vector<Command> compile(const Stmt& program);
