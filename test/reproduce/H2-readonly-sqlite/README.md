# H2 - read-only SQLite database: closed handle stored and used

## Finding

From `projects/IMPROVEMENT-PLAN.md` (H2). Reproduced with an empty,
read-only database file.

- Code: `zathura/database-sqlite.c:238-245` (`sqlite_db_check_layout` closes
  `session` when table creation fails), `zathura/database-sqlite.c:360-387`
  (`sqlite_db_init` stores `session` in `priv->session` unconditionally),
  `zathura/database-sqlite.c:64-77` (`prepare_statement`).

## Expected vs actual

Input: an existing, empty, `chmod 0444` database file.

- expected: `zathura_sqldatabase_new()` returns `NULL` (or a usable database);
  no query touches a closed connection.
- actual: `zathura_sqldatabase_new()` returns a non-NULL object whose private
  `session` is the already-closed `sqlite3*`; the next query returns
  `SQLITE_MISUSE` ("bad parameter or other API misuse") and Valgrind reports
  invalid reads of the freed connection block.

## Exact commands

```sh
Z=/home/james/.local/src/iakobvs-workspace/zathura
B=$Z/build
O=/tmp/opencode/zathura-repro
CFLAGS="-O0 -g -std=gnu11 -pthread -D_DEFAULT_SOURCE -D_FILE_OFFSET_BITS=64 -I$Z -I$Z/zathura -I$B $(pkg-config --cflags girara gtk4 json-glib-1.0 sqlite3)"
LIBS="-Wl,--start-group $B/libzathura.a -lm $(pkg-config --libs girara gtk4 gdk-pixbuf-2.0 pangocairo json-glib-1.0 sqlite3 libmagic libxxhash synctex) -lvulkan -lgraphene-1.0 -lharfbuzz -lgthread-2.0 -lgmodule-2.0 -lcairo-gobject -Wl,--end-group"

cc $CFLAGS $Z/test/reproduce/H2-readonly-sqlite/repro.c -o $O/h2 $LIBS
: > $O/readonly.db && chmod 0444 $O/readonly.db
ulimit -c 0; $O/h2 $O/readonly.db
valgrind --num-callers=12 $O/h2 $O/readonly.db
```

## Observed output

Plain run (no crash, exit 0):

```
error: Failed to initialize database
error: Failed to prepare query: SELECT id, page, hadj_ratio, vadj_ratio FROM bookmarks WHERE file = ?; - bad parameter or other API misuse
zathura_sqldatabase_new() = 0x5624b15e0a10
zathura_db_load_bookmarks() = false, 0 entries
```

Valgrind (use-after-free of the `sqlite3` connection):

```
Invalid read of size 1
   at sqlite3SafetyCheckOk.lto_priv.0 (sqlite3.c:39963)
   by sqlite3LockAndPrepare (sqlite3.c:152487)
   by sqlite3_prepare_v2 (sqlite3.c:152585)
   by prepare_statement (database-sqlite.c:72)
   by sqlite_load_bookmarks (database-sqlite.c:453)
   by zathura_db_load_bookmarks (database.c:24)
   by main (repro.c:20)
 Address 0xb0bce85 is 117 bytes inside a block of size 888 free'd
   at free (vg_replace_malloc.c:989)
   by sqlite3_free (sqlite3.c:32485)
   by sqlite3Close.part.0.lto_priv.0 (sqlite3.c:193956)
   by sqlite_db_check_layout (database-sqlite.c:242)
   by sqlite_db_init (database-sqlite.c:383)
   by sqlite_set_property (database-sqlite.c:396)
   by g_object_new (gobject.c:2484)
   by zathura_sqldatabase_new (database-sqlite.c:43)
   by main (repro.c:13)
```

## Root cause

On a read-only file `sqlite3_open` succeeds in read-only mode and the empty
database reports `user_version == 0`. `sqlite_db_check_layout` then runs the
`CREATE TABLE IF NOT EXISTS ...` statements; they fail with
`SQLITE_READONLY`, it calls `sqlite3_close(session)` and returns `void` - the
failure is not propagated. Back in `sqlite_db_init`, execution continues to
`priv->session = session`, so the object keeps a dangling pointer. The
`priv->session == NULL` check in `zathura_sqldatabase_new` (line 45) therefore
does not catch the failure, and later queries dereference freed memory.
(`sqlite3_close` releases the connection when no statements are outstanding,
which is why Valgrind sees a real free.)

## Reproducibility

Always, as a normal user (a root process could write the file and would take a
different path). Deterministic, headless, no document needed. The plain run
shows the misuse error; Valgrind shows the use-after-free (the process does not
crash in this build because SQLite's magic check reads the freed memory).

## Suggested fix direction (no code)

Make `sqlite_db_check_layout` return a success flag (or leave closing to its
caller); in `sqlite_db_init`, on failure `sqlite3_close(session)` and return
without assigning `priv->session`, so `zathura_sqldatabase_new` returns NULL.
Also fix the `sqlite3_open` failure path, which currently leaks the handle
(M13).
