// ----------------------------------------------------------------------------
// TCIkeying.h  --  CW text for a TCI server's keyer (CW_MACROS)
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

#ifndef TCIKEYING_H
#define TCIKEYING_H

#include <string>

// fldigi's transmit text as TCI 2.1 writes CW text ("TCI Protocol 2.1.pdf",
// section 3.2.1 "CW macro"): prosign characters become |BT| |AA| |AS| |AR|
// |SK| |KN| |INT| |HM| |VE|, ':' ',' ';' become '^' '~' '*', line breaks and
// tabs become spaces, everything else is sent as typed.
// prosigns: progdefaults.CW_prosigns (BT AA AS AR SK KN INT HM VE; ' ' = none).
std::string tci_cw_encode(const std::string &text, const std::string &prosigns);

struct tci_cw_split_result {
	std::string send;	// ready to send now; never starts or ends with a space
	std::string keep;	// held back; starts with a letter when not empty
};

// Splits text waiting to be sent. A TCI server may drop the spaces at the edges
// of a command's argument (AetherSDR does), so a word gap only survives inside
// one send: the last letter is always held back until the text after it is
// known. flush (the over ends, or the radio would run out of text) sends the
// rest; spaces at the start or end of it separate nothing and are dropped.
tci_cw_split_result tci_cw_split(const std::string &pending, bool flush);

// The keyer itself is in cw.cxx.
// true when the CW modem's text goes to the TCI server's keyer.
bool tci_cw_keyer_active();
// At every key-down: records whether this over is keyed by the TCI keyer,
// which sends no TRX and no transmit audio. tx = the over is a transmission
// (not Tune). tci_cw_keyer_over() then answers until the next key-down.
void tci_cw_keyer_keydown(bool tx);
bool tci_cw_keyer_over();
// Transmit audio was dropped in such an over: one visible line per over.
void tci_cw_keyer_audio_dropped();
// At the end of every transmission (trx.cxx): a TCI-keyed over that ended any
// other way than by its own end (abort, a modem change) stops the radio's
// keyer and clears the keyer's text.
void tci_cw_keyer_tx_end();
// A cw_macros_speed report from the server (tci_io.cxx, receiver thread):
// fldigi's CW WPM follows it while "TCI" is the CW keyer.
void tci_cw_keyer_speed_report(int wpm);

#endif
