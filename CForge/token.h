#pragma once

#include <string>


enum class TokenType
{
    exit,
    _return,
    _identifier,
    comment,
    semicolon,
    question_mark,
    colon,
    comma,
    int_literal,
    float_literal,
    open_paren,
    close_paren,
    equal,
    plus_equal,
    sub_equal,
    star_equal,
    div_equal,
    increment,
    pre_increment,
    post_increment,
    decrease,
    pre_decrement,
    post_decrement,

    plus,
    sub,
    star,
    div,




    _int,
    _char,
    _void,
    _short,
    _bool,
    _float,
    _double,
    _const,
    _static,
    _volatile,
    _signed,
    _unsigned,
    _long,


    open_brace,
    close_brace,
    open_bracket,
    close_bracket,
    _if,
    _else,
    _while,
    _for,
    _break,
    _continue,

    true_literal,
    false_literal,
    _char_literal,
    less,
    greater,
    equal_equal,
    greater_equal,
    less_equal,
    not_equal,
    negate,
    _or,
    _and,
    _not,



    func,
    ampersand,
    _NULL,
    _switch,
    _case,
    _default,

    _typedef,
    _sizeof,
    _struct,
    dot,
    arrow

};


struct Token
{
    TokenType type;
    std::string value;
    int line;

};

