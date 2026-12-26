// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Jonathan Davies (Raskeld Modular)
//
// Stefn's reading: typed text to the sounds of English, divided into
// syllables, words and phrases. No Rack code, and nothing here is called
// from the audio thread: a Script is made whole and handed over.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace stefn {

// The sounds, by their usual two-letter codes. Vowels first.
enum Sound {
	IY, IH, EH, AE, AA, AO, AH, UH, UW, ER, AX, // vowels
	EY, AY, OY, AW, OW,                         // vowels that move
	P, B, T, D, K, G, CH, JH,                   // stops and affricates
	F, V, TH, DH, S, Z, SH, ZH, HH,             // fricatives
	M, N, NG, L, R, W, Y,                       // nasals, liquids, glides
	SOUNDS
};
inline bool isVowel(int s) { return s >= IY && s <= OW; }
const char* soundName(int s);               // "IY"; "?" if there is none
int soundNamed(const std::string& code);    // any case; -1 if there is none

struct Syllable {
	std::vector<uint8_t> sounds;
	int nucleus = -1;   // which of `sounds` is its vowel; -1 if it has none
	int word = 0;       // which word of the phrase it is in
	int rest = 0;       // 0 a syllable; 1 a short rest; 2 a long one
	bool starts = false, ends = false; // the first and the last syllable of its word
};

struct Phrase {
	std::vector<Syllable> syllables;
	int words = 0;
	bool question = false; // it ends with a question mark
	bool stop = false;     // it ends with a full stop or an exclamation mark
};

const int MAX_PHRASES = 16;
struct Script {
	std::vector<Phrase> phrases; // one for each line that says anything, up to MAX_PHRASES
};

// A word (letters of any case, with or without apostrophes) to its sounds:
// by the list of exceptions if it is there, otherwise by the rules.
std::vector<uint8_t> readWord(const std::string& word);
bool isException(const std::string& word);
int exceptionCount();
const char* exceptionWord(int i);   // the i-th exception, and the sounds listed for it
const char* exceptionSounds(int i);
int ruleCount();
// One word's sounds into syllables. `breaks` (places in `sounds` where a
// syllable must begin) divides it there and nowhere else; with none it is
// divided as English would.
std::vector<Syllable> divide(const std::vector<uint8_t>& sounds, const std::vector<int>& breaks = std::vector<int>());
Phrase readLine(const std::string& line);
Script readText(const std::string& text);
std::string written(const std::vector<uint8_t>& sounds); // "R AE S"
std::string written(const Phrase& phrase);               // syllables parted by a dot, words by a wider gap

} // namespace stefn
