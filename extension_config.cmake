# This file is included by DuckDB's build system. It specifies which extension to load

# Extension from this repo
duckdb_extension_load(bharatdb
    SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR}
)

# Since DuckDB 2.0 extensions are only built, not linked, unless asked for. Linking it makes
# ./build/release/duckdb understand Indian-language queries out of the box.
duckdb_extension_statically_link(bharatdb)
