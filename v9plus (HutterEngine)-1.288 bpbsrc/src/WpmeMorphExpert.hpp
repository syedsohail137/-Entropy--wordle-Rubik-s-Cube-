// ============================================================================
// BLOCK 1 OF 6: HEADER, CLASS DECLARATION & MORPHEME LEXICON TABLES (E31 v9)
// ============================================================================
#pragma once

#include "CoreTypes.hpp"
#include "ByteBitHeap.hpp"
#include "ParserFSM.hpp"
#include "WikiPreTransform.hpp"
#include <array>
#include <vector>
#include <string_view>
#include <cstdint>
#include <cstring>
#include <algorithm>

namespace v9plus {

// ============================================================================
// v9 TEAM D SPECIALIST (E31_WpmeMorph: Greco-Latin Morpheme Transition Graph)
// Segments alphabetic words online into prefix -> root stem -> bridge -> suffix,
// rescues OOV roots via trailing suffix tail matching, and evaluates
// regime-conditioned consensus ByteBitHeap probabilities.
// ============================================================================
class WpmeMorphExpert {
public:

	static constexpr size_t NUM_PREFIXES = 191;
	static constexpr size_t NUM_STEMS    = 1119;
	static constexpr size_t NUM_SUFFIXES = 261;



	static constexpr uint16_t TOK_WORD_END     = 0;
	static constexpr uint16_t PREFIX_BASE_ID   = 1;
	static constexpr uint16_t STEM_BASE_ID     = PREFIX_BASE_ID + NUM_PREFIXES;
	static constexpr uint16_t SUFFIX_BASE_ID   = STEM_BASE_ID + NUM_STEMS;
	static constexpr size_t   TOTAL_MORPH_TOKS = SUFFIX_BASE_ID + NUM_SUFFIXES;

	static constexpr size_t   BIGRAM_TABLE_SIZE = 32768;
	static constexpr uint32_t BIGRAM_TABLE_MASK = BIGRAM_TABLE_SIZE - 1;
	static constexpr size_t   MAX_WORD_LEN      = 32;
	static constexpr size_t   MAX_CANDIDATES    = 32;

	WpmeMorphExpert()
		: bigramCounts_(BIGRAM_TABLE_SIZE, 0),
		  tokenUnigram_(TOTAL_MORPH_TOKS, 1)
	{
		reset();
	}

	void reset() noexcept;

	// Tier 0: Builds morpheme candidates & ByteBitHeap once per byte at bitIdx == 0
	void prepareByte(const ContextSnapshot& snap) noexcept;

	// Tier 1: O(1) consensus-damped ByteBitHeap bit probability query
	uint16_t predictBit(const ContextSnapshot& snap) const noexcept;

	// End-of-byte: Prunes mismatched candidates, commits completed morphemes & learns bigrams
	void advanceByte(uint8_t completedByte, const ContextSnapshot& snap) noexcept;

private:
	struct Candidate {
		std::string_view text{};
		uint16_t         tokenId   = TOK_WORD_END;
		uint32_t         weight    = 0;
		uint8_t          relOffset = 0; // Offset within text corresponding to current word pos
		bool             isWordEnd = false;
		bool             active    = false;
	};

	std::vector<uint16_t> bigramCounts_;
	std::vector<uint16_t> tokenUnigram_;

	std::array<uint8_t, MAX_WORD_LEN> curWordBuf_{};
	size_t   curWordLen_          = 0;
	size_t   segOffset_           = 0;
	uint16_t lastTokenId_         = TOK_WORD_END;
	uint16_t onsetCtxTok_         = TOK_WORD_END;

	std::array<Candidate, MAX_CANDIDATES> cands_{};
	size_t   candCount_           = 0;
	bool     hasActiveCandidates_ = false;
	uint32_t totalCandWeight_     = 0;

//	std::array<uint32_t, 256> byteWeights_{};
//	ByteBitHeap               bitHeap_{};
//---
	std::array<uint32_t, 256> byteWeights_{};
	std::array<uint16_t, 256> fallbackByteCounts_{};
	ByteBitHeap               bitHeap_{};
	
//---

	static constexpr std::array<std::string_view, NUM_PREFIXES> PREFIXES = {{
			"a", "ab", "ac", "ad", "aero", "af", "after", "agro", "allo", "ambi",
			"an", "andro", "angio", "ante", "anthropo", "anti", "ap", "ar", "arch", "archaeo",
			"as", "astro", "at", "audio", "auto", "back", "baro", "be", "bene", "bi",
			"biblio", "bio", "brachy", "broncho", "by", "cardio", "cata", "centi", "chemo", "chrono",
			"circum", "co", "col", "com", "con", "contra", "cor", "cosmo", "counter", "cross",
			"cryo", "crypto", "cyber", "cyto", "de", "deca", "demi", "demo", "derma", "di",
			"dia", "dis", "down", "dys", "eco", "ef", "electro", "en", "endo", "epi",
			"equi", "ethno", "eu", "ever", "ex", "exo", "extra", "ferro", "fore", "gastro",
			"geo", "gyne", "haemo", "half", "helio", "hemi", "hemo", "hepato", "hetero", "high",
			"histo", "homo", "hydro", "hyper", "hypo", "ideo", "il", "im", "immuno", "in",
			"infra", "inter", "intra", "ir", "iso", "leuco", "litho", "low", "macro", "mal",
			"mega", "melano", "meso", "meta", "micro", "mid", "milli", "mis", "mono", "morpho",
			"multi", "myco", "necro", "neo", "nephro", "neuro", "nitro", "non", "ob", "oc",
			"off", "omni", "op", "ortho", "osteo", "out", "over", "paleo", "pan", "para",
			"patho", "per", "peri", "petro", "pharmaco", "philo", "phono", "photo", "phyto", "pneumo",
			"poly", "post", "pre", "pro", "proto", "pseudo", "psycho", "pyro", "radio", "re",
			"retro", "self", "semi", "socio", "spectro", "step", "stereo", "sub", "sup", "super",
			"sur", "sus", "sym", "syn", "techno", "tele", "thermo", "topo", "toxo", "trans",
			"tri", "ultra", "un", "under", "uni", "up", "vice", "well", "with", "xeno",
			"zoo"
		}
	};

/* 	static constexpr std::array<std::string_view, NUM_PREFIXES> PREFIXES = {{
			"a", "ab", "ac", "ad", "aero", "af", "ambi", "an", "ante", "anti",
			"ap", "ar", "arch", "as", "at", "auto", "be", "bene", "bi", "bio",
			"by", "cata", "centi", "circum", "co", "col", "com", "con", "contra", "cor",
			"counter", "de", "deca", "demi", "di", "dia", "dis", "dys", "ef", "en",
			"endo", "epi", "equi", "eu", "ex", "exo", "extra", "fore", "geo", "hemi",
			"hetero", "homo", "hyper", "hypo", "il", "im", "in", "infra", "inter", "intra",
			"ir", "iso", "macro", "mal", "mega", "meta", "micro", "mid", "milli", "mis",
			"mono", "multi", "neo", "non", "ob", "oc", "omni", "op", "ortho", "out",
			"over", "pan", "para", "per", "peri", "poly", "post", "pre", "pro", "proto",
			"pseudo", "re", "retro", "semi", "sub", "sup", "super", "sur", "sus", "sym",
			"syn", "tele", "trans", "tri", "ultra", "un", "under", "uni", "up", "vice",
			"with"

			
		}
	}; */
/* 
	static constexpr std::array<std::string_view, NUM_STEMS> STEMS = {{
			"act", "acu", "aesthet", "agog", "alg", "alter", "ambi", "ambul", "ami", "amor",
			"andr", "ang", "anim", "ann", "anthrop", "apt", "aqu", "arch", "ard", "arm",
			"art", "aster", "astr", "aud", "aug", "auto", "avi", "bell", "bene", "bib",
			"bibli", "bio", "bon", "brev", "cad", "cant", "cap", "capit", "card", "carn",
			"cast", "caus", "ced", "cent", "centr", "cephal", "cern", "cert", "chron", "cid",
			"cis", "cit", "civ", "clam", "clar", "claud", "clin", "cogn", "cord", "corp",
			"cosm", "crat", "cred", "cresc", "crim", "crit", "cub", "culp", "curr", "cycl",
			"dem", "dent", "derm", "dexter", "dic", "dict", "dign", "doc", "dol", "dom",
			"don", "dorm", "dox", "duc", "duct", "dur", "dyn", "ego", "equ", "erg",
			"err", "esthet", "eth", "eu", "fac", "fact", "fall", "fer", "fid", "fin",
			"flect", "flor", "flu", "fort", "frag", "frater", "fug", "fund", "gam", "gen",
			"geo", "ger", "gnos", "grad", "gram", "graph", "grat", "grav", "greg", "gyn",
			"hab", "helio", "hem", "her", "hetero", "homo", "hydr", "hypn", "icon", "idio",
			"ign", "jac", "ject", "jud", "junct", "jur", "juven", "klept", "labor", "lat",
			"laud", "leg", "lev", "lex", "liber", "lig", "lingu", "linqu", "liter", "loc",
			"log", "loqu", "luc", "lud", "lum", "magn", "mal", "man", "mand", "mar",
			"mater", "medi", "megal", "mem", "mens", "ment", "migr", "min", "mir", "mis",
			"mit", "miss", "mod", "mon", "morph", "mort", "mot", "mov", "mut", "nat",
			"naut", "necr", "neg", "neur", "nom", "nomen", "nov", "nox", "nounc", "numer",
			"ocul", "odont", "onym", "oper", "opt", "or", "ord", "ornith", "ortho", "oss",
			"oste", "pac", "paed", "pan", "pater", "path", "ped", "pel", "pend", "pet",
			"phil", "phob", "phon", "phot", "phys", "plac", "ple", "plic", "plut", "pneu",
			"pod", "pol", "pon", "pop", "port", "pos", "pot", "prehend", "press", "prim",
			"prob", "psych", "pugn", "put", "pyr", "quer", "quir", "radic", "rap", "rect",
			"reg", "rid", "rog", "rupt", "sacr", "sal", "san", "scend", "sci", "scrib",
			"script", "sec", "sed", "sen", "sent", "sequ", "serv", "sign", "simil", "sist",
			"sol", "solv", "somn", "son", "soph", "spec", "spect", "spir", "spond", "sta",
			"stat", "stell", "string", "stru", "sum", "tact", "tang", "techn", "tele", "tempor",
			"ten", "tend", "termin", "terr", "test", "the", "therm", "tom", "tort", "tox",
			"tract", "trib", "trud", "turb", "urb", "vac", "vad", "val", "veh", "ven",
			"ver", "verb", "vert", "vest", "via", "vid", "vis", "vit", "viv", "voc"
		}
	}; */



static constexpr std::array<std::string_view, NUM_STEMS> STEMS = {{
    "abandon", "academ", "accept", "access", "accid", "accord", "account", "achiev", "act", "acu",
    "adapt", "addit", "address", "administ", "admit", "adopt", "advanc", "adventur", "advertis", "aesthet",
    "affair", "affect", "afric", "agenc", "agog", "agre", "agricult", "airlin", "airport", "alban",
    "albert", "album", "alcohol", "alexand", "alg", "allow", "alter", "altern", "ambi", "ambul",
    "amend", "americ", "ami", "amor", "amount", "analy", "ancient", "andr", "ang", "anim",
    "ann", "announc", "answer", "anthrop", "appear", "appli", "appoint", "approach", "approv", "apt",
    "aqu", "arab", "arch", "archit", "ard", "argentin", "argu", "arm", "arrang", "arrest",
    "arriv", "art", "articl", "artist", "assembl", "assist", "associ", "aster", "astr", "athlet",
    "atlant", "attack", "attempt", "attend", "attent", "attorne", "attract", "attribut", "aud", "aug",
    "australi", "austri", "author", "auto", "avail", "averag", "avi", "award", "balanc", "bank",
    "bapt", "battl", "beaut", "belg", "believ", "bell", "bene", "benefit", "bgcolor", "bib",
    "bibli", "bio", "birth", "bishop", "bon", "border", "borough", "branch", "brazil", "brev",
    "bridg", "brit", "broadcast", "build", "bulgar", "bure", "busi", "cad", "californ", "campaign",
    "canad", "cancel", "candid", "cant", "cap", "capit", "captain", "captur", "card", "career",
    "carn", "carolin", "carri", "cast", "castl", "categori", "cathedr", "cathol", "caus", "ced",
    "celebr", "cellpadd", "cellspac", "cens", "cent", "centr", "centur", "cephal", "cern", "cert",
    "challeng", "chamber", "champion", "chang", "channel", "chapter", "charact", "charg", "charter", "chemic",
    "child", "chin", "christ", "chron", "church", "cid", "cinem", "circuit", "cis", "cit",
    "civ", "civil", "claim", "clam", "clar", "class", "claud", "climat", "clin", "cloth",
    "coalit", "coast", "cogn", "collect", "colleg", "colomb", "colon", "color", "colour", "colspan",
    "combin", "comed", "command", "comment", "commerc", "commiss", "commit", "committ", "commun", "compani",
    "compar", "compet", "complet", "complex", "compon", "compos", "comput", "concentr", "concept", "concern",
    "conclud", "condit", "conduct", "confer", "conflict", "congress", "connect", "conquer", "conserv", "consid",
    "consist", "constitut", "construct", "contain", "contest", "continu", "contract", "contribut", "control", "convers",
    "convert", "cooper", "copyright", "cord", "corp", "correct", "cosm", "council", "counti", "countr",
    "cours", "court", "cover", "crat", "creat", "cred", "cresc", "crim", "crit", "cross",
    "cub", "culp", "cultur", "curr", "current", "custom", "cycl", "damag", "dan", "danc",
    "danger", "decad", "decid", "decis", "declar", "declin", "defeat", "defend", "defens", "defin",
    "degre", "delet", "deliv", "dem", "demand", "democr", "dens", "dent", "depart", "depend",
    "depict", "deposit", "depress", "deriv", "derm", "describ", "descript", "design", "desir", "destro",
    "destruct", "detail", "determin", "develop", "devot", "dexter", "dialect", "dic", "dict", "differ",
    "difficult", "dign", "direct", "disambigu", "discov", "discuss", "diseas", "display", "disput", "distanc",
    "distinct", "distinguish", "distribut", "district", "divid", "divis", "doc", "doctrin", "document", "dol",
    "dom", "domain", "domest", "domin", "don", "dorm", "doubl", "dox", "dramat", "draw",
    "driv", "duc", "duct", "dur", "dyn", "econom", "edit", "educ", "effect", "effort",
    "ego", "egypt", "elect", "electr", "element", "elimin", "emerg", "emper", "empir", "employ",
    "encourag", "energ", "engin", "england", "english", "enter", "enterpris", "entertain", "entir", "entit",
    "environ", "episod", "equ", "erg", "err", "escap", "establish", "estat", "esthet", "estim",
    "eth", "ethn", "eu", "europ", "event", "evid", "evolut", "examin", "exampl", "exchang",
    "execut", "exist", "expand", "expans", "expect", "expedit", "experi", "experiment", "explain", "explan",
    "explor", "express", "extend", "extens", "extern", "fac", "facilit", "fact", "factor", "fail",
    "fall", "famil", "famili", "farm", "fashion", "father", "favour", "featur", "feder", "fer",
    "festiv", "fict", "fid", "field", "fight", "figur", "film", "fin", "financ", "finish",
    "finn", "flagicon", "flect", "flight", "flor", "flower", "flu", "follow", "footb", "forc",
    "foreign", "forest", "form", "format", "fort", "found", "frag", "franc", "frater", "free",
    "french", "frequent", "friend", "fug", "funct", "fund", "gam", "garden", "gen", "gener",
    "geo", "geograph", "geolog", "ger", "german", "gnos", "govern", "grad", "gram", "grant",
    "graph", "grat", "grav", "greec", "greek", "greg", "ground", "group", "grow", "guard",
    "gyn", "hab", "handl", "happen", "harb", "headquart", "health", "helio", "help", "hem",
    "her", "heritag", "hetero", "histori", "hold", "hom", "homo", "honour", "hospit", "hous",
    "household", "human", "hungar", "hunt", "hydr", "hypn", "icon", "ident", "idio", "ign",
    "illinoi", "illustr", "imag", "immigr", "impact", "imper", "implement", "import", "improv", "incid",
    "includ", "increas", "independ", "index", "indian", "indic", "individu", "indones", "industr", "influenc",
    "infobox", "inform", "inhabit", "initi", "injur", "institut", "instruct", "instrument", "insur", "integr",
    "intellig", "intend", "interest", "intern", "interpret", "interview", "introduc", "invas", "invent", "invest",
    "investig", "involv", "ireland", "irish", "island", "israel", "issu", "ital", "jac", "japan",
    "ject", "jew", "join", "journal", "jud", "judg", "junct", "jur", "justic", "juven",
    "kill", "kingdom", "klept", "knight", "know", "labor", "land", "languag", "larg", "lat",
    "laud", "launch", "law", "lead", "leagu", "learn", "leav", "leg", "legend", "legisl",
    "letter", "lev", "level", "lex", "liber", "librar", "licens", "lig", "limit", "lingu",
    "link", "linqu", "list", "liter", "liv", "loc", "local", "log", "london", "look",
    "loqu", "luc", "lud", "lum", "machin", "magazin", "magn", "maintain", "major", "mal",
    "man", "manag", "mand", "manufactur", "mar", "marin", "mark", "market", "marri", "mater",
    "mathemat", "matter", "measur", "mechan", "medi", "medic", "megal", "mem", "member", "memor",
    "mens", "ment", "mention", "merg", "messag", "method", "mexic", "migr", "militar", "min",
    "minist", "minor", "mir", "mis", "miss", "missil", "mission", "mod", "model", "modern",
    "mon", "monarch", "month", "monument", "morph", "mort", "mot", "mother", "motion", "mountain",
    "mov", "movement", "movi", "municip", "murder", "museum", "music", "muslim", "mut", "nam",
    "namespac", "nat", "nation", "natur", "naut", "necr", "need", "neg", "negot", "neighbor",
    "netherland", "network", "neur", "newspap", "nom", "nomen", "nomin", "north", "norweg", "not",
    "nov", "novel", "nowiki", "nox", "nounc", "nuclear", "numer", "object", "observ", "obtain",
    "occup", "occur", "ocul", "odont", "offer", "offic", "olymp", "onym", "open", "oper",
    "opinion", "oppos", "opposit", "opt", "or", "ord", "order", "organ", "origin", "ornith",
    "ortho", "oss", "oste", "ottoman", "own", "pac", "paed", "paint", "palac", "palestin",
    "pan", "parent", "parish", "parliament", "part", "particip", "particul", "parti", "pass", "passeng",
    "pater", "path", "patient", "pattern", "payment", "ped", "pel", "pend", "peopl", "perform",
    "period", "perman", "permiss", "pers", "person", "perspect", "pet", "phenomen", "phil", "philosoph",
    "phob", "phon", "phot", "photograph", "phys", "physic", "pictur", "plac", "plan", "planet",
    "plant", "play", "player", "ple", "plic", "plut", "pneu", "pod", "point", "pol",
    "poland", "polic", "polish", "polit", "pon", "pop", "popul", "port", "portug", "pos",
    "posit", "possess", "possibl", "pot", "potenti", "power", "practic", "prefer", "prehend", "prepar",
    "presenc", "present", "presid", "press", "prevent", "previous", "prim", "princ", "principl", "print",
    "prison", "privat", "prob", "problem", "procedur", "process", "produc", "product", "profess", "program",
    "project", "promot", "proper", "properti", "propos", "protect", "protest", "provid", "provinc", "psych",
    "public", "publish", "pugn", "purchas", "purpos", "put", "pyr", "qualit", "quer", "question",
    "quir", "rac", "radic", "railroad", "railway", "rang", "rap", "reach", "react", "read",
    "reason", "rebel", "receiv", "recent", "recogn", "record", "rect", "redirect", "reduc", "refer",
    "referenc", "reform", "reg", "regard", "region", "regist", "regul", "relat", "releas", "relig",
    "remain", "remov", "replac", "report", "repres", "republ", "requir", "research", "reserv", "resid",
    "resist", "resolut", "resourc", "respect", "respond", "respons", "restor", "restrict", "result", "retir",
    "return", "reveal", "revis", "revolut", "rid", "right", "rog", "roman", "romani", "rout",
    "rowspan", "rul", "run", "rupt", "russi", "sacr", "sal", "san", "scend", "school",
    "sci", "scienc", "scient", "scot", "scrib", "script", "search", "season", "sec", "second",
    "secret", "sect", "section", "secur", "sed", "select", "sen", "senat", "sent", "separ",
    "sequ", "seri", "serv", "servic", "settl", "share", "ship", "shoot", "show", "sign",
    "signific", "simil", "sing", "sist", "situat", "social", "societ", "sol", "soldier", "solut",
    "solv", "somn", "son", "soph", "sourc", "south", "soviet", "space", "span", "speak",
    "spec", "speci", "specif", "spect", "speech", "spir", "spond", "sport", "squar", "sta",
    "stadium", "standard", "start", "stat", "state", "station", "stell", "stop", "stor", "stori",
    "strateg", "street", "string", "struct", "structur", "student", "studi", "subject", "succeed", "success",
	"suffer", "suggest", "sum", "suppli", "support", "surfac", "surround", "surviv", "swed", "symbol",
	"system", "tact", "tang", "teach", "techn", "technolog", "tele", "televis", "templat", "tempor",
	"ten", "tend", "termin", "terr", "territor", "test", "the", "theatr", "theor", "therm",
	"thought", "thumbnail", "timestam", "titl", "tom", "tort", "township", "tox", "tract", "tradit",
	"train", "transfer", "translat", "transport", "travel", "treat", "trib", "trud", "turb", "turk",
	"turn", "unit", "univers", "upload", "urb", "usernam", "vac", "vad", "val", "valign",
	"valley", "valu", "vari", "veh", "ven", "ver", "verb", "versi", "vert", "vest",
	"via", "victor", "vid", "view", "villag", "vis", "visit", "vit", "viv", "voc",
	"vot", "walk", "war", "water", "weapon", "websit", "west", "wikiped", "wikitabl", "win",
	"window", "winter", "word", "work", "world", "writ", "writer", "year", "young"
}};

		static constexpr std::array<std::string_view, NUM_SUFFIXES> SUFFIXES = {{
			"abilities", "ability", "able", "ables", "ably", "acious", "acies", "acy", "ade", "age",
			"al", "algia", "ally", "als", "ance", "ances", "ancies", "ancy", "ant", "ants",
			"ar", "ard", "arian", "aries", "arium", "ary", "ate", "ated", "ates", "ating",
			"ation", "ational", "ations", "ative", "atively", "atives", "ator", "ators", "atory", "berg",
			"boro", "borough", "bourne", "bridge", "burg", "burgh", "bury", "chester", "cide", "cracy",
			"crat", "cule", "cy", "dale", "dom", "ed", "edly", "edness", "ee", "eer",
			"en", "ence", "ences", "encies", "ency", "ent", "ently", "ents", "er", "eries",
			"ers", "ery", "es", "escent", "ese", "esque", "ess", "est", "et", "ette",
			"fic", "field", "fold", "ford", "form", "ful", "fully", "fulness", "fy", "gate",
			"geny", "gram", "graph", "graphy", "ham", "haven", "hill", "hood", "hoods", "hurst",
			"ia", "ial", "ially", "ian", "ians", "iatry", "ibilities", "ibility", "ible", "ibly",
			"ic", "ical", "ically", "ice", "ician", "icians", "ics", "id", "ide", "ie",
			"ied", "ier", "iers", "ies", "iest", "ification", "ifications", "ified", "ifier", "ifies",
			"ify", "ifying", "ile", "in", "ine", "ing", "ingly", "ings", "ion", "ional",
			"ions", "ior", "ious", "isation", "ise", "ised", "ises", "ish", "ishly", "ising",
			"ism", "isms", "ist", "istic", "istical", "istically", "ists", "ite", "ities", "itis",
			"ity", "ive", "ively", "iveness", "ives", "ization", "izations", "ize", "ized", "izer",
			"izers", "izes", "izing", "land", "lands", "less", "lessly", "lessness", "let", "like",
			"liness", "ling", "logical", "logist", "logists", "logy", "ly", "mancy", "mania", "ment",
			"mental", "mentally", "ments", "meter", "metry", "most", "mouth", "ness", "nesses", "nomy",
			"ographic", "ographies", "ography", "oid", "ology", "oma", "on", "onym", "or", "ory",
			"ose", "osis", "ous", "ously", "ousness", "pathy", "phile", "phobia", "phone", "phyte",
			"plegia", "pnea", "pool", "port", "rrhea", "s", "scope", "scopy", "ship", "ships",
			"shire", "sion", "sions", "some", "stead", "ster", "stone", "th", "ties", "tion",
			"tional", "tions", "tive", "tively", "tives", "tomy", "ton", "town", "tude", "uous",
			"view", "ville", "ward", "wards", "well", "wich", "wick", "wise", "wood", "worth",
			"y"
		}
	};


/* 	static constexpr std::array<std::string_view, NUM_SUFFIXES> SUFFIXES = {{
			"able", "ably", "acious", "ade", "age", "al", "algia", "ally", "ance", "ancy",
			"ant", "ar", "ard", "arian", "arium", "ary", "ate", "ation", "ational", "ations",
			"ative", "atives", "cide", "cracy", "crat", "cule", "cy", "dom", "ed", "ee",
			"eer", "en", "ence", "ency", "ent", "er", "ers", "ery", "es", "escent",
			"ese", "esque", "ess", "est", "et", "ette", "fic", "fold", "form", "ful",
			"fy", "geny", "gram", "graph", "graphy", "hood", "ia", "ial", "ian", "iatry",
			"ible", "ibly", "ic", "ical", "ically", "ice", "ics", "id", "ide", "ie",
			"ied", "ier", "iers", "ies", "iest", "ified", "ify", "ifying", "ile", "in",
			"ine", "ing", "ings", "ion", "ions", "ior", "ious", "ise", "ish", "ism",
			"ist", "ite", "ities", "itis", "ity", "ive", "ize", "ized", "izing", "less",
			"let", "like", "ling", "logical", "logist", "logists", "logy", "ly", "mancy", "mania",
			"ment", "ments", "meter", "metry", "most", "ness", "nomy", "ographic", "ographies", "ography",
			"oid", "ology", "oma", "on", "onym", "or", "ory", "ose", "osis", "ous",
			"pathy", "phile", "phobia", "phone", "phyte", "plegia", "pnea", "rrhea", "s", "scope",
			"scopy", "ship", "sion", "some", "ster", "th", "ties", "tion", "tions", "tomy",
			"tude", "uous"
		}
	}; */

	static uint8_t toLowerAscii(uint8_t c) noexcept;
	static bool    isLinkingVowel(uint8_t c) noexcept;
	uint32_t       bigramIdx(uint16_t prevTok, uint16_t nextTok) const noexcept;
	uint32_t       scoreToken(uint16_t tokId) const noexcept;
	void           considerCandidate(std::string_view text, uint16_t tokId, uint32_t weight,
	                                 uint8_t relOffset, bool isWordEnd) noexcept;
	void           accumulateOnsetAllMorphemes(const ContextSnapshot& snap) noexcept;
	void           buildSegmentCandidates() noexcept;
	void           rescueTrailingSuffixCandidates() noexcept;
	void           rebuildByteHeap(const ContextSnapshot& snap) noexcept;

	template <size_t N>
	static int     findExactIndex(const std::array<std::string_view, N>& list, std::string_view target) noexcept;
	template <size_t N>
	static bool    hasLongerMatch(const std::array<std::string_view, N>& list, std::string_view cur) noexcept;
///
	uint16_t       matchBestMorpheme(size_t start, size_t end) const noexcept;
	void           recordTokenTransition(uint16_t nextTok) noexcept;
	void           tryCommitSegment() noexcept;
};

// ============================================================================
// BLOCK 2 OF 6: RESET & FULL-ALPHABET ONSET + BYTEBITHEAP PREPARATION
// ============================================================================
inline void WpmeMorphExpert::reset() noexcept {
	std::fill(bigramCounts_.begin(), bigramCounts_.end(), 0);
	std::fill(tokenUnigram_.begin(), tokenUnigram_.end(), 1);

	curWordBuf_.fill(0);
	curWordLen_          = 0;
	segOffset_           = 0;
	lastTokenId_         = TOK_WORD_END;
	onsetCtxTok_         = TOK_WORD_END;
	cands_.fill(Candidate{});
	candCount_           = 0;
	hasActiveCandidates_ = false;
	totalCandWeight_     = 0;
	byteWeights_.fill(0);
	fallbackByteCounts_.fill(0);
	bitHeap_.clear();


}
inline void WpmeMorphExpert::accumulateOnsetAllMorphemes(const ContextSnapshot& snap) noexcept {
	// Condition word-onset morpheme transitions on prevPos + sentenceStart + properNoun + subjectPlural
	onsetCtxTok_ = static_cast<uint16_t>(
	                   (static_cast<uint32_t>(snap.prevPos) << 3) |
	                   (snap.sentenceStart ? 4u : 0u) |
	                   (snap.inProperNounPhrase ? 2u : 0u) |
	                   (snap.subjectIsPlural ? 1u : 0u));
	const bool preferUpper = snap.sentenceStart || snap.inProperNounPhrase ||
	                         (snap.wordShape == WordShape::TITLE || snap.wordShape == WordShape::UPPER);
	auto addMorphemeFirstByte = [&](std::string_view m, uint16_t tokId, uint32_t mult) noexcept {
		if (m.empty()) return;
		const uint32_t bg  = std::min<uint32_t>(bigramCounts_[bigramIdx(onsetCtxTok_, tokId)], 128u);
		const uint32_t uni = std::min<uint32_t>(tokenUnigram_[tokId], 48u);
		const uint32_t w   = ((bg * 6u) + uni) * mult;
		const uint8_t lc   = static_cast<uint8_t>(m[0]);
		const uint8_t uc   = (lc >= 'a' && lc <= 'z') ? static_cast<uint8_t>(lc - 32u) : lc;
		if (lc != uc) {
			uint32_t wUpper = preferUpper ? ((w * 3u) >> 2) : (w >> 3);
			byteWeights_[uc] += std::max<uint32_t>(1u, wUpper);
			byteWeights_[lc] += std::max<uint32_t>(1u, w - wUpper);
		} else {
			byteWeights_[lc] += w;
		}
		totalCandWeight_ += w;
	};
	for (size_t i = 0; i < NUM_PREFIXES; ++i) {
		addMorphemeFirstByte(PREFIXES[i], static_cast<uint16_t>(PREFIX_BASE_ID + i), 4u);
	}
	for (size_t i = 0; i < NUM_STEMS; ++i) {
		addMorphemeFirstByte(STEMS[i], static_cast<uint16_t>(STEM_BASE_ID + i), 4u);
	}
	hasActiveCandidates_ = (totalCandWeight_ > 0);
}
inline void WpmeMorphExpert::rebuildByteHeap(const ContextSnapshot& snap) noexcept {
	byteWeights_.fill(0);
	hasActiveCandidates_ = false;
	totalCandWeight_     = 0;
	if (curWordLen_ == 0 && snap.atWordStart) {
		accumulateOnsetAllMorphemes(snap);
		if (hasActiveCandidates_) {
			bitHeap_.buildFromWeights(byteWeights_);
		} else {
			bitHeap_.clear();
		}
		return;
	}
	for (size_t i = 0; i < candCount_; ++i) {
		const Candidate& c = cands_[i];
		if (!c.active || c.weight == 0) continue;
		if (c.isWordEnd) {
			if (c.relOffset == 0) {
				const uint32_t wTotal = c.weight;
				const uint32_t wSpace = (wTotal * 10u) >> 4;
				const uint32_t wComma = (wTotal * 2u)  >> 4;
				const uint32_t wDot   = (wTotal * 2u)  >> 4;
				const uint32_t wNl    = (wTotal * 1u)  >> 4;
				const uint32_t wOther = wTotal - (wSpace + wComma + wDot + wNl);
				byteWeights_[' ']  += wSpace;
				byteWeights_[',']  += wComma;
				byteWeights_['.']  += wDot;
				byteWeights_['\n'] += wNl;
				byteWeights_[')']  += (wOther >> 1);
				byteWeights_['<']  += (wOther - (wOther >> 1));
				totalCandWeight_     += wTotal;
				hasActiveCandidates_  = true;
			}
		} else if (c.relOffset < c.text.size()) {
			const uint8_t lc = static_cast<uint8_t>(c.text[c.relOffset]);
			const uint8_t uc = (lc >= 'a' && lc <= 'z') ? static_cast<uint8_t>(lc - 32u) : lc;
			if (snap.wordShape == WordShape::UPPER && lc != uc) {
				byteWeights_[uc] += c.weight;
			} else {
				byteWeights_[lc] += c.weight;
			}
			totalCandWeight_     += c.weight;
			hasActiveCandidates_  = true;
		}
	}
/*	
	if (hasActiveCandidates_) {
		bitHeap_.buildFromWeights(byteWeights_);
	} else {
		bitHeap_.clear();
	}
}
inline void WpmeMorphExpert::prepareByte(const ContextSnapshot& snap) noexcept {
	if (snap.inEscapeSeq ||
	        snap.activeBucket == Bucket::NUM_STRUCT_UTF8 ||
	        snap.activeBucket == Bucket::PARTICLE_GLUE)
	{
		hasActiveCandidates_ = false;
		totalCandWeight_     = 0;
		bitHeap_.clear();
		return;
	}
*/	
/* 	if (!hasActiveCandidates_) {
		for (size_t b = 0; b < 256; ++b) {
			byteWeights_[b] = static_cast<uint32_t>(fallbackByteCounts_[b]) + 1u;
		}
		totalCandWeight_     = 1;
		hasActiveCandidates_ = true;
	} */
	
		if (!hasActiveCandidates_) {
		for (size_t b = 0; b < 256; ++b) {
			byteWeights_[b] = static_cast<uint32_t>(fallbackByteCounts_[b]) + 1u;
		}
		totalCandWeight_     = 4;
		hasActiveCandidates_ = true;
	}

	bitHeap_.buildFromWeights(byteWeights_);
}
inline void WpmeMorphExpert::prepareByte(const ContextSnapshot& snap) noexcept {
	if (snap.inEscapeSeq)
	{
		hasActiveCandidates_ = false;
		totalCandWeight_     = 0;
		bitHeap_.clear();
		return;
	}



	
	if (snap.atWordStart) {
		curWordLen_ = 0;
		segOffset_  = 0;
	}
	if (curWordLen_ > 0) {
		bool anyActive = false;
		for (size_t i = 0; i < candCount_; ++i) {
			if (cands_[i].active && cands_[i].weight > 0) {
				anyActive = true;
				break;
			}
		}
		// Populate or rescan morphemes, falling back to trailing suffix rescue on OOV roots
		if (!anyActive && curWordLen_ < MAX_WORD_LEN) {
			buildSegmentCandidates();
			if (candCount_ == 0 && curWordLen_ >= 2) {
				rescueTrailingSuffixCandidates();
			}
		}
	}
	rebuildByteHeap(snap);
}
// ============================================================================
// BLOCK 3 OF 6: TIER-1 O(1) REGIME-AWARE BIT PREDICTOR & END-OF-BYTE FSM
// ============================================================================
inline uint16_t WpmeMorphExpert::predictBit(const ContextSnapshot& snap) const noexcept {
	if (!hasActiveCandidates_ || totalCandWeight_ == 0 || snap.inEscapeSeq) {
		return PROB_HALF;
	}
	const uint16_t rawP = bitHeap_.predictBit(snap.bitIdx, snap.partialByte);
	const uint32_t consensus = (rawP >= PROB_HALF) ? (rawP - PROB_HALF) : (PROB_HALF - rawP);
	// Regime-aware confidence scaling: boost in NOUN_ENTITY & VERB_MORPH
	uint32_t weightScale = (snap.activeBucket == Bucket::VERB_MORPH ||
	                        snap.activeBucket == Bucket::NOUN_ENTITY) ? 6u : 4u;
	uint32_t conf = std::min<uint32_t>(totalCandWeight_ * weightScale, 64u);
	if (consensus > 1600u && totalCandWeight_ >= 2u) {
		conf = std::max<uint32_t>(conf, 58u);
	}
	const uint32_t blended = ((64u - conf) * PROB_HALF + conf * rawP + 32u) >> 6;
	return clampProb(static_cast<int32_t>(blended));
}


//line void WpmeMorphExpert::advanceByte(uint8_t completedByte, const ContextSnapshot& snap) noexcept {
	//if (completedByte == WikiPreTransform::ESC_BYTE || snap.inEscapeSeq) {
	inline void WpmeMorphExpert::advanceByte(uint8_t completedByte, const ContextSnapshot& snap) noexcept {
	if (fallbackByteCounts_[completedByte] < 4096u) {
		++fallbackByteCounts_[completedByte];
	} else {
		for (size_t b = 0; b < 256; ++b) fallbackByteCounts_[b] >>= 1;
	}
	if (completedByte == WikiPreTransform::ESC_BYTE || snap.inEscapeSeq) {

	
		curWordLen_          = 0;
		segOffset_           = 0;
		candCount_           = 0;
		hasActiveCandidates_ = false;
		totalCandWeight_     = 0;
		bitHeap_.clear();
		return;
	}
	uint8_t lc = toLowerAscii(completedByte);
	if (lc >= 'a' && lc <= 'z') {
		if (curWordLen_ == 0) {
			lastTokenId_ = onsetCtxTok_;
			if (curWordLen_ < MAX_WORD_LEN) {
				curWordBuf_[curWordLen_++] = lc;
			}
			buildSegmentCandidates();
			tryCommitSegment();
			return;
		}
		for (size_t i = 0; i < candCount_; ++i) {
			Candidate& c = cands_[i];
			if (!c.active) continue;
			if (c.isWordEnd || c.relOffset >= c.text.size() ||
			        static_cast<uint8_t>(c.text[c.relOffset]) != lc) {
				c.active = false;
			} else {
				++c.relOffset;
			}
		}
		if (curWordLen_ < MAX_WORD_LEN) {
			curWordBuf_[curWordLen_] = lc;
		}
		++curWordLen_;
		tryCommitSegment();
	} else {
		if (curWordLen_ > 0) {
			if (segOffset_ < curWordLen_) {
				uint16_t tailTok = matchBestMorpheme(segOffset_, curWordLen_);
				if (tailTok != TOK_WORD_END) {
					recordTokenTransition(tailTok);
				}
			}
			recordTokenTransition(TOK_WORD_END);
		}
		curWordLen_          = 0;
		segOffset_           = 0;
		candCount_           = 0;
		hasActiveCandidates_ = false;
		totalCandWeight_     = 0;
		bitHeap_.clear();
	}
}
// ============================================================================
// BLOCK 4 OF 6: MORPHEME BIGRAM SCORING & CANDIDATE QUEUE INSERTION
// ============================================================================
inline uint8_t WpmeMorphExpert::toLowerAscii(uint8_t c) noexcept {
	return (c >= 'A' && c <= 'Z') ? static_cast<uint8_t>(c + 32) : c;
}
inline bool WpmeMorphExpert::isLinkingVowel(uint8_t c) noexcept {
	return c == 'o' || c == 'i' || c == 'a' || c == 'e';
}
inline uint32_t WpmeMorphExpert::bigramIdx(uint16_t prevTok, uint16_t nextTok) const noexcept {
	return mix32((static_cast<uint32_t>(prevTok) << 16) | nextTok) & BIGRAM_TABLE_MASK;
}
inline uint32_t WpmeMorphExpert::scoreToken(uint16_t tokId) const noexcept {
	uint32_t bg  = std::min<uint32_t>(bigramCounts_[bigramIdx(lastTokenId_, tokId)], 128u);
	uint32_t uni = std::min<uint32_t>(tokenUnigram_[tokId], 48u);
	return (bg * 5u) + uni;
}
inline void WpmeMorphExpert::considerCandidate(
    std::string_view text, uint16_t tokId, uint32_t weight, uint8_t relOffset, bool isWordEnd) noexcept
{
	if (weight == 0) return;
	for (size_t i = 0; i < candCount_; ++i) {
		if (cands_[i].isWordEnd == isWordEnd &&
		        cands_[i].text == text &&
		        cands_[i].relOffset == relOffset) {
			cands_[i].weight += weight;
			return;
		}
	}
	if (candCount_ < MAX_CANDIDATES) {
		Candidate& c = cands_[candCount_++];
		c.text      = text;
		c.tokenId   = tokId;
		c.weight    = weight;
		c.relOffset = relOffset;
		c.isWordEnd = isWordEnd;
		c.active    = true;
	} else {
		size_t minIdx = 0;
		for (size_t i = 1; i < MAX_CANDIDATES; ++i) {
			if (cands_[i].weight < cands_[minIdx].weight) minIdx = i;
		}
		if (weight > cands_[minIdx].weight) {
			Candidate& c = cands_[minIdx];
			c.text      = text;
			c.tokenId   = tokId;
			c.weight    = weight;
			c.relOffset = relOffset;
			c.isWordEnd = isWordEnd;
			c.active    = true;
		}
	}
}
// ============================================================================
// BLOCK 5 OF 6: SEGMENT CANDIDATE BUILDER & TRAILING SUFFIX RESCUE
// ============================================================================
inline void WpmeMorphExpert::buildSegmentCandidates() noexcept {
	cands_.fill(Candidate{});
	candCount_ = 0;
	const size_t relPos = (curWordLen_ >= segOffset_) ? (curWordLen_ - segOffset_) : 0;
	const uint8_t relU8 = static_cast<uint8_t>(std::min<size_t>(relPos, 255));
	
	///
		std::string_view typedPrefix(
	    reinterpret_cast<const char*>(curWordBuf_.data() + segOffset_), relPos);
	// 1. Word-termination boundary once at least one morpheme segment has committed

/* 	std::string_view typedPrefix(
	    reinterpret_cast<const char*>(curWordBuf_.data() + segOffset_), relPos);
	auto matchesTyped = [&](std::string_view morp) noexcept -> bool {
		return morp.size() > relPos && morp.substr(0, relPos) == typedPrefix;
	};
	// 1. Word-termination boundary once at least one morpheme segment has committed */
	if (segOffset_ > 0 && relPos == 0) {
		uint32_t endWeight = scoreToken(TOK_WORD_END);
		considerCandidate("", TOK_WORD_END, endWeight * 8u, 0, true);
	}
///
		// 2. Leading prefixes at word onset (segOffset_ == 0) via binary search
	if (segOffset_ == 0) {
		for (auto it = std::lower_bound(PREFIXES.begin(), PREFIXES.end(), typedPrefix);
		     it != PREFIXES.end() && it->substr(0, relPos) == typedPrefix; ++it) {
			if (it->size() <= relPos) continue;
			size_t i = static_cast<size_t>(it - PREFIXES.begin());
			uint16_t id = static_cast<uint16_t>(PREFIX_BASE_ID + i);
			considerCandidate(*it, id, scoreToken(id) * 4u, relU8, false);
		}
	}
	// 3. Greco-Latin root stems via binary search (1,119 entries -> ~11 comparisons)
	for (auto it = std::lower_bound(STEMS.begin(), STEMS.end(), typedPrefix);
	     it != STEMS.end() && it->substr(0, relPos) == typedPrefix; ++it) {
		if (it->size() <= relPos) continue;
		size_t i = static_cast<size_t>(it - STEMS.begin());
		uint16_t id = static_cast<uint16_t>(STEM_BASE_ID + i);
		considerCandidate(*it, id, scoreToken(id) * 4u, relU8, false);
	}
	// 4. Derivational & inflectional suffixes via binary search
	if (segOffset_ > 0 || curWordLen_ >= 2) {
		for (auto it = std::lower_bound(SUFFIXES.begin(), SUFFIXES.end(), typedPrefix);
		     it != SUFFIXES.end() && it->substr(0, relPos) == typedPrefix; ++it) {
			if (it->size() <= relPos) continue;
			size_t i = static_cast<size_t>(it - SUFFIXES.begin());
			uint16_t id = static_cast<uint16_t>(SUFFIX_BASE_ID + i);
			considerCandidate(*it, id, scoreToken(id) * 5u, relU8, false);
		}
	}
}
inline void WpmeMorphExpert::rescueTrailingSuffixCandidates() noexcept {
	// Scan trailing sub-slices of curWordBuf_ (e.g. "walk-in[g]", "nation-al[ly]")
	// to rescue suffix completions even when the root stem is outside STEMS.
	const size_t minStart = (curWordLen_ > 10) ? (curWordLen_ - 10) : 1;
	for (size_t start = minStart; start < curWordLen_; ++start) {
		const size_t subLen = curWordLen_ - start;
		const uint8_t subU8 = static_cast<uint8_t>(subLen);
		std::string_view tail(
		    reinterpret_cast<const char*>(curWordBuf_.data() + start), subLen);
		for (auto it = std::lower_bound(SUFFIXES.begin(), SUFFIXES.end(), tail);
		     it != SUFFIXES.end() && it->substr(0, subLen) == tail; ++it) {
			if (it->size() <= subLen) continue;
			size_t i = static_cast<size_t>(it - SUFFIXES.begin());
			uint16_t id = static_cast<uint16_t>(SUFFIX_BASE_ID + i);
			// Weight longer suffix matches higher so specific tails win
			uint32_t w = scoreToken(id) * (2u + static_cast<uint32_t>(subLen));
			considerCandidate(*it, id, w, subU8, false);
		}
	}
}
template <size_t N>
inline int WpmeMorphExpert::findExactIndex(
    const std::array<std::string_view, N>& list, std::string_view target) noexcept
{
	auto it = std::lower_bound(list.begin(), list.end(), target);
	if (it != list.end() && *it == target) {
		return static_cast<int>(it - list.begin());
	}
	return -1;
}
template <size_t N>
inline bool WpmeMorphExpert::hasLongerMatch(
    const std::array<std::string_view, N>& list, std::string_view cur) noexcept
{
	auto it = std::lower_bound(list.begin(), list.end(), cur);
	if (it != list.end() && *it == cur) {
		++it;
	}
	return (it != list.end() && it->size() > cur.size() && it->substr(0, cur.size()) == cur);
}


// ============================================================================
// BLOCK 6 OF 6: MORPHEME MATCHING, BIGRAM TRANSITION RECORDING & COMMIT
// ============================================================================
inline uint16_t WpmeMorphExpert::matchBestMorpheme(size_t start, size_t end) const noexcept {
	if (end <= start) return TOK_WORD_END;
	std::string_view sv(reinterpret_cast<const char*>(curWordBuf_.data() + start), end - start);
	int stemIdx = findExactIndex(STEMS, sv);
	if (stemIdx >= 0) return static_cast<uint16_t>(STEM_BASE_ID + stemIdx);
	if (start == 0) {
		int prefIdx = findExactIndex(PREFIXES, sv);
		if (prefIdx >= 0) return static_cast<uint16_t>(PREFIX_BASE_ID + prefIdx);
	} else {
		int sufIdx = findExactIndex(SUFFIXES, sv);
		if (sufIdx >= 0) return static_cast<uint16_t>(SUFFIX_BASE_ID + sufIdx);
	}
	return TOK_WORD_END;
}
inline void WpmeMorphExpert::recordTokenTransition(uint16_t nextTok) noexcept {
	uint32_t idx = bigramIdx(lastTokenId_, nextTok);
	if (bigramCounts_[idx] < 4096u) {
		++bigramCounts_[idx];
	}
	if (tokenUnigram_[nextTok] < 4096u) {
		++tokenUnigram_[nextTok];
	}
	lastTokenId_ = nextTok;
}
inline void WpmeMorphExpert::tryCommitSegment() noexcept {
	size_t len = curWordLen_ - segOffset_;
	if (len < 2) return;
	std::string_view cur(reinterpret_cast<const char*>(curWordBuf_.data() + segOffset_), len);
	// 1. Commit maximal prefix at word onset (require >=3 chars for direct commit
	//    to avoid false splits on short words like "read", "real", "desk")
	if (segOffset_ == 0) {
		if (len >= 3 && !hasLongerMatch(PREFIXES, cur) && !hasLongerMatch(STEMS, cur)) {
			int prefIdx = findExactIndex(PREFIXES, cur);
			if (prefIdx >= 0) {
				recordTokenTransition(static_cast<uint16_t>(PREFIX_BASE_ID + prefIdx));
				segOffset_ = curWordLen_;
				buildSegmentCandidates();
				return;
			}
			std::string_view prevPref = cur.substr(0, len - 1);
			int prevPrefIdx = findExactIndex(PREFIXES, prevPref);
			if (prevPrefIdx >= 0) {
				recordTokenTransition(static_cast<uint16_t>(PREFIX_BASE_ID + prevPrefIdx));
				segOffset_ = curWordLen_ - 1;
				buildSegmentCandidates();
				// Re-apply the already-typed trailing character to the new candidate set
				uint8_t tailChar = curWordBuf_[curWordLen_ - 1];
				for (size_t k = 0; k < candCount_; ++k) {
					Candidate& c = cands_[k];
					if (!c.active) continue;
					if (c.isWordEnd || c.relOffset >= c.text.size() ||
					        static_cast<uint8_t>(c.text[c.relOffset]) != tailChar) {
						c.active = false;
					} else {
						++c.relOffset;
					}
				}
				return;
			}
		}
	}
	// 2. Commit maximal root stem (and bridge single connecting vowel 'o'/'i'/'a'/'e')
	if (!hasLongerMatch(STEMS, cur)) {
		int stemIdx = findExactIndex(STEMS, cur);
		if (stemIdx >= 0) {
			recordTokenTransition(static_cast<uint16_t>(STEM_BASE_ID + stemIdx));
			segOffset_ = curWordLen_;
			buildSegmentCandidates();
			return;
		}
		if (len >= 4 && isLinkingVowel(cur[len - 1])) {
			std::string_view stemPart = cur.substr(0, len - 1);
			int partIdx = findExactIndex(STEMS, stemPart);
			if (partIdx >= 0) {
				recordTokenTransition(static_cast<uint16_t>(STEM_BASE_ID + partIdx));
				segOffset_ = curWordLen_; // Consume stem + linking vowel cleanly
				buildSegmentCandidates();
				return;
			}
		}
	}
	// 3. Commit maximal suffix once past initial segment
	if (segOffset_ > 0 && !hasLongerMatch(SUFFIXES, cur)) {
		int sufIdx = findExactIndex(SUFFIXES, cur);
		if (sufIdx >= 0) {
			recordTokenTransition(static_cast<uint16_t>(SUFFIX_BASE_ID + sufIdx));
			segOffset_ = curWordLen_;
			buildSegmentCandidates();
			return;
		}
	}
}

///
} // namespace v9plus