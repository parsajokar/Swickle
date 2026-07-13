#include "Swickle/Executor.h"
#include "Swickle/Catalog.h"
#include "Swickle/Pager.h"
#include "Swickle/Parser.h"
#include "Swickle/SqlError.h"

#include <gtest/gtest.h>

#include "TestSupport.h"

#include <string>
#include <utility>
#include <vector>

using namespace Swickle;

namespace {

class Db {
public:
    explicit Db(const std::string& path)
        : m_Pager(path)
        , m_Catalog(m_Pager)
        , m_Exec(m_Pager, m_Catalog)
    {
    }

    ExecResult Run(const std::string& sql)
    {
        return m_Exec.Execute(ParseStatement(sql));
    }

    // Render a SELECT result as "a=1,b=x | a=2,b=y" style rows for easy asserts.
    std::string Query(const std::string& sql)
    {
        ExecResult r = Run(sql);
        std::string out;
        for (std::size_t ri = 0; ri < r.result.rows.size(); ri++) {
            if (ri)
                out += " | ";
            for (std::size_t ci = 0; ci < r.result.columns.size(); ci++) {
                if (ci)
                    out += ",";
                out += r.result.columns[ci] + "=" + r.result.rows[ri][ci].ToString();
            }
        }
        return out;
    }

private:
    Pager m_Pager;
    Catalog m_Catalog;
    Executor m_Exec;
};

} // namespace

TEST(Executor, CreateInsertSelect)
{
    ScopedDb file("exec_basic.swk");
    Db db(file.Path());

    db.Run("CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT)");
    EXPECT_EQ(db.Run("INSERT INTO users VALUES (1, 'alice')").message, "1 row inserted");
    db.Run("INSERT INTO users VALUES (2, 'bob')");

    EXPECT_EQ(db.Query("SELECT id, name FROM users"),
        "id=1,name=alice | id=2,name=bob");
    EXPECT_EQ(db.Query("SELECT * FROM users"),
        "id=1,name=alice | id=2,name=bob");
}

TEST(Executor, WhereFilters)
{
    ScopedDb file("exec_where.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, n INTEGER)");
    for (int i = 1; i <= 10; i++) {
        db.Run("INSERT INTO t VALUES (" + std::to_string(i) + ", " + std::to_string(i * 10) + ")");
    }

    EXPECT_EQ(db.Query("SELECT id FROM t WHERE n > 70"), "id=8 | id=9 | id=10");
    EXPECT_EQ(db.Query("SELECT id FROM t WHERE n = 50"), "id=5");
    EXPECT_EQ(db.Query("SELECT id FROM t WHERE n >= 30 AND n <= 50"),
        "id=3 | id=4 | id=5");
    EXPECT_EQ(db.Query("SELECT id FROM t WHERE n < 20 OR n > 90"),
        "id=1 | id=10");
}

TEST(Executor, AutoRowidWhenPrimaryKeyOmitted)
{
    ScopedDb file("exec_autorowid.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT)");
    db.Run("INSERT INTO t (name) VALUES ('first')");
    db.Run("INSERT INTO t (name) VALUES ('second')");

    EXPECT_EQ(db.Query("SELECT id, name FROM t"),
        "id=1,name=first | id=2,name=second");
}

TEST(Executor, Update)
{
    ScopedDb file("exec_update.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, n INTEGER)");
    for (int i = 1; i <= 5; i++) {
        db.Run("INSERT INTO t VALUES (" + std::to_string(i) + ", " + std::to_string(i) + ")");
    }

    EXPECT_EQ(db.Run("UPDATE t SET n = n * 10 WHERE id >= 3").message,
        "3 row(s) updated");
    EXPECT_EQ(db.Query("SELECT id, n FROM t"),
        "id=1,n=1 | id=2,n=2 | id=3,n=30 | id=4,n=40 | id=5,n=50");
}

TEST(Executor, Delete)
{
    ScopedDb file("exec_delete.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, n INTEGER)");
    for (int i = 1; i <= 5; i++) {
        db.Run("INSERT INTO t VALUES (" + std::to_string(i) + ", " + std::to_string(i) + ")");
    }

    EXPECT_EQ(db.Run("DELETE FROM t WHERE n <= 2").message, "2 row(s) deleted");
    EXPECT_EQ(db.Query("SELECT id FROM t"), "id=3 | id=4 | id=5");

    EXPECT_EQ(db.Run("DELETE FROM t").message, "3 row(s) deleted");
    EXPECT_EQ(db.Query("SELECT id FROM t"), "");
}

TEST(Executor, NullHandling)
{
    ScopedDb file("exec_null.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT)");
    db.Run("INSERT INTO t (id) VALUES (1)");
    db.Run("INSERT INTO t VALUES (2, 'named')");

    EXPECT_EQ(db.Query("SELECT id, name FROM t"),
        "id=1,name=NULL | id=2,name=named");
    EXPECT_EQ(db.Query("SELECT id FROM t WHERE name = 'named'"), "id=2");
}

TEST(Executor, DropTable)
{
    ScopedDb file("exec_drop.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY)");
    db.Run("DROP TABLE t");
    EXPECT_THROW(db.Run("SELECT * FROM t"), SqlError);
}

TEST(Executor, SemanticErrors)
{
    ScopedDb file("exec_errors.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, n INTEGER)");

    EXPECT_THROW(db.Run("SELECT * FROM nope"), SqlError);
    EXPECT_THROW(db.Run("SELECT bogus FROM t"), SqlError);
    EXPECT_THROW(db.Run("CREATE TABLE t (id INTEGER)"), SqlError);
    EXPECT_THROW(db.Run("INSERT INTO t VALUES (1)"), SqlError);
    db.Run("INSERT INTO t VALUES (1, 1)");
    EXPECT_THROW(db.Run("INSERT INTO t VALUES (1, 2)"), SqlError);
}

TEST(Executor, PersistsAcrossReopen)
{
    ScopedDb file("exec_persist.swk");
    {
        Db db(file.Path());
        db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT)");
        db.Run("INSERT INTO t VALUES (1, 'keep')");
        db.Run("INSERT INTO t VALUES (2, 'me')");
    }
    {
        Db db(file.Path());
        EXPECT_EQ(db.Query("SELECT id, name FROM t"),
            "id=1,name=keep | id=2,name=me");
    }
}

TEST(Executor, ManyRowsAcrossSplits)
{
    ScopedDb file("exec_many.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, n INTEGER)");
    for (int i = 1; i <= 1000; i++) {
        db.Run("INSERT INTO t VALUES (" + std::to_string(i) + ", " + std::to_string(i) + ")");
    }
    EXPECT_EQ(db.Query("SELECT id FROM t WHERE id >= 998"),
        "id=998 | id=999 | id=1000");
    EXPECT_EQ(db.Run("DELETE FROM t WHERE n <= 500").message, "500 row(s) deleted");
    EXPECT_EQ(db.Query("SELECT id FROM t WHERE id <= 502"), "id=501 | id=502");
}

TEST(Executor, NegativeNumbersRoundTrip)
{
    ScopedDb file("exec_negative.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, n INTEGER)");
    db.Run("INSERT INTO t VALUES (1, -5)");
    db.Run("INSERT INTO t VALUES (2, -100)");
    db.Run("INSERT INTO t VALUES (3, 7)");

    EXPECT_EQ(db.Query("SELECT id, n FROM t WHERE n < 0"), "id=1,n=-5 | id=2,n=-100");
    EXPECT_EQ(db.Query("SELECT id FROM t WHERE n = -5"), "id=1");
}

TEST(Executor, ArithmeticInExpressions)
{
    ScopedDb file("exec_arith.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, n INTEGER)");
    db.Run("INSERT INTO t VALUES (1, 2 + 3)");
    db.Run("INSERT INTO t VALUES (2, 4 * 5)");
    EXPECT_EQ(db.Query("SELECT n FROM t"), "n=5 | n=20");

    db.Run("DELETE FROM t");
    for (int i = 1; i <= 5; i++) {
        db.Run("INSERT INTO t VALUES (" + std::to_string(i) + ", " + std::to_string(i) + ")");
    }
    EXPECT_EQ(db.Query("SELECT id FROM t WHERE n * 2 = 6"), "id=3");
    EXPECT_EQ(db.Query("SELECT id FROM t WHERE n + 1 > 4"), "id=4 | id=5");
    EXPECT_EQ(db.Query("SELECT id FROM t WHERE n / 2 = 2"), "id=4 | id=5"); // integer division
}

TEST(Executor, DivisionByZeroAndTypeErrors)
{
    ScopedDb file("exec_evalerr.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, n INTEGER, s TEXT)");
    db.Run("INSERT INTO t VALUES (1, 10, 'x')");

    EXPECT_THROW(db.Run("SELECT id FROM t WHERE n / 0 = 1"), SqlError);
    EXPECT_THROW(db.Run("SELECT id FROM t WHERE s + 1 = 1"), SqlError);
    EXPECT_THROW(db.Run("SELECT id FROM t WHERE -s = 1"), SqlError);
}

TEST(Executor, NotOperatorFilters)
{
    ScopedDb file("exec_not.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, n INTEGER)");
    for (int i = 1; i <= 5; i++) {
        db.Run("INSERT INTO t VALUES (" + std::to_string(i) + ", " + std::to_string(i) + ")");
    }
    EXPECT_EQ(db.Query("SELECT id FROM t WHERE NOT n > 3"), "id=1 | id=2 | id=3");
    EXPECT_EQ(db.Query("SELECT id FROM t WHERE NOT (n = 2 OR n = 4)"),
        "id=1 | id=3 | id=5");
}

TEST(Executor, ThreeValuedLogicWithNull)
{
    ScopedDb file("exec_3vl.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, a INTEGER, b TEXT)");
    db.Run("INSERT INTO t (id, a) VALUES (1, 5)");
    db.Run("INSERT INTO t VALUES (2, 5, 'y')");

    // true AND unknown -> unknown (excluded); true AND true -> included.
    EXPECT_EQ(db.Query("SELECT id FROM t WHERE a = 5 AND b = 'y'"), "id=2");
    // true OR unknown -> true (both rows pass since a = 5 for both).
    EXPECT_EQ(db.Query("SELECT id FROM t WHERE a = 5 OR b = 'y'"), "id=1 | id=2");
    // A NULL comparison alone is never true.
    EXPECT_EQ(db.Query("SELECT id FROM t WHERE b <> 'y'"), "");
}

TEST(Executor, StringComparisonOrdering)
{
    ScopedDb file("exec_strcmp.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT)");
    db.Run("INSERT INTO t VALUES (1, 'alice')");
    db.Run("INSERT INTO t VALUES (2, 'bob')");
    db.Run("INSERT INTO t VALUES (3, 'carol')");

    EXPECT_EQ(db.Query("SELECT name FROM t WHERE name < 'bob'"), "name=alice");
    EXPECT_EQ(db.Query("SELECT name FROM t WHERE name >= 'bob'"),
        "name=bob | name=carol");
}

TEST(Executor, TextEscapingAndEmptyString)
{
    ScopedDb file("exec_text.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT)");
    db.Run("INSERT INTO t VALUES (1, 'it''s')"); // doubled quote -> literal '
    db.Run("INSERT INTO t VALUES (2, '')"); // empty string, distinct from NULL
    db.Run("INSERT INTO t (id) VALUES (3)"); // actual NULL

    EXPECT_EQ(db.Query("SELECT id, name FROM t"),
        "id=1,name=it's | id=2,name= | id=3,name=NULL");
    EXPECT_EQ(db.Query("SELECT id FROM t WHERE name = ''"), "id=2");
}

TEST(Executor, NamedInsertColumnsReordered)
{
    ScopedDb file("exec_reorder.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, a INTEGER, b TEXT)");
    db.Run("INSERT INTO t (b, id, a) VALUES ('x', 7, 3)");
    EXPECT_EQ(db.Query("SELECT id, a, b FROM t"), "id=7,a=3,b=x");
}

TEST(Executor, ExplicitRowidAdvancesAutoCounter)
{
    ScopedDb file("exec_rowid.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT)");
    db.Run("INSERT INTO t VALUES (5, 'five')"); // explicit id well above 1
    db.Run("INSERT INTO t (name) VALUES ('auto')"); // must continue past 5, not reuse

    EXPECT_EQ(db.Query("SELECT id, name FROM t"),
        "id=5,name=five | id=6,name=auto");
}

TEST(Executor, UpdateEveryRowWithoutWhere)
{
    ScopedDb file("exec_update_all.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, n INTEGER)");
    for (int i = 1; i <= 3; i++) {
        db.Run("INSERT INTO t VALUES (" + std::to_string(i) + ", " + std::to_string(i) + ")");
    }
    EXPECT_EQ(db.Run("UPDATE t SET n = n + 100").message, "3 row(s) updated");
    EXPECT_EQ(db.Query("SELECT n FROM t"), "n=101 | n=102 | n=103");
}

TEST(Executor, UpdatePrimaryKeyRelocatesRow)
{
    ScopedDb file("exec_pk_move.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, n INTEGER)");
    db.Run("INSERT INTO t VALUES (1, 100)");
    db.Run("INSERT INTO t VALUES (2, 200)");

    EXPECT_EQ(db.Run("UPDATE t SET id = 5 WHERE id = 1").message, "1 row(s) updated");
    EXPECT_EQ(db.Query("SELECT id, n FROM t"), "id=2,n=200 | id=5,n=100");

    // The old rowid 1 is now free and reusable...
    db.Run("INSERT INTO t VALUES (1, 1)");
    EXPECT_EQ(db.Query("SELECT id FROM t"), "id=1 | id=2 | id=5");

    // ...and the new rowid 5 is now correctly seen as occupied. (Before the PK
    // was decoupled from the rowid, this duplicate slipped through silently.)
    EXPECT_THROW(db.Run("INSERT INTO t VALUES (5, 999)"), SqlError);
}

TEST(Executor, UpdatePrimaryKeyCollisionRejected)
{
    ScopedDb file("exec_pk_collide.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, n INTEGER)");
    db.Run("INSERT INTO t VALUES (1, 10)");
    db.Run("INSERT INTO t VALUES (2, 20)");

    EXPECT_THROW(db.Run("UPDATE t SET id = 2 WHERE id = 1"), SqlError);
    EXPECT_EQ(db.Query("SELECT id, n FROM t"), "id=1,n=10 | id=2,n=20");
}

TEST(Executor, UpdatePrimaryKeyShiftAndSwap)
{
    ScopedDb file("exec_pk_shift.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, n INTEGER)");
    for (int i = 1; i <= 3; i++) {
        db.Run("INSERT INTO t VALUES (" + std::to_string(i) + ", " + std::to_string(i * 10) + ")");
    }
    // Shifting every key up by 10 has overlapping source/target ranges but no
    // real collision; the row set just slides.
    EXPECT_EQ(db.Run("UPDATE t SET id = id + 10").message, "3 row(s) updated");
    EXPECT_EQ(db.Query("SELECT id, n FROM t"),
        "id=11,n=10 | id=12,n=20 | id=13,n=30");

    // Swapping two keys in one statement must not clobber either row.
    db.Run("DELETE FROM t");
    db.Run("INSERT INTO t VALUES (1, 10)");
    db.Run("INSERT INTO t VALUES (2, 20)");
    EXPECT_EQ(db.Run("UPDATE t SET id = 3 - id").message, "2 row(s) updated");
    EXPECT_EQ(db.Query("SELECT id, n FROM t"), "id=1,n=20 | id=2,n=10");
}

TEST(Executor, LargeIntegerRoundTrip)
{
    ScopedDb file("exec_bigint.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, n INTEGER)");
    db.Run("INSERT INTO t VALUES (1, 9223372036854775807)"); // INT64_MAX
    EXPECT_EQ(db.Query("SELECT n FROM t WHERE id = 1"),
        "n=9223372036854775807");
}

TEST(Executor, UpdateWithNoMatchingRowsIsANoop)
{
    ScopedDb file("exec_update_noop.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, n INTEGER)");
    db.Run("INSERT INTO t VALUES (1, 10)");
    db.Run("INSERT INTO t VALUES (2, 20)");

    EXPECT_EQ(db.Run("UPDATE t SET n = 999 WHERE id > 100").message, "0 row(s) updated");
    EXPECT_EQ(db.Query("SELECT id, n FROM t"), "id=1,n=10 | id=2,n=20");
}

TEST(Executor, DeleteWithNoMatchingRowsIsANoop)
{
    ScopedDb file("exec_delete_noop.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, n INTEGER)");
    db.Run("INSERT INTO t VALUES (1, 10)");
    db.Run("INSERT INTO t VALUES (2, 20)");

    EXPECT_EQ(db.Run("DELETE FROM t WHERE id > 100").message, "0 row(s) deleted");
    EXPECT_EQ(db.Query("SELECT id, n FROM t"), "id=1,n=10 | id=2,n=20");
}

TEST(Executor, SelectFromEmptyTableReturnsNoRows)
{
    ScopedDb file("exec_select_empty.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, n INTEGER)");

    ExecResult r = db.Run("SELECT * FROM t");
    EXPECT_TRUE(r.isQuery);
    EXPECT_TRUE(r.result.rows.empty());
    ASSERT_EQ(r.result.columns.size(), 2u);
    EXPECT_EQ(db.Query("SELECT * FROM t"), "");
}

TEST(Executor, RecreateTableAfterDropStartsEmpty)
{
    ScopedDb file("exec_recreate.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT)");
    db.Run("INSERT INTO t VALUES (1, 'old')");
    db.Run("DROP TABLE t");

    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT)");
    EXPECT_EQ(db.Query("SELECT * FROM t"), "");
    db.Run("INSERT INTO t (name) VALUES ('fresh')");
    EXPECT_EQ(db.Query("SELECT id, name FROM t"), "id=1,name=fresh");
}

TEST(Executor, IntegerAlwaysComparesBeforeText)
{
    ScopedDb file("exec_cross_type.swk");
    Db db(file.Path());
    db.Run("CREATE TABLE t (id INTEGER PRIMARY KEY, n INTEGER)");
    db.Run("INSERT INTO t VALUES (1, 5)");

    // Comparisons across types don't throw; integers rank before text.
    EXPECT_EQ(db.Query("SELECT id FROM t WHERE n = 'x'"), "");
    EXPECT_EQ(db.Query("SELECT id FROM t WHERE n < 'x'"), "id=1");
    EXPECT_EQ(db.Query("SELECT id FROM t WHERE n > 'x'"), "");
}
