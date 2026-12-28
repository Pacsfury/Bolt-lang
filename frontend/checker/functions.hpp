#pragma once

#include <cstddef>
#include <string>

#include "../astgen/astgen.hpp"

void clearFunctions();
void saveFunction(const FnDef& function);
void checkFunctionCall(const std::string& name, std::size_t arg_count);
const FnDef* getFunction(const std::string& name);
