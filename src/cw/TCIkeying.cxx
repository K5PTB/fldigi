// ----------------------------------------------------------------------------
// TCIkeying.cxx  --  CW text for a TCI server's keyer (CW_MACROS)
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

#include <string>

#include "TCIkeying.h"

namespace {

// Same order as the first nine rows of cw_table in morse.cxx.
const char *const prosign_names[9] = {
	"BT", "AA", "AS", "AR", "SK", "KN", "INT", "HM", "VE"
};

// cw_table's own characters, which fldigi uses when CW_prosigns is not
// exactly nine characters long (cMorse::init).
const char default_prosigns[] = "=~<>%+&{}";

bool is_space(char c)
{
	return c == ' ' || c == '\n' || c == '\r' || c == '\t';
}

// Bytes in the UTF-8 character that starts at s[i]; a byte that does not
// start a valid sequence counts as one character.
size_t char_len(const std::string &s, size_t i)
{
	unsigned char c = s[i];
	size_t n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
	size_t k = 1;
	while (k < n && i + k < s.size() &&
	       (static_cast<unsigned char>(s[i + k]) & 0xC0) == 0x80)
		k++;
	return k;
}

} // namespace

std::string tci_cw_encode(const std::string &text, const std::string &prosigns)
{
	const std::string ps = prosigns.size() == 9 ? prosigns : default_prosigns;
	std::string out;
	for (size_t i = 0; i < text.size(); ) {
		size_t n = char_len(text, i);
		if (n > 1) {
			out.append(text, i, n);
			i += n;
			continue;
		}
		char c = text[i++];
		size_t p = c == ' ' ? std::string::npos : ps.find(c);
		if (p != std::string::npos) {
			out += '|';
			out += prosign_names[p];
			out += '|';
			continue;
		}
		switch (c) {
		case ':':  out += '^'; break;
		case ',':  out += '~'; break;
		case ';':  out += '*'; break;
		case '\n':
		case '\r':
		case '\t': out += ' '; break;
		default:   out += c;
		}
	}
	return out;
}

tci_cw_split_result tci_cw_split(const std::string &pending, bool flush)
{
	tci_cw_split_result r;
	size_t start = 0;
	while (start < pending.size() && is_space(pending[start]))
		start++;

	if (flush) {
		size_t end = pending.size();
		while (end > start && is_space(pending[end - 1]))
			end--;
		r.send = pending.substr(start, end - start);
		return r;
	}

	// The cut goes between the last two neighbouring characters that are not
	// spaces, so the send ends on one and the kept text starts on the other.
	size_t cut = std::string::npos;
	bool prev_letter = false;
	for (size_t i = start; i < pending.size(); ) {
		bool letter = !is_space(pending[i]);
		if (letter && prev_letter)
			cut = i;
		prev_letter = letter;
		i += char_len(pending, i);
	}
	if (cut == std::string::npos) {
		r.keep = pending.substr(start);
		return r;
	}
	r.send = pending.substr(start, cut - start);
	r.keep = pending.substr(cut);
	return r;
}
