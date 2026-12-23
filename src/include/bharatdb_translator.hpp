//===----------------------------------------------------------------------===//
//                         BharatDB
//
// bharatdb_translator.hpp
//
// Rewrites a query written with Indian-language keywords into plain SQL text.
//===----------------------------------------------------------------------===//

#pragma once

#include "bharatdb_keywords.hpp"

#include "duckdb.hpp"
#include "duckdb/common/mutex.hpp"
#include "duckdb/common/unordered_map.hpp"

namespace duckdb {
namespace bharatdb {

struct TranslateResult {
	//! The rewritten text. Whitespace, comments, strings and quoted identifiers are copied as they are.
	string sql;
	//! False when nothing was rewritten: the input is then ordinary SQL and BharatDB steps aside
	bool changed = false;

	//! Maps a byte offset in "sql" back to the byte offset it came from in the original text
	idx_t ToOriginalOffset(idx_t translated_offset) const;

	struct Mapping {
		idx_t translated_start;
		idx_t original_start;
		//! Copied byte for byte (so offsets inside it map one to one)
		bool verbatim;
	};
	vector<Mapping> mappings;
};

class Translator {
public:
	Translator();

	//! Rewrite "query". Thread safe.
	//!
	//! A statement is only touched when it is written with native keywords: its first word is in a
	//! non-Latin script, or it starts with a name and a native verb follows ("users से name चुनो").
	//! Statements that start with an English keyword are passed through untouched, so loading
	//! BharatDB can never change what an existing SQL query means.
	TranslateResult Translate(const string &query) const;

	//! Add (or override) a keyword at runtime. Throws InvalidInputException on bad input.
	void AddKeyword(const string &word, const string &sql, KeywordRule rule);
	//! Stop treating "word" as a keyword. Returns false if it was not one.
	bool RemoveKeyword(const string &word);
	//! Every keyword that is currently in effect
	vector<KeywordEntry> ListKeywords() const;

	//! The form in which words are compared: NFC, without zero-width joiners, ASCII in lower case
	static string NormalizeWord(const string &word);

public:
	struct Candidate {
		string sql;
		KeywordRule rule;
		//! Language code of the keyword ("custom" for one added at runtime)
		string language;
	};

	struct Dictionary {
		unordered_map<string, vector<Candidate>> words;
		vector<KeywordEntry> entries;
		//! Set once a custom keyword in plain ASCII exists; until then ASCII words skip the lookup
		bool has_ascii_words = false;

		const vector<Candidate> *Find(const string &word) const;
	};

private:
	shared_ptr<const Dictionary> GetDictionary() const;

private:
	mutable mutex lock;
	shared_ptr<const Dictionary> dictionary;
};

} // namespace bharatdb
} // namespace duckdb
