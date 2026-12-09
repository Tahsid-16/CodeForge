/* CodeForge Parser (Verbose Error Diagnostics, Panic-Mode Recovery & String Literals) */

%error-verbose
%locations

%code requires {
    #include <string>
    #include "common/types.h"
    #include "ast/ast.h"
}

%{
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>
#include "common/types.h"
#include "common/error_reporter.h"
#include "ast/ast.h"

/* External symbols defined in src/lexer/lexer.l */
extern int yylex(void);
extern int line_num;
extern int token_col;
extern char* yytext;
extern codeforge::ErrorReporter* g_error_reporter;
extern std::vector<codeforge::TokenInfo> g_tokens;

/* Root AST pointer populated by yyparse() and consumed by src/main.cpp */
codeforge::ProgramNode* g_ast_root = nullptr;

void yyerror(const char* s);

/* Map exact source keyword to unified semantic DataType while preserving TypeKeyword for Strict Mode */
static codeforge::DataType keywordToDataType(codeforge::TypeKeyword kw) {
    switch (kw) {
        case codeforge::TypeKeyword::KW_INT:     return codeforge::DataType::INT;
        case codeforge::TypeKeyword::KW_FLOAT:   return codeforge::DataType::FLOAT;
        case codeforge::TypeKeyword::KW_BOOL:    return codeforge::DataType::BOOL;
        case codeforge::TypeKeyword::KW_BOOLEAN: return codeforge::DataType::BOOL;
    }
    return codeforge::DataType::UNKNOWN;
}
%}

/* Semantic value union shared with src/lexer/lexer.l via parser.tab.hpp */
%union {
    codeforge::IncludeNode* directive;
    codeforge::InputNode* input;
    int ival;
    double dval;
    bool bval;
    std::string* sval;
    codeforge::DataType dtype;
    codeforge::TypeKeyword kw;
    codeforge::ExprNode* expr;
    codeforge::StmtNode* stmt;
    codeforge::BlockNode* block;
    codeforge::MainFunctionNode* mainfn;
    codeforge::ProgramNode* prog;
    std::vector<codeforge::ExprNode*>* exprlist;
}

/* Free discarded heap-allocated semantic values during panic-mode error recovery */
%destructor { delete $$; } <sval> <expr> <stmt> <block> <mainfn> <directive> <input>
%destructor { if ($$) { for (auto* e : *$$) delete e; delete $$; } } <exprlist>

/* Terminal Token Declarations (1-to-1 match with src/lexer/lexer.l) */
%token TOK_INT TOK_FLOAT TOK_BOOL TOK_BOOLEAN
%token TOK_IF TOK_ELSE TOK_WHILE TOK_FOR
%token <bval> TOK_TRUE TOK_FALSE
%token TOK_PRINT TOK_PRINTF TOK_COUT TOK_STD TOK_SYSTEM TOK_OUT TOK_PRINTLN
%token TOK_EQ TOK_NEQ TOK_LE TOK_GE TOK_AND TOK_OR TOK_SHL TOK_SCOPE
%token TOK_PLUS TOK_MINUS TOK_MUL TOK_DIV TOK_MOD
%token TOK_LT TOK_GT TOK_NOT TOK_ASSIGN TOK_DOT
%token TOK_LPAREN TOK_RPAREN TOK_LBRACE TOK_RBRACE TOK_SEMI TOK_COMMA
%token TOK_LBRACKET TOK_RBRACKET
%token TOK_VOID TOK_PUBLIC TOK_CLASS TOK_STATIC TOK_STRING_TYPE
%token <ival> TOK_MAIN TOK_RETURN
%token <sval> TOK_INCLUDE
%token TOK_USING TOK_NAMESPACE TOK_IMPORT
%token TOK_SCANF TOK_CIN TOK_SHR TOK_AMP TOK_SCANNER TOK_NEW
%token <ival> TOK_INT_LIT
%token <dval> TOK_FLOAT_LIT
%token <sval> TOK_STRING_LIT
%token <sval> TOK_ID

/* Precedence & Associativity (Lowest to Highest) */
%nonassoc LOWER_THAN_ELSE
%nonassoc TOK_ELSE

%left TOK_OR
%left TOK_AND
%left TOK_EQ TOK_NEQ
%left TOK_LT TOK_GT TOK_LE TOK_GE
%left TOK_PLUS TOK_MINUS
%left TOK_MUL TOK_DIV TOK_MOD
%right TOK_NOT UMINUS UPLUS UCAST

/* Non-Terminal Types */
%type <prog>  program header_list
%type <directive> header
%type <sval>  qualified_name
%type <mainfn> main_function java_main_class
%type <kw>    type_spec
%type <stmt>  stmt var_decl var_decl_core assign_stmt assign_core return_stmt
%type <stmt>  if_stmt while_stmt for_stmt for_init for_update print_stmt
%type <block> block block_stmt_list
%type <expr>  expr for_cond scanner_call
%type <stmt>  input_stmt scanner_decl
%type <input> scanf_args cin_targets
%type <exprlist> printf_args

%start program

%%

/* A program is its header files followed by exactly one 'main' ('main' is a keyword) */
program
    : header_list main_function {
        $1->mainFunction.reset($2);
        $$ = $1;
        g_ast_root = $$;
    }
    ;

header_list
    : header_list header {
        $1->addInclude($2);
        $$ = $1;
    }
    | /* empty */ {
        $$ = new codeforge::ProgramNode(nullptr, 1);
    }
    ;

header
    : TOK_INCLUDE {
        std::string name = *$1;
        delete $1;
        bool isSystem = name.empty() || name[0] != '"';
        if (!isSystem) {
            name.erase(0, 1);
        }
        $$ = new codeforge::IncludeNode(
            codeforge::DirectiveKind::INCLUDE, std::move(name), @1.first_line, isSystem
        );
    }
    | TOK_USING TOK_NAMESPACE TOK_STD TOK_SEMI {
        $$ = new codeforge::IncludeNode(codeforge::DirectiveKind::USING_NAMESPACE, "std", @1.first_line);
    }
    | TOK_IMPORT qualified_name TOK_SEMI {
        std::string name = *$2;
        delete $2;
        $$ = new codeforge::IncludeNode(codeforge::DirectiveKind::IMPORT, std::move(name), @1.first_line);
    }
    ;

/* java.util.Scanner  /  java.util.* */
qualified_name
    : TOK_ID { $$ = $1; }
    | qualified_name TOK_DOT TOK_ID {
        *$1 += "." + *$3;
        delete $3;
        $$ = $1;
    }
    | qualified_name TOK_DOT TOK_SCANNER {
        *$1 += ".Scanner";
        $$ = $1;
    }
    | qualified_name TOK_DOT TOK_MUL {
        *$1 += ".*";
        $$ = $1;
    }
    ;

main_function
    : TOK_INT TOK_MAIN TOK_LPAREN main_params TOK_RPAREN block {
        $$ = new codeforge::MainFunctionNode(
            codeforge::DataType::INT, codeforge::MainStyle::C_STYLE, $6, $2
        );
    }
    | TOK_VOID TOK_MAIN TOK_LPAREN main_params TOK_RPAREN block {
        $$ = new codeforge::MainFunctionNode(
            codeforge::DataType::VOID, codeforge::MainStyle::C_STYLE, $6, $2
        );
    }
    | java_main_class { $$ = $1; }
    ;

/* int main()  or  int main(void) */
main_params
    : /* empty */
    | TOK_VOID
    ;

/* [public] class Name { public static void main(String[] args) { ... } } */
java_main_class
    : class_modifier TOK_CLASS TOK_ID TOK_LBRACE
          TOK_PUBLIC TOK_STATIC TOK_VOID TOK_MAIN TOK_LPAREN java_main_param TOK_RPAREN block
      TOK_RBRACE {
        std::string className = *$3;
        delete $3;
        $$ = new codeforge::MainFunctionNode(
            codeforge::DataType::VOID, codeforge::MainStyle::JAVA_CLASS, $12, $8, std::move(className)
        );
    }
    ;

class_modifier
    : TOK_PUBLIC
    | /* empty */
    ;

/* String[] args  or  String args[] */
java_main_param
    : TOK_STRING_TYPE TOK_LBRACKET TOK_RBRACKET TOK_ID { delete $4; }
    | TOK_STRING_TYPE TOK_ID TOK_LBRACKET TOK_RBRACKET { delete $2; }
    ;

block
    : TOK_LBRACE block_stmt_list TOK_RBRACE {
        $$ = $2;
    }
    | TOK_LBRACE block_stmt_list error TOK_RBRACE {
        /* Synchronize on closing brace and keep valid statements parsed before the error */
        yyerrok;
        $$ = $2;
    }
    ;

block_stmt_list
    : block_stmt_list stmt {
        if ($2) {
            $1->addStatement($2);
        }
        $$ = $1;
    }
    | /* empty */ {
        $$ = new codeforge::BlockNode(line_num);
    }
    ;

stmt
    : var_decl    { $$ = $1; }
    | assign_stmt { $$ = $1; }
    | print_stmt  { $$ = $1; }
    | if_stmt     { $$ = $1; }
    | while_stmt  { $$ = $1; }
    | for_stmt    { $$ = $1; }
    | return_stmt { $$ = $1; }
    | input_stmt  { $$ = $1; }
    | scanner_decl { $$ = $1; }
    | scanner_call TOK_SEMI { $$ = new codeforge::ExprStmtNode($1, @1.first_line); }
    | block       { $$ = $1; }
    | TOK_SEMI    { $$ = nullptr; }
    | error TOK_SEMI {
        /* Synchronize on semicolon and continue parsing subsequent statements */
        yyerrok;
        $$ = nullptr;
    }
    ;

type_spec
    : TOK_INT     { $$ = codeforge::TypeKeyword::KW_INT; }
    | TOK_FLOAT   { $$ = codeforge::TypeKeyword::KW_FLOAT; }
    | TOK_BOOL    { $$ = codeforge::TypeKeyword::KW_BOOL; }
    | TOK_BOOLEAN { $$ = codeforge::TypeKeyword::KW_BOOLEAN; }
    ;

var_decl
    : var_decl_core TOK_SEMI { $$ = $1; }
    ;

var_decl_core
    : type_spec TOK_ID {
        std::string name = *$2;
        delete $2;
        $$ = new codeforge::VarDeclNode(
            keywordToDataType($1), $1, std::move(name), nullptr, line_num
        );
    }
    | type_spec TOK_ID TOK_ASSIGN expr {
        std::string name = *$2;
        delete $2;
        $$ = new codeforge::VarDeclNode(
            keywordToDataType($1), $1, std::move(name), $4, line_num
        );
    }
    ;

assign_stmt
    : assign_core TOK_SEMI { $$ = $1; }
    ;

assign_core
    : TOK_ID TOK_ASSIGN expr {
        std::string name = *$1;
        delete $1;
        $$ = new codeforge::AssignNode(std::move(name), $3, line_num);
    }
    ;

if_stmt
    : TOK_IF TOK_LPAREN expr TOK_RPAREN stmt %prec LOWER_THAN_ELSE {
        $$ = new codeforge::IfNode($3, $5, nullptr, line_num);
    }
    | TOK_IF TOK_LPAREN expr TOK_RPAREN stmt TOK_ELSE stmt {
        $$ = new codeforge::IfNode($3, $5, $7, line_num);
    }
    ;

while_stmt
    : TOK_WHILE TOK_LPAREN expr TOK_RPAREN stmt {
        $$ = new codeforge::WhileNode($3, $5, line_num);
    }
    ;

for_stmt
    : TOK_FOR TOK_LPAREN for_init TOK_SEMI for_cond TOK_SEMI for_update TOK_RPAREN stmt {
        $$ = new codeforge::ForNode($3, $5, $7, $9, line_num);
    }
    ;

for_init
    : var_decl_core { $$ = $1; }
    | assign_core   { $$ = $1; }
    | /* empty */   { $$ = nullptr; }
    ;

for_cond
    : expr          { $$ = $1; }
    | /* empty */   { $$ = nullptr; }
    ;

for_update
    : assign_core   { $$ = $1; }
    | /* empty */   { $$ = nullptr; }
    ;

/* , a , b + 1   (the values after a printf format) */
printf_args
    : printf_args TOK_COMMA expr {
        $1->push_back($3);
        $$ = $1;
    }
    | /* empty */ {
        $$ = new std::vector<codeforge::ExprNode*>();
    }
    ;

/* ---------------- User input ---------------- */
input_stmt
    : TOK_SCANF TOK_LPAREN TOK_STRING_LIT scanf_args TOK_RPAREN TOK_SEMI {
        $4->format = *$3;
        delete $3;
        $4->line = @1.first_line;
        $$ = $4;
    }
    | TOK_CIN cin_targets TOK_SEMI {
        $2->line = @1.first_line;
        $$ = $2;
    }
    | TOK_STD TOK_SCOPE TOK_CIN cin_targets TOK_SEMI {
        $4->line = @1.first_line;
        $4->stdQualified = true;
        $$ = $4;
    }
    ;

/* , &a , &b   (a missing '&' is parsed so the semantic phase can explain it) */
scanf_args
    : scanf_args TOK_COMMA TOK_AMP TOK_ID {
        $1->targets.emplace_back(*$4, true, @4.first_line);
        delete $4;
        $$ = $1;
    }
    | scanf_args TOK_COMMA TOK_ID {
        $1->targets.emplace_back(*$3, false, @3.first_line);
        delete $3;
        $$ = $1;
    }
    | /* empty */ {
        $$ = new codeforge::InputNode(codeforge::InputFlavor::C_SCANF, "", line_num);
    }
    ;

/* >> a >> b */
cin_targets
    : cin_targets TOK_SHR TOK_ID {
        $1->targets.emplace_back(*$3, false, @3.first_line);
        delete $3;
        $$ = $1;
    }
    | TOK_SHR TOK_ID {
        $$ = new codeforge::InputNode(codeforge::InputFlavor::CPP_CIN, "", @1.first_line);
        $$->targets.emplace_back(*$2, false, @2.first_line);
        delete $2;
    }
    ;

/* Java: Scanner sc = new Scanner(System.in); */
scanner_decl
    : TOK_SCANNER TOK_ID TOK_ASSIGN TOK_NEW TOK_SCANNER TOK_LPAREN TOK_SYSTEM TOK_DOT TOK_ID TOK_RPAREN TOK_SEMI {
        std::string name = *$2;
        std::string source = "System." + *$9;
        delete $2;
        delete $9;
        $$ = new codeforge::ScannerDeclNode(std::move(name), std::move(source), @1.first_line);
    }
    ;

/* Java: sc.nextInt()  sc.nextFloat()  sc.nextBoolean()  sc.close() */
scanner_call
    : TOK_ID TOK_DOT TOK_ID TOK_LPAREN TOK_RPAREN {
        std::string scanner = *$1;
        std::string method = *$3;
        delete $1;
        delete $3;
        $$ = new codeforge::ScannerCallNode(std::move(scanner), std::move(method), @1.first_line);
    }
    ;

return_stmt
    : TOK_RETURN expr TOK_SEMI {
        $$ = new codeforge::ReturnNode($2, $1);
    }
    | TOK_RETURN TOK_SEMI {
        $$ = new codeforge::ReturnNode(nullptr, $1);
    }
    ;

print_stmt
    : TOK_PRINT TOK_LPAREN expr TOK_RPAREN TOK_SEMI {
        $$ = new codeforge::PrintNode($3, codeforge::PrintFlavor::GENERIC_PRINT, line_num);
    }
    | TOK_PRINTF TOK_LPAREN expr printf_args TOK_RPAREN TOK_SEMI {
        /* Like C: a string literal first argument is the format ("%d\n", i).
           printf(x) with any other single value is CodeForge's shortcut that
           prints the value on its own line. */
        auto* literal = dynamic_cast<codeforge::StringLiteralNode*>($3);
        if (literal != nullptr) {
            auto* print = new codeforge::PrintNode(nullptr, codeforge::PrintFlavor::C_PRINTF, line_num);
            print->isFormatted = true;
            print->format = literal->value;
            for (auto* arg : *$4) {
                print->args.emplace_back(arg);
            }
            delete $3;
            $$ = print;
        } else {
            auto* print = new codeforge::PrintNode($3, codeforge::PrintFlavor::C_PRINTF, line_num);
            for (auto* arg : *$4) {
                print->args.emplace_back(arg); /* reported by the semantic analyzer */
            }
            $$ = print;
        }
        delete $4;
    }
    | TOK_COUT TOK_SHL expr TOK_SEMI {
        $$ = new codeforge::PrintNode($3, codeforge::PrintFlavor::CPP_COUT, line_num);
    }
    | TOK_STD TOK_SCOPE TOK_COUT TOK_SHL expr TOK_SEMI {
        codeforge::PrintNode* print = new codeforge::PrintNode($5, codeforge::PrintFlavor::CPP_COUT, line_num);
        print->stdQualified = true;
        $$ = print;
    }
    | TOK_SYSTEM TOK_DOT TOK_OUT TOK_DOT TOK_PRINTLN TOK_LPAREN expr TOK_RPAREN TOK_SEMI {
        $$ = new codeforge::PrintNode($7, codeforge::PrintFlavor::JAVA_SYSOUT, line_num);
    }
    ;

expr
    : expr TOK_OR expr    { $$ = new codeforge::BinaryExprNode(codeforge::Operator::OR,  $1, $3, line_num); }
    | expr TOK_AND expr   { $$ = new codeforge::BinaryExprNode(codeforge::Operator::AND, $1, $3, line_num); }
    | expr TOK_EQ expr    { $$ = new codeforge::BinaryExprNode(codeforge::Operator::EQ,  $1, $3, line_num); }
    | expr TOK_NEQ expr   { $$ = new codeforge::BinaryExprNode(codeforge::Operator::NEQ, $1, $3, line_num); }
    | expr TOK_LT expr    { $$ = new codeforge::BinaryExprNode(codeforge::Operator::LT,  $1, $3, line_num); }
    | expr TOK_GT expr    { $$ = new codeforge::BinaryExprNode(codeforge::Operator::GT,  $1, $3, line_num); }
    | expr TOK_LE expr    { $$ = new codeforge::BinaryExprNode(codeforge::Operator::LE,  $1, $3, line_num); }
    | expr TOK_GE expr    { $$ = new codeforge::BinaryExprNode(codeforge::Operator::GE,  $1, $3, line_num); }
    | expr TOK_PLUS expr  { $$ = new codeforge::BinaryExprNode(codeforge::Operator::ADD, $1, $3, line_num); }
    | expr TOK_MINUS expr { $$ = new codeforge::BinaryExprNode(codeforge::Operator::SUB, $1, $3, line_num); }
    | expr TOK_MUL expr   { $$ = new codeforge::BinaryExprNode(codeforge::Operator::MUL, $1, $3, line_num); }
    | expr TOK_DIV expr   { $$ = new codeforge::BinaryExprNode(codeforge::Operator::DIV, $1, $3, line_num); }
    | expr TOK_MOD expr   { $$ = new codeforge::BinaryExprNode(codeforge::Operator::MOD, $1, $3, line_num); }
    | TOK_NOT expr              { $$ = new codeforge::UnaryExprNode(codeforge::Operator::NOT, $2, line_num); }
    | TOK_MINUS expr %prec UMINUS { $$ = new codeforge::UnaryExprNode(codeforge::Operator::NEG, $2, line_num); }
    | TOK_PLUS expr  %prec UPLUS  { $$ = new codeforge::UnaryExprNode(codeforge::Operator::POS, $2, line_num); }
    | TOK_LPAREN expr TOK_RPAREN { $$ = $2; }
    | TOK_LPAREN type_spec TOK_RPAREN expr %prec UCAST {
        $$ = new codeforge::CastNode($2, keywordToDataType($2), $4, @1.first_line);
    }
    | TOK_INT_LIT   { $$ = new codeforge::IntLiteralNode($1, line_num); }
    | TOK_FLOAT_LIT { $$ = new codeforge::FloatLiteralNode($1, line_num); }
    | TOK_TRUE      { $$ = new codeforge::BoolLiteralNode($1, line_num); }
    | TOK_FALSE     { $$ = new codeforge::BoolLiteralNode($1, line_num); }
    | TOK_STRING_LIT {
        std::string text = *$1;
        delete $1;
        $$ = new codeforge::StringLiteralNode(std::move(text), line_num);
    }
    | TOK_ID {
        std::string name = *$1;
        delete $1;
        $$ = new codeforge::IdentifierNode(std::move(name), line_num);
    }
    | scanner_call { $$ = $1; }
    ;

%%

/* Bison reports token names (TOK_SEMI, $end); show students the source text instead (';', end of file) */
static std::string friendlySyntaxMessage(std::string msg) {
    static const std::pair<const char*, const char*> names[] = {
        {"$end", "end of file"},
        {"TOK_INT_LIT", "integer literal"}, {"TOK_FLOAT_LIT", "float literal"},
        {"TOK_STRING_LIT", "string literal"}, {"TOK_ID", "identifier"},
        {"TOK_INT", "'int'"}, {"TOK_FLOAT", "'float'"}, {"TOK_BOOLEAN", "'boolean'"}, {"TOK_BOOL", "'bool'"},
        {"TOK_IF", "'if'"}, {"TOK_ELSE", "'else'"}, {"TOK_WHILE", "'while'"}, {"TOK_FOR", "'for'"},
        {"TOK_TRUE", "'true'"}, {"TOK_FALSE", "'false'"},
        {"TOK_PRINTF", "'printf'"}, {"TOK_PRINTLN", "'println'"}, {"TOK_PRINT", "'print'"},
        {"TOK_COUT", "'cout'"}, {"TOK_STD", "'std'"}, {"TOK_SYSTEM", "'System'"}, {"TOK_OUT", "'out'"},
        {"TOK_EQ", "'=='"}, {"TOK_NEQ", "'!='"}, {"TOK_LE", "'<='"}, {"TOK_GE", "'>='"},
        {"TOK_AND", "'&&'"}, {"TOK_OR", "'||'"}, {"TOK_SHL", "'<<'"}, {"TOK_SCOPE", "'::'"},
        {"TOK_PLUS", "'+'"}, {"TOK_MINUS", "'-'"}, {"TOK_MUL", "'*'"}, {"TOK_DIV", "'/'"}, {"TOK_MOD", "'%'"},
        {"TOK_LT", "'<'"}, {"TOK_GT", "'>'"}, {"TOK_NOT", "'!'"}, {"TOK_ASSIGN", "'='"}, {"TOK_DOT", "'.'"},
        {"TOK_LPAREN", "'('"}, {"TOK_RPAREN", "')'"}, {"TOK_LBRACE", "'{'"}, {"TOK_RBRACE", "'}'"},
        {"TOK_SEMI", "';'"}, {"TOK_COMMA", "','"},
        {"TOK_LBRACKET", "'['"}, {"TOK_RBRACKET", "']'"},
        {"TOK_MAIN", "'main'"}, {"TOK_VOID", "'void'"}, {"TOK_RETURN", "'return'"},
        {"TOK_PUBLIC", "'public'"}, {"TOK_CLASS", "'class'"}, {"TOK_STATIC", "'static'"},
        {"TOK_STRING_TYPE", "'String'"},
        {"TOK_INCLUDE", "#include"}, {"TOK_USING", "'using'"}, {"TOK_NAMESPACE", "'namespace'"},
        {"TOK_IMPORT", "'import'"},
        {"TOK_SCANF", "'scanf'"}, {"TOK_CIN", "'cin'"}, {"TOK_SHR", "'>>'"}, {"TOK_AMP", "'&'"},
        {"TOK_SCANNER", "'Scanner'"}, {"TOK_NEW", "'new'"},
    };
    /* Longer names come first in the table where one is a prefix of another (TOK_INT_LIT before TOK_INT) */
    for (const auto& entry : names) {
        const std::string from = entry.first;
        size_t pos = 0;
        while ((pos = msg.find(from, pos)) != std::string::npos) {
            size_t end = pos + from.size();
            bool wholeWord = end >= msg.size() || !(std::isalnum(static_cast<unsigned char>(msg[end])) || msg[end] == '_');
            if (wholeWord) {
                msg.replace(pos, from.size(), entry.second);
                pos += std::string(entry.second).size();
            } else {
                pos = end;
            }
        }
    }
    return msg;
}

void yyerror(const char* s) {
    std::string msg = friendlySyntaxMessage(s ? s : "Syntax error");
    if (yytext && yytext[0] != '\0' && yytext[0] != '\n' && yytext[0] != '\r') {
        msg += " (near '" + std::string(yytext) + "')";
    }
    if (msg.find("expecting 'main'") != std::string::npos) {
        msg += ". Every statement must be inside 'int main() { ... }'";
    }

    /* Reaching end of file without ever seeing 'main' means the entry point is missing */
    bool sawMain = false;
    for (const auto& tok : g_tokens) {
        if (tok.type == "TOK_MAIN") {
            sawMain = true;
            break;
        }
    }
    if (!sawMain && msg.find("unexpected end of file") != std::string::npos) {
        msg = "Program has no 'main' function: every program needs 'int main() { ... }' "
              "(or a Java class with 'public static void main(String[] args)')";
    }

    if (g_error_reporter) {
        g_error_reporter->reportSyntax(line_num, msg, token_col);
    } else {
        std::fprintf(stderr, "Syntax Error at line %d, col %d: %s\n",
                     line_num, token_col, msg.c_str());
    }
}