/* CodeForge Lexer (MinGW C++17, Indented Comments, String Literals & ErrorReporter) */
%{
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>
#include "common/types.h"
#include "common/error_reporter.h"
#include "ast/ast.h"
#include "parser.tab.hpp"

int line_num = 1;
int col_num = 1;
int token_col = 1;

static int comment_start_line = 1;
static int comment_start_col = 1;

/* Shared frontend state accessed by parser.y and main.cpp */
std::vector<codeforge::TokenInfo> g_tokens;
codeforge::ErrorReporter* g_error_reporter = nullptr;

/* Reset lexer state between runs or unit tests */
void lexer_reset() {
    line_num = 1;
    col_num = 1;
    token_col = 1;
    g_tokens.clear();
}

/* Strip surrounding quotes and decode common escape sequences */
static std::string decodeStringLiteral(const char* text, int len) {
    std::string out;
    if (len < 2) {
        return out;
    }
    out.reserve(static_cast<size_t>(len - 2));
    for (int i = 1; i < len - 1; ++i) {
        if (text[i] == '\\' && i + 1 < len - 1) {
            char next = text[++i];
            switch (next) {
                case 'n':  out.push_back('\n'); break;
                case 't':  out.push_back('\t'); break;
                case 'r':  out.push_back('\r'); break;
                case '"':  out.push_back('"');  break;
                case '\\': out.push_back('\\'); break;
                default:   out.push_back(next); break;
            }
        } else {
            out.push_back(text[i]);
        }
    }
    return out;
}

/* Record matched token metadata and return its Bison token ID */
static int recordToken(const char* tokenName, int tokenId) {
    g_tokens.push_back(codeforge::TokenInfo{tokenName, yytext, line_num, token_col});
    return tokenId;
}

/* Capture starting line/column of every lexeme before advancing col_num.
   yylloc gives the parser exact token positions (@1.first_line in parser.y). */
#define YY_USER_ACTION \
    token_col = col_num; \
    yylloc.first_line = yylloc.last_line = line_num; \
    yylloc.first_column = col_num; \
    col_num += yyleng; \
    yylloc.last_column = col_num - 1;
%}

%option never-interactive nounput noinput
%x BLOCK_COMMENT
%x SKIP_LINE

DIGIT       [0-9]
ID          [a-zA-Z_][a-zA-Z0-9_]*
INT_LIT     {DIGIT}+
FLOAT_LIT   {DIGIT}+\.{DIGIT}+
STRING_LIT  \"([^\"\\\r\n]|\\[^\r\n])*\"
UNTERM_STR  \"([^\"\\\r\n]|\\[^\r\n])*\\?

%%

    /* Whitespace & Newlines */
[ \t\r]+                { /* skip whitespace and Windows CR */ }
\n                      { line_num++; col_num = 1; }

    /* Single-Line & Multi-Line Comments */
"//"[^\r\n]*            { /* skip single-line comment */ }
"/*"                    {
                            comment_start_line = line_num;
                            comment_start_col = token_col;
                            BEGIN(BLOCK_COMMENT);
                        }
<BLOCK_COMMENT>"*/"     { BEGIN(INITIAL); }
<BLOCK_COMMENT>\n       { line_num++; col_num = 1; }
<BLOCK_COMMENT>.        { /* skip characters inside block comment */ }
<BLOCK_COMMENT><<EOF>>  {
                            BEGIN(INITIAL);
                            if (g_error_reporter) {
                                g_error_reporter->reportLexical(
                                    comment_start_line,
                                    "Unterminated multi-line comment",
                                    comment_start_col
                                );
                            }
                            return 0;
                        }

    /* Header Files: #include <name> / #include "name" (the header text is kept, not expanded) */
"#"[ \t]*"include"[ \t]*"<"[^>\r\n]*">" {
                            std::string text(yytext);
                            size_t open = text.find('<');
                            yylval.sval = new std::string(text.substr(open + 1, text.size() - open - 2));
                            return recordToken("TOK_INCLUDE", TOK_INCLUDE);
                        }
"#"[ \t]*"include"[ \t]*\"[^\"\r\n]*\" {
                            std::string text(yytext);
                            size_t open = text.find('"');
                            /* A leading quote marks a user header ("file.h") for the parser */
                            yylval.sval = new std::string("\"" + text.substr(open + 1, text.size() - open - 2));
                            return recordToken("TOK_INCLUDE", TOK_INCLUDE);
                        }
"#"[ \t]*[a-zA-Z_]*     {
                            if (g_error_reporter) {
                                std::string directive(yytext);
                                std::string message = (directive.find("include") != std::string::npos)
                                    ? "Malformed #include: expected #include <header> or #include \"header\""
                                    : "Unsupported preprocessor directive '" + directive +
                                          "' (only #include is supported)";
                                g_error_reporter->reportLexical(line_num, message, token_col);
                            }
                            BEGIN(SKIP_LINE);
                        }
<SKIP_LINE>[^\r\n]+     { /* ignore the rest of an unsupported directive line */ }
<SKIP_LINE>\r?\n        { line_num++; col_num = 1; BEGIN(INITIAL); }
<SKIP_LINE><<EOF>>      { BEGIN(INITIAL); return 0; }
"using"                 { return recordToken("TOK_USING", TOK_USING); }
"namespace"             { return recordToken("TOK_NAMESPACE", TOK_NAMESPACE); }
"import"                { return recordToken("TOK_IMPORT", TOK_IMPORT); }

    /* Type Keywords (C, C++, Java) */
"int"                   { return recordToken("TOK_INT", TOK_INT); }
"float"                 { return recordToken("TOK_FLOAT", TOK_FLOAT); }
"bool"                  { return recordToken("TOK_BOOL", TOK_BOOL); }
"boolean"               { return recordToken("TOK_BOOLEAN", TOK_BOOLEAN); }

    /* Program Structure Keywords ('main' is a reserved keyword in CodeForge) */
"main"                  { yylval.ival = line_num; return recordToken("TOK_MAIN", TOK_MAIN); }
"void"                  { return recordToken("TOK_VOID", TOK_VOID); }
"return"                { yylval.ival = line_num; return recordToken("TOK_RETURN", TOK_RETURN); }
"public"                { return recordToken("TOK_PUBLIC", TOK_PUBLIC); }
"class"                 { return recordToken("TOK_CLASS", TOK_CLASS); }
"static"                { return recordToken("TOK_STATIC", TOK_STATIC); }
"String"                { return recordToken("TOK_STRING_TYPE", TOK_STRING_TYPE); }

    /* Control-Flow Keywords */
"if"                    { return recordToken("TOK_IF", TOK_IF); }
"else"                  { return recordToken("TOK_ELSE", TOK_ELSE); }
"while"                 { return recordToken("TOK_WHILE", TOK_WHILE); }
"for"                   { return recordToken("TOK_FOR", TOK_FOR); }

    /* Boolean Literals */
"true"                  { yylval.bval = true;  return recordToken("TOK_TRUE", TOK_TRUE); }
"false"                 { yylval.bval = false; return recordToken("TOK_FALSE", TOK_FALSE); }

    /* Multi-Language Output Keywords */
"print"                 { return recordToken("TOK_PRINT", TOK_PRINT); }
"printf"                { return recordToken("TOK_PRINTF", TOK_PRINTF); }
"cout"                  { return recordToken("TOK_COUT", TOK_COUT); }
"std"                   { return recordToken("TOK_STD", TOK_STD); }
"System"                { return recordToken("TOK_SYSTEM", TOK_SYSTEM); }
"out"                   { return recordToken("TOK_OUT", TOK_OUT); }
"println"               { return recordToken("TOK_PRINTLN", TOK_PRINTLN); }

    /* User Input Keywords (C scanf, C++ cin, Java Scanner) */
"scanf"                 { return recordToken("TOK_SCANF", TOK_SCANF); }
"cin"                   { return recordToken("TOK_CIN", TOK_CIN); }
"Scanner"               { return recordToken("TOK_SCANNER", TOK_SCANNER); }
"new"                   { return recordToken("TOK_NEW", TOK_NEW); }

    /* Multi-Character Operators */
"=="                    { return recordToken("TOK_EQ", TOK_EQ); }
"!="                    { return recordToken("TOK_NEQ", TOK_NEQ); }
"<="                    { return recordToken("TOK_LE", TOK_LE); }
">="                    { return recordToken("TOK_GE", TOK_GE); }
"&&"                    { return recordToken("TOK_AND", TOK_AND); }
"||"                    { return recordToken("TOK_OR", TOK_OR); }
"<<"                    { return recordToken("TOK_SHL", TOK_SHL); }
">>"                    { return recordToken("TOK_SHR", TOK_SHR); }
"::"                    { return recordToken("TOK_SCOPE", TOK_SCOPE); }

    /* Single-Character Operators */
"+"                     { return recordToken("TOK_PLUS", TOK_PLUS); }
"-"                     { return recordToken("TOK_MINUS", TOK_MINUS); }
"*"                     { return recordToken("TOK_MUL", TOK_MUL); }
"/"                     { return recordToken("TOK_DIV", TOK_DIV); }
"%"                     { return recordToken("TOK_MOD", TOK_MOD); }
"<"                     { return recordToken("TOK_LT", TOK_LT); }
">"                     { return recordToken("TOK_GT", TOK_GT); }
"!"                     { return recordToken("TOK_NOT", TOK_NOT); }
"&"                     { return recordToken("TOK_AMP", TOK_AMP); }
"="                     { return recordToken("TOK_ASSIGN", TOK_ASSIGN); }
"."                     { return recordToken("TOK_DOT", TOK_DOT); }

    /* Delimiters & Punctuation */
"("                     { return recordToken("TOK_LPAREN", TOK_LPAREN); }
"["                     { return recordToken("TOK_LBRACKET", TOK_LBRACKET); }
"]"                     { return recordToken("TOK_RBRACKET", TOK_RBRACKET); }
")"                     { return recordToken("TOK_RPAREN", TOK_RPAREN); }
"{"                     { return recordToken("TOK_LBRACE", TOK_LBRACE); }
"}"                     { return recordToken("TOK_RBRACE", TOK_RBRACE); }
";"                     { return recordToken("TOK_SEMI", TOK_SEMI); }
","                     { return recordToken("TOK_COMMA", TOK_COMMA); }

    /* String, Numeric Literals & Identifiers */
{STRING_LIT}            {
                            yylval.sval = new std::string(decodeStringLiteral(yytext, yyleng));
                            return recordToken("TOK_STRING_LIT", TOK_STRING_LIT);
                        }
{UNTERM_STR}            {
                            if (g_error_reporter) {
                                g_error_reporter->reportLexical(
                                    line_num,
                                    "Unterminated string literal",
                                    token_col
                                );
                            }
                        }
{FLOAT_LIT}             {
                            /* std::stod throws on huge values: report a lexical error instead of crashing */
                            double value = 0.0;
                            try {
                                value = std::stod(yytext);
                            } catch (const std::exception&) {
                                if (g_error_reporter) {
                                    g_error_reporter->reportLexical(
                                        line_num,
                                        std::string("Floating-point literal '") + yytext + "' is out of range",
                                        token_col
                                    );
                                }
                            }
                            yylval.dval = value;
                            return recordToken("TOK_FLOAT_LIT", TOK_FLOAT_LIT);
                        }
{INT_LIT}               {
                            /* int is 32-bit: reject literals above 2147483647 instead of crashing in std::stoi */
                            long long value = 0;
                            bool inRange = yyleng <= 10;
                            if (inRange) {
                                value = std::stoll(yytext);
                                inRange = value <= 2147483647LL;
                            }
                            if (!inRange) {
                                if (g_error_reporter) {
                                    g_error_reporter->reportLexical(
                                        line_num,
                                        std::string("Integer literal '") + yytext +
                                            "' is out of range for type 'int' (max 2147483647)",
                                        token_col
                                    );
                                }
                                value = 0;
                            }
                            yylval.ival = static_cast<int>(value);
                            return recordToken("TOK_INT_LIT", TOK_INT_LIT);
                        }
{ID}                    { yylval.sval = new std::string(yytext); return recordToken("TOK_ID", TOK_ID); }

    /* Unrecognized Characters -> Centralized ErrorReporter */
.                       {
                            if (g_error_reporter) {
                                g_error_reporter->reportLexical(
                                    line_num,
                                    std::string("Unexpected character '") + yytext + "'",
                                    token_col
                                );
                            }
                        }

%%

int yywrap(void) { return 1; }