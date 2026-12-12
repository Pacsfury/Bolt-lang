#include <type_traits>
#include <variant>
#include <vector>

#include "../../debug/errors.hpp"
#include "../astgen/astgen.hpp"
#include "structure.hpp"
#include "variables.hpp"

void checkAST(const AST& ast) {
    ScopeTable scopes;
    enterScope(scopes);
    size_t scope_depth = 0;
    const FnDef* pending_function = nullptr;
    const auto is_expression = [&](NodeId id, size_t before) {
        if (id >= before || id >= ast.nodes.size()) {
            return false;
        }
        const auto& data = ast.nodes[id].data;
        return std::holds_alternative<Literal>(data) || std::holds_alternative<VarRead>(data) ||
               std::holds_alternative<iBinOpNode>(data) || std::holds_alternative<FnCall>(data);
    };

    for (size_t index = 0; index < ast.nodes.size(); ++index) {
        const Node& n = ast.nodes[index];
        std::visit(
            [&](const auto& value) {
                using T = std::decay_t<decltype(value)>;

                if constexpr (std::is_same_v<T, ScopeBegin>) {
                    enterScope(scopes);
                    ++scope_depth;
                    if (pending_function != nullptr && pending_function->body == index) {
                        for (const FnArg& arg : pending_function->args) {
                            registervar(scopes, arg.name_index, ast.strings[arg.name_index], false);
                        }
                        pending_function = nullptr;
                    }
                } else if constexpr (std::is_same_v<T, ScopeEnd>) {
                    if (scope_depth == 0) {
                        throwError("Bolt Syntax Error: unmatched '}'");
                    }
                    exitScope(scopes);
                    --scope_depth;
                } else if constexpr (std::is_same_v<T, VarDecl>) {
                    registervar(scopes, value.name_index, ast.strings[value.name_index], value.isconst);
                } else if constexpr (std::is_same_v<T, VarChange>) {
                    checkAssignment(scopes, value.name_index, ast.strings[value.name_index]);
                } else if constexpr (std::is_same_v<T, VarRead>) {
                    checkVariableRead(scopes, value.name_index, ast.strings[value.name_index]);
                } else if constexpr (std::is_same_v<T, WriteNode>) {
                    if (value.variable_index >= 0) {
                        checkVariableRead(scopes, value.variable_index, ast.strings[value.variable_index]);
                    }
                } else if constexpr (std::is_same_v<T, iBinOpNode>) {
                    if (!is_expression(value.left, index) || !is_expression(value.right, index)) {
                        throwError("Bolt Compile Error: Invalid integer binary operation");
                    }
                } else if constexpr (std::is_same_v<T, IfStmt>) {
                    const NodeId no_else = static_cast<NodeId>(-1);
                    if (!is_expression(value.condition, index)) {
                        throwError("Bolt Compile Error: Invalid if condition");
                    }
                    if (value.then_do != index + 1 || value.then_do >= ast.nodes.size() ||
                        !std::holds_alternative<ScopeBegin>(ast.nodes[value.then_do].data)) {
                        throwError("Bolt Compile Error: Invalid if body");
                    }
                    if (value.else_do != no_else &&
                        (value.else_do <= value.then_do || value.else_do >= ast.nodes.size() ||
                         !std::holds_alternative<ScopeBegin>(ast.nodes[value.else_do].data))) {
                        throwError("Bolt Compile Error: Invalid else body");
                    }
                } else if constexpr (std::is_same_v<T, ReadNode>) {
                    checkAssignment(scopes, value.var_idx, ast.strings[value.var_idx]);
                } else if constexpr (std::is_same_v<T, FnDef>) {
                    pending_function = &value;
                }
            },
            n.data);
    }

    if (scope_depth != 0) {
        throwError("Bolt Syntax Error: unmatched '{'");
    }
}