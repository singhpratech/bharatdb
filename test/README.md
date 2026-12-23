# Testing BharatDB

The tests are [SQLLogicTests](https://duckdb.org/dev/sqllogictest/intro.html) in `test/sql`:

| File | What it covers |
|---|---|
| `bharatdb.test` | core behaviour, shown with Hindi: queries, joins, DDL, what is and is not rewritten, errors |
| `bharatdb_languages.test` | the same workload end to end in every supported language |
| `bharatdb_keywords.test` | consistency of the keyword tables, custom keywords |

Run them after `make release`:

```bash
./build/release/test/unittest "test/*"
```

`make test` runs the same tests through DuckDB's test runner script, which needs Python 3.10 or newer.
