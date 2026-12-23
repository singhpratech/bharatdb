//===----------------------------------------------------------------------===//
//                         BharatDB
//
// bharatdb_keywords.cpp
//
// The keyword tables. One block per language so that a native speaker can review
// or extend a language without reading the others.
//
// Conventions
//   * {"SQL", "word|synonym|synonym"}  -  synonyms are separated by '|'
//   * a word is a single token: use '_' to glue a phrase together (never a space)
//   * SQL written in lower case ("count") is a function name
//   * the SQL side may hold two keywords ("ORDER BY") when one native word says both
//   * an empty SQL side marks a filler word: it is dropped ("करो" in "प्रवेश करो")
//   * word order is not decided here: bharatdb_translator.cpp accepts both the order of SQL
//     ("चुनो नाम से कर्मचारी") and the natural, verb-last order ("कर्मचारी से नाम चुनो")
//   * languages that share a script (Hindi / Marathi / Sanskrit) share one dictionary,
//     so a word must never mean two different things in two of them
//     (test/sql/bharatdb_keywords.test checks this)
//===----------------------------------------------------------------------===//

#include "bharatdb_keywords.hpp"

#include "duckdb/common/string_util.hpp"

namespace duckdb {
namespace bharatdb {

namespace {

struct RawKeyword {
	const char *sql;
	const char *words;
};

//===--------------------------------------------------------------------===//
// हिन्दी - Hindi (Devanagari)
//===--------------------------------------------------------------------===//
const RawKeyword HINDI[] = {
    // said for the sake of the sentence ("प्रवेश करो"), means nothing to SQL and is left out
    {"", "करो|करें|कीजिए"},
    // "of": the table of a query ("कर्मचारी के नाम चुनो"); left out in "के बीच", "के जैसा", "के भीतर"
    {"OF", "का|के|की"},
    // query
    {"SELECT", "चुनो|चुनें|चुनिए"},
    {"FROM", "से"},
    {"WHERE", "जहाँ|जहां"},
    {"AND", "और|तथा|एवं"},
    {"OR", "या|अथवा"},
    {"NOT", "नहीं"},
    {"AS", "उर्फ|यथा"},
    {"DISTINCT", "विशिष्ट|भिन्न"},
    {"ALL", "सभी|सब"},
    {"GROUP", "समूह"},
    {"ORDER", "क्रम"},
    {"PARTITION", "विभाजन"},
    {"BY", "द्वारा"},
    // one word for two: "in order of", "grouped by"
    {"ORDER BY", "क्रमानुसार"},
    {"GROUP BY", "समूहानुसार|वर्गानुसार"},
    {"HAVING", "जिनमें|जिसमें"},
    {"ASC", "आरोही|बढ़ते"},
    {"DESC", "अवरोही|घटते"},
    {"NULLS", "रिक्तियाँ|रिक्तियां"},
    {"FIRST", "प्रथम"},
    {"LAST", "अंतिम"},
    {"LIMIT", "सीमा"},
    {"OFFSET", "छोड़कर|ऑफसेट"},
    {"JOIN", "जोड़ो|जोड़ें|जोड़"},
    {"INNER", "आंतरिक|भीतरी"},
    {"LEFT", "बायाँ|बायां|बाएँ|बाएं"},
    {"RIGHT", "दायाँ|दायां|दाएँ|दाएं"},
    {"FULL", "पूर्ण|पूरा"},
    {"OUTER", "बाहरी|बाह्य"},
    {"CROSS", "क्रॉस"},
    {"NATURAL", "स्वाभाविक"},
    {"ON", "पर"},
    {"USING", "प्रयोग"},
    {"UNION", "संघ"},
    {"INTERSECT", "प्रतिच्छेद"},
    {"EXCEPT", "सिवाय|अपवाद"},
    {"IN", "में|भीतर"},
    {"INTO", "अंदर"},
    {"IS", "है"},
    {"NULL", "रिक्त|खाली"},
    {"LIKE", "जैसा|समान"},
    {"ILIKE", "मिलताजुलता"},
    {"BETWEEN", "बीच|मध्य"},
    {"EXISTS", "मौजूद|विद्यमान"},
    {"ANY", "कोई"},
    {"CASE", "दशा|प्रकरण"},
    {"WHEN", "जब"},
    {"THEN", "तब|तो"},
    {"ELSE", "अन्यथा|वरना"},
    {"END", "अंत|समाप्त"},
    {"TRUE", "सत्य|सच"},
    {"FALSE", "असत्य|झूठ"},
    {"WITH", "सहित|साथ"},
    {"RECURSIVE", "पुनरावर्ती"},
    {"OVER", "ऊपर"},
    // data changes
    {"INSERT", "प्रवेश"},
    {"VALUES", "मान|मूल्य"},
    {"UPDATE", "बदलो|बदलें|अद्यतन"},
    {"SET", "रखो|रखें"},
    {"DELETE", "हटाओ|हटाएं|मिटाओ"},
    {"TRUNCATE", "खालीकरो"},
    {"RETURNING", "लौटाओ"},
    // definitions
    {"CREATE", "बनाओ|बनाएं|रचो"},
    {"TABLE", "तालिका|सारणी"},
    {"VIEW", "दृश्य"},
    {"INDEX", "सूचकांक|अनुक्रमणिका"},
    {"SCHEMA", "स्कीमा"},
    {"DATABASE", "डेटाबेस"},
    {"SEQUENCE", "अनुक्रम"},
    {"MACRO", "मैक्रो"},
    {"DROP", "गिराओ|त्यागो"},
    {"ALTER", "सुधारो|संशोधित"},
    {"ADD", "शामिल"},
    {"COLUMN", "स्तंभ|कॉलम"},
    {"RENAME", "पुनर्नाम|नामबदलो"},
    {"TO", "को"},
    {"IF", "यदि|अगर"},
    {"REPLACE", "प्रतिस्थापित"},
    {"TEMPORARY", "अस्थायी"},
    {"PRIMARY", "प्राथमिक"},
    {"KEY", "कुंजी"},
    {"FOREIGN", "विदेशी"},
    {"REFERENCES", "संदर्भित"},
    {"UNIQUE", "अद्वितीय|अनन्य"},
    {"DEFAULT", "पूर्वनिर्धारित|डिफ़ॉल्ट"},
    {"CHECK", "जाँचो|जांचो"},
    {"CASCADE", "सोपानी"},
    // utility
    {"SHOW", "दिखाओ|दिखाएं"},
    {"DESCRIBE", "वर्णन|बताओ"},
    {"EXPLAIN", "समझाओ|व्याख्या"},
    {"ANALYZE", "विश्लेषण"},
    {"TABLES", "तालिकाएँ|तालिकाएं|सारणियाँ|सारणियां"},
    {"BEGIN", "आरंभ|शुरू"},
    {"COMMIT", "पक्का|प्रतिबद्ध"},
    {"ROLLBACK", "वापस|पूर्ववत"},
    {"USE", "उपयोग"},
    // types
    {"INTEGER", "पूर्णांक"},
    {"BIGINT", "दीर्घपूर्णांक|बड़ा_पूर्णांक"},
    {"VARCHAR", "पाठ|अक्षरमाला"},
    {"DOUBLE", "वास्तविक"},
    {"DECIMAL", "दशमलव"},
    {"BOOLEAN", "बूलियन|तार्किक"},
    {"DATE", "दिनांक|तिथि|तारीख"},
    {"TIME", "समय"},
    {"TIMESTAMP", "समयमुहर|कालमुद्रा"},
    // functions
    {"count", "गिनती|गणना"},
    {"sum", "योग|कुल"},
    {"avg", "औसत"},
    {"max", "अधिकतम"},
    {"min", "न्यूनतम"},
    {"upper", "बड़े_अक्षर"},
    {"lower", "छोटे_अक्षर"},
    {"length", "लंबाई|लम्बाई"},
    {"round", "पूर्णांकन|गोल"},
    {"abs", "निरपेक्ष"},
    {"coalesce", "विकल्प"},
    {"concat", "संयोजन"},
    {"now", "अभी"},
    {"CAST", "रूपांतर|परिवर्तित"},
};

//===--------------------------------------------------------------------===//
// मराठी - Marathi (Devanagari)
//===--------------------------------------------------------------------===//
const RawKeyword MARATHI[] = {
    // said for the sake of the sentence ("प्रवेश करो"), means nothing to SQL and is left out
    {"", "करा"},
    {"SELECT", "निवडा|निवड"},
    {"FROM", "मधून|पासून|कडून"},
    {"WHERE", "जेथे|जिथे"},
    {"AND", "आणि"},
    {"OR", "किंवा"},
    {"NOT", "नाही"},
    {"AS", "म्हणून"},
    {"DISTINCT", "वेगळे|विभिन्न"},
    {"ALL", "सर्व"},
    {"GROUP", "गट"},
    {"ORDER", "क्रम"},
    {"BY", "नुसार|द्वारे"},
    {"HAVING", "ज्यांमध्ये|ज्यात"},
    {"ASC", "चढत्या|चढता"},
    {"DESC", "उतरत्या|उतरता"},
    {"LIMIT", "मर्यादा"},
    {"OFFSET", "वगळून"},
    {"JOIN", "जोडा"},
    {"INNER", "आतील|अंतर्गत"},
    {"LEFT", "डावा|डावे"},
    {"RIGHT", "उजवा|उजवे"},
    {"FULL", "संपूर्ण"},
    {"OUTER", "बाहेरील"},
    {"ON", "वर"},
    {"UNION", "संघ|एकत्र"},
    {"IN", "मध्ये|आत"},
    {"IS", "आहे"},
    {"NULL", "रिकामे|रिक्त"},
    {"LIKE", "सारखे|सारखा"},
    {"BETWEEN", "दरम्यान"},
    {"EXISTS", "अस्तित्वात"},
    {"CASE", "प्रकरण"},
    {"WHEN", "जेव्हा"},
    {"THEN", "तेव्हा|तर"},
    {"ELSE", "अन्यथा|नाहीतर"},
    {"END", "शेवट|समाप्त"},
    {"TRUE", "खरे|सत्य"},
    {"FALSE", "खोटे|असत्य"},
    {"WITH", "सह|सोबत"},
    {"INSERT", "घाला|टाका"},
    {"VALUES", "मूल्ये"},
    {"UPDATE", "अद्ययावत|बदला"},
    {"SET", "ठेवा"},
    {"DELETE", "हटवा|काढा"},
    {"CREATE", "बनवा|निर्माण"},
    {"TABLE", "सारणी|तक्ता"},
    {"VIEW", "दृश्य"},
    {"DROP", "पाडा|वगळा"},
    {"ALTER", "सुधारा"},
    {"ADD", "समाविष्ट"},
    {"COLUMN", "स्तंभ|रकाना"},
    {"IF", "जर"},
    {"PRIMARY", "प्राथमिक"},
    {"KEY", "किल्ली|कळ"},
    {"UNIQUE", "अद्वितीय"},
    {"DEFAULT", "पूर्वनिर्धारित"},
    {"SHOW", "दाखवा"},
    {"DESCRIBE", "वर्णन"},
    {"EXPLAIN", "समजावा"},
    {"TABLES", "सारण्या|तक्ते"},
    {"INTEGER", "पूर्णांक"},
    {"VARCHAR", "मजकूर"},
    {"DOUBLE", "वास्तविक"},
    {"DECIMAL", "दशांश"},
    {"BOOLEAN", "तार्किक"},
    {"DATE", "दिनांक|तारीख"},
    {"TIME", "वेळ"},
    {"count", "मोजणी|गणना"},
    {"sum", "बेरीज"},
    {"avg", "सरासरी"},
    {"max", "कमाल"},
    {"min", "किमान"},
};

//===--------------------------------------------------------------------===//
// संस्कृतम् - Sanskrit (Devanagari)
//===--------------------------------------------------------------------===//
const RawKeyword SANSKRIT[] = {
    // said for the sake of the sentence ("प्रवेश करो"), means nothing to SQL and is left out
    {"", "कुरु"},
    {"SELECT", "चिनु|वृणु|चिनोतु"},
    {"FROM", "सकाशात्"},
    {"WHERE", "यत्र"},
    {"AND", "च|तथा"},
    {"OR", "वा|अथवा"},
    {"NOT", "न"},
    {"AS", "इति|नाम्ना"},
    {"DISTINCT", "विशिष्टम्|भिन्नम्"},
    {"ALL", "सर्वम्|सर्वे|सर्वाणि"},
    {"GROUP", "वर्गः|गणः"},
    {"ORDER", "क्रमः"},
    {"BY", "अनुसारेण|अनुसारम्"},
    // one word for two: "by order", "group-wise"
    {"ORDER BY", "क्रमेण"},
    {"GROUP BY", "वर्गशः"},
    {"HAVING", "येषु|येषाम्"},
    {"ASC", "आरोहि|आरोहक्रमेण"},
    {"DESC", "अवरोहि|अवरोहक्रमेण"},
    {"LIMIT", "सीमा|मर्यादा|पर्यन्तम्"},
    {"OFFSET", "त्यक्त्वा"},
    {"JOIN", "योजय|संयोजय"},
    {"INNER", "आन्तरिक|अन्तः"},
    {"LEFT", "वाम|वामः"},
    {"RIGHT", "दक्षिण|दक्षिणः"},
    {"FULL", "पूर्ण|पूर्णम्"},
    {"OUTER", "बाह्य|बहिः"},
    {"ON", "उपरि"},
    {"UNION", "संघः|संयोगः"},
    {"IN", "अन्तर्गतम्|मध्ये"},
    {"IS", "अस्ति"},
    {"NULL", "शून्यम्|रिक्तम्"},
    {"LIKE", "इव|सदृशम्"},
    {"BETWEEN", "अन्तरा|अन्तराले"},
    {"EXISTS", "विद्यते|विद्यमान"},
    {"CASE", "प्रकरणे|अवस्थायाम्"},
    {"WHEN", "यदा"},
    {"THEN", "तदा"},
    {"ELSE", "अन्यथा|नोचेत्"},
    {"END", "समाप्तम्|अन्तम्"},
    {"TRUE", "सत्यम्|सत्य"},
    {"FALSE", "असत्यम्|मिथ्या"},
    {"WITH", "सह|सहितम्"},
    {"INSERT", "निवेशय|स्थापय"},
    {"VALUES", "मूल्यानि|मानानि"},
    {"UPDATE", "परिवर्तय|नवीकुरु"},
    {"SET", "निधेहि"},
    {"DELETE", "अपनय|नाशय|लोपय"},
    {"CREATE", "रचय|सृज"},
    {"TABLE", "सारणी|सारणीम्|कोष्ठकम्"},
    {"VIEW", "दृश्यम्"},
    {"DROP", "त्यज|पातय"},
    {"ALTER", "संशोधय"},
    {"ADD", "वर्धय"},
    {"COLUMN", "स्तम्भः|स्तम्भम्"},
    {"IF", "यदि|चेत्"},
    {"PRIMARY", "प्राथमिक|प्रधान"},
    {"KEY", "कुञ्चिका"},
    {"UNIQUE", "अद्वितीय|अनन्य"},
    {"DEFAULT", "पूर्वनिर्धारितम्"},
    {"SHOW", "दर्शय"},
    {"DESCRIBE", "वर्णय"},
    {"EXPLAIN", "विवृणु|व्याख्याहि"},
    {"TABLES", "सारण्यः"},
    {"INTEGER", "पूर्णाङ्कः|पूर्णाङ्क"},
    {"VARCHAR", "पाठः|पाठ|वाक्यम्"},
    {"DOUBLE", "वास्तविक"},
    {"DECIMAL", "दशमलव|दशांश"},
    {"BOOLEAN", "तार्किक"},
    {"DATE", "दिनाङ्कः|तिथिः"},
    {"TIME", "समयः|कालः"},
    {"count", "गणना|गणय"},
    {"sum", "योगः|योग|सङ्कलनम्"},
    {"avg", "मध्यमानम्|औसत"},
    {"max", "अधिकतमम्|महत्तमम्"},
    {"min", "न्यूनतमम्|लघुतमम्"},
};

//===--------------------------------------------------------------------===//
// ਪੰਜਾਬੀ - Punjabi (Gurmukhi)
//===--------------------------------------------------------------------===//
const RawKeyword PUNJABI[] = {
    // said for the sake of the sentence ("प्रवेश करो"), means nothing to SQL and is left out
    {"", "ਕਰੋ"},
    // "of": the table of a query; left out in front of "between", "like", "in"
    {"OF", "ਦਾ|ਦੇ|ਦੀ"},
    {"SELECT", "ਚੁਣੋ"},
    {"FROM", "ਤੋਂ"},
    {"WHERE", "ਜਿੱਥੇ|ਜਿਥੇ"},
    {"AND", "ਅਤੇ"},
    {"OR", "ਜਾਂ"},
    {"NOT", "ਨਹੀਂ"},
    {"AS", "ਵਜੋਂ|ਉਰਫ਼"},
    {"DISTINCT", "ਵੱਖਰੇ|ਨਿਆਰੇ"},
    {"ALL", "ਸਾਰੇ|ਸਭ"},
    {"GROUP", "ਸਮੂਹ"},
    {"ORDER", "ਕ੍ਰਮ|ਤਰਤੀਬ"},
    {"BY", "ਦੁਆਰਾ|ਅਨੁਸਾਰ"},
    {"HAVING", "ਜਿਨ੍ਹਾਂ_ਵਿੱਚ|ਜਿਸ_ਵਿੱਚ"},
    {"ASC", "ਵਧਦੇ|ਚੜ੍ਹਦੇ"},
    {"DESC", "ਘਟਦੇ|ਉਤਰਦੇ"},
    {"LIMIT", "ਸੀਮਾ|ਹੱਦ"},
    {"OFFSET", "ਛੱਡਕੇ|ਛੱਡ_ਕੇ"},
    {"JOIN", "ਜੋੜੋ"},
    {"INNER", "ਅੰਦਰੂਨੀ"},
    {"LEFT", "ਖੱਬਾ|ਖੱਬੇ"},
    {"RIGHT", "ਸੱਜਾ|ਸੱਜੇ"},
    {"FULL", "ਪੂਰਾ|ਪੂਰਨ"},
    {"OUTER", "ਬਾਹਰੀ"},
    {"CROSS", "ਕਰਾਸ"},
    {"ON", "ਉੱਤੇ|ਉੱਪਰ"},
    {"UNION", "ਸੰਘ|ਮੇਲ"},
    {"IN", "ਵਿੱਚ|ਵਿਚ"},
    {"INTO", "ਅੰਦਰ"},
    {"IS", "ਹੈ"},
    {"NULL", "ਖਾਲੀ|ਰਿਕਤ"},
    {"LIKE", "ਵਰਗਾ|ਵਾਂਗ"},
    {"BETWEEN", "ਵਿਚਕਾਰ"},
    {"EXISTS", "ਮੌਜੂਦ"},
    {"CASE", "ਮਾਮਲਾ"},
    {"WHEN", "ਜਦੋਂ"},
    {"THEN", "ਤਦ|ਤਾਂ"},
    {"ELSE", "ਨਹੀਂ_ਤਾਂ|ਵਰਨਾ"},
    {"END", "ਅੰਤ|ਸਮਾਪਤ"},
    {"TRUE", "ਸੱਚ|ਸਹੀ"},
    {"FALSE", "ਝੂਠ|ਗਲਤ"},
    {"WITH", "ਨਾਲ|ਸਮੇਤ"},
    {"INSERT", "ਪਾਓ|ਦਾਖਲ"},
    {"VALUES", "ਮੁੱਲ"},
    {"UPDATE", "ਬਦਲੋ|ਅੱਪਡੇਟ"},
    {"SET", "ਰੱਖੋ|ਸੈੱਟ"},
    {"DELETE", "ਹਟਾਓ|ਮਿਟਾਓ"},
    {"CREATE", "ਬਣਾਓ"},
    {"TABLE", "ਸਾਰਣੀ|ਟੇਬਲ"},
    {"VIEW", "ਦ੍ਰਿਸ਼"},
    {"DROP", "ਸੁੱਟੋ|ਡੇਗੋ"},
    {"ALTER", "ਸੋਧੋ"},
    {"ADD", "ਸ਼ਾਮਲ"},
    {"COLUMN", "ਕਾਲਮ|ਖਾਨਾ"},
    {"IF", "ਜੇ|ਜੇਕਰ"},
    {"PRIMARY", "ਮੁੱਖ|ਪ੍ਰਾਇਮਰੀ"},
    {"KEY", "ਕੁੰਜੀ"},
    {"UNIQUE", "ਵਿਲੱਖਣ|ਅਨੋਖਾ"},
    {"DEFAULT", "ਡਿਫਾਲਟ"},
    {"SHOW", "ਦਿਖਾਓ|ਵਿਖਾਓ"},
    {"DESCRIBE", "ਵਰਣਨ|ਦੱਸੋ"},
    {"EXPLAIN", "ਸਮਝਾਓ"},
    {"TABLES", "ਸਾਰਣੀਆਂ|ਟੇਬਲਾਂ"},
    {"INTEGER", "ਪੂਰਨ_ਅੰਕ|ਪੂਰਨਅੰਕ"},
    {"VARCHAR", "ਪਾਠ|ਲਿਖਤ"},
    {"DOUBLE", "ਵਾਸਤਵਿਕ"},
    {"DECIMAL", "ਦਸ਼ਮਲਵ"},
    {"BOOLEAN", "ਬੂਲੀਅਨ|ਤਾਰਕਿਕ"},
    {"DATE", "ਤਾਰੀਖ|ਮਿਤੀ"},
    {"TIME", "ਸਮਾਂ"},
    {"count", "ਗਿਣਤੀ"},
    {"sum", "ਜੋੜ|ਕੁੱਲ"},
    {"avg", "ਔਸਤ"},
    {"max", "ਵੱਧ_ਤੋਂ_ਵੱਧ|ਅਧਿਕਤਮ"},
    {"min", "ਘੱਟ_ਤੋਂ_ਘੱਟ|ਨਿਊਨਤਮ"},
};

//===--------------------------------------------------------------------===//
// ગુજરાતી - Gujarati
//===--------------------------------------------------------------------===//
const RawKeyword GUJARATI[] = {
    // said for the sake of the sentence ("प्रवेश करो"), means nothing to SQL and is left out
    {"", "કરો"},
    {"SELECT", "પસંદ|પસંદ_કરો|ચૂંટો"},
    {"FROM", "માંથી|થી"},
    {"WHERE", "જ્યાં"},
    {"AND", "અને|તથા"},
    {"OR", "અથવા|કે"},
    {"NOT", "નહીં|નથી"},
    {"AS", "તરીકે|ઉર્ફે"},
    {"DISTINCT", "અલગ|વિશિષ્ટ"},
    {"ALL", "બધા|સર્વ|તમામ"},
    {"GROUP", "જૂથ|સમૂહ"},
    {"ORDER", "ક્રમ"},
    {"BY", "દ્વારા|પ્રમાણે"},
    {"HAVING", "જેમાં"},
    {"ASC", "ચડતા|ચઢતા"},
    {"DESC", "ઉતરતા"},
    {"LIMIT", "મર્યાદા|સીમા"},
    {"OFFSET", "છોડીને"},
    {"JOIN", "જોડો"},
    {"INNER", "આંતરિક|અંદરનું"},
    {"LEFT", "ડાબું|ડાબી"},
    {"RIGHT", "જમણું|જમણી"},
    {"FULL", "સંપૂર્ણ|પૂર્ણ"},
    {"OUTER", "બાહ્ય|બહારનું"},
    {"CROSS", "ક્રોસ"},
    {"ON", "પર|ઉપર"},
    {"UNION", "સંઘ|જોડાણ"},
    {"IN", "માં|અંદર"},
    {"IS", "છે"},
    {"NULL", "ખાલી|રિક્ત"},
    {"LIKE", "જેવું|સમાન"},
    {"BETWEEN", "વચ્ચે"},
    {"EXISTS", "અસ્તિત્વમાં|હાજર"},
    {"CASE", "કિસ્સો"},
    {"WHEN", "જ્યારે"},
    {"THEN", "ત્યારે|તો"},
    {"ELSE", "નહીંતર|અન્યથા"},
    {"END", "અંત|સમાપ્ત"},
    {"TRUE", "સાચું|સત્ય"},
    {"FALSE", "ખોટું|અસત્ય"},
    {"WITH", "સાથે|સહિત"},
    {"INSERT", "દાખલ|નાખો"},
    {"VALUES", "મૂલ્યો|કિંમતો"},
    {"UPDATE", "સુધારો|બદલો"},
    {"SET", "મૂકો|સેટ"},
    {"DELETE", "કાઢો|ભૂંસો|હટાવો"},
    {"CREATE", "બનાવો|રચો"},
    {"TABLE", "કોષ્ટક|ટેબલ"},
    {"VIEW", "દૃશ્ય"},
    {"DROP", "પાડો|ત્યજો"},
    {"ALTER", "ફેરફાર|બદલાવ"},
    {"ADD", "ઉમેરો"},
    {"COLUMN", "સ્તંભ|કૉલમ"},
    {"IF", "જો"},
    {"PRIMARY", "પ્રાથમિક|મુખ્ય"},
    {"KEY", "ચાવી|કી"},
    {"UNIQUE", "અનન્ય|અદ્વિતીય"},
    {"DEFAULT", "મૂળભૂત|ડિફૉલ્ટ"},
    {"SHOW", "બતાવો|દર્શાવો"},
    {"DESCRIBE", "વર્ણન|વર્ણવો"},
    {"EXPLAIN", "સમજાવો"},
    {"TABLES", "કોષ્ટકો|ટેબલો"},
    {"INTEGER", "પૂર્ણાંક"},
    {"VARCHAR", "લખાણ|પાઠ"},
    {"DOUBLE", "વાસ્તવિક"},
    {"DECIMAL", "દશાંશ"},
    {"BOOLEAN", "બુલિયન|તાર્કિક"},
    {"DATE", "તારીખ|દિનાંક"},
    {"TIME", "સમય"},
    {"count", "ગણતરી|ગણના"},
    {"sum", "સરવાળો|કુલ"},
    {"avg", "સરેરાશ"},
    {"max", "મહત્તમ"},
    {"min", "ન્યૂનતમ|લઘુત્તમ"},
};

//===--------------------------------------------------------------------===//
// বাংলা - Bengali
//===--------------------------------------------------------------------===//
const RawKeyword BENGALI[] = {
    // said for the sake of the sentence ("प्रवेश करो"), means nothing to SQL and is left out
    {"", "করো|করুন"},
    {"SELECT", "নির্বাচন|বাছো|বাছুন"},
    {"FROM", "থেকে|হতে"},
    {"WHERE", "যেখানে"},
    {"AND", "এবং|ও|আর"},
    {"OR", "অথবা|বা|কিংবা"},
    {"NOT", "না|নয়"},
    {"AS", "হিসেবে|হিসাবে|ওরফে"},
    {"DISTINCT", "স্বতন্ত্র|ভিন্ন"},
    {"ALL", "সব|সকল|সমস্ত"},
    {"GROUP", "দল|গোষ্ঠী"},
    {"ORDER", "ক্রম"},
    {"BY", "দ্বারা|অনুসারে|অনুযায়ী"},
    {"HAVING", "যাদের|যেগুলোতে"},
    {"ASC", "ঊর্ধ্বক্রম|আরোহী"},
    {"DESC", "অধঃক্রম|অবরোহী"},
    {"LIMIT", "সীমা"},
    {"OFFSET", "বাদ_দিয়ে|ছেড়ে"},
    {"JOIN", "যুক্ত|জোড়ো|সংযোগ"},
    {"INNER", "অভ্যন্তরীণ|ভিতরের"},
    {"LEFT", "বাম"},
    {"RIGHT", "ডান"},
    {"FULL", "পূর্ণ|সম্পূর্ণ"},
    {"OUTER", "বহিঃস্থ|বাইরের"},
    {"CROSS", "ক্রস"},
    {"ON", "উপর|ওপর"},
    {"UNION", "সংঘ|মিলন"},
    {"IN", "মধ্যে|ভিতরে"},
    {"IS", "হয়|হল"},
    {"NULL", "ফাঁকা|রিক্ত|নাল"},
    {"LIKE", "মতো|মত|সদৃশ"},
    {"BETWEEN", "মাঝে|মাঝখানে"},
    {"EXISTS", "বিদ্যমান|আছে"},
    {"CASE", "ক্ষেত্রে"},
    {"WHEN", "যখন"},
    {"THEN", "তখন|তবে"},
    {"ELSE", "নইলে|অন্যথায়|নতুবা"},
    {"END", "শেষ|সমাপ্ত"},
    {"TRUE", "সত্য|সত্যি"},
    {"FALSE", "মিথ্যা|অসত্য"},
    {"WITH", "সাথে|সহ"},
    {"INSERT", "ঢোকাও|সন্নিবেশ"},
    {"VALUES", "মান|মানগুলি|মূল্য"},
    {"UPDATE", "হালনাগাদ|বদলাও"},
    {"SET", "বসাও|নির্ধারণ"},
    {"DELETE", "মুছো|মুছুন|সরাও"},
    {"CREATE", "বানাও|তৈরি|তৈরী"},
    {"TABLE", "সারণি|সারণী|টেবিল"},
    {"VIEW", "দৃশ্য"},
    {"DROP", "ফেলো|বাতিল"},
    {"ALTER", "পরিবর্তন|সংশোধন"},
    {"ADD", "যোগ"},
    {"COLUMN", "কলাম|স্তম্ভ"},
    {"IF", "যদি"},
    {"PRIMARY", "প্রাথমিক|মুখ্য"},
    {"KEY", "চাবি|কী"},
    {"UNIQUE", "অনন্য|অদ্বিতীয়"},
    {"DEFAULT", "পূর্বনির্ধারিত|ডিফল্ট"},
    {"SHOW", "দেখাও|দেখান"},
    {"DESCRIBE", "বর্ণনা"},
    {"EXPLAIN", "ব্যাখ্যা|বোঝাও"},
    {"TABLES", "সারণিগুলি|টেবিলগুলি"},
    {"INTEGER", "পূর্ণসংখ্যা"},
    {"VARCHAR", "পাঠ্য|লেখা"},
    {"DOUBLE", "বাস্তব"},
    {"DECIMAL", "দশমিক"},
    {"BOOLEAN", "বুলিয়ান|যৌক্তিক"},
    {"DATE", "তারিখ"},
    {"TIME", "সময়"},
    {"count", "গণনা|গোনা"},
    {"sum", "যোগফল|সমষ্টি"},
    {"avg", "গড়"},
    {"max", "সর্বোচ্চ"},
    {"min", "সর্বনিম্ন"},
};

//===--------------------------------------------------------------------===//
// தமிழ் - Tamil
//===--------------------------------------------------------------------===//
const RawKeyword TAMIL[] = {
    // said for the sake of the sentence ("प्रवेश करो"), means nothing to SQL and is left out
    {"", "செய்|செய்க"},
    {"SELECT", "தேர்ந்தெடு|தேர்வு|தேர்வுசெய்"},
    {"FROM", "இருந்து|இலிருந்து"},
    {"WHERE", "எங்கே|எங்கு"},
    {"AND", "மற்றும்"},
    {"OR", "அல்லது"},
    {"NOT", "இல்லை|அல்ல"},
    {"AS", "என|ஆக"},
    {"DISTINCT", "தனித்த|தனித்துவமான"},
    {"ALL", "அனைத்தும்|அனைத்து|எல்லாம்"},
    {"GROUP", "குழு"},
    {"ORDER", "வரிசை"},
    {"BY", "படி|மூலம்|வாரியாக"},
    {"HAVING", "கொண்ட|உடைய"},
    {"ASC", "ஏறுவரிசை|ஏறு"},
    {"DESC", "இறங்குவரிசை|இறங்கு"},
    {"LIMIT", "வரம்பு"},
    {"OFFSET", "தவிர்த்து|தள்ளி"},
    {"JOIN", "இணை|சேர்"},
    {"INNER", "உள்|உள்ளக"},
    {"LEFT", "இடது"},
    {"RIGHT", "வலது"},
    {"FULL", "முழு"},
    {"OUTER", "வெளி|வெளிப்புற"},
    {"CROSS", "குறுக்கு"},
    {"ON", "மீது|மேல்"},
    {"UNION", "ஒன்றியம்|ஒன்றிணை"},
    {"IN", "உள்ளே|இல்"},
    {"IS", "உள்ளது|ஆகும்"},
    {"NULL", "வெற்று|வெறுமை"},
    {"LIKE", "போல|போன்ற"},
    {"BETWEEN", "இடையே|இடையில்"},
    {"EXISTS", "உண்டு|இருக்கிறது"},
    {"CASE", "சூழல்|நேர்வு"},
    {"WHEN", "எப்போது|போது"},
    {"THEN", "அப்போது|எனில்"},
    {"ELSE", "இல்லையெனில்|இல்லாவிட்டால்"},
    {"END", "முடிவு|முடி"},
    {"TRUE", "உண்மை|மெய்"},
    {"FALSE", "பொய்|தவறு"},
    {"WITH", "உடன்"},
    {"INSERT", "செருகு|நுழை"},
    {"VALUES", "மதிப்புகள்"},
    {"UPDATE", "புதுப்பி|மாற்று"},
    {"SET", "அமை"},
    {"DELETE", "நீக்கு|அழி"},
    {"CREATE", "உருவாக்கு|படை"},
    {"TABLE", "அட்டவணை"},
    {"VIEW", "காட்சி|பார்வை"},
    {"DROP", "கைவிடு|அகற்று"},
    {"ALTER", "திருத்து"},
    {"ADD", "கூடுதல்|சேர்த்து"},
    {"COLUMN", "நெடுவரிசை|பத்தி"},
    {"IF", "என்றால்|ஒருவேளை"},
    {"PRIMARY", "முதன்மை"},
    {"KEY", "திறவுகோல்|சாவி"},
    {"UNIQUE", "தனிப்பட்ட"},
    {"DEFAULT", "இயல்புநிலை|இயல்பு"},
    {"SHOW", "காட்டு"},
    {"DESCRIBE", "விவரி"},
    {"EXPLAIN", "விளக்கு"},
    {"TABLES", "அட்டவணைகள்"},
    {"INTEGER", "முழுஎண்|முழு_எண்"},
    {"VARCHAR", "உரை"},
    {"DOUBLE", "மெய்யெண்"},
    {"DECIMAL", "தசமம்|தசம"},
    {"BOOLEAN", "பூலியன்"},
    {"DATE", "தேதி|நாள்"},
    {"TIME", "நேரம்"},
    {"count", "எண்ணிக்கை|எண்ணு"},
    {"sum", "கூட்டுத்தொகை|மொத்தம்"},
    {"avg", "சராசரி"},
    {"max", "அதிகபட்சம்|பெருமம்"},
    {"min", "குறைந்தபட்சம்|சிறுமம்"},
};

//===--------------------------------------------------------------------===//
// తెలుగు - Telugu
//===--------------------------------------------------------------------===//
const RawKeyword TELUGU[] = {
    // said for the sake of the sentence ("प्रवेश करो"), means nothing to SQL and is left out
    {"", "చేయి|చేయండి"},
    {"SELECT", "ఎంచుకో|ఎంచుకోండి|ఎంపిక"},
    {"FROM", "నుండి|నుంచి"},
    {"WHERE", "ఎక్కడ"},
    {"AND", "మరియు"},
    {"OR", "లేదా"},
    {"NOT", "కాదు|కాని"},
    {"AS", "గా|పేరుతో"},
    {"DISTINCT", "విభిన్న|ప్రత్యేక"},
    {"ALL", "అన్ని|అన్నీ|సమస్త"},
    {"GROUP", "సమూహం|గుంపు"},
    {"ORDER", "క్రమం|వరుస"},
    {"BY", "ద్వారా|ప్రకారం|వారీగా"},
    {"HAVING", "కలిగిన|కలిగి"},
    {"ASC", "ఆరోహణ|పెరుగుతూ"},
    {"DESC", "అవరోహణ|తగ్గుతూ"},
    {"LIMIT", "పరిమితి|హద్దు"},
    {"OFFSET", "వదిలి|దాటి"},
    {"JOIN", "కలుపు|జతచేయి"},
    {"INNER", "అంతర్గత|లోపలి"},
    {"LEFT", "ఎడమ"},
    {"RIGHT", "కుడి"},
    {"FULL", "పూర్తి"},
    {"OUTER", "బాహ్య|బయటి"},
    {"CROSS", "క్రాస్|అడ్డ"},
    {"ON", "పై|మీద"},
    {"UNION", "సమ్మేళనం|యూనియన్"},
    {"IN", "లో|లోపల"},
    {"IS", "ఉంది|అవుతుంది"},
    {"NULL", "ఖాళీ|శూన్యం"},
    {"LIKE", "వంటి|లాంటి|వలె"},
    {"BETWEEN", "మధ్య|నడుమ"},
    {"EXISTS", "ఉన్నది|ఉనికిలో"},
    {"CASE", "సందర్భం"},
    {"WHEN", "ఎప్పుడు|అయినప్పుడు"},
    {"THEN", "అప్పుడు|అయితే"},
    {"ELSE", "లేకపోతే|లేకుంటే"},
    {"END", "ముగింపు|అంతం"},
    {"TRUE", "నిజం|సత్యం"},
    {"FALSE", "అబద్ధం|తప్పు|అసత్యం"},
    {"WITH", "తో|సహా"},
    {"INSERT", "చొప్పించు|చేర్చు"},
    {"VALUES", "విలువలు"},
    {"UPDATE", "నవీకరించు|మార్చు"},
    {"SET", "అమర్చు|ఉంచు"},
    {"DELETE", "తొలగించు|తుడిచివేయి"},
    {"CREATE", "సృష్టించు|తయారుచేయి"},
    {"TABLE", "పట్టిక"},
    {"VIEW", "దృశ్యం|వీక్షణ"},
    {"DROP", "వదిలివేయి|పడవేయి"},
    {"ALTER", "సవరించు"},
    {"ADD", "జోడించు"},
    {"COLUMN", "నిలువువరుస|కాలమ్"},
    {"IF", "ఒకవేళ"},
    {"PRIMARY", "ప్రాథమిక|ప్రధాన"},
    {"KEY", "కీ|తాళంచెవి"},
    {"UNIQUE", "అద్వితీయ|ఏకైక"},
    {"DEFAULT", "అప్రమేయ|డిఫాల్ట్"},
    {"SHOW", "చూపించు|చూపు"},
    {"DESCRIBE", "వివరించు|వర్ణించు"},
    {"EXPLAIN", "విశదీకరించు"},
    {"TABLES", "పట్టికలు"},
    {"INTEGER", "పూర్ణాంకం|పూర్ణసంఖ్య"},
    {"VARCHAR", "పాఠ్యం|వచనం"},
    {"DOUBLE", "వాస్తవ"},
    {"DECIMAL", "దశాంశం|దశాంశ"},
    {"BOOLEAN", "బూలియన్"},
    {"DATE", "తేదీ"},
    {"TIME", "సమయం"},
    {"count", "లెక్క|గణన"},
    {"sum", "మొత్తం|కూడిక"},
    {"avg", "సగటు"},
    {"max", "గరిష్ఠ|గరిష్ట"},
    {"min", "కనిష్ఠ|కనిష్ట"},
};

//===--------------------------------------------------------------------===//
// ಕನ್ನಡ - Kannada
//===--------------------------------------------------------------------===//
const RawKeyword KANNADA[] = {
    // said for the sake of the sentence ("प्रवेश करो"), means nothing to SQL and is left out
    {"", "ಮಾಡು|ಮಾಡಿ"},
    {"SELECT", "ಆಯ್ಕೆ|ಆಯ್ಕೆಮಾಡು|ಆರಿಸು"},
    {"FROM", "ಇಂದ|ನಿಂದ"},
    {"WHERE", "ಎಲ್ಲಿ"},
    {"AND", "ಮತ್ತು|ಹಾಗೂ"},
    {"OR", "ಅಥವಾ|ಇಲ್ಲವೇ"},
    {"NOT", "ಅಲ್ಲ|ಇಲ್ಲ"},
    {"AS", "ಆಗಿ|ಎಂದು"},
    {"DISTINCT", "ವಿಭಿನ್ನ|ವಿಶಿಷ್ಟ"},
    {"ALL", "ಎಲ್ಲಾ|ಎಲ್ಲ|ಸಕಲ"},
    {"GROUP", "ಗುಂಪು|ಸಮೂಹ"},
    {"ORDER", "ಕ್ರಮ|ಸರದಿ"},
    {"BY", "ಪ್ರಕಾರ|ಮೂಲಕ|ಅನುಸಾರ"},
    {"HAVING", "ಹೊಂದಿರುವ|ಉಳ್ಳ"},
    {"ASC", "ಏರಿಕೆ|ಆರೋಹಣ"},
    {"DESC", "ಇಳಿಕೆ|ಅವರೋಹಣ"},
    {"LIMIT", "ಮಿತಿ"},
    {"OFFSET", "ಬಿಟ್ಟು"},
    {"JOIN", "ಸೇರಿಸು|ಜೋಡಿಸು"},
    {"INNER", "ಆಂತರಿಕ|ಒಳ"},
    {"LEFT", "ಎಡ"},
    {"RIGHT", "ಬಲ"},
    {"FULL", "ಪೂರ್ಣ|ಸಂಪೂರ್ಣ"},
    {"OUTER", "ಬಾಹ್ಯ|ಹೊರ"},
    {"CROSS", "ಕ್ರಾಸ್|ಅಡ್ಡ"},
    {"ON", "ಮೇಲೆ"},
    {"UNION", "ಒಕ್ಕೂಟ|ಸಂಯೋಗ"},
    {"IN", "ಒಳಗೆ|ನಲ್ಲಿ"},
    {"IS", "ಇದೆ|ಆಗಿದೆ"},
    {"NULL", "ಖಾಲಿ|ಶೂನ್ಯ"},
    {"LIKE", "ಹಾಗೆ|ಅಂತೆ|ಹೋಲುವ"},
    {"BETWEEN", "ನಡುವೆ|ಮಧ್ಯೆ"},
    {"EXISTS", "ಅಸ್ತಿತ್ವದಲ್ಲಿದೆ|ಇರುವ"},
    {"CASE", "ಸಂದರ್ಭ"},
    {"WHEN", "ಯಾವಾಗ|ಆದಾಗ"},
    {"THEN", "ಆಗ|ಆದರೆ"},
    {"ELSE", "ಇಲ್ಲದಿದ್ದರೆ|ಇಲ್ಲವಾದರೆ"},
    {"END", "ಅಂತ್ಯ|ಮುಕ್ತಾಯ"},
    {"TRUE", "ಸತ್ಯ|ನಿಜ"},
    {"FALSE", "ಸುಳ್ಳು|ಅಸತ್ಯ|ತಪ್ಪು"},
    {"WITH", "ಜೊತೆ|ಸಹಿತ|ಜೊತೆಗೆ"},
    {"INSERT", "ತುಂಬು|ಒಳಸೇರಿಸು|ಹಾಕು"},
    {"VALUES", "ಮೌಲ್ಯಗಳು|ಬೆಲೆಗಳು"},
    {"UPDATE", "ನವೀಕರಿಸು|ಬದಲಿಸು"},
    {"SET", "ಹೊಂದಿಸು|ಇಡು"},
    {"DELETE", "ಅಳಿಸು|ತೆಗೆ|ತೆಗೆದುಹಾಕು"},
    {"CREATE", "ರಚಿಸು|ಸೃಷ್ಟಿಸು"},
    {"TABLE", "ಕೋಷ್ಟಕ|ಪಟ್ಟಿ"},
    {"VIEW", "ನೋಟ|ದೃಶ್ಯ"},
    {"DROP", "ಕೈಬಿಡು|ಬಿಸಾಡು"},
    {"ALTER", "ತಿದ್ದು|ಮಾರ್ಪಡಿಸು"},
    {"ADD", "ಕೂಡಿಸು"},
    {"COLUMN", "ಕಾಲಮ್|ಲಂಬಸಾಲು|ಅಂಕಣ"},
    {"IF", "ಒಂದುವೇಳೆ"},
    {"PRIMARY", "ಪ್ರಾಥಮಿಕ|ಮುಖ್ಯ"},
    {"KEY", "ಕೀಲಿ|ಕೀ"},
    {"UNIQUE", "ಅನನ್ಯ|ಅದ್ವಿತೀಯ"},
    {"DEFAULT", "ಪೂರ್ವನಿಯೋಜಿತ|ಡೀಫಾಲ್ಟ್"},
    {"SHOW", "ತೋರಿಸು"},
    {"DESCRIBE", "ವರ್ಣಿಸು"},
    {"EXPLAIN", "ವಿವರಿಸು"},
    {"TABLES", "ಕೋಷ್ಟಕಗಳು"},
    {"INTEGER", "ಪೂರ್ಣಾಂಕ"},
    {"VARCHAR", "ಪಠ್ಯ"},
    {"DOUBLE", "ವಾಸ್ತವ"},
    {"DECIMAL", "ದಶಮಾಂಶ"},
    {"BOOLEAN", "ಬೂಲಿಯನ್"},
    {"DATE", "ದಿನಾಂಕ"},
    {"TIME", "ಸಮಯ"},
    {"count", "ಎಣಿಕೆ|ಗಣನೆ"},
    {"sum", "ಮೊತ್ತ|ಒಟ್ಟು"},
    {"avg", "ಸರಾಸರಿ"},
    {"max", "ಗರಿಷ್ಠ"},
    {"min", "ಕನಿಷ್ಠ"},
};

//===--------------------------------------------------------------------===//
// മലയാളം - Malayalam
//===--------------------------------------------------------------------===//
const RawKeyword MALAYALAM[] = {
    // said for the sake of the sentence ("प्रवेश करो"), means nothing to SQL and is left out
    {"", "ചെയ്യുക|ചെയ്യൂ"},
    {"SELECT", "തിരഞ്ഞെടുക്കുക|തിരഞ്ഞെടുക്കൂ|തെരഞ്ഞെടുക്കുക"},
    {"FROM", "നിന്ന്|ഇൽനിന്ന്"},
    {"WHERE", "എവിടെ"},
    {"AND", "ഒപ്പം|കൂടാതെ"},
    {"OR", "അല്ലെങ്കിൽ"},
    {"NOT", "അല്ല|ഇല്ല"},
    {"AS", "ആയി|എന്ന"},
    {"DISTINCT", "വ്യത്യസ്ത|വ്യതിരിക്ത"},
    {"ALL", "എല്ലാം|എല്ലാ|സകല"},
    {"GROUP", "കൂട്ടം|ഗണം"},
    {"ORDER", "ക്രമം"},
    {"BY", "പ്രകാരം|അനുസരിച്ച്|വഴി"},
    {"HAVING", "ഉള്ള|ഉള്ളവ"},
    {"ASC", "ആരോഹണ|ആരോഹണം"},
    {"DESC", "അവരോഹണ|അവരോഹണം"},
    {"LIMIT", "പരിധി"},
    {"OFFSET", "ഒഴിവാക്കി|വിട്ട്"},
    {"JOIN", "യോജിപ്പിക്കുക|ചേർക്കുക"},
    {"INNER", "ആന്തരിക|അകത്തെ"},
    {"LEFT", "ഇടത്|ഇടത്തെ"},
    {"RIGHT", "വലത്|വലത്തെ"},
    {"FULL", "പൂർണ്ണ|മുഴുവൻ"},
    {"OUTER", "ബാഹ്യ|പുറത്തെ"},
    {"CROSS", "ക്രോസ്|കുറുകെ"},
    {"ON", "മേൽ|മേലെ"},
    {"UNION", "സംയോഗം|യൂണിയൻ"},
    {"IN", "ഉള്ളിൽ|ഇൽ|അകത്ത്"},
    {"IS", "ആണ്|ആകുന്നു"},
    {"NULL", "ശൂന്യം|ഒഴിഞ്ഞ"},
    {"LIKE", "പോലെ|സമാനം"},
    {"BETWEEN", "ഇടയിൽ|നടുവിൽ"},
    {"EXISTS", "നിലവിലുണ്ട്|ഉണ്ട്"},
    {"CASE", "സന്ദർഭം"},
    {"WHEN", "എപ്പോൾ|ആകുമ്പോൾ"},
    {"THEN", "അപ്പോൾ|എങ്കിൽ"},
    {"ELSE", "അല്ലാത്തപക്ഷം|ഇല്ലെങ്കിൽ"},
    {"END", "അവസാനം|അന്ത്യം"},
    {"TRUE", "ശരി|സത്യം"},
    {"FALSE", "തെറ്റ്|അസത്യം"},
    {"WITH", "കൂടെ|സഹിതം"},
    {"INSERT", "തിരുകുക|ഉൾപ്പെടുത്തുക"},
    {"VALUES", "മൂല്യങ്ങൾ|വിലകൾ"},
    {"UPDATE", "പുതുക്കുക|മാറ്റുക"},
    {"SET", "സജ്ജമാക്കുക|വെക്കുക"},
    {"DELETE", "നീക്കുക|മായ്ക്കുക|നീക്കംചെയ്യുക"},
    {"CREATE", "സൃഷ്ടിക്കുക|ഉണ്ടാക്കുക|നിർമ്മിക്കുക"},
    {"TABLE", "പട്ടിക"},
    {"VIEW", "കാഴ്ച|ദൃശ്യം"},
    {"DROP", "ഉപേക്ഷിക്കുക|കളയുക"},
    {"ALTER", "തിരുത്തുക|പരിഷ്കരിക്കുക"},
    {"ADD", "കൂട്ടിച്ചേർക്കുക"},
    {"COLUMN", "കോളം|നിര"},
    {"IF", "ആണെങ്കിൽ"},
    {"PRIMARY", "പ്രാഥമിക|പ്രധാന|മുഖ്യ"},
    {"KEY", "താക്കോൽ|കീ"},
    {"UNIQUE", "അദ്വിതീയ|അനന്യ"},
    {"DEFAULT", "സ്ഥിരസ്ഥിതി|ഡിഫോൾട്ട്"},
    {"SHOW", "കാണിക്കുക|കാണിക്കൂ"},
    {"DESCRIBE", "വിവരിക്കുക"},
    {"EXPLAIN", "വിശദീകരിക്കുക"},
    {"TABLES", "പട്ടികകൾ"},
    {"INTEGER", "പൂർണ്ണസംഖ്യ|പൂർണ്ണാങ്കം"},
    {"VARCHAR", "പാഠം|വാചകം"},
    {"DOUBLE", "വാസ്തവിക"},
    {"DECIMAL", "ദശാംശം|ദശാംശ"},
    {"BOOLEAN", "ബൂളിയൻ"},
    {"DATE", "തീയതി|തിയതി"},
    {"TIME", "സമയം"},
    {"count", "എണ്ണം|എണ്ണുക"},
    {"sum", "തുക|ആകെ"},
    {"avg", "ശരാശരി"},
    {"max", "പരമാവധി|കൂടിയത്"},
    {"min", "കുറഞ്ഞത്|ഏറ്റവുംകുറവ്"},
};

//===--------------------------------------------------------------------===//
// ଓଡ଼ିଆ - Odia
//===--------------------------------------------------------------------===//
const RawKeyword ODIA[] = {
    // said for the sake of the sentence ("प्रवेश करो"), means nothing to SQL and is left out
    {"", "କର|କରନ୍ତୁ"},
    {"SELECT", "ବାଛ|ବାଛନ୍ତୁ|ଚୟନ"},
    {"FROM", "ଠାରୁ|ରୁ"},
    {"WHERE", "ଯେଉଁଠି|ଯେଉଁଠାରେ"},
    {"AND", "ଏବଂ|ଓ|ଆଉ"},
    {"OR", "କିମ୍ବା|ଅଥବା|ବା"},
    {"NOT", "ନୁହେଁ|ନାହିଁ"},
    {"AS", "ଭାବରେ|ଓରଫ"},
    {"DISTINCT", "ଭିନ୍ନ|ସ୍ୱତନ୍ତ୍ର"},
    {"ALL", "ସବୁ|ସମସ୍ତ|ସକଳ"},
    {"GROUP", "ଦଳ|ସମୂହ|ଗୋଷ୍ଠୀ"},
    {"ORDER", "କ୍ରମ"},
    {"BY", "ଦ୍ୱାରା|ଅନୁସାରେ|ଅନୁଯାୟୀ"},
    {"HAVING", "ଯେଉଁଥିରେ|ଥିବା"},
    {"ASC", "ଆରୋହୀ|ବଢ଼ନ୍ତା"},
    {"DESC", "ଅବରୋହୀ|କମନ୍ତା"},
    {"LIMIT", "ସୀମା"},
    {"OFFSET", "ଛାଡ଼ି|ବାଦ୍"},
    {"JOIN", "ଯୋଡ଼|ଯୋଡ଼ନ୍ତୁ|ସଂଯୋଗ"},
    {"INNER", "ଆଭ୍ୟନ୍ତରୀଣ|ଭିତର"},
    {"LEFT", "ବାମ"},
    {"RIGHT", "ଡାହାଣ"},
    {"FULL", "ପୂର୍ଣ୍ଣ|ସମ୍ପୂର୍ଣ୍ଣ"},
    {"OUTER", "ବାହ୍ୟ|ବାହାର"},
    {"CROSS", "କ୍ରସ୍"},
    {"ON", "ଉପରେ"},
    {"UNION", "ସଂଘ|ମିଳନ"},
    {"IN", "ମଧ୍ୟରେ|ଭିତରେ"},
    {"IS", "ଅଟେ|ହେଉଛି"},
    {"NULL", "ଖାଲି|ରିକ୍ତ"},
    {"LIKE", "ପରି|ଭଳି|ସଦୃଶ"},
    {"BETWEEN", "ମଝିରେ"},
    {"EXISTS", "ଅଛି|ବିଦ୍ୟମାନ"},
    {"CASE", "କ୍ଷେତ୍ରରେ"},
    {"WHEN", "ଯେତେବେଳେ"},
    {"THEN", "ସେତେବେଳେ|ତେବେ"},
    {"ELSE", "ନଚେତ୍|ଅନ୍ୟଥା"},
    {"END", "ଶେଷ|ସମାପ୍ତ"},
    {"TRUE", "ସତ୍ୟ|ସତ"},
    {"FALSE", "ମିଥ୍ୟା|ଅସତ୍ୟ"},
    {"WITH", "ସହିତ|ସହ"},
    {"INSERT", "ଭର୍ତ୍ତି|ପୁରାଅ|ସନ୍ନିବେଶ"},
    {"VALUES", "ମୂଲ୍ୟ|ମାନ"},
    {"UPDATE", "ଅଦ୍ୟତନ|ବଦଳାଅ"},
    {"SET", "ରଖ|ସ୍ଥିର"},
    {"DELETE", "ବିଲୋପ|ହଟାଅ|ଲିଭାଅ"},
    {"CREATE", "ତିଆରି|ସୃଷ୍ଟି|ଗଢ଼"},
    {"TABLE", "ସାରଣୀ|ଟେବୁଲ୍"},
    {"VIEW", "ଦୃଶ୍ୟ"},
    {"DROP", "ଫିଙ୍ଗ|ବାତିଲ୍"},
    {"ALTER", "ପରିବର୍ତ୍ତନ|ସଂଶୋଧନ"},
    {"ADD", "ଯୋଗ"},
    {"COLUMN", "ସ୍ତମ୍ଭ|କଲମ୍"},
    {"IF", "ଯଦି"},
    {"PRIMARY", "ପ୍ରାଥମିକ|ମୁଖ୍ୟ"},
    {"KEY", "ଚାବି|କି"},
    {"UNIQUE", "ଅନନ୍ୟ|ଅଦ୍ୱିତୀୟ"},
    {"DEFAULT", "ପୂର୍ବନିର୍ଦ୍ଧାରିତ|ଡିଫଲ୍ଟ"},
    {"SHOW", "ଦେଖାଅ|ଦେଖାନ୍ତୁ"},
    {"DESCRIBE", "ବର୍ଣ୍ଣନା"},
    {"EXPLAIN", "ବ୍ୟାଖ୍ୟା|ବୁଝାଅ"},
    {"TABLES", "ସାରଣୀଗୁଡ଼ିକ"},
    {"INTEGER", "ପୂର୍ଣ୍ଣସଂଖ୍ୟା|ପୂର୍ଣ୍ଣାଙ୍କ"},
    {"VARCHAR", "ପାଠ୍ୟ|ଲେଖା"},
    {"DOUBLE", "ବାସ୍ତବ"},
    {"DECIMAL", "ଦଶମିକ"},
    {"BOOLEAN", "ବୁଲିଆନ୍"},
    {"DATE", "ତାରିଖ"},
    {"TIME", "ସମୟ"},
    {"count", "ଗଣନା|ଗଣତି"},
    {"sum", "ଯୋଗଫଳ|ସମଷ୍ଟି"},
    {"avg", "ହାରାହାରି|ଔସତ"},
    {"max", "ସର୍ବାଧିକ|ସର୍ବୋଚ୍ଚ"},
    {"min", "ସର୍ବନିମ୍ନ"},
};

struct LanguageTable {
	LanguageInfo info;
	const RawKeyword *keywords;
	idx_t count;
};

#define BHARATDB_TABLE(ARRAY) ARRAY, sizeof(ARRAY) / sizeof(RawKeyword)

const LanguageTable LANGUAGE_TABLES[] = {
    {{"hi", "Hindi", "हिन्दी", "Devanagari"}, BHARATDB_TABLE(HINDI)},
    {{"mr", "Marathi", "मराठी", "Devanagari"}, BHARATDB_TABLE(MARATHI)},
    {{"sa", "Sanskrit", "संस्कृतम्", "Devanagari"}, BHARATDB_TABLE(SANSKRIT)},
    {{"pa", "Punjabi", "ਪੰਜਾਬੀ", "Gurmukhi"}, BHARATDB_TABLE(PUNJABI)},
    {{"gu", "Gujarati", "ગુજરાતી", "Gujarati"}, BHARATDB_TABLE(GUJARATI)},
    {{"bn", "Bengali", "বাংলা", "Bengali"}, BHARATDB_TABLE(BENGALI)},
    {{"ta", "Tamil", "தமிழ்", "Tamil"}, BHARATDB_TABLE(TAMIL)},
    {{"te", "Telugu", "తెలుగు", "Telugu"}, BHARATDB_TABLE(TELUGU)},
    {{"kn", "Kannada", "ಕನ್ನಡ", "Kannada"}, BHARATDB_TABLE(KANNADA)},
    {{"ml", "Malayalam", "മലയാളം", "Malayalam"}, BHARATDB_TABLE(MALAYALAM)},
    {{"or", "Odia", "ଓଡ଼ିଆ", "Odia"}, BHARATDB_TABLE(ODIA)},
};

#undef BHARATDB_TABLE

bool IsOneOf(const string &value, std::initializer_list<const char *> options) {
	for (auto option : options) {
		if (value == option) {
			return true;
		}
	}
	return false;
}

} // namespace

const vector<LanguageInfo> &Languages() {
	static const vector<LanguageInfo> languages = [] {
		vector<LanguageInfo> result;
		for (auto &table : LANGUAGE_TABLES) {
			result.push_back(table.info);
		}
		return result;
	}();
	return languages;
}

const LanguageInfo *FindLanguage(const string &code) {
	for (auto &language : Languages()) {
		if (code == language.code) {
			return &language;
		}
	}
	return nullptr;
}

KeywordRule DefaultRuleFor(const string &sql) {
	if (IsOneOf(sql, {"GROUP", "ORDER", "PARTITION"})) {
		return KeywordRule::BEFORE_BY;
	}
	if (sql == "INSERT") {
		return KeywordRule::BEFORE_INTO;
	}
	if (IsOneOf(sql, {"VALUES", "CAST"})) {
		return KeywordRule::BEFORE_PAREN;
	}
	if (IsOneOf(sql, {"INTEGER", "BIGINT", "VARCHAR", "DOUBLE", "DECIMAL", "BOOLEAN", "DATE", "TIME", "TIMESTAMP"})) {
		return KeywordRule::TYPE_NAME;
	}
	if (IsOneOf(sql, {"SHOW", "DESCRIBE", "EXPLAIN", "BEGIN", "COMMIT", "ROLLBACK", "USE", "CREATE", "ALTER", "ANALYZE",
	                  "TRUNCATE"})) {
		return KeywordRule::AT_START;
	}
	if (IsOneOf(sql, {"TABLE", "TABLES", "VIEW", "INDEX", "SCHEMA", "DATABASE", "SEQUENCE", "MACRO", "COLUMN"})) {
		return KeywordRule::OBJECT;
	}
	// by convention functions are written in lower case in the tables above
	if (!sql.empty() && StringUtil::Lower(sql) == sql) {
		return KeywordRule::BEFORE_PAREN;
	}
	return KeywordRule::ALWAYS;
}

vector<KeywordEntry> BuiltinKeywords() {
	vector<KeywordEntry> result;
	for (auto &table : LANGUAGE_TABLES) {
		for (idx_t i = 0; i < table.count; i++) {
			auto &raw = table.keywords[i];
			string sql = raw.sql;
			auto rule = DefaultRuleFor(sql);
			for (auto &word : StringUtil::Split(raw.words, '|')) {
				if (word.empty()) {
					continue;
				}
				KeywordEntry entry;
				entry.language = table.info.code;
				entry.word = word;
				entry.sql = sql;
				entry.rule = rule;
				entry.builtin = true;
				result.push_back(std::move(entry));
			}
		}
	}
	return result;
}

const char *RuleName(KeywordRule rule) {
	switch (rule) {
	case KeywordRule::ALWAYS:
		return "always";
	case KeywordRule::BEFORE_PAREN:
		return "before_paren";
	case KeywordRule::BEFORE_BY:
		return "before_by";
	case KeywordRule::BEFORE_INTO:
		return "before_into";
	case KeywordRule::TYPE_NAME:
		return "type_name";
	case KeywordRule::AT_START:
		return "at_start";
	case KeywordRule::OBJECT:
		return "object";
	default:
		return "unknown";
	}
}

bool TryParseRule(const string &name, KeywordRule &result) {
	auto lower = StringUtil::Lower(name);
	for (auto rule : {KeywordRule::ALWAYS, KeywordRule::BEFORE_PAREN, KeywordRule::BEFORE_BY, KeywordRule::BEFORE_INTO,
	                  KeywordRule::TYPE_NAME, KeywordRule::AT_START, KeywordRule::OBJECT}) {
		if (lower == RuleName(rule)) {
			result = rule;
			return true;
		}
	}
	return false;
}

} // namespace bharatdb
} // namespace duckdb
