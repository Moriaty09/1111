%{
#include "ast.h"
#include "yacc.tab.h"
#include <iostream>
#include <memory>

int yylex(YYSTYPE *yylval, YYLTYPE *yylloc);

void yyerror(YYLTYPE *locp, const char* s) {
    std::cerr << "Parser Error at line " << locp->first_line << " column " << locp->first_column << ": " << s << std::endl;
}

using namespace ast;

// 常量算术表达式折叠：int op int -> int，含 float -> float；非数值或除零返回 nullptr（由调用处触发语法错误）
static std::shared_ptr<ast::Value> fold_arith(const std::shared_ptr<ast::Value> &a, int op,
                                              const std::shared_ptr<ast::Value> &b) {
    auto ai = std::dynamic_pointer_cast<ast::IntLit>(a);
    auto af = std::dynamic_pointer_cast<ast::FloatLit>(a);
    auto bi = std::dynamic_pointer_cast<ast::IntLit>(b);
    auto bf = std::dynamic_pointer_cast<ast::FloatLit>(b);
    if ((!ai && !af) || (!bi && !bf)) return nullptr;
    if (ai && bi) {
        int x = ai->val, y = bi->val;
        switch (op) {
            case ast::SV_ARITH_ADD: return std::make_shared<ast::IntLit>(x + y);
            case ast::SV_ARITH_SUB: return std::make_shared<ast::IntLit>(x - y);
            case ast::SV_ARITH_MUL: return std::make_shared<ast::IntLit>(x * y);
            case ast::SV_ARITH_DIV: return y == 0 ? nullptr : std::make_shared<ast::IntLit>(x / y);
        }
        return nullptr;
    }
    double x = ai ? (double)ai->val : (double)af->val;
    double y = bi ? (double)bi->val : (double)bf->val;
    switch (op) {
        case ast::SV_ARITH_ADD: return std::make_shared<ast::FloatLit>((float)(x + y));
        case ast::SV_ARITH_SUB: return std::make_shared<ast::FloatLit>((float)(x - y));
        case ast::SV_ARITH_MUL: return std::make_shared<ast::FloatLit>((float)(x * y));
        case ast::SV_ARITH_DIV: return y == 0 ? nullptr : std::make_shared<ast::FloatLit>((float)(x / y));
    }
    return nullptr;
}
%}

// request a pure (reentrant) parser
%define api.pure full
// enable location in error handler
%locations
// enable verbose syntax error message
%define parse.error verbose

// keywords
%token SHOW TABLES CREATE TABLE DROP DESC INSERT INTO VALUES DELETE FROM ASC ORDER BY
WHERE UPDATE SET SELECT INT CHAR FLOAT INDEX AND JOIN EXIT HELP TXN_BEGIN TXN_COMMIT TXN_ABORT TXN_ROLLBACK ORDER_BY ENABLE_NESTLOOP ENABLE_SORTMERGE
GROUP HAVING LIMIT AS COUNT MAX MIN SUM AVG EXPLAIN ANALYZE ON UNION
TRANSACTION ISOLATION LEVEL SNAPSHOT SERIALIZABLE STATIC_CHECKPOINT
// non-keywords
%token LEQ NEQ GEQ T_EOF

// type-specific tokens
%token <sv_str> IDENTIFIER VALUE_STRING
%token <sv_int> VALUE_INT
%token <sv_float> VALUE_FLOAT
%token <sv_bool> VALUE_BOOL

// specify types for non-terminal symbol
%type <sv_node> stmt dbStmt ddl dml txnStmt setStmt explainStmt selectStmt unionBody
%type <sv_field> field
%type <sv_fields> fieldList
%type <sv_type_len> type
%type <sv_comp_op> op
%type <sv_expr> expr
%type <sv_val> value num_expr
%type <sv_vals> valueList
%type <sv_int> arith_op
%type <sv_str> tbName colName
%type <sv_strs> colNameList
%type <sv_from> tableList
%type <sv_col> col selItem agg_expr
%type <sv_cols> colList selector selList opt_group_by
%type <sv_set_clause> setClause
%type <sv_set_clauses> setClauses
%type <sv_cond> condition
%type <sv_conds> whereClause optWhereClause opt_having
%type <sv_orderby> order_item
%type <sv_orderby_list> order_clause opt_order_clause
%type <sv_orderby_dir> opt_asc_desc
%type <sv_setKnobType> set_knob_type
%type <sv_int> opt_limit

%%
start:
        stmt ';'
    {
        parse_tree = $1;
        YYACCEPT;
    }
    |   HELP
    {
        parse_tree = std::make_shared<Help>();
        YYACCEPT;
    }
    |   EXIT
    {
        parse_tree = nullptr;
        YYACCEPT;
    }
    |   T_EOF
    {
        parse_tree = nullptr;
        YYACCEPT;
    }
    ;

stmt:
        dbStmt
    |   ddl
    |   dml
    |   txnStmt
    |   setStmt
    |   explainStmt
    ;

explainStmt:
        EXPLAIN ANALYZE dml
    {
        $$ = std::make_shared<ExplainStmt>($3);
    }
    ;

txnStmt:
        TXN_BEGIN
    {
        $$ = std::make_shared<TxnBegin>();
    }
    |   TXN_COMMIT
    {
        $$ = std::make_shared<TxnCommit>();
    }
    |   TXN_ABORT
    {
        $$ = std::make_shared<TxnAbort>();
    }
    | TXN_ROLLBACK
    {
        $$ = std::make_shared<TxnRollback>();
    }
    ;

dbStmt:
        SHOW TABLES
    {
        $$ = std::make_shared<ShowTables>();
    }
    |   SHOW INDEX FROM tbName
    {
        $$ = std::make_shared<ShowIndex>($4);
    }
    ;

setStmt:
        SET set_knob_type '=' VALUE_BOOL
    {
        $$ = std::make_shared<SetStmt>($2, $4);
    }
    |   SET TRANSACTION ISOLATION LEVEL SNAPSHOT ISOLATION
    {
        $$ = std::make_shared<SetIsolationStmt>(false);
    }
    |   SET TRANSACTION ISOLATION LEVEL SERIALIZABLE
    {
        $$ = std::make_shared<SetIsolationStmt>(true);
    }
    ;

ddl:
        CREATE TABLE tbName '(' fieldList ')'
    {
        $$ = std::make_shared<CreateTable>($3, $5);
    }
    |   DROP TABLE tbName
    {
        $$ = std::make_shared<DropTable>($3);
    }
    |   DESC tbName
    {
        $$ = std::make_shared<DescTable>($2);
    }
    |   CREATE INDEX tbName '(' colNameList ')'
    {
        $$ = std::make_shared<CreateIndex>($3, $5);
    }
    |   DROP INDEX tbName '(' colNameList ')'
    {
        $$ = std::make_shared<DropIndex>($3, $5);
    }
    |   CREATE STATIC_CHECKPOINT
    {
        $$ = std::make_shared<CreateStaticCheckpoint>();
    }
    ;

dml:
        INSERT INTO tbName VALUES '(' valueList ')'
    {
        $$ = std::make_shared<InsertStmt>($3, $6);
    }
    |   DELETE FROM tbName optWhereClause
    {
        $$ = std::make_shared<DeleteStmt>($3, $4);
    }
    |   UPDATE tbName SET setClauses optWhereClause
    {
        $$ = std::make_shared<UpdateStmt>($2, $4, $5);
    }
    |   selectStmt
    {
        $$ = $1;
    }
    |   SELECT selector FROM '(' unionBody ')' AS tbName opt_order_clause
    {
        auto union_stmt = std::dynamic_pointer_cast<UnionStmt>($5);
        union_stmt->alias = $8;
        union_stmt->order = $9;
        $$ = union_stmt;
    }
    |   SELECT selector FROM '(' unionBody ')' tbName opt_order_clause
    {
        auto union_stmt = std::dynamic_pointer_cast<UnionStmt>($5);
        union_stmt->alias = $7;
        union_stmt->order = $8;
        $$ = union_stmt;
    }
    ;

selectStmt:
        SELECT selector FROM tableList optWhereClause opt_group_by opt_having opt_order_clause opt_limit
    {
        auto select_stmt = std::make_shared<SelectStmt>($2, $4, $5, $8);
        select_stmt->group_bys = $6;
        select_stmt->havings = $7;
        select_stmt->limit = $9;
        $$ = select_stmt;
    }
    ;

unionBody:
        selectStmt UNION selectStmt
    {
        auto union_stmt = std::make_shared<UnionStmt>();
        union_stmt->selects.push_back(std::dynamic_pointer_cast<SelectStmt>($1));
        union_stmt->selects.push_back(std::dynamic_pointer_cast<SelectStmt>($3));
        $$ = union_stmt;
    }
    |   unionBody UNION selectStmt
    {
        auto union_stmt = std::dynamic_pointer_cast<UnionStmt>($1);
        union_stmt->selects.push_back(std::dynamic_pointer_cast<SelectStmt>($3));
        $$ = union_stmt;
    }
    ;

fieldList:
        field
    {
        $$ = std::vector<std::shared_ptr<Field>>{$1};
    }
    |   fieldList ',' field
    {
        $$.push_back($3);
    }
    ;

colNameList:
        colName
    {
        $$ = std::vector<std::string>{$1};
    }
    | colNameList ',' colName
    {
        $$.push_back($3);
    }
    ;

field:
        colName type
    {
        $$ = std::make_shared<ColDef>($1, $2);
    }
    ;

type:
        INT
    {
        $$ = std::make_shared<TypeLen>(SV_TYPE_INT, sizeof(int));
    }
    |   CHAR '(' VALUE_INT ')'
    {
        $$ = std::make_shared<TypeLen>(SV_TYPE_STRING, $3);
    }
    |   FLOAT
    {
        $$ = std::make_shared<TypeLen>(SV_TYPE_FLOAT, sizeof(float));
    }
    ;

valueList:
        value
    {
        $$ = std::vector<std::shared_ptr<Value>>{$1};
    }
    |   valueList ',' value
    {
        $$.push_back($3);
    }
    ;

value:
        VALUE_INT
    {
        $$ = std::make_shared<IntLit>($1);
    }
    |   VALUE_FLOAT
    {
        $$ = std::make_shared<FloatLit>($1);
    }
    |   VALUE_STRING
    {
        $$ = std::make_shared<StringLit>($1);
    }
    |   VALUE_BOOL
    {
        $$ = std::make_shared<BoolLit>($1);
    }
    ;

condition:
        col op expr
    {
        $$ = std::make_shared<BinaryExpr>($1, $2, $3);
    }
    |   agg_expr op expr
    {
        $$ = std::make_shared<BinaryExpr>($1, $2, $3);
    }
    ;

agg_expr:
        COUNT '(' '*' ')'
    {
        $$ = std::make_shared<Col>("", "", AGG_COUNT);
    }
    |   COUNT '(' col ')'
    {
        $$ = $3;
        $$->agg_type = AGG_COUNT;
    }
    |   MAX '(' col ')'
    {
        $$ = $3;
        $$->agg_type = AGG_MAX;
    }
    |   MIN '(' col ')'
    {
        $$ = $3;
        $$->agg_type = AGG_MIN;
    }
    |   SUM '(' col ')'
    {
        $$ = $3;
        $$->agg_type = AGG_SUM;
    }
    |   AVG '(' col ')'
    {
        $$ = $3;
        $$->agg_type = AGG_AVG;
    }
    ;

selItem:
        col
    {
        $$ = $1;
    }
    |   col AS colName
    {
        $$ = $1;
        $$->alias = $3;
    }
    |   agg_expr
    {
        $$ = $1;
    }
    |   agg_expr AS colName
    {
        $$ = $1;
        $$->alias = $3;
    }
    ;

selList:
        selItem
    {
        $$ = std::vector<std::shared_ptr<Col>>{$1};
    }
    |   selList ',' selItem
    {
        $$.push_back($3);
    }
    ;

optWhereClause:
        /* epsilon */ { /* ignore*/ }
    |   WHERE whereClause
    {
        $$ = $2;
    }
    ;

whereClause:
        condition 
    {
        $$ = std::vector<std::shared_ptr<BinaryExpr>>{$1};
    }
    |   whereClause AND condition
    {
        $$.push_back($3);
    }
    ;

col:
        tbName '.' colName
    {
        $$ = std::make_shared<Col>($1, $3);
    }
    |   colName
    {
        $$ = std::make_shared<Col>("", $1);
    }
    ;

colList:
        col
    {
        $$ = std::vector<std::shared_ptr<Col>>{$1};
    }
    |   colList ',' col
    {
        $$.push_back($3);
    }
    ;

op:
        '='
    {
        $$ = SV_OP_EQ;
    }
    |   '<'
    {
        $$ = SV_OP_LT;
    }
    |   '>'
    {
        $$ = SV_OP_GT;
    }
    |   NEQ
    {
        $$ = SV_OP_NE;
    }
    |   LEQ
    {
        $$ = SV_OP_LE;
    }
    |   GEQ
    {
        $$ = SV_OP_GE;
    }
    ;

expr:
        num_expr
    {
        $$ = std::static_pointer_cast<Expr>($1);
    }
    |   col
    {
        $$ = std::static_pointer_cast<Expr>($1);
    }
    ;

arith_op:
        '+'   { $$ = SV_ARITH_ADD; }
    |   '-'   { $$ = SV_ARITH_SUB; }
    |   '*'   { $$ = SV_ARITH_MUL; }
    |   '/'   { $$ = SV_ARITH_DIV; }
    ;

/* 常量算术表达式（解析期折叠为单个字面量）；
   注意词法把 "+5"/"-5" 吞为带符号字面量，因此 "3001-20" 到达语法层是两个相邻字面量，按加法折叠 */
num_expr:
        value
    {
        $$ = $1;
    }
    |   num_expr arith_op value
    {
        $$ = fold_arith($1, $2, $3);
        if ($$ == nullptr) YYERROR;
    }
    |   num_expr VALUE_INT
    {
        $$ = fold_arith($1, SV_ARITH_ADD, std::make_shared<IntLit>($2));
        if ($$ == nullptr) YYERROR;
    }
    |   num_expr VALUE_FLOAT
    {
        $$ = fold_arith($1, SV_ARITH_ADD, std::make_shared<FloatLit>($2));
        if ($$ == nullptr) YYERROR;
    }
    |   '(' num_expr ')'
    {
        $$ = $2;
    }
    ;

setClauses:
        setClause
    {
        $$ = std::vector<std::shared_ptr<SetClause>>{$1};
    }
    |   setClauses ',' setClause
    {
        $$.push_back($3);
    }
    ;

setClause:
        colName '=' num_expr
    {
        $$ = std::make_shared<SetClause>($1, $3);
    }
    |   colName '=' colName arith_op num_expr
    {
        $$ = std::make_shared<SetClause>($1, $3, (SvArithOp)$4, $5);
    }
    |   colName '=' colName VALUE_INT
    {
        /* "c_balance=c_balance-5" 词法形态：IDENT 后跟带符号 int 字面量，按加法处理 */
        $$ = std::make_shared<SetClause>($1, $3, SV_ARITH_ADD, std::make_shared<IntLit>($4));
    }
    |   colName '=' colName VALUE_FLOAT
    {
        $$ = std::make_shared<SetClause>($1, $3, SV_ARITH_ADD, std::make_shared<FloatLit>($4));
    }
    ;

selector:
        '*'
    {
        $$ = {};
    }
    |   selList
    ;

tableList:
        tbName
    {
        $$ = std::make_shared<FromClause>();
        $$->tabs.push_back($1);
        $$->aliases.push_back("");
    }
    |   tbName IDENTIFIER
    {
        $$ = std::make_shared<FromClause>();
        $$->tabs.push_back($1);
        $$->aliases.push_back($2);
    }
    |   tableList ',' tbName
    {
        $$->tabs.push_back($3);
        $$->aliases.push_back("");
    }
    |   tableList ',' tbName IDENTIFIER
    {
        $$->tabs.push_back($3);
        $$->aliases.push_back($4);
    }
    |   tableList JOIN tbName
    {
        $$->tabs.push_back($3);
        $$->aliases.push_back("");
    }
    |   tableList JOIN tbName ON whereClause
    {
        $$->tabs.push_back($3);
        $$->aliases.push_back("");
        for (auto &cond : $5) {
            $$->on_conds.push_back(cond);
        }
    }
    |   tableList JOIN tbName IDENTIFIER ON whereClause
    {
        $$->tabs.push_back($3);
        $$->aliases.push_back($4);
        for (auto &cond : $6) {
            $$->on_conds.push_back(cond);
        }
    }
    ;

opt_order_clause:
    ORDER BY order_clause
    {
        $$ = $3;
    }
    |   /* epsilon */ { $$ = std::make_shared<OrderByList>(); }
    ;

order_clause:
      order_item
    {
        $$ = std::make_shared<OrderByList>();
        $$->items.push_back($1);
    }
    |   order_clause ',' order_item
    {
        $$->items.push_back($3);
    }
    ;

order_item:
      col  opt_asc_desc
    {
        $$ = std::make_shared<OrderBy>($1, $2);
    }
    ;

opt_asc_desc:
    ASC          { $$ = OrderBy_ASC;     }
    |  DESC      { $$ = OrderBy_DESC;    }
    |       { $$ = OrderBy_DEFAULT; }
    ;

opt_group_by:
    GROUP BY colList
    {
        $$ = $3;
    }
    |   /* epsilon */ { $$ = {}; }
    ;

opt_having:
    HAVING whereClause
    {
        $$ = $2;
    }
    |   /* epsilon */ { $$ = {}; }
    ;

opt_limit:
    LIMIT VALUE_INT
    {
        $$ = $2;
    }
    |   /* epsilon */ { $$ = -1; }
    ;

set_knob_type:
    ENABLE_NESTLOOP { $$ = EnableNestLoop; }
    |   ENABLE_SORTMERGE { $$ = EnableSortMerge; }
    ;

tbName: IDENTIFIER;

colName: IDENTIFIER;
%%
