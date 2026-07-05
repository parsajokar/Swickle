# Swickle

A small **SQLite-style embedded SQL database**, written from scratch in modern
C++20. Swickle stores an entire database — schema and data — in a single file,
backed by a disk-resident **B+tree** storage engine, and exposes it through a
hand-written SQL front-end and an interactive REPL.

No third-party database or parsing libraries are used: the pager, B+tree, record
codec, tokenizer, recursive-descent parser, and executor are all built here.

---

## Highlights

- **Disk-backed B+tree storage engine** — a fixed-size (4 KB) pager over a single
  file, slotted leaf pages, packed internal nodes, and a leaf-chain for ordered
  scans. Insert/delete are fully implemented, including node **splits**, **merges**,
  **borrow/redistribute** on underflow, and a **free-page list** that recycles
  pages freed by deletes.
- **Multi-tree design** — every table is its own B+tree identified by its root
  page; a system **catalog** (itself a rowid table, à la `sqlite_master`) maps
  table names to roots.
- **Self-describing record codec** — rows are encoded as typed, length-prefixed
  values (NULL / 64-bit integer / text).
- **SQL front-end** — a tokenizer feeds a recursive-descent parser with a full
  precedence ladder (arithmetic, comparison, `AND`/`OR`/`NOT`, unary ops,
  parentheses) producing an AST, executed by a tree-walking executor.
- **SQL semantics done properly** — three-valued (NULL) logic in `WHERE`,
  `INTEGER PRIMARY KEY` as a true alias for the rowid (updating a key **relocates**
  the row and rejects collisions), and durable persistence across reopen.
- **104 GoogleTest cases** covering every layer — pager, node, B+tree
  (splits/merges/borrow/reuse), record codec, lexer, parser, evaluator, and
  end-to-end executor scenarios.

### Supported SQL

```sql
CREATE TABLE t (col INTEGER|TEXT [PRIMARY KEY], ...);
INSERT INTO t [(cols)] VALUES (...);
SELECT cols | * FROM t [WHERE expr];
UPDATE t SET col = expr [, ...] [WHERE expr];
DELETE FROM t [WHERE expr];
DROP TABLE t;
```

### Architecture at a glance

```
Swicli      interactive SQL REPL
   │
Database    one facade over the whole engine
   │
Executor    runs statements (Lexer → Parser → AST, then Evaluator)
   │
Catalog     table name → B+tree root page
   │
BTree       ordered map: rowid → record
   │
Node        typed views over a 4 KB page
   │
Pager       fixed-size pages in a single file
```

---

## Requirements

| Tool | Version | Purpose |
|------|---------|---------|
| **CMake** | ≥ 3.16 | Build configuration |
| **C++20 compiler** | MSVC (VS 2022+), Clang, or GCC | Compiling the sources |
| **Ninja** | any | Build backend — the project builds with the `Ninja Multi-Config` generator |
| **Git** | any | First configure clones GoogleTest via CMake `FetchContent` |

> GoogleTest is fetched automatically at configure time (tag `v1.15.2`), so the
> first configure needs network access. Nothing else is vendored.

---

## Building

Configure, then build. Tests are **off by default** — enable them with
`-DSWICKLE_BUILD_TESTS=ON`.

```sh
# 1. Configure (from the repo root)
cmake -S . -B build -G "Ninja Multi-Config" -DSWICKLE_BUILD_TESTS=ON

# 2. Build everything (library + Swicli REPL + tests)
cmake --build build --config RelWithDebInfo
```

Build options:

| Option | Default | Effect |
|--------|---------|--------|
| `SWICKLE_BUILD_SWICLI` | `ON`  | Build the `Swicli` REPL executable |
| `SWICKLE_BUILD_TESTS`  | `OFF` | Build the GoogleTest suite |

---

## Testing

The suite is registered with CTest via `gtest_discover_tests`:

```sh
ctest --test-dir build -C RelWithDebInfo --output-on-failure
```

---

## Running the REPL

`Swicli` takes a database file path (created if missing):

```sh
./build/src/Swicli/RelWithDebInfo/Swicli mydb.swk
```

```
Swickle - SQL over a single file. /help for help, /exit to quit.
mydb> CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT);
table 'users' created
mydb> INSERT INTO users (name) VALUES ('alice');
1 row inserted
mydb> SELECT * FROM users WHERE id = 1;
id | name
---+------
1  | alice
(1 rows)
```

REPL commands: `/tables` (list tables), `/help`, `/exit`. SQL statements span
multiple lines and execute at the terminating `;`.
