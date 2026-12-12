#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "../../debug/errors.hpp"
#include "tokens.hpp"

namespace {
std::vector<Token> tokenize_impl(const std::string& src, const std::filesystem::path& base_directory,
                                 std::unordered_set<std::string>& imported_paths) {
    std::vector<Token> result;
    size_t i = 0;
    size_t length = src.size();
    result.reserve(length / 2);

    while (i < length) {
        char actual = src[i];
        Token t;

        if (actual == ' ' || actual == '\t' || actual == '\n' || actual == '\r') {
            i++;
            continue;
        }

        bool is_single_char = true;
        switch (actual) {
            case '+':
                t.type = tokens::plus;
                break;
            case '-':
                if (i + 1 < length && src[i + 1] == '>') {
                    t.type = tokens::arrow;
                    i += 2;
                    result.push_back(t);
                    continue;
                }
                t.type = tokens::minus;
                break;
            case '*':
                t.type = tokens::star;
                break;
            case '/':
                if (i + 1 < length && src[i + 1] == '/') {
                    i += 2;
                    while (i < length && src[i] != '\n') {
                        i++;
                    }
                    continue;
                } else if (i + 1 < length && src[i + 1] == '*') {
                    i += 2;
                    while (i + 1 < length && !(src[i] == '*' && src[i + 1] == '/')) {
                        i++;
                    }
                    if (i + 1 < length) {
                        i += 2;
                    }
                    continue;
                }
                t.type = tokens::slash;
                break;
            case '=':
                if (i + 1 < length && src[i + 1] == '=') {
                    t.type = tokens::equalequal;
                    i += 2;
                    result.push_back(t);
                    continue;
                }
                t.type = tokens::equal;
                break;
            case '!':
                if (i + 1 < length && src[i + 1] == '=') {
                    t.type = tokens::notequal;
                    i += 2;
                    result.push_back(t);
                    continue;
                }
                throwError("Bolt Syntax Error: unexpected token '!'");
                break;
            case ';':
                t.type = tokens::semi;
                break;
            case ':':
                t.type = tokens::colon;
                break;
            case '(':
                t.type = tokens::l_paren;
                break;
            case ')':
                t.type = tokens::r_paren;
                break;
            case '{':
                t.type = tokens::scope_begin;
                break;
            case '}':
                t.type = tokens::scope_end;
                break;
            case ',':
                t.type = tokens::comma;
                break;
            default:
                is_single_char = false;
                break;
        }

        if (is_single_char) {
            i++;
            result.push_back(t);
            continue;
        }

        size_t start = i;
        if (actual == '"' || actual == '\'') {
            const char quote = actual;
            while (++i < length) {
                if (src[i] == '\\' && i + 1 < length) {
                    ++i;
                } else if (src[i] == quote) {
                    ++i;
                    break;
                }
            }
        } else {
            while (i < length && actual != ' ' && actual != '\t' && actual != '\n' && actual != '\r' && actual != '+' &&
                   actual != '-' && actual != '*' && actual != '/' && actual != '=' && actual != '!' && actual != ';' &&
                   actual != ':' && actual != '(' && actual != '}' && actual != ')' && actual != ',') {
                if (++i >= length) {
                    break;
                }
                actual = src[i];
            }
        }

        size_t token_len = i - start;

        if (token_len > 0) {
            std::string_view view(src.data() + start, token_len);

            if (view == "var") {
                t.type = tokens::var;
            } else if (view == "ret") {
                t.type = tokens::ret;
            } else if (view == "write") {
                t.type = tokens::write;
            } else if (view == "read") {
                t.type = tokens::read;
            } else if (view == "const") {
                t.type = tokens::constant;
            } else if (view == "if") {
                t.type = tokens::if_stmt;
            } else if (view == "while") {
                t.type = tokens::while_stmt;
            } else if (view == "fn") {
                t.type = tokens::fn_def;
            } else if (view == "str") {
                t.type = tokens::l_str;
            } else if (view == "int") {
                t.type = tokens::l_int;
            } else if (view == "char") {
                t.type = tokens::l_char;
            } else if (view == "import") {
                while (i < length && std::isspace(static_cast<unsigned char>(src[i]))) {
                    ++i;
                }

                std::string_view filename;
                if (i < length && (src[i] == '"' || src[i] == '\'')) {
                    const char quote = src[i++];
                    const size_t filename_start = i;
                    while (i < length && src[i] != quote) {
                        ++i;
                    }
                    if (i == length) {
                        throwError("Bolt Import Error: unterminated import path");
                    }
                    filename = std::string_view(src).substr(filename_start, i - filename_start);
                    ++i;
                } else {
                    const size_t filename_start = i;
                    while (i < length && !std::isspace(static_cast<unsigned char>(src[i])) && src[i] != ';') {
                        ++i;
                    }
                    filename = std::string_view(src).substr(filename_start, i - filename_start);
                }

                if (filename.empty()) {
                    throwError("Bolt Import Error: expected a file name after 'import'");
                }
                while (i < length && std::isspace(static_cast<unsigned char>(src[i]))) {
                    ++i;
                }
                if (i == length || src[i] != ';') {
                    throwError("Bolt Syntax Error: expected ';' after import");
                }
                ++i;

                std::filesystem::path import_path(filename.begin(), filename.end());
                if (import_path.extension().empty()) {
                    import_path += ".blt";
                }
                if (import_path.is_relative()) {
                    import_path = base_directory / import_path;
                }
                import_path = std::filesystem::absolute(import_path).lexically_normal();
                if (imported_paths.insert(import_path.string()).second) {
                    std::ifstream file(import_path, std::ios::binary | std::ios::ate);
                    if (!file.is_open()) {
                        throwError("Bolt Import Error: couldn't open '" + import_path.string() + "'");
                    }

                    const auto file_size = file.tellg();
                    std::string file_contents(file_size > 0 ? static_cast<size_t>(file_size) : 0, '\0');
                    if (file_size > 0) {
                        file.seekg(0);
                        file.read(file_contents.data(), file_size);
                    }

                    auto imported_tokens = tokenize_impl(file_contents, import_path.parent_path(), imported_paths);
                    if (!imported_tokens.empty()) {
                        imported_tokens.pop_back();
                    }
                    result.insert(result.end(), std::make_move_iterator(imported_tokens.begin()),
                                  std::make_move_iterator(imported_tokens.end()));
                }

                continue;
            } else if (token_len >= 2 && view.front() == view.back() && (view.front() == '"' || view.front() == '\'')) {
                if (token_len == 3) {  // '"' + char + '"'
                    t.type = tokens::c_char;
                } else {
                    t.type = tokens::c_str;
                }
                t.value = std::string(view.substr(1, token_len - 2));

            } else if (std::all_of(view.begin(), view.end(), [](unsigned char c) { return std::isdigit(c) != 0; })) {
                t.type = tokens::c_int;
                t.value = std::string(view);
            } else {
                t.type = tokens::identifier;
                t.value = std::string(view);
            }
            result.push_back(t);
        } else {
            i++;
        }
    }

    result.emplace_back(Token{tokens::eof});

    return result;
}
}  // namespace

std::vector<Token> tokenize(const std::string& src, const std::string& source_file) {
    std::filesystem::path base_directory = std::filesystem::current_path();
    std::unordered_set<std::string> imported_paths;
    if (!source_file.empty()) {
        const auto source_path = std::filesystem::absolute(source_file).lexically_normal();
        base_directory = source_path.parent_path();
        imported_paths.insert(source_path.string());
    }
    return tokenize_impl(src, base_directory, imported_paths);
}
