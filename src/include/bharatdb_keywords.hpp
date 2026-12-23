//===----------------------------------------------------------------------===//
//                         BharatDB
//
// bharatdb_keywords.hpp
//
// Keyword tables that map words of Indian languages onto SQL.
//===----------------------------------------------------------------------===//

#pragma once

#include "duckdb.hpp"

namespace duckdb {
namespace bharatdb {

//! When is a native word treated as SQL? Everything that is not ALWAYS exists to keep ordinary
//! nouns usable as table / column names without quoting.
enum class KeywordRule : uint8_t {
	//! Reserved wherever it appears (चुनो, से, जहाँ, और ...)
	ALWAYS,
	//! Only when directly followed by "(" - functions and VALUES (गिनती(*), मान (1, 2))
	BEFORE_PAREN,
	//! Only when directly followed by BY - GROUP / ORDER / PARTITION (समूह द्वारा)
	BEFORE_BY,
	//! Only when followed by INTO and a table name, or by OR REPLACE - INSERT (प्रवेश में कर्मचारी ...)
	BEFORE_INTO,
	//! Only where a data type is expected - column definitions, "::" and CAST(.. AS ..)
	TYPE_NAME,
	//! Only as the first word of a statement, after EXPLAIN, or after "FROM (" - SHOW, DESCRIBE, CREATE ...
	AT_START,
	//! Only right after a DDL verb - TABLE, VIEW, INDEX, COLUMN ... (बनाओ तालिका)
	OBJECT
};

struct LanguageInfo {
	const char *code;
	const char *name;
	const char *native_name;
	const char *script;
};

struct KeywordEntry {
	//! Language code ("hi", "ta", ...) or "custom" for keywords added at runtime
	string language;
	//! The word as written by the user
	string word;
	//! The SQL it expands to. Usually one keyword, sometimes two ("ORDER BY")
	string sql;
	KeywordRule rule;
	bool builtin;
};

//! The languages BharatDB ships keyword tables for
const vector<LanguageInfo> &Languages();
//! Looks up a language by code, returns nullptr when unknown
const LanguageInfo *FindLanguage(const string &code);
//! All built-in keywords, one entry per (language, word)
vector<KeywordEntry> BuiltinKeywords();
//! The rule a SQL target gets unless a keyword asks for something else
KeywordRule DefaultRuleFor(const string &sql);

const char *RuleName(KeywordRule rule);
bool TryParseRule(const string &name, KeywordRule &result);

} // namespace bharatdb
} // namespace duckdb
