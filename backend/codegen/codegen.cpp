#include <algorithm>
#include <cstdint>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <variant>
#include <vector>

#include "../../common/bytecode.h"
#include "../../debug/errors.hpp"
#include "../../frontend/astgen/astgen.hpp"
#include "codegen.hpp"

namespace {
void emit_u8(std::vector<uint8_t>& out, uint8_t v) { out.push_back(v); }

void emit_u32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back((v >> 24) & 0xFF);
    out.push_back((v >> 16) & 0xFF);
    out.push_back((v >> 8) & 0xFF);
    out.push_back((v >> 0) & 0xFF);
}

void patch_u32(std::vector<uint8_t>& out, size_t offset, uint32_t value) {
    out[offset] = (value >> 24) & 0xFF;
    out[offset + 1] = (value >> 16) & 0xFF;
    out[offset + 2] = (value >> 8) & 0xFF;
    out[offset + 3] = value & 0xFF;
}

uint32_t code_offset(const std::vector<uint8_t>& bytecode) { return static_cast<uint32_t>(bytecode.size() - 4); }

struct IfPatch {
    size_t then_end;
    size_t else_end;
    size_t condition_target;
    size_t end_target = 0;
};
struct WhilePatch {
    size_t body_end;
    size_t condition_start;
    size_t condition_target;
};
struct FnPatch {
    size_t body_end;
    size_t skip_target;
};
struct CallPatch {
    size_t target;
    std::string name;
};

size_t expression_start(const AST& ast, NodeId node_id) {
    if (const auto* operation = std::get_if<iBinOpNode>(&ast.nodes[node_id].data)) {
        return std::min(expression_start(ast, operation->left), expression_start(ast, operation->right));
    }
    return node_id;
}
}  // namespace

std::pair<std::vector<uint8_t>, std::vector<uint8_t>> generateBytecode(const AST& ast) {
    size_t cpoolidx = 0;
    std::vector<uint8_t> bytecode;
    std::vector<uint8_t> cpool;
    bytecode.reserve(ast.nodes.size() * 8);
    auto add_cpool_string = [&](const std::string& value) {
        cpool.insert(cpool.end(), value.begin(), value.end());
        emit_u8(cpool, 0x0A);
        return static_cast<uint32_t>(++cpoolidx);
    };
    emit_u8(bytecode, 'B');
    emit_u8(bytecode, 'O');
    emit_u8(bytecode, 'L');
    emit_u8(bytecode, 'T');

    std::vector<size_t> scope_end_for_begin(ast.nodes.size(), ast.nodes.size());
    std::vector<size_t> scope_begins;
    for (size_t index = 0; index < ast.nodes.size(); ++index) {
        if (std::holds_alternative<ScopeBegin>(ast.nodes[index].data)) {
            scope_begins.push_back(index);
        } else if (std::holds_alternative<ScopeEnd>(ast.nodes[index].data) && !scope_begins.empty()) {
            scope_end_for_begin[scope_begins.back()] = index;
            scope_begins.pop_back();
        }
    }
    std::vector<size_t> node_code_offsets(ast.nodes.size());
    std::vector<std::variant<IfPatch, WhilePatch>> control_patches;
    std::vector<FnPatch> fn_patches;
    std::vector<CallPatch> call_patches;
    std::unordered_map<std::string, const FnDef*> functions;
    std::unordered_map<std::string, uint32_t> function_offsets;

    for (const Node& node : ast.nodes) {
        if (const auto* function = std::get_if<FnDef>(&node.data)) {
            functions[function->name] = function;
        }
    }

    for (size_t index = 0; index < ast.nodes.size(); ++index) {
        node_code_offsets[index] = code_offset(bytecode);
        const auto& node = ast.nodes[index];
        std::visit(
            [&](const auto& value) {
                using T = std::decay_t<decltype(value)>;

                if constexpr (std::is_same_v<T, ScopeBegin>) {
                    // Scope markers are compile-time only.
                } else if constexpr (std::is_same_v<T, ScopeEnd>) {
                    if (!control_patches.empty()) {
                        if (auto* patch = std::get_if<IfPatch>(&control_patches.back())) {
                            if (patch->then_end == index) {
                                if (patch->else_end == ast.nodes.size()) {
                                    patch_u32(bytecode, patch->condition_target, code_offset(bytecode));
                                    control_patches.pop_back();
                                } else {
                                    emit_u8(bytecode, OP_JMP);
                                    patch->end_target = bytecode.size();
                                    emit_u32(bytecode, 0);
                                    patch_u32(bytecode, patch->condition_target, code_offset(bytecode));
                                }
                            } else if (patch->else_end == index) {
                                patch_u32(bytecode, patch->end_target, code_offset(bytecode));
                                control_patches.pop_back();
                            }
                        } else {
                            const WhilePatch& while_patch = std::get<WhilePatch>(control_patches.back());
                            if (while_patch.body_end == index) {
                                emit_u8(bytecode, OP_JMP);
                                emit_u32(bytecode, static_cast<uint32_t>(while_patch.condition_start));
                                patch_u32(bytecode, while_patch.condition_target, code_offset(bytecode));
                                control_patches.pop_back();
                            }
                        }
                    }
                    if (!fn_patches.empty() && fn_patches.back().body_end == index) {
                        emit_u8(bytecode, OP_RET);
                        patch_u32(bytecode, fn_patches.back().skip_target, code_offset(bytecode));
                        fn_patches.pop_back();
                    }
                } else if constexpr (std::is_same_v<T, VarDecl>) {
                    emit_u8(bytecode, OP_STORE);
                    emit_u32(bytecode,
                             static_cast<uint32_t>(value.runtime_index >= 0 ? value.runtime_index : value.name_index));
                } else if constexpr (std::is_same_v<T, VarChange>) {
                    emit_u8(bytecode, OP_STORE);
                    emit_u32(bytecode,
                             static_cast<uint32_t>(value.runtime_index >= 0 ? value.runtime_index : value.name_index));
                } else if constexpr (std::is_same_v<T, VarRead>) {
                    emit_u8(bytecode, OP_LOAD);
                    emit_u32(bytecode,
                             static_cast<uint32_t>(value.runtime_index >= 0 ? value.runtime_index : value.name_index));
                } else if constexpr (std::is_same_v<T, Literal>) {
                    uint32_t literal = static_cast<uint32_t>(value.value);
                    if (value.is_string) {
                        literal = add_cpool_string(ast.strings[value.value]);
                    }
                    emit_u8(bytecode, OP_PUSH);
                    emit_u32(bytecode, literal);
                } else if constexpr (std::is_same_v<T, WriteNode>) {
                    if (value.variable_index >= 0) {
                        emit_u8(bytecode, OP_LOAD);
                        emit_u32(bytecode, static_cast<uint32_t>(value.runtime_index >= 0 ? value.runtime_index
                                                                                          : value.variable_index));
                        emit_u8(bytecode, OP_PRINT_VAR);
                    } else {
                        const uint32_t string_index = add_cpool_string(value.str);
                        emit_u8(bytecode, OP_PRINT);
                        emit_u32(bytecode, string_index);
                    }
                } else if constexpr (std::is_same_v<T, iBinOpNode>) {
                    uint8_t operation = OP_ADD;
                    switch (value.op) {
                        case '+':
                            operation = OP_ADD;
                            break;
                        case '-':
                            operation = OP_SUB;
                            break;
                        case '*':
                            operation = OP_MUL;
                            break;
                        case '/':
                            operation = OP_DIV;
                            break;
                        case '=':
                            operation = OP_EQU;
                            break;
                        case '!':
                            operation = OP_NEQ;
                            break;
                    }
                    emit_u8(bytecode, operation);
                } else if constexpr (std::is_same_v<T, ReadNode>) {
                    emit_u8(bytecode, OP_READ);
                    emit_u8(bytecode, OP_STORE);
                    emit_u32(bytecode,
                             static_cast<uint32_t>(value.runtime_index >= 0 ? value.runtime_index : value.var_idx));
                } else if constexpr (std::is_same_v<T, IfStmt>) {
                    emit_u8(bytecode, OP_JZ);
                    const size_t condition_target = bytecode.size();
                    emit_u32(bytecode, 0);
                    const NodeId no_else = static_cast<NodeId>(-1);
                    const size_t then_end = scope_end_for_begin[value.then_do];
                    const size_t else_end =
                        value.else_do == no_else ? ast.nodes.size() : scope_end_for_begin[value.else_do];
                    control_patches.push_back(IfPatch{then_end, else_end, condition_target});
                } else if constexpr (std::is_same_v<T, WhileStmt>) {
                    emit_u8(bytecode, OP_JZ);
                    const size_t condition_target = bytecode.size();
                    emit_u32(bytecode, 0);
                    const size_t body_end = scope_end_for_begin[value.code];
                    const size_t condition_node = expression_start(ast, value.condition);
                    control_patches.push_back(
                        WhilePatch{body_end, node_code_offsets[condition_node], condition_target});
                } else if constexpr (std::is_same_v<T, FnDef>) {
                    emit_u8(bytecode, OP_JMP);
                    const size_t skip_target = bytecode.size();
                    emit_u32(bytecode, 0);
                    function_offsets[value.name] = code_offset(bytecode);
                    fn_patches.push_back(FnPatch{scope_end_for_begin[value.body], skip_target});

                    for (auto arg = value.args.rbegin(); arg != value.args.rend(); ++arg) {
                        emit_u8(bytecode, OP_STORE);
                        emit_u32(bytecode,
                                 static_cast<uint32_t>(arg->runtime_index >= 0 ? arg->runtime_index : arg->name_index));
                    }
                } else if constexpr (std::is_same_v<T, FnCall>) {
                    const auto function = functions.find(value.name);
                    if (function == functions.end()) {
                        throwError("Bolt Compile Error: Function '" + value.name + "' is not defined");
                    }
                    if (value.args.size() != function->second->args.size()) {
                        throwError("Bolt Compile Error: Function '" + value.name +
                                   "' called with wrong number of arguments");
                    }

                    emit_u8(bytecode, OP_CALL);
                    call_patches.push_back(CallPatch{bytecode.size(), value.name});
                    emit_u32(bytecode, 0);
                }
            },
            node.data);
    }

    emit_u8(bytecode, OP_HALT);
    for (const CallPatch& patch : call_patches) {
        patch_u32(bytecode, patch.target, function_offsets[patch.name]);
    }
    return {bytecode, cpool};
}