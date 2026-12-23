//===----------------------------------------------------------------------===//
//                         BharatDB
//
// bharatdb_extension.cpp
//
// Write DuckDB queries in Indian languages:
//
//     चुनो नाम, वेतन से कर्मचारी जहाँ वेतन > ५०००० क्रम द्वारा वेतन घटते;
//
// The extension registers a parser override. A query that uses native keywords is rewritten to
// SQL text and handed to DuckDB's own parser, so everything DuckDB can do keeps working.
//===----------------------------------------------------------------------===//

#define DUCKDB_EXTENSION_MAIN

#include "bharatdb_extension.hpp"

#include "bharatdb_keywords.hpp"
#include "bharatdb_translator.hpp"

#include "duckdb.hpp"
#include "duckdb/common/exception.hpp"
#include "duckdb/common/exception/parser_exception.hpp"
#include "duckdb/common/string_util.hpp"
#include "duckdb/function/scalar_function.hpp"
#include "duckdb/function/table_function.hpp"
#include "duckdb/main/config.hpp"
#include "duckdb/main/settings.hpp"
#include "duckdb/parser/parser.hpp"
#include "duckdb/parser/parser_extension.hpp"
#include "duckdb/planner/expression/bound_function_expression.hpp"

namespace duckdb {

using bharatdb::KeywordEntry;
using bharatdb::KeywordRule;
using bharatdb::Translator;

//===--------------------------------------------------------------------===//
// Shared state: one translator per database instance
//===--------------------------------------------------------------------===//
struct BharatParserInfo : public ParserExtensionInfo {
	explicit BharatParserInfo(shared_ptr<Translator> translator_p) : translator(std::move(translator_p)) {
	}
	shared_ptr<Translator> translator;
};

struct BharatScalarInfo : public ScalarFunctionInfo {
	explicit BharatScalarInfo(shared_ptr<Translator> translator_p) : translator(std::move(translator_p)) {
	}
	shared_ptr<Translator> translator;
};

struct BharatTableInfo : public TableFunctionInfo {
	explicit BharatTableInfo(shared_ptr<Translator> translator_p) : translator(std::move(translator_p)) {
	}
	shared_ptr<Translator> translator;
};

static Translator &GetTranslator(ExpressionState &state) {
	auto &function = state.expr.Cast<BoundFunctionExpression>().Function();
	return *function.GetExtraFunctionInfo().Cast<BharatScalarInfo>().translator;
}

//===--------------------------------------------------------------------===//
// Parser override
//===--------------------------------------------------------------------===//
static ParserOverrideResult BharatParserOverride(ParserExtensionInfo *info, const string &query,
                                                 ParserOptions &options) {
	auto &translator = *info->Cast<BharatParserInfo>().translator;
	auto translation = translator.Translate(query);
	if (!translation.changed) {
		// ordinary SQL: let DuckDB handle it as if we were not here
		return ParserOverrideResult();
	}
	// parse the rewritten SQL with the regular parser (and make sure we are not asked again)
	ParserOptions inner_options = options;
	inner_options.parser_override_setting = AllowParserOverride::DEFAULT_OVERRIDE;
	Parser parser(inner_options);
	try {
		parser.ParseQuery(translation.sql);
	} catch (std::exception &ex) {
		ErrorData error(ex);
		if (error.Type() != ExceptionType::PARSER) {
			throw;
		}
		// point at the place in the query the user actually wrote
		optional_idx location;
		auto position = error.ExtraInfo().find("position");
		if (position != error.ExtraInfo().end()) {
			try {
				location = translation.ToOriginalOffset(std::stoull(position->second));
			} catch (std::exception &) {
				// no usable position
			}
		}
		throw ParserException::SyntaxError(
		    query, error.RawMessage() + "\n\nBharatDB translated the query to this SQL:\n" + translation.sql, location);
	}
	return ParserOverrideResult(std::move(parser.statements));
}

//===--------------------------------------------------------------------===//
// bharatdb_translate(query) -> the SQL a query is rewritten to
//===--------------------------------------------------------------------===//
static void BharatTranslateFunction(DataChunk &args, ExpressionState &state, Vector &result) {
	auto &translator = GetTranslator(state);
	UnaryExecutor::Execute<string_t, string_t>(args.data[0], result, args.size(), [&](string_t query) {
		return StringVector::AddString(result, translator.Translate(query.GetString()).sql);
	});
}

//===--------------------------------------------------------------------===//
// bharatdb_add_keyword(word, sql [, rule]) / bharatdb_remove_keyword(word)
//===--------------------------------------------------------------------===//
static void BharatAddKeywordFunction(DataChunk &args, ExpressionState &state, Vector &result) {
	auto &translator = GetTranslator(state);
	bool has_rule = args.ColumnCount() > 2;
	for (idx_t row = 0; row < args.size(); row++) {
		// NULL arguments never get here: DuckDB answers NULL for them without calling the function
		auto word = args.GetValue(0, row);
		auto sql = args.GetValue(1, row);
		auto target = sql.ToString();
		StringUtil::Trim(target);
		auto rule = bharatdb::DefaultRuleFor(target);
		if (has_rule) {
			auto rule_name = args.GetValue(2, row);
			if (!bharatdb::TryParseRule(rule_name.ToString(), rule)) {
				throw InvalidInputException("BharatDB: unknown keyword rule \"%s\" - expected one of always, "
				                            "before_paren, before_by, before_into, type_name, at_start, object",
				                            rule_name.ToString());
			}
		}
		translator.AddKeyword(word.ToString(), sql.ToString(), rule);
		result.SetValue(row, Value::BOOLEAN(true));
	}
}

static void BharatRemoveKeywordFunction(DataChunk &args, ExpressionState &state, Vector &result) {
	auto &translator = GetTranslator(state);
	for (idx_t row = 0; row < args.size(); row++) {
		result.SetValue(row, Value::BOOLEAN(translator.RemoveKeyword(args.GetValue(0, row).ToString())));
	}
}

//===--------------------------------------------------------------------===//
// bharatdb_keywords() / bharatdb_languages()
//===--------------------------------------------------------------------===//
struct BharatBindData : public TableFunctionData {
	explicit BharatBindData(shared_ptr<Translator> translator_p) : translator(std::move(translator_p)) {
	}
	shared_ptr<Translator> translator;
};

static unique_ptr<FunctionData> MakeBindData(TableFunctionBindInput &input) {
	return make_uniq<BharatBindData>(input.info->Cast<BharatTableInfo>().translator);
}

struct BharatKeywordsState : public GlobalTableFunctionState {
	vector<KeywordEntry> entries;
	idx_t offset = 0;
};

static unique_ptr<FunctionData> BharatKeywordsBind(ClientContext &context, TableFunctionBindInput &input,
                                                   vector<LogicalType> &return_types, vector<Identifier> &names) {
	for (auto name : {"language_code", "language", "script", "word", "sql", "rule"}) {
		names.emplace_back(name);
		return_types.emplace_back(LogicalType::VARCHAR);
	}
	names.emplace_back("builtin");
	return_types.emplace_back(LogicalType::BOOLEAN);
	return MakeBindData(input);
}

static unique_ptr<GlobalTableFunctionState> BharatKeywordsInit(ClientContext &context,
                                                               TableFunctionInitInput &input) {
	auto result = make_uniq<BharatKeywordsState>();
	result->entries = input.bind_data->Cast<BharatBindData>().translator->ListKeywords();
	return std::move(result);
}

static void BharatKeywordsFunction(ClientContext &context, TableFunctionInput &data_p, DataChunk &output) {
	auto &state = data_p.global_state->Cast<BharatKeywordsState>();
	idx_t count = 0;
	while (state.offset < state.entries.size() && count < STANDARD_VECTOR_SIZE) {
		auto &entry = state.entries[state.offset++];
		auto language = bharatdb::FindLanguage(entry.language);
		output.data[0].Append(Value(entry.language));
		output.data[1].Append(language ? Value(language->name) : Value("Custom"));
		output.data[2].Append(language ? Value(language->script) : Value(LogicalType::VARCHAR));
		output.data[3].Append(Value(entry.word));
		output.data[4].Append(Value(entry.sql));
		output.data[5].Append(Value(bharatdb::RuleName(entry.rule)));
		output.data[6].Append(Value::BOOLEAN(entry.builtin));
		count++;
	}
}

struct BharatLanguagesState : public GlobalTableFunctionState {
	vector<vector<Value>> rows;
	idx_t offset = 0;
};

static unique_ptr<FunctionData> BharatLanguagesBind(ClientContext &context, TableFunctionBindInput &input,
                                                    vector<LogicalType> &return_types, vector<Identifier> &names) {
	for (auto name : {"language_code", "language", "native_name", "script"}) {
		names.emplace_back(name);
		return_types.emplace_back(LogicalType::VARCHAR);
	}
	names.emplace_back("keywords");
	return_types.emplace_back(LogicalType::BIGINT);
	return MakeBindData(input);
}

static unique_ptr<GlobalTableFunctionState> BharatLanguagesInit(ClientContext &context,
                                                                TableFunctionInitInput &input) {
	auto result = make_uniq<BharatLanguagesState>();
	auto entries = input.bind_data->Cast<BharatBindData>().translator->ListKeywords();
	for (auto &language : bharatdb::Languages()) {
		int64_t keywords = 0;
		for (auto &entry : entries) {
			if (entry.language == language.code) {
				keywords++;
			}
		}
		result->rows.push_back({Value(language.code), Value(language.name), Value(language.native_name),
		                        Value(language.script), Value::BIGINT(keywords)});
	}
	return std::move(result);
}

static void BharatLanguagesFunction(ClientContext &context, TableFunctionInput &data_p, DataChunk &output) {
	auto &state = data_p.global_state->Cast<BharatLanguagesState>();
	idx_t count = 0;
	while (state.offset < state.rows.size() && count < STANDARD_VECTOR_SIZE) {
		auto &row = state.rows[state.offset++];
		for (idx_t column = 0; column < row.size(); column++) {
			output.data[column].Append(row[column]);
		}
		count++;
	}
}

//===--------------------------------------------------------------------===//
// Load
//===--------------------------------------------------------------------===//
static void LoadInternal(ExtensionLoader &loader) {
	auto &db = loader.GetDatabaseInstance();
	auto &config = DBConfig::GetConfig(db);
	auto translator = make_shared_ptr<Translator>();

	// the parser hook
	ParserExtension parser_extension;
	parser_extension.parser_override = BharatParserOverride;
	parser_extension.parser_info = make_shared_ptr<BharatParserInfo>(translator);
	ParserExtension::Register(config, std::move(parser_extension));

	// DuckDB only consults parser overrides when allow_parser_override_extension is not "default".
	// "fallback" means: ask the extension first and use the built-in parser when it declines, which
	// is what we do for every query that is not written with native keywords.
	if (Settings::Get<AllowParserOverrideExtensionSetting>(config) == AllowParserOverride::DEFAULT_OVERRIDE) {
		config.SetOptionByName("allow_parser_override_extension", Value("fallback"));
	}

	auto scalar_info = make_shared_ptr<BharatScalarInfo>(translator);
	auto table_info = make_shared_ptr<BharatTableInfo>(translator);

	// bharatdb_translate, also available as अनुवाद
	for (auto name : {"bharatdb_translate", "अनुवाद"}) {
		ScalarFunction translate(name, {LogicalType::VARCHAR}, LogicalType::VARCHAR, BharatTranslateFunction);
		translate.SetExtraFunctionInfo(scalar_info);
		// the result depends on the keywords that are registered at that moment
		translate.SetVolatile();
		loader.RegisterFunction(translate);
	}

	ScalarFunctionSet add_keyword("bharatdb_add_keyword");
	for (idx_t arguments = 2; arguments <= 3; arguments++) {
		ScalarFunction function(vector<LogicalType>(arguments, LogicalType::VARCHAR), LogicalType::BOOLEAN,
		                        BharatAddKeywordFunction);
		function.SetExtraFunctionInfo(scalar_info);
		function.SetVolatile();
		// rejects words that cannot be keywords
		function.SetFallible();
		add_keyword.AddFunction(function);
	}
	loader.RegisterFunction(add_keyword);

	ScalarFunction remove_keyword("bharatdb_remove_keyword", {LogicalType::VARCHAR}, LogicalType::BOOLEAN,
	                              BharatRemoveKeywordFunction);
	remove_keyword.SetExtraFunctionInfo(scalar_info);
	remove_keyword.SetVolatile();
	loader.RegisterFunction(remove_keyword);

	TableFunction keywords("bharatdb_keywords", {}, BharatKeywordsFunction, BharatKeywordsBind, BharatKeywordsInit);
	keywords.function_info = table_info;
	loader.RegisterFunction(keywords);

	TableFunction languages("bharatdb_languages", {}, BharatLanguagesFunction, BharatLanguagesBind,
	                        BharatLanguagesInit);
	languages.function_info = table_info;
	loader.RegisterFunction(languages);
}

void BharatdbExtension::Load(ExtensionLoader &loader) {
	LoadInternal(loader);
}

std::string BharatdbExtension::Name() {
	return "bharatdb";
}

std::string BharatdbExtension::Version() const {
#ifdef EXT_VERSION_BHARATDB
	return EXT_VERSION_BHARATDB;
#else
	return "";
#endif
}

} // namespace duckdb

extern "C" {

DUCKDB_CPP_EXTENSION_ENTRY(bharatdb, loader) {
	duckdb::LoadInternal(loader);
}
}
