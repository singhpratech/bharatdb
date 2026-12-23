# BharatDB · भारतDB

**Write DuckDB queries in Indian languages.**

BharatDB is a [DuckDB](https://duckdb.org) extension. Load it and SQL can be written with Hindi,
Marathi, Sanskrit, Punjabi, Gujarati, Bengali, Tamil, Telugu, Kannada, Malayalam or Odia keywords,
each in its own script, with native digits:

```sql
LOAD bharatdb;

बनाओ तालिका कर्मचारी (आईडी पूर्णांक प्राथमिक कुंजी, नाम पाठ, विभाग पाठ, वेतन दशमलव(10,2));

डालो में कर्मचारी मान (१, 'राम', 'बिक्री', ५००००), (२, 'सीता', 'तकनीक', ७५०००), (३, 'मोहन', 'तकनीक', ६००००);

चुनो विभाग, गिनती(*) उर्फ कुल, औसत(वेतन) उर्फ औसत_वेतन
से कर्मचारी
जहाँ वेतन > ४००००
समूह द्वारा विभाग
क्रम द्वारा औसत_वेतन घटते;
```

```
┌─────────┬───────┬──────────┐
│  विभाग   │  कुल   │ औसत_वेतन │
├─────────┼───────┼──────────┤
│ तकनीक   │     2 │  67500.0 │
│ बिक्री    │     1 │  50000.0 │
└─────────┴───────┴──────────┘
```

Built for **DuckDB v2.0.1** (the current release). Ordinary SQL keeps working exactly as before.

## Languages

All eleven are active at the same time - there is no language switch, and they can be mixed.

| | Language | Script | `SELECT name FROM t WHERE x > 5 ORDER BY x DESC` |
|---|---|---|---|
| hi | Hindi · हिन्दी | Devanagari | `चुनो नाम से t जहाँ x > ५ क्रम द्वारा x घटते` |
| mr | Marathi · मराठी | Devanagari | `निवडा नाव मधून t जेथे x > ५ क्रम नुसार x उतरत्या` |
| sa | Sanskrit · संस्कृतम् | Devanagari | `चिनु नाम सकाशात् t यत्र x > ५ क्रमेण x अवरोहि` |
| pa | Punjabi · ਪੰਜਾਬੀ | Gurmukhi | `ਚੁਣੋ ਨਾਮ ਤੋਂ t ਜਿੱਥੇ x > ੫ ਕ੍ਰਮ ਦੁਆਰਾ x ਘਟਦੇ` |
| gu | Gujarati · ગુજરાતી | Gujarati | `પસંદ નામ માંથી t જ્યાં x > ૫ ક્રમ દ્વારા x ઉતરતા` |
| bn | Bengali · বাংলা | Bengali | `নির্বাচন নাম থেকে t যেখানে x > ৫ ক্রম অনুসারে x অবরোহী` |
| ta | Tamil · தமிழ் | Tamil | `தேர்ந்தெடு பெயர் இருந்து t எங்கே x > ௫ வரிசை படி x இறங்கு` |
| te | Telugu · తెలుగు | Telugu | `ఎంచుకో పేరు నుండి t ఎక్కడ x > ౫ క్రమం ద్వారా x అవరోహణ` |
| kn | Kannada · ಕನ್ನಡ | Kannada | `ಆಯ್ಕೆ ಹೆಸರು ಇಂದ t ಎಲ್ಲಿ x > ೫ ಕ್ರಮ ಪ್ರಕಾರ x ಇಳಿಕೆ` |
| ml | Malayalam · മലയാളം | Malayalam | `തിരഞ്ഞെടുക്കുക പേര് നിന്ന് t എവിടെ x > ൫ ക്രമം പ്രകാരം x അവരോഹണ` |
| or | Odia · ଓଡ଼ିଆ | Odia | `ବାଛ ନାମ ଠାରୁ t ଯେଉଁଠି x > ୫ କ୍ରମ ଅନୁସାରେ x ଅବରୋହୀ` |

Every word, per language, with its synonyms: **[docs/KEYWORDS.md](docs/KEYWORDS.md)**, or ask the
database:

```sql
SELECT * FROM bharatdb_languages();
SELECT word, sql, rule FROM bharatdb_keywords() WHERE language_code = 'ta';
```

> **A note on the translations.** Hindi is the most complete table (about 190 words covering
> queries, joins, windows, DDL, transactions and common functions). The other ten cover everyday SQL
> (100-140 words each) and are a first edition: they were written carefully but have not yet been
> reviewed by native speakers of each language. Improvements are a one-line change in
> [`src/bharatdb_keywords.cpp`](src/bharatdb_keywords.cpp) - and until then, any word can be added
> or changed at runtime with `bharatdb_add_keyword` (see below).

## How it reads a query

BharatDB changes the **words**, not the **grammar**. The word order stays the order of SQL, so
anything DuckDB can express can be written, and everything learned here carries over to SQL:

| Hindi | SQL |
|---|---|
| `चुनो … से … जहाँ … और / या / नहीं` | `SELECT … FROM … WHERE … AND / OR / NOT` |
| `समूह द्वारा … जिनमें …` | `GROUP BY … HAVING …` |
| `क्रम द्वारा … आरोही / घटते  सीमा १० छोड़कर ५` | `ORDER BY … ASC / DESC  LIMIT 10 OFFSET 5` |
| `बायाँ जोड़ो … पर …` | `LEFT JOIN … ON …` |
| `x है नहीं रिक्त`, `x में (१, २)`, `x बीच १ और ९`, `x जैसा 'रा%'` | `x IS NOT NULL`, `x IN (1, 2)`, `x BETWEEN 1 AND 9`, `x LIKE 'रा%'` |
| `दशा जब … तब … अन्यथा … अंत` | `CASE WHEN … THEN … ELSE … END` |
| `डालो में t मान (…)` | `INSERT INTO t VALUES (…)` |
| `बदलो t रखो x = १ जहाँ …` | `UPDATE t SET x = 1 WHERE …` |
| `हटाओ से t जहाँ …` | `DELETE FROM t WHERE …` |
| `बनाओ तालिका t (नाम पाठ, आयु पूर्णांक)` | `CREATE TABLE t (नाम VARCHAR, आयु INTEGER)` |
| `गिनती(*)`, `योग(x)`, `औसत(x)`, `अधिकतम(x)`, `न्यूनतम(x)` | `count(*)`, `sum(x)`, `avg(x)`, `max(x)`, `min(x)` |
| `दिखाओ तालिकाएँ`, `वर्णन t`, `समझाओ चुनो …` | `SHOW TABLES`, `DESCRIBE t`, `EXPLAIN SELECT …` |

Also understood:

* **Native digits** in every script: `१२३`, `௧௨௩`, `૧૨૩`, `১২৩` … are the number 123.
* **The danda** `।` ends a statement, like `;`.
* **English keywords** may be mixed into a native statement: `चुनो नाम FROM कर्मचारी`.
* Spelling variants are one word: `जहाँ` / `जहां`, and letters with a nukta typed either way.

To see what a query becomes:

```sql
SELECT bharatdb_translate('चुनो नाम से कर्मचारी जहाँ वेतन > ५०००० सीमा ५');
-- SELECT नाम FROM कर्मचारी WHERE वेतन > 50000 LIMIT 5
```

### Your names stay your names

Tables and columns in Indian languages are common, and many good column names are also SQL words
in translation (`समय` is *time*, `गिनती` is *count*, `क्रम` is *order*). BharatDB is careful not to
take those words away from you:

1. **A statement is only rewritten when its first word is in an Indian script.** A statement that
   starts with `SELECT`, `INSERT`, `WITH` … is passed to DuckDB untouched, whatever it contains.
   Loading BharatDB cannot change the meaning of existing SQL.
2. **Strings, quoted identifiers and comments are never touched.**
3. **Most nouns are keywords only where SQL expects that keyword:**

   | Kind | Examples | Keyword only … |
   |---|---|---|
   | functions, `VALUES` | `गिनती`, `योग`, `औसत`, `मान` | when followed by `(` |
   | `GROUP` / `ORDER` / `PARTITION` | `समूह`, `क्रम`, `विभाजन` | when followed by `द्वारा` (BY) |
   | data types | `पाठ`, `समय`, `दिनांक`, `पूर्णांक` | in a column definition, after `::`, in `CAST(… AS …)` |
   | objects | `तालिका`, `दृश्य`, `स्तंभ` | after `बनाओ`, `गिराओ`, `सुधारो` … |
   | statement verbs | `दिखाओ`, `वर्णन`, `बनाओ`, `आरंभ` | as the first word of a statement |

   So this works, and each word is a column in one place and SQL in another:

   ```sql
   बनाओ तालिका घटनाएँ (समय समय, दिनांक दिनांक, गिनती पूर्णांक);
   चुनो समय, गिनती, गिनती(*) से घटनाएँ समूह द्वारा समय, गिनती क्रम द्वारा समय;
   ```

4. The remaining words (`से`, `जहाँ`, `और`, `सीमा`, `अंत` …) are reserved inside native statements.
   To use one as a name, quote it - `चुनो "सीमा" से t` - or free it:
   `SELECT bharatdb_remove_keyword('सीमा')`.

### Errors

A syntax error points at the place in the query you wrote and shows the SQL it was read as:

```
चुनो नाम सेे कर्मचारी;

Parser Error: syntax error at or near "कर्मचारी"

BharatDB translated the query to this SQL:
SELECT नाम सेे कर्मचारी;
```

Other errors (unknown table, type mismatch …) are DuckDB's own messages, in English.

## Functions

| Function | |
|---|---|
| `bharatdb_translate(query)` · `अनुवाद(query)` | the SQL a query is rewritten to |
| `bharatdb_languages()` | table: the supported languages |
| `bharatdb_keywords()` | table: every keyword - language, word, SQL, rule |
| `bharatdb_add_keyword(word, sql [, rule])` | add or redefine a keyword |
| `bharatdb_remove_keyword(word)` | stop treating a word as a keyword |

Custom keywords last until the database is closed, and apply to all connections of that database:

```sql
SELECT bharatdb_add_keyword('खोजो', 'SELECT');
SELECT bharatdb_add_keyword('क्रमानुसार', 'ORDER BY');        -- one word for two
SELECT bharatdb_add_keyword('जोड़फल', 'sum', 'before_paren');  -- rule: always, before_paren,
                                                              -- before_by, type_name, at_start, object
खोजो जोड़फल(वेतन) से कर्मचारी;
```

Romanised keywords can be added the same way (`bharatdb_add_keyword('chuno', 'SELECT')`); a
statement that starts with one is then treated like a native statement.

## Building and loading

Requirements: a C++17 compiler, CMake, make, git.

```sh
git clone --recurse-submodules https://github.com/singhpratech/bharatdb.git
cd bharatdb
OVERRIDE_GIT_DESCRIBE=v2.0.1 make release
```

(`OVERRIDE_GIT_DESCRIBE` is only needed when the `duckdb` submodule was cloned without tags.)

This produces

* `build/release/duckdb` - a DuckDB shell with BharatDB built in, and
* `build/release/extension/bharatdb/bharatdb.duckdb_extension` - the loadable extension, for any
  DuckDB v2.0.1 on the same platform (CLI, Python, Node, JDBC …).

The extension is not signed, so DuckDB has to be started with unsigned extensions allowed:

```sh
duckdb -unsigned
```
```sql
LOAD 'build/release/extension/bharatdb/bharatdb.duckdb_extension';
चुनो 'नमस्ते भारत';
```

```python
import duckdb
con = duckdb.connect(config={"allow_unsigned_extensions": "true"})
con.execute("LOAD 'build/release/extension/bharatdb/bharatdb.duckdb_extension'")
con.sql("चुनो १ + १ उर्फ योग").show()
```

`LOAD` has to run as its own call: DuckDB decides how to parse a piece of text before it runs any
of it, so `LOAD …; चुनो …` sent as one string is not understood.

### Tests

```sh
./build/release/test/unittest "test/*"
```

(`make test` does the same but needs Python 3.10 or newer.) The tests run a full workload - create,
insert, select, aggregate, update, delete, drop - in every language, and check the keyword tables
for words that would mean two things.

## How it works

DuckDB lets an extension offer a *parser override*. BharatDB's override

1. splits the text into words, strings, quoted identifiers, comments and punctuation,
2. for statements that start with a native-script word, replaces the words that are keywords in
   their context ([`src/bharatdb_translator.cpp`](src/bharatdb_translator.cpp)),
3. hands the resulting SQL text to DuckDB's own parser.

Queries without native keywords are declined after step 1, and DuckDB parses them as usual. There is
no second grammar and no second planner, so results, performance, views (stored as plain SQL) and
every DuckDB feature are the same as when writing SQL.

DuckDB consults parser overrides only when the setting `allow_parser_override_extension` is not
`default`, so loading BharatDB sets it to `fallback` ("ask the extension first, then parse
normally"). `SET allow_parser_override_extension = 'default'` turns BharatDB off again.

## Limits

* The grammar is SQL's: Indian languages put the verb last, BharatDB does not.
* Error messages other than the translation note are in English.
* Text inside quotes is data: `'४२'::पूर्णांक` fails just like `'forty-two'::INTEGER`. Write `४२`.
* A statement that starts with an English keyword is not rewritten, so `EXPLAIN चुनो …` or
  `CREATE VIEW v AS चुनो …` need their first word in the native language too
  (`समझाओ चुनो …`, `बनाओ दृश्य v उर्फ चुनो …`).
* In the DuckDB shell a statement is sent when a line ends with `;` - the danda is recognised by
  BharatDB, but the shell does not know it.
* Hindi, Marathi and Sanskrit share Devanagari and therefore one dictionary: a word cannot mean
  different things in two of them.

## Adding or improving a language

Each language is one block in [`src/bharatdb_keywords.cpp`](src/bharatdb_keywords.cpp):

```cpp
{"SELECT", "चुनो|चुनें|चुनिए"},   // SQL, then the words for it, separated by |
```

Add the block to `LANGUAGE_TABLES`, add a section to
[`test/sql/bharatdb_languages.test`](test/sql/bharatdb_languages.test), rebuild, and run
`scripts/generate_keyword_docs.sh` to refresh the reference. Any script works - a word is whatever
sits between spaces and punctuation.

## License

MIT - see [LICENSE](LICENSE). Based on the
[DuckDB extension template](https://github.com/duckdb/extension-template).
