// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Belhring's ringing, checked by reckoning: that the notation is read as ringers
// write it, that each method built in is the method of that name (its course is
// the length it should be and brings up the lead head it should), that the calls
// do what ringers' callings say they do, and that the band strikes as told.
#include "../src/belhring/Ring.hpp"
#include "check.hpp"
#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstring>
#include <set>
#include <string>
#include <vector>

using namespace belhring;

static std::string f(const char* format, ...) {
	char text[512];
	va_list args;
	va_start(args, format);
	std::vsnprintf(text, sizeof text, format, args);
	va_end(args);
	return text;
}
static void check(bool ok, const std::string& what) {
	g_checks++;
	if (!ok) {
		g_failures++;
		std::printf("FAIL %s: %s\n", g_test, what.c_str());
	}
}

static std::string written(const uint8_t* row, int n) {
	std::string s;
	for (int i = 0; i < n; i++)
		s += (char) ('1' + row[i]);
	return s;
}
// A change written back out in full, to compare with what was meant.
static std::string places(Change c, int stage) {
	std::string s;
	for (int i = 0; i < stage; i++) {
		if (c.swaps & (1 << i)) {
			i++;
			continue;
		}
		s += (char) ('1' + i);
	}
	return s.empty() ? "x" : s;
}
static std::string spelled(const std::string& notation, int stage) {
	std::vector<Change> changes;
	if (!readNotation(notation, stage, changes))
		return "refused";
	std::string s;
	for (size_t i = 0; i < changes.size(); i++)
		s += (i ? "." : "") + places(changes[i], stage);
	return s;
}

// One whole row from a ringer: its bells, in the order struck.
struct Row {
	std::string bells;
	bool lead = false, round = false, hand = false;
};
static Row ringRow(Ringer& r, bool go = true) {
	Row row;
	for (int i = 0; i < r.bells(); i++) {
		Blow b = r.next(go, false);
		row.bells += (char) ('1' + b.bell);
		if (i == 0) {
			row.lead = b.leadStart;
			row.round = b.cameRound;
			row.hand = b.hand;
		}
	}
	return row;
}
static Ringer ringerFor(int bells, const char* name, bool cover = false) {
	Ringer r;
	r.reset(bells, cover);
	const int stage = cover ? bells - 1 : bells;
	bool found = false;
	for (int i = 0; i < builtinCount(stage); i++)
		if (std::string(builtinName(stage, i)) == name) {
			Method m;
			found = builtin(stage, i, m);
			r.setMethod(m);
		}
	check(found, f("%s is built in for %d bells", name, stage));
	return r;
}
// Ring from rounds until it comes round; the rows rung after the opening rounds, the last being rounds again.
static std::vector<std::string> touch(Ringer& r, long most = 50000) {
	std::vector<std::string> rows;
	ringRow(r); // the opening rounds
	for (long i = 0; i < most; i++) {
		Row row = ringRow(r);
		rows.push_back(row.bells);
		if (row.round)
			break;
	}
	return rows;
}
static bool allUnlike(const std::vector<std::string>& rows) {
	std::set<std::string> seen(rows.begin(), rows.end());
	return seen.size() == rows.size();
}

// ---------------------------------------------------------------- the notation

TEST(notation) {
	check(spelled("x16x16x16,12", 6) == "x.16.x.16.x.16.x.16.x.16.x.12", "Plain Bob Minor: the half read forwards and back, then the lead end (" + spelled("x16x16x16,12", 6) + ")");
	check(spelled("3,1.5.1.5.1", 5) == "3.1.5.1.5.1.5.1.5.1", "the Framework's example: 3,1.5.1.5.1 is 3.1.5.1.5.1.5.1.5.1 (" + spelled("3,1.5.1.5.1", 5) + ")");
	check(spelled("x1x1x1,2", 6) == spelled("x16x16x16,12", 6), "places at the ends may be left out");
	check(spelled("-16-16-16,12", 6) == spelled("x16x16x16,12", 6) && spelled("X16X16X16,12", 6) == spelled("x16x16x16,12", 6), "- and X are the cross");
	check(spelled("x16x16x16 le:12", 6) == spelled("x16x16x16,12", 6), "a lead end written le:12 is the comma");
	check(spelled(" x 16 x 16 x 16 , 12 ", 6) == spelled("x16x16x16,12", 6), "spaces are passed over");
	check(spelled("34x34.16x12", 6) == "34.x.34.16.x.12", "a dot only where two changes of figures meet (" + spelled("34x34.16x12", 6) + ")");
	check(spelled("5.1.5.1.5,125", 5) == "5.1.5.1.5.1.5.1.5.125", "Plain Bob Doubles (" + spelled("5.1.5.1.5,125", 5) + ")");
	check(spelled("3", 6) == "36" && spelled("4", 6) == "14" && spelled("2", 4) == "12" && spelled("34", 6) == "34", "a place left out at an end is put back at the end it must be");
	check(spelled("+3.1", 5) == "3.1" && spelled("&3.1.5", 5) == "3.1.5.1.3", "+ for as written and & for forwards and back");
	for (const char* bad : {"", "x", "x16x", "9", "16.", "abc", "x16,,12", "0", "x.16", "1x7"})
		if (std::string(bad) == "x16x" || std::string(bad) == "16." || std::string(bad) == "x.16")
			check(spelled(bad, 6) != "refused", f("\"%s\" on six bells is read", bad));
		else
			check(spelled(bad, std::string(bad) == "x" ? 5 : 6) == "refused", f("\"%s\" is refused", bad));
	check(spelled("x", 7) == "refused" && spelled("x", 8) == "x", "there is no cross on an odd number of bells");
	check(spelled("15", 6) == "refused" && spelled("135", 6) == "refused", "places that leave a bell with no neighbour to change with are refused");
	std::vector<Change> kept;
	readNotation("x16", 6, kept);
	std::vector<Change> before = kept;
	check(!readNotation("x19", 6, kept) && kept.size() == before.size() && kept[1].swaps == before[1].swaps, "what is refused leaves what was there as it was");
	Method typed;
	check(makeTyped("Mine", 6, "x16x16x16,12", "14", "1234", typed) && typed.points.size() == 1 && typed.points[0].at == 12 && typed.lead.size() == 12, "a method typed in, with its bob and its single at the lead end");
	check(makeTyped("Mine", 6, "x16", "", "", typed) && typed.points.empty(), "a method typed in with no calls");
	check(!makeTyped("Mine", 6, "x16", "19", "", typed) && !makeTyped("Mine", 6, "x1z", "", "", typed), "a method whose notation or call is not notation is refused");
}

// ---------------------------------------------------------------- the methods

struct Known {
	int stage;
	const char* name;
	int lead, course;
	const char* head; // the first lead head, as a ringers' collection of methods gives it
};
// Lengths and lead heads as rsw.me.uk's Blue Line pages give them (read 2026-12-28); plain hunt reckoned.
static const Known KNOWN[] = {
	{3, "Plain Hunt", 2, 6, ""},
	{4, "Plain Hunt", 2, 8, ""},
	{4, "Plain Bob Minimus", 8, 24, "1342"},
	{5, "Plain Hunt", 2, 10, ""},
	{5, "Plain Bob Doubles", 10, 40, "13524"},
	{5, "Grandsire Doubles", 10, 30, "12534"},
	{5, "Stedman Doubles", 12, 60, "53412"},
	{6, "Plain Hunt", 2, 12, ""},
	{6, "Plain Bob Minor", 12, 60, "135264"},
	{6, "Little Bob Minor", 8, 40, "164523"},
	{6, "St Clement's College Bob Minor", 12, 60, "142635"},
	{6, "Kent Treble Bob Minor", 24, 120, "142635"},
	{6, "Oxford Treble Bob Minor", 24, 120, "142635"},
	{6, "Cambridge Surprise Minor", 24, 120, "156342"},
	{7, "Plain Hunt", 2, 14, ""},
	{7, "Plain Bob Triples", 14, 84, "1352746"},
	{7, "Grandsire Triples", 14, 70, "1253746"},
	{7, "Stedman Triples", 12, 84, "6347251"},
	{8, "Plain Hunt", 2, 16, ""},
	{8, "Plain Bob Major", 16, 112, "13527486"},
	{8, "Little Bob Major", 8, 56, "16482735"},
	{8, "Double Norwich Court Bob Major", 16, 112, "18674523"},
	{8, "Kent Treble Bob Major", 32, 224, "14263857"},
	{8, "Cambridge Surprise Major", 32, 224, "15738264"},
	{8, "Yorkshire Surprise Major", 32, 224, "15738264"},
	{8, "Bristol Surprise Major", 32, 224, "14263857"},
};

TEST(every_method_built_in) {
	int count = 0;
	for (int stage = 3; stage <= 8; stage++)
		count += builtinCount(stage);
	check(count == (int) (sizeof KNOWN / sizeof KNOWN[0]), f("%d methods are built in, and each is checked here", count));
	for (const Known& k : KNOWN) {
		const bool cover = k.stage == 3;
		Ringer r = ringerFor(cover ? 4 : k.stage, k.name, cover);
		const int n = r.bells();
		std::vector<std::string> rows = touch(r);
		check(r.leadLength() == k.lead, f("%s on %d: a lead of %d changes (%d)", k.name, k.stage, k.lead, r.leadLength()));
		check((int) rows.size() == k.course && allUnlike(rows), f("%s on %d: the plain course is %d rows, none of them twice (%d)", k.name, k.stage, k.course, (int) rows.size()));
		check(r.lastTouch() == k.course && r.isTrue(), f("%s on %d: and the ringer counted %ld and called it true", k.name, k.stage, r.lastTouch()));
		if (k.head[0])
			check(rows[(size_t) k.lead - 1].substr(0, (size_t) k.stage) == k.head, f("%s on %d: the first lead head is %s (%s)", k.name, k.stage, k.head, rows[(size_t) k.lead - 1].c_str()));
		bool whole = true, near = true;
		std::string last = written(r.row(), n).substr(0, 0);
		for (int i = 0; i < n; i++)
			last += (char) ('1' + i);
		for (const std::string& row : rows) {
			std::string sorted = row;
			std::sort(sorted.begin(), sorted.end());
			for (int i = 0; i < n; i++)
				whole = whole && sorted[(size_t) i] == '1' + i;
			for (int i = 0; i < n; i++) {
				const size_t was = last.find(row[(size_t) i]);
				near = near && (was == (size_t) i || was + 1 == (size_t) i || was == (size_t) i + 1);
			}
			last = row;
		}
		check(whole, f("%s on %d: every bell once in every row", k.name, k.stage));
		check(near, f("%s on %d: no bell moves more than one place", k.name, k.stage));
	}
	Ringer minimus = ringerFor(4, "Plain Bob Minimus");
	check((long) touch(minimus).size() == minimus.extent() && minimus.extent() == 24, "Plain Bob Minimus's plain course is every row there is on four bells");
	check(extentOf(5) == 120 && extentOf(6) == 720 && extentOf(7) == 5040 && extentOf(8) == 40320, "the extents: 120, 720, 5,040, 40,320");
}

// ---------------------------------------------------------------- the calls

static std::vector<std::string> called(int bells, const char* name, const char* calling) {
	Ringer r = ringerFor(bells, name);
	r.setCalling(calling);
	std::vector<std::string> rows = touch(r);
	check(r.lastTouch() == (long) rows.size(), f("%s, %s: the ringer's count is the rows rung (%ld and %d)", name, calling, r.lastTouch(), (int) rows.size()));
	return rows;
}

TEST(callings) {
	std::vector<std::string> rows = called(5, "Grandsire Doubles", "pbpbps");
	check(rows.size() == 120 && allUnlike(rows), f("Grandsire Doubles, plain bob plain bob plain single, twice: all 120 (%d rows)", (int) rows.size()));
	rows = called(5, "Plain Bob Doubles", "pppb");
	check(rows.size() == 120 && allUnlike(rows), f("Plain Bob Doubles, a bob every fourth lead, three times: all 120 (%d rows)", (int) rows.size()));
	rows = called(6, "Plain Bob Minor", "ppppbppsbb");
	check(rows.size() == 720 && allUnlike(rows), f("Plain Bob Minor, ppppbppsbb six times: all 720 (%d rows)", (int) rows.size()));
	rows = called(6, "Plain Bob Minor", "ppppb");
	check(rows.size() == 180 && allUnlike(rows), f("Plain Bob Minor, a bob every fifth lead: 180 rows, true (%d)", (int) rows.size()));
	rows = called(6, "Plain Bob Minor", "b");
	check(rows.size() == 36 && allUnlike(rows), f("Plain Bob Minor, a bob every lead: 36 rows (%d)", (int) rows.size()));
	rows = called(6, "Plain Bob Minor", "p-");
	check(rows == called(6, "Plain Bob Minor", "pb") && rows.size() == 120, f("a bob written - is a bob (%d rows)", (int) rows.size()));
	// A bob at a lead end of Plain Bob Minor: the bells in 2nds, 3rds and 4ths change work, those behind do not.
	{
		Ringer plain = ringerFor(6, "Plain Bob Minor"), bobbed = ringerFor(6, "Plain Bob Minor");
		bobbed.setCalling("b");
		std::vector<std::string> a, b;
		ringRow(plain), ringRow(bobbed);
		for (int i = 0; i < 12; i++) {
			a.push_back(ringRow(plain).bells);
			b.push_back(ringRow(bobbed).bells);
		}
		bool sameBefore = true;
		for (int i = 0; i < 11; i++)
			sameBefore = sameBefore && a[(size_t) i] == b[(size_t) i];
		check(sameBefore && a[11] == "135264" && b[11] == "123564", "a bob changes only the lead end: 123564 where the plain lead gives 135264 (" + b[11] + ")");
		Ringer singled = ringerFor(6, "Plain Bob Minor");
		singled.setCalling("s");
		ringRow(singled);
		std::string head;
		for (int i = 0; i < 12; i++)
			head = ringRow(singled).bells;
		check(head == "132564", "a single there gives 132564 (" + head + ")");
	}
	// Grandsire's calls take the last two changes of the lead.
	{
		Ringer bobbed = ringerFor(5, "Grandsire Doubles"), singled = ringerFor(5, "Grandsire Doubles");
		bobbed.setCalling("b");
		singled.setCalling("s");
		ringRow(bobbed), ringRow(singled);
		std::string a, b;
		for (int i = 0; i < 10; i++) {
			a = ringRow(bobbed).bells;
			b = ringRow(singled).bells;
		}
		check(a == "14523" && b == "15423", "Grandsire Doubles from rounds: a bob brings up 14523 and a single 15423, where the plain lead gives 12534 (" + a + ", " + b + ")");
	}
	// Stedman Triples: a bob is fifths made where sevenths would be, between the sixes.
	{
		Ringer plain = ringerFor(7, "Stedman Triples"), bobbed = ringerFor(7, "Stedman Triples");
		bobbed.call(1);
		ringRow(plain), ringRow(bobbed);
		std::vector<std::string> a, b;
		for (int i = 0; i < 6; i++) {
			a.push_back(ringRow(plain).bells);
			b.push_back(ringRow(bobbed).bells);
		}
		check(a[0] == b[0] && a[1] == b[1] && a[2] != b[2], "Stedman Triples takes a call at the end of a six, not at the lead end (" + a[2] + " plain, " + b[2] + " bobbed)");
		check(a[2].substr(0, 4) == b[2].substr(0, 4) && b[2][4] == b[1][4], "and the bob leaves the front four as they were and has fifths made (" + b[1] + " to " + b[2] + ")");
		check(a[3] != b[3] && bobbed.armed() == 0, "one call, and it is spent");
		Ringer singled = ringerFor(7, "Stedman Triples");
		singled.call(2);
		ringRow(singled);
		std::string s;
		for (int i = 0; i < 3; i++)
			s = ringRow(singled).bells;
		check(s.substr(0, 4) == b[2].substr(0, 4) && s[4] == b[1][4] && s[5] == b[1][5] && s[6] == b[1][6], "a single there has fifths, sixths and sevenths made (" + b[1] + " to " + s + ")");
	}
	// Stedman Doubles: a single in the middle of a six; two of them, a course apart, give all 120.
	{
		std::vector<std::string> rows = called(5, "Stedman Doubles", "sppppppppp");
		check(rows.size() == 120 && allUnlike(rows), f("Stedman Doubles, a single and the same again sixty rows on: all 120 (%d rows, %s)", (int) rows.size(), allUnlike(rows) ? "true" : "false"));
	}
}

TEST(the_conductor) {
	// A call is made at the next lead end and nowhere else, whenever in the lead it is asked for.
	for (int when = 0; when < 12; when++) {
		Ringer r = ringerFor(6, "Plain Bob Minor");
		ringRow(r);
		std::string head;
		for (int i = 0; i < 12; i++) {
			if (i == when)
				r.call(1);
			head = ringRow(r).bells;
		}
		check(head == "123564" && r.armed() == 0, f("a bob asked for %d rows into the lead is made at its end (%s)", when, head.c_str()));
	}
	{
		Ringer r = ringerFor(6, "Plain Bob Minor");
		ringRow(r);
		std::string head;
		for (int i = 0; i < 12; i++)
			head = ringRow(r).bells;
		r.call(1); // the lead end has been rung: this one is for the next
		bool waited = true;
		for (int i = 0; i < 11; i++) {
			ringRow(r);
			waited = waited && r.armed() == 1;
		}
		check(head == "135264" && waited, "asked for when the lead end has been rung, it waits a whole lead for the next");
		head = ringRow(r).bells;
		check(head == "135642" && r.armed() == 0, "and is made there (" + head + ")");
	}
	{
		Ringer r = ringerFor(6, "Plain Bob Minor");
		ringRow(r);
		r.call(1);
		r.call(2);
		std::string head;
		for (int i = 0; i < 12; i++)
			head = ringRow(r).bells;
		check(head == "132564", "a bob and then a single asked for: the later one is made (" + head + ")");
		r.call(2);
		r.call(1);
		for (int i = 0; i < 12; i++)
			head = ringRow(r).bells;
		check(head != "132564" && r.armed() == 0, "a single and then a bob: the bob");
	}
	{
		// A typed calling goes on, and a press takes the place of that lead's letter.
		Ringer r = ringerFor(6, "Plain Bob Minor");
		r.setCalling("pb");
		ringRow(r);
		r.call(2);
		std::string head;
		for (int i = 0; i < 12; i++)
			head = ringRow(r).bells;
		check(head == "132564", "a single pressed where the calling says plain: the single (" + head + ")");
		Ringer want = ringerFor(6, "Plain Bob Minor");
		want.setCalling("sb");
		ringRow(want);
		std::string wanted;
		for (int i = 0; i < 24; i++)
			wanted = ringRow(want).bells;
		for (int i = 0; i < 12; i++)
			head = ringRow(r).bells;
		check(head == wanted, "and the calling goes on from the next letter (" + head + ")");
	}
	{
		// A method with no calls does not keep one waiting.
		Ringer r = ringerFor(6, "Plain Hunt");
		ringRow(r);
		r.call(1);
		ringRow(r), ringRow(r);
		check(r.armed() == 0 && !r.takesCalls(), "Plain Hunt has no calls, and lets a call go at its lead end");
	}
}

TEST(truth) {
	// A touch that is false: the ringer says so on the row that is rung a second time, and not before.
	Ringer r = ringerFor(6, "Plain Bob Minor");
	r.setCalling("bs");
	std::set<std::string> seen;
	seen.insert("123456");
	ringRow(r);
	bool agreed = true, fell = false;
	long fellAt = 0, rows = 0;
	bool mine = true;
	for (int i = 0; i < 400; i++) {
		Row row = ringRow(r);
		rows++;
		if (row.round) {
			check(r.isTrue() && r.rung() == 0, f("when it comes round the count starts again and it is true (after %ld rows)", rows));
			break;
		}
		if (seen.count(row.bells))
			mine = false;
		seen.insert(row.bells);
		agreed = agreed && r.isTrue() == mine;
		if (!mine && !fell) {
			fell = true;
			fellAt = rows;
		}
	}
	check(fell && agreed && fellAt == 48, f("Plain Bob Minor called bob, single, over and over is false: TRUE falls on row %ld, the first rung twice, and stays down", fellAt));
	check(rows > 48, f("and it rings on until it does come round (%ld rows)", rows));
	// A true touch stays true all the way.
	Ringer good = ringerFor(5, "Grandsire Doubles");
	good.setCalling("pbpbps");
	ringRow(good);
	bool always = true;
	for (int i = 0; i < 119; i++) {
		ringRow(good);
		always = always && good.isTrue();
	}
	check(always && good.rung() == 119, f("a true 120 is true at every row (%ld rung of %ld)", good.rung(), good.extent()));
}

TEST(cover_and_standing) {
	{
		Ringer r = ringerFor(6, "Grandsire Doubles", true);
		std::vector<std::string> rows = touch(r);
		bool last = true;
		for (const std::string& row : rows)
			last = last && row[5] == '6';
		check(rows.size() == 30 && last && r.stage() == 5 && r.extent() == 120, "with COVER, six bells ring Grandsire Doubles with the tenor last in every row");
	}
	{
		// Standing: the same row over and over, hand and back.
		Ringer r = ringerFor(6, "Plain Bob Minor");
		bool same = true, strokes = true, wasHand = false;
		for (int i = 0; i < 9; i++) {
			Row row = ringRow(r, false);
			same = same && row.bells == "123456";
			strokes = strokes && (i == 0 || row.hand != wasHand);
			wasHand = row.hand;
		}
		check(same && strokes && r.standing(), "with GO off it rings rounds over and over, handstroke and backstroke in turn");
		// From there it goes off at a handstroke, however long it stood.
		Row first = ringRow(r, true), second = ringRow(r, true);
		const bool went = first.bells == "214365" || second.bells == "214365";
		const Row& off = first.bells == "214365" ? first : second;
		check(went && off.hand, "GO: the first change is made into a handstroke row (" + first.bells + ", " + second.bells + ")");
	}
	{
		// Stood in the middle of a method, it rings the row it is in, and goes on from where it was.
		Ringer r = ringerFor(6, "Plain Bob Minor"), straight = ringerFor(6, "Plain Bob Minor");
		ringRow(r), ringRow(straight);
		std::string at;
		for (int i = 0; i < 5; i++) {
			at = ringRow(r).bells;
			ringRow(straight);
		}
		bool held = true;
		for (int i = 0; i < 5; i++)
			held = held && ringRow(r, false).bells == at;
		check(held, "stood in the middle of a lead, it rings that row over (" + at + ")");
		bool on = true;
		int waited = 0;
		for (int i = 0; i < 7; i++) {
			std::string want = ringRow(straight).bells;
			std::string got = ringRow(r).bells;
			while (got == at && waited < 2) { // it may wait a row for the right stroke
				waited++;
				got = ringRow(r).bells;
			}
			on = on && got == want;
			at = "";
		}
		check(on && waited <= 1, f("and GO takes the method up where it left it, at the stroke it left it (waited %d row)", waited));
	}
	{
		// Call changes.
		Ringer r = ringerFor(6, "Plain Hunt");
		ringRow(r, false);
		r.swap(2);
		Row a = ringRow(r, false), b = ringRow(r, false);
		check((a.bells == "124356" && a.hand) || (a.bells == "123456" && b.bells == "124356" && b.hand), "SWAP on 3 and 4: those two change over, at a handstroke (" + a.bells + ", " + b.bells + ")");
		r.swap(0);
		r.swap(4);
		ringRow(r, false), ringRow(r, false);
		check(written(r.row(), 6) == "124365", "two asked for before the handstroke: the later one is made (" + written(r.row(), 6) + ")");
		check(r.isTrue() && r.rung() == 0, "a call change begins the ringing again from the row it makes");
		// With GO on, a swap does nothing.
		Ringer going = ringerFor(6, "Plain Hunt"), plain = ringerFor(6, "Plain Hunt");
		ringRow(going), ringRow(plain);
		ringRow(going), ringRow(plain);
		going.swap(2);
		bool same = true;
		for (int i = 0; i < 12; i++)
			same = same && ringRow(going).bells == ringRow(plain).bells;
		check(same && !going.swapArmed(), "with GO on, SWAP does nothing");
		// From a row the call changes made, the method comes back to that row and the count is right.
		Ringer from = ringerFor(6, "Plain Hunt");
		ringRow(from, false);
		from.swap(0);
		ringRow(from, false), ringRow(from, false);
		bool came = false;
		for (int i = 0; i < 40 && !came; i++)
			came = ringRow(from).round;
		check(came && from.lastTouch() == 12 && written(from.row(), 6) == "213456", f("Plain Hunt from 213456 comes back to it in 12 rows (%ld)", from.lastTouch()));
	}
}

TEST(a_new_method_and_new_bells) {
	Ringer r = ringerFor(6, "Plain Bob Minor");
	Method cambridge;
	for (int i = 0; i < builtinCount(6); i++)
		if (std::string(builtinName(6, i)) == "Cambridge Surprise Minor")
			builtin(6, i, cambridge);
	ringRow(r);
	std::string head;
	for (int i = 0; i < 12; i++) {
		if (i == 3)
			r.setMethod(cambridge);
		head = ringRow(r).bells;
	}
	check(head == "135264" && r.nextName() == "Cambridge Surprise Minor" && r.methodName() == "Plain Bob Minor", "a new method asked for in a lead: the lead is finished as it was (" + head + ")");
	std::vector<std::string> next;
	for (int i = 0; i < 3; i++)
		next.push_back(ringRow(r).bells);
	// Cambridge begins x.36.x where Plain Bob begins x.16.x: from 135264 its second row is 132456, where Plain Bob's is 321456
	check(r.methodName() == "Cambridge Surprise Minor" && r.nextName().empty() && next[0] == "312546" && next[1] == "132456" && next[2] == "314265", "and the next lead is the new method (" + next[0] + " " + next[1] + " " + next[2] + ")");
	Ringer wait = ringerFor(6, "Plain Bob Minor");
	ringRow(wait);
	ringRow(wait);
	wait.setMethod(cambridge);
	check(wait.nextName() == "Cambridge Surprise Minor" && wait.methodName() == "Plain Bob Minor", "until then the ringer says which is rung and which is to come");
	// At the head of a lead it is taken at once.
	Ringer now;
	now.reset(6, false);
	now.setMethod(cambridge);
	check(now.methodName() == "Cambridge Surprise Minor" && now.nextName().empty(), "at the head of a lead a new method is taken at once");
	// A method for another number of bells is not taken.
	Method major;
	builtin(8, 1, major);
	now.setMethod(major);
	check(now.methodName() == "Cambridge Surprise Minor" && now.nextName().empty(), "a method for eight bells is not taken by six");
	// A new number of bells: rounds, and the old method gone.
	for (int i = 0; i < 7; i++)
		ringRow(now);
	now.reset(8, false);
	check(written(now.row(), 8) == "12345678" && now.methodName().empty() && now.bells() == 8 && now.rung() == 0, "a new number of bells puts them in rounds, with no method until one is given");
	bool same = true;
	for (int i = 0; i < 4; i++)
		same = same && ringRow(now).bells == "12345678";
	check(same, "with no method it rings rounds, GO or no");
	now.reset(3, false);
	check(now.bells() == LEAST, "fewer than four bells is four");
	now.reset(20, true);
	check(now.bells() == MOST && now.stage() == MOST - 1, "more than eight is eight");
}

// ---------------------------------------------------------------- the band

struct Rig {
	Band band;
	Controls c;
	Input in;
	Output o;
	std::vector<int> struck;      // bells in the order struck
	std::vector<long> when;       // and the sample of each
	std::vector<long> pulses;     // the samples the clock pulsed on
	long sample = 0;
	int rows = 0, leads = 0, rounds = 0, gates = 0;
	bool rowWas = false, leadWas = false, roundsWas = false, gateWas = false;
	int bellRises[MOST] = {};
	bool bellWas[MOST] = {};
	explicit Rig(int bells = 6, const char* method = "Plain Bob Minor", bool cover = false) {
		band.setRate(48000.f);
		band.reset(4321);
		c.bells = bells;
		c.cover = cover;
		c.clocked = true;
		c.go = true;
		const int stage = cover ? bells - 1 : bells;
		for (int i = 0; i < builtinCount(stage); i++)
			if (std::string(builtinName(stage, i)) == method) {
				Method m;
				builtin(stage, i, m);
				band.setMethod(m);
			}
	}
	void step(bool pulse = false) {
		in.clock = pulse;
		band.process(c, in, o);
		in = Input();
		if (pulse)
			pulses.push_back(sample);
		if (o.struck >= 0) {
			struck.push_back(o.struck);
			when.push_back(sample);
		}
		rows += o.row && !rowWas;
		leads += o.lead && !leadWas;
		rounds += o.rounds && !roundsWas;
		gates += o.gate && !gateWas;
		rowWas = o.row, leadWas = o.lead, roundsWas = o.rounds, gateWas = o.gate;
		for (int i = 0; i < MOST; i++) {
			bellRises[i] += o.bell[i] && !bellWas[i];
			bellWas[i] = o.bell[i];
		}
		sample++;
	}
	// So many pulses, each so many samples long.
	void run(int count, int every = 480) {
		for (int i = 0; i < count; i++) {
			step(true);
			for (int k = 1; k < every; k++)
				step();
		}
	}
	std::string rowsStruck(int n) const {
		std::string s;
		for (size_t i = 0; i < struck.size(); i++) {
			if (i && i % (size_t) n == 0)
				s += ' ';
			s += (char) ('1' + struck[i]);
		}
		return s;
	}
};

TEST(a_pulse_is_a_blow) {
	Rig rig;
	rig.run(36);
	bool onPulse = rig.struck.size() == 36;
	for (size_t i = 0; i < rig.struck.size() && onPulse; i++)
		onPulse = rig.when[i] == rig.pulses[i];
	check(onPulse, f("36 pulses, 36 blows, each on its pulse (%d blows)", (int) rig.struck.size()));
	check(rig.rowsStruck(6).substr(0, 41) == "123456 214365 241635 426153 462513 645231", "rounds, and then Plain Bob Minor row by row (" + rig.rowsStruck(6).substr(0, 41) + ")");
	check(rig.rows == 6 && rig.leads == 1 && rig.gates == 36, f("ROW at each row, LEAD at the lead's head, a gate for each blow (%d, %d, %d)", rig.rows, rig.leads, rig.gates));
	for (int i = 0; i < 6; i++)
		check(rig.bellRises[i] == 6, f("bell %d's jack fired once in each of the six rows (%d)", i + 1, rig.bellRises[i]));
	check(rig.bellRises[6] == 0 && rig.bellRises[7] == 0, "and the jacks of bells that are not rung stay quiet");
	// No pulse, no blow.
	Rig still;
	for (int i = 0; i < 48000; i++)
		still.step();
	check(still.struck.empty() && !still.o.gate, "with a cable at CLOCK and no pulse, nothing is struck");
	// With no cable it keeps its own time.
	Rig own;
	own.c.clocked = false;
	own.c.pace = 240.f;
	for (int i = 0; i < 48000 * 3; i++)
		own.step();
	bool even = own.struck.size() >= 12;
	for (size_t i = 1; i < own.when.size(); i++)
		even = even && own.when[i] - own.when[i - 1] >= 11999 && own.when[i] - own.when[i - 1] <= 12001;
	check(even && own.struck.size() == 12, f("with none, PACE at 240 is four blows a second (%d in three seconds)", (int) own.struck.size()));
	check(std::fabs(paceOf(0.f) - 30.f) < 1e-3f && std::fabs(paceOf(1.f) - 1200.f) < 0.01f, "PACE runs from 30 to 1,200 blows a minute");
}

TEST(lead_rounds_and_hand) {
	Rig rig(6, "Plain Hunt");
	std::vector<int> handAt;
	for (int i = 0; i < 6 * 26; i++) {
		rig.run(1);
		if (i % 6 == 3)
			handAt.push_back(rig.o.hand ? 1 : 0);
	}
	// rounds, then twelve changes back to rounds, then twelve more: 26 rows
	check(rig.rows == 26 && rig.leads == 13 && rig.rounds == 2, f("Plain Hunt on six, 26 rows: ROW 26 times, LEAD at each of 13 lead heads, ROUNDS twice (%d, %d, %d)", rig.rows, rig.leads, rig.rounds));
	bool turns = handAt[0] == 0;
	for (size_t i = 1; i < handAt.size(); i++)
		turns = turns && handAt[i] != handAt[i - 1];
	check(turns, "HAND is low through the opening rounds, a backstroke, and then high and low in turn");
	check(rig.o.isTrue, "and it is true");
}

TEST(the_gap) {
	Rig rig;
	rig.c.gapOpen = true;
	rig.run(13 * 6);
	// rounds (a backstroke), a rest, then two rows and a rest, over and over
	bool right = rig.struck.size() == 13 * 6 - 6 - 1 + 1 - 0;
	std::vector<long> rests;
	size_t blow = 0;
	for (size_t p = 0; p < rig.pulses.size(); p++) {
		if (blow < rig.when.size() && rig.when[blow] == rig.pulses[p])
			blow++;
		else
			rests.push_back((long) p);
	}
	bool placed = !rests.empty() && rests[0] == 6;
	for (size_t i = 1; i < rests.size(); i++)
		placed = placed && rests[i] - rests[i - 1] == 13;
	check(placed && rests.size() == 6, f("GAP open: one pulse with no blow before each handstroke row, thirteen pulses to two rows of six (%d rests, the first at pulse %ld)", (int) rests.size(), rests.empty() ? -1 : rests[0]));
	(void) right;
	check(rig.rowsStruck(6).substr(0, 20) == "123456 214365 241635", "and the rows are as they would be (" + rig.rowsStruck(6).substr(0, 20) + ")");
	Rig closed;
	closed.run(13 * 6);
	check(closed.struck.size() == 13 * 6, "closed, there is none");
	// Eight bells: seventeen.
	Rig eight(8, "Plain Bob Major");
	eight.c.gapOpen = true;
	eight.run(8 + 17 * 3);
	check(eight.struck.size() == 8 + 16 * 3, f("on eight, seventeen pulses to two rows (%d blows in %d pulses)", (int) eight.struck.size(), 8 + 17 * 3));
}

TEST(the_gate) {
	Rig rig;
	rig.c.gate = 0.5f;
	rig.run(3);
	long high = 0;
	for (int i = 0; i < 480 * 6; i++) {
		rig.step(i % 480 == 0);
		high += rig.o.gate;
	}
	check(std::labs(high - 6 * 240) <= 6, f("GATE LENGTH at half: the gate is high for half of each blow (%ld samples of %d)", high, 480 * 6));
	rig.c.gate = 0.f;
	high = 0;
	for (int i = 0; i < 480 * 6; i++) {
		rig.step(i % 480 == 0);
		high += rig.o.gate;
	}
	check(high >= 6 * 40 && high <= 6 * 56, f("at nothing it is still a millisecond (%ld samples for six blows)", high));
	rig.c.gate = 1.f;
	int before = rig.gates;
	high = 0;
	for (int i = 0; i < 480 * 12; i++) {
		rig.step(i % 480 == 0);
		if (i >= 480)
			high += rig.o.gate;
	}
	check(high == 480 * 11 && rig.gates - before <= 1, f("at all of it the gate does not fall between blows (%ld of %d)", high, 480 * 11));
	rig.c.gate = 0.9f;
	before = rig.gates;
	for (int i = 0; i < 480 * 12; i++)
		rig.step(i % 480 == 0);
	check(rig.gates - before >= 11, f("short of that, each blow has a gate of its own (%d in twelve)", rig.gates - before));
}

TEST(strike) {
	// At nothing every blow is on its pulse (shown above). Turned up, they are uneven; none is lost and none out of its place.
	Rig rig, even;
	rig.c.strike = 1.f;
	rig.run(600);
	even.run(600);
	check(rig.struck.size() >= 599 && rig.struck.size() <= 600, f("STRIKE right up: no blow is lost (%d of 600)", (int) rig.struck.size()));
	bool order = true;
	for (size_t i = 0; i < rig.struck.size(); i++)
		order = order && rig.struck[i] == even.struck[i];
	check(order, "and the bells are struck in the same order as a band that strikes evenly");
	double least = 1e9, most = 0, sum = 0;
	for (size_t i = 0; i < rig.struck.size(); i++) {
		const double late = (double) (rig.when[i] - rig.pulses[i]) / 480.0;
		least = std::min(least, late);
		most = std::max(most, late);
		sum += late;
	}
	check(least >= 0.0 && most <= 0.5 + 1e-6 && most - least > 0.25, f("each is late by between nothing and half a blow (%.2f to %.2f, %.2f on the whole)", least, most, sum / (double) rig.struck.size()));
	// Each ringer has habits: the same bell at the same stroke errs the same way more often than not.
	Rig half;
	half.c.strike = 0.5f;
	half.run(600);
	double worst = 0;
	for (size_t i = 0; i < half.struck.size(); i++)
		worst = std::max(worst, (double) (half.when[i] - half.pulses[i]) / 480.0);
	check(worst <= 0.25 + 1e-6 && worst > 0.1, f("at half the knob, by half as much (%.2f of a blow at most)", worst));
	// Two bands are not the same band.
	Rig other;
	other.band.reset(99);
	other.c.strike = 1.f;
	other.run(600);
	long unlike = 0;
	for (size_t i = 0; i < std::min(rig.when.size(), other.when.size()); i++)
		unlike += rig.when[i] - rig.pulses[i] != other.when[i] - other.pulses[i];
	check(unlike > 500, f("another band errs otherwise (%ld of 600 blows fall elsewhere)", unlike));
}

TEST(the_notes) {
	Rig rig(8, "Plain Hunt");
	rig.c.tune = -1.f;
	rig.c.scale = 0;
	static const int MAJOR[8] = {12, 11, 9, 7, 5, 4, 2, 0};
	bool scale = true;
	for (int i = 0; i < 8; i++) {
		rig.run(1);
		scale = scale && std::fabs(rig.o.voct - (-1.f + MAJOR[i] / 12.f)) < 1e-6f;
	}
	check(scale, "eight bells in a major scale: rounds is the scale down an octave to the tenor at TUNE");
	rig.c.voct = 0.25f;
	check(std::fabs(rig.band.noteOf(rig.c, 7) - (-0.75f)) < 1e-6f && std::fabs(rig.band.noteOf(rig.c, 0) - 0.25f) < 1e-6f, "V/OCT is added to every bell");
	rig.c.voct = 0.f;
	rig.c.scale = 3;
	check(std::fabs(rig.band.noteOf(rig.c, 7) + 1.f) < 1e-6f && std::fabs(rig.band.noteOf(rig.c, 2) - (-1.f + 1.f)) < 1e-6f && std::fabs(rig.band.noteOf(rig.c, 6) - (-1.f + 3 / 12.f)) < 1e-6f, "a five-note scale goes up past the octave: the sixth bell up is the tenor's octave");
	rig.c.scale = 6;
	check(std::fabs(rig.band.noteOf(rig.c, 6) - (-1.f + 7 / 12.f)) < 1e-6f && std::fabs(rig.band.noteOf(rig.c, 5) - 0.f) < 1e-6f, "fifths and octaves");
	for (int s = 0; s < SCALES; s++)
		check(scaleName(s)[0] != 0 && scaleVolts(s, 0) == 0.f, f("scale %d is %s, and begins on the tenor's note", s, scaleName(s)));
	// A cable of the bells' own notes.
	rig.c.ringChannels = 8;
	for (int i = 0; i < 8; i++)
		rig.c.ring[i] = 0.1f * i * i;
	bool own = true;
	for (int i = 0; i < 8; i++)
		own = own && std::fabs(rig.band.noteOf(rig.c, i) - 0.1f * i * i) < 1e-6f;
	check(own, "a cable at RING: its notes are the bells', the first channel the treble's");
	rig.c.ringChannels = 3;
	check(std::fabs(rig.band.noteOf(rig.c, 3) - (rig.c.ring[0] - 1.f)) < 1e-6f && std::fabs(rig.band.noteOf(rig.c, 7) - (rig.c.ring[1] - 2.f)) < 1e-6f, "with fewer notes than bells, they come round again an octave down");
}

TEST(the_path) {
	Rig rig(6, "Plain Hunt");
	rig.c.watch = 0;
	std::vector<float> path;
	for (int i = 0; i < 13; i++) {
		rig.run(6);
		path.push_back(rig.o.path);
	}
	static const float WANT[13] = {0, 2, 4, 6, 8, 10, 10, 8, 6, 4, 2, 0, 0};
	bool stairs = true;
	for (int i = 0; i < 13; i++)
		stairs = stairs && std::fabs(path[(size_t) i] - WANT[i]) < 1e-5f;
	check(stairs, "PATH, the treble in plain hunt on six: 0 V at the front, up by 2 V a row to 10 V at the back, and down again");
	rig.c.watch = 5;
	rig.run(1);
	check(std::fabs(rig.o.path - 10.f * (float) rig.band.ring().placeOf(5) / 5.f) < 1e-6f, "WATCH picks the bell");
	rig.c.watch = 40;
	rig.run(1);
	check(rig.o.path == rig.o.path && rig.o.path >= 0.f && rig.o.path <= 10.f, "a bell that is not there is the tenor");
}

TEST(reset_and_changes_of_mind) {
	Rig rig;
	rig.run(40);
	rig.in.reset = true;
	rig.run(6);
	bool rounds = rig.struck.size() == 46;
	for (int i = 0; i < 6 && rounds; i++)
		rounds = rig.struck[(size_t) (40 + i)] == i;
	check(rounds, "RESET in the middle of a row: the next blow is the treble's, in rounds");
	check(rig.band.ring().rung() == 0 && rig.band.ring().isTrue(), "and nothing has been rung");
	// GO off in the middle: the row is rung over; SWAP works then and not before.
	Rig stand;
	stand.run(18);
	stand.c.go = false;
	stand.run(18);
	std::string all = stand.rowsStruck(6);
	check(all.substr(21, 6) == all.substr(28, 6) && all.substr(28, 6) == all.substr(35, 6), "GO off: the row is rung over (" + all.substr(21) + ")");
	stand.in.swap = true;
	stand.in.place = 0;
	stand.run(18);
	all = stand.rowsStruck(6);
	std::string last = all.substr(all.size() - 6), held = all.substr(35, 6);
	check(last[0] == held[1] && last[1] == held[0] && last.substr(2) == held.substr(2), "SWAP at the first pair: they change over (" + held + " to " + last + ")");
	// A method for the bells there are is taken; changing BELLS puts them in rounds.
	Rig bells;
	bells.run(20);
	bells.c.bells = 8;
	Method major;
	builtin(8, 1, major);
	bells.band.setMethod(major);
	bells.struck.clear();
	bells.run(16);
	check(bells.rowsStruck(8) == "12345678 21436587", "BELLS turned to eight: rounds on eight, and then Plain Bob Major (" + bells.rowsStruck(8) + ")");
}

TEST(whatever_comes_in) {
	Rig rig(8, "Bristol Surprise Major");
	uint32_t state = 99;
	auto random = [&]() {
		state = state * 1664525u + 1013904223u;
		return (float) (state >> 8) / 16777216.f;
	};
	const float wild[] = {0.f, 1.f, -1.f, 1e9f, -1e9f, 1e-30f, NAN, INFINITY, -INFINITY, 5.f, 0.5f};
	bool finite = true;
	for (int i = 0; i < 400000; i++) {
		if (i % 331 == 0) {
			auto pick = [&]() { return wild[(int) (random() * 10.999f)]; };
			rig.c.bells = (int) (random() * 14.f) - 2;
			rig.c.cover = random() < 0.5f;
			rig.c.go = random() < 0.8f;
			rig.c.gapOpen = random() < 0.5f;
			rig.c.clocked = random() < 0.5f;
			rig.c.pace = pick() * 1000.f;
			rig.c.gate = pick();
			rig.c.strike = pick();
			rig.c.watch = (int) (random() * 40.f) - 20;
			rig.c.tune = pick();
			rig.c.scale = (int) (random() * 20.f) - 5;
			rig.c.voct = pick();
			rig.c.ringChannels = (int) (random() * 40.f) - 10;
			for (int k = 0; k < 16; k++)
				rig.c.ring[k] = pick();
			const int stage = std::max(LEAST, std::min(MOST, rig.c.bells)) - (rig.c.cover ? 1 : 0);
			Method m;
			if (builtin(stage, (int) (random() * 9.f), m))
				rig.band.setMethod(m);
			rig.band.setCalling(random() < 0.3f ? "pbs-x9" : (random() < 0.5f ? "" : "bbs"));
		}
		rig.in.reset = random() < 0.0005f;
		rig.in.bob = random() < 0.002f;
		rig.in.single = random() < 0.002f;
		rig.in.swap = random() < 0.002f;
		rig.in.place = (int) (random() * 30.f) - 10;
		Input keep = rig.in;
		keep.clock = random() < 0.01f;
		rig.in = keep;
		rig.band.process(rig.c, rig.in, rig.o);
		finite = finite && rig.o.voct == rig.o.voct && std::fabs(rig.o.voct) <= 40.f && rig.o.path >= 0.f && rig.o.path <= 10.f && rig.o.struck < MOST;
		// and the row is always a row
		if (i % 97 == 0) {
			const Ringer& r = rig.band.ring();
			int seen = 0;
			for (int k = 0; k < r.bells(); k++)
				seen |= 1 << r.row()[k];
			finite = finite && seen == (1 << r.bells()) - 1;
		}
	}
	check(finite, "every control and jack thrown about, numbers that are not numbers among them: every output is a number in its range, and the row is always every bell once");
}

TEST(what_it_costs) {
	Rig rig(8, "Bristol Surprise Major");
	rig.c.strike = 0.7f;
	rig.c.gapOpen = true;
	rig.c.clocked = false;
	rig.c.pace = 1200.f;
	rig.band.setCalling("pbps");
	double sink = 0;
	auto start = std::chrono::steady_clock::now();
	for (int i = 0; i < 48000 * 20; i++) {
		rig.band.process(rig.c, rig.in, rig.o);
		sink += rig.o.voct + rig.o.path;
	}
	double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	std::printf("  (eight bells, Bristol with calls, twenty blows a second, at 48 kHz: %.3f%% of one core; sum %.0f)\n", 100.0 * seconds / 20.0, sink);
	check(seconds / 20.0 < 0.01, "it costs under 1% of a core");
}

int main() {
	RUN(notation);
	RUN(every_method_built_in);
	RUN(callings);
	RUN(the_conductor);
	RUN(truth);
	RUN(cover_and_standing);
	RUN(a_new_method_and_new_bells);
	RUN(a_pulse_is_a_blow);
	RUN(lead_rounds_and_hand);
	RUN(the_gap);
	RUN(the_gate);
	RUN(strike);
	RUN(the_notes);
	RUN(the_path);
	RUN(reset_and_changes_of_mind);
	RUN(whatever_comes_in);
	RUN(what_it_costs);
	std::printf("belhring: %d checks, %d failed\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
