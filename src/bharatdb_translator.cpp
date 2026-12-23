//===----------------------------------------------------------------------===//
//                         BharatDB
//
// bharatdb_translator.cpp
//
// The translator works on text, not on a syntax tree:
//
//   1. split the input into segments (words, strings, quoted identifiers, comments, ...)
//   2. split the segments into statements
//   3. in statements that start with a native-script word, replace the words that are keywords
//
// Everything that is not a keyword is copied byte for byte, so identifiers, literals, comments
// and formatting survive, and an error position in the rewritten SQL can be mapped back.
//===----------------------------------------------------------------------===//

#include "bharatdb_translator.hpp"

#include "duckdb/common/exception.hpp"
#include "duckdb/common/string_util.hpp"
#include "duckdb/parser/parser.hpp"
#include "utf8proc_wrapper.hpp"

namespace duckdb {
namespace bharatdb {

namespace {

//===--------------------------------------------------------------------===//
// UTF-8 helpers
//===--------------------------------------------------------------------===//
constexpr uint32_t DANDA = 0x0964;
constexpr uint32_t DOUBLE_DANDA = 0x0965;
constexpr uint32_t ZERO_WIDTH_NON_JOINER = 0x200C;
constexpr uint32_t ZERO_WIDTH_JOINER = 0x200D;

bool IsAsciiByte(char c) {
	return (static_cast<unsigned char>(c) & 0x80) == 0;
}

bool IsAsciiDigit(char c) {
	return c >= '0' && c <= '9';
}

bool IsAsciiSpace(char c) {
	return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

bool IsWordByte(char c) {
	return !IsAsciiByte(c) || IsAsciiDigit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

//! Decodes the codepoint at "pos" (the input is valid UTF-8, DuckDB verified that) and returns its byte length
idx_t DecodeCodepoint(const string &text, idx_t pos, uint32_t &codepoint) {
	auto first = static_cast<unsigned char>(text[pos]);
	idx_t length = 1;
	if (first < 0x80) {
		codepoint = first;
		return 1;
	} else if ((first & 0xE0) == 0xC0) {
		codepoint = first & 0x1F;
		length = 2;
	} else if ((first & 0xF0) == 0xE0) {
		codepoint = first & 0x0F;
		length = 3;
	} else if ((first & 0xF8) == 0xF0) {
		codepoint = first & 0x07;
		length = 4;
	} else {
		// stray continuation byte: treat it as an opaque word character
		codepoint = 0xFFFD;
		return 1;
	}
	if (pos + length > text.size()) {
		codepoint = 0xFFFD;
		return text.size() - pos;
	}
	for (idx_t i = 1; i < length; i++) {
		codepoint = (codepoint << 6) | (static_cast<unsigned char>(text[pos + i]) & 0x3F);
	}
	return length;
}

bool IsDanda(uint32_t codepoint) {
	return codepoint == DANDA || codepoint == DOUBLE_DANDA;
}

//! Digits of the Indian scripts. Every block from Devanagari (U+0900) to Malayalam (U+0D7F) keeps
//! its digits 0-9 at offset 0x66-0x6F.
bool TryGetIndicDigit(uint32_t codepoint, char &digit) {
	if (codepoint < 0x0900 || codepoint > 0x0D7F) {
		return false;
	}
	auto offset = codepoint & 0x7F;
	if (offset < 0x66 || offset > 0x6F) {
		return false;
	}
	digit = static_cast<char>('0' + (offset - 0x66));
	return true;
}

bool HasNonAscii(const string &text, idx_t start, idx_t length) {
	for (idx_t i = start; i < start + length; i++) {
		if (!IsAsciiByte(text[i])) {
			return true;
		}
	}
	return false;
}

//! If the word consists of Indic digits only, returns it written with ASCII digits
bool TryConvertNumber(const string &word, string &result) {
	result.clear();
	idx_t pos = 0;
	while (pos < word.size()) {
		uint32_t codepoint;
		auto length = DecodeCodepoint(word, pos, codepoint);
		char digit;
		if (!TryGetIndicDigit(codepoint, digit)) {
			return false;
		}
		result += digit;
		pos += length;
	}
	return !result.empty();
}

//===--------------------------------------------------------------------===//
// Segments
//===--------------------------------------------------------------------===//
enum class SegmentKind : uint8_t { SPACE, COMMENT, WORD, STRING, QUOTED_IDENTIFIER, PUNCTUATION, TERMINATOR };

struct Segment {
	SegmentKind kind;
	idx_t start;
	idx_t length;
};

idx_t ScanQuoted(const string &text, idx_t start, char quote, bool backslash_escapes) {
	idx_t pos = start + 1;
	while (pos < text.size()) {
		if (backslash_escapes && text[pos] == '\\' && pos + 1 < text.size()) {
			pos += 2;
			continue;
		}
		if (text[pos] == quote) {
			if (pos + 1 < text.size() && text[pos + 1] == quote) {
				// doubled quote: an escaped quote character
				pos += 2;
				continue;
			}
			return pos + 1;
		}
		pos++;
	}
	return text.size();
}

//! Returns the end of the dollar quoted string starting at "start", or "start" if there is none
idx_t ScanDollarQuoted(const string &text, idx_t start) {
	idx_t tag_end = start + 1;
	while (tag_end < text.size() && IsWordByte(text[tag_end])) {
		tag_end++;
	}
	if (tag_end >= text.size() || text[tag_end] != '$') {
		return start;
	}
	if (tag_end > start + 1 && IsAsciiDigit(text[start + 1])) {
		// $1$... is a parameter, not a tag
		return start;
	}
	auto tag = text.substr(start, tag_end - start + 1);
	auto close = text.find(tag, tag_end + 1);
	if (close == string::npos) {
		return text.size();
	}
	return close + tag.size();
}

idx_t ScanBlockComment(const string &text, idx_t start) {
	// block comments nest, like in the DuckDB tokenizer
	idx_t depth = 1;
	idx_t pos = start + 2;
	while (pos < text.size()) {
		if (text[pos] == '/' && pos + 1 < text.size() && text[pos + 1] == '*') {
			depth++;
			pos += 2;
		} else if (text[pos] == '*' && pos + 1 < text.size() && text[pos + 1] == '/') {
			depth--;
			pos += 2;
			if (depth == 0) {
				return pos;
			}
		} else {
			pos++;
		}
	}
	return text.size();
}

vector<Segment> SplitSegments(const string &text) {
	vector<Segment> segments;
	idx_t pos = 0;
	auto size = text.size();
	while (pos < size) {
		auto c = text[pos];
		auto start = pos;
		SegmentKind kind;
		if (IsAsciiSpace(c)) {
			while (pos < size && IsAsciiSpace(text[pos])) {
				pos++;
			}
			kind = SegmentKind::SPACE;
		} else if (c == '-' && pos + 1 < size && text[pos + 1] == '-') {
			while (pos < size && text[pos] != '\n') {
				pos++;
			}
			kind = SegmentKind::COMMENT;
		} else if (c == '/' && pos + 1 < size && text[pos + 1] == '*') {
			pos = ScanBlockComment(text, pos);
			kind = SegmentKind::COMMENT;
		} else if (c == '\'') {
			// E'...' strings use backslash escapes
			bool backslash_escapes = false;
			if (!segments.empty()) {
				auto &previous = segments.back();
				backslash_escapes = previous.kind == SegmentKind::WORD && previous.length == 1 &&
				                    previous.start + 1 == pos && (text[previous.start] == 'e' || text[previous.start] == 'E');
			}
			pos = ScanQuoted(text, pos, '\'', backslash_escapes);
			kind = SegmentKind::STRING;
		} else if (c == '"' || c == '`') {
			pos = ScanQuoted(text, pos, c, false);
			kind = SegmentKind::QUOTED_IDENTIFIER;
		} else if (c == '$') {
			auto end = ScanDollarQuoted(text, pos);
			if (end > pos) {
				pos = end;
				kind = SegmentKind::STRING;
			} else {
				pos++;
				kind = SegmentKind::PUNCTUATION;
			}
		} else if (c == ';') {
			pos++;
			kind = SegmentKind::TERMINATOR;
		} else if (IsWordByte(c)) {
			uint32_t codepoint;
			auto length = DecodeCodepoint(text, pos, codepoint);
			if (IsDanda(codepoint)) {
				// "।" ends a sentence, and a statement
				pos += length;
				kind = SegmentKind::TERMINATOR;
			} else {
				while (pos < size && IsWordByte(text[pos])) {
					length = DecodeCodepoint(text, pos, codepoint);
					if (IsDanda(codepoint)) {
						break;
					}
					pos += length;
				}
				kind = SegmentKind::WORD;
			}
		} else if (c == ':' && pos + 1 < size && text[pos + 1] == ':') {
			pos += 2;
			kind = SegmentKind::PUNCTUATION;
		} else {
			pos++;
			kind = SegmentKind::PUNCTUATION;
		}
		segments.push_back(Segment {kind, start, pos - start});
	}
	return segments;
}

//===--------------------------------------------------------------------===//
// Statement translation
//===--------------------------------------------------------------------===//
//! What we know about a significant (non-space, non-comment) segment while walking a statement
struct Token {
	idx_t segment;
	SegmentKind kind;
	string text;
	//! Upper-case SQL keyword this token stands for ("" for native identifiers, strings, punctuation).
	//! For a rewritten word this is the (last) SQL keyword; for an ASCII word it is the word itself.
	string keyword;
	//! Whether this token can be the name of a column
	bool identifier_like = false;
	//! Whether the word was rewritten, and to what
	bool rewritten = false;
	string replacement;
};

bool IsPunctuation(const Token &token, const char *text) {
	return token.kind == SegmentKind::PUNCTUATION && token.text == text;
}

bool KeywordIsOneOf(const Token &token, std::initializer_list<const char *> keywords) {
	if (token.keyword.empty()) {
		return false;
	}
	for (auto keyword : keywords) {
		if (token.keyword == keyword) {
			return true;
		}
	}
	return false;
}

string LastWordUpper(const string &sql) {
	auto space = sql.find_last_of(' ');
	return StringUtil::Upper(space == string::npos ? sql : sql.substr(space + 1));
}

class StatementTranslator {
public:
	StatementTranslator(const Translator::Dictionary &dictionary_p, const string &text_p,
	                    const vector<Segment> &segments_p, idx_t begin, idx_t end)
	    : dictionary(dictionary_p) {
		for (idx_t i = begin; i < end; i++) {
			auto &segment = segments_p[i];
			if (segment.kind == SegmentKind::SPACE || segment.kind == SegmentKind::COMMENT) {
				continue;
			}
			Token token;
			token.segment = i;
			token.kind = segment.kind;
			token.text = text_p.substr(segment.start, segment.length);
			tokens.push_back(std::move(token));
		}
	}

	//! Fills in "rewritten" / "replacement" of every token
	void Translate() {
		bool at_start = true;
		for (idx_t i = 0; i < tokens.size(); i++) {
			auto &token = tokens[i];
			switch (token.kind) {
			case SegmentKind::PUNCTUATION:
				if (token.text == "(") {
					cast_parentheses.push_back(i > 0 && KeywordIsOneOf(tokens[i - 1], {"CAST", "TRY_CAST"}));
				} else if (token.text == ")" && !cast_parentheses.empty()) {
					cast_parentheses.pop_back();
				}
				break;
			case SegmentKind::QUOTED_IDENTIFIER:
				token.identifier_like = true;
				break;
			case SegmentKind::TERMINATOR:
				if (token.text != ";") {
					token.rewritten = true;
					token.replacement = ";";
				}
				break;
			case SegmentKind::WORD:
				TranslateWord(i, at_start);
				break;
			default:
				break;
			}
			if (!KeywordIsOneOf(token, {"EXPLAIN", "ANALYZE"})) {
				at_start = false;
			}
		}
	}

	vector<Token> tokens;

private:
	void TranslateWord(idx_t index, bool at_start) {
		auto &token = tokens[index];
		if (IsAsciiDigit(token.text[0])) {
			// a number
			return;
		}
		bool ascii = !HasNonAscii(token.text, 0, token.text.size());
		if (!ascii && TryConvertNumber(token.text, token.replacement)) {
			// १२३ -> 123
			token.rewritten = true;
			return;
		}
		// in a qualified name (कर्मचारी.नाम) a word is a name; only a method call (नाम.लंबाई()) can follow a dot
		bool after_dot = index > 0 && IsPunctuation(tokens[index - 1], ".");
		bool before_dot = index + 1 < tokens.size() && IsPunctuation(tokens[index + 1], ".");
		if (!before_dot && (!ascii || dictionary.has_ascii_words)) {
			auto candidates = dictionary.Find(Translator::NormalizeWord(token.text));
			if (candidates) {
				for (auto &candidate : *candidates) {
					if (after_dot && candidate.rule != KeywordRule::BEFORE_PAREN) {
						continue;
					}
					if (!RuleApplies(candidate.rule, index, at_start)) {
						continue;
					}
					token.rewritten = true;
					token.replacement = candidate.sql;
					if (candidate.sql == "IN" && FollowsInsert(index)) {
						// most languages use one word for "in" and "into"
						token.replacement = "INTO";
					}
					token.keyword = LastWordUpper(token.replacement);
					return;
				}
			}
		}
		if (!ascii) {
			// a table, column or function name written in a native script
			token.identifier_like = true;
			return;
		}
		// English: remember which keyword it is, the rules of the words around it depend on that
		token.keyword = StringUtil::Upper(token.text);
		auto category = Parser::IsKeyword(StringUtil::Lower(token.text));
		token.identifier_like =
		    category != KeywordCategory::KEYWORD_RESERVED && category != KeywordCategory::KEYWORD_TYPE_FUNC;
	}

	bool RuleApplies(KeywordRule rule, idx_t index, bool at_start) const {
		switch (rule) {
		case KeywordRule::ALWAYS:
			return true;
		case KeywordRule::BEFORE_PAREN:
			return index + 1 < tokens.size() && IsPunctuation(tokens[index + 1], "(");
		case KeywordRule::BEFORE_BY:
			return index + 1 < tokens.size() && MeansBy(tokens[index + 1]);
		case KeywordRule::TYPE_NAME:
			return IsTypePosition(index);
		case KeywordRule::AT_START:
			// also as a table source:  ... FROM (SHOW TABLES)
			return at_start || (index >= 2 && IsPunctuation(tokens[index - 1], "(") &&
			                    KeywordIsOneOf(tokens[index - 2], {"FROM", "JOIN"}));
		case KeywordRule::OBJECT:
			return index > 0 && KeywordIsOneOf(tokens[index - 1],
			                                   {"CREATE", "DROP", "ALTER", "REPLACE", "TEMPORARY", "TEMP", "UNIQUE",
			                                    "TRUNCATE", "ADD", "RENAME", "SHOW", "DESCRIBE", "MATERIALIZED",
			                                    "RECURSIVE", "ALL", "ATTACH", "DETACH"});
		default:
			return false;
		}
	}

	//! Looks ahead: is the (not yet translated) token the keyword BY?
	bool MeansBy(const Token &token) const {
		if (token.kind != SegmentKind::WORD) {
			return false;
		}
		if (StringUtil::CIEquals(token.text, "by")) {
			return true;
		}
		auto candidates = dictionary.Find(Translator::NormalizeWord(token.text));
		if (!candidates) {
			return false;
		}
		for (auto &candidate : *candidates) {
			if (candidate.rule == KeywordRule::ALWAYS && candidate.sql == "BY") {
				return true;
			}
		}
		return false;
	}

	//! A data type is expected ...
	bool IsTypePosition(idx_t index) const {
		if (index == 0) {
			return false;
		}
		auto &previous = tokens[index - 1];
		// ... after a cast operator:  x::पूर्णांक
		if (IsPunctuation(previous, "::")) {
			return true;
		}
		// ... inside CAST:  रूपांतर(x यथा पूर्णांक)
		if (KeywordIsOneOf(previous, {"AS"}) && !cast_parentheses.empty() && cast_parentheses.back()) {
			return true;
		}
		// ... in ALTER COLUMN x TYPE पूर्णांक
		if (KeywordIsOneOf(previous, {"TYPE"})) {
			return true;
		}
		// ... after a column name in a column list:  (नाम पाठ, आयु पूर्णांक)  or  ADD COLUMN आयु पूर्णांक
		if (!previous.identifier_like || index < 2) {
			return false;
		}
		auto &before = tokens[index - 2];
		return IsPunctuation(before, "(") || IsPunctuation(before, ",") || KeywordIsOneOf(before, {"COLUMN", "ADD"});
	}

	//! INSERT <here>  or  INSERT OR REPLACE <here>
	bool FollowsInsert(idx_t index) const {
		if (index >= 1 && KeywordIsOneOf(tokens[index - 1], {"INSERT"})) {
			return true;
		}
		return index >= 3 && KeywordIsOneOf(tokens[index - 1], {"REPLACE", "IGNORE"}) &&
		       KeywordIsOneOf(tokens[index - 2], {"OR"}) && KeywordIsOneOf(tokens[index - 3], {"INSERT"});
	}

private:
	const Translator::Dictionary &dictionary;
	//! One entry per open "(": does it belong to a CAST?
	vector<bool> cast_parentheses;
};

void ValidateWord(const string &word) {
	auto segments = SplitSegments(word);
	if (segments.size() != 1 || segments[0].kind != SegmentKind::WORD || IsAsciiDigit(word[0])) {
		throw InvalidInputException("BharatDB: \"%s\" cannot be a keyword - a keyword is a single word (use _ to "
		                            "join words, no spaces, quotes or punctuation)",
		                            word);
	}
	string number;
	if (TryConvertNumber(word, number)) {
		throw InvalidInputException("BharatDB: \"%s\" is a number and cannot be a keyword", word);
	}
}

string ValidateSQL(const string &sql_p) {
	auto sql = sql_p;
	StringUtil::Trim(sql);
	bool valid = !sql.empty() && !IsAsciiDigit(sql[0]);
	for (auto c : sql) {
		if (!IsAsciiByte(c) || !(IsWordByte(c) || c == ' ')) {
			valid = false;
		}
	}
	if (!valid) {
		throw InvalidInputException("BharatDB: \"%s\" is not a valid keyword target - expected SQL keywords or a "
		                            "function name, such as SELECT, ORDER BY or count",
		                            sql_p);
	}
	return sql;
}

} // namespace

//===--------------------------------------------------------------------===//
// TranslateResult
//===--------------------------------------------------------------------===//
idx_t TranslateResult::ToOriginalOffset(idx_t translated_offset) const {
	idx_t result = 0;
	// mappings are sorted by translated_start: find the last one that starts at or before the offset
	idx_t low = 0;
	idx_t high = mappings.size();
	while (low < high) {
		auto mid = low + (high - low) / 2;
		if (mappings[mid].translated_start <= translated_offset) {
			low = mid + 1;
		} else {
			high = mid;
		}
	}
	if (low == 0) {
		return result;
	}
	auto &mapping = mappings[low - 1];
	result = mapping.original_start;
	if (mapping.verbatim) {
		result += translated_offset - mapping.translated_start;
	}
	return result;
}

//===--------------------------------------------------------------------===//
// Dictionary
//===--------------------------------------------------------------------===//
const vector<Translator::Candidate> *Translator::Dictionary::Find(const string &word) const {
	auto entry = words.find(word);
	if (entry == words.end() || entry->second.empty()) {
		return nullptr;
	}
	return &entry->second;
}

string Translator::NormalizeWord(const string &word) {
	if (!HasNonAscii(word, 0, word.size())) {
		return StringUtil::Lower(word);
	}
	// NFC brings the two spellings of nukta letters (क़ as one codepoint or as क + ़) together
	string normalized;
	auto nfc = Utf8Proc::Normalize(word.c_str(), word.size());
	if (nfc) {
		normalized = nfc;
		free(nfc);
	} else {
		normalized = word;
	}
	string result;
	result.reserve(normalized.size());
	idx_t pos = 0;
	while (pos < normalized.size()) {
		uint32_t codepoint;
		auto length = DecodeCodepoint(normalized, pos, codepoint);
		if (codepoint == ZERO_WIDTH_JOINER || codepoint == ZERO_WIDTH_NON_JOINER) {
			// keyboards insert these to shape conjuncts; they do not change the word
		} else if (length == 1) {
			result += StringUtil::CharacterToLower(normalized[pos]);
		} else {
			result.append(normalized, pos, length);
		}
		pos += length;
	}
	return result;
}

//===--------------------------------------------------------------------===//
// Translator
//===--------------------------------------------------------------------===//
Translator::Translator() {
	auto result = make_shared_ptr<Dictionary>();
	for (auto &entry : BuiltinKeywords()) {
		auto &candidates = result->words[NormalizeWord(entry.word)];
		bool known = false;
		for (auto &candidate : candidates) {
			// languages that share a script share words: the first table that defines a word wins
			known = known || candidate.rule == entry.rule;
		}
		if (!known) {
			candidates.push_back(Candidate {entry.sql, entry.rule});
		}
		result->entries.push_back(entry);
	}
	dictionary = std::move(result);
}

shared_ptr<const Translator::Dictionary> Translator::GetDictionary() const {
	lock_guard<mutex> guard(lock);
	return dictionary;
}

vector<KeywordEntry> Translator::ListKeywords() const {
	return GetDictionary()->entries;
}

void Translator::AddKeyword(const string &word, const string &sql_p, KeywordRule rule) {
	ValidateWord(word);
	auto sql = ValidateSQL(sql_p);
	auto normalized = NormalizeWord(word);

	lock_guard<mutex> guard(lock);
	// copy on write: queries that are being translated keep the dictionary they started with
	auto result = make_shared_ptr<Dictionary>(*dictionary);
	auto &candidates = result->words[normalized];
	for (idx_t i = candidates.size(); i > 0; i--) {
		if (candidates[i - 1].rule == rule) {
			candidates.erase_at(i - 1);
		}
	}
	// custom keywords are tried first
	candidates.insert(candidates.begin(), Candidate {sql, rule});

	auto &entries = result->entries;
	for (idx_t i = entries.size(); i > 0; i--) {
		auto &entry = entries[i - 1];
		if (entry.rule == rule && NormalizeWord(entry.word) == normalized) {
			entries.erase_at(i - 1);
		}
	}
	KeywordEntry entry;
	entry.language = "custom";
	entry.word = word;
	entry.sql = sql;
	entry.rule = rule;
	entry.builtin = false;
	entries.push_back(std::move(entry));

	if (!HasNonAscii(word, 0, word.size())) {
		result->has_ascii_words = true;
	}
	dictionary = std::move(result);
}

bool Translator::RemoveKeyword(const string &word) {
	auto normalized = NormalizeWord(word);

	lock_guard<mutex> guard(lock);
	if (!dictionary->Find(normalized)) {
		return false;
	}
	auto result = make_shared_ptr<Dictionary>(*dictionary);
	result->words.erase(normalized);
	auto &entries = result->entries;
	for (idx_t i = entries.size(); i > 0; i--) {
		if (NormalizeWord(entries[i - 1].word) == normalized) {
			entries.erase_at(i - 1);
		}
	}
	dictionary = std::move(result);
	return true;
}

TranslateResult Translator::Translate(const string &query) const {
	TranslateResult result;
	if (!HasNonAscii(query, 0, query.size())) {
		// plain ASCII: nothing for us to do (unless ASCII keywords were added, see below)
		auto current = GetDictionary();
		if (!current->has_ascii_words) {
			result.sql = query;
			return result;
		}
	}
	auto current = GetDictionary();
	auto segments = SplitSegments(query);
	result.sql.reserve(query.size());

	idx_t statement_begin = 0;
	while (statement_begin < segments.size()) {
		// a statement runs up to and including its terminator
		idx_t statement_end = statement_begin;
		while (statement_end < segments.size() && segments[statement_end].kind != SegmentKind::TERMINATOR) {
			statement_end++;
		}
		if (statement_end < segments.size()) {
			statement_end++;
		}

		// BharatDB only touches statements whose first word is written in a native script
		// (or, once ASCII keywords were added by the user, is one of those keywords)
		bool translate = false;
		for (idx_t i = statement_begin; i < statement_end; i++) {
			auto &segment = segments[i];
			if (segment.kind != SegmentKind::WORD) {
				continue;
			}
			if (HasNonAscii(query, segment.start, segment.length)) {
				translate = true;
			} else if (current->has_ascii_words) {
				auto word = NormalizeWord(query.substr(segment.start, segment.length));
				translate = current->Find(word) != nullptr;
			}
			break;
		}

		unordered_map<idx_t, string> replacements;
		if (translate) {
			StatementTranslator statement(*current, query, segments, statement_begin, statement_end);
			statement.Translate();
			for (auto &token : statement.tokens) {
				if (token.rewritten) {
					replacements[token.segment] = std::move(token.replacement);
				}
			}
		}
		for (idx_t i = statement_begin; i < statement_end; i++) {
			auto &segment = segments[i];
			auto replacement = replacements.find(i);
			bool verbatim = replacement == replacements.end();
			result.mappings.push_back(TranslateResult::Mapping {result.sql.size(), segment.start, verbatim});
			if (verbatim) {
				result.sql.append(query, segment.start, segment.length);
			} else {
				result.sql += replacement->second;
				result.changed = true;
			}
		}
		statement_begin = statement_end;
	}
	return result;
}

} // namespace bharatdb
} // namespace duckdb
