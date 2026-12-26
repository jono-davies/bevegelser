// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Tests for Stefn's engine (src/stefn/): the reading of English, the mouth,
// and the player. No Rack code. Build and run with `make -C test stefn`.
#include "../src/stefn/Voice.hpp"
#include "check.hpp"
#include <cmath>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

using namespace stefn;

static void check(bool ok, const std::string& what) {
	g_checks++;
	if (!ok) {
		g_failures++;
		std::printf("FAIL %s: %s\n", g_test, what.c_str());
	}
}

static std::string f(const char* format, double a = 0, double b = 0, double c = 0, double d = 0) {
	char text[400];
	std::snprintf(text, sizeof text, format, a, b, c, d);
	return text;
}

static std::string read(const char* word) { return written(readWord(word)); }
static std::string line(const char* text) { return written(readLine(text)); }

// ------------------------------------------------------------------ reading

// Common words and what each should be, written by hand. Not all of them are
// read rightly: the count that are is held where it stands.
struct Known {
	const char* word;
	const char* sounds;
};
static const Known KNOWN[] = {
	{"time", "T AY M"}, {"space", "S P EY S"}, {"make", "M EY K"}, {"making", "M EY K IH NG"}, {"name", "N EY M"}, {"named", "N EY M D"}, {"hope", "HH OW P"}, {"hoped", "HH OW P T"},
	{"place", "P L EY S"}, {"places", "P L EY S IH Z"}, {"table", "T EY B AX L"}, {"little", "L IH T AX L"}, {"simple", "S IH M P AX L"}, {"nation", "N EY SH AX N"},
	{"station", "S T EY SH AX N"}, {"motion", "M OW SH AX N"}, {"question", "K W EH S CH AX N"}, {"picture", "P IH K CH ER"}, {"future", "F Y UW CH ER"}, {"nature", "N EY CH ER"},
	{"strength", "S T R EH NG TH"}, {"system", "S IH S T AX M"}, {"power", "P AW ER"}, {"voice", "V OY S"}, {"noise", "N OY Z"}, {"boy", "B OY"}, {"out", "AW T"}, {"loud", "L AW D"},
	{"down", "D AW N"}, {"town", "T AW N"}, {"show", "SH OW"}, {"slow", "S L OW"}, {"night", "N AY T"}, {"light", "L AY T"}, {"high", "HH AY"}, {"thought", "TH AO T"}, {"know", "N OW"},
	{"knife", "N AY F"}, {"write", "R AY T"}, {"wrong", "R AO NG"}, {"thumb", "TH AH M"}, {"climb", "K L AY M"}, {"sign", "S AY N"}, {"design", "D IH Z AY N"}, {"quick", "K W IH K"},
	{"queen", "K W IY N"}, {"box", "B AA K S"}, {"boxes", "B AA K S IH Z"}, {"zone", "Z OW N"}, {"jazz", "JH AE Z"}, {"air", "EH R"}, {"care", "K EH R"}, {"here", "HH IH R"},
	{"fear", "F IH R"}, {"year", "Y IH R"}, {"earth", "ER TH"}, {"learn", "L ER N"}, {"car", "K AA R"}, {"war", "W AO R"}, {"warm", "W AO R M"}, {"word", "W ER D"}, {"world", "W ER L D"},
	{"work", "W ER K"}, {"bird", "B ER D"}, {"first", "F ER S T"}, {"turn", "T ER N"}, {"her", "HH ER"}, {"fire", "F AY ER"}, {"open", "OW P AX N"}, {"broken", "B R OW K AX N"},
	{"even", "IY V AX N"}, {"final", "F AY N AX L"}, {"total", "T OW T AX L"}, {"local", "L OW K AX L"}, {"silent", "S AY L AX N T"}, {"minus", "M AY N AX S"}, {"motor", "M OW T ER"},
	{"data", "D EY T AX"}, {"virus", "V AY R AX S"}, {"focus", "F OW K AX S"}, {"moment", "M OW M AX N T"}, {"voltage", "V OW L T IH JH"}, {"called", "K AO L D"}, {"walked", "W AO K T"},
	{"wanted", "W AA N T IH D"}, {"trying", "T R AY IH NG"}, {"running", "R AH N IH NG"}, {"stopped", "S T AA P T"}, {"cried", "K R AY D"}, {"flies", "F L AY Z"}, {"happy", "HH AE P IY"},
	{"lonely", "L OW N L IY"}, {"useful", "Y UW S F AX L"}, {"darkness", "D AA R K N AX S"}, {"digital", "D IH JH IH T AX L"}, {"capital", "K AE P IH T AX L"}, {"under", "AH N D ER"},
	{"after", "AE F T ER"}, {"before", "B IH F AO R"}, {"order", "AO R D ER"}, {"warning", "W AO R N IH NG"}, {"sector", "S EH K T ER"}, {"void", "V OY D"}, {"static", "S T AE T IH K"},
	{"code", "K OW D"}, {"flesh", "F L EH SH"}, {"wire", "W AY ER"}, {"divide", "D IH V AY D"}, {"decay", "D IH K EY"}, {"delay", "D IH L EY"}, {"repeat", "R IH P IY T"},
	{"return", "R IH T ER N"}, {"remain", "R IH M EY N"}, {"report", "R IH P AO R T"}, {"destroy", "D IH S T R OY"}, {"desire", "D IH Z AY ER"}, {"direct", "D IH R EH K T"},
	{"electric", "IH L EH K T R IH K"}, {"computer", "K AX M P Y UW T ER"}, {"number", "N AH M B ER"}, {"morning", "M AO R N IH NG"}, {"dark", "D AA R K"}, {"cold", "K OW L D"},
	{"heat", "HH IY T"}, {"dead", "D EH D"}, {"death", "D EH TH"}, {"head", "HH EH D"}, {"test", "T EH S T"}, {"stand", "S T AE N D"}, {"all", "AO L"}, {"failing", "F EY L IH NG"},
	{"city", "S IH T IY"}, {"pity", "P IH T IY"}, {"level", "L EH V AX L"}, {"model", "M AA D AX L"}, {"music", "M Y UW Z IH K"}, {"paper", "P EY P ER"}, {"later", "L EY T ER"},
	{"unit", "Y UW N IH T"}, {"able", "EY B AX L"}, {"science", "S AY AX N S"}, {"patient", "P EY SH AX N T"}, {"special", "S P EH SH AX L"}, {"social", "S OW SH AX L"},
	{"measure", "M EH ZH ER"}, {"vision", "V IH ZH AX N"}, {"mission", "M IH SH AX N"}, {"exact", "IH G Z AE K T"}, {"black", "B L AE K"}, {"white", "W AY T"}, {"red", "R EH D"},
	{"green", "G R IY N"}, {"blue", "B L UW"}, {"steel", "S T IY L"}, {"stone", "S T OW N"}, {"glass", "G L AE S"}, {"smoke", "S M OW K"}, {"dust", "D AH S T"}, {"rust", "R AH S T"},
	{"rain", "R EY N"}, {"wind", "W IH N D"}, {"storm", "S T AO R M"}, {"street", "S T R IY T"}, {"road", "R OW D"}, {"wall", "W AO L"}, {"door", "D AO R"}, {"floor", "F L AO R"},
	{"room", "R UW M"}, {"hand", "HH AE N D"}, {"face", "F EY S"}, {"mouth", "M AW TH"}, {"teeth", "T IY TH"}, {"tongue", "T AH NG"}, {"sleep", "S L IY P"}, {"dream", "D R IY M"},
	{"wake", "W EY K"}, {"walk", "W AO K"}, {"run", "R AH N"}, {"stop", "S T AA P"}, {"start", "S T AA R T"}, {"end", "EH N D"}, {"listen", "L IH S AX N"}, {"speak", "S P IY K"},
	{"speech", "S P IY CH"}, {"say", "S EY"}, {"tell", "T EH L"}, {"talk", "T AO K"}, {"think", "TH IH NG K"}, {"feel", "F IY L"}, {"see", "S IY"}, {"hear", "HH IH R"}, {"look", "L UH K"},
	{"watch", "W AA CH"}, {"wait", "W EY T"}, {"follow", "F AA L OW"}, {"lead", "L IY D"}, {"burn", "B ER N"}, {"fall", "F AO L"}, {"rise", "R AY Z"}, {"change", "CH EY N JH"},
	{"count", "K AW N T"}, {"three", "TH R IY"}, {"five", "F AY V"}, {"six", "S IH K S"}, {"nine", "N AY N"}, {"ten", "T EH N"}, {"hundred", "HH AH N D R AX D"},
	{"thousand", "TH AW Z AX N D"}, {"factory", "F AE K T ER IY"}, {"industry", "IH N D AX S T R IY"}, {"pressure", "P R EH SH ER"}, {"circuit", "S ER K AX T"}, {"current", "K ER AX N T"},
	{"frequency", "F R IY K W AX N S IY"}, {"resonance", "R EH Z AX N AX N S"}, {"filter", "F IH L T ER"}, {"oscillator", "AA S AX L EY T ER"}, {"sequence", "S IY K W AX N S"},
	{"pattern", "P AE T ER N"}, {"rhythm", "R IH DH AX M"}, {"drum", "D R AH M"}, {"bass", "B EY S"}, {"tone", "T OW N"}, {"note", "N OW T"}, {"chord", "K AO R D"}, {"song", "S AO NG"},
	{"sound", "S AW N D"}, {"echo", "EH K OW"}, {"loop", "L UW P"}, {"trigger", "T R IH G ER"}, {"gate", "G EY T"}, {"clock", "K L AA K"}, {"random", "R AE N D AX M"}, {"chance", "CH AE N S"},
};
static const int KNOWN_COUNT = (int) (sizeof KNOWN / sizeof KNOWN[0]);
static const int KNOWN_RIGHT = 234; // how many of them are read rightly; it must not fall

// Words that were written down before they were tried, and that have not been
// put among the exceptions since: the fairer measure of a word it has not met.
static const Known UNSEEN[] = {
	{"window", "W IH N D OW"}, {"shadow", "SH AE D OW"}, {"yellow", "Y EH L OW"}, {"winter", "W IH N T ER"}, {"summer", "S AH M ER"}, {"garden", "G AA R D AX N"}, {"market", "M AA R K AX T"},
	{"doctor", "D AA K T ER"}, {"sister", "S IH S T ER"}, {"person", "P ER S AX N"}, {"reason", "R IY Z AX N"}, {"season", "S IY Z AX N"}, {"heavy", "HH EH V IY"}, {"ready", "R EH D IY"},
	{"carbon", "K AA R B AX N"}, {"copper", "K AA P ER"}, {"silver", "S IH L V ER"}, {"golden", "G OW L D AX N"}, {"plastic", "P L AE S T IH K"}, {"rubber", "R AH B ER"},
	{"concrete", "K AA N K R IY T"}, {"tunnel", "T AH N AX L"}, {"bridge", "B R IH JH"}, {"border", "B AO R D ER"}, {"corner", "K AO R N ER"}, {"center", "S EH N T ER"}, {"circle", "S ER K AX L"},
	{"triangle", "T R AY AE NG G AX L"}, {"mirror", "M IH R ER"}, {"message", "M EH S IH JH"}, {"language", "L AE NG G W IH JH"}, {"letter", "L EH T ER"}, {"story", "S T AO R IY"},
	{"history", "HH IH S T ER IY"}, {"memory", "M EH M ER IY"}, {"energy", "EH N ER JH IY"}, {"enemy", "EH N AX M IY"}, {"army", "AA R M IY"}, {"soldier", "S OW L JH ER"}, {"weapon", "W EH P AX N"},
	{"battle", "B AE T AX L"}, {"victory", "V IH K T ER IY"}, {"defeat", "D IH F IY T"}, {"surrender", "S ER EH N D ER"}, {"prison", "P R IH Z AX N"}, {"freedom", "F R IY D AX M"},
	{"justice", "JH AH S T IH S"}, {"structure", "S T R AH K CH ER"}, {"function", "F AH NG K SH AX N"}, {"reaction", "R IY AE K SH AX N"}, {"pollution", "P AX L UW SH AX N"},
	{"production", "P R AX D AH K SH AX N"}, {"destruction", "D IH S T R AH K SH AX N"}, {"instruction", "IH N S T R AH K SH AX N"}, {"forever", "F ER EH V ER"}, {"inside", "IH N S AY D"},
	{"outside", "AW T S AY D"}, {"between", "B IH T W IY N"}, {"without", "W IH TH AW T"}, {"because", "B IH K AO Z"},
};
static const int UNSEEN_COUNT = (int) (sizeof UNSEEN / sizeof UNSEEN[0]);
static const int UNSEEN_RIGHT = 52;

TEST(words) {
	int right = 0;
	std::string wrong;
	for (int i = 0; i < KNOWN_COUNT; i++) {
		if (read(KNOWN[i].word) == KNOWN[i].sounds)
			right++;
		else
			wrong += std::string(" ") + KNOWN[i].word + "(" + read(KNOWN[i].word) + ")";
	}
	std::printf("  reading: %d of %d common words right (%.0f%%), by %d exceptions and %d rules\n  misread:%s\n", right, KNOWN_COUNT, 100.0 * right / KNOWN_COUNT, exceptionCount(), ruleCount(), wrong.c_str());
	check(right >= KNOWN_RIGHT, f("%.0f of %.0f common words are read rightly, and it was %.0f", right, KNOWN_COUNT, KNOWN_RIGHT));
	check(KNOWN_COUNT >= 200, "the list is of a couple of hundred words");
	int fresh = 0, listed = 0;
	std::string missed;
	for (int i = 0; i < UNSEEN_COUNT; i++) {
		listed += isException(UNSEEN[i].word);
		if (read(UNSEEN[i].word) == UNSEEN[i].sounds)
			fresh++;
		else
			missed += std::string(" ") + UNSEEN[i].word + "(" + read(UNSEEN[i].word) + ")";
	}
	std::printf("  unseen: %d of %d words it was not written for (%.0f%%)\n  misread:%s\n", fresh, UNSEEN_COUNT, 100.0 * fresh / UNSEEN_COUNT, missed.c_str());
	check(fresh >= UNSEEN_RIGHT, f("%.0f of %.0f unseen words are read rightly, and it was %.0f", fresh, UNSEEN_COUNT, UNSEEN_RIGHT));
	check(listed == 0, "none of the unseen words is among the exceptions");
}

TEST(exceptions) {
	int right = 0;
	std::set<std::string> seen;
	bool once = true, known = true;
	for (int i = 0; i < exceptionCount(); i++) {
		// the listed sounds, written out again by way of their codes
		std::string listed;
		std::string code;
		bool codes = true;
		for (const char* p = exceptionSounds(i);; p++) {
			if (*p == ' ' || *p == 0) {
				if (!code.empty()) {
					codes = codes && soundNamed(code) >= 0;
					listed += (listed.empty() ? "" : " ") + code;
				}
				code.clear();
				if (*p == 0)
					break;
			}
			else
				code += *p;
		}
		known = known && codes;
		right += read(exceptionWord(i)) == listed;
		if (read(exceptionWord(i)) != listed)
			std::printf("  %s: %s, listed %s\n", exceptionWord(i), read(exceptionWord(i)).c_str(), listed.c_str());
		once = once && seen.insert(exceptionWord(i)).second;
	}
	check(right == exceptionCount(), f("each of the %.0f exceptions is read as it is listed (%.0f are)", exceptionCount(), right));
	check(once, "no exception is listed twice");
	check(known, "every code in the list is a sound");
	check(isException("The") && isException("DON'T") && !isException("strength"), "the list is looked in whatever the case");
	check(read("machines") == "M AX SH IY N Z" && read("robots") == "R OW B AA T S" && read("houses") == "HH AW S IH Z", "an exception with an s on it keeps its sounds: " + read("machines") + ", " + read("robots") + ", " + read("houses"));
	check(exceptionCount() >= 200 && ruleCount() >= 300, f("%.0f exceptions and %.0f rules", exceptionCount(), ruleCount()));
}

TEST(sounds) {
	bool round = true;
	for (int s = 0; s < SOUNDS; s++)
		round = round && soundNamed(soundName(s)) == s;
	check(round, "every sound's code names it");
	check(soundNamed("ae") == AE && soundNamed("Zh") == ZH && soundNamed("QQ") == -1 && soundNamed("") == -1, "codes in any case; what is not a code is none");
	int vowels = 0;
	for (int s = 0; s < SOUNDS; s++)
		vowels += isVowel(s);
	check(SOUNDS == 40 && vowels == 16, f("%.0f sounds, %.0f of them vowels", SOUNDS, vowels));
}

TEST(lines) {
	check(line("Raskeld is here.") == "R AE . S K EH L D  IH Z  HH IH R  --", "the worked example: " + line("Raskeld is here."));
	check(line("101") == "W AH N  Z IH . R OW  W AH N", "digits are named one at a time: " + line("101"));
	check(line("x") == "EH K S" && line("S.O.S") == "EH S  OW  EH S" && line("a b") == "AX  B IY", "a letter alone, and letters with dots between, are named: " + line("S.O.S") + " / " + line("a b"));
	check(line("one, two") == "W AH N  -  T UW" && line("one. two") == "W AH N  --  T UW" && line("one - two") == "W AH N  -  T UW", "a comma or a dash is a short rest and a full stop a long one: " + line("one, two"));
	check(line("well-known") == line("well known"), "a hyphen inside a word only divides it: " + line("well-known"));
	check(line("...,,,!!") == "" && line("") == "" && line("   ") == "", "a line of nothing but punctuation says nothing");
	check(line(", one") == "W AH N", "a rest before anything is said is not a rest");
	const Phrase q = readLine("Are you there?"), s = readLine("Stop!"), n = readLine("no end");
	check(q.question && !q.stop && s.stop && !s.question && !n.stop && !n.question, "a question mark and a full stop are remembered for the tune");
	check(q.words == 3 && n.words == 2 && readLine("one, two").words == 2, "words are counted, and a rest is not one");
	check(line("[R AE S K EH L D]") == "R AE . S K EH L D", "sounds spelt out are divided as a word would be: " + line("[R AE S K EH L D]"));
	check(line("[R AE S / K EH L D]") == "R AE S . K EH L D" && line("[R AE/S K/EH L D]") == "R AE . S K . EH L D", "a slash says where a syllable begins: " + line("[R AE/S K/EH L D]"));
	check(line("[r ae qq s]") == "R AE S" && line("[]") == "" && line("[R AE") == "R AE", "codes in any case; one that is none is left out; a bracket left open does no harm");
	check(line("say [HH AY] now") == "S EY  HH AY  N AW" && readLine("say [HH AY] now").words == 3, "spelt-out sounds sit among words as a word");
	check(line("don't") == "D OW N T" && line("'tis") == line("tis"), "an apostrophe inside a word is kept, and one outside is not: " + line("'tis"));
	check(line("caf\xc3\xa9 \x01\xff#$%^&*()") == line("caf"), "characters it does not know do no harm: " + line("caf\xc3\xa9 \x01\xff#$%^&*()"));
}

TEST(syllables) {
	struct Case {
		const char* word;
		const char* divided;
	};
	const Case cases[] = {
		{"strength", "S T R EH NG TH"}, {"machine", "M AX . SH IY N"}, {"extra", "EH K . S T R AX"}, {"signal", "S IH G . N AX L"}, {"industrial", "IH N . D AH . S T R IY . AX L"},
		{"nothing", "N AH . TH IH NG"}, {"idea", "AY . D IY . AX"}, {"darkness", "D AA R K . N AX S"}, {"lonely", "L OW N . L IY"}, {"question", "K W EH S . CH AX N"},
		{"finger", "F IH NG . G ER"}, {"computer", "K AX M . P Y UW . T ER"}, {"a", "AX"}, {"children", "CH IH L . D R AX N"},
	};
	bool all = true;
	std::string wrong;
	for (const Case& c : cases) {
		if (line(c.word) != c.divided) {
			all = false;
			wrong += std::string(" ") + c.word + ": " + line(c.word);
		}
	}
	check(all, "as many consonants as can begin a syllable go to the one that follows:" + wrong);
	const Phrase p = readLine("the machine is broken");
	bool marked = p.syllables.size() == 6;
	const bool starts[6] = {true, true, false, true, true, false}, ends[6] = {true, false, true, true, false, true};
	const int word[6] = {0, 1, 1, 2, 3, 3};
	for (int i = 0; marked && i < 6; i++)
		marked = p.syllables[i].starts == starts[i] && p.syllables[i].ends == ends[i] && p.syllables[i].word == word[i] && p.syllables[i].nucleus >= 0 && isVowel(p.syllables[i].sounds[p.syllables[i].nucleus]);
	check(marked, "each syllable knows its word, whether it starts or ends it, and which of its sounds is its vowel");
	const std::vector<Syllable> psst = divide(std::vector<uint8_t>{S, T});
	check(divide(std::vector<uint8_t>()).empty() && psst.size() == 1 && psst[0].nucleus == -1 && psst[0].starts && psst[0].ends, "sounds with no vowel among them are one syllable with no vowel");
}

TEST(texts) {
	const Script s = readText("one\n\n  \ntwo three\r\nfour.\n");
	check(s.phrases.size() == 3 && s.phrases[1].words == 2 && s.phrases[2].stop, f("each line that says something is a phrase: %.0f", s.phrases.size()));
	std::string many;
	for (int i = 0; i < 40; i++)
		many += "line\n";
	check(readText(many).phrases.size() == (size_t) MAX_PHRASES, "no more than sixteen phrases");
	check(readText("").phrases.empty() && readText("\n\n...\n").phrases.empty(), "no text is no phrases");
	// any bytes at all
	std::srand(7);
	bool sound = true;
	for (int round = 0; round < 300; round++) {
		std::string junk;
		const int length = std::rand() % 400;
		for (int i = 0; i < length; i++)
			junk += (char) (round % 3 == 0 ? std::rand() % 256 : " abcdefghijklmnopqrstuvwxyz[]/.,?!'-\n019AEIOUTHSXY"[std::rand() % 51]);
		const Script got = readText(junk);
		sound = sound && got.phrases.size() <= (size_t) MAX_PHRASES;
		for (const Phrase& p : got.phrases) {
			sound = sound && !p.syllables.empty() && !p.syllables[0].rest;
			for (const Syllable& y : p.syllables) {
				sound = sound && (y.rest ? y.sounds.empty() : !y.sounds.empty()) && y.nucleus < (int) y.sounds.size();
				for (uint8_t x : y.sounds)
					sound = sound && x < SOUNDS;
			}
		}
	}
	check(sound, "text of any bytes at all is read into sounds that are sounds, with no empty syllables");
	std::string big;
	for (int l = 0; l < 16; l++) {
		for (int i = 0; i < 125; i++)
			big += "machine ";
		big += "\n";
	}
	const Script huge = readText(big);
	check(huge.phrases.size() == 16 && huge.phrases[15].words == 125, "sixteen lines of a thousand characters are read whole");
}

// ------------------------------------------------------------------ the voice

struct Bench {
	Script script;
	Voice v;
	Controls c;
	Input in;
	Output out;
	float rate = 48000.f;
	long n = 0, sylRises = 0, wordRises = 0, ends = 0, sylSamples = 0, wordSamples = 0, wrong = 0;
	bool wasSyl = false, wasWord = false;
	int last = -1;
	double peak = 0, energy = 0, mouthMax = 0;
	std::vector<int> said;
	std::vector<float> rec;
	bool record = false;

	explicit Bench(const char* text) {
		script = readText(text);
		v.seed(99);
		v.setScript(&script);
		c.slur = 0.3f;
	}
	void step() {
		v.process(c, in, rate, out);
		in.speak = in.reset = false;
		n++;
		sylRises += out.syl && !wasSyl;
		wordRises += out.word && !wasWord;
		wasSyl = out.syl;
		wasWord = out.word;
		sylSamples += out.syl;
		wordSamples += out.word;
		ends += out.end;
		// SYL is only ever high inside WORD and while something is in the mouth; nothing is ever not a number
		wrong += (out.syl && !out.word) || (out.syl && !v.busy()) || !std::isfinite(out.out) || std::fabs(out.out) > 2.f || !(out.mouth >= 0.f && out.mouth <= 1.f);
		const int s = v.syllableSounding();
		if (s >= 0 && s != last)
			said.push_back(s);
		last = s;
		peak = std::fmax(peak, std::fabs(out.out));
		energy += out.out * out.out;
		mouthMax = std::fmax(mouthMax, out.mouth);
		if (record)
			rec.push_back(out.out);
	}
	void run(double seconds) {
		const long count = (long) (seconds * rate + 0.5);
		for (long i = 0; i < count; i++)
			step();
	}
	void speak() {
		in.speak = true;
		step();
	}
	void reset() {
		in.reset = true;
		step();
	}
	// a gate at STEP, this long
	void gate(double seconds = 0.001) {
		in.step = true;
		run(seconds);
		in.step = false;
		step();
	}
	// until there is nothing in the mouth; returns how long that took
	double untilDone(double most = 20.0) {
		long count = 0;
		while (v.busy() && count < (long) (most * rate)) {
			step();
			count++;
		}
		return count / (double) rate;
	}
	std::string saidAll() const {
		std::string t;
		for (int s : said)
			t += (t.empty() ? "" : " ") + std::to_string(s);
		return t;
	}
};

// How much of `x` is at `hz` (a plain correlation with a sine and a cosine).
static double at(const std::vector<float>& x, double hz, double rate) {
	double re = 0, im = 0;
	for (size_t i = 0; i < x.size(); i++) {
		const double w = 0.5 - 0.5 * std::cos(2.0 * M_PI * i / (x.size() - 1));
		re += w * x[i] * std::cos(2.0 * M_PI * hz * i / rate);
		im += w * x[i] * std::sin(2.0 * M_PI * hz * i / rate);
	}
	return re * re + im * im;
}

static double peakBetween(const std::vector<float>& x, double lo, double hi, double rate) {
	double best = lo, most = -1;
	for (double hz = lo; hz <= hi; hz += 10.0) {
		const double p = at(x, hz, rate);
		if (p > most) {
			most = p;
			best = hz;
		}
	}
	return best;
}

static double rms(const std::vector<float>& x) {
	double sum = 0;
	for (float y : x)
		sum += y * y;
	return x.empty() ? 0.0 : std::sqrt(sum / x.size());
}

// How like itself `x` is a lag later: 1 if it repeats then.
static double alike(const std::vector<float>& x, double lag) {
	const int whole = (int) lag;
	const double part = lag - whole;
	double ab = 0, aa = 0, bb = 0;
	for (size_t i = 0; i + whole + 1 < x.size(); i++) {
		const double b = x[i + whole] + (x[i + whole + 1] - x[i + whole]) * part;
		ab += x[i] * b;
		aa += x[i] * x[i];
		bb += b * b;
	}
	return aa > 0 && bb > 0 ? ab / std::sqrt(aa * bb) : 0.0;
}

// The period of something that repeats about every `guess` samples, from how like itself it is twenty periods on.
static double period(const std::vector<float>& x, double guess) {
	double best = guess, most = -2;
	for (double p = guess * 0.985; p <= guess * 1.015; p += guess * 0.00005) {
		const double a = alike(x, p * 20.0);
		if (a > most) {
			most = a;
			best = p;
		}
	}
	return best;
}

// The mouth's ring when it is struck once, with the named vowel held in it.
static std::vector<float> struck(const char* vowel, float throat = 0.5f) {
	Bench b((std::string("[") + vowel + "]").c_str());
	b.c.carrier = true;
	b.c.slur = 0.f;
	b.c.throat = throat;
	b.in.step = true;
	b.run(0.1);
	b.in.carrier = 1.f;
	b.record = true;
	b.step();
	b.in.carrier = 0.f;
	b.run(0.085);
	return b.rec;
}

TEST(knobs) {
	check(std::fabs(rateOf(0.f) - 0.25f) < 1e-5f && std::fabs(rateOf(0.5f) - 1.f) < 1e-5f && std::fabs(rateOf(1.f) - 4.f) < 1e-5f, "RATE: a quarter, the usual, four times");
	check(std::fabs(pitchOf(0.f) - 40.f) < 1e-3f && std::fabs(pitchOf(1.f) - 400.f) < 1e-2f, "PITCH: 40 Hz to 400 Hz");
	check(std::fabs(throatOf(0.f) - 0.6f) < 1e-5f && std::fabs(throatOf(0.5f) - 1.f) < 1e-5f && std::fabs(throatOf(1.f) - 1.6f) < 1e-5f, "THROAT: 0.6, 1, 1.6");
	check(slurSeconds(0.f) == 0.f && std::fabs(slurSeconds(1.f) - 0.12f) < 1e-4f && gritSeconds(0.f) == 0.f && std::fabs(gritSeconds(1.f) - 0.03f) < 1e-5f, "SLUR and GRIT are nothing at nothing");
	check(rateOf(NAN) == rateOf(0.f) && pitchOf(-3.f) == pitchOf(0.f) && throatOf(9.f) == throatOf(1.f) && slurSeconds(NAN) == 0.f, "a knob that is not a number is the knob at nothing");
}

TEST(the_mouth) {
	const int vowels[11] = {IY, IH, EH, AE, AA, AO, AH, UH, UW, ER, AX};
	int right = 0;
	std::string wrong;
	for (int s : vowels) {
		const SoundSpec& t = soundSpec(s);
		const std::vector<float> ring = struck(soundName(s));
		const double first = peakBetween(ring, 150.0, 0.5 * (t.f[0] + t.f[1]), 48000.0), second = peakBetween(ring, 0.5 * (t.f[0] + t.f[1]), 0.5 * (t.f[1] + t.f[2]), 48000.0);
		if (std::fabs(first / t.f[0] - 1.0) < 0.1 && std::fabs(second / t.f[1] - 1.0) < 0.1)
			right++;
		else
			wrong += f(" %s: %.0f and %.0f for %.0f and %.0f;", 0, first, second, t.f[0]).replace(1, 6, soundName(s)) + f(" %.0f", t.f[1]);
	}
	check(right == 11, f("each of the eleven steady vowels rings at its first two resonances, to a tenth (%.0f do)", right) + wrong);
	const SoundSpec& aa = soundSpec(AA);
	const double big = peakBetween(struck("AA", 0.f), 150.0, 550.0, 48000.0), small = peakBetween(struck("AA", 1.f), 600.0, 1450.0, 48000.0), high = peakBetween(struck("AA", 1.f), 1450.0, 2800.0, 48000.0);
	check(std::fabs(big / (0.6 * aa.f[0]) - 1.0) < 0.1 && std::fabs(small / (1.6 * aa.f[0]) - 1.0) < 0.1 && std::fabs(high / (1.6 * aa.f[1]) - 1.0) < 0.1,
		f("THROAT moves them in proportion: AA's first at %.0f Hz with it down and %.0f Hz with it up, its second at %.0f Hz", big, small, high));
	const std::vector<float> fourth = struck("AX");
	const double top = peakBetween(fourth, 2900.0, 3800.0, 48000.0);
	check(std::fabs(top - FOURTH_RESONANCE) < 200.0, f("the fourth resonance stays near 3300 Hz: %.0f", top));
	// a vowel that moves
	Bench b("[AY]");
	b.c.slur = 0.f;
	b.in.step = true;
	b.run(0.002);
	const float early = b.v.resonanceNow(1);
	b.run(1.0);
	const float late = b.v.resonanceNow(1);
	check(std::fabs(early - 1200.f) < 30.f && std::fabs(late - 2000.f) < 1.f, f("a moving vowel goes from one place to another and, held, stays at the second: %.0f Hz to %.0f Hz", early, late));
}

TEST(pitch) {
	for (int round = 0; round < 3; round++) {
		Bench b("[AA]");
		b.c.voct = round == 1 ? 1.f : (round == 2 ? -0.5f : 0.f);
		b.c.pitch = round == 2 ? 0.8f : 0.44f;
		b.in.step = true;
		b.run(0.3);
		b.record = true;
		b.run(1.5);
		const double want = pitchOf(b.c.pitch) * std::pow(2.0, b.c.voct), got = 48000.0 / period(b.rec, 48000.0 / want), cents = 1200.0 * std::log2(got / want);
		check(std::fabs(cents) < 2.0, f("PITCH and V/OCT: %.2f Hz wanted, %.2f Hz heard, %.2f cents out", want, got, cents));
		if (round == 0)
			check(alike(b.rec, 3.0 * 48000.0 / want) > 0.95, f("a held vowel repeats at its pitch: %.3f alike three periods on", alike(b.rec, 3.0 * 48000.0 / want)));
	}
	Bench w("[AA]");
	w.c.breath = 1.f;
	w.in.step = true;
	w.run(0.3);
	w.record = true;
	w.run(1.5);
	const double p = 48000.0 / pitchOf(0.44f);
	check(std::fabs(alike(w.rec, 3.0 * p)) < 0.1 && rms(w.rec) > 0.05, f("BREATH at full has no pitch in it: %.3f alike three periods on, at %.3f rms", alike(w.rec, 3.0 * p), rms(w.rec)));
	Bench slide("[AA]");
	slide.in.step = true;
	slide.run(0.2);
	slide.c.voct = 2.f;
	slide.step();
	check(std::fabs(slide.v.pitchNow() / (pitchOf(0.44f) * 4.f) - 1.f) < 1e-4f, "V/OCT is followed while a vowel is held");
	slide.c.voct = 1e9f;
	slide.c.pitch = 1.f;
	slide.step();
	check(slide.v.pitchNow() <= 12000.f, f("the pitch stops at a quarter of the sample rate: %.0f Hz", slide.v.pitchNow()));
}

TEST(silence) {
	Bench b("the machine is broken.");
	b.run(0.5);
	check(b.energy == 0.0 && b.sylSamples == 0 && b.wordSamples == 0 && b.ends == 0 && b.mouthMax == 0.0, "nothing is said until it is asked: nothing at all at OUT, and no gate");
	b.speak();
	b.untilDone();
	b.run(0.2);
	const long before = b.n;
	b.energy = 0;
	b.run(1.0);
	check(b.energy == 0.0 && b.out.mouth == 0.f && !b.out.word && !b.out.syl && b.n - before == 48000, "a fifth of a second after the last sound there is nothing at all again");
	Bench none("");
	none.speak();
	none.gate(0.1);
	none.run(0.2);
	check(none.energy == 0.0 && none.ends == 0 && !none.v.busy(), "with no text SPEAK and STEP say nothing");
	Voice bare;
	Controls c;
	Input in;
	Output out;
	in.speak = in.step = true;
	bare.process(c, in, 48000.f, out);
	check(out.out == 0.f && !out.word && !bare.busy(), "and so with no script at all");
}

TEST(speak) {
	Bench b("The machine is broken.");
	b.speak();
	const double took = b.untilDone();
	b.run(0.3);
	check(b.saidAll() == "0 1 2 3 4 5", "SPEAK says every syllable once, in order: " + b.saidAll());
	check(b.ends == 1 && b.sylRises == 6 && b.wordRises == 4, f("END fires once, SYL rises for each of six syllables and WORD for each of four words: %.0f, %.0f, %.0f", b.ends, b.sylRises, b.wordRises));
	check(took > 0.8 && took < 2.0, f("at the usual RATE it takes a second or so: %.2f s", took));
	check(b.peak > 0.5 && b.peak < 1.25, f("it comes out near full level: peak %.2f of 1", b.peak));
	check(b.wrong == 0, f("SYL is only high inside WORD, and nothing goes out of range (%.0f samples wrong)", b.wrong));
	check(b.wordSamples > 0.6 * took * 48000 && b.sylSamples > 0.3 * took * 48000 && b.sylSamples < b.wordSamples, f("WORD is high for most of it and SYL for the vowels: %.2f s and %.2f s of %.2f s", b.wordSamples / 48000.0, b.sylSamples / 48000.0, took));
	check(b.mouthMax > 0.5, f("MOUTH opens with it: to %.2f", b.mouthMax));
	// again while it speaks: from the start
	Bench again("The machine is broken.");
	again.speak();
	again.run(0.5);
	again.speak();
	again.untilDone();
	check(again.said.size() > 6 && again.said.back() == 5 && again.ends == 1 && again.saidAll().find(" 0 1 2 3 4 5") != std::string::npos, "a trigger while it speaks starts it again: " + again.saidAll());
	// rests are waited through
	Bench quick("one two"), rests("one, two"), stops("one. two");
	quick.speak();
	rests.speak();
	stops.speak();
	const double a = quick.untilDone(), r = rests.untilDone(), s = stops.untilDone();
	check(std::fabs((r - a) - 0.15) < 0.01 && std::fabs((s - a) - 0.35) < 0.01, f("a comma is a rest of %.2f s and a full stop of %.2f s", r - a, s - a));
	// RATE
	Bench fast("The machine is broken."), slow("The machine is broken.");
	fast.c.rate = 1.f;
	slow.c.rate = 0.f;
	fast.speak();
	slow.speak();
	const double tf = fast.untilDone(), ts = slow.untilDone(30.0);
	check(std::fabs(tf / took - 0.25) < 0.01 && std::fabs(ts / took - 4.0) < 0.05 && fast.ends == 1 && slow.ends == 1, f("RATE: %.2f s at full, %.2f s in the middle, %.2f s at nothing", tf, took, ts));
}

TEST(step) {
	// a held gate holds the vowel; the last consonants follow its fall
	Bench b("[M AA S]");
	b.in.step = true;
	b.run(1.0);
	const long held = b.sylSamples;
	check(b.v.busy() && b.out.syl && b.ends == 0 && std::fabs(held / 48000.0 - 0.93) < 0.01, f("a gate held a second holds the vowel for it, after the first consonant: SYL high for %.3f s", held / 48000.0));
	b.in.step = false;
	b.record = true;
	const double tail = b.untilDone();
	const double hiss = at(std::vector<float>(b.rec.begin(), b.rec.begin() + 4096), 6500.0, 48000.0), low = at(std::vector<float>(b.rec.begin(), b.rec.begin() + 4096), 700.0, 48000.0);
	check(std::fabs(tail - 0.1) < 0.005 && !b.out.syl && b.ends == 1 && hiss > low, f("when the gate falls the last consonant follows, and then END: %.3f s of S", tail));
	// a short trigger gives the vowel its usual length
	Bench t("[M AA S]");
	t.gate();
	const double whole = t.untilDone() + 0.001;
	check(std::fabs(t.sylSamples / 48000.0 - 0.16 * 1.4) < 0.005 && std::fabs(whole - (0.07 + 0.224 + 0.1)) < 0.005, f("a short trigger gives the vowel its usual length: %.3f s of vowel in %.3f s", t.sylSamples / 48000.0, whole));
	// each step is the next syllable
	Bench s("the machine is broken.");
	std::string order;
	for (int i = 0; i < 6; i++) {
		s.gate();
		s.untilDone();
		order += std::to_string(s.v.nextSyllable()) + (s.out.word ? "w " : " ");
		if (i < 5)
			check(s.ends == 0, "");
	}
	check(order == "1 2w 3 4 5w 6 " && s.saidAll() == "0 1 2 3 4 5" && s.ends == 1, "each step says the next syllable, WORD staying high between the syllables of a word, and END comes after the last: " + order);
	s.gate();
	s.untilDone();
	s.run(0.2);
	check(s.said.size() == 6 && s.ends == 1 && !s.v.busy(), "with LOOP off a step past the end says nothing");
	s.c.loop = true;
	s.gate();
	s.untilDone();
	check(s.said.size() == 7 && s.said.back() == 0, "with LOOP on it starts again, and the rest at the phrase's very end takes no step");
	// a step while the last one is still sounding
	Bench cut("the machine is broken.");
	cut.gate();
	cut.run(0.01);
	cut.gate();
	cut.untilDone();
	check(cut.saidAll() == "0 1" && cut.wrong == 0, "a step before the last has finished goes on to the next: " + cut.saidAll());
}

TEST(rests_and_words) {
	Bench r("one, two");
	r.gate();
	r.untilDone();
	r.gate();
	r.run(0.3);
	const bool quiet = r.said.size() == 1 && !r.v.busy() && r.v.nextSyllable() == 2 && r.ends == 0;
	r.gate();
	r.untilDone();
	check(quiet && r.saidAll() == "0 2" && r.ends == 1, "a rest in the text takes a step and says nothing: " + r.saidAll());
	Bench w("the machine is broken.");
	w.c.words = true;
	std::string order;
	for (int i = 0; i < 4; i++) {
		w.gate();
		w.untilDone();
		order += w.saidAll() + " / ";
		w.said.clear();
	}
	check(order == "0 / 1 2 / 3 / 4 5 / " && w.ends == 1 && w.wordRises == 4, "with the switch at WORD a step is a whole word: " + order);
	Bench held("the machine is broken.");
	held.c.words = true;
	held.gate();
	held.untilDone();
	held.in.step = true;
	held.run(2.0);
	check(!held.v.busy() && held.saidAll() == "0 1 2", "and a word is said at RATE however long the gate is");
	Bench wr("one, two");
	wr.c.words = true;
	wr.gate();
	wr.untilDone();
	wr.gate();
	wr.run(0.3);
	wr.gate();
	wr.untilDone();
	check(wr.saidAll() == "0 2", "a rest takes a step of words too: " + wr.saidAll());
}

TEST(reset_and_loop) {
	Bench b("the machine is broken.");
	b.gate();
	b.untilDone();
	b.gate();
	b.untilDone();
	b.reset();
	check(b.v.nextSyllable() == 0 && !b.out.word, "RESET goes back to the first syllable");
	b.gate();
	b.untilDone();
	check(b.said.back() == 0, "and the next step says it");
	Bench s("the machine is broken.");
	s.speak();
	s.run(0.3);
	s.reset();
	s.run(0.2);
	check(!s.v.busy() && s.out.out == 0.f && s.ends == 0 && s.v.nextSyllable() == 0, "RESET while it speaks stops it");
	Bench l("one two.");
	l.c.loop = true;
	l.speak();
	l.run(3.0);
	const long rounds = l.ends;
	l.c.loop = false;
	const double left = l.untilDone();
	l.run(0.3);
	check(rounds >= 3 && l.ends >= rounds && l.ends <= rounds + 1 && left < 1.2 && l.out.out == 0.f, f("LOOP: SPEAK goes round and round, END each time (%.0f in three seconds), until LOOP is off", rounds));
	Bench gap("one two."), none("one two");
	gap.c.loop = none.c.loop = true;
	gap.speak();
	none.speak();
	while (gap.ends < 2 && gap.n < 480000)
		gap.step();
	while (none.ends < 2 && none.n < 480000)
		none.step();
	check(std::fabs((gap.n - none.n) / 48000.0 - 0.35) < 0.01, f("going round, a full stop at the end is the pause before it starts again: %.3f s", (gap.n - none.n) / 48000.0));
}

TEST(phrases) {
	Bench b("machine\nbroken\none");
	b.gate();
	b.untilDone();
	b.c.phrase = 1;
	b.run(0.1);
	check(b.v.phraseInHand() == 0, "a new phrase waits while a word is half said");
	b.gate();
	b.untilDone();
	check(b.v.phraseInHand() == 0 && b.saidAll() == "0 1" && b.ends == 1, "the next step finishes the word");
	b.run(0.01);
	check(b.v.phraseInHand() == 1 && b.v.nextSyllable() == 0, "and then the new phrase is taken up, from its start");
	b.gate();
	b.untilDone();
	b.c.phrase = 2;
	b.speak();
	check(b.v.phraseInHand() == 2 && b.v.syllableSounding() == 0, "SPEAK takes a new phrase up at once");
	b.untilDone();
	b.c.phrase = 5;
	b.run(0.01);
	check(b.v.phraseInHand() == 2, "PHRASE past the last line goes round: the sixth of three is the third");
	b.c.phrase = -1;
	b.run(0.01);
	check(b.v.phraseInHand() == 2, "and before the first");
	// while a phrase goes round, the new one is taken at the end
	Bench l("one two\nthree");
	l.c.loop = true;
	l.speak();
	l.run(0.1);
	l.c.phrase = 1;
	l.run(0.1);
	const bool waited = l.v.phraseInHand() == 0;
	while (l.ends < 1 && l.n < 480000)
		l.step();
	l.run(0.01);
	check(waited && l.v.phraseInHand() == 1, "going round, a new phrase is taken up when the one in hand ends");
	// the text changed under it
	Bench t("the machine is broken.");
	t.speak();
	t.run(0.4);
	Script other = readText("one");
	t.v.setScript(&other);
	t.untilDone();
	t.run(0.3);
	check(t.wrong == 0 && !t.v.busy() && t.v.nextSyllable() <= 1, "a new text while it speaks does no harm: it goes on from the new one's start");
	t.v.setScript(NULL);
	t.speak();
	t.gate();
	t.run(0.2);
	check(!t.v.busy() && t.wrong == 0, "nor does taking the text away");
}

TEST(carrier) {
	Bench b("[AA]");
	b.c.carrier = true;
	b.in.step = true;
	b.run(0.1);
	b.record = true;
	for (int i = 0; i < 24000; i++) {
		b.in.carrier = (float) std::sin(2.0 * M_PI * 730.0 * i / 48000.0);
		b.step();
	}
	const double through = rms(b.rec), there = at(b.rec, 730.0, 48000.0), buzz = at(b.rec, pitchOf(0.44f) * 2.0, 48000.0);
	check(through > 0.3 && there > 1000.0 * buzz, f("a carrier comes out shaped by the mouth, in place of the buzz: %.2f rms", through));
	b.in.carrier = 0.f;
	b.rec.clear();
	b.run(0.2);
	b.rec.erase(b.rec.begin(), b.rec.begin() + 4800);
	check(rms(b.rec) < 1e-6, f("with a cable in and nothing coming down it a vowel is silent: %.2g", rms(b.rec)));
	Bench far("[AA]"), near("[AA]");
	far.c.carrier = near.c.carrier = true;
	far.in.step = near.in.step = true;
	far.record = near.record = true;
	for (int i = 0; i < 48000; i++) {
		far.in.carrier = (float) std::sin(2.0 * M_PI * 4500.0 * i / 48000.0);
		near.in.carrier = (float) std::sin(2.0 * M_PI * 1090.0 * i / 48000.0);
		far.step();
		near.step();
	}
	check(rms(near.rec) > 5.0 * rms(far.rec), f("what of the carrier is at a resonance gets out, and what is far from one does not: %.3f against %.3f", rms(near.rec), rms(far.rec)));
	Bench s("[S AA]");
	s.c.carrier = true;
	s.speak();
	s.record = true;
	s.run(0.09);
	check(rms(s.rec) > 0.03, f("the hiss is still the machine's own, so an S is heard whatever the carrier: %.3f rms", rms(s.rec)));
	Bench gone("one two");
	gone.c.carrier = true;
	gone.in.carrier = 1.f;
	gone.speak();
	gone.untilDone();
	gone.run(0.2);
	gone.energy = 0;
	gone.run(0.5);
	check(gone.energy == 0.0, "and it is silent between phrases whatever comes down the cable");
	Bench hot("[AA]");
	hot.c.carrier = true;
	hot.in.step = true;
	for (int i = 0; i < 24000; i++) {
		hot.in.carrier = i % 66 < 33 ? 4.f : -4.f;
		hot.step();
	}
	check(hot.peak > 1.5 && hot.peak <= 2.0 && hot.wrong == 0, f("a carrier far too loud is bent over and never passes twice full level: %.2f", hot.peak));
	Bench own("[AA]");
	own.in.carrier = 1.f;
	own.in.step = true;
	own.record = true;
	own.run(0.5);
	check(rms(own.rec) > 0.1 && own.c.carrier == false, "with no cable the buzz is used");
}

TEST(character) {
	// INTONE
	Bench flat("the machine is broken.");
	flat.speak();
	bool same = true;
	while (flat.v.busy()) {
		flat.step();
		same = same && flat.v.pitchNow() == pitchOf(0.44f);
	}
	check(same, "INTONE at nothing: a monotone, exactly");
	Bench fall("the machine is broken."), ask("the machine is broken?");
	fall.c.intone = ask.c.intone = 1.f;
	fall.speak();
	ask.speak();
	float first = 0, lastStart = 0, lastEnd = 0, askStart = 0, askEnd = 0;
	while (fall.v.busy()) {
		fall.step();
		ask.step();
		if (fall.out.syl && fall.v.syllableSounding() == 0)
			first = fall.v.pitchNow();
		if (fall.out.syl && fall.v.syllableSounding() == 5) {
			if (lastStart == 0)
				lastStart = fall.v.pitchNow();
			lastEnd = fall.v.pitchNow();
		}
		if (ask.out.syl && ask.v.syllableSounding() == 5) {
			if (askStart == 0)
				askStart = ask.v.pitchNow();
			askEnd = ask.v.pitchNow();
		}
	}
	check(first > lastStart * 1.2f && lastEnd < lastStart * 0.95f && askEnd > askStart * 1.15f, f("INTONE at full: the pitch falls through the phrase (%.0f Hz to %.0f Hz), drops at a full stop (to %.0f Hz) and rises at a question mark (to %.0f Hz)", first, lastStart, lastEnd, askEnd) + f(", from %.0f Hz", askStart));
	// SLUR
	Bench hard("[IY/AA]"), soft("[IY/AA]");
	hard.c.slur = 0.f;
	soft.c.slur = 1.f;
	hard.speak();
	soft.speak();
	while (hard.v.syllableSounding() != 1) {
		hard.step();
		soft.step();
	}
	hard.step();
	soft.run(0.01);
	check(hard.v.resonanceNow(0) == 730.f && soft.v.resonanceNow(0) < 400.f, f("SLUR at nothing: the mouth jumps (%.0f Hz at once); at full it is slow (%.0f Hz after a hundredth of a second)", hard.v.resonanceNow(0), soft.v.resonanceNow(0)));
	// STUTTER
	Bench clean("the machine is broken."), caught("the machine is broken."), twin("the machine is broken.");
	caught.c.stutter = twin.c.stutter = 1.f;
	clean.speak();
	caught.speak();
	twin.speak();
	const double usual = clean.untilDone(), longer = caught.untilDone();
	twin.untilDone();
	check(longer > usual + 6 * 0.05 && caught.ends == 1 && caught.saidAll() == "0 1 2 3 4 5", f("STUTTER at full: every syllable catches, and the phrase is still said once through (%.2f s for %.2f s)", longer, usual));
	check(twin.n == caught.n && twin.energy == caught.energy, "the same seed catches the same way");
	Bench half("the machine is broken.");
	half.c.stutter = 0.5f;
	half.c.loop = true;
	half.speak();
	half.run(usual * 20);
	check(half.ends < 20 && half.ends > 10, f("at half some do: %.0f times round in the time twenty take clean", half.ends));
	// GRIT
	Bench fine("[AA]"), coarse("[AA]");
	coarse.c.grit = 1.f;
	fine.in.step = coarse.in.step = true;
	fine.run(0.1);
	coarse.run(0.1);
	fine.record = coarse.record = true;
	fine.run(0.5);
	coarse.run(0.5);
	std::set<float> fineLevels(fine.rec.begin(), fine.rec.end()), coarseLevels(coarse.rec.begin(), coarse.rec.end());
	long changes = 0;
	for (size_t i = 1; i < coarse.rec.size(); i++)
		changes += coarse.rec[i] != coarse.rec[i - 1];
	check(fineLevels.size() > 5000 && coarseLevels.size() < 100 && changes < 24000 / 4, f("GRIT at full: %.0f levels where there were %.0f, and %.0f changes a second", coarseLevels.size(), fineLevels.size(), changes * 2.0));
	Bench stepped("[AY]");
	stepped.c.grit = 1.f;
	stepped.c.slur = 0.f;
	stepped.speak();
	std::set<float> places;
	while (stepped.v.busy()) {
		stepped.step();
		if (stepped.out.syl)
			places.insert(stepped.v.resonanceNow(1));
	}
	check(places.size() >= 3 && places.size() <= 12, f("and the mouth is in few places: %.0f on the way through a moving vowel", places.size()));
	// MOUTH
	Bench m("[M AA]");
	m.c.slur = 0.f;
	m.speak();
	m.run(0.06);
	const float shut = m.out.mouth;
	m.run(0.15);
	check(shut < 0.02f && m.out.mouth > 0.9f, f("MOUTH: shut on M (%.2f), wide on AA (%.2f)", shut, m.out.mouth));
}

TEST(rates) {
	double took[3], peak[3];
	const float rates[3] = {44100.f, 48000.f, 192000.f};
	for (int i = 0; i < 3; i++) {
		Bench b("The machine is broken, and nothing works.");
		b.rate = rates[i];
		b.speak();
		took[i] = b.untilDone();
		peak[i] = b.peak;
		check(b.wrong == 0 && b.ends == 1, "");
	}
	check(std::fabs(took[0] / took[1] - 1.0) < 0.005 && std::fabs(took[2] / took[1] - 1.0) < 0.005, f("it takes as long at any sample rate: %.3f s, %.3f s, %.3f s", took[0], took[1], took[2]));
	check(std::fabs(peak[0] / peak[1] - 1.0) < 0.35 && std::fabs(peak[2] / peak[1] - 1.0) < 0.35, f("and is about as loud: %.2f, %.2f, %.2f", peak[0], peak[1], peak[2]));
	Bench low("[S IY]");
	low.rate = 8000.f;
	low.speak();
	low.untilDone();
	check(low.wrong == 0 && low.ends == 1, "at 8 kHz the resonances and the hiss are kept under the top");
}

TEST(nothing_goes_wrong) {
	std::srand(11);
	Script a = readText("The machine is broken, and nothing works.\nAre you there?\n[S T]\none two three four five six seven eight nine ten"), z = readText("zero");
	Voice v;
	v.seed(5);
	v.setScript(&a);
	Controls c;
	Input in;
	Output out;
	const float odd[8] = {NAN, INFINITY, -INFINITY, 1e30f, -1e30f, 0.f, 1.f, 0.5f};
	bool sound = true;
	for (int round = 0; round < 400; round++) {
		float* knobs[9] = {&c.rate, &c.pitch, &c.throat, &c.breath, &c.intone, &c.slur, &c.stutter, &c.grit, &c.voct};
		for (float* k : knobs)
			*k = std::rand() % 3 ? std::rand() / (float) RAND_MAX : odd[std::rand() % 8];
		c.phrase = std::rand() % 3 ? std::rand() % 40 - 20 : (std::rand() % 2 ? 2147483647 : -2147483647 - 1);
		c.words = std::rand() % 2;
		c.loop = std::rand() % 2;
		c.carrier = std::rand() % 4 == 0;
		const float rate = std::rand() % 10 ? 48000.f : odd[std::rand() % 8];
		if (round % 37 == 0)
			v.setScript(std::rand() % 3 == 0 ? NULL : (std::rand() % 2 ? &a : &z));
		const int every = 1 + std::rand() % 400;
		for (int i = 0; i < 2000; i++) {
			in.speak = std::rand() % (every * 20) == 0;
			in.reset = std::rand() % (every * 50) == 0;
			if (std::rand() % every == 0)
				in.step = !in.step;
			in.carrier = std::rand() % 50 ? (float) std::sin(i * 0.1) : odd[std::rand() % 8];
			v.process(c, in, rate, out);
			sound = sound && std::isfinite(out.out) && std::fabs(out.out) <= 2.f && out.mouth >= 0.f && out.mouth <= 1.f && !(out.syl && !out.word) && std::isfinite(v.pitchNow());
		}
	}
	check(sound, "knobs, voltages, a carrier and a sample rate that are not numbers, triggers at audio rate and the text changed under it: OUT stays a number in range, MOUTH between shut and open, SYL inside WORD");
	// and it still speaks afterwards
	v.reset();
	v.setScript(&a);
	c = Controls();
	in = Input();
	in.speak = true;
	double energy = 0;
	int ends = 0;
	for (int i = 0; i < 48000 * 4; i++) {
		v.process(c, in, 48000.f, out);
		in.speak = false;
		energy += out.out * out.out;
		ends += out.end;
	}
	check(energy > 100.0 && ends == 1 && out.out == 0.f, "and after all that it says its phrase as it did");
}

int main() {
	RUN(words);
	RUN(exceptions);
	RUN(sounds);
	RUN(lines);
	RUN(syllables);
	RUN(texts);
	RUN(knobs);
	RUN(the_mouth);
	RUN(pitch);
	RUN(silence);
	RUN(speak);
	RUN(step);
	RUN(rests_and_words);
	RUN(reset_and_loop);
	RUN(phrases);
	RUN(carrier);
	RUN(character);
	RUN(rates);
	RUN(nothing_goes_wrong);
	std::printf("%d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
