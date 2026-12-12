#pragma once
#include <string>
#include <string_view>
#include <vector>

enum class tokens {
    var,
    c_int,
    plus,
    minus,
    star,
    slash,
    c_str,
    identifier,
    equal,
    eof,
    c_char,
    semi,
    write,
    constant,
    read,
    scope_begin,
    scope_end,
    equalequal,
    notequal,
    if_stmt,
    while_stmt,
    fn_def,
    r_paren,
    l_paren,
    colon,
    l_str,
    l_int,
    l_char,
    arrow,
    comma,
    ret
};

struct Token {
    tokens type;
    std::string value;
};

std::vector<Token> tokenize(const std::string& src, const std::string& source_file = "");