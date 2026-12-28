#include <unordered_map>

#include "../../debug/errors.hpp"
#include "functions.hpp"

namespace {
std::unordered_map<std::string, const FnDef*> functions;
}

void clearFunctions() {
    functions.clear();
}

void saveFunction(const FnDef& function) {
    if (!functions.emplace(function.name, &function).second) {
        throwError("Bolt Compile Error: Redeclared function '" + function.name + "'");
    }
}

void checkFunctionCall(const std::string& name, std::size_t arg_count) {
    const auto found = functions.find(name);
    if (found == functions.end()) {
        throwError("Bolt Compile Error: Function '" + name + "' is undeclared");
    }
    if (found->second->args.size() != arg_count) {
        throwError("Bolt Compile Error: Function '" + name + "' expects " +
                   std::to_string(found->second->args.size()) + " argument(s)");
    }
}

const FnDef* getFunction(const std::string& name) {
    const auto found = functions.find(name);
    return found == functions.end() ? nullptr : found->second;
}
