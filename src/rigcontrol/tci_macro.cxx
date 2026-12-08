// ----------------------------------------------------------------------------
// tci_macro.cxx  --  checks the command in a <RIGTCI:...> macro tag
//
// Copyright (C) 2026
//		Jeff Skerker, KM6LFY
//
// This file is part of fldigi.
//
// Fldigi is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// Fldigi is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with fldigi.  If not, see <http://www.gnu.org/licenses/>.
// ----------------------------------------------------------------------------

// A <RIGTCI:...> tag carries exactly one TCI 2.1 set command, written as the
// specification writes it and ending in ';'. Only the commands in the table
// below are accepted. Their values are checked against the ranges the
// specification gives, because a TCI server sends no error back ("If the
// command is invalid, it is ignored."): this check is the only way the
// operator learns that a macro was wrong.

#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "tci_macro.h"

namespace {

enum value_kind {
	V_INDEX,     // receiver / transceiver number: whole number, 0 or more
	V_NUMBER,    // number, may have a decimal part; range checked
	V_INTEGER,   // whole number; range checked
	V_EDGE,      // whole number, no range (filter edge in Hz, may be negative)
	V_BOOL,      // true / false
	V_WORD       // one of a list of words, any case
};

struct value_rule {
	value_kind         kind;
	double             lo, hi;   // range for V_NUMBER / V_INTEGER
	const char        *what;     // name of the value, for messages
	const char *const *words;    // V_WORD: upper-case words, 0-terminated
};

// AGC_MODE arg2: "List of supported modes: normal; fast; off." -- "the case of
// a set value does not matter. An unknown mode is ignored."
const char *const agc_modes[] = { "NORMAL", "FAST", "OFF", 0 };

struct allowed_cmd {
	const char *name;        // upper case
	size_t      read_args;   // values in the read form (refused)
	size_t      set_args;    // values in the set form
	value_rule  rule[3];
};

// TCI Protocol 2.1, section 4.2 "Bidirectional Control Commands".
const allowed_cmd allowed[] = {
	// VOLUME:arg1;  arg1 = volume, dB, -60..0 (-60 = no sound). Read: VOLUME;
	{ "VOLUME", 0, 1, {
		{ V_NUMBER, -60, 0, "volume", 0 } } },
	// MON_VOLUME:arg1;  arg1 = monitor volume, dB, -60..0 (-60 = no sound).
	// Read: MON_VOLUME;
	{ "MON_VOLUME", 0, 1, {
		{ V_NUMBER, -60, 0, "monitor volume", 0 } } },
	// MON_ENABLE:arg1;  arg1 = true / false. Read: MON_ENABLE;
	{ "MON_ENABLE", 0, 1, {
		{ V_BOOL, 0, 0, "monitor state", 0 } } },
	// AGC_MODE:arg1,arg2;  arg1 = receiver, arg2 = normal / fast / off.
	// Read: AGC_MODE:arg1;
	{ "AGC_MODE", 1, 2, {
		{ V_INDEX, 0, 0, "receiver", 0 },
		{ V_WORD, 0, 0, "AGC mode", agc_modes } } },
	// AGC_GAIN:arg1,arg2;  arg1 = receiver, arg2 = gain, dB, -20..120.
	// Read: AGC_GAIN:arg1;
	{ "AGC_GAIN", 1, 2, {
		{ V_INDEX, 0, 0, "receiver", 0 },
		{ V_NUMBER, -20, 120, "AGC gain", 0 } } },
	// DRIVE:arg1,arg2;  arg1 = transceiver, arg2 = output power 0..100.
	// Read: DRIVE:arg1;
	{ "DRIVE", 1, 2, {
		{ V_INDEX, 0, 0, "transceiver", 0 },
		{ V_INTEGER, 0, 100, "drive", 0 } } },
	// RX_FILTER_BAND:arg1,arg2,arg3;  arg1 = receiver, arg2 = lower edge, Hz,
	// arg3 = upper edge, Hz (no range given; example 1,-2900,-70).
	// Read: RX_FILTER_BAND:arg1;
	{ "RX_FILTER_BAND", 1, 3, {
		{ V_INDEX, 0, 0, "receiver", 0 },
		{ V_EDGE, 0, 0, "lower filter edge", 0 },
		{ V_EDGE, 0, 0, "upper filter edge", 0 } } },
};

std::string upper(std::string s)
{
	for (size_t i = 0; i < s.size(); i++)
		s[i] = (char)toupper((unsigned char)s[i]);
	return s;
}

// optional '-', then one or more digits
bool whole_number(const std::string &s, long &out)
{
	size_t i = (!s.empty() && s[0] == '-') ? 1 : 0;
	if (i == s.size()) return false;
	for (size_t j = i; j < s.size(); j++)
		if (!isdigit((unsigned char)s[j])) return false;
	errno = 0;
	out = strtol(s.c_str(), 0, 10);
	return errno == 0;
}

// optional '-', digits, optional '.' followed by digits
bool decimal_number(const std::string &s, double &out)
{
	size_t i = (!s.empty() && s[0] == '-') ? 1 : 0;
	size_t digits = 0;
	while (i < s.size() && isdigit((unsigned char)s[i])) { i++; digits++; }
	if (digits == 0) return false;
	if (i < s.size() && s[i] == '.') {
		i++;
		size_t frac = 0;
		while (i < s.size() && isdigit((unsigned char)s[i])) { i++; frac++; }
		if (frac == 0) return false;
	}
	if (i != s.size()) return false;
	errno = 0;
	out = strtod(s.c_str(), 0);
	return errno == 0;
}

std::string range_text(const value_rule &r)
{
	char buf[64];
	snprintf(buf, sizeof(buf), "%g..%g", r.lo, r.hi);
	return buf;
}

// "normal, fast or off"
std::string word_list(const char *const *w)
{
	std::string out;
	for (size_t i = 0; w[i]; i++) {
		if (i) out += w[i + 1] ? ", " : " or ";
		for (const char *c = w[i]; *c; c++)
			out += (char)tolower((unsigned char)*c);
	}
	return out;
}

std::string check_value(const std::string &name, const value_rule &r,
                        const std::string &v)
{
	long n = 0;
	double d = 0;
	switch (r.kind) {
	case V_INDEX:
		if (!whole_number(v, n) || n < 0)
			return name + ": " + r.what + " must be a whole number, 0 or more";
		break;
	case V_EDGE:
		if (!whole_number(v, n))
			return name + ": " + r.what + " must be a whole number (Hz)";
		break;
	case V_INTEGER:
		if (!whole_number(v, n))
			return name + ": " + r.what + " must be a whole number";
		if (n < r.lo || n > r.hi)
			return name + ": " + r.what + " " + v + " is outside " + range_text(r);
		break;
	case V_NUMBER:
		if (!decimal_number(v, d))
			return name + ": " + r.what + " must be a number";
		if (d < r.lo || d > r.hi)
			return name + ": " + r.what + " " + v + " is outside " + range_text(r);
		break;
	case V_BOOL: {
		const std::string u = upper(v);
		if (u != "TRUE" && u != "FALSE")
			return name + ": " + r.what + " must be true or false";
		break;
	}
	case V_WORD: {
		const std::string u = upper(v);
		for (size_t i = 0; r.words[i]; i++)
			if (u == r.words[i]) return "";
		return name + ": " + r.what + " must be " + word_list(r.words);
	}
	}
	return "";
}

} // namespace

std::string tci_macro_check(const std::string &cmd)
{
	if (cmd.empty())
		return "empty command";
	for (size_t i = 0; i < cmd.size(); i++)
		if (isspace((unsigned char)cmd[i]))
			return "spaces are not allowed";
	if (cmd[cmd.size() - 1] != ';')
		return "missing final ;";
	if (cmd.find(';') != cmd.size() - 1)
		return "one command per tag";

	const std::string body = cmd.substr(0, cmd.size() - 1);
	const size_t colon = body.find(':');
	const std::string name =
		upper(colon == std::string::npos ? body : body.substr(0, colon));
	if (name.empty())
		return "missing command name";

	const allowed_cmd *a = 0;
	for (size_t i = 0; i < sizeof(allowed) / sizeof(allowed[0]); i++)
		if (name == allowed[i].name) { a = &allowed[i]; break; }
	if (!a)
		return name + " is not allowed";

	// Values, split on ','. An empty field stays an empty value.
	std::vector<std::string> args;
	if (colon != std::string::npos) {
		const std::string list = body.substr(colon + 1);
		size_t p = 0;
		for (;;) {
			const size_t q = list.find(',', p);
			args.push_back(list.substr(p, q == std::string::npos ? q : q - p));
			if (q == std::string::npos) break;
			p = q + 1;
		}
	}

	for (size_t i = 0; i < args.size(); i++)
		if (args[i].empty()) return name + ": empty value";
	if (args.size() == a->read_args)
		return cmd + " is a read, not a set";
	if (args.size() != a->set_args) {
		char buf[16];
		snprintf(buf, sizeof(buf), "%u", (unsigned)a->set_args);
		return name + " needs " + buf + (a->set_args == 1 ? " value" : " values");
	}
	for (size_t i = 0; i < args.size(); i++) {
		const std::string why = check_value(name, a->rule[i], args[i]);
		if (!why.empty()) return why;
	}
	return "";
}
