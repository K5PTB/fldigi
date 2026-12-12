// ----------------------------------------------------------------------------
// tci_macro.h  --  checks the command in a <RIGTCI:...> macro tag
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

#ifndef TCI_MACRO_H
#define TCI_MACRO_H

#include <string>

// Checks one command, as written between "<RIGTCI:" and ">", against
// TCI Protocol 2.1 (github.com/ExpertSDR3/TCI, "TCI Protocol 2.1.pdf").
// Returns an empty string when the command may be sent, otherwise the
// reason it is refused, worded for the operator.
// trx_count: the number of receivers the server reports (TRX_COUNT); a
// receiver or transceiver number at or above it is refused. 0 or less = not
// known, so that check is skipped.
std::string tci_macro_check(const std::string &cmd, int trx_count = 0);

// Only the form of a tag: not empty, one command, ending in ';'. Used
// instead of tci_macro_check() when fldigi is started with
// RIGTCI_SEND_AS_WRITTEN=1, to probe what a TCI server does with commands
// the full check refuses.
std::string tci_macro_frame_check(const std::string &cmd);

#endif
