/* A Bison parser, made by GNU Bison 3.8.2.  */

/* Bison implementation for Yacc-like parsers in C

   Copyright (C) 1984, 1989-1990, 2000-2015, 2018-2021 Free Software Foundation,
   Inc.

   This program is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <https://www.gnu.org/licenses/>.  */

/* As a special exception, you may create a larger work that contains
   part or all of the Bison parser skeleton and distribute that work
   under terms of your choice, so long as that work isn't itself a
   parser generator using the skeleton or a modified version thereof
   as a parser skeleton.  Alternatively, if you modify or redistribute
   the parser skeleton itself, you may (at your option) remove this
   special exception, which will cause the skeleton and the resulting
   Bison output files to be licensed under the GNU General Public
   License without this special exception.

   This special exception was added by the Free Software Foundation in
   version 2.2 of Bison.  */

/* C LALR(1) parser skeleton written by Richard Stallman, by
   simplifying the original so-called "semantic" parser.  */

/* DO NOT RELY ON FEATURES THAT ARE NOT DOCUMENTED in the manual,
   especially those whose name start with YY_ or yy_.  They are
   private implementation details that can be changed or removed.  */

/* All symbols defined below should begin with yy or YY, to avoid
   infringing on user name space.  This should be done even for local
   variables, as they might otherwise be expanded by user macros.
   There are some unavoidable exceptions within include files to
   define necessary library symbols; they are noted "INFRINGES ON
   USER NAME SPACE" below.  */

/* Identify Bison output, and Bison version.  */
#define YYBISON 30802

/* Bison version string.  */
#define YYBISON_VERSION "3.8.2"

/* Skeleton name.  */
#define YYSKELETON_NAME "yacc.c"

/* Pure parsers.  */
#define YYPURE 2

/* Push parsers.  */
#define YYPUSH 0

/* Pull parsers.  */
#define YYPULL 1




/* First part of user prologue.  */
#line 1 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"

#include "ast.h"
#include "yacc.tab.h"
#include <iostream>
#include <memory>

int yylex(YYSTYPE *yylval, YYLTYPE *yylloc);

void yyerror(YYLTYPE *locp, const char* s) {
    std::cerr << "Parser Error at line " << locp->first_line << " column " << locp->first_column << ": " << s << std::endl;
}

using namespace ast;

#line 86 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"

# ifndef YY_CAST
#  ifdef __cplusplus
#   define YY_CAST(Type, Val) static_cast<Type> (Val)
#   define YY_REINTERPRET_CAST(Type, Val) reinterpret_cast<Type> (Val)
#  else
#   define YY_CAST(Type, Val) ((Type) (Val))
#   define YY_REINTERPRET_CAST(Type, Val) ((Type) (Val))
#  endif
# endif
# ifndef YY_NULLPTR
#  if defined __cplusplus
#   if 201103L <= __cplusplus
#    define YY_NULLPTR nullptr
#   else
#    define YY_NULLPTR 0
#   endif
#  else
#   define YY_NULLPTR ((void*)0)
#  endif
# endif

#include "yacc.tab.h"
/* Symbol kind.  */
enum yysymbol_kind_t
{
  YYSYMBOL_YYEMPTY = -2,
  YYSYMBOL_YYEOF = 0,                      /* "end of file"  */
  YYSYMBOL_YYerror = 1,                    /* error  */
  YYSYMBOL_YYUNDEF = 2,                    /* "invalid token"  */
  YYSYMBOL_SHOW = 3,                       /* SHOW  */
  YYSYMBOL_TABLES = 4,                     /* TABLES  */
  YYSYMBOL_CREATE = 5,                     /* CREATE  */
  YYSYMBOL_TABLE = 6,                      /* TABLE  */
  YYSYMBOL_DROP = 7,                       /* DROP  */
  YYSYMBOL_DESC = 8,                       /* DESC  */
  YYSYMBOL_INSERT = 9,                     /* INSERT  */
  YYSYMBOL_INTO = 10,                      /* INTO  */
  YYSYMBOL_VALUES = 11,                    /* VALUES  */
  YYSYMBOL_DELETE = 12,                    /* DELETE  */
  YYSYMBOL_FROM = 13,                      /* FROM  */
  YYSYMBOL_ASC = 14,                       /* ASC  */
  YYSYMBOL_ORDER = 15,                     /* ORDER  */
  YYSYMBOL_BY = 16,                        /* BY  */
  YYSYMBOL_WHERE = 17,                     /* WHERE  */
  YYSYMBOL_UPDATE = 18,                    /* UPDATE  */
  YYSYMBOL_SET = 19,                       /* SET  */
  YYSYMBOL_SELECT = 20,                    /* SELECT  */
  YYSYMBOL_INT = 21,                       /* INT  */
  YYSYMBOL_CHAR = 22,                      /* CHAR  */
  YYSYMBOL_FLOAT = 23,                     /* FLOAT  */
  YYSYMBOL_INDEX = 24,                     /* INDEX  */
  YYSYMBOL_AND = 25,                       /* AND  */
  YYSYMBOL_JOIN = 26,                      /* JOIN  */
  YYSYMBOL_EXIT = 27,                      /* EXIT  */
  YYSYMBOL_HELP = 28,                      /* HELP  */
  YYSYMBOL_TXN_BEGIN = 29,                 /* TXN_BEGIN  */
  YYSYMBOL_TXN_COMMIT = 30,                /* TXN_COMMIT  */
  YYSYMBOL_TXN_ABORT = 31,                 /* TXN_ABORT  */
  YYSYMBOL_TXN_ROLLBACK = 32,              /* TXN_ROLLBACK  */
  YYSYMBOL_ORDER_BY = 33,                  /* ORDER_BY  */
  YYSYMBOL_ENABLE_NESTLOOP = 34,           /* ENABLE_NESTLOOP  */
  YYSYMBOL_ENABLE_SORTMERGE = 35,          /* ENABLE_SORTMERGE  */
  YYSYMBOL_GROUP = 36,                     /* GROUP  */
  YYSYMBOL_HAVING = 37,                    /* HAVING  */
  YYSYMBOL_LIMIT = 38,                     /* LIMIT  */
  YYSYMBOL_AS = 39,                        /* AS  */
  YYSYMBOL_COUNT = 40,                     /* COUNT  */
  YYSYMBOL_MAX = 41,                       /* MAX  */
  YYSYMBOL_MIN = 42,                       /* MIN  */
  YYSYMBOL_SUM = 43,                       /* SUM  */
  YYSYMBOL_AVG = 44,                       /* AVG  */
  YYSYMBOL_EXPLAIN = 45,                   /* EXPLAIN  */
  YYSYMBOL_ANALYZE = 46,                   /* ANALYZE  */
  YYSYMBOL_ON = 47,                        /* ON  */
  YYSYMBOL_UNION = 48,                     /* UNION  */
  YYSYMBOL_TRANSACTION = 49,               /* TRANSACTION  */
  YYSYMBOL_ISOLATION = 50,                 /* ISOLATION  */
  YYSYMBOL_LEVEL = 51,                     /* LEVEL  */
  YYSYMBOL_SNAPSHOT = 52,                  /* SNAPSHOT  */
  YYSYMBOL_SERIALIZABLE = 53,              /* SERIALIZABLE  */
  YYSYMBOL_STATIC_CHECKPOINT = 54,         /* STATIC_CHECKPOINT  */
  YYSYMBOL_LEQ = 55,                       /* LEQ  */
  YYSYMBOL_NEQ = 56,                       /* NEQ  */
  YYSYMBOL_GEQ = 57,                       /* GEQ  */
  YYSYMBOL_T_EOF = 58,                     /* T_EOF  */
  YYSYMBOL_IDENTIFIER = 59,                /* IDENTIFIER  */
  YYSYMBOL_VALUE_STRING = 60,              /* VALUE_STRING  */
  YYSYMBOL_VALUE_INT = 61,                 /* VALUE_INT  */
  YYSYMBOL_VALUE_FLOAT = 62,               /* VALUE_FLOAT  */
  YYSYMBOL_VALUE_BOOL = 63,                /* VALUE_BOOL  */
  YYSYMBOL_64_ = 64,                       /* ';'  */
  YYSYMBOL_65_ = 65,                       /* '='  */
  YYSYMBOL_66_ = 66,                       /* '('  */
  YYSYMBOL_67_ = 67,                       /* ')'  */
  YYSYMBOL_68_ = 68,                       /* ','  */
  YYSYMBOL_69_ = 69,                       /* '*'  */
  YYSYMBOL_70_ = 70,                       /* '.'  */
  YYSYMBOL_71_ = 71,                       /* '<'  */
  YYSYMBOL_72_ = 72,                       /* '>'  */
  YYSYMBOL_YYACCEPT = 73,                  /* $accept  */
  YYSYMBOL_start = 74,                     /* start  */
  YYSYMBOL_stmt = 75,                      /* stmt  */
  YYSYMBOL_explainStmt = 76,               /* explainStmt  */
  YYSYMBOL_txnStmt = 77,                   /* txnStmt  */
  YYSYMBOL_dbStmt = 78,                    /* dbStmt  */
  YYSYMBOL_setStmt = 79,                   /* setStmt  */
  YYSYMBOL_ddl = 80,                       /* ddl  */
  YYSYMBOL_dml = 81,                       /* dml  */
  YYSYMBOL_selectStmt = 82,                /* selectStmt  */
  YYSYMBOL_unionBody = 83,                 /* unionBody  */
  YYSYMBOL_fieldList = 84,                 /* fieldList  */
  YYSYMBOL_colNameList = 85,               /* colNameList  */
  YYSYMBOL_field = 86,                     /* field  */
  YYSYMBOL_type = 87,                      /* type  */
  YYSYMBOL_valueList = 88,                 /* valueList  */
  YYSYMBOL_value = 89,                     /* value  */
  YYSYMBOL_condition = 90,                 /* condition  */
  YYSYMBOL_agg_expr = 91,                  /* agg_expr  */
  YYSYMBOL_selItem = 92,                   /* selItem  */
  YYSYMBOL_selList = 93,                   /* selList  */
  YYSYMBOL_optWhereClause = 94,            /* optWhereClause  */
  YYSYMBOL_whereClause = 95,               /* whereClause  */
  YYSYMBOL_col = 96,                       /* col  */
  YYSYMBOL_colList = 97,                   /* colList  */
  YYSYMBOL_op = 98,                        /* op  */
  YYSYMBOL_expr = 99,                      /* expr  */
  YYSYMBOL_setClauses = 100,               /* setClauses  */
  YYSYMBOL_setClause = 101,                /* setClause  */
  YYSYMBOL_selector = 102,                 /* selector  */
  YYSYMBOL_tableList = 103,                /* tableList  */
  YYSYMBOL_opt_order_clause = 104,         /* opt_order_clause  */
  YYSYMBOL_order_clause = 105,             /* order_clause  */
  YYSYMBOL_order_item = 106,               /* order_item  */
  YYSYMBOL_opt_asc_desc = 107,             /* opt_asc_desc  */
  YYSYMBOL_opt_group_by = 108,             /* opt_group_by  */
  YYSYMBOL_opt_having = 109,               /* opt_having  */
  YYSYMBOL_opt_limit = 110,                /* opt_limit  */
  YYSYMBOL_set_knob_type = 111,            /* set_knob_type  */
  YYSYMBOL_tbName = 112,                   /* tbName  */
  YYSYMBOL_colName = 113                   /* colName  */
};
typedef enum yysymbol_kind_t yysymbol_kind_t;




#ifdef short
# undef short
#endif

/* On compilers that do not define __PTRDIFF_MAX__ etc., make sure
   <limits.h> and (if available) <stdint.h> are included
   so that the code can choose integer types of a good width.  */

#ifndef __PTRDIFF_MAX__
# include <limits.h> /* INFRINGES ON USER NAME SPACE */
# if defined __STDC_VERSION__ && 199901 <= __STDC_VERSION__
#  include <stdint.h> /* INFRINGES ON USER NAME SPACE */
#  define YY_STDINT_H
# endif
#endif

/* Narrow types that promote to a signed type and that can represent a
   signed or unsigned integer of at least N bits.  In tables they can
   save space and decrease cache pressure.  Promoting to a signed type
   helps avoid bugs in integer arithmetic.  */

#ifdef __INT_LEAST8_MAX__
typedef __INT_LEAST8_TYPE__ yytype_int8;
#elif defined YY_STDINT_H
typedef int_least8_t yytype_int8;
#else
typedef signed char yytype_int8;
#endif

#ifdef __INT_LEAST16_MAX__
typedef __INT_LEAST16_TYPE__ yytype_int16;
#elif defined YY_STDINT_H
typedef int_least16_t yytype_int16;
#else
typedef short yytype_int16;
#endif

/* Work around bug in HP-UX 11.23, which defines these macros
   incorrectly for preprocessor constants.  This workaround can likely
   be removed in 2023, as HPE has promised support for HP-UX 11.23
   (aka HP-UX 11i v2) only through the end of 2022; see Table 2 of
   <https://h20195.www2.hpe.com/V2/getpdf.aspx/4AA4-7673ENW.pdf>.  */
#ifdef __hpux
# undef UINT_LEAST8_MAX
# undef UINT_LEAST16_MAX
# define UINT_LEAST8_MAX 255
# define UINT_LEAST16_MAX 65535
#endif

#if defined __UINT_LEAST8_MAX__ && __UINT_LEAST8_MAX__ <= __INT_MAX__
typedef __UINT_LEAST8_TYPE__ yytype_uint8;
#elif (!defined __UINT_LEAST8_MAX__ && defined YY_STDINT_H \
       && UINT_LEAST8_MAX <= INT_MAX)
typedef uint_least8_t yytype_uint8;
#elif !defined __UINT_LEAST8_MAX__ && UCHAR_MAX <= INT_MAX
typedef unsigned char yytype_uint8;
#else
typedef short yytype_uint8;
#endif

#if defined __UINT_LEAST16_MAX__ && __UINT_LEAST16_MAX__ <= __INT_MAX__
typedef __UINT_LEAST16_TYPE__ yytype_uint16;
#elif (!defined __UINT_LEAST16_MAX__ && defined YY_STDINT_H \
       && UINT_LEAST16_MAX <= INT_MAX)
typedef uint_least16_t yytype_uint16;
#elif !defined __UINT_LEAST16_MAX__ && USHRT_MAX <= INT_MAX
typedef unsigned short yytype_uint16;
#else
typedef int yytype_uint16;
#endif

#ifndef YYPTRDIFF_T
# if defined __PTRDIFF_TYPE__ && defined __PTRDIFF_MAX__
#  define YYPTRDIFF_T __PTRDIFF_TYPE__
#  define YYPTRDIFF_MAXIMUM __PTRDIFF_MAX__
# elif defined PTRDIFF_MAX
#  ifndef ptrdiff_t
#   include <stddef.h> /* INFRINGES ON USER NAME SPACE */
#  endif
#  define YYPTRDIFF_T ptrdiff_t
#  define YYPTRDIFF_MAXIMUM PTRDIFF_MAX
# else
#  define YYPTRDIFF_T long
#  define YYPTRDIFF_MAXIMUM LONG_MAX
# endif
#endif

#ifndef YYSIZE_T
# ifdef __SIZE_TYPE__
#  define YYSIZE_T __SIZE_TYPE__
# elif defined size_t
#  define YYSIZE_T size_t
# elif defined __STDC_VERSION__ && 199901 <= __STDC_VERSION__
#  include <stddef.h> /* INFRINGES ON USER NAME SPACE */
#  define YYSIZE_T size_t
# else
#  define YYSIZE_T unsigned
# endif
#endif

#define YYSIZE_MAXIMUM                                  \
  YY_CAST (YYPTRDIFF_T,                                 \
           (YYPTRDIFF_MAXIMUM < YY_CAST (YYSIZE_T, -1)  \
            ? YYPTRDIFF_MAXIMUM                         \
            : YY_CAST (YYSIZE_T, -1)))

#define YYSIZEOF(X) YY_CAST (YYPTRDIFF_T, sizeof (X))


/* Stored state numbers (used for stacks). */
typedef yytype_uint8 yy_state_t;

/* State numbers in computations.  */
typedef int yy_state_fast_t;

#ifndef YY_
# if defined YYENABLE_NLS && YYENABLE_NLS
#  if ENABLE_NLS
#   include <libintl.h> /* INFRINGES ON USER NAME SPACE */
#   define YY_(Msgid) dgettext ("bison-runtime", Msgid)
#  endif
# endif
# ifndef YY_
#  define YY_(Msgid) Msgid
# endif
#endif


#ifndef YY_ATTRIBUTE_PURE
# if defined __GNUC__ && 2 < __GNUC__ + (96 <= __GNUC_MINOR__)
#  define YY_ATTRIBUTE_PURE __attribute__ ((__pure__))
# else
#  define YY_ATTRIBUTE_PURE
# endif
#endif

#ifndef YY_ATTRIBUTE_UNUSED
# if defined __GNUC__ && 2 < __GNUC__ + (7 <= __GNUC_MINOR__)
#  define YY_ATTRIBUTE_UNUSED __attribute__ ((__unused__))
# else
#  define YY_ATTRIBUTE_UNUSED
# endif
#endif

/* Suppress unused-variable warnings by "using" E.  */
#if ! defined lint || defined __GNUC__
# define YY_USE(E) ((void) (E))
#else
# define YY_USE(E) /* empty */
#endif

/* Suppress an incorrect diagnostic about yylval being uninitialized.  */
#if defined __GNUC__ && ! defined __ICC && 406 <= __GNUC__ * 100 + __GNUC_MINOR__
# if __GNUC__ * 100 + __GNUC_MINOR__ < 407
#  define YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN                           \
    _Pragma ("GCC diagnostic push")                                     \
    _Pragma ("GCC diagnostic ignored \"-Wuninitialized\"")
# else
#  define YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN                           \
    _Pragma ("GCC diagnostic push")                                     \
    _Pragma ("GCC diagnostic ignored \"-Wuninitialized\"")              \
    _Pragma ("GCC diagnostic ignored \"-Wmaybe-uninitialized\"")
# endif
# define YY_IGNORE_MAYBE_UNINITIALIZED_END      \
    _Pragma ("GCC diagnostic pop")
#else
# define YY_INITIAL_VALUE(Value) Value
#endif
#ifndef YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
# define YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
# define YY_IGNORE_MAYBE_UNINITIALIZED_END
#endif
#ifndef YY_INITIAL_VALUE
# define YY_INITIAL_VALUE(Value) /* Nothing. */
#endif

#if defined __cplusplus && defined __GNUC__ && ! defined __ICC && 6 <= __GNUC__
# define YY_IGNORE_USELESS_CAST_BEGIN                          \
    _Pragma ("GCC diagnostic push")                            \
    _Pragma ("GCC diagnostic ignored \"-Wuseless-cast\"")
# define YY_IGNORE_USELESS_CAST_END            \
    _Pragma ("GCC diagnostic pop")
#endif
#ifndef YY_IGNORE_USELESS_CAST_BEGIN
# define YY_IGNORE_USELESS_CAST_BEGIN
# define YY_IGNORE_USELESS_CAST_END
#endif


#define YY_ASSERT(E) ((void) (0 && (E)))

#if 1

/* The parser invokes alloca or malloc; define the necessary symbols.  */

# ifdef YYSTACK_USE_ALLOCA
#  if YYSTACK_USE_ALLOCA
#   ifdef __GNUC__
#    define YYSTACK_ALLOC __builtin_alloca
#   elif defined __BUILTIN_VA_ARG_INCR
#    include <alloca.h> /* INFRINGES ON USER NAME SPACE */
#   elif defined _AIX
#    define YYSTACK_ALLOC __alloca
#   elif defined _MSC_VER
#    include <malloc.h> /* INFRINGES ON USER NAME SPACE */
#    define alloca _alloca
#   else
#    define YYSTACK_ALLOC alloca
#    if ! defined _ALLOCA_H && ! defined EXIT_SUCCESS
#     include <stdlib.h> /* INFRINGES ON USER NAME SPACE */
      /* Use EXIT_SUCCESS as a witness for stdlib.h.  */
#     ifndef EXIT_SUCCESS
#      define EXIT_SUCCESS 0
#     endif
#    endif
#   endif
#  endif
# endif

# ifdef YYSTACK_ALLOC
   /* Pacify GCC's 'empty if-body' warning.  */
#  define YYSTACK_FREE(Ptr) do { /* empty */; } while (0)
#  ifndef YYSTACK_ALLOC_MAXIMUM
    /* The OS might guarantee only one guard page at the bottom of the stack,
       and a page size can be as small as 4096 bytes.  So we cannot safely
       invoke alloca (N) if N exceeds 4096.  Use a slightly smaller number
       to allow for a few compiler-allocated temporary stack slots.  */
#   define YYSTACK_ALLOC_MAXIMUM 4032 /* reasonable circa 2006 */
#  endif
# else
#  define YYSTACK_ALLOC YYMALLOC
#  define YYSTACK_FREE YYFREE
#  ifndef YYSTACK_ALLOC_MAXIMUM
#   define YYSTACK_ALLOC_MAXIMUM YYSIZE_MAXIMUM
#  endif
#  if (defined __cplusplus && ! defined EXIT_SUCCESS \
       && ! ((defined YYMALLOC || defined malloc) \
             && (defined YYFREE || defined free)))
#   include <stdlib.h> /* INFRINGES ON USER NAME SPACE */
#   ifndef EXIT_SUCCESS
#    define EXIT_SUCCESS 0
#   endif
#  endif
#  ifndef YYMALLOC
#   define YYMALLOC malloc
#   if ! defined malloc && ! defined EXIT_SUCCESS
void *malloc (YYSIZE_T); /* INFRINGES ON USER NAME SPACE */
#   endif
#  endif
#  ifndef YYFREE
#   define YYFREE free
#   if ! defined free && ! defined EXIT_SUCCESS
void free (void *); /* INFRINGES ON USER NAME SPACE */
#   endif
#  endif
# endif
#endif /* 1 */

#if (! defined yyoverflow \
     && (! defined __cplusplus \
         || (defined YYLTYPE_IS_TRIVIAL && YYLTYPE_IS_TRIVIAL \
             && defined YYSTYPE_IS_TRIVIAL && YYSTYPE_IS_TRIVIAL)))

/* A type that is properly aligned for any stack member.  */
union yyalloc
{
  yy_state_t yyss_alloc;
  YYSTYPE yyvs_alloc;
  YYLTYPE yyls_alloc;
};

/* The size of the maximum gap between one aligned stack and the next.  */
# define YYSTACK_GAP_MAXIMUM (YYSIZEOF (union yyalloc) - 1)

/* The size of an array large to enough to hold all stacks, each with
   N elements.  */
# define YYSTACK_BYTES(N) \
     ((N) * (YYSIZEOF (yy_state_t) + YYSIZEOF (YYSTYPE) \
             + YYSIZEOF (YYLTYPE)) \
      + 2 * YYSTACK_GAP_MAXIMUM)

# define YYCOPY_NEEDED 1

/* Relocate STACK from its old location to the new one.  The
   local variables YYSIZE and YYSTACKSIZE give the old and new number of
   elements in the stack, and YYPTR gives the new location of the
   stack.  Advance YYPTR to a properly aligned location for the next
   stack.  */
# define YYSTACK_RELOCATE(Stack_alloc, Stack)                           \
    do                                                                  \
      {                                                                 \
        YYPTRDIFF_T yynewbytes;                                         \
        YYCOPY (&yyptr->Stack_alloc, Stack, yysize);                    \
        Stack = &yyptr->Stack_alloc;                                    \
        yynewbytes = yystacksize * YYSIZEOF (*Stack) + YYSTACK_GAP_MAXIMUM; \
        yyptr += yynewbytes / YYSIZEOF (*yyptr);                        \
      }                                                                 \
    while (0)

#endif

#if defined YYCOPY_NEEDED && YYCOPY_NEEDED
/* Copy COUNT objects from SRC to DST.  The source and destination do
   not overlap.  */
# ifndef YYCOPY
#  if defined __GNUC__ && 1 < __GNUC__
#   define YYCOPY(Dst, Src, Count) \
      __builtin_memcpy (Dst, Src, YY_CAST (YYSIZE_T, (Count)) * sizeof (*(Src)))
#  else
#   define YYCOPY(Dst, Src, Count)              \
      do                                        \
        {                                       \
          YYPTRDIFF_T yyi;                      \
          for (yyi = 0; yyi < (Count); yyi++)   \
            (Dst)[yyi] = (Src)[yyi];            \
        }                                       \
      while (0)
#  endif
# endif
#endif /* !YYCOPY_NEEDED */

/* YYFINAL -- State number of the termination state.  */
#define YYFINAL  58
/* YYLAST -- Last index in YYTABLE.  */
#define YYLAST   212

/* YYNTOKENS -- Number of terminals.  */
#define YYNTOKENS  73
/* YYNNTS -- Number of nonterminals.  */
#define YYNNTS  41
/* YYNRULES -- Number of rules.  */
#define YYNRULES  110
/* YYNSTATES -- Number of states.  */
#define YYNSTATES  220

/* YYMAXUTOK -- Last valid token kind.  */
#define YYMAXUTOK   318


/* YYTRANSLATE(TOKEN-NUM) -- Symbol number corresponding to TOKEN-NUM
   as returned by yylex, with out-of-bounds checking.  */
#define YYTRANSLATE(YYX)                                \
  (0 <= (YYX) && (YYX) <= YYMAXUTOK                     \
   ? YY_CAST (yysymbol_kind_t, yytranslate[YYX])        \
   : YYSYMBOL_YYUNDEF)

/* YYTRANSLATE[TOKEN-NUM] -- Symbol number corresponding to TOKEN-NUM
   as returned by yylex.  */
static const yytype_int8 yytranslate[] =
{
       0,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
      66,    67,    69,     2,    68,     2,    70,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,    64,
      71,    65,    72,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     1,     2,     3,     4,
       5,     6,     7,     8,     9,    10,    11,    12,    13,    14,
      15,    16,    17,    18,    19,    20,    21,    22,    23,    24,
      25,    26,    27,    28,    29,    30,    31,    32,    33,    34,
      35,    36,    37,    38,    39,    40,    41,    42,    43,    44,
      45,    46,    47,    48,    49,    50,    51,    52,    53,    54,
      55,    56,    57,    58,    59,    60,    61,    62,    63
};

#if YYDEBUG
/* YYRLINE[YYN] -- Source line where rule number YYN was defined.  */
static const yytype_int16 yyrline[] =
{
       0,    63,    63,    68,    73,    78,    86,    87,    88,    89,
      90,    91,    95,   102,   106,   110,   114,   121,   125,   132,
     136,   140,   147,   151,   155,   159,   163,   167,   174,   178,
     182,   186,   190,   197,   207,   218,   225,   234,   238,   245,
     249,   256,   263,   267,   271,   278,   282,   289,   293,   297,
     301,   308,   312,   319,   323,   328,   333,   338,   343,   351,
     355,   360,   364,   372,   376,   383,   384,   391,   395,   402,
     406,   413,   417,   424,   428,   432,   436,   440,   444,   451,
     455,   462,   466,   473,   480,   484,   488,   494,   500,   505,
     510,   515,   523,   534,   538,   542,   547,   554,   561,   562,
     563,   567,   571,   575,   579,   583,   587,   591,   592,   595,
     597
};
#endif

/** Accessing symbol of state STATE.  */
#define YY_ACCESSING_SYMBOL(State) YY_CAST (yysymbol_kind_t, yystos[State])

#if 1
/* The user-facing name of the symbol whose (internal) number is
   YYSYMBOL.  No bounds checking.  */
static const char *yysymbol_name (yysymbol_kind_t yysymbol) YY_ATTRIBUTE_UNUSED;

/* YYTNAME[SYMBOL-NUM] -- String name of the symbol SYMBOL-NUM.
   First, the terminals, then, starting at YYNTOKENS, nonterminals.  */
static const char *const yytname[] =
{
  "\"end of file\"", "error", "\"invalid token\"", "SHOW", "TABLES",
  "CREATE", "TABLE", "DROP", "DESC", "INSERT", "INTO", "VALUES", "DELETE",
  "FROM", "ASC", "ORDER", "BY", "WHERE", "UPDATE", "SET", "SELECT", "INT",
  "CHAR", "FLOAT", "INDEX", "AND", "JOIN", "EXIT", "HELP", "TXN_BEGIN",
  "TXN_COMMIT", "TXN_ABORT", "TXN_ROLLBACK", "ORDER_BY", "ENABLE_NESTLOOP",
  "ENABLE_SORTMERGE", "GROUP", "HAVING", "LIMIT", "AS", "COUNT", "MAX",
  "MIN", "SUM", "AVG", "EXPLAIN", "ANALYZE", "ON", "UNION", "TRANSACTION",
  "ISOLATION", "LEVEL", "SNAPSHOT", "SERIALIZABLE", "STATIC_CHECKPOINT",
  "LEQ", "NEQ", "GEQ", "T_EOF", "IDENTIFIER", "VALUE_STRING", "VALUE_INT",
  "VALUE_FLOAT", "VALUE_BOOL", "';'", "'='", "'('", "')'", "','", "'*'",
  "'.'", "'<'", "'>'", "$accept", "start", "stmt", "explainStmt",
  "txnStmt", "dbStmt", "setStmt", "ddl", "dml", "selectStmt", "unionBody",
  "fieldList", "colNameList", "field", "type", "valueList", "value",
  "condition", "agg_expr", "selItem", "selList", "optWhereClause",
  "whereClause", "col", "colList", "op", "expr", "setClauses", "setClause",
  "selector", "tableList", "opt_order_clause", "order_clause",
  "order_item", "opt_asc_desc", "opt_group_by", "opt_having", "opt_limit",
  "set_knob_type", "tbName", "colName", YY_NULLPTR
};

static const char *
yysymbol_name (yysymbol_kind_t yysymbol)
{
  return yytname[yysymbol];
}
#endif

#define YYPACT_NINF (-140)

#define yypact_value_is_default(Yyn) \
  ((Yyn) == YYPACT_NINF)

#define YYTABLE_NINF (-110)

#define yytable_value_is_error(Yyn) \
  0

/* YYPACT[STATE-NUM] -- Index in YYTABLE of the portion describing
   STATE-NUM.  */
static const yytype_int16 yypact[] =
{
      73,     4,    29,    25,   -21,    38,    55,   -21,     2,   -19,
    -140,  -140,  -140,  -140,  -140,  -140,    48,  -140,   116,    79,
    -140,  -140,  -140,  -140,  -140,  -140,  -140,  -140,   108,   -21,
     -21,  -140,   -21,   -21,  -140,  -140,   -21,   -21,   109,  -140,
    -140,    90,    80,    78,    81,    83,    85,    86,    84,  -140,
     107,  -140,    87,   114,   143,    88,  -140,    99,  -140,  -140,
     -21,    91,    93,  -140,    94,   150,   145,   105,   115,   102,
     -53,   110,   110,   110,   110,   105,     1,   105,   -20,   105,
    -140,  -140,   105,   105,   105,   101,     1,  -140,  -140,   -10,
    -140,   103,    57,  -140,   104,   106,   112,   117,   118,   119,
    -140,  -140,  -140,   152,   -12,   111,  -140,    47,  -140,    65,
      69,  -140,    71,    72,  -140,    41,   149,    41,   105,  -140,
      72,   125,  -140,  -140,  -140,  -140,  -140,  -140,  -140,   -19,
     128,    -1,   -21,   -21,   141,  -140,  -140,   105,  -140,   121,
    -140,  -140,  -140,   105,  -140,  -140,  -140,  -140,  -140,    74,
    -140,  -140,  -140,  -140,  -140,  -140,  -140,    64,     1,    64,
    -140,  -140,  -140,   169,   152,   152,   -27,    30,   124,   172,
     153,  -140,   130,  -140,  -140,    72,  -140,  -140,  -140,  -140,
    -140,   -21,  -140,  -140,   -21,   174,     1,   146,  -140,   110,
       1,   174,   127,  -140,   174,   176,  -140,   149,     1,  -140,
     129,   149,   157,  -140,  -140,   110,   149,   110,   138,  -140,
      76,   132,  -140,  -140,  -140,  -140,  -140,  -140,   110,  -140
};

/* YYDEFACT[STATE-NUM] -- Default reduction number in state STATE-NUM.
   Performed when YYTABLE does not specify something else to do.  Zero
   means the default is an error.  */
static const yytype_int8 yydefact[] =
{
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       4,     3,    13,    14,    15,    16,     0,     5,     0,     0,
      11,     9,     6,    10,     7,     8,    31,    17,     0,     0,
       0,    27,     0,     0,   109,    24,     0,     0,     0,   107,
     108,     0,     0,     0,     0,     0,     0,     0,   110,    84,
      61,    63,    85,    59,     0,     0,    70,     0,     1,     2,
       0,     0,     0,    23,     0,     0,    65,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
      12,    18,     0,     0,     0,     0,     0,    29,   110,    65,
      81,     0,     0,    19,     0,     0,     0,     0,     0,     0,
      62,    64,    60,     0,    65,    86,    69,     0,    37,     0,
       0,    39,     0,     0,    67,     0,    66,     0,     0,    30,
       0,     0,    21,    53,    54,    55,    56,    57,    58,     0,
       0,     0,     0,     0,   102,    87,    22,     0,    42,     0,
      44,    41,    25,     0,    26,    49,    47,    48,    50,     0,
      45,    77,    76,    78,    73,    74,    75,     0,     0,     0,
      82,    83,    20,     0,     0,     0,     0,    90,    88,     0,
     104,    38,     0,    40,    28,     0,    79,    80,    52,    68,
      51,     0,    35,    36,     0,    94,     0,     0,    89,     0,
       0,    94,     0,    46,    94,     0,    33,    91,     0,    71,
     101,   103,   106,    43,    32,     0,    92,     0,     0,    34,
     100,    93,    95,    72,   105,    99,    98,    97,     0,    96
};

/* YYPGOTO[NTERM-NUM].  */
static const yytype_int16 yypgoto[] =
{
    -140,  -140,  -140,  -140,  -140,  -140,  -140,  -140,   144,   -94,
    -140,  -140,   120,    66,  -140,  -140,  -103,    44,    -7,   131,
    -140,   -30,   -91,    -9,  -140,    89,    46,  -140,    92,    82,
    -140,  -139,  -140,    -6,  -140,  -140,  -140,  -140,  -140,    -3,
     -64
};

/* YYDEFGOTO[NTERM-NUM].  */
static const yytype_uint8 yydefgoto[] =
{
       0,    18,    19,    20,    21,    22,    23,    24,    25,    26,
     131,   107,   110,   108,   141,   149,   176,   114,   115,    51,
      52,    87,   116,   117,   200,   157,   178,    89,    90,    54,
     104,   196,   211,   212,   217,   170,   191,   209,    42,    55,
      56
};

/* YYTABLE[YYPACT[STATE-NUM]] -- What to do in state STATE-NUM.  If
   positive, shift that token.  If negative, reduce the rule whose
   number is the opposite.  If YYTABLE_NINF, syntax error.  */
static const yytype_int16 yytable[] =
{
      53,    35,    50,    91,    38,    86,    48,    86,    27,   130,
     150,   100,   184,   102,   132,   106,    94,   161,   109,   111,
     111,    43,    44,    45,    46,    47,    61,    62,    28,    63,
      64,    32,    34,    65,    66,    29,    39,    40,    34,    34,
      48,    43,    44,    45,    46,    47,   103,   165,    36,    33,
      49,    41,   202,    30,    91,   204,   133,    81,   118,   119,
      48,    95,    96,    97,    98,    99,   166,    53,    37,    50,
     182,   183,   193,   109,   134,   105,     1,   186,     2,   173,
       3,     4,     5,    31,   215,     6,   138,   139,   140,   187,
     216,     7,     8,     9,    57,   197,   151,   152,   153,   201,
      10,    11,    12,    13,    14,    15,   154,   206,     5,   121,
     122,     6,   155,   156,   136,   137,    58,     7,    16,     9,
      53,    60,    50,    48,   145,   146,   147,   148,    67,   167,
     168,    17,   145,   146,   147,   148,   142,   143,   144,   143,
      68,   174,   175,    59,    70,    69,    75,    71,   177,    72,
     177,    73,    74,    77,  -109,    76,    78,    82,    79,    83,
      84,    85,    86,   185,    88,    93,    92,   113,   120,    48,
     135,   123,   129,   124,   158,   162,   164,   169,   105,   125,
     199,   194,   181,   188,   126,   127,   128,   172,   189,   195,
     190,   192,   205,   198,   203,   208,   210,   207,   213,   214,
     218,    80,   179,   171,   112,   180,   159,   101,     0,   210,
     160,   163,   219
};

static const yytype_int16 yycheck[] =
{
       9,     4,     9,    67,     7,    17,    59,    17,     4,   103,
     113,    75,    39,    77,    26,    79,    69,   120,    82,    83,
      84,    40,    41,    42,    43,    44,    29,    30,    24,    32,
      33,     6,    59,    36,    37,     6,    34,    35,    59,    59,
      59,    40,    41,    42,    43,    44,    66,    48,    10,    24,
      69,    49,   191,    24,   118,   194,    68,    60,    68,    89,
      59,    70,    71,    72,    73,    74,    67,    76,    13,    76,
     164,   165,   175,   137,   104,    78,     3,    47,     5,   143,
       7,     8,     9,    54,     8,    12,    21,    22,    23,    59,
      14,    18,    19,    20,    46,   186,    55,    56,    57,   190,
      27,    28,    29,    30,    31,    32,    65,   198,     9,    52,
      53,    12,    71,    72,    67,    68,     0,    18,    45,    20,
     129,    13,   129,    59,    60,    61,    62,    63,    19,   132,
     133,    58,    60,    61,    62,    63,    67,    68,    67,    68,
      50,    67,    68,    64,    66,    65,    39,    66,   157,    66,
     159,    66,    66,    39,    70,    68,    13,    66,    70,    66,
      66,    11,    17,   166,    59,    63,    51,    66,    65,    59,
      59,    67,    20,    67,    25,    50,    48,    36,   181,    67,
     189,   184,    13,    59,    67,    67,    67,    66,    16,    15,
      37,    61,    16,    47,    67,    38,   205,    68,   207,    61,
      68,    57,   158,   137,    84,   159,   117,    76,    -1,   218,
     118,   129,   218
};

/* YYSTOS[STATE-NUM] -- The symbol kind of the accessing symbol of
   state STATE-NUM.  */
static const yytype_int8 yystos[] =
{
       0,     3,     5,     7,     8,     9,    12,    18,    19,    20,
      27,    28,    29,    30,    31,    32,    45,    58,    74,    75,
      76,    77,    78,    79,    80,    81,    82,     4,    24,     6,
      24,    54,     6,    24,    59,   112,    10,    13,   112,    34,
      35,    49,   111,    40,    41,    42,    43,    44,    59,    69,
      91,    92,    93,    96,   102,   112,   113,    46,     0,    64,
      13,   112,   112,   112,   112,   112,   112,    19,    50,    65,
      66,    66,    66,    66,    66,    39,    68,    39,    13,    70,
      81,   112,    66,    66,    66,    11,    17,    94,    59,   100,
     101,   113,    51,    63,    69,    96,    96,    96,    96,    96,
     113,    92,   113,    66,   103,   112,   113,    84,    86,   113,
      85,   113,    85,    66,    90,    91,    95,    96,    68,    94,
      65,    52,    53,    67,    67,    67,    67,    67,    67,    20,
      82,    83,    26,    68,    94,    59,    67,    68,    21,    22,
      23,    87,    67,    68,    67,    60,    61,    62,    63,    88,
      89,    55,    56,    57,    65,    71,    72,    98,    25,    98,
     101,    89,    50,   102,    48,    48,    67,   112,   112,    36,
     108,    86,    66,   113,    67,    68,    89,    96,    99,    90,
      99,    13,    82,    82,    39,   112,    47,    59,    59,    16,
      37,   109,    61,    89,   112,    15,   104,    95,    47,    96,
      97,    95,   104,    67,   104,    16,    95,    68,    38,   110,
      96,   105,   106,    96,    61,     8,    14,   107,    68,   106
};

/* YYR1[RULE-NUM] -- Symbol kind of the left-hand side of rule RULE-NUM.  */
static const yytype_int8 yyr1[] =
{
       0,    73,    74,    74,    74,    74,    75,    75,    75,    75,
      75,    75,    76,    77,    77,    77,    77,    78,    78,    79,
      79,    79,    80,    80,    80,    80,    80,    80,    81,    81,
      81,    81,    81,    81,    82,    83,    83,    84,    84,    85,
      85,    86,    87,    87,    87,    88,    88,    89,    89,    89,
      89,    90,    90,    91,    91,    91,    91,    91,    91,    92,
      92,    92,    92,    93,    93,    94,    94,    95,    95,    96,
      96,    97,    97,    98,    98,    98,    98,    98,    98,    99,
      99,   100,   100,   101,   102,   102,   103,   103,   103,   103,
     103,   103,   103,   104,   104,   105,   105,   106,   107,   107,
     107,   108,   108,   109,   109,   110,   110,   111,   111,   112,
     113
};

/* YYR2[RULE-NUM] -- Number of symbols on the right-hand side of rule RULE-NUM.  */
static const yytype_int8 yyr2[] =
{
       0,     2,     2,     1,     1,     1,     1,     1,     1,     1,
       1,     1,     3,     1,     1,     1,     1,     2,     4,     4,
       6,     5,     6,     3,     2,     6,     6,     2,     7,     4,
       5,     1,     9,     8,     9,     3,     3,     1,     3,     1,
       3,     2,     1,     4,     1,     1,     3,     1,     1,     1,
       1,     3,     3,     4,     4,     4,     4,     4,     4,     1,
       3,     1,     3,     1,     3,     0,     2,     1,     3,     3,
       1,     1,     3,     1,     1,     1,     1,     1,     1,     1,
       1,     1,     3,     3,     1,     1,     1,     2,     3,     4,
       3,     5,     6,     3,     0,     1,     3,     2,     1,     1,
       0,     3,     0,     2,     0,     2,     0,     1,     1,     1,
       1
};


enum { YYENOMEM = -2 };

#define yyerrok         (yyerrstatus = 0)
#define yyclearin       (yychar = YYEMPTY)

#define YYACCEPT        goto yyacceptlab
#define YYABORT         goto yyabortlab
#define YYERROR         goto yyerrorlab
#define YYNOMEM         goto yyexhaustedlab


#define YYRECOVERING()  (!!yyerrstatus)

#define YYBACKUP(Token, Value)                                    \
  do                                                              \
    if (yychar == YYEMPTY)                                        \
      {                                                           \
        yychar = (Token);                                         \
        yylval = (Value);                                         \
        YYPOPSTACK (yylen);                                       \
        yystate = *yyssp;                                         \
        goto yybackup;                                            \
      }                                                           \
    else                                                          \
      {                                                           \
        yyerror (&yylloc, YY_("syntax error: cannot back up")); \
        YYERROR;                                                  \
      }                                                           \
  while (0)

/* Backward compatibility with an undocumented macro.
   Use YYerror or YYUNDEF. */
#define YYERRCODE YYUNDEF

/* YYLLOC_DEFAULT -- Set CURRENT to span from RHS[1] to RHS[N].
   If N is 0, then set CURRENT to the empty location which ends
   the previous symbol: RHS[0] (always defined).  */

#ifndef YYLLOC_DEFAULT
# define YYLLOC_DEFAULT(Current, Rhs, N)                                \
    do                                                                  \
      if (N)                                                            \
        {                                                               \
          (Current).first_line   = YYRHSLOC (Rhs, 1).first_line;        \
          (Current).first_column = YYRHSLOC (Rhs, 1).first_column;      \
          (Current).last_line    = YYRHSLOC (Rhs, N).last_line;         \
          (Current).last_column  = YYRHSLOC (Rhs, N).last_column;       \
        }                                                               \
      else                                                              \
        {                                                               \
          (Current).first_line   = (Current).last_line   =              \
            YYRHSLOC (Rhs, 0).last_line;                                \
          (Current).first_column = (Current).last_column =              \
            YYRHSLOC (Rhs, 0).last_column;                              \
        }                                                               \
    while (0)
#endif

#define YYRHSLOC(Rhs, K) ((Rhs)[K])


/* Enable debugging if requested.  */
#if YYDEBUG

# ifndef YYFPRINTF
#  include <stdio.h> /* INFRINGES ON USER NAME SPACE */
#  define YYFPRINTF fprintf
# endif

# define YYDPRINTF(Args)                        \
do {                                            \
  if (yydebug)                                  \
    YYFPRINTF Args;                             \
} while (0)


/* YYLOCATION_PRINT -- Print the location on the stream.
   This macro was not mandated originally: define only if we know
   we won't break user code: when these are the locations we know.  */

# ifndef YYLOCATION_PRINT

#  if defined YY_LOCATION_PRINT

   /* Temporary convenience wrapper in case some people defined the
      undocumented and private YY_LOCATION_PRINT macros.  */
#   define YYLOCATION_PRINT(File, Loc)  YY_LOCATION_PRINT(File, *(Loc))

#  elif defined YYLTYPE_IS_TRIVIAL && YYLTYPE_IS_TRIVIAL

/* Print *YYLOCP on YYO.  Private, do not rely on its existence. */

YY_ATTRIBUTE_UNUSED
static int
yy_location_print_ (FILE *yyo, YYLTYPE const * const yylocp)
{
  int res = 0;
  int end_col = 0 != yylocp->last_column ? yylocp->last_column - 1 : 0;
  if (0 <= yylocp->first_line)
    {
      res += YYFPRINTF (yyo, "%d", yylocp->first_line);
      if (0 <= yylocp->first_column)
        res += YYFPRINTF (yyo, ".%d", yylocp->first_column);
    }
  if (0 <= yylocp->last_line)
    {
      if (yylocp->first_line < yylocp->last_line)
        {
          res += YYFPRINTF (yyo, "-%d", yylocp->last_line);
          if (0 <= end_col)
            res += YYFPRINTF (yyo, ".%d", end_col);
        }
      else if (0 <= end_col && yylocp->first_column < end_col)
        res += YYFPRINTF (yyo, "-%d", end_col);
    }
  return res;
}

#   define YYLOCATION_PRINT  yy_location_print_

    /* Temporary convenience wrapper in case some people defined the
       undocumented and private YY_LOCATION_PRINT macros.  */
#   define YY_LOCATION_PRINT(File, Loc)  YYLOCATION_PRINT(File, &(Loc))

#  else

#   define YYLOCATION_PRINT(File, Loc) ((void) 0)
    /* Temporary convenience wrapper in case some people defined the
       undocumented and private YY_LOCATION_PRINT macros.  */
#   define YY_LOCATION_PRINT  YYLOCATION_PRINT

#  endif
# endif /* !defined YYLOCATION_PRINT */


# define YY_SYMBOL_PRINT(Title, Kind, Value, Location)                    \
do {                                                                      \
  if (yydebug)                                                            \
    {                                                                     \
      YYFPRINTF (stderr, "%s ", Title);                                   \
      yy_symbol_print (stderr,                                            \
                  Kind, Value, Location); \
      YYFPRINTF (stderr, "\n");                                           \
    }                                                                     \
} while (0)


/*-----------------------------------.
| Print this symbol's value on YYO.  |
`-----------------------------------*/

static void
yy_symbol_value_print (FILE *yyo,
                       yysymbol_kind_t yykind, YYSTYPE const * const yyvaluep, YYLTYPE const * const yylocationp)
{
  FILE *yyoutput = yyo;
  YY_USE (yyoutput);
  YY_USE (yylocationp);
  if (!yyvaluep)
    return;
  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  YY_USE (yykind);
  YY_IGNORE_MAYBE_UNINITIALIZED_END
}


/*---------------------------.
| Print this symbol on YYO.  |
`---------------------------*/

static void
yy_symbol_print (FILE *yyo,
                 yysymbol_kind_t yykind, YYSTYPE const * const yyvaluep, YYLTYPE const * const yylocationp)
{
  YYFPRINTF (yyo, "%s %s (",
             yykind < YYNTOKENS ? "token" : "nterm", yysymbol_name (yykind));

  YYLOCATION_PRINT (yyo, yylocationp);
  YYFPRINTF (yyo, ": ");
  yy_symbol_value_print (yyo, yykind, yyvaluep, yylocationp);
  YYFPRINTF (yyo, ")");
}

/*------------------------------------------------------------------.
| yy_stack_print -- Print the state stack from its BOTTOM up to its |
| TOP (included).                                                   |
`------------------------------------------------------------------*/

static void
yy_stack_print (yy_state_t *yybottom, yy_state_t *yytop)
{
  YYFPRINTF (stderr, "Stack now");
  for (; yybottom <= yytop; yybottom++)
    {
      int yybot = *yybottom;
      YYFPRINTF (stderr, " %d", yybot);
    }
  YYFPRINTF (stderr, "\n");
}

# define YY_STACK_PRINT(Bottom, Top)                            \
do {                                                            \
  if (yydebug)                                                  \
    yy_stack_print ((Bottom), (Top));                           \
} while (0)


/*------------------------------------------------.
| Report that the YYRULE is going to be reduced.  |
`------------------------------------------------*/

static void
yy_reduce_print (yy_state_t *yyssp, YYSTYPE *yyvsp, YYLTYPE *yylsp,
                 int yyrule)
{
  int yylno = yyrline[yyrule];
  int yynrhs = yyr2[yyrule];
  int yyi;
  YYFPRINTF (stderr, "Reducing stack by rule %d (line %d):\n",
             yyrule - 1, yylno);
  /* The symbols being reduced.  */
  for (yyi = 0; yyi < yynrhs; yyi++)
    {
      YYFPRINTF (stderr, "   $%d = ", yyi + 1);
      yy_symbol_print (stderr,
                       YY_ACCESSING_SYMBOL (+yyssp[yyi + 1 - yynrhs]),
                       &yyvsp[(yyi + 1) - (yynrhs)],
                       &(yylsp[(yyi + 1) - (yynrhs)]));
      YYFPRINTF (stderr, "\n");
    }
}

# define YY_REDUCE_PRINT(Rule)          \
do {                                    \
  if (yydebug)                          \
    yy_reduce_print (yyssp, yyvsp, yylsp, Rule); \
} while (0)

/* Nonzero means print parse trace.  It is left uninitialized so that
   multiple parsers can coexist.  */
int yydebug;
#else /* !YYDEBUG */
# define YYDPRINTF(Args) ((void) 0)
# define YY_SYMBOL_PRINT(Title, Kind, Value, Location)
# define YY_STACK_PRINT(Bottom, Top)
# define YY_REDUCE_PRINT(Rule)
#endif /* !YYDEBUG */


/* YYINITDEPTH -- initial size of the parser's stacks.  */
#ifndef YYINITDEPTH
# define YYINITDEPTH 200
#endif

/* YYMAXDEPTH -- maximum size the stacks can grow to (effective only
   if the built-in stack extension method is used).

   Do not make this value too large; the results are undefined if
   YYSTACK_ALLOC_MAXIMUM < YYSTACK_BYTES (YYMAXDEPTH)
   evaluated with infinite-precision integer arithmetic.  */

#ifndef YYMAXDEPTH
# define YYMAXDEPTH 10000
#endif


/* Context of a parse error.  */
typedef struct
{
  yy_state_t *yyssp;
  yysymbol_kind_t yytoken;
  YYLTYPE *yylloc;
} yypcontext_t;

/* Put in YYARG at most YYARGN of the expected tokens given the
   current YYCTX, and return the number of tokens stored in YYARG.  If
   YYARG is null, return the number of expected tokens (guaranteed to
   be less than YYNTOKENS).  Return YYENOMEM on memory exhaustion.
   Return 0 if there are more than YYARGN expected tokens, yet fill
   YYARG up to YYARGN. */
static int
yypcontext_expected_tokens (const yypcontext_t *yyctx,
                            yysymbol_kind_t yyarg[], int yyargn)
{
  /* Actual size of YYARG. */
  int yycount = 0;
  int yyn = yypact[+*yyctx->yyssp];
  if (!yypact_value_is_default (yyn))
    {
      /* Start YYX at -YYN if negative to avoid negative indexes in
         YYCHECK.  In other words, skip the first -YYN actions for
         this state because they are default actions.  */
      int yyxbegin = yyn < 0 ? -yyn : 0;
      /* Stay within bounds of both yycheck and yytname.  */
      int yychecklim = YYLAST - yyn + 1;
      int yyxend = yychecklim < YYNTOKENS ? yychecklim : YYNTOKENS;
      int yyx;
      for (yyx = yyxbegin; yyx < yyxend; ++yyx)
        if (yycheck[yyx + yyn] == yyx && yyx != YYSYMBOL_YYerror
            && !yytable_value_is_error (yytable[yyx + yyn]))
          {
            if (!yyarg)
              ++yycount;
            else if (yycount == yyargn)
              return 0;
            else
              yyarg[yycount++] = YY_CAST (yysymbol_kind_t, yyx);
          }
    }
  if (yyarg && yycount == 0 && 0 < yyargn)
    yyarg[0] = YYSYMBOL_YYEMPTY;
  return yycount;
}




#ifndef yystrlen
# if defined __GLIBC__ && defined _STRING_H
#  define yystrlen(S) (YY_CAST (YYPTRDIFF_T, strlen (S)))
# else
/* Return the length of YYSTR.  */
static YYPTRDIFF_T
yystrlen (const char *yystr)
{
  YYPTRDIFF_T yylen;
  for (yylen = 0; yystr[yylen]; yylen++)
    continue;
  return yylen;
}
# endif
#endif

#ifndef yystpcpy
# if defined __GLIBC__ && defined _STRING_H && defined _GNU_SOURCE
#  define yystpcpy stpcpy
# else
/* Copy YYSRC to YYDEST, returning the address of the terminating '\0' in
   YYDEST.  */
static char *
yystpcpy (char *yydest, const char *yysrc)
{
  char *yyd = yydest;
  const char *yys = yysrc;

  while ((*yyd++ = *yys++) != '\0')
    continue;

  return yyd - 1;
}
# endif
#endif

#ifndef yytnamerr
/* Copy to YYRES the contents of YYSTR after stripping away unnecessary
   quotes and backslashes, so that it's suitable for yyerror.  The
   heuristic is that double-quoting is unnecessary unless the string
   contains an apostrophe, a comma, or backslash (other than
   backslash-backslash).  YYSTR is taken from yytname.  If YYRES is
   null, do not copy; instead, return the length of what the result
   would have been.  */
static YYPTRDIFF_T
yytnamerr (char *yyres, const char *yystr)
{
  if (*yystr == '"')
    {
      YYPTRDIFF_T yyn = 0;
      char const *yyp = yystr;
      for (;;)
        switch (*++yyp)
          {
          case '\'':
          case ',':
            goto do_not_strip_quotes;

          case '\\':
            if (*++yyp != '\\')
              goto do_not_strip_quotes;
            else
              goto append;

          append:
          default:
            if (yyres)
              yyres[yyn] = *yyp;
            yyn++;
            break;

          case '"':
            if (yyres)
              yyres[yyn] = '\0';
            return yyn;
          }
    do_not_strip_quotes: ;
    }

  if (yyres)
    return yystpcpy (yyres, yystr) - yyres;
  else
    return yystrlen (yystr);
}
#endif


static int
yy_syntax_error_arguments (const yypcontext_t *yyctx,
                           yysymbol_kind_t yyarg[], int yyargn)
{
  /* Actual size of YYARG. */
  int yycount = 0;
  /* There are many possibilities here to consider:
     - If this state is a consistent state with a default action, then
       the only way this function was invoked is if the default action
       is an error action.  In that case, don't check for expected
       tokens because there are none.
     - The only way there can be no lookahead present (in yychar) is if
       this state is a consistent state with a default action.  Thus,
       detecting the absence of a lookahead is sufficient to determine
       that there is no unexpected or expected token to report.  In that
       case, just report a simple "syntax error".
     - Don't assume there isn't a lookahead just because this state is a
       consistent state with a default action.  There might have been a
       previous inconsistent state, consistent state with a non-default
       action, or user semantic action that manipulated yychar.
     - Of course, the expected token list depends on states to have
       correct lookahead information, and it depends on the parser not
       to perform extra reductions after fetching a lookahead from the
       scanner and before detecting a syntax error.  Thus, state merging
       (from LALR or IELR) and default reductions corrupt the expected
       token list.  However, the list is correct for canonical LR with
       one exception: it will still contain any token that will not be
       accepted due to an error action in a later state.
  */
  if (yyctx->yytoken != YYSYMBOL_YYEMPTY)
    {
      int yyn;
      if (yyarg)
        yyarg[yycount] = yyctx->yytoken;
      ++yycount;
      yyn = yypcontext_expected_tokens (yyctx,
                                        yyarg ? yyarg + 1 : yyarg, yyargn - 1);
      if (yyn == YYENOMEM)
        return YYENOMEM;
      else
        yycount += yyn;
    }
  return yycount;
}

/* Copy into *YYMSG, which is of size *YYMSG_ALLOC, an error message
   about the unexpected token YYTOKEN for the state stack whose top is
   YYSSP.

   Return 0 if *YYMSG was successfully written.  Return -1 if *YYMSG is
   not large enough to hold the message.  In that case, also set
   *YYMSG_ALLOC to the required number of bytes.  Return YYENOMEM if the
   required number of bytes is too large to store.  */
static int
yysyntax_error (YYPTRDIFF_T *yymsg_alloc, char **yymsg,
                const yypcontext_t *yyctx)
{
  enum { YYARGS_MAX = 5 };
  /* Internationalized format string. */
  const char *yyformat = YY_NULLPTR;
  /* Arguments of yyformat: reported tokens (one for the "unexpected",
     one per "expected"). */
  yysymbol_kind_t yyarg[YYARGS_MAX];
  /* Cumulated lengths of YYARG.  */
  YYPTRDIFF_T yysize = 0;

  /* Actual size of YYARG. */
  int yycount = yy_syntax_error_arguments (yyctx, yyarg, YYARGS_MAX);
  if (yycount == YYENOMEM)
    return YYENOMEM;

  switch (yycount)
    {
#define YYCASE_(N, S)                       \
      case N:                               \
        yyformat = S;                       \
        break
    default: /* Avoid compiler warnings. */
      YYCASE_(0, YY_("syntax error"));
      YYCASE_(1, YY_("syntax error, unexpected %s"));
      YYCASE_(2, YY_("syntax error, unexpected %s, expecting %s"));
      YYCASE_(3, YY_("syntax error, unexpected %s, expecting %s or %s"));
      YYCASE_(4, YY_("syntax error, unexpected %s, expecting %s or %s or %s"));
      YYCASE_(5, YY_("syntax error, unexpected %s, expecting %s or %s or %s or %s"));
#undef YYCASE_
    }

  /* Compute error message size.  Don't count the "%s"s, but reserve
     room for the terminator.  */
  yysize = yystrlen (yyformat) - 2 * yycount + 1;
  {
    int yyi;
    for (yyi = 0; yyi < yycount; ++yyi)
      {
        YYPTRDIFF_T yysize1
          = yysize + yytnamerr (YY_NULLPTR, yytname[yyarg[yyi]]);
        if (yysize <= yysize1 && yysize1 <= YYSTACK_ALLOC_MAXIMUM)
          yysize = yysize1;
        else
          return YYENOMEM;
      }
  }

  if (*yymsg_alloc < yysize)
    {
      *yymsg_alloc = 2 * yysize;
      if (! (yysize <= *yymsg_alloc
             && *yymsg_alloc <= YYSTACK_ALLOC_MAXIMUM))
        *yymsg_alloc = YYSTACK_ALLOC_MAXIMUM;
      return -1;
    }

  /* Avoid sprintf, as that infringes on the user's name space.
     Don't have undefined behavior even if the translation
     produced a string with the wrong number of "%s"s.  */
  {
    char *yyp = *yymsg;
    int yyi = 0;
    while ((*yyp = *yyformat) != '\0')
      if (*yyp == '%' && yyformat[1] == 's' && yyi < yycount)
        {
          yyp += yytnamerr (yyp, yytname[yyarg[yyi++]]);
          yyformat += 2;
        }
      else
        {
          ++yyp;
          ++yyformat;
        }
  }
  return 0;
}


/*-----------------------------------------------.
| Release the memory associated to this symbol.  |
`-----------------------------------------------*/

static void
yydestruct (const char *yymsg,
            yysymbol_kind_t yykind, YYSTYPE *yyvaluep, YYLTYPE *yylocationp)
{
  YY_USE (yyvaluep);
  YY_USE (yylocationp);
  if (!yymsg)
    yymsg = "Deleting";
  YY_SYMBOL_PRINT (yymsg, yykind, yyvaluep, yylocationp);

  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  YY_USE (yykind);
  YY_IGNORE_MAYBE_UNINITIALIZED_END
}






/*----------.
| yyparse.  |
`----------*/

int
yyparse (void)
{
/* Lookahead token kind.  */
int yychar;


/* The semantic value of the lookahead symbol.  */
/* Default value used for initialization, for pacifying older GCCs
   or non-GCC compilers.  */
YY_INITIAL_VALUE (static YYSTYPE yyval_default;)
YYSTYPE yylval YY_INITIAL_VALUE (= yyval_default);

/* Location data for the lookahead symbol.  */
static YYLTYPE yyloc_default
# if defined YYLTYPE_IS_TRIVIAL && YYLTYPE_IS_TRIVIAL
  = { 1, 1, 1, 1 }
# endif
;
YYLTYPE yylloc = yyloc_default;

    /* Number of syntax errors so far.  */
    int yynerrs = 0;

    yy_state_fast_t yystate = 0;
    /* Number of tokens to shift before error messages enabled.  */
    int yyerrstatus = 0;

    /* Refer to the stacks through separate pointers, to allow yyoverflow
       to reallocate them elsewhere.  */

    /* Their size.  */
    YYPTRDIFF_T yystacksize = YYINITDEPTH;

    /* The state stack: array, bottom, top.  */
    yy_state_t yyssa[YYINITDEPTH];
    yy_state_t *yyss = yyssa;
    yy_state_t *yyssp = yyss;

    /* The semantic value stack: array, bottom, top.  */
    YYSTYPE yyvsa[YYINITDEPTH];
    YYSTYPE *yyvs = yyvsa;
    YYSTYPE *yyvsp = yyvs;

    /* The location stack: array, bottom, top.  */
    YYLTYPE yylsa[YYINITDEPTH];
    YYLTYPE *yyls = yylsa;
    YYLTYPE *yylsp = yyls;

  int yyn;
  /* The return value of yyparse.  */
  int yyresult;
  /* Lookahead symbol kind.  */
  yysymbol_kind_t yytoken = YYSYMBOL_YYEMPTY;
  /* The variables used to return semantic value and location from the
     action routines.  */
  YYSTYPE yyval;
  YYLTYPE yyloc;

  /* The locations where the error started and ended.  */
  YYLTYPE yyerror_range[3];

  /* Buffer for error messages, and its allocated size.  */
  char yymsgbuf[128];
  char *yymsg = yymsgbuf;
  YYPTRDIFF_T yymsg_alloc = sizeof yymsgbuf;

#define YYPOPSTACK(N)   (yyvsp -= (N), yyssp -= (N), yylsp -= (N))

  /* The number of symbols on the RHS of the reduced rule.
     Keep to zero when no symbol should be popped.  */
  int yylen = 0;

  YYDPRINTF ((stderr, "Starting parse\n"));

  yychar = YYEMPTY; /* Cause a token to be read.  */

  yylsp[0] = yylloc;
  goto yysetstate;


/*------------------------------------------------------------.
| yynewstate -- push a new state, which is found in yystate.  |
`------------------------------------------------------------*/
yynewstate:
  /* In all cases, when you get here, the value and location stacks
     have just been pushed.  So pushing a state here evens the stacks.  */
  yyssp++;


/*--------------------------------------------------------------------.
| yysetstate -- set current state (the top of the stack) to yystate.  |
`--------------------------------------------------------------------*/
yysetstate:
  YYDPRINTF ((stderr, "Entering state %d\n", yystate));
  YY_ASSERT (0 <= yystate && yystate < YYNSTATES);
  YY_IGNORE_USELESS_CAST_BEGIN
  *yyssp = YY_CAST (yy_state_t, yystate);
  YY_IGNORE_USELESS_CAST_END
  YY_STACK_PRINT (yyss, yyssp);

  if (yyss + yystacksize - 1 <= yyssp)
#if !defined yyoverflow && !defined YYSTACK_RELOCATE
    YYNOMEM;
#else
    {
      /* Get the current used size of the three stacks, in elements.  */
      YYPTRDIFF_T yysize = yyssp - yyss + 1;

# if defined yyoverflow
      {
        /* Give user a chance to reallocate the stack.  Use copies of
           these so that the &'s don't force the real ones into
           memory.  */
        yy_state_t *yyss1 = yyss;
        YYSTYPE *yyvs1 = yyvs;
        YYLTYPE *yyls1 = yyls;

        /* Each stack pointer address is followed by the size of the
           data in use in that stack, in bytes.  This used to be a
           conditional around just the two extra args, but that might
           be undefined if yyoverflow is a macro.  */
        yyoverflow (YY_("memory exhausted"),
                    &yyss1, yysize * YYSIZEOF (*yyssp),
                    &yyvs1, yysize * YYSIZEOF (*yyvsp),
                    &yyls1, yysize * YYSIZEOF (*yylsp),
                    &yystacksize);
        yyss = yyss1;
        yyvs = yyvs1;
        yyls = yyls1;
      }
# else /* defined YYSTACK_RELOCATE */
      /* Extend the stack our own way.  */
      if (YYMAXDEPTH <= yystacksize)
        YYNOMEM;
      yystacksize *= 2;
      if (YYMAXDEPTH < yystacksize)
        yystacksize = YYMAXDEPTH;

      {
        yy_state_t *yyss1 = yyss;
        union yyalloc *yyptr =
          YY_CAST (union yyalloc *,
                   YYSTACK_ALLOC (YY_CAST (YYSIZE_T, YYSTACK_BYTES (yystacksize))));
        if (! yyptr)
          YYNOMEM;
        YYSTACK_RELOCATE (yyss_alloc, yyss);
        YYSTACK_RELOCATE (yyvs_alloc, yyvs);
        YYSTACK_RELOCATE (yyls_alloc, yyls);
#  undef YYSTACK_RELOCATE
        if (yyss1 != yyssa)
          YYSTACK_FREE (yyss1);
      }
# endif

      yyssp = yyss + yysize - 1;
      yyvsp = yyvs + yysize - 1;
      yylsp = yyls + yysize - 1;

      YY_IGNORE_USELESS_CAST_BEGIN
      YYDPRINTF ((stderr, "Stack size increased to %ld\n",
                  YY_CAST (long, yystacksize)));
      YY_IGNORE_USELESS_CAST_END

      if (yyss + yystacksize - 1 <= yyssp)
        YYABORT;
    }
#endif /* !defined yyoverflow && !defined YYSTACK_RELOCATE */


  if (yystate == YYFINAL)
    YYACCEPT;

  goto yybackup;


/*-----------.
| yybackup.  |
`-----------*/
yybackup:
  /* Do appropriate processing given the current state.  Read a
     lookahead token if we need one and don't already have one.  */

  /* First try to decide what to do without reference to lookahead token.  */
  yyn = yypact[yystate];
  if (yypact_value_is_default (yyn))
    goto yydefault;

  /* Not known => get a lookahead token if don't already have one.  */

  /* YYCHAR is either empty, or end-of-input, or a valid lookahead.  */
  if (yychar == YYEMPTY)
    {
      YYDPRINTF ((stderr, "Reading a token\n"));
      yychar = yylex (&yylval, &yylloc);
    }

  if (yychar <= YYEOF)
    {
      yychar = YYEOF;
      yytoken = YYSYMBOL_YYEOF;
      YYDPRINTF ((stderr, "Now at end of input.\n"));
    }
  else if (yychar == YYerror)
    {
      /* The scanner already issued an error message, process directly
         to error recovery.  But do not keep the error token as
         lookahead, it is too special and may lead us to an endless
         loop in error recovery. */
      yychar = YYUNDEF;
      yytoken = YYSYMBOL_YYerror;
      yyerror_range[1] = yylloc;
      goto yyerrlab1;
    }
  else
    {
      yytoken = YYTRANSLATE (yychar);
      YY_SYMBOL_PRINT ("Next token is", yytoken, &yylval, &yylloc);
    }

  /* If the proper action on seeing token YYTOKEN is to reduce or to
     detect an error, take that action.  */
  yyn += yytoken;
  if (yyn < 0 || YYLAST < yyn || yycheck[yyn] != yytoken)
    goto yydefault;
  yyn = yytable[yyn];
  if (yyn <= 0)
    {
      if (yytable_value_is_error (yyn))
        goto yyerrlab;
      yyn = -yyn;
      goto yyreduce;
    }

  /* Count tokens shifted since error; after three, turn off error
     status.  */
  if (yyerrstatus)
    yyerrstatus--;

  /* Shift the lookahead token.  */
  YY_SYMBOL_PRINT ("Shifting", yytoken, &yylval, &yylloc);
  yystate = yyn;
  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  *++yyvsp = yylval;
  YY_IGNORE_MAYBE_UNINITIALIZED_END
  *++yylsp = yylloc;

  /* Discard the shifted token.  */
  yychar = YYEMPTY;
  goto yynewstate;


/*-----------------------------------------------------------.
| yydefault -- do the default action for the current state.  |
`-----------------------------------------------------------*/
yydefault:
  yyn = yydefact[yystate];
  if (yyn == 0)
    goto yyerrlab;
  goto yyreduce;


/*-----------------------------.
| yyreduce -- do a reduction.  |
`-----------------------------*/
yyreduce:
  /* yyn is the number of a rule to reduce with.  */
  yylen = yyr2[yyn];

  /* If YYLEN is nonzero, implement the default value of the action:
     '$$ = $1'.

     Otherwise, the following line sets YYVAL to garbage.
     This behavior is undocumented and Bison
     users should not rely upon it.  Assigning to YYVAL
     unconditionally makes the parser a bit smaller, and it avoids a
     GCC warning that YYVAL may be used uninitialized.  */
  yyval = yyvsp[1-yylen];

  /* Default location. */
  YYLLOC_DEFAULT (yyloc, (yylsp - yylen), yylen);
  yyerror_range[1] = yyloc;
  YY_REDUCE_PRINT (yyn);
  switch (yyn)
    {
  case 2: /* start: stmt ';'  */
#line 64 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        parse_tree = (yyvsp[-1].sv_node);
        YYACCEPT;
    }
#line 1738 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 3: /* start: HELP  */
#line 69 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        parse_tree = std::make_shared<Help>();
        YYACCEPT;
    }
#line 1747 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 4: /* start: EXIT  */
#line 74 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        parse_tree = nullptr;
        YYACCEPT;
    }
#line 1756 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 5: /* start: T_EOF  */
#line 79 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        parse_tree = nullptr;
        YYACCEPT;
    }
#line 1765 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 12: /* explainStmt: EXPLAIN ANALYZE dml  */
#line 96 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<ExplainStmt>((yyvsp[0].sv_node));
    }
#line 1773 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 13: /* txnStmt: TXN_BEGIN  */
#line 103 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<TxnBegin>();
    }
#line 1781 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 14: /* txnStmt: TXN_COMMIT  */
#line 107 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<TxnCommit>();
    }
#line 1789 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 15: /* txnStmt: TXN_ABORT  */
#line 111 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<TxnAbort>();
    }
#line 1797 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 16: /* txnStmt: TXN_ROLLBACK  */
#line 115 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<TxnRollback>();
    }
#line 1805 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 17: /* dbStmt: SHOW TABLES  */
#line 122 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<ShowTables>();
    }
#line 1813 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 18: /* dbStmt: SHOW INDEX FROM tbName  */
#line 126 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<ShowIndex>((yyvsp[0].sv_str));
    }
#line 1821 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 19: /* setStmt: SET set_knob_type '=' VALUE_BOOL  */
#line 133 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<SetStmt>((yyvsp[-2].sv_setKnobType), (yyvsp[0].sv_bool));
    }
#line 1829 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 20: /* setStmt: SET TRANSACTION ISOLATION LEVEL SNAPSHOT ISOLATION  */
#line 137 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<SetIsolationStmt>(false);
    }
#line 1837 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 21: /* setStmt: SET TRANSACTION ISOLATION LEVEL SERIALIZABLE  */
#line 141 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<SetIsolationStmt>(true);
    }
#line 1845 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 22: /* ddl: CREATE TABLE tbName '(' fieldList ')'  */
#line 148 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<CreateTable>((yyvsp[-3].sv_str), (yyvsp[-1].sv_fields));
    }
#line 1853 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 23: /* ddl: DROP TABLE tbName  */
#line 152 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<DropTable>((yyvsp[0].sv_str));
    }
#line 1861 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 24: /* ddl: DESC tbName  */
#line 156 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<DescTable>((yyvsp[0].sv_str));
    }
#line 1869 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 25: /* ddl: CREATE INDEX tbName '(' colNameList ')'  */
#line 160 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<CreateIndex>((yyvsp[-3].sv_str), (yyvsp[-1].sv_strs));
    }
#line 1877 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 26: /* ddl: DROP INDEX tbName '(' colNameList ')'  */
#line 164 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<DropIndex>((yyvsp[-3].sv_str), (yyvsp[-1].sv_strs));
    }
#line 1885 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 27: /* ddl: CREATE STATIC_CHECKPOINT  */
#line 168 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<CreateStaticCheckpoint>();
    }
#line 1893 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 28: /* dml: INSERT INTO tbName VALUES '(' valueList ')'  */
#line 175 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<InsertStmt>((yyvsp[-4].sv_str), (yyvsp[-1].sv_vals));
    }
#line 1901 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 29: /* dml: DELETE FROM tbName optWhereClause  */
#line 179 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<DeleteStmt>((yyvsp[-1].sv_str), (yyvsp[0].sv_conds));
    }
#line 1909 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 30: /* dml: UPDATE tbName SET setClauses optWhereClause  */
#line 183 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_node) = std::make_shared<UpdateStmt>((yyvsp[-3].sv_str), (yyvsp[-1].sv_set_clauses), (yyvsp[0].sv_conds));
    }
#line 1917 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 31: /* dml: selectStmt  */
#line 187 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_node) = (yyvsp[0].sv_node);
    }
#line 1925 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 32: /* dml: SELECT selector FROM '(' unionBody ')' AS tbName opt_order_clause  */
#line 191 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        auto union_stmt = std::dynamic_pointer_cast<UnionStmt>((yyvsp[-4].sv_node));
        union_stmt->alias = (yyvsp[-1].sv_str);
        union_stmt->order = (yyvsp[0].sv_orderby_list);
        (yyval.sv_node) = union_stmt;
    }
#line 1936 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 33: /* dml: SELECT selector FROM '(' unionBody ')' tbName opt_order_clause  */
#line 198 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        auto union_stmt = std::dynamic_pointer_cast<UnionStmt>((yyvsp[-3].sv_node));
        union_stmt->alias = (yyvsp[-1].sv_str);
        union_stmt->order = (yyvsp[0].sv_orderby_list);
        (yyval.sv_node) = union_stmt;
    }
#line 1947 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 34: /* selectStmt: SELECT selector FROM tableList optWhereClause opt_group_by opt_having opt_order_clause opt_limit  */
#line 208 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        auto select_stmt = std::make_shared<SelectStmt>((yyvsp[-7].sv_cols), (yyvsp[-5].sv_from), (yyvsp[-4].sv_conds), (yyvsp[-1].sv_orderby_list));
        select_stmt->group_bys = (yyvsp[-3].sv_cols);
        select_stmt->havings = (yyvsp[-2].sv_conds);
        select_stmt->limit = (yyvsp[0].sv_int);
        (yyval.sv_node) = select_stmt;
    }
#line 1959 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 35: /* unionBody: selectStmt UNION selectStmt  */
#line 219 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        auto union_stmt = std::make_shared<UnionStmt>();
        union_stmt->selects.push_back(std::dynamic_pointer_cast<SelectStmt>((yyvsp[-2].sv_node)));
        union_stmt->selects.push_back(std::dynamic_pointer_cast<SelectStmt>((yyvsp[0].sv_node)));
        (yyval.sv_node) = union_stmt;
    }
#line 1970 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 36: /* unionBody: unionBody UNION selectStmt  */
#line 226 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        auto union_stmt = std::dynamic_pointer_cast<UnionStmt>((yyvsp[-2].sv_node));
        union_stmt->selects.push_back(std::dynamic_pointer_cast<SelectStmt>((yyvsp[0].sv_node)));
        (yyval.sv_node) = union_stmt;
    }
#line 1980 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 37: /* fieldList: field  */
#line 235 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_fields) = std::vector<std::shared_ptr<Field>>{(yyvsp[0].sv_field)};
    }
#line 1988 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 38: /* fieldList: fieldList ',' field  */
#line 239 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_fields).push_back((yyvsp[0].sv_field));
    }
#line 1996 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 39: /* colNameList: colName  */
#line 246 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_strs) = std::vector<std::string>{(yyvsp[0].sv_str)};
    }
#line 2004 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 40: /* colNameList: colNameList ',' colName  */
#line 250 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_strs).push_back((yyvsp[0].sv_str));
    }
#line 2012 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 41: /* field: colName type  */
#line 257 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_field) = std::make_shared<ColDef>((yyvsp[-1].sv_str), (yyvsp[0].sv_type_len));
    }
#line 2020 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 42: /* type: INT  */
#line 264 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_type_len) = std::make_shared<TypeLen>(SV_TYPE_INT, sizeof(int));
    }
#line 2028 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 43: /* type: CHAR '(' VALUE_INT ')'  */
#line 268 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_type_len) = std::make_shared<TypeLen>(SV_TYPE_STRING, (yyvsp[-1].sv_int));
    }
#line 2036 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 44: /* type: FLOAT  */
#line 272 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_type_len) = std::make_shared<TypeLen>(SV_TYPE_FLOAT, sizeof(float));
    }
#line 2044 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 45: /* valueList: value  */
#line 279 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_vals) = std::vector<std::shared_ptr<Value>>{(yyvsp[0].sv_val)};
    }
#line 2052 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 46: /* valueList: valueList ',' value  */
#line 283 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_vals).push_back((yyvsp[0].sv_val));
    }
#line 2060 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 47: /* value: VALUE_INT  */
#line 290 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_val) = std::make_shared<IntLit>((yyvsp[0].sv_int));
    }
#line 2068 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 48: /* value: VALUE_FLOAT  */
#line 294 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_val) = std::make_shared<FloatLit>((yyvsp[0].sv_float));
    }
#line 2076 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 49: /* value: VALUE_STRING  */
#line 298 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_val) = std::make_shared<StringLit>((yyvsp[0].sv_str));
    }
#line 2084 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 50: /* value: VALUE_BOOL  */
#line 302 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_val) = std::make_shared<BoolLit>((yyvsp[0].sv_bool));
    }
#line 2092 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 51: /* condition: col op expr  */
#line 309 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_cond) = std::make_shared<BinaryExpr>((yyvsp[-2].sv_col), (yyvsp[-1].sv_comp_op), (yyvsp[0].sv_expr));
    }
#line 2100 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 52: /* condition: agg_expr op expr  */
#line 313 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_cond) = std::make_shared<BinaryExpr>((yyvsp[-2].sv_col), (yyvsp[-1].sv_comp_op), (yyvsp[0].sv_expr));
    }
#line 2108 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 53: /* agg_expr: COUNT '(' '*' ')'  */
#line 320 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_col) = std::make_shared<Col>("", "", AGG_COUNT);
    }
#line 2116 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 54: /* agg_expr: COUNT '(' col ')'  */
#line 324 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_col) = (yyvsp[-1].sv_col);
        (yyval.sv_col)->agg_type = AGG_COUNT;
    }
#line 2125 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 55: /* agg_expr: MAX '(' col ')'  */
#line 329 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_col) = (yyvsp[-1].sv_col);
        (yyval.sv_col)->agg_type = AGG_MAX;
    }
#line 2134 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 56: /* agg_expr: MIN '(' col ')'  */
#line 334 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_col) = (yyvsp[-1].sv_col);
        (yyval.sv_col)->agg_type = AGG_MIN;
    }
#line 2143 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 57: /* agg_expr: SUM '(' col ')'  */
#line 339 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_col) = (yyvsp[-1].sv_col);
        (yyval.sv_col)->agg_type = AGG_SUM;
    }
#line 2152 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 58: /* agg_expr: AVG '(' col ')'  */
#line 344 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_col) = (yyvsp[-1].sv_col);
        (yyval.sv_col)->agg_type = AGG_AVG;
    }
#line 2161 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 59: /* selItem: col  */
#line 352 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_col) = (yyvsp[0].sv_col);
    }
#line 2169 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 60: /* selItem: col AS colName  */
#line 356 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_col) = (yyvsp[-2].sv_col);
        (yyval.sv_col)->alias = (yyvsp[0].sv_str);
    }
#line 2178 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 61: /* selItem: agg_expr  */
#line 361 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_col) = (yyvsp[0].sv_col);
    }
#line 2186 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 62: /* selItem: agg_expr AS colName  */
#line 365 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_col) = (yyvsp[-2].sv_col);
        (yyval.sv_col)->alias = (yyvsp[0].sv_str);
    }
#line 2195 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 63: /* selList: selItem  */
#line 373 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_cols) = std::vector<std::shared_ptr<Col>>{(yyvsp[0].sv_col)};
    }
#line 2203 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 64: /* selList: selList ',' selItem  */
#line 377 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_cols).push_back((yyvsp[0].sv_col));
    }
#line 2211 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 65: /* optWhereClause: %empty  */
#line 383 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
                      { /* ignore*/ }
#line 2217 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 66: /* optWhereClause: WHERE whereClause  */
#line 385 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_conds) = (yyvsp[0].sv_conds);
    }
#line 2225 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 67: /* whereClause: condition  */
#line 392 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_conds) = std::vector<std::shared_ptr<BinaryExpr>>{(yyvsp[0].sv_cond)};
    }
#line 2233 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 68: /* whereClause: whereClause AND condition  */
#line 396 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_conds).push_back((yyvsp[0].sv_cond));
    }
#line 2241 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 69: /* col: tbName '.' colName  */
#line 403 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_col) = std::make_shared<Col>((yyvsp[-2].sv_str), (yyvsp[0].sv_str));
    }
#line 2249 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 70: /* col: colName  */
#line 407 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_col) = std::make_shared<Col>("", (yyvsp[0].sv_str));
    }
#line 2257 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 71: /* colList: col  */
#line 414 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_cols) = std::vector<std::shared_ptr<Col>>{(yyvsp[0].sv_col)};
    }
#line 2265 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 72: /* colList: colList ',' col  */
#line 418 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_cols).push_back((yyvsp[0].sv_col));
    }
#line 2273 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 73: /* op: '='  */
#line 425 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_comp_op) = SV_OP_EQ;
    }
#line 2281 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 74: /* op: '<'  */
#line 429 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_comp_op) = SV_OP_LT;
    }
#line 2289 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 75: /* op: '>'  */
#line 433 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_comp_op) = SV_OP_GT;
    }
#line 2297 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 76: /* op: NEQ  */
#line 437 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_comp_op) = SV_OP_NE;
    }
#line 2305 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 77: /* op: LEQ  */
#line 441 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_comp_op) = SV_OP_LE;
    }
#line 2313 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 78: /* op: GEQ  */
#line 445 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_comp_op) = SV_OP_GE;
    }
#line 2321 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 79: /* expr: value  */
#line 452 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_expr) = std::static_pointer_cast<Expr>((yyvsp[0].sv_val));
    }
#line 2329 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 80: /* expr: col  */
#line 456 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_expr) = std::static_pointer_cast<Expr>((yyvsp[0].sv_col));
    }
#line 2337 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 81: /* setClauses: setClause  */
#line 463 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_set_clauses) = std::vector<std::shared_ptr<SetClause>>{(yyvsp[0].sv_set_clause)};
    }
#line 2345 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 82: /* setClauses: setClauses ',' setClause  */
#line 467 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_set_clauses).push_back((yyvsp[0].sv_set_clause));
    }
#line 2353 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 83: /* setClause: colName '=' value  */
#line 474 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_set_clause) = std::make_shared<SetClause>((yyvsp[-2].sv_str), (yyvsp[0].sv_val));
    }
#line 2361 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 84: /* selector: '*'  */
#line 481 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_cols) = {};
    }
#line 2369 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 86: /* tableList: tbName  */
#line 489 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_from) = std::make_shared<FromClause>();
        (yyval.sv_from)->tabs.push_back((yyvsp[0].sv_str));
        (yyval.sv_from)->aliases.push_back("");
    }
#line 2379 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 87: /* tableList: tbName IDENTIFIER  */
#line 495 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_from) = std::make_shared<FromClause>();
        (yyval.sv_from)->tabs.push_back((yyvsp[-1].sv_str));
        (yyval.sv_from)->aliases.push_back((yyvsp[0].sv_str));
    }
#line 2389 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 88: /* tableList: tableList ',' tbName  */
#line 501 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_from)->tabs.push_back((yyvsp[0].sv_str));
        (yyval.sv_from)->aliases.push_back("");
    }
#line 2398 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 89: /* tableList: tableList ',' tbName IDENTIFIER  */
#line 506 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_from)->tabs.push_back((yyvsp[-1].sv_str));
        (yyval.sv_from)->aliases.push_back((yyvsp[0].sv_str));
    }
#line 2407 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 90: /* tableList: tableList JOIN tbName  */
#line 511 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_from)->tabs.push_back((yyvsp[0].sv_str));
        (yyval.sv_from)->aliases.push_back("");
    }
#line 2416 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 91: /* tableList: tableList JOIN tbName ON whereClause  */
#line 516 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_from)->tabs.push_back((yyvsp[-2].sv_str));
        (yyval.sv_from)->aliases.push_back("");
        for (auto &cond : (yyvsp[0].sv_conds)) {
            (yyval.sv_from)->on_conds.push_back(cond);
        }
    }
#line 2428 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 92: /* tableList: tableList JOIN tbName IDENTIFIER ON whereClause  */
#line 524 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_from)->tabs.push_back((yyvsp[-3].sv_str));
        (yyval.sv_from)->aliases.push_back((yyvsp[-2].sv_str));
        for (auto &cond : (yyvsp[0].sv_conds)) {
            (yyval.sv_from)->on_conds.push_back(cond);
        }
    }
#line 2440 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 93: /* opt_order_clause: ORDER BY order_clause  */
#line 535 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_orderby_list) = (yyvsp[0].sv_orderby_list);
    }
#line 2448 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 94: /* opt_order_clause: %empty  */
#line 538 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
                      { (yyval.sv_orderby_list) = std::make_shared<OrderByList>(); }
#line 2454 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 95: /* order_clause: order_item  */
#line 543 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_orderby_list) = std::make_shared<OrderByList>();
        (yyval.sv_orderby_list)->items.push_back((yyvsp[0].sv_orderby));
    }
#line 2463 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 96: /* order_clause: order_clause ',' order_item  */
#line 548 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_orderby_list)->items.push_back((yyvsp[0].sv_orderby));
    }
#line 2471 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 97: /* order_item: col opt_asc_desc  */
#line 555 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_orderby) = std::make_shared<OrderBy>((yyvsp[-1].sv_col), (yyvsp[0].sv_orderby_dir));
    }
#line 2479 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 98: /* opt_asc_desc: ASC  */
#line 561 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
                 { (yyval.sv_orderby_dir) = OrderBy_ASC;     }
#line 2485 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 99: /* opt_asc_desc: DESC  */
#line 562 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
                 { (yyval.sv_orderby_dir) = OrderBy_DESC;    }
#line 2491 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 100: /* opt_asc_desc: %empty  */
#line 563 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
            { (yyval.sv_orderby_dir) = OrderBy_DEFAULT; }
#line 2497 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 101: /* opt_group_by: GROUP BY colList  */
#line 568 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_cols) = (yyvsp[0].sv_cols);
    }
#line 2505 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 102: /* opt_group_by: %empty  */
#line 571 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
                      { (yyval.sv_cols) = {}; }
#line 2511 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 103: /* opt_having: HAVING whereClause  */
#line 576 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_conds) = (yyvsp[0].sv_conds);
    }
#line 2519 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 104: /* opt_having: %empty  */
#line 579 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
                      { (yyval.sv_conds) = {}; }
#line 2525 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 105: /* opt_limit: LIMIT VALUE_INT  */
#line 584 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
    {
        (yyval.sv_int) = (yyvsp[0].sv_int);
    }
#line 2533 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 106: /* opt_limit: %empty  */
#line 587 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
                      { (yyval.sv_int) = -1; }
#line 2539 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 107: /* set_knob_type: ENABLE_NESTLOOP  */
#line 591 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
                    { (yyval.sv_setKnobType) = EnableNestLoop; }
#line 2545 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;

  case 108: /* set_knob_type: ENABLE_SORTMERGE  */
#line 592 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"
                         { (yyval.sv_setKnobType) = EnableSortMerge; }
#line 2551 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"
    break;


#line 2555 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.tab.cpp"

      default: break;
    }
  /* User semantic actions sometimes alter yychar, and that requires
     that yytoken be updated with the new translation.  We take the
     approach of translating immediately before every use of yytoken.
     One alternative is translating here after every semantic action,
     but that translation would be missed if the semantic action invokes
     YYABORT, YYACCEPT, or YYERROR immediately after altering yychar or
     if it invokes YYBACKUP.  In the case of YYABORT or YYACCEPT, an
     incorrect destructor might then be invoked immediately.  In the
     case of YYERROR or YYBACKUP, subsequent parser actions might lead
     to an incorrect destructor call or verbose syntax error message
     before the lookahead is translated.  */
  YY_SYMBOL_PRINT ("-> $$ =", YY_CAST (yysymbol_kind_t, yyr1[yyn]), &yyval, &yyloc);

  YYPOPSTACK (yylen);
  yylen = 0;

  *++yyvsp = yyval;
  *++yylsp = yyloc;

  /* Now 'shift' the result of the reduction.  Determine what state
     that goes to, based on the state we popped back to and the rule
     number reduced by.  */
  {
    const int yylhs = yyr1[yyn] - YYNTOKENS;
    const int yyi = yypgoto[yylhs] + *yyssp;
    yystate = (0 <= yyi && yyi <= YYLAST && yycheck[yyi] == *yyssp
               ? yytable[yyi]
               : yydefgoto[yylhs]);
  }

  goto yynewstate;


/*--------------------------------------.
| yyerrlab -- here on detecting error.  |
`--------------------------------------*/
yyerrlab:
  /* Make sure we have latest lookahead translation.  See comments at
     user semantic actions for why this is necessary.  */
  yytoken = yychar == YYEMPTY ? YYSYMBOL_YYEMPTY : YYTRANSLATE (yychar);
  /* If not already recovering from an error, report this error.  */
  if (!yyerrstatus)
    {
      ++yynerrs;
      {
        yypcontext_t yyctx
          = {yyssp, yytoken, &yylloc};
        char const *yymsgp = YY_("syntax error");
        int yysyntax_error_status;
        yysyntax_error_status = yysyntax_error (&yymsg_alloc, &yymsg, &yyctx);
        if (yysyntax_error_status == 0)
          yymsgp = yymsg;
        else if (yysyntax_error_status == -1)
          {
            if (yymsg != yymsgbuf)
              YYSTACK_FREE (yymsg);
            yymsg = YY_CAST (char *,
                             YYSTACK_ALLOC (YY_CAST (YYSIZE_T, yymsg_alloc)));
            if (yymsg)
              {
                yysyntax_error_status
                  = yysyntax_error (&yymsg_alloc, &yymsg, &yyctx);
                yymsgp = yymsg;
              }
            else
              {
                yymsg = yymsgbuf;
                yymsg_alloc = sizeof yymsgbuf;
                yysyntax_error_status = YYENOMEM;
              }
          }
        yyerror (&yylloc, yymsgp);
        if (yysyntax_error_status == YYENOMEM)
          YYNOMEM;
      }
    }

  yyerror_range[1] = yylloc;
  if (yyerrstatus == 3)
    {
      /* If just tried and failed to reuse lookahead token after an
         error, discard it.  */

      if (yychar <= YYEOF)
        {
          /* Return failure if at end of input.  */
          if (yychar == YYEOF)
            YYABORT;
        }
      else
        {
          yydestruct ("Error: discarding",
                      yytoken, &yylval, &yylloc);
          yychar = YYEMPTY;
        }
    }

  /* Else will try to reuse lookahead token after shifting the error
     token.  */
  goto yyerrlab1;


/*---------------------------------------------------.
| yyerrorlab -- error raised explicitly by YYERROR.  |
`---------------------------------------------------*/
yyerrorlab:
  /* Pacify compilers when the user code never invokes YYERROR and the
     label yyerrorlab therefore never appears in user code.  */
  if (0)
    YYERROR;
  ++yynerrs;

  /* Do not reclaim the symbols of the rule whose action triggered
     this YYERROR.  */
  YYPOPSTACK (yylen);
  yylen = 0;
  YY_STACK_PRINT (yyss, yyssp);
  yystate = *yyssp;
  goto yyerrlab1;


/*-------------------------------------------------------------.
| yyerrlab1 -- common code for both syntax error and YYERROR.  |
`-------------------------------------------------------------*/
yyerrlab1:
  yyerrstatus = 3;      /* Each real token shifted decrements this.  */

  /* Pop stack until we find a state that shifts the error token.  */
  for (;;)
    {
      yyn = yypact[yystate];
      if (!yypact_value_is_default (yyn))
        {
          yyn += YYSYMBOL_YYerror;
          if (0 <= yyn && yyn <= YYLAST && yycheck[yyn] == YYSYMBOL_YYerror)
            {
              yyn = yytable[yyn];
              if (0 < yyn)
                break;
            }
        }

      /* Pop the current state because it cannot handle the error token.  */
      if (yyssp == yyss)
        YYABORT;

      yyerror_range[1] = *yylsp;
      yydestruct ("Error: popping",
                  YY_ACCESSING_SYMBOL (yystate), yyvsp, yylsp);
      YYPOPSTACK (1);
      yystate = *yyssp;
      YY_STACK_PRINT (yyss, yyssp);
    }

  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  *++yyvsp = yylval;
  YY_IGNORE_MAYBE_UNINITIALIZED_END

  yyerror_range[2] = yylloc;
  ++yylsp;
  YYLLOC_DEFAULT (*yylsp, yyerror_range, 2);

  /* Shift the error token.  */
  YY_SYMBOL_PRINT ("Shifting", YY_ACCESSING_SYMBOL (yyn), yyvsp, yylsp);

  yystate = yyn;
  goto yynewstate;


/*-------------------------------------.
| yyacceptlab -- YYACCEPT comes here.  |
`-------------------------------------*/
yyacceptlab:
  yyresult = 0;
  goto yyreturnlab;


/*-----------------------------------.
| yyabortlab -- YYABORT comes here.  |
`-----------------------------------*/
yyabortlab:
  yyresult = 1;
  goto yyreturnlab;


/*-----------------------------------------------------------.
| yyexhaustedlab -- YYNOMEM (memory exhaustion) comes here.  |
`-----------------------------------------------------------*/
yyexhaustedlab:
  yyerror (&yylloc, YY_("memory exhausted"));
  yyresult = 2;
  goto yyreturnlab;


/*----------------------------------------------------------.
| yyreturnlab -- parsing is finished, clean up and return.  |
`----------------------------------------------------------*/
yyreturnlab:
  if (yychar != YYEMPTY)
    {
      /* Make sure we have latest lookahead translation.  See comments at
         user semantic actions for why this is necessary.  */
      yytoken = YYTRANSLATE (yychar);
      yydestruct ("Cleanup: discarding lookahead",
                  yytoken, &yylval, &yylloc);
    }
  /* Do not reclaim the symbols of the rule whose action triggered
     this YYABORT or YYACCEPT.  */
  YYPOPSTACK (yylen);
  YY_STACK_PRINT (yyss, yyssp);
  while (yyssp != yyss)
    {
      yydestruct ("Cleanup: popping",
                  YY_ACCESSING_SYMBOL (+*yyssp), yyvsp, yylsp);
      YYPOPSTACK (1);
    }
#ifndef yyoverflow
  if (yyss != yyssa)
    YYSTACK_FREE (yyss);
#endif
  if (yymsg != yymsgbuf)
    YYSTACK_FREE (yymsg);
  return yyresult;
}

#line 598 "/Users/riemann/Desktop/code/Creators/db2026-main/rmdb/src/parser/yacc.y"

