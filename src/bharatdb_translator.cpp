//===----------------------------------------------------------------------===//
//                         BharatDB
//
// bharatdb_translator.cpp
//
// The translator works on text, not on a syntax tree:
//
//   1. split the input into segments (words, strings, quoted identifiers, comments, ...)
//   2. split the segments into statements
//   3. in statements that are written with native keywords
//        a. bring sentences in natural word order (verb last) into SQL's order
//        b. replace the words that are keywords where they stand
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
				                    previous.start + 1 == pos &&
				                    (text[previous.start] == 'e' || text[previous.start] == 'E');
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
	//! Position in the statement as it was written (INVALID_INDEX for a token we added)
	idx_t original_index = DConstants::INVALID_INDEX;
	//! Written directly behind the previous token, without a space in between
	bool glued = false;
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

//! The words an English SQL statement can start with. A statement that starts with one of them is
//! ordinary SQL and is never touched.
bool IsEnglishStatementStart(const string &word) {
	static const char *const STARTERS[] = {
	    "SELECT", "WITH",      "FROM",    "VALUES",  "TABLE",    "INSERT",     "UPDATE",  "DELETE",
	    "MERGE",  "TRUNCATE",  "CREATE",  "DROP",    "ALTER",    "COMMENT",    "SHOW",    "DESCRIBE",
	    "DESC",   "SUMMARIZE", "EXPLAIN", "ANALYZE", "VACUUM",   "CHECKPOINT", "FORCE",   "PRAGMA",
	    "SET",    "RESET",     "CALL",    "LOAD",    "INSTALL",  "ATTACH",     "DETACH",  "USE",
	    "COPY",   "EXPORT",    "IMPORT",  "PIVOT",   "UNPIVOT",  "PREPARE",    "EXECUTE", "DEALLOCATE",
	    "BEGIN",  "START",     "COMMIT",  "END",     "ROLLBACK", "ABORT",      "GRANT",   "REVOKE"};
	for (auto starter : STARTERS) {
		if (StringUtil::CIEquals(word, starter)) {
			return true;
		}
	}
	return false;
}

//! The SQL verbs. A sentence in natural word order has one of them somewhere behind its first word.
bool IsVerb(const string &sql) {
	for (auto verb : {"SELECT", "INSERT", "UPDATE", "SET", "DELETE", "CREATE", "DROP", "ALTER", "SHOW", "DESCRIBE"}) {
		if (sql == verb) {
			return true;
		}
	}
	return false;
}

//===--------------------------------------------------------------------===//
// StatementTranslator
//===--------------------------------------------------------------------===//
// Works on one statement, in two steps.
//
// 1. Word order. Indian languages put the verb last and the "from" / "in" behind the noun:
//
//        कर्मचारी से नाम चुनो जहाँ जन्म रिक्त नहीं है      (employees-from name select where birth null not is)
//
//    Reorder() recognises these sentence shapes and moves the tokens into SQL's order. A statement that
//    is already in SQL order ("चुनो नाम से कर्मचारी") starts with its verb and is left as it is.
//
// 2. Words. Translate() then replaces the words that are keywords where they stand.
class StatementTranslator {
public:
	StatementTranslator(const Translator::Dictionary &dictionary_p, const string &text_p,
	                    const vector<Segment> &segments_p, idx_t begin, idx_t end)
	    : dictionary(dictionary_p) {
		idx_t previous_segment = DConstants::INVALID_INDEX;
		for (idx_t i = begin; i < end; i++) {
			auto &segment = segments_p[i];
			if (segment.kind == SegmentKind::SPACE || segment.kind == SegmentKind::COMMENT) {
				continue;
			}
			Token token;
			token.segment = i;
			token.kind = segment.kind;
			token.text = text_p.substr(segment.start, segment.length);
			token.original_index = tokens.size();
			token.glued = previous_segment != DConstants::INVALID_INDEX && previous_segment + 1 == i;
			previous_segment = i;
			tokens.push_back(std::move(token));
		}
	}

	//! Brings the tokens into SQL order and fills in "rewritten" / "replacement" of every token
	void Translate() {
		Reorder();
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
				if (!token.rewritten) {
					TranslateWord(i, at_start);
				}
				break;
			default:
				break;
			}
			if (!KeywordIsOneOf(token, {"EXPLAIN", "ANALYZE"})) {
				at_start = false;
			}
		}
	}

	//! The tokens, in SQL order once Translate() ran
	vector<Token> tokens;
	//! Whether tokens were moved or dropped (the statement then has to be written out token by token)
	bool reordered = false;

private:
	//===--------------------------------------------------------------------===//
	// Step 1: word order
	//===--------------------------------------------------------------------===//
	//! One element of a statement at a given nesting level: a token, or a whole (...) group
	struct Item {
		//! The tokens of the item, in output order
		vector<idx_t> order;
		//! A single token, as opposed to a group in brackets
		bool single = true;
	};

	void Reorder() {
		auto count = tokens.size();
		idx_t body_end = count;
		if (body_end > 0 && tokens.back().kind == SegmentKind::TERMINATOR) {
			body_end--;
		}
		dropped.assign(count, false);
		bool any_dropped = false;
		for (idx_t i = 0; i < body_end; i++) {
			bool genitive = i + 1 < body_end && Means(tokens[i], {"OF"}, true) &&
			                Means(tokens[i + 1], {"BETWEEN", "LIKE", "ILIKE", "IN"}, true);
			if (IsFiller(i) || genitive) {
				// "करो" in "प्रवेश करो", "के" in "के बीच": says nothing SQL needs
				dropped[i] = true;
				any_dropped = true;
			}
		}
		MatchBrackets(body_end);

		auto items = NormalizeStatement(PostfixPredicates(BuildItems(0, body_end)));
		vector<idx_t> order;
		for (auto &item : items) {
			order.insert(order.end(), item.order.begin(), item.order.end());
		}
		for (idx_t i = body_end; i < count; i++) {
			order.push_back(i);
		}

		bool unchanged = !any_dropped && order.size() == count;
		for (idx_t i = 0; unchanged && i < order.size(); i++) {
			unchanged = order[i] == i;
		}
		if (unchanged) {
			return;
		}
		reordered = true;
		vector<Token> result;
		result.reserve(order.size());
		for (auto index : order) {
			result.push_back(std::move(tokens[index]));
		}
		tokens = std::move(result);
	}

	void MatchBrackets(idx_t end) {
		match.assign(tokens.size(), DConstants::INVALID_INDEX);
		vector<idx_t> open;
		for (idx_t i = 0; i < end; i++) {
			auto &token = tokens[i];
			if (token.kind != SegmentKind::PUNCTUATION) {
				continue;
			}
			if (token.text == "(" || token.text == "[" || token.text == "{") {
				open.push_back(i);
			} else if (token.text == ")" || token.text == "]" || token.text == "}") {
				if (!open.empty()) {
					match[open.back()] = i;
					open.pop_back();
				}
			}
		}
	}

	//! The items of a token range. Groups in parentheses are already in SQL order inside.
	vector<Item> BuildItems(idx_t begin, idx_t end) {
		vector<Item> items;
		for (idx_t i = begin; i < end; i++) {
			if (dropped[i]) {
				continue;
			}
			Item item;
			auto close = match[i];
			if (close == DConstants::INVALID_INDEX || close >= end) {
				item.order.push_back(i);
			} else if (tokens[i].text == "(") {
				// a sub-query, an argument list, a column list ...
				item.single = false;
				item.order.push_back(i);
				for (auto &inner : NormalizeQuery(PostfixPredicates(BuildItems(i + 1, close)))) {
					item.order.insert(item.order.end(), inner.order.begin(), inner.order.end());
				}
				item.order.push_back(close);
				i = close;
			} else {
				// [list] or {struct}: left alone
				item.single = false;
				for (idx_t k = i; k <= close; k++) {
					if (!dropped[k]) {
						item.order.push_back(k);
					}
				}
				i = close;
			}
			items.push_back(std::move(item));
		}
		return items;
	}

	static void Append(vector<Item> &target, const vector<Item> &source, idx_t begin, idx_t end) {
		for (idx_t i = begin; i < end && i < source.size(); i++) {
			target.push_back(source[i]);
		}
	}

	const Token *Word(const Item &item) const {
		if (!item.single) {
			return nullptr;
		}
		auto &token = tokens[item.order[0]];
		return token.kind == SegmentKind::WORD ? &token : nullptr;
	}

	//! Can this item stand for one of the keywords (under any rule)?
	bool ItemMeans(const Item &item, std::initializer_list<const char *> keywords) const {
		auto word = Word(item);
		return word && Means(*word, keywords, true);
	}

	bool IsFiller(idx_t index) const {
		auto &token = tokens[index];
		if (token.kind != SegmentKind::WORD) {
			return false;
		}
		if ((index > 0 && IsPunctuation(tokens[index - 1], ".")) ||
		    (index + 1 < tokens.size() && IsPunctuation(tokens[index + 1], "."))) {
			return false;
		}
		auto candidates = dictionary.Find(Translator::NormalizeWord(token.text));
		return candidates && candidates->front().sql.empty();
	}

	bool IsGroup(const Item &item) const {
		return !item.single && tokens[item.order[0]].text == "(";
	}

	//! Names, numbers and literals: what can stand on either side of an operator
	bool IsOperand(const Item &item) const {
		if (!item.single) {
			return false;
		}
		auto &token = tokens[item.order[0]];
		if (token.kind == SegmentKind::STRING || token.kind == SegmentKind::QUOTED_IDENTIFIER) {
			return true;
		}
		if (token.kind != SegmentKind::WORD) {
			return false;
		}
		string number;
		if (IsAsciiDigit(token.text[0]) || TryConvertNumber(token.text, number)) {
			return true;
		}
		return dictionary.Find(Translator::NormalizeWord(token.text)) == nullptr;
	}

	//! Does an expression end before items[index]?
	bool IsBoundary(const vector<Item> &items, idx_t index) const {
		if (index >= items.size()) {
			return true;
		}
		auto &item = items[index];
		if (item.single && IsPunctuation(tokens[item.order[0]], ",")) {
			return true;
		}
		return ItemMeans(item,
		                 {"AND", "OR", "AS", "SELECT", "GROUP", "ORDER", "GROUP BY", "ORDER BY", "HAVING", "LIMIT",
		                  "OFFSET", "THEN", "ELSE", "END", "WHEN", "UNION", "INTERSECT", "EXCEPT", "RETURNING"});
	}

	void Force(idx_t index, const char *sql) {
		auto &token = tokens[index];
		token.rewritten = true;
		token.replacement = sql;
		token.keyword = sql;
	}

	//! A token that was not written but is needed: the "*" of "कर्मचारी से चुनो"
	Item AddToken(idx_t anchor, SegmentKind kind, const char *text) {
		Token token;
		token.segment = tokens[anchor].segment;
		token.kind = kind;
		token.text = text;
		if (kind == SegmentKind::WORD) {
			token.rewritten = true;
			token.replacement = text;
			token.keyword = text;
		}
		tokens.push_back(std::move(token));
		Item item;
		item.order.push_back(tokens.size() - 1);
		return item;
	}

	//! Tests that are spoken with the operator behind its operand:
	//!     x रिक्त [नहीं] है          x IS [NOT] NULL
	//!     x (१, २) में [नहीं] है      x [NOT] IN (1, 2)
	//!     x 'रा%' जैसा [नहीं] है     x [NOT] LIKE 'रा%'
	//!     x १ और ९ के बीच है       x BETWEEN 1 AND 9
	//! None of these word orders is valid SQL, so nothing written in SQL order is affected.
	vector<Item> PostfixPredicates(const vector<Item> &items) {
		vector<Item> result;
		auto size = items.size();
		// reads "[नहीं] [है]" at position "index", returns the position behind it
		auto read_tail = [&](idx_t index, bool &negated) {
			negated = index < size && ItemMeans(items[index], {"NOT"});
			if (negated) {
				index++;
			}
			if (index < size && ItemMeans(items[index], {"IS"})) {
				index++;
			}
			return index;
		};
		for (idx_t i = 0; i < size; i++) {
			auto &item = items[i];
			bool negated = false;
			if (i > 0 && ItemMeans(item, {"NULL", "TRUE", "FALSE"})) {
				idx_t is = i + 1;
				negated = is < size && ItemMeans(items[is], {"NOT"});
				if (negated) {
					is++;
				}
				if (is < size && ItemMeans(items[is], {"IS"}) &&
				    !(is + 1 < size && ItemMeans(items[is + 1], {"NULL", "NOT", "TRUE", "FALSE", "DISTINCT"}))) {
					result.push_back(items[is]);
					if (negated) {
						result.push_back(items[i + 1]);
					}
					result.push_back(item);
					i = is;
					continue;
				}
			}
			if (i > 0 && i + 1 < size &&
			    ((IsGroup(item) && ItemMeans(items[i + 1], {"IN"})) ||
			     (item.single && tokens[item.order[0]].kind == SegmentKind::STRING &&
			      ItemMeans(items[i + 1], {"LIKE", "ILIKE"})))) {
				auto end = read_tail(i + 2, negated);
				if (IsBoundary(items, end)) {
					if (negated) {
						result.push_back(items[i + 2]);
					}
					result.push_back(items[i + 1]);
					result.push_back(item);
					i = end - 1;
					continue;
				}
			}
			if (i > 0 && i + 3 < size && IsOperand(item) && ItemMeans(items[i + 1], {"AND"}) &&
			    IsOperand(items[i + 2]) && ItemMeans(items[i + 3], {"BETWEEN"})) {
				auto end = read_tail(i + 4, negated);
				if (IsBoundary(items, end)) {
					if (negated) {
						result.push_back(items[i + 4]);
					}
					result.push_back(items[i + 3]);
					Append(result, items, i, i + 3);
					i = end - 1;
					continue;
				}
			}
			if (ItemMeans(item, {"IS"}) && IsBoundary(items, i + 1)) {
				// a closing "है" ("वेतन > ५०००० है"): SQL has no use for it
				dropped[item.order[0]] = true;
				reordered = true;
				continue;
			}
			result.push_back(item);
		}
		return result;
	}

	//! A query, possibly several joined by UNION / INTERSECT / EXCEPT
	vector<Item> NormalizeQuery(const vector<Item> &items) {
		vector<Item> result;
		idx_t part_begin = 0;
		for (idx_t i = 0; i <= items.size(); i++) {
			bool at_end = i == items.size();
			if (!at_end) {
				if (!ItemMeans(items[i], {"UNION", "INTERSECT", "EXCEPT"})) {
					continue;
				}
				if (i > 0 && items[i - 1].single && IsPunctuation(tokens[items[i - 1].order[0]], "*")) {
					// SELECT * EXCEPT (column)
					continue;
				}
			}
			NormalizeSelect(items, part_begin, i, result);
			if (!at_end) {
				result.push_back(items[i]);
				if (i + 1 < items.size() && ItemMeans(items[i + 1], {"ALL", "DISTINCT"})) {
					result.push_back(items[++i]);
				}
			}
			part_begin = i + 1;
		}
		return result;
	}

	//!     <source> से <columns> चुनो <rest>    ->    चुनो <columns> से <source> <rest>
	//!     <source> के <columns> चुनो <rest>    (the same, said with "of")
	void NormalizeSelect(const vector<Item> &items, idx_t begin, idx_t end, vector<Item> &result) {
		if (NormalizeFreeOrder(items, begin, end, result)) {
			return;
		}
		idx_t verb = end;
		for (idx_t i = begin; i < end; i++) {
			if (ItemMeans(items[i], {"SELECT"})) {
				verb = i;
				break;
			}
		}
		if (verb == end || verb == begin || ItemMeans(items[begin], {"FROM", "WITH", "SHOW", "DESCRIBE"})) {
			// no verb, or the verb comes first: SQL order, or not a query at all
			Append(result, items, begin, end);
			return;
		}
		idx_t from = verb;
		for (idx_t i = begin + 1; i < verb; i++) {
			if (ItemMeans(items[i], {"FROM", "OF"})) {
				// "कर्मचारी से नाम" or "कर्मचारी के नाम"
				from = i;
				Force(items[i].order[0], "FROM");
				break;
			}
		}
		result.push_back(items[verb]);
		if (from == verb) {
			// nothing to select from: "१ + १ चुनो"
			Append(result, items, begin, verb);
		} else {
			if (from + 1 == verb) {
				// "कर्मचारी से चुनो": everything
				result.push_back(AddToken(items[verb].order[0], SegmentKind::PUNCTUATION, "*"));
			} else if (from + 2 == verb && ItemMeans(items[from + 1], {"ALL"})) {
				// "कर्मचारी से सब चुनो"
				Force(items[from + 1].order[0], "*");
				tokens[items[from + 1].order[0]].keyword.clear();
				result.push_back(items[from + 1]);
			} else {
				Append(result, items, from + 1, verb);
			}
			result.push_back(items[from]);
			Append(result, items, begin, from);
		}
		Append(result, items, verb + 1, end);
	}

	//===--------------------------------------------------------------------===//
	// Sanskrit: free word order
	//===--------------------------------------------------------------------===//
	// In Sanskrit the role of a word is carried by its ending, not by its place in the sentence. The
	// ending -तः ("from", the तसिल् suffix: ग्रामतः = from the village) marks the table of a query:
	//
	//     कर्मचारीतः नाम चिनु यत्र आयु > ३०
	//     यत्र आयु > ३० चिनु नाम कर्मचारीतः
	//     नाम चिनु क्रमेण आयु कर्मचारीतः यत्र आयु > ३० सीमा ५
	//
	// all say the same thing. The parts of the query may come in any order:
	//   * the verb (चिनु)
	//   * the table, with -तः
	//   * the clauses, each behind its own word: यत्र (where), वर्गशः (group by), येषु (having),
	//     क्रमेण (order by), सीमा (limit), त्यक्त्वा (offset)
	//   * everything else: the columns to select
	// Inside an expression the order of course stays what it is: "आयु > ३०" is not "३० > आयु".

	//! चिनु, वृणु, चिनोतु
	bool IsSanskritSelect(const Item &item) const {
		auto word = Word(item);
		if (!word || word->rewritten) {
			return false;
		}
		auto candidates = dictionary.Find(Translator::NormalizeWord(word->text));
		if (!candidates) {
			return false;
		}
		for (auto &candidate : *candidates) {
			if (candidate.sql == "SELECT" && candidate.language == "sa") {
				return true;
			}
		}
		return false;
	}

	//! A name with the ending -तः
	bool IsSourceWord(const Item &item) const {
		static const string SUFFIX = "तः";
		auto word = Word(item);
		if (!word || word->rewritten) {
			return false;
		}
		auto &text = word->text;
		return text.size() > SUFFIX.size() && text.compare(text.size() - SUFFIX.size(), SUFFIX.size(), SUFFIX) == 0 &&
		       !dictionary.Find(Translator::NormalizeWord(text));
	}

	//! कर्मचारीतः  or  कोष.कर्मचारीतः: returns the position of the word with the ending
	idx_t SourceEnd(const vector<Item> &items, idx_t index, idx_t end) const {
		while (index + 2 < end && items[index].single && items[index + 1].single &&
		       IsPunctuation(tokens[items[index + 1].order[0]], ".") &&
		       (tokens[items[index].order[0]].kind == SegmentKind::WORD ||
		        tokens[items[index].order[0]].kind == SegmentKind::QUOTED_IDENTIFIER)) {
			index += 2;
		}
		return index < end && IsSourceWord(items[index]) ? index : DConstants::INVALID_INDEX;
	}

	//! Takes the ending off: what is left is the name of the table
	void StripSource(const Item &item) {
		auto &token = tokens[item.order[0]];
		token.rewritten = true;
		token.replacement = token.text.substr(0, token.text.size() - string("तः").size());
		token.keyword.clear();
		token.identifier_like = true;
	}

	//! The clause a word opens, in the order SQL wants the clauses (-1: none)
	int ClauseRank(const vector<Item> &items, idx_t index, idx_t end, idx_t &length) const {
		static const char *const CLAUSES[] = {"WHERE", "GROUP BY", "HAVING", "QUALIFY", "ORDER BY", "LIMIT", "OFFSET"};
		length = 1;
		for (int rank = 0; rank < 7; rank++) {
			if (ItemMeans(items[index], {CLAUSES[rank]})) {
				return rank;
			}
		}
		if (index + 1 < end && ItemMeans(items[index + 1], {"BY"})) {
			length = 2;
			if (ItemMeans(items[index], {"GROUP"})) {
				return 1;
			}
			if (ItemMeans(items[index], {"ORDER"})) {
				return 4;
			}
		}
		return -1;
	}

	bool IsJoinWord(const vector<Item> &items, idx_t index, idx_t end) const {
		if (ItemMeans(items[index], {"JOIN", "INNER", "OUTER", "CROSS", "NATURAL", "FULL"})) {
			return true;
		}
		// left(...) and right(...) are functions too
		return ItemMeans(items[index], {"LEFT", "RIGHT"}) && !(index + 1 < end && IsGroup(items[index + 1]));
	}

	bool IsEnglishKeyword(const Token &token) const {
		if (token.kind != SegmentKind::WORD || HasNonAscii(token.text, 0, token.text.size())) {
			return false;
		}
		auto category = Parser::IsKeyword(StringUtil::Lower(token.text));
		return category != KeywordCategory::KEYWORD_NONE && category != KeywordCategory::KEYWORD_UNRESERVED;
	}

	//! Can an expression end with this item?
	bool EndsOperand(const Item &item) const {
		if (!item.single) {
			return true;
		}
		if (ItemMeans(item, {"NULL", "TRUE", "FALSE", "ASC", "DESC", "FIRST", "LAST", "END"})) {
			return true;
		}
		return IsOperand(item) && !IsEnglishKeyword(tokens[item.order[0]]);
	}

	//! Can an expression start with this item? Only names and function calls count: two of those in a
	//! row ("... आयु > ३० नाम ...") mean that one expression has ended and something else begins.
	bool StartsOperand(const vector<Item> &items, idx_t index, idx_t end) const {
		auto &item = items[index];
		if (!item.single) {
			return false;
		}
		auto &token = tokens[item.order[0]];
		if (token.kind == SegmentKind::QUOTED_IDENTIFIER) {
			return true;
		}
		string number;
		if (token.kind != SegmentKind::WORD || token.rewritten || IsAsciiDigit(token.text[0]) ||
		    TryConvertNumber(token.text, number) || IsEnglishKeyword(token) || ItemMeans(item, {"NULLS"})) {
			return false;
		}
		auto candidates = dictionary.Find(Translator::NormalizeWord(token.text));
		if (!candidates) {
			return true;
		}
		if (index + 1 < end && IsGroup(items[index + 1])) {
			for (auto &candidate : *candidates) {
				if (candidate.rule == KeywordRule::BEFORE_PAREN) {
					return true;
				}
			}
		}
		return false;
	}

	bool NormalizeFreeOrder(const vector<Item> &items, idx_t begin, idx_t end, vector<Item> &result) {
		idx_t verb = end;
		bool has_source = false;
		for (idx_t i = begin; i < end; i++) {
			if (IsSanskritSelect(items[i])) {
				if (verb != end) {
					return false;
				}
				verb = i;
			} else if (ItemMeans(items[i], {"SELECT", "FROM"})) {
				// a second verb, or the table is given with a word of its own: not this kind of sentence
				return false;
			}
			has_source = has_source || IsSourceWord(items[i]);
		}
		if (verb == end || !has_source) {
			return false;
		}
		auto anchor = items[verb].order[0];
		auto is_comma = [&](const Item &item) {
			return item.single && IsPunctuation(tokens[item.order[0]], ",");
		};

		vector<Item> distinct, columns, sources, joins;
		vector<Item> clauses[7];
		bool new_run = true;
		idx_t i = begin;
		while (i < end) {
			idx_t length;
			if (i == verb) {
				i++;
				new_run = true;
				continue;
			}
			auto source_end = SourceEnd(items, i, end);
			auto rank = ClauseRank(items, i, end, length);
			bool is_join = IsJoinWord(items, i, end);
			if (source_end == DConstants::INVALID_INDEX && rank < 0 && !is_join) {
				// neither marked nor behind a clause word: something to select
				if (ItemMeans(items[i], {"DISTINCT"})) {
					distinct.push_back(items[i]);
				} else if (new_run && is_comma(items[i])) {
					// the comma is added below
				} else {
					if (new_run && !columns.empty() && !is_comma(columns.back())) {
						columns.push_back(AddToken(anchor, SegmentKind::PUNCTUATION, ","));
					}
					columns.push_back(items[i]);
					new_run = false;
				}
				i++;
				continue;
			}
			new_run = true;
			if (source_end != DConstants::INVALID_INDEX) {
				if (!sources.empty()) {
					sources.push_back(AddToken(anchor, SegmentKind::PUNCTUATION, ","));
				}
				StripSource(items[source_end]);
				Append(sources, items, i, source_end + 1);
				i = source_end + 1;
				if (i + 1 < end && ItemMeans(items[i], {"AS"})) {
					// कर्मचारीतः इति क
					Append(sources, items, i, i + 2);
					i += 2;
				}
				continue;
			}
			// a clause: runs up to the next clause, the verb, the table, or the end of its expression
			auto &target = is_join ? joins : clauses[rank];
			idx_t k = i + (is_join ? 1 : length);
			while (is_join && k < end && IsJoinWord(items, k, end)) {
				k++;
			}
			auto body = k;
			bool condition = !is_join;
			for (; k < end; k++) {
				idx_t ignored;
				if (k == verb || ClauseRank(items, k, end, ignored) >= 0 || IsJoinWord(items, k, end)) {
					break;
				}
				if (!is_join && SourceEnd(items, k, end) != DConstants::INVALID_INDEX) {
					break;
				}
				if (condition && k > body && EndsOperand(items[k - 1]) && StartsOperand(items, k, end)) {
					break;
				}
				if (is_join && IsSourceWord(items[k])) {
					StripSource(items[k]);
				}
				condition = condition || ItemMeans(items[k], {"ON", "USING"});
			}
			Append(target, items, i, k);
			i = k;
		}
		while (!columns.empty() && is_comma(columns.back())) {
			columns.pop_back();
		}

		result.push_back(items[verb]);
		Append(result, distinct, 0, distinct.size());
		if (columns.empty()) {
			result.push_back(AddToken(anchor, SegmentKind::PUNCTUATION, "*"));
		} else if (columns.size() == 1 && ItemMeans(columns[0], {"ALL"})) {
			// सर्वम्: everything
			Force(columns[0].order[0], "*");
			tokens[columns[0].order[0]].keyword.clear();
			result.push_back(columns[0]);
		} else {
			Append(result, columns, 0, columns.size());
		}
		result.push_back(AddToken(anchor, SegmentKind::WORD, "FROM"));
		Append(result, sources, 0, sources.size());
		Append(result, joins, 0, joins.size());
		for (auto &clause : clauses) {
			Append(result, clause, 0, clause.size());
		}
		return true;
	}

	//! In a statement written in SQL order: where the query starts that it may contain
	idx_t EmbeddedQueryStart(const vector<Item> &items) const {
		auto size = items.size();
		if (ItemMeans(items[0], {"SELECT", "FROM", "VALUES"})) {
			return 0;
		}
		if (ItemMeans(items[0], {"CREATE"})) {
			// CREATE TABLE t AS <query>
			auto as = FindFirst(items, 1, size, {"AS"});
			return as < size ? as + 1 : size;
		}
		if (ItemMeans(items[0], {"INSERT"})) {
			// INSERT [OR REPLACE] INTO t [(columns)] <query>
			idx_t i = 1;
			if (i < size && ItemMeans(items[i], {"OR"})) {
				i += 2;
			}
			if (i >= size || !ItemMeans(items[i], {"IN", "INTO"})) {
				return size;
			}
			i += 2;
			while (i + 1 < size && items[i].single && IsPunctuation(tokens[items[i].order[0]], ".")) {
				i += 2;
			}
			if (i < size && IsGroup(items[i])) {
				i++;
			}
			return MinValue<idx_t>(i, size);
		}
		return size;
	}

	//! "तालिका हटाओ": removing a table is DROP, removing rows is DELETE; most languages say both the same way
	void DeleteOrDrop(const vector<Item> &items) {
		for (idx_t i = 0; i < items.size(); i++) {
			auto word = Word(items[i]);
			if (!word || word->rewritten || !HasNonAscii(word->text, 0, word->text.size()) ||
			    !ItemMeans(items[i], {"DELETE"})) {
				continue;
			}
			auto is_kind = [&](idx_t k) {
				return ItemMeans(items[k], {"TABLE", "VIEW", "INDEX", "SCHEMA", "DATABASE", "SEQUENCE", "MACRO"});
			};
			bool drop = false;
			if (i == 0) {
				drop = items.size() > 2 && is_kind(1) && !ItemMeans(items[2], {"FROM", "WHERE"});
			} else {
				drop = i >= 2 && is_kind(i - 1);
			}
			if (drop) {
				Force(items[i].order[0], "DROP");
			}
			return;
		}
	}

	//! Is this the first word of a statement written in SQL order?
	bool IsStatementStart(const Item &item) const {
		auto word = Word(item);
		if (!word) {
			return false;
		}
		if (word->rewritten) {
			return IsVerb(word->keyword);
		}
		if (IsEnglishStatementStart(word->text)) {
			return true;
		}
		auto candidates = dictionary.Find(Translator::NormalizeWord(word->text));
		if (!candidates) {
			return false;
		}
		for (auto &candidate : *candidates) {
			bool starts = IsVerb(candidate.sql);
			for (auto keyword :
			     {"WITH", "EXPLAIN", "ANALYZE", "BEGIN", "COMMIT", "ROLLBACK", "USE", "TRUNCATE", "FROM", "VALUES"}) {
				starts = starts || candidate.sql == keyword;
			}
			if (starts && RuleApplies(candidate.rule, item.order[0], true)) {
				return true;
			}
		}
		return false;
	}

	//! Only names, no expressions
	bool AllNames(const vector<Item> &items, idx_t begin, idx_t end) const {
		for (idx_t i = begin; i < end; i++) {
			if (!items[i].single) {
				return false;
			}
			auto &token = tokens[items[i].order[0]];
			if (token.kind != SegmentKind::WORD && token.kind != SegmentKind::QUOTED_IDENTIFIER &&
			    !IsPunctuation(token, ".")) {
				return false;
			}
		}
		return true;
	}

	idx_t FindFirst(const vector<Item> &items, idx_t begin, idx_t end,
	                std::initializer_list<const char *> keywords) const {
		for (idx_t i = begin; i < end && i < items.size(); i++) {
			if (ItemMeans(items[i], keywords)) {
				return i;
			}
		}
		return items.size();
	}

	//! Returns where the statement proper starts behind "WITH name AS (...), name AS (...)", or 0
	idx_t SkipCommonTableExpressions(const vector<Item> &items) const {
		idx_t i = 1;
		if (i < items.size() && ItemMeans(items[i], {"RECURSIVE"})) {
			i++;
		}
		while (i < items.size()) {
			// name [(columns)] AS [[NOT] MATERIALIZED] (query)
			i++;
			if (i < items.size() && IsGroup(items[i])) {
				i++;
			}
			if (i >= items.size() || !ItemMeans(items[i], {"AS"})) {
				return 0;
			}
			i++;
			while (i < items.size() && ItemMeans(items[i], {"NOT", "MATERIALIZED"})) {
				i++;
			}
			if (i >= items.size() || !IsGroup(items[i])) {
				return 0;
			}
			i++;
			if (i < items.size() && items[i].single && IsPunctuation(tokens[items[i].order[0]], ",")) {
				i++;
				continue;
			}
			return i < items.size() ? i : 0;
		}
		return 0;
	}

	//! A whole statement. Sentences that end in their verb are turned around:
	//!     T में ... प्रवेश            INSERT INTO T ...
	//!     T में a = 1 बदलो ...        UPDATE T SET a = 1 ...
	//!     T से हटाओ ...               DELETE FROM T ...
	//!     T तालिका बनाओ ...           CREATE TABLE T ...
	//!     तालिकाएँ दिखाओ               SHOW TABLES
	//!     T से a, b चुनो ...          SELECT a, b FROM T ...
	vector<Item> NormalizeStatement(const vector<Item> &items) {
		auto size = items.size();
		if (size == 0) {
			return items;
		}
		// what follows WITH ... or EXPLAIN is a statement of its own
		idx_t prefix = 0;
		if (ItemMeans(items[0], {"WITH"})) {
			prefix = SkipCommonTableExpressions(items);
		} else if (ItemMeans(items[0], {"EXPLAIN"})) {
			prefix = size > 1 && ItemMeans(items[1], {"ANALYZE"}) ? 2 : 1;
		}
		if (prefix > 0 && prefix < size) {
			vector<Item> result(items.begin(), items.begin() + NumericCast<int64_t>(prefix));
			vector<Item> rest(items.begin() + NumericCast<int64_t>(prefix), items.end());
			for (auto &item : NormalizeStatement(rest)) {
				result.push_back(std::move(item));
			}
			return result;
		}
		DeleteOrDrop(items);
		vector<Item> result;
		if (IsStatementStart(items[0])) {
			// SQL order; a query inside it may still be written the natural way
			auto query = EmbeddedQueryStart(items);
			Append(result, items, 0, query);
			if (query < size) {
				vector<Item> rest(items.begin() + NumericCast<int64_t>(query), items.end());
				for (auto &item : NormalizeQuery(rest)) {
					result.push_back(std::move(item));
				}
			}
			return result;
		}

		auto last = size - 1;
		auto select = FindFirst(items, 0, size, {"SELECT"});

		if (last >= 2 && ItemMeans(items[last], {"INSERT"})) {
			auto into = FindFirst(items, 1, last, {"IN", "INTO", "SELECT", "WHERE"});
			if (into < last && ItemMeans(items[into], {"IN", "INTO"})) {
				result.push_back(items[last]);
				result.push_back(items[into]);
				Append(result, items, 0, into);
				vector<Item> source(items.begin() + NumericCast<int64_t>(into + 1),
				                    items.begin() + NumericCast<int64_t>(last));
				for (auto &item : NormalizeQuery(source)) {
					result.push_back(std::move(item));
				}
				return result;
			}
		}
		if (select == size && last >= 1 && ItemMeans(items[last], {"SHOW", "DESCRIBE"}) && AllNames(items, 0, last)) {
			result.push_back(items[last]);
			for (idx_t i = 0; i < last; i++) {
				// "कर्मचारी का वर्णन": the "of" has no place in SQL
				if (!ItemMeans(items[i], {"OF"})) {
					result.push_back(items[i]);
				}
			}
			return result;
		}
		auto change = FindFirst(items, 1, select, {"UPDATE", "SET"});
		if (change < select) {
			auto in = FindFirst(items, 1, change, {"IN"});
			if (in < change) {
				// one of the two words is there (बदलो or रखो), the "में" becomes the other one
				bool is_update = ItemMeans(items[change], {"UPDATE"});
				Force(items[in].order[0], is_update ? "SET" : "UPDATE");
				result.push_back(is_update ? items[change] : items[in]);
				Append(result, items, 0, in);
				result.push_back(is_update ? items[in] : items[change]);
				Append(result, items, in + 1, change);
				Append(result, items, change + 1, size);
				return result;
			}
		}
		auto remove = FindFirst(items, 1, select, {"DELETE"});
		if (remove < select) {
			auto from = remove >= 2 && ItemMeans(items[remove - 1], {"FROM"}) ? remove - 1
			                                                                  : FindFirst(items, 1, remove, {"FROM"});
			if (from < remove && (from + 1 == remove || remove == last)) {
				result.push_back(items[remove]);
				result.push_back(items[from]);
				Append(result, items, 0, from);
				Append(result, items, from + 1, remove);
				Append(result, items, remove + 1, size);
				return result;
			}
		}
		auto define = FindFirst(items, 1, select, {"CREATE", "DROP", "ALTER", "TRUNCATE"});
		if (define < select && AllNames(items, 0, define)) {
			// "कर्मचारी तालिका": the kind of object is said behind its name
			idx_t kind = define;
			while (kind > 0 && ItemMeans(items[kind - 1], {"TABLE", "VIEW", "INDEX", "SCHEMA", "DATABASE", "SEQUENCE",
			                                               "MACRO", "TEMPORARY", "UNIQUE"})) {
				kind--;
			}
			result.push_back(items[define]);
			Append(result, items, kind, define);
			Append(result, items, 0, kind);
			if (define + 1 < size && ItemMeans(items[define + 1], {"AS"})) {
				result.push_back(items[define + 1]);
				vector<Item> query(items.begin() + NumericCast<int64_t>(define + 2), items.end());
				for (auto &item : NormalizeQuery(query)) {
					result.push_back(std::move(item));
				}
			} else {
				Append(result, items, define + 1, size);
			}
			return result;
		}
		return NormalizeQuery(items);
	}

	//===--------------------------------------------------------------------===//
	// Step 2: words
	//===--------------------------------------------------------------------===//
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
					if (candidate.sql.empty() || !RuleApplies(candidate.rule, index, at_start)) {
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
			return index + 1 < tokens.size() && Means(tokens[index + 1], {"BY"});
		case KeywordRule::BEFORE_INTO:
			return IsInsertPosition(index);
		case KeywordRule::TYPE_NAME:
			return IsTypePosition(index);
		case KeywordRule::AT_START:
			// also as a table source:  ... FROM (SHOW TABLES)
			return at_start || (index >= 2 && IsPunctuation(tokens[index - 1], "(") &&
			                    KeywordIsOneOf(tokens[index - 2], {"FROM", "JOIN"}));
		case KeywordRule::OBJECT:
			return index > 0 &&
			       KeywordIsOneOf(tokens[index - 1], {"CREATE", "DROP", "ALTER", "REPLACE", "TEMPORARY", "TEMP",
			                                          "UNIQUE", "TRUNCATE", "ADD", "RENAME", "SHOW", "DESCRIBE",
			                                          "MATERIALIZED", "RECURSIVE", "ALL", "ATTACH", "DETACH"});
		default:
			return false;
		}
	}

	//! Looks ahead: does the (not yet translated) token stand for one of these keywords?
	//! Unless "any_rule" is set only words that are keywords wherever they stand count.
	bool Means(const Token &token, std::initializer_list<const char *> keywords, bool any_rule = false) const {
		if (token.kind != SegmentKind::WORD) {
			return false;
		}
		if (token.rewritten) {
			// decided while reordering
			return KeywordIsOneOf(token, keywords);
		}
		auto candidates = dictionary.Find(Translator::NormalizeWord(token.text));
		for (auto keyword : keywords) {
			if (StringUtil::CIEquals(token.text, keyword)) {
				return true;
			}
			if (!candidates) {
				continue;
			}
			for (auto &candidate : *candidates) {
				if ((any_rule || candidate.rule == KeywordRule::ALWAYS) && candidate.sql == keyword) {
					return true;
				}
			}
		}
		return false;
	}

	//! INSERT is followed by INTO and a table name, or by OR REPLACE / OR IGNORE. A column that happens to
	//! have the same name is followed by something else:  प्रवेश में (1, 2)  is "प्रवेश IN (1, 2)".
	bool IsInsertPosition(idx_t index) const {
		if (index + 2 >= tokens.size()) {
			return false;
		}
		auto &next = tokens[index + 1];
		auto &after = tokens[index + 2];
		if (Means(next, {"IN", "INTO"})) {
			return !IsPunctuation(after, "(");
		}
		return Means(next, {"OR"}) && Means(after, {"REPLACE", "IGNORE"});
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
	//! Reorder(): tokens that are left out, and the closing bracket of every opening one
	vector<bool> dropped;
	vector<idx_t> match;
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
			candidates.push_back(Candidate {entry.sql, entry.rule, entry.language});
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
	candidates.insert(candidates.begin(), Candidate {sql, rule, "custom"});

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
	auto current = GetDictionary();
	if (!HasNonAscii(query, 0, query.size()) && !current->has_ascii_words) {
		// plain ASCII: nothing for us to do
		result.sql = query;
		return result;
	}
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

		// Is this statement ours?
		//  * yes, if its first word is written in a native script
		//  * no, if it starts like an English SQL statement: existing SQL must keep its meaning
		//  * otherwise (it starts with a name, "users से name चुनो") only if a native verb follows
		bool translate = false;
		bool first_word = true;
		for (idx_t i = statement_begin; i < statement_end; i++) {
			auto &segment = segments[i];
			if (segment.kind != SegmentKind::WORD) {
				continue;
			}
			auto word = query.substr(segment.start, segment.length);
			auto candidates = current->Find(NormalizeWord(word));
			if (first_word) {
				first_word = false;
				if (HasNonAscii(word, 0, word.size()) || candidates) {
					translate = true;
					break;
				}
				if (IsEnglishStatementStart(word)) {
					break;
				}
				continue;
			}
			if (candidates) {
				for (auto &candidate : *candidates) {
					translate = translate || IsVerb(candidate.sql);
				}
			}
			if (translate) {
				break;
			}
		}

		if (!translate) {
			for (idx_t i = statement_begin; i < statement_end; i++) {
				auto &segment = segments[i];
				result.mappings.push_back(TranslateResult::Mapping {result.sql.size(), segment.start, true});
				result.sql.append(query, segment.start, segment.length);
			}
			statement_begin = statement_end;
			continue;
		}

		StatementTranslator statement(*current, query, segments, statement_begin, statement_end);
		statement.Translate();
		if (statement.reordered) {
			// words changed places: write the statement out token by token.
			// Whitespace and comments in front of it are kept, those inside it are not.
			for (idx_t i = statement_begin; i < statement_end; i++) {
				auto &segment = segments[i];
				if (segment.kind != SegmentKind::SPACE && segment.kind != SegmentKind::COMMENT) {
					break;
				}
				result.mappings.push_back(TranslateResult::Mapping {result.sql.size(), segment.start, true});
				result.sql.append(query, segment.start, segment.length);
			}
			const Token *previous = nullptr;
			for (auto &token : statement.tokens) {
				// tokens that were written together and still follow each other stay together (१.५, t.x, f(x))
				bool together = previous && token.glued && token.original_index != DConstants::INVALID_INDEX &&
				                previous->original_index != DConstants::INVALID_INDEX &&
				                token.original_index == previous->original_index + 1;
				bool tight = previous && (IsPunctuation(token, ",") || IsPunctuation(token, ")") ||
				                          (IsPunctuation(*previous, "(") && !token.glued));
				if (previous && !together && !tight) {
					result.sql += ' ';
				}
				result.mappings.push_back(
				    TranslateResult::Mapping {result.sql.size(), segments[token.segment].start, !token.rewritten});
				result.sql += token.rewritten ? token.replacement : token.text;
				previous = &token;
			}
			result.changed = true;
		} else {
			// the usual case: only words were replaced, everything else is copied as it is
			unordered_map<idx_t, string> replacements;
			for (auto &token : statement.tokens) {
				if (token.rewritten) {
					replacements[token.segment] = std::move(token.replacement);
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
		}
		statement_begin = statement_end;
	}
	return result;
}

} // namespace bharatdb
} // namespace duckdb
