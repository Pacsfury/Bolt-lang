#include <string>
#include <vector>

#include "../../debug/errors.hpp"
#include "../lexer/tokens.hpp"
#include "astgen.hpp"

namespace {
const Token& peek_token(const ParserState& state) {
    static const Token eof_token{tokens::eof, ""};
    return state.index < state.tokens.size() ? state.tokens[state.index] : eof_token;
}

const Token& consume_token(ParserState& state) {
    const Token& token = peek_token(state);
    if (state.index < state.tokens.size()) {
        ++state.index;
    }
    return token;
}

int operator_precedence(tokens type) {
    switch (type) {
        case tokens::notequal:
        case tokens::equalequal:
            return 0;
        case tokens::plus:
        case tokens::minus:
            return 1;
        case tokens::star:
        case tokens::slash:
            return 2;
        default:
            return -1;
    }
}

char operator_character(tokens type) {
    switch (type) {
        case tokens::notequal:
            return '!';
        case tokens::equalequal:
            return '=';
        case tokens::plus:
            return '+';
        case tokens::minus:
            return '-';
        case tokens::star:
            return '*';
        case tokens::slash:
            return '/';
        default:
            throwError("Bolt Syntax Error: expected arithmetic operator");
            return '\0';
    }
}

std::string infer_type(const Token& current) {
    switch (current.type) {
        case tokens::c_int: {
            return "int";
        }
        case tokens::c_char: {
            return "char";
        }
        case tokens::c_str: {
            return "str";
        }
        case tokens::identifier: {
            return current.value;
        }
    }
    return "int";
}

NodeId parse_primary(ParserState& state, AST& ast) {
    const Token& current = consume_token(state);

    switch (current.type) {
        case tokens::c_int: {
            return ast.add_node(Node{Literal{std::stoi(std::string(current.value))}});
        }
        case tokens::c_char: {
            return ast.add_node(Node{Literal{static_cast<unsigned char>(current.value[0])}});
        }
        case tokens::c_str: {
            return ast.add_node(Node{Literal{ast.add_string(current.value), true}});
        }
        case tokens::identifier: {
            if (peek_token(state).type == tokens::l_paren) {
                consume_token(state);
                FnCall call;
                call.name = current.value;

                while (peek_token(state).type != tokens::r_paren) {
                    call.args.push_back(parse_expression(state, ast));
                    if (peek_token(state).type == tokens::comma) {
                        consume_token(state);
                    } else if (peek_token(state).type != tokens::r_paren) {
                        throwError("Bolt Syntax Error: expected ',' or ')' after a function argument");
                    }
                }

                consume_token(state);
                return ast.add_node(Node{call});
            }

            const int name_index = ast.add_string(current.value);
            int runtime_index = -1;
            if (state.runtime_scopes != nullptr) {
                for (auto it = state.runtime_scopes->rbegin(); it != state.runtime_scopes->rend(); ++it) {
                    const auto found = it->find(std::string(current.value));
                    if (found != it->end()) {
                        runtime_index = found->second;
                        break;
                    }
                }
            }
            VarRead read{name_index, runtime_index};
            return ast.add_node(Node{read});
        }
    }
    throwError("Bolt Syntax Error: unrecognized operation or value type");
    return 0;
}

NodeId parse_expression(ParserState& state, AST& ast, int minimum_precedence) {
    NodeId left = parse_primary(state, ast);

    while (operator_precedence(peek_token(state).type) >= minimum_precedence) {
        const Token& operation = consume_token(state);
        int precedence = operator_precedence(operation.type);
        NodeId right = parse_expression(state, ast, precedence + 1);
        left = ast.add_node(Node{iBinOpNode{left, right, operator_character(operation.type)}});
    }

    return left;
}
}  // namespace

NodeId parse_expression(ParserState& state, AST& ast) {
    return parse_expression(state, ast, 0);
}

AST createAST(const std::vector<Token>& tokens) {
    AST ast;
    ast.nodes.reserve(tokens.size() * 2);
    ast.strings.reserve(tokens.size());
    ast.string_to_index.reserve(tokens.size());
    std::vector<int> string_values;
    std::vector<bool> runtime_string_values;
    size_t scope_depth = 0;
    std::vector<std::unordered_map<std::string, int>> runtime_scopes;
    runtime_scopes.emplace_back();
    struct IfScope {
        NodeId node;
        size_t depth;
    };
    std::vector<IfScope> if_scopes;
    int next_runtime_slot = 0;
    ParserState state{0, tokens, &runtime_scopes, &next_runtime_slot};

    auto ensure_variable_slot = [&](int name_index) {
        const size_t required_size = static_cast<size_t>(name_index) + 1;
        if (string_values.size() < required_size) {
            string_values.resize(required_size, -1);
            runtime_string_values.resize(required_size, false);
        }
    };

    auto remember_string_value = [&](int name_index, const Token& value) {
        ensure_variable_slot(name_index);
        int string_index = -1;
        bool is_runtime_string = false;
        if (value.type == tokens::c_str || value.type == tokens::c_char) {
            string_index = ast.add_string(value.value);
        } else if (value.type == tokens::identifier) {
            const auto source = ast.string_to_index.find(value.value);
            if (source != ast.string_to_index.end() && source->second >= 0 &&
                static_cast<size_t>(source->second) < string_values.size() &&
                string_values[source->second] != -1) {
                string_index = string_values[source->second];
                is_runtime_string = runtime_string_values[source->second];
            }
        }
        string_values[name_index] = string_index;
        runtime_string_values[name_index] = is_runtime_string;
    };

    while (peek_token(state).type != tokens::eof) {
        const Token& actual = peek_token(state);

        switch (actual.type) {
            case tokens::scope_begin:
                consume_token(state);
                ast.add_node(Node{ScopeBegin{}});
                ++scope_depth;
                runtime_scopes.emplace_back();
                break;
            case tokens::scope_end:
                if (scope_depth == 0) {
                    throwError("Bolt Syntax Error: unmatched '}'");
                }
                consume_token(state);
                ast.add_node(Node{ScopeEnd{}});
                --scope_depth;
                runtime_scopes.pop_back();
                if (!if_scopes.empty() && if_scopes.back().depth == scope_depth + 1) {
                    IfScope& if_scope = if_scopes.back();
                    if (std::holds_alternative<IfStmt>(ast.nodes[if_scope.node].data)) {
                        if (peek_token(state).type == tokens::identifier && peek_token(state).value == "else") {
                            consume_token(state);
                            if (peek_token(state).type != tokens::scope_begin) {
                                throwError("Bolt Syntax Error: expected '{' after 'else'");
                            }
                            consume_token(state);
                            std::get<IfStmt>(ast.nodes[if_scope.node].data).else_do =
                                static_cast<NodeId>(ast.nodes.size());
                            ast.add_node(Node{ScopeBegin{}});
                            ++scope_depth;
                            runtime_scopes.emplace_back();
                            if_scope.depth = scope_depth;
                        } else {
                            if_scopes.pop_back();
                        }
                    } else {
                        if_scopes.pop_back();
                    }
                }
                break;
            case tokens::if_stmt: {
                consume_token(state);
                const NodeId condition = parse_expression(state, ast);
                if (peek_token(state).type != tokens::scope_begin) {
                    throwError("Bolt Syntax Error: expected '{' after if condition");
                }

                const NodeId then_scope = static_cast<NodeId>(ast.nodes.size() + 1);
                const NodeId no_else = static_cast<NodeId>(-1);
                const NodeId if_node = ast.add_node(Node{IfStmt{condition, then_scope, no_else}});
                consume_token(state);
                ast.add_node(Node{ScopeBegin{}});
                ++scope_depth;
                runtime_scopes.emplace_back();
                if_scopes.push_back(IfScope{if_node, scope_depth});
                break;
            }
            case tokens::while_stmt: {
                consume_token(state);
                const NodeId condition = parse_expression(state, ast);
                if (peek_token(state).type != tokens::scope_begin) {
                    throwError("Bolt Syntax Error: expected '{' after while condition");
                }

                const NodeId code = static_cast<NodeId>(ast.nodes.size() + 1);
                const NodeId while_node = ast.add_node(Node{WhileStmt{condition, code}});
                consume_token(state);
                ast.add_node(Node{ScopeBegin{}});
                ++scope_depth;
                runtime_scopes.emplace_back();
                if_scopes.push_back(IfScope{while_node, scope_depth});
                break;
            }
            case tokens::fn_def: {
                FnDef node{};

                consume_token(state);

                const Token& name_token = peek_token(state);
                if (name_token.type != tokens::identifier) {
                    throwError("Bolt Syntax Error: expected function name after declaration");
                }
                node.name = std::string(name_token.value);

                consume_token(state);

                if (consume_token(state).type != tokens::l_paren) {
                    throwError("Bolt Syntax Error: expected '(' after function name");
                }

                while (peek_token(state).type != tokens::r_paren) {
                    const Token& arg_name = consume_token(state);
                    if (arg_name.type != tokens::identifier) {
                        throwError("Bolt Syntax Error: expected identifier name for function argument");
                    }

                    if (peek_token(state).type == tokens::colon) {
                        consume_token(state);
                    }
                    const Token& arg_type = consume_token(state);

                    FnArg arg{};
                    arg.name_index = ast.add_string(std::string(arg_name.value));
                    switch (arg_type.type) {
                        case tokens::identifier:
                            arg.type = std::string(arg_type.value);
                            break;
                        case tokens::l_str:
                            arg.type = "str";
                            break;
                        case tokens::l_int:
                            arg.type = "int";
                            break;
                        case tokens::l_char:
                            arg.type = "char";
                            break;
                        default:
                            throwError("Bolt Syntax Error: expected argument type");
                    }
                    node.args.push_back(arg);

                    if (peek_token(state).type == tokens::comma) {
                        consume_token(state);
                    } else if (peek_token(state).type != tokens::r_paren) {
                        throwError("Bolt Syntax Error: expected ',' or ')' after a function argument");
                    }
                }
                consume_token(state);

                if (peek_token(state).type == tokens::arrow) {
                    consume_token(state);
                    const Token& return_type = consume_token(state);
                    switch (return_type.type) {
                        case tokens::identifier:
                            node.return_type = std::string(return_type.value);
                            break;
                        case tokens::l_str:
                            node.return_type = "str";
                            break;
                        case tokens::l_int:
                            node.return_type = "int";
                            break;
                        case tokens::l_char:
                            node.return_type = "char";
                            break;
                        default:
                            throwError("Bolt Syntax Error: expected return type after '->'");
                    }
                }

                if (peek_token(state).type != tokens::scope_begin) {
                    throwError("Bolt Syntax Error: expected '{' after function declaration");
                }

                runtime_scopes.emplace_back();
                for (FnArg& arg : node.args) {
                    arg.runtime_index = next_runtime_slot++;
                    runtime_scopes.back()[ast.strings[arg.name_index]] = arg.runtime_index;
                    ensure_variable_slot(arg.name_index);
                    runtime_string_values[arg.name_index] = arg.type == "str" || arg.type == "char";
                }

                node.body = static_cast<NodeId>(ast.nodes.size() + 1);
                ast.add_node(Node{node});
                consume_token(state);
                ast.add_node(Node{ScopeBegin{}});
                ++scope_depth;
                break;
            }
            case tokens::var:
            case tokens::constant: {
                const bool is_const = consume_token(state).type == tokens::constant;
                const Token& name_token = consume_token(state);
                if (name_token.type != tokens::identifier) {
                    throwError("Bolt Syntax Error: expected variable name after declaration");
                }

                std::string type = "";
                if (peek_token(state).type == tokens::colon) {
                    consume_token(state);
                    switch (consume_token(state).type) {
                        case tokens::l_str:
                            type = "str";
                            break;
                        case tokens::l_int:
                            type = "int";
                            break;
                        case tokens::l_char:
                            type = "char";
                            break;
                        default:
                            throwError("Bolt Syntax Error: expected type after ':'");
                    }
                }

                if (peek_token(state).type != tokens::equal) {
                    throwError("Bolt Syntax Error: expected '=' after variable name");
                }
                consume_token(state);  // consume '='

                const Token& initializer = peek_token(state);
                if (type.empty()) {
                    type = infer_type(initializer);
                }
                const int name_index = ast.add_string(name_token.value);
                const int runtime_index = next_runtime_slot++;
                runtime_scopes.back()[std::string(name_token.value)] = runtime_index;
                VarDecl vardecl{parse_expression(state, ast), name_index, type, is_const, runtime_index};
                remember_string_value(name_index, initializer);
                ast.add_node(Node{vardecl});

                if (peek_token(state).type != tokens::semi) {
                    throwError("Bolt Syntax Error: expected ';' after statement");
                }
                consume_token(state);  // consume ';'

                break;
            }
            case tokens::identifier: {
                const Token& name_token = consume_token(state);

                if (peek_token(state).type != tokens::equal) {
                    --state.index;
                    parse_expression(state, ast);
                    if (peek_token(state).type != tokens::semi) {
                        throwError("Bolt Syntax Error: expected ';' after expression");
                    }
                    consume_token(state);
                    break;
                }

                consume_token(state);  // consume '='

                const Token& initializer = peek_token(state);
                const auto name = ast.string_to_index.find(name_token.value);
                if (name == ast.string_to_index.end()) {
                    throwError("Bolt Compile Error: Variable '" + std::string(name_token.value) +
                            "' is used before declaration");
                }
                const int name_index = name->second;
                int runtime_index = -1;
                for (auto it = runtime_scopes.rbegin(); it != runtime_scopes.rend(); ++it) {
                    const auto found = it->find(std::string(name_token.value));
                    if (found != it->end()) {
                        runtime_index = found->second;
                        break;
                    }
                }
                VarChange varchange{parse_expression(state, ast), name_index, runtime_index};
                remember_string_value(name_index, initializer);
                ast.add_node(Node{varchange});

                if (peek_token(state).type != tokens::semi) {
                    throwError("Bolt Syntax Error: expected ';' after statement");
                }
                consume_token(state);  // consume ';'

                break;
            }
            case tokens::write: {
                consume_token(state);  // consume 'write'
                if (peek_token(state).type != tokens::c_str && peek_token(state).type != tokens::c_char &&
                    peek_token(state).type != tokens::identifier) {
                    throwError("Bolt Syntax Error: expected string, char or variable name after 'write'");
                }
                const Token& output = consume_token(state);
                std::string node_value;
                int output_name_index = -1;

                if (output.type == tokens::identifier) {
                    bool is_in_scope = false;
                    for (auto it = runtime_scopes.rbegin(); it != runtime_scopes.rend(); ++it) {
                        if (it->find(std::string(output.value)) != it->end()) {
                            is_in_scope = true;
                            break;
                        }
                    }
                    if (!is_in_scope) {
                        throwError("Bolt Compile Error: Variable '" + std::string(output.value) +
                                   "' is used before declaration");
                    }
                    const auto name = ast.string_to_index.find(output.value);
                    if (name == ast.string_to_index.end() ||
                        static_cast<size_t>(name->second) >= string_values.size() ||
                        (string_values[name->second] == -1 && !runtime_string_values[name->second])) {
                        throwError("Bolt Compile Error: variable '" + std::string(output.value) +
                                   "' does not contain a string or char");
                    }
                    output_name_index = name->second;
                    if (runtime_string_values[name->second]) {
                        int runtime_index = -1;
                        for (auto it = runtime_scopes.rbegin(); it != runtime_scopes.rend(); ++it) {
                            const auto found = it->find(std::string(output.value));
                            if (found != it->end()) {
                                runtime_index = found->second;
                                break;
                            }
                        }
                        WriteNode node{"", name->second, runtime_index};
                        ast.add_node(Node{node});
                    } else {
                        node_value = ast.strings[string_values[name->second]];
                    }
                } else {
                    node_value = output.value;
                }

                if (output.type != tokens::identifier ||
                    !runtime_string_values[output_name_index]) {
                    WriteNode node{node_value};
                    ast.add_node(Node{node});
                }

                if (peek_token(state).type != tokens::semi) {
                    throwError("Bolt Syntax Error: expected ';' after statement");
                }
                consume_token(state);  // consume ';'

                break;
            }
            case tokens::read: {
                consume_token(state);  // consume 'read'
                ReadNode node;
                const Token& name_token = consume_token(state);
                if (name_token.type != tokens::identifier) {
                    throwError("Bolt Syntax Error: expected variable name after 'read'");
                }
                node.var_idx = ast.add_string(name_token.value);
                ensure_variable_slot(node.var_idx);
                runtime_string_values[node.var_idx] = true;
                for (auto it = runtime_scopes.rbegin(); it != runtime_scopes.rend(); ++it) {
                    const auto found = it->find(std::string(name_token.value));
                    if (found != it->end()) {
                        node.runtime_index = found->second;
                        break;
                    }
                }

                if (peek_token(state).type != tokens::semi) {
                    throwError("Bolt Syntax Error: expected ';' after statement");
                }
                consume_token(state);  // consume ';'
                ast.add_node(Node{node});
                break;
            }
            case tokens::c_int:
            case tokens::c_char:
            case tokens::c_str: {
                parse_expression(state, ast);
                if (peek_token(state).type != tokens::semi) {
                    throwError("Bolt Syntax Error: expected ';' after expression");
                }
                consume_token(state);
                break;
            }
            case tokens::eof: {
                goto eof;
                break;
            }
            default:
                consume_token(state);
                break;
        }
    }
eof:;
    if (scope_depth != 0) {
        throwError("Bolt Syntax Error: unmatched '{'");
    }

    return ast;
}
