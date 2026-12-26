// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// The rules and the list of exceptions below were written for this module.
// The method (reading left to right, the first rule whose letters and
// contexts fit) is the one the US Naval Research Laboratory published in
// 1976; the table is not theirs.
#include "Text.hpp"
#include <cstring>

namespace stefn {

static const char* const NAMES[SOUNDS] = {
	"IY", "IH", "EH", "AE", "AA", "AO", "AH", "UH", "UW", "ER", "AX", "EY", "AY", "OY", "AW", "OW",
	"P", "B", "T", "D", "K", "G", "CH", "JH", "F", "V", "TH", "DH", "S", "Z", "SH", "ZH", "HH",
	"M", "N", "NG", "L", "R", "W", "Y"};

const char* soundName(int s) { return s >= 0 && s < SOUNDS ? NAMES[s] : "?"; }

int soundNamed(const std::string& code) {
	std::string up;
	for (char c : code)
		up += (c >= 'a' && c <= 'z') ? (char) (c - 32) : c;
	for (int s = 0; s < SOUNDS; s++)
		if (up == NAMES[s])
			return s;
	return -1;
}

static std::vector<uint8_t> sounds(const char* codes) {
	std::vector<uint8_t> out;
	std::string one;
	for (const char* p = codes;; p++) {
		if (*p == ' ' || *p == 0) {
			const int s = one.empty() ? -1 : soundNamed(one);
			if (s >= 0)
				out.push_back((uint8_t) s);
			one.clear();
			if (*p == 0)
				break;
		}
		else
			one += *p;
	}
	return out;
}

// ---------------------------------------------------------------- exceptions
//
// Common words whose spelling does not say how they sound.

struct Exception {
	const char* word;
	const char* codes;
};
static const Exception EXCEPTIONS[] = {
	{"the", "DH AX"}, {"of", "AH V"}, {"a", "AX"}, {"to", "T UW"}, {"into", "IH N T UW"}, {"onto", "AA N T UW"}, {"do", "D UW"}, {"does", "D AH Z"}, {"doing", "D UW IH NG"},
	{"done", "D AH N"}, {"go", "G OW"}, {"goes", "G OW Z"}, {"gone", "G AO N"}, {"you", "Y UW"}, {"your", "Y AO R"}, {"yours", "Y AO R Z"}, {"you're", "Y AO R"},
	{"was", "W AH Z"}, {"were", "W ER"}, {"are", "AA R"}, {"is", "IH Z"}, {"as", "AE Z"}, {"has", "HH AE Z"}, {"his", "HH IH Z"}, {"have", "HH AE V"}, {"having", "HH AE V IH NG"},
	{"this", "DH IH S"}, {"that", "DH AE T"}, {"these", "DH IY Z"}, {"those", "DH OW Z"}, {"they", "DH EY"}, {"them", "DH EH M"}, {"then", "DH EH N"}, {"than", "DH AE N"},
	{"there", "DH EH R"}, {"their", "DH EH R"}, {"they're", "DH EH R"}, {"though", "DH OW"}, {"although", "AO L DH OW"}, {"thus", "DH AH S"}, {"with", "W IH TH"},
	{"one", "W AH N"}, {"once", "W AH N S"}, {"two", "T UW"}, {"four", "F AO R"}, {"eight", "EY T"}, {"who", "HH UW"}, {"whose", "HH UW Z"}, {"whom", "HH UW M"}, {"what", "W AH T"},
	{"where", "W EH R"}, {"said", "S EH D"}, {"says", "S EH Z"}, {"again", "AX G EH N"}, {"against", "AX G EH N S T"}, {"any", "EH N IY"}, {"many", "M EH N IY"},
	{"some", "S AH M"}, {"come", "K AH M"}, {"comes", "K AH M Z"}, {"become", "B IH K AH M"}, {"welcome", "W EH L K AX M"}, {"something", "S AH M TH IH NG"}, {"someone", "S AH M W AH N"},
	{"nothing", "N AH TH IH NG"}, {"none", "N AH N"}, {"other", "AH DH ER"}, {"another", "AX N AH DH ER"}, {"mother", "M AH DH ER"}, {"brother", "B R AH DH ER"}, {"father", "F AA DH ER"},
	{"love", "L AH V"}, {"above", "AX B AH V"}, {"glove", "G L AH V"}, {"move", "M UW V"}, {"prove", "P R UW V"}, {"lose", "L UW Z"}, {"cover", "K AH V ER"}, {"discover", "D IH S K AH V ER"},
	{"could", "K UH D"}, {"would", "W UH D"}, {"should", "SH UH D"}, {"people", "P IY P AX L"}, {"been", "B IH N"}, {"through", "TH R UW"}, {"enough", "IH N AH F"},
	{"rough", "R AH F"}, {"tough", "T AH F"}, {"cough", "K AO F"}, {"laugh", "L AE F"}, {"touch", "T AH CH"}, {"young", "Y AH NG"}, {"country", "K AH N T R IY"}, {"trouble", "T R AH B AX L"},
	{"double", "D AH B AX L"}, {"blood", "B L AH D"}, {"flood", "F L AH D"}, {"food", "F UW D"}, {"mood", "M UW D"}, {"son", "S AH N"}, {"won", "W AH N"}, {"front", "F R AH N T"},
	{"month", "M AH N TH"}, {"money", "M AH N IY"}, {"honey", "HH AH N IY"}, {"monday", "M AH N D EY"}, {"among", "AX M AH NG"}, {"wonder", "W AH N D ER"}, {"company", "K AH M P AX N IY"},
	{"from", "F R AH M"}, {"upon", "AX P AA N"}, {"about", "AX B AW T"}, {"around", "AX R AW N D"}, {"away", "AX W EY"}, {"ago", "AX G OW"}, {"alone", "AX L OW N"}, {"along", "AX L AO NG"},
	{"across", "AX K R AO S"}, {"afraid", "AX F R EY D"}, {"alive", "AX L AY V"}, {"apart", "AX P AA R T"}, {"appear", "AX P IH R"}, {"ahead", "AX HH EH D"}, {"awake", "AX W EY K"},
	{"aware", "AX W EH R"}, {"amount", "AX M AW N T"}, {"avoid", "AX V OY D"}, {"attack", "AX T AE K"}, {"agree", "AX G R IY"}, {"allow", "AX L AW"}, {"arrive", "AX R AY V"},
	{"how", "HH AW"}, {"now", "N AW"}, {"cow", "K AW"}, {"give", "G IH V"}, {"given", "G IH V AX N"}, {"live", "L IH V"}, {"river", "R IH V ER"}, {"get", "G EH T"}, {"getting", "G EH T IH NG"},
	{"girl", "G ER L"}, {"gift", "G IH F T"}, {"begin", "B IH G IH N"}, {"began", "B IH G AE N"}, {"together", "T AX G EH DH ER"}, {"forget", "F ER G EH T"}, {"forgive", "F ER G IH V"},
	{"finger", "F IH NG G ER"}, {"anger", "AE NG G ER"}, {"tiger", "T AY G ER"}, {"target", "T AA R G AX T"}, {"gear", "G IH R"}, {"danger", "D EY N JH ER"},
	{"hour", "AW ER"}, {"honest", "AA N AX S T"}, {"eye", "AY"}, {"eyes", "AY Z"}, {"every", "EH V R IY"}, {"very", "V EH R IY"}, {"busy", "B IH Z IY"}, {"sugar", "SH UH G ER"},
	{"sure", "SH UH R"}, {"minute", "M IH N AX T"}, {"study", "S T AH D IY"}, {"answer", "AE N S ER"}, {"iron", "AY ER N"}, {"island", "AY L AX N D"}, {"machine", "M AX SH IY N"},
	{"police", "P AX L IY S"}, {"ocean", "OW SH AX N"}, {"bus", "B AH S"}, {"gas", "G AE S"}, {"yes", "Y EH S"}, {"plus", "P L AH S"}, {"us", "AH S"}, {"lost", "L AO S T"}, {"cost", "K AO S T"},
	{"both", "B OW TH"}, {"only", "OW N L IY"}, {"great", "G R EY T"}, {"break", "B R EY K"}, {"steak", "S T EY K"}, {"bear", "B EH R"}, {"wear", "W EH R"}, {"tear", "T IH R"},
	{"heart", "HH AA R T"}, {"friend", "F R EH N D"}, {"build", "B IH L D"}, {"built", "B IH L T"}, {"buy", "B AY"}, {"guy", "G AY"}, {"shoe", "SH UW"}, {"shoes", "SH UW Z"},
	{"woman", "W UH M AX N"}, {"women", "W IH M AX N"}, {"water", "W AO T ER"}, {"human", "HH Y UW M AX N"}, {"few", "F Y UW"}, {"view", "V Y UW"}, {"beauty", "B Y UW T IY"},
	{"don't", "D OW N T"}, {"won't", "W OW N T"}, {"can't", "K AE N T"}, {"i'm", "AY M"}, {"i'll", "AY L"}, {"i've", "AY V"}, {"it's", "IH T S"}, {"isn't", "IH Z AX N T"},
	{"didn't", "D IH D AX N T"}, {"doesn't", "D AH Z AX N T"}, {"we're", "W IH R"}, {"that's", "DH AE T S"}, {"what's", "W AH T S"}, {"let's", "L EH T S"}, {"there's", "DH EH R Z"},
	{"hi", "HH AY"}, {"okay", "OW K EY"}, {"ok", "OW K EY"}, {"oh", "OW"}, {"hello", "HH AX L OW"}, {"case", "K EY S"}, {"base", "B EY S"}, {"house", "HH AW S"}, {"also", "AO L S OW"},
	{"basic", "B EY S IH K"}, {"purpose", "P ER P AX S"}, {"promise", "P R AA M AX S"}, {"chase", "CH EY S"}, {"loose", "L UW S"}, {"character", "K EH R AX K T ER"},
	{"chaos", "K EY AA S"}, {"stomach", "S T AH M AX K"}, {"ache", "EY K"}, {"animal", "AE N AX M AX L"}, {"family", "F AE M AX L IY"}, {"different", "D IH F ER AX N T"},
	{"important", "IH M P AO R T AX N T"}, {"sometimes", "S AH M T AY M Z"}, {"children", "CH IH L D R AX N"}, {"second", "S EH K AX N D"}, {"idea", "AY D IY AX"}, {"real", "R IY L"},
	{"mountain", "M AW N T AX N"}, {"certain", "S ER T AX N"}, {"signal", "S IH G N AX L"}, {"engine", "EH N JH AX N"}, {"control", "K AX N T R OW L"}, {"silence", "S AY L AX N S"},
	{"body", "B AA D IY"}, {"error", "EH R ER"}, {"heard", "HH ER D"}, {"being", "B IY IH NG"}, {"sentence", "S EH N T AX N S"}, {"example", "IH G Z AE M P AX L"},
	{"metal", "M EH T AX L"}, {"medal", "M EH D AX L"}, {"pedal", "P EH D AX L"}, {"petal", "P EH T AX L"}, {"moral", "M AO R AX L"}, {"coral", "K AO R AX L"},
	{"oven", "AH V AX N"}, {"dozen", "D AH Z AX N"}, {"risen", "R IH Z AX N"}, {"driven", "D R IH V AX N"}, {"linen", "L IH N AX N"}, {"color", "K AH L ER"}, {"colour", "K AH L ER"},
	{"honor", "AA N ER"}, {"tenor", "T EH N ER"}, {"copy", "K AA P IY"}, {"tiny", "T AY N IY"}, {"radio", "R EY D IY OW"}, {"robot", "R OW B AA T"}, {"obey", "OW B EY"},
	{"program", "P R OW G R AE M"}, {"protect", "P R AX T EH K T"}, {"process", "P R AA S EH S"}, {"today", "T AX D EY"}, {"tomorrow", "T AX M AA R OW"}, {"tonight", "T AX N AY T"},
	{"device", "D IH V AY S"}, {"advice", "AE D V AY S"}, {"notice", "N OW T AX S"}, {"evening", "IY V N IH NG"}, {"evil", "IY V AX L"}, {"movement", "M UW V M AX N T"},
	{"finally", "F AY N AX L IY"}, {"breathe", "B R IY DH"}, {"visa", "V IY Z AX"}, {"hero", "HH IH R OW"}, {"talent", "T AE L AX N T"}, {"parent", "P EH R AX N T"},
	{"present", "P R EH Z AX N T"}, {"seven", "S EH V AX N"}, {"never", "N EH V ER"}, {"ever", "EH V ER"}, {"over", "OW V ER"}, {"nature", "N EY CH ER"}, {"useful", "Y UW S F AX L"}, {"destroy", "D IH S T R OY"}, {"electric", "IH L EH K T R IH K"}, {"computer", "K AX M P Y UW T ER"},
	{"patient", "P EY SH AX N T"}, {"social", "S OW SH AX L"}, {"exact", "IH G Z AE K T"}, {"wind", "W IH N D"}, {"tongue", "T AH NG"}, {"lead", "L IY D"}, {"hundred", "HH AH N D R AX D"},
	{"thousand", "TH AW Z AX N D"}, {"factory", "F AE K T ER IY"}, {"industry", "IH N D AX S T R IY"}, {"circuit", "S ER K AX T"}, {"frequency", "F R IY K W AX N S IY"},
	{"resonance", "R EH Z AX N AX N S"}, {"oscillator", "AA S AX L EY T ER"}, {"sequence", "S IY K W AX N S"}, {"rhythm", "R IH DH AX M"}, {"bass", "B EY S"}, {"chord", "K AO R D"},
	{"zero", "Z IH R OW"}, {"eleven", "IH L EH V AX N"}, {"twelve", "T W EH L V"}, {"raskeld", "R AE S K EH L D"}, {"stefn", "S T EH V AX N"},
};
static const int EXCEPTION_COUNT = (int) (sizeof EXCEPTIONS / sizeof EXCEPTIONS[0]);

int exceptionCount() { return EXCEPTION_COUNT; }
const char* exceptionWord(int i) { return i >= 0 && i < EXCEPTION_COUNT ? EXCEPTIONS[i].word : ""; }
const char* exceptionSounds(int i) { return i >= 0 && i < EXCEPTION_COUNT ? EXCEPTIONS[i].codes : ""; }

// ---------------------------------------------------------------- rules
//
// Each rule: these letters (`match`), with `left` before them and `right`
// after, are these sounds. In a context a small letter is itself, and:
//   _  the edge of the word          V  one or more vowel letters (a e i o u y)
//   C  one consonant letter (not x, which is two sounds)
//           *  no consonants, or any number
//   D  one voiced consonant          F  one of e, i, y
//   S  (right only) the rest of the word is an ending: e, es, ed, er, ers,
//      ing, ings, ely, eless, eful, ement, ements, eness
// The first rule that fits, reading down, is used.

struct Rule {
	const char* left;
	const char* match;
	const char* right;
	const char* codes;
};
static const Rule RULES[] = {
	// a
	{"", "augh", "", "AO"}, {"", "air", "", "EH R"}, {"", "ai", "", "EY"}, {"", "ay", "", "EY"}, {"", "au", "", "AO"}, {"", "aw", "", "AO"},
	{"VC", "ally", "_", "AX L IY"}, {"V*", "al", "_", "AX L"}, {"V*", "als", "_", "AX L Z"}, {"", "alk", "", "AO K"}, {"", "all", "_", "AO L"}, {"", "all", "s_", "AO L"}, {"", "al", "m_", "AA"},
	{"", "alt", "", "AO L T"}, {"", "ald", "", "AO L D"}, {"_", "alw", "", "AO L W"}, {"_", "alm", "ost", "AO L M"},
	{"C", "are", "_", "EH R"}, {"w", "ar", "", "AO R"}, {"", "arr", "", "AE R"}, {"", "ar", "_", "AA R"}, {"", "ar", "C", "AA R"}, {"_", "ar", "V", "AX R"}, {"", "ar", "V", "EH R"},
	{"w", "a", "sh", "AA"}, {"w", "a", "tch", "AA"}, {"w", "a", "n", "AA"}, {"sw", "a", "", "AA"}, {"qu", "a", "l", "AA"}, {"qu", "a", "nt", "AA"},
	{"_*", "a", "ble_", "EY"}, {"", "a", "tion", "EY"}, {"", "a", "sion", "EY"}, {"", "a", "nge", "EY"}, {"", "a", "ste", "EY"}, {"_*", "a", "Cy_", "EY"},
	{"_*", "a", "Cal_", "EY"}, {"_*", "a", "Cals_", "EY"}, {"_*", "a", "Cen_", "EY"}, {"_*", "a", "Cens_", "EY"}, {"_*", "a", "Cus_", "EY"}, {"_*", "a", "Cor_", "EY"}, {"_*", "a", "Cors_", "EY"}, {"_*", "a", "Co_", "EY"}, {"_*", "a", "Cos_", "EY"}, {"_*", "a", "Ca_", "EY"}, {"_*", "a", "Cas_", "EY"}, {"_*", "a", "Cent_", "EY"}, {"_*", "a", "Cant_", "EY"},
	{"", "all", "ed_", "AO L"}, {"", "all", "ing_", "AO L"}, {"V*", "as", "_", "AX S"}, {"V*", "age", "_", "IH JH"}, {"V*", "ate", "_", "EY T"}, {"", "a", "CS", "EY"}, {"V*", "a", "_", "AX"}, {"", "a", "", "AE"},
	// b
	{"", "bb", "", "B"}, {"m", "b", "_", ""}, {"", "b", "", "B"},
	// c
	{"", "ch", "r", "K"}, {"s", "ch", "", "K"}, {"e", "ch", "o", "K"}, {"te", "ch", "", "K"}, {"me", "ch", "", "K"}, {"", "ch", "em", "K"}, {"", "ch", "", "CH"},
	{"", "ck", "", "K"}, {"", "cc", "F", "K S"}, {"", "cc", "", "K"}, {"", "ci", "a", "SH"}, {"", "ci", "o", "SH"}, {"", "ce", "a", "SH"}, {"s", "c", "F", ""}, {"", "c", "F", "S"}, {"", "c", "", "K"},
	// d
	{"", "dd", "", "D"}, {"", "dge", "", "JH"}, {"", "dg", "", "JH"}, {"", "d", "", "D"},
	// e
	{"t", "ed", "_", "IH D"}, {"d", "ed", "_", "IH D"}, {"V*p", "ed", "_", "T"}, {"V*k", "ed", "_", "T"}, {"V*f", "ed", "_", "T"}, {"V*s", "ed", "_", "T"}, {"V*x", "ed", "_", "T"},
	{"V*h", "ed", "_", "T"}, {"V*c", "ed", "_", "T"}, {"V*", "ed", "_", "D"},
	{"s", "es", "_", "IH Z"}, {"z", "es", "_", "IH Z"}, {"x", "es", "_", "IH Z"}, {"ch", "es", "_", "IH Z"}, {"sh", "es", "_", "IH Z"}, {"c", "es", "_", "IH Z"}, {"g", "es", "_", "IH Z"},
	{"V*p", "es", "_", "S"}, {"V*k", "es", "_", "S"}, {"V*f", "es", "_", "S"}, {"V*t", "es", "_", "S"}, {"V*", "es", "_", "Z"},
	{"C", "ely", "_", "L IY"}, {"C", "eful", "_", "F AX L"}, {"C", "eless", "_", "L AX S"}, {"C", "eness", "_", "N AX S"}, {"C", "ement", "_", "M AX N T"}, {"C", "ements", "_", "M AX N T S"},
	{"_*", "e", "_", "IY"}, {"", "ee", "", "IY"}, {"", "ear", "C", "ER"}, {"", "ear", "", "IH R"}, {"", "ead", "_", "EH D"}, {"", "ea", "dy", "EH"}, {"", "ea", "th_", "EH"}, {"", "ea", "ther", "EH"}, {"", "ea", "lth", "EH"}, {"", "ea", "sure", "EH"},
	{"", "ea", "vy", "EH"}, {"", "eau", "", "OW"}, {"", "ea", "", "IY"}, {"", "eigh", "", "EY"}, {"c", "ei", "", "IY"}, {"", "ei", "", "EY"}, {"", "ey", "_", "IY"}, {"", "ey", "", "EY"},
	{"", "eu", "", "Y UW"}, {"", "ew", "", "UW"}, {"", "err", "", "EH R"}, {"", "ere", "_", "IH R"}, {"", "er", "_", "ER"}, {"", "ers", "_", "ER Z"}, {"", "er", "C", "ER"}, {"", "er", "V", "EH R"},
	{"V*m", "ent", "_", "AX N T"}, {"V*", "ent", "_", "AX N T"}, {"V*", "ence", "_", "AX N S"}, {"V*", "ess", "_", "AX S"}, {"V*", "en", "_", "AX N"}, {"V*", "em", "_", "AX M"}, {"V*", "ems", "_", "AX M Z"}, {"V*", "el", "_", "AX L"}, {"V*", "et", "_", "AX T"},
	{"_*", "e", "Cal_", "IY"}, {"_*", "e", "Cals_", "IY"}, {"_*", "e", "Cen_", "IY"}, {"_*", "e", "Cens_", "IY"}, {"_*", "e", "Cus_", "IY"}, {"_*", "e", "Cor_", "IY"}, {"_*", "e", "Cors_", "IY"}, {"_*", "e", "Co_", "IY"}, {"_*", "e", "Cos_", "IY"}, {"_*", "e", "Ca_", "IY"}, {"_*", "e", "Cas_", "IY"}, {"_*", "e", "Cent_", "IY"}, {"_*", "e", "Cant_", "IY"},
	{"", "e", "Ce_", "IY"}, {"_b", "e", "CV", "IH"}, {"_b", "e", "tw", "IH"}, {"_b", "e", "h", "IH"}, {"_b", "e", "y", "IH"}, {"_d", "e", "CV", "IH"}, {"_r", "e", "CV", "IH"}, {"", "e", "_", ""}, {"", "e", "", "EH"},
	// f
	{"", "ff", "", "F"}, {"C", "ful", "_", "F AX L"}, {"", "f", "", "F"},
	// g
	{"", "gg", "", "G"}, {"", "gh", "t", ""}, {"V", "gh", "_", ""}, {"", "gh", "", "G"}, {"", "gn", "_", "N"}, {"_", "gn", "", "N"}, {"", "ge", "_", "JH"}, {"", "g", "F", "JH"}, {"", "g", "", "G"},
	// h
	{"V", "h", "_", ""}, {"V", "h", "C", ""}, {"", "h", "", "HH"},
	// i
	{"_", "i", "_", "AY"}, {"", "igh", "", "AY"}, {"_*", "ies", "_", "AY Z"}, {"", "ies", "_", "IY Z"}, {"_*", "ied", "_", "AY D"}, {"", "ied", "_", "IY D"}, {"_*", "ie", "_", "AY"}, {"", "ie", "_", "IY"},
	{"", "ier", "_", "IY ER"}, {"", "iet", "", "AY AX T"}, {"", "ie", "nc", "AY AX"}, {"", "ie", "nt", "AY AX"}, {"", "ie", "", "IY"},
	{"", "irr", "", "IH R"}, {"", "ire", "_", "AY ER"}, {"", "ir", "_", "ER"}, {"", "ir", "C", "ER"},
	{"V*", "i", "ve_", "IH"}, {"V*", "i", "ce_", "IH"}, {"V*", "is", "_", "IH S"}, {"V*", "ic", "_", "IH K"}, {"", "i", "nd_", "AY"}, {"", "i", "ld_", "AY"}, {"", "i", "gn", "AY"},
	{"l", "io", "n", "Y AX"}, {"n", "io", "n", "Y AX"}, {"_*", "i", "o", "AY"}, {"_*", "i", "a", "AY"}, {"C", "i", "o", "IY"}, {"C", "i", "a", "IY"}, {"C", "i", "u", "IY"},
	{"_*", "i", "Cal_", "AY"}, {"_*", "i", "Cals_", "AY"}, {"_*", "i", "Cen_", "AY"}, {"_*", "i", "Cens_", "AY"}, {"_*", "i", "Cus_", "AY"}, {"_*", "i", "Cor_", "AY"}, {"_*", "i", "Cors_", "AY"}, {"_*", "i", "Co_", "AY"}, {"_*", "i", "Cos_", "AY"}, {"_*", "i", "Ca_", "AY"}, {"_*", "i", "Cas_", "AY"}, {"_*", "i", "Cent_", "AY"}, {"_*", "i", "Cant_", "AY"},
	{"", "i", "mb_", "AY"}, {"", "i", "que", "IY"}, {"", "i", "CS", "AY"}, {"_*", "i", "_", "AY"}, {"", "i", "_", "IY"}, {"", "i", "", "IH"},
	// j k
	{"", "j", "", "JH"}, {"_", "kn", "", "N"}, {"", "k", "", "K"},
	// l
	{"", "ll", "", "L"}, {"C", "les", "_", "AX L Z"}, {"C", "led", "_", "AX L D"}, {"C", "le", "_", "AX L"}, {"a", "l", "f", ""}, {"", "l", "", "L"},
	// m n
	{"", "mm", "", "M"}, {"", "mn", "_", "M"}, {"", "m", "", "M"},
	{"", "nn", "", "N"}, {"", "ngu", "a", "NG G W"}, {"", "ngu", "i", "NG G W"}, {"", "ng", "le", "NG G"}, {"", "ng", "e_", "N JH"}, {"", "ng", "ed_", "N JH"}, {"", "ng", "es_", "N JH"}, {"e", "ng", "i", "N JH"}, {"", "ng", "", "NG"}, {"", "n", "ct", "NG"}, {"", "n", "k", "NG"}, {"", "n", "x", "NG"}, {"", "n", "", "N"},
	// o
	{"", "oor", "", "AO R"}, {"", "oo", "k", "UH"}, {"", "oo", "d_", "UH"}, {"", "oo", "", "UW"},
	{"", "ough", "t", "AO"}, {"", "ough", "", "OW"}, {"", "ous", "_", "AX S"}, {"", "our", "_", "AW ER"}, {"", "our", "C", "AO R"}, {"", "oul", "", "OW L"},
	{"", "ou", "ble", "AH"}, {"", "ou", "ple", "AH"}, {"", "ou", "sin", "AH"}, {"", "ou", "p_", "UW"}, {"y", "ou", "", "UW"}, {"", "ou", "", "AW"},
	{"_", "own", "", "OW N"}, {"kn", "own", "", "OW N"}, {"sh", "own", "", "OW N"}, {"gr", "own", "", "OW N"}, {"bl", "own", "", "OW N"}, {"thr", "own", "", "OW N"},
	{"", "ow", "n", "AW"}, {"", "ow", "er", "AW"}, {"", "ow", "el", "AW"}, {"", "ow", "d", "AW"}, {"", "ow", "l", "AW"}, {"", "ow", "", "OW"},
	{"", "oy", "", "OY"}, {"", "oi", "", "OY"}, {"", "oar", "", "AO R"}, {"", "oa", "", "OW"}, {"", "oe", "", "OW"},
	{"V*C", "ory", "_", "ER IY"}, {"V*", "or", "_", "ER"}, {"w", "or", "", "ER"}, {"", "orr", "", "AA R"}, {"", "or", "", "AO R"},
	{"V*", "on", "_", "AX N"}, {"V*", "om", "_", "AX M"}, {"", "o", "ng", "AO"}, {"", "o", "ff", "AO"}, {"", "o", "ft", "AO"},
	{"_*", "o", "Cal_", "OW"}, {"_*", "o", "Cals_", "OW"}, {"_*", "o", "Cen_", "OW"}, {"_*", "o", "Cens_", "OW"}, {"_*", "o", "Cus_", "OW"}, {"_*", "o", "Cor_", "OW"}, {"_*", "o", "Cors_", "OW"}, {"_*", "o", "Co_", "OW"}, {"_*", "o", "Cos_", "OW"}, {"_*", "o", "Ca_", "OW"}, {"_*", "o", "Cas_", "OW"}, {"_*", "o", "Cent_", "OW"}, {"_*", "o", "Cant_", "OW"},
	{"_*", "o", "Cy_", "OW"}, {"", "o", "tion", "OW"}, {"", "o", "lt", "OW"}, {"", "o", "ld", "OW"}, {"", "o", "st_", "OW"}, {"", "o", "ll_", "OW"}, {"", "o", "lk", "OW"}, {"", "o", "CS", "OW"}, {"", "o", "_", "OW"}, {"", "o", "", "AA"},
	// p q r
	{"", "ph", "", "F"}, {"", "pp", "", "P"}, {"_", "ps", "", "S"}, {"_", "pn", "", "N"}, {"", "p", "", "P"},
	{"", "que", "_", "K"}, {"", "qu", "", "K W"}, {"", "q", "", "K"},
	{"", "rr", "", "R"}, {"", "rh", "", "R"}, {"", "r", "", "R"},
	// s
	{"", "sh", "", "SH"}, {"", "ssion", "", "SH AX N"}, {"", "ssure", "", "SH ER"}, {"", "ss", "", "S"}, {"", "sch", "", "S K"}, {"", "sc", "F", "S"},
	{"V", "sion", "", "ZH AX N"}, {"", "sion", "", "SH AX N"}, {"n", "sure", "", "SH UH R"}, {"", "sure", "_", "ZH ER"}, {"", "sual", "", "ZH UW AX L"},
	{"V", "s", "V", "Z"}, {"", "s", "m_", "Z"}, {"D", "s", "_", "Z"}, {"V", "s", "_", "Z"}, {"", "s", "", "S"},
	// t
	{"V", "th", "er", "DH"}, {"V", "th", "e_", "DH"}, {"", "th", "", "TH"}, {"", "tch", "", "CH"}, {"s", "tion", "", "CH AX N"}, {"", "tion", "", "SH AX N"},
	{"", "tial", "", "SH AX L"}, {"", "tient", "", "SH AX N T"}, {"", "tious", "", "SH AX S"}, {"", "tures", "_", "CH ER Z"}, {"", "ture", "_", "CH ER"}, {"", "tu", "al", "CH UW"},
	{"", "tt", "", "T"}, {"s", "t", "le_", ""}, {"s", "t", "en_", ""}, {"f", "t", "en_", ""}, {"", "t", "", "T"},
	// u
	{"_", "uni", "", "Y UW N IH"}, {"_", "un", "", "AH N"}, {"_", "up", "", "AH P"}, {"g", "ui", "de", "AY"}, {"g", "ui", "", "IH"}, {"b", "ui", "ld", "IH"}, {"", "ui", "", "UW"},
	{"g", "ue", "_", ""}, {"g", "u", "e", ""}, {"g", "u", "ar", ""}, {"", "ue", "_", "UW"}, {"", "urr", "", "ER"}, {"", "ur", "_", "ER"}, {"", "ur", "C", "ER"}, {"", "ure", "_", "Y ER"}, {"", "ur", "V", "UH R"},
	{"V*", "us", "_", "AX S"}, {"", "u", "ll_", "UH"}, {"p", "u", "sh", "UH"}, {"b", "u", "sh", "UH"}, {"p", "u", "t_", "UH"},
	{"r", "u", "CV", "UW"}, {"l", "u", "CV", "UW"}, {"j", "u", "CV", "UW"}, {"t", "u", "CV", "UW"}, {"d", "u", "CV", "UW"}, {"n", "u", "CV", "UW"}, {"s", "u", "CV", "UW"},
	{"", "u", "CV", "Y UW"}, {"", "u", "_", "UW"}, {"", "u", "", "AH"},
	// v w x
	{"", "v", "", "V"}, {"_", "wr", "", "R"}, {"", "wh", "o", "HH"}, {"", "wh", "", "W"}, {"", "w", "", "W"},
	{"_", "x", "", "Z"}, {"e", "x", "V", "G Z"}, {"", "x", "", "K S"},
	// y z
	{"_*", "ying", "_", "AY IH NG"}, {"C", "ying", "_", "IY IH NG"}, {"_", "y", "", "Y"}, {"", "y", "V", "Y"}, {"f", "y", "_", "AY"}, {"pl", "y", "_", "AY"}, {"_*", "y", "_", "AY"}, {"V*", "y", "_", "IY"}, {"", "y", "CS", "AY"}, {"", "y", "", "IH"},
	{"", "zz", "", "Z"}, {"", "z", "", "Z"},
};
static const int RULE_COUNT = (int) (sizeof RULES / sizeof RULES[0]);

int ruleCount() { return RULE_COUNT; }

static bool vowelLetter(char c) { return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u' || c == 'y'; }
static bool consonantLetter(char c) { return c >= 'a' && c <= 'z' && !vowelLetter(c); }
static bool oneConsonant(char c) { return consonantLetter(c) && c != 'x'; }
static bool voicedLetter(char c) { return std::strchr("bdgjlmnrvwz", c) != NULL && c != 0; }
static bool frontLetter(char c) { return c == 'e' || c == 'i' || c == 'y'; }

static bool leftFits(const std::string& w, int at, const char* pattern) {
	int p = at - 1;
	for (int k = (int) std::strlen(pattern) - 1; k >= 0; k--) {
		const char s = pattern[k];
		if (s == '_') {
			if (p >= 0)
				return false;
		}
		else if (s == 'V') {
			if (p < 0 || !vowelLetter(w[p]))
				return false;
			while (p >= 0 && vowelLetter(w[p]))
				p--;
		}
		else if (s == '*') {
			while (p >= 0 && consonantLetter(w[p]))
				p--;
		}
		else {
			if (p < 0)
				return false;
			const char c = w[p];
			if (s == 'C' ? !oneConsonant(c) : (s == 'D' ? !voicedLetter(c) : (s == 'F' ? !frontLetter(c) : c != s)))
				return false;
			p--;
		}
	}
	return true;
}

static bool isEnding(const std::string& rest) {
	static const char* const endings[] = {"e", "es", "ed", "er", "ers", "ing", "ings", "ely", "eless", "eful", "ement", "ements", "eness"};
	for (const char* e : endings)
		if (rest == e)
			return true;
	return false;
}

static bool rightFits(const std::string& w, int from, const char* pattern) {
	const int n = (int) w.size();
	int p = from;
	for (const char* k = pattern; *k; k++) {
		const char s = *k;
		if (s == '_') {
			if (p < n)
				return false;
		}
		else if (s == 'S') {
			if (!isEnding(w.substr(p)))
				return false;
			p = n;
		}
		else if (s == 'V') {
			if (p >= n || !vowelLetter(w[p]))
				return false;
			while (p < n && vowelLetter(w[p]))
				p++;
		}
		else if (s == '*') {
			while (p < n && consonantLetter(w[p]))
				p++;
		}
		else {
			if (p >= n)
				return false;
			const char c = w[p];
			if (s == 'C' ? !oneConsonant(c) : (s == 'D' ? !voicedLetter(c) : (s == 'F' ? !frontLetter(c) : c != s)))
				return false;
			p++;
		}
	}
	return true;
}

// The word in small letters, with and without its apostrophes.
static void plain(const std::string& word, std::string& kept, std::string& bare) {
	kept.clear();
	bare.clear();
	for (char c : word) {
		if (c >= 'A' && c <= 'Z')
			c = (char) (c + 32);
		if (c >= 'a' && c <= 'z') {
			kept += c;
			bare += c;
		}
		else if (c == '\'')
			kept += c;
	}
}

static const Exception* exceptionFor(const std::string& kept, const std::string& bare) {
	// with its apostrophe first, so that "we're" is not "were"
	for (int i = 0; i < EXCEPTION_COUNT; i++)
		if (kept == EXCEPTIONS[i].word)
			return &EXCEPTIONS[i];
	for (int i = 0; i < EXCEPTION_COUNT; i++)
		if (bare == EXCEPTIONS[i].word)
			return &EXCEPTIONS[i];
	return NULL;
}

bool isException(const std::string& word) {
	std::string kept, bare;
	plain(word, kept, bare);
	return exceptionFor(kept, bare) != NULL;
}

std::vector<uint8_t> readWord(const std::string& word) {
	std::string kept, bare;
	plain(word, kept, bare);
	std::vector<uint8_t> out;
	if (bare.empty())
		return out;
	if (const Exception* e = exceptionFor(kept, bare))
		return sounds(e->codes);
	// a plural or a possessive of an exception
	if (bare.size() > 2 && bare.back() == 's') {
		const std::string stem = bare.substr(0, bare.size() - 1);
		if (const Exception* e = exceptionFor(stem, stem)) {
			out = sounds(e->codes);
			const int last = out.empty() ? -1 : out.back();
			if (last == S || last == Z || last == SH || last == ZH || last == CH || last == JH) {
				out.push_back(IH);
				out.push_back(Z);
			}
			else
				out.push_back(last == P || last == T || last == K || last == F || last == TH ? S : Z);
			return out;
		}
	}
	const int n = (int) bare.size();
	int at = 0;
	while (at < n) {
		bool found = false;
		for (int r = 0; r < RULE_COUNT && !found; r++) {
			const Rule& rule = RULES[r];
			const int len = (int) std::strlen(rule.match);
			if (rule.match[0] != bare[at] || at + len > n || bare.compare(at, len, rule.match) != 0)
				continue;
			if (!leftFits(bare, at, rule.left) || !rightFits(bare, at + len, rule.right))
				continue;
			const std::vector<uint8_t> got = sounds(rule.codes);
			out.insert(out.end(), got.begin(), got.end());
			at += len;
			found = true;
		}
		if (!found)
			at++; // every letter has a rule with no contexts, so this is never reached
	}
	// the same sound twice running, from a doubled letter the rules did not join, is said once
	std::vector<uint8_t> once;
	for (uint8_t s : out)
		if (once.empty() || once.back() != s || isVowel(s))
			once.push_back(s);
	return once;
}

// ---------------------------------------------------------------- syllables

// Whether these consonants, in this order, can begin an English syllable.
static bool beginsSyllable(const uint8_t* c, int n) {
	if (n == 0)
		return true;
	if (n == 1)
		return c[0] != NG;
	if (n == 2) {
		const int a = c[0], b = c[1];
		if (b == Y)
			return a == P || a == B || a == K || a == G || a == F || a == V || a == M || a == N || a == HH || a == T || a == D || a == S || a == L;
		if (b == L)
			return a == P || a == B || a == K || a == G || a == F || a == S;
		if (b == R)
			return a == P || a == B || a == K || a == G || a == F || a == T || a == D || a == TH || a == SH;
		if (b == W)
			return a == T || a == D || a == K || a == G || a == S || a == TH;
		if (a == S)
			return b == P || b == T || b == K || b == M || b == N || b == F;
		return false;
	}
	if (n == 3)
		return c[0] == S && (c[1] == P || c[1] == T || c[1] == K) && beginsSyllable(c + 1, 2);
	return false;
}

std::vector<Syllable> divide(const std::vector<uint8_t>& all, const std::vector<int>& breaks) {
	std::vector<Syllable> out;
	const int n = (int) all.size();
	if (n == 0)
		return out;
	std::vector<int> starts; // where each syllable begins
	starts.push_back(0);
	if (!breaks.empty()) {
		for (int b : breaks)
			if (b > starts.back() && b < n)
				starts.push_back(b);
	}
	else {
		int before = -1; // the vowel before
		for (int i = 0; i < n; i++) {
			if (!isVowel(all[i]))
				continue;
			if (before >= 0) {
				// the consonants between two vowels: as many as can begin a syllable go to the second
				const int first = before + 1, count = i - first;
				int take = count < 3 ? count : 3;
				while (take > 0 && !beginsSyllable(&all[i - take], take))
					take--;
				starts.push_back(i - take);
			}
			before = i;
		}
	}
	for (size_t k = 0; k < starts.size(); k++) {
		const int from = starts[k], to = k + 1 < starts.size() ? starts[k + 1] : n;
		Syllable s;
		for (int i = from; i < to; i++) {
			if (s.nucleus < 0 && isVowel(all[i]))
				s.nucleus = i - from;
			s.sounds.push_back(all[i]);
		}
		out.push_back(s);
	}
	out.front().starts = true;
	out.back().ends = true;
	return out;
}

// ---------------------------------------------------------------- lines

static const char* const LETTER_NAMES[26] = {
	"EY", "B IY", "S IY", "D IY", "IY", "EH F", "JH IY", "EY CH", "AY", "JH EY", "K EY", "EH L", "EH M", "EH N", "OW", "P IY", "K Y UW", "AA R",
	"EH S", "T IY", "Y UW", "V IY", "D AH B AX L Y UW", "EH K S", "W AY", "Z IY"};
static const char* const DIGIT_NAMES[10] = {"Z IH R OW", "W AH N", "T UW", "TH R IY", "F AO R", "F AY V", "S IH K S", "S EH V AX N", "EY T", "N AY N"};

static bool letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

Phrase readLine(const std::string& line) {
	Phrase phrase;
	const int n = (int) line.size();
	int pendingRest = 0;
	auto addWord = [&](const std::vector<uint8_t>& all, const std::vector<int>& breaks) {
		if (all.empty())
			return;
		if (pendingRest > 0 && !phrase.syllables.empty()) {
			Syllable rest;
			rest.rest = pendingRest;
			rest.word = phrase.words > 0 ? phrase.words - 1 : 0;
			phrase.syllables.push_back(rest);
		}
		pendingRest = 0;
		for (Syllable& s : divide(all, breaks)) {
			s.word = phrase.words;
			phrase.syllables.push_back(s);
		}
		phrase.words++;
		phrase.question = phrase.stop = false;
	};
	int i = 0;
	while (i < n) {
		const char c = line[i];
		if (c == '[') {
			// sounds spelt out: codes with spaces between, a slash where a syllable begins
			std::vector<uint8_t> all;
			std::vector<int> breaks;
			std::string code;
			i++;
			while (i < n && line[i] != ']') {
				const char k = line[i++];
				if (letter(k))
					code += k;
				else {
					const int s = code.empty() ? -1 : soundNamed(code);
					if (s >= 0)
						all.push_back((uint8_t) s);
					code.clear();
					if (k == '/')
						breaks.push_back((int) all.size());
				}
			}
			const int s = code.empty() ? -1 : soundNamed(code);
			if (s >= 0)
				all.push_back((uint8_t) s);
			if (i < n)
				i++; // the closing bracket
			addWord(all, breaks);
		}
		else if (letter(c)) {
			// letters with dots between (S.O.S) are named one at a time
			if (i + 2 < n && line[i + 1] == '.' && letter(line[i + 2]) && (i + 3 >= n || !letter(line[i + 3]))) {
				while (i < n && letter(line[i]) && (i + 1 >= n || !letter(line[i + 1]))) {
					const char k = line[i];
					addWord(sounds(LETTER_NAMES[(k | 32) - 'a']), std::vector<int>());
					i++;
					if (i < n && line[i] == '.' && i + 1 < n && letter(line[i + 1]))
						i++;
					else
						break;
				}
				continue;
			}
			std::string word;
			while (i < n && (letter(line[i]) || (line[i] == '\'' && !word.empty() && i + 1 < n && letter(line[i + 1]))))
				word += line[i++];
			if (word.size() == 1 && (word[0] | 32) != 'a' && (word[0] | 32) != 'i')
				addWord(sounds(LETTER_NAMES[(word[0] | 32) - 'a']), std::vector<int>());
			else
				addWord(readWord(word), std::vector<int>());
		}
		else if (c >= '0' && c <= '9') {
			addWord(sounds(DIGIT_NAMES[c - '0']), std::vector<int>());
			i++;
		}
		else {
			const bool inWord = c == '-' && i > 0 && i + 1 < n && letter(line[i - 1]) && letter(line[i + 1]);
			if ((c == ',' || c == ';' || c == ':' || c == '-') && !inWord) {
				if (pendingRest < 1)
					pendingRest = 1;
			}
			else if (c == '.' || c == '!' || c == '?') {
				pendingRest = 2;
				if (!phrase.syllables.empty()) {
					phrase.question = c == '?';
					phrase.stop = c != '?';
				}
			}
			i++;
		}
	}
	// a rest at the end is kept, so that a phrase that goes round has its pause
	if (pendingRest > 0 && !phrase.syllables.empty()) {
		Syllable rest;
		rest.rest = pendingRest;
		rest.word = phrase.words - 1;
		phrase.syllables.push_back(rest);
	}
	return phrase;
}

Script readText(const std::string& text) {
	Script script;
	std::string line;
	for (size_t i = 0; i <= text.size(); i++) {
		if (i == text.size() || text[i] == '\n' || text[i] == '\r') {
			if ((int) script.phrases.size() < MAX_PHRASES) {
				Phrase p = readLine(line);
				if (!p.syllables.empty())
					script.phrases.push_back(p);
			}
			line.clear();
		}
		else
			line += text[i];
	}
	return script;
}

std::string written(const std::vector<uint8_t>& all) {
	std::string out;
	for (size_t i = 0; i < all.size(); i++) {
		if (i)
			out += ' ';
		out += soundName(all[i]);
	}
	return out;
}

std::string written(const Phrase& phrase) {
	std::string out;
	for (size_t i = 0; i < phrase.syllables.size(); i++) {
		const Syllable& s = phrase.syllables[i];
		if (i)
			out += s.rest || phrase.syllables[i - 1].rest || s.starts ? "  " : " . ";
		out += s.rest ? (s.rest > 1 ? "--" : "-") : written(s.sounds);
	}
	return out;
}

} // namespace stefn
