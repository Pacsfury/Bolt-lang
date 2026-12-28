#include <functional>
#include <type_traits>
#include <unordered_map>
#include <variant>
#include <vector>

#include "../../debug/errors.hpp"
#include "../astgen/astgen.hpp"
#include "functions.hpp"
#include "structure.hpp"
#include "variables.hpp"

void checkAST(const AST& ast) {
    clearFunctions();
    for (const Node& node : ast.nodes) {
        if (const FnDef* function = std::get_if<FnDef>(&node.data)) {
            saveFunction(*function);
        }
    }

    ScopeTable scopes;
    enterScope(scopes);
    using TypeScopes = std::vector<std::unordered_map<std::size_t, std::string>>;
    TypeScopes type_scopes;
    type_scopes.emplace_back();
    size_t scope_depth = 0;
    const FnDef* pending_function = nullptr;
    const FnDef* current_function = nullptr;
    size_t function_scope_depth = 0;
    const auto is_expression = [&](NodeId id, size_t before) {
        if (id >= before || id >= ast.nodes.size()) {
            return false;
        }
        const auto& data = ast.nodes[id].data;
        return std::holds_alternative<Literal>(data) || std::holds_alternative<VarRead>(data) ||
               std::holds_alternative<iBinOpNode>(data) || std::holds_alternative<FnCall>(data);
    };
    const auto variable_type = [&](std::size_t index) {
        for (auto it = type_scopes.rbegin(); it != type_scopes.rend(); ++it) {
            const auto found = it->find(index);
            if (found != it->end()) {
                return found->second;
            }
        }
        return std::string{};
    };
    std::function<std::string(NodeId)> expression_type;
    expression_type = [&](NodeId id) -> std::string {
        if (id >= ast.nodes.size()) {
            return {};
        }
        const Node& node = ast.nodes[id];
        if (const Literal* literal = std::get_if<Literal>(&node.data)) {
            if (literal->is_string) {
                return "str";
            }
            return literal->is_char ? "char" : "int";
        }
        if (const VarRead* read = std::get_if<VarRead>(&node.data)) {
            return variable_type(read->name_index);
        }
        if (const iBinOpNode* operation = std::get_if<iBinOpNode>(&node.data)) {
            const std::string left = expression_type(operation->left);
            const std::string right = expression_type(operation->right);
            return !left.empty() && left == right ? left : std::string{};
        }
        if (const FnCall* call = std::get_if<FnCall>(&node.data)) {
            const FnDef* function = getFunction(call->name);
            return function == nullptr ? std::string{} : function->return_type;
        }
        return {};
    };

    for (size_t index = 0; index < ast.nodes.size(); ++index) {
        const Node& n = ast.nodes[index];
        std::visit(
            [&](const auto& value) {
                using T = std::decay_t<decltype(value)>;

                if constexpr (std::is_same_v<T, ScopeBegin>) {
                    enterScope(scopes);
                    type_scopes.emplace_back();
                    ++scope_depth;
                    if (pending_function != nullptr && pending_function->body == index) {
                        for (const FnArg& arg : pending_function->args) {
                            registervar(scopes, arg.name_index, ast.strings[arg.name_index], false);
                            type_scopes.back()[arg.name_index] = arg.type;
                        }
                        current_function = pending_function;
                        function_scope_depth = scope_depth;
                        pending_function = nullptr;
                    }
                } else if constexpr (std::is_same_v<T, ScopeEnd>) {
                    if (scope_depth == 0) {
                        throwError("Bolt Syntax Error: unmatched '}'");
                    }
                    const bool function_scope_end = current_function != nullptr && scope_depth == function_scope_depth;
                    exitScope(scopes);
                    if (type_scopes.size() > 1) {
                        type_scopes.pop_back();
                    }
                    --scope_depth;
                    if (function_scope_end) {
                        current_function = nullptr;
                        function_scope_depth = 0;
                    }
                } else if constexpr (std::is_same_v<T, VarDecl>) {
                    registervar(scopes, value.name_index, ast.strings[value.name_index], value.isconst);
                    type_scopes.back()[value.name_index] = value.type;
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
                } else if constexpr (std::is_same_v<T, FnCall>) {
                    checkFunctionCall(value.name, value.args.size());
                    const FnDef* function = getFunction(value.name);
                    for (NodeId arg : value.args) {
                        if (!is_expression(arg, index)) {
                            throwError("Bolt Compile Error: Invalid function argument");
                        }
                    }
                    for (std::size_t arg_index = 0; arg_index < value.args.size(); ++arg_index) {
                        const std::string actual_type = expression_type(value.args[arg_index]);
                        if (actual_type.empty() || actual_type != function->args[arg_index].type) {
                            throwError("Bolt Compile Error: Incorrect argument type for function '" + value.name + "'");
                        }
                    }
                } else if constexpr (std::is_same_v<T, ReturnNode>) {
                    if (current_function == nullptr) {
                        throwError("Bolt Compile Error: 'ret' outside function");
                    }
                    const std::string actual_type = expression_type(value.expression);
                    if (current_function->return_type.empty() || actual_type != current_function->return_type) {
                        throwError("Bolt Compile Error: Incorrect return type for function '" + current_function->name + "'");
                    }
                }
            },
            n.data);
    }

    if (scope_depth != 0) {
        throwError("Bolt Syntax Error: unmatched '{'");
    }
}