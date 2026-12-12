// ----------------------------------------------------------------------------
// tci_macro_check_test.cpp  --  test of tci_macro_check() (<RIGTCI:...> tags)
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

// Build and run: scripts/tests/rigtci/run.sh (not part of "make check").
// Every case names its source: "thomas" = K5PTB/fldigi#16 comments, "spec" =
// TCI Protocol 2.1 examples, "esdr3" / "aether" = mode names those servers
// list, "constructed" = made up to exercise one rule.
#include <cstdio>
#include <string>
#include "tci_macro.h"

struct tcase { const char *src; const char *in; const char *want; };  // want "" = accepted

static const tcase cases[] = {
	// SOURCED: Thomas DF8JK, K5PTB/fldigi#16 comment 7511704048 (2026-12-08), quotes removed (Q3)
	{"thomas", "VOLUME:-50;", ""},
	{"thomas", "MON_VOLUME:-60;", ""},
	{"thomas", "MON_ENABLE:true;", ""},
	{"thomas", "AGC_GAIN:0,75;", ""},
	{"thomas", "AGC_MODE:0,normal;", ""},
	{"thomas", "DRIVE:0,20;", ""},
	// SOURCED: TCI Protocol 2.1.pdf (ExpertSDR3/TCI, sha256 e6083398...c074), "Example" rows
	{"spec", "VOLUME:-12;", ""},
	{"spec", "VOLUME;", "VOLUME; is a read, not a set"},
	{"spec", "MON_ENABLE;", "MON_ENABLE; is a read, not a set"},
	{"spec", "MON_VOLUME:-12;", ""},
	{"spec", "MON_VOLUME;", "MON_VOLUME; is a read, not a set"},
	{"spec", "AGC_MODE:0,normal;", ""},
	{"spec", "AGC_MODE:1;", "AGC_MODE:1; is a read, not a set"},
	{"spec", "AGC_GAIN:0,87;", ""},
	{"spec", "AGC_GAIN:1;", "AGC_GAIN:1; is a read, not a set"},
	{"spec", "DRIVE:0,30;", ""},
	{"spec", "DRIVE:0,75;", ""},
	{"spec", "DRIVE:1;", "DRIVE:1; is a read, not a set"},
	{"spec", "RX_FILTER_BAND:0,30,2700;", ""},
	{"spec", "RX_FILTER_BAND:1,-2900,-70;", ""},
	{"spec", "RX_FILTER_BAND:0;", "RX_FILTER_BAND:0; is a read, not a set"},
	// SOURCED: spec CW_MACROS example (spec text line 2156); spaces are allowed in CW text
	{"spec", "CW_MACROS:0,TU RA6LH 599;", ""},
	// CONSTRUCTED: exercise the form and range logic only (no claim these occur in the field)
	{"constructed", "", "empty command"},
	{"constructed", "VOLUME:-50", "missing final ;"},
	{"constructed", "VOLUME:-50;DRIVE:0,20;", "one command per tag"},
	{"constructed", "VOLUME:-50;;", "one command per tag"},
	{"constructed", "VOLUME: -50;", "spaces are not allowed"},
	{"constructed", ";", "missing command name"},
	{"constructed", ":-50;", "missing command name"},
	{"constructed", "volume:-50;", ""},
	{"constructed", "VOLUME:-60;", ""},
	{"constructed", "VOLUME:0;", ""},
	{"constructed", "VOLUME:-12.5;", "VOLUME: volume must be a whole number"},
	{"constructed", "VOLUME:-12,5;", "VOLUME needs 1 value"},
	{"constructed", "MON_VOLUME:-12.5;", "MON_VOLUME: monitor volume must be a whole number"},
	{"constructed", "AGC_GAIN:0,87.5;", "AGC_GAIN: AGC gain must be a whole number"},
	{"constructed", "VOLUME:-80;", "VOLUME: volume -80 is outside -60..0"},
	{"constructed", "VOLUME:5;", "VOLUME: volume 5 is outside -60..0"},
	{"constructed", "VOLUME:-.5;", "VOLUME: volume must be a whole number"},
	{"constructed", "VOLUME:abc;", "VOLUME: volume must be a whole number"},
	{"constructed", "VOLUME:;", "VOLUME: empty value"},
	{"constructed", "VOLUME:-50,1;", "VOLUME needs 1 value"},
	{"constructed", "MON_ENABLE:TRUE;", ""},
	{"constructed", "MON_ENABLE:false;", ""},
	{"constructed", "MON_ENABLE:yes;", "MON_ENABLE: monitor state must be true or false"},
	{"constructed", "AGC_GAIN:;", "AGC_GAIN: empty value"},
	{"constructed", "AGC_GAIN:0,;", "AGC_GAIN: empty value"},
	{"constructed", "AGC_GAIN:0,-20;", ""},
	{"constructed", "AGC_GAIN:0,120;", ""},
	{"constructed", "AGC_GAIN:0,121;", "AGC_GAIN: AGC gain 121 is outside -20..120"},
	{"constructed", "AGC_GAIN:-1,50;", "AGC_GAIN: receiver must be a whole number, 0 or more"},
	{"constructed", "DRIVE:0,0;", ""},
	{"constructed", "DRIVE:0,100;", ""},
	{"constructed", "DRIVE:0,101;", "DRIVE: drive 101 is outside 0..100"},
	{"constructed", "DRIVE:0,-1;", "DRIVE: drive -1 is outside 0..100"},
	{"constructed", "DRIVE:0,20.5;", "DRIVE: drive must be a whole number"},
	{"constructed", "DRIVE:0,20,5;", "DRIVE needs 2 values"},
	{"constructed", "DRIVE:99999999999999999999,20;", "DRIVE: transceiver must be a whole number, 0 or more"},
	{"constructed", "CALLSIGN_SEND:RA6LH;", "CALLSIGN_SEND is not allowed"},
	{"constructed", "IQ_START:0;", "IQ_START is not allowed"},
	{"constructed", "MON_VOLUME:-61;", "MON_VOLUME: monitor volume -61 is outside -60..0"},
	{"constructed", "MON_VOLUME:1;", "MON_VOLUME: monitor volume 1 is outside -60..0"},
	{"constructed", "AGC_MODE:0,FAST;", ""},
	{"constructed", "agc_mode:0,Off;", ""},
	{"constructed", "AGC_MODE:0,slow;", "AGC_MODE: AGC mode must be normal, fast or off"},
	{"constructed", "AGC_MODE:0,;", "AGC_MODE: empty value"},
	{"constructed", "AGC_MODE:0,fast,1;", "AGC_MODE needs 2 values"},
	{"constructed", "RX_FILTER_BAND:0,30;", "RX_FILTER_BAND needs 3 values"},
	{"constructed", "RX_FILTER_BAND:0,30,2700.5;", "RX_FILTER_BAND: upper filter edge must be a whole number (Hz)"},
	{"constructed", "RX_FILTER_BAND:x,30,2700;", "RX_FILTER_BAND: receiver must be a whole number, 0 or more"},
	// ---- batch 2 (2026-12-11): TUNE_DRIVE, VFO, MODULATION, SPOT, asked for by Thomas DF8JK,
	// K5PTB/fldigi#16 comment 7582507648 (2026-12-10; forms only, "arg1,arg2" -- no values given)
	// SOURCED: TCI Protocol 2.1.pdf "Example" rows
	{"spec", "TUNE_DRIVE:0,30;", ""},
	{"spec", "TUNE_DRIVE:0,75;", ""},
	{"spec", "TUNE_DRIVE:1;", "TUNE_DRIVE:1; is a read, not a set"},
	{"spec", "VFO:0,1,7100000;", ""},
	{"spec", "VFO:1,0,14250000;", ""},
	{"spec", "VFO:0,1;", "VFO:0,1; is a read, not a set"},
	{"spec", "MODULATION:0,LSB;", ""},
	{"spec", "MODULATION:1;", "MODULATION:1; is a read, not a set"},
	{"spec", "MODULATION:1,NFM;", ""},
	// SOURCED: spec SPOT example; the PDF table wraps the colour over two lines ("167116" / "80")
	{"spec", "SPOT:RN6LHF,CW,7100000,16711680,ANY_TEXT;", ""},
	// SOURCED: mode names the servers list. ExpertSDR3 2.0.2 IQ Player, fldigi XML-RPC
	// rig.get_modes 2026-12-11 06:28Z (Linux); AetherSDR TciProtocol.cpp:397 (main 213cafd0c)
	{"esdr3", "MODULATION:0,NAVTEX;", ""},
	{"esdr3", "MODULATION:0,FT8;", ""},
	{"esdr3", "MODULATION:0,JT65;", ""},
	{"aether", "MODULATION:0,cwr;", ""},
	// CONSTRUCTED: form and range logic only (no claim these occur in the field)
	{"constructed", "TUNE_DRIVE:0,100;", ""},
	{"constructed", "TUNE_DRIVE:0,101;", "TUNE_DRIVE: tune drive 101 is outside 0..100"},
	{"constructed", "TUNE_DRIVE:0,-1;", "TUNE_DRIVE: tune drive -1 is outside 0..100"},
	{"constructed", "vfo:0,0,14074000;", ""},
	{"constructed", "VFO:0,2,7100000;", "VFO: channel 2 is outside 0..1"},
	{"constructed", "VFO:0,-1,7100000;", "VFO: channel -1 is outside 0..1"},
	{"constructed", "VFO:0,1,-7100000;", "VFO: frequency must be a whole number, 0 or more"},
	{"constructed", "VFO:0,1,7100000.5;", "VFO: frequency must be a whole number, 0 or more"},
	{"constructed", "VFO:0,1,99999999999999999999;", "VFO: frequency must be a whole number, 0 or more"},
	{"constructed", "VFO:0,,7100000;", "VFO: empty value"},
	{"constructed", "VFO:0,1,7100000,1;", "VFO needs 3 values"},
	{"constructed", "MODULATION:0,usb;", ""},
	{"constructed", "MODULATION:0,DIG-U;", "MODULATION: mode must be letters and digits"},
	{"constructed", "MODULATION:0,;", "MODULATION: empty value"},
	{"constructed", "MODULATION:x,USB;", "MODULATION: receiver must be a whole number, 0 or more"},
	{"constructed", "SPOT:RN6LHF,CW,7100000,0,ANY_TEXT;", ""},
	{"constructed", "SPOT:RN6LHF,CW,7100000,4294967295,ANY_TEXT;", ""},
	{"constructed", "SPOT:RN6LHF,CW,7100000,4294967296,ANY_TEXT;", "SPOT: colour 4294967296 is outside 0..4294967295"},
	{"constructed", "SPOT:RN6LHF,CW,7100000,-1,ANY_TEXT;", "SPOT: colour -1 is outside 0..4294967295"},
	{"constructed", "SPOT:RN6LHF,CW,7100000,FF0000,ANY_TEXT;", "SPOT: colour must be a whole number"},
	{"constructed", "SPOT:RN6LHF,CW,7.1,16711680,ANY_TEXT;", "SPOT: frequency must be a whole number, 0 or more"},
	{"constructed", "SPOT:RN6LHF,,7100000,16711680,ANY_TEXT;", "SPOT: empty value"},
	{"constructed", "SPOT:RN6LHF,CW,7100000,16711680;", "SPOT needs 5 values"},
	{"constructed", "SPOT;", "SPOT needs 5 values"},
	{"constructed", "SPOT:RN6LHF,CW,7100000,16711680,ANY TEXT;", "spaces are not allowed"},
	{"constructed", "SPOT_DELETE:RN6LHF;", "SPOT_DELETE is not allowed"},
	{"constructed", "SPOT_CLEAR;", "SPOT_CLEAR is not allowed"},
	// ---- batch 3a (2026-12-12): 27 receive settings, fldigi-tci-aether-testing
	// SOURCED: TCI Protocol 2.1.pdf "Example" rows; number = line in the spec text (pdftotext -layout)
	{"spec1181", "RX_NB_ENABLE:0,true;", ""},
	{"spec1182", "RX_NB_ENABLE:1;", "RX_NB_ENABLE:1; is a read, not a set"},
	{"spec1197", "RX_NB_PARAM:0,70,25;", ""},
	{"spec1198", "RX_NB_PARAM:1;", "RX_NB_PARAM:1; is a read, not a set"},
	{"spec1238", "RX_NR_ENABLE:0,true;", ""},
	{"spec1239", "RX_NR_ENABLE:1;", "RX_NR_ENABLE:1; is a read, not a set"},
	{"spec1281", "RX_ANF_ENABLE:0,true;", ""},
	{"spec1282", "RX_ANF_ENABLE:1;", "RX_ANF_ENABLE:1; is a read, not a set"},
	{"spec1301", "RX_APF_ENABLE:0,true;", ""},
	{"spec1302", "RX_APF_ENABLE:1;", "RX_APF_ENABLE:1; is a read, not a set"},
	{"spec1346", "RX_NF_ENABLE:0,true;", ""},
	{"spec1347", "RX_NF_ENABLE:1;", "RX_NF_ENABLE:1; is a read, not a set"},
	{"spec1258", "RX_ANC_ENABLE:0,true;", ""},
	{"spec1259", "RX_ANC_ENABLE:1;", "RX_ANC_ENABLE:1; is a read, not a set"},
	{"spec1216", "RX_BIN_ENABLE:0,true;", ""},
	{"spec1217", "RX_BIN_ENABLE:1;", "RX_BIN_ENABLE:1; is a read, not a set"},
	{"spec1322", "RX_DSE_ENABLE:0,true;", ""},
	{"spec1328", "RX_DSE_ENABLE:1;", "RX_DSE_ENABLE:1; is a read, not a set"},
	{"spec1031", "MUTE:true;", ""},
	{"spec1032", "MUTE:false;", ""},
	{"spec1033", "MUTE;", "MUTE; is a read, not a set"},
	{"spec1048", "RX_MUTE:0,true;", ""},
	{"spec1049", "RX_MUTE:1,false;", ""},
	{"spec1050", "RX_MUTE:0;", "RX_MUTE:0; is a read, not a set"},
	{"spec1066", "RX_VOLUME:0,1,-6;", ""},
	{"spec1068", "RX_VOLUME:0,0;", "RX_VOLUME:0,0; is a read, not a set"},
	{"spec1086", "RX_BALANCE:0,1,-6;", ""},
	{"spec1088", "RX_BALANCE:0,0,12;", ""},
	{"spec1089", "RX_BALANCE:0,1;", "RX_BALANCE:0,1; is a read, not a set"},
	{"spec1382", "SQL_ENABLE:0,true;", ""},
	{"spec1383", "SQL_ENABLE:1;", "SQL_ENABLE:1; is a read, not a set"},
	{"spec1401", "SQL_LEVEL:0,-83;", ""},
	{"spec1402", "SQL_LEVEL:1;", "SQL_LEVEL:1; is a read, not a set"},
	{"spec835", "RIT_ENABLE:0,true;", ""},
	{"spec836", "RIT_ENABLE:1;", "RIT_ENABLE:1; is a read, not a set"},
	{"spec888", "RIT_OFFSET:0,500;", ""},
	{"spec889", "RIT_OFFSET:1;", "RIT_OFFSET:1; is a read, not a set"},
	{"spec1362", "LOCK:0,true;", ""},
	{"spec1363", "LOCK:1;", "LOCK:1; is a read, not a set"},
	{"spec1417", "DIGL_OFFSET:1500;", ""},
	{"spec1418", "DIGL_OFFSET;", "DIGL_OFFSET; is a read, not a set"},
	{"spec1436", "DIGU_OFFSET:2200;", ""},
	{"spec1437", "DIGU_OFFSET;", "DIGU_OFFSET; is a read, not a set"},
	{"spec919", "RX_CHANNEL_ENABLE:0,1,true;", ""},
	{"spec921", "RX_CHANNEL_ENABLE:0,1;", "RX_CHANNEL_ENABLE:0,1; is a read, not a set"},
	{"spec852", "XIT_ENABLE:0,true;", ""},
	{"spec853", "XIT_ENABLE:1;", "XIT_ENABLE:1; is a read, not a set"},
	{"spec904", "XIT_OFFSET:0,-350;", ""},
	{"spec905", "XIT_OFFSET:1;", "XIT_OFFSET:1; is a read, not a set"},
	{"spec868", "SPLIT_ENABLE:0,true;", ""},
	{"spec869", "SPLIT_ENABLE:1;", "SPLIT_ENABLE:1; is a read, not a set"},
	{"spec993", "CW_KEYER_SPEED:35;", ""},
	{"spec994", "CW_KEYER_SPEED;", "CW_KEYER_SPEED; is a read, not a set"},
	{"spec954", "CW_MACROS_SPEED:42;", ""},
	{"spec955", "CW_MACROS_SPEED;", "CW_MACROS_SPEED; is a read, not a set"},
	{"spec969", "CW_MACROS_DELAY:100;", ""},
	{"spec974", "CW_MACROS_DELAY;", "CW_MACROS_DELAY; is a read, not a set"},
	// CONSTRUCTED: form and range logic only (no claim these occur in the field)
	{"constructed", "RX_NB_PARAM:0,70;", "RX_NB_PARAM needs 3 values"},
	{"constructed", "RX_NB_PARAM:0,0,25;", "RX_NB_PARAM: threshold 0 is outside 1..100"},
	{"constructed", "RX_NB_PARAM:0,101,25;", "RX_NB_PARAM: threshold 101 is outside 1..100"},
	{"constructed", "RX_NB_PARAM:0,1,300;", ""},
	{"constructed", "RX_NB_PARAM:0,70,301;", "RX_NB_PARAM: pulse duration 301 is outside 1..300"},
	{"constructed", "RX_NR_ENABLE:0,1;", "RX_NR_ENABLE: state must be true or false"},
	{"constructed", "rx_anf_enable:0,FALSE;", ""},
	{"constructed", "MUTE:1;", "MUTE: state must be true or false"},
	{"constructed", "MUTE:0,true;", "MUTE needs 1 value"},
	{"constructed", "RX_VOLUME:0,0,-60;", ""},
	{"constructed", "RX_VOLUME:0,0,-61;", "RX_VOLUME: volume -61 is outside -60..0"},
	{"constructed", "RX_VOLUME:0,0,1;", "RX_VOLUME: volume 1 is outside -60..0"},
	{"constructed", "RX_VOLUME:0,2,-6;", "RX_VOLUME: channel 2 is outside 0..1"},
	{"constructed", "RX_VOLUME:0,0,-6.5;", "RX_VOLUME: volume must be a whole number"},
	{"constructed", "RX_BALANCE:0,0,-40;", ""},
	{"constructed", "RX_BALANCE:0,0,41;", "RX_BALANCE: balance 41 is outside -40..40"},
	{"constructed", "RX_BALANCE:0,0,-41;", "RX_BALANCE: balance -41 is outside -40..40"},
	{"constructed", "SQL_LEVEL:0,-140;", ""},
	{"constructed", "SQL_LEVEL:0,0;", ""},
	{"constructed", "SQL_LEVEL:0,-141;", "SQL_LEVEL: squelch level -141 is outside -140..0"},
	{"constructed", "SQL_LEVEL:0,1;", "SQL_LEVEL: squelch level 1 is outside -140..0"},
	{"constructed", "RIT_OFFSET:0,-500;", ""},
	{"constructed", "RIT_OFFSET:0,500.5;", "RIT_OFFSET: RIT offset must be a whole number (Hz)"},
	{"constructed", "LOCK:0,yes;", "LOCK: state must be true or false"},
	{"constructed", "DIGL_OFFSET:0;", ""},
	{"constructed", "DIGL_OFFSET:4000;", ""},
	{"constructed", "DIGL_OFFSET:4001;", "DIGL_OFFSET: DIGL offset 4001 is outside 0..4000"},
	{"constructed", "DIGU_OFFSET:-1;", "DIGU_OFFSET: DIGU offset -1 is outside 0..4000"},
	{"constructed", "RX_CHANNEL_ENABLE:0,1,false;", ""},
	{"constructed", "RX_CHANNEL_ENABLE:0,2,true;", "RX_CHANNEL_ENABLE: channel 2 is outside 0..1"},
	{"constructed", "XIT_OFFSET:0,abc;", "XIT_OFFSET: XIT offset must be a whole number (Hz)"},
	{"constructed", "SPLIT_ENABLE:0,false;", ""},
	{"constructed", "CW_KEYER_SPEED:1;", ""},
	{"constructed", "CW_KEYER_SPEED:60;", ""},
	{"constructed", "CW_KEYER_SPEED:0;", "CW_KEYER_SPEED: CW keyer speed 0 is outside 1..60"},
	{"constructed", "CW_KEYER_SPEED:61;", "CW_KEYER_SPEED: CW keyer speed 61 is outside 1..60"},
	{"constructed", "CW_MACROS_SPEED:61;", "CW_MACROS_SPEED: CW macros speed 61 is outside 1..60"},
	{"constructed", "CW_MACROS_DELAY:10;", ""},
	{"constructed", "CW_MACROS_DELAY:1000;", ""},
	{"constructed", "CW_MACROS_DELAY:9;", "CW_MACROS_DELAY: CW macros delay 9 is outside 10..1000"},
	{"constructed", "CW_MACROS_DELAY:1001;", "CW_MACROS_DELAY: CW macros delay 1001 is outside 10..1000"},
	// SOURCED: TCI Protocol 2.1.pdf "Example" rows, batch 3b (keying); number = line in the spec text
	{"spec742", "TRX:0,true;", ""},
	{"spec744", "TRX:0,true,tci;", ""},
	{"spec746", "TRX:0,false;", ""},
	{"spec748", "TRX:0,true,micpc;", ""},
	{"spec750", "TRX:0,true,ecoder2;", ""},
	{"spec751", "TRX:0,true,mic2;", ""},
	{"spec752", "TRX:1;", "TRX:1; is a read, not a set"},
	{"spec781", "TUNE:0,true;", ""},
	{"spec782", "TUNE:0,false;", ""},
	{"spec783", "TUNE:1;", "TUNE:1; is a read, not a set"},
	{"spec1961", "KEYER:0,true,50;", ""},
	{"spec1976", "keyer:0,true,0;", ""},
	{"spec1977", "keyer:0,false,60;", ""},
	{"spec1977", "keyer:0,true,60;", ""},
	{"spec2186", "CW_MACROS_STOP;", ""},
	{"spec2205", "CW_TERMINAL:0,true;", ""},
	// CONSTRUCTED: form and range logic only (no claim these occur in the field)
	{"constructed", "TRX:0,true,mic1;", ""},
	{"constructed", "TRX:0,true,MicPC;", ""},
	{"constructed", "TRX:0,false,tci;", ""},
	{"constructed", "TRX:0,true,mic3;", "TRX: signal source must be tci, mic1, mic2, micpc or ecoder2"},
	{"constructed", "TRX:0,1;", "TRX: state must be true or false"},
	{"constructed", "TRX:0,true,tci,1;", "TRX needs 2 or 3 values"},
	{"constructed", "TRX:0,true,;", "TRX: empty value"},
	{"constructed", "TRX:-1,true;", "TRX: transceiver must be a whole number, 0 or more"},
	{"constructed", "TUNE:0,on;", "TUNE: state must be true or false"},
	{"constructed", "TUNE:0,true,tci;", "TUNE needs 2 values"},
	{"constructed", "KEYER:0,true;", "KEYER needs 3 values"},
	{"constructed", "KEYER:0;", "KEYER needs 3 values"},
	{"constructed", "KEYER:0,false,-1;", "KEYER: duration (ms) must be a whole number, 0 or more"},
	{"constructed", "KEYER:0,false,60.5;", "KEYER: duration (ms) must be a whole number, 0 or more"},
	{"constructed", "KEYER:0,1,60;", "KEYER: key state must be true or false"},
	{"constructed", "CW_MACROS_STOP:0;", "CW_MACROS_STOP needs 0 values"},
	{"constructed", "CW_MACROS_STOP:;", "CW_MACROS_STOP: empty value"},
	{"constructed", "cw_macros_stop;", ""},
	{"constructed", "CW_TERMINAL:0;", "CW_TERMINAL needs 2 values"},
	{"constructed", "CW_TERMINAL:0,false;", ""},
	// SOURCED: TCI Protocol 2.1.pdf, batch 3c (CW text); number = line in the spec text
	{"spec280", "cw_macros:0,TU RA6LH 599;", ""},
	{"spec293", "cw_macros:0,>TU <RA6LH >>599 004 |SK|;", ""},
	{"spec337", "cw_msg:0,TU,RA6LH,599 004;", ""},
	{"spec346", "cw_msg:0,TU,RA6LH$2,599 004;", ""},
	{"spec354", "cw_msg:0,_,RA6$2,599 004;", ""},
	{"spec355", "cw_msg:RA6L;", "CW_MSG needs 4 values"},
	{"spec2172", "CW_MSG:0,TU,RA6LH,599 004;", ""},
	{"spec2178", "CW_MSG:RA6LH;", "CW_MSG needs 4 values"},
	// CONSTRUCTED: form and character logic only (no claim these occur in the field)
	{"constructed", "CW_MACROS:0,TEST;", ""},
	{"constructed", "CW_MACROS:0,cq de test k;", ""},
	{"constructed", "CW_MACROS:0,VA |SK|;", ""},
	{"constructed", "CW_MACROS:0, TEST ;", ""},
	{"constructed", "CW_MACROS:0,! \"$&'()+-./=?@_[\\]<|;", ""},
	{"constructed", "CW_MACROS:0,TU^;", "CW_MACROS: CW text cannot hold '^'"},
	{"constructed", "CW_MACROS:0,TU~;", "CW_MACROS: CW text cannot hold '~'"},
	{"constructed", "CW_MACROS:0,TU*;", "CW_MACROS: CW text cannot hold '*'"},
	{"constructed", "CW_MACROS:0,TEST#;", "CW_MACROS: CW text cannot hold '#'"},
	{"constructed", "CW_MACROS:0,TEST%;", "CW_MACROS: CW text cannot hold '%'"},
	{"constructed", "CW_MACROS:0,E{E K;", "CW_MACROS: CW text cannot hold '{'"},
	{"constructed", "CW_MACROS:0,TEST};", "CW_MACROS: CW text cannot hold '}'"},
	{"constructed", "CW_MACROS:0,TEST`;", "CW_MACROS: CW text cannot hold '`'"},
	{"constructed", "CW_MACROS:0,RST: 599;", "CW_MACROS: CW text cannot hold ':'"},
	{"constructed", "CW_MACROS:0,TU, 599;", "CW_MACROS: CW text cannot hold ','"},
	{"constructed", "CW_MACROS:0,TU; 599;", "one command per tag"},
	{"constructed", "CW_MACROS:0,T\xc3\x9c;", "CW_MACROS: CW text may hold only plain ASCII letters, digits, spaces and signs"},
	{"constructed", "CW_MACROS:0,TU\t599;", "CW_MACROS: CW text may hold only plain ASCII letters, digits, spaces and signs"},
	{"constructed", "CW_MACROS:0,   ;", "CW_MACROS: CW text is empty"},
	{"constructed", "CW_MACROS:0,;", "CW_MACROS: empty value"},
	{"constructed", "CW_MACROS:0;", "CW_MACROS needs 2 values"},
	{"constructed", "CW_MACROS: 0,TEST;", "CW_MACROS: transceiver must be a whole number, 0 or more"},
	{"constructed", "CW_MACROS :0,TEST;", "spaces are not allowed"},
	{"constructed", "VOLUME: -10;", "spaces are not allowed"},
	{"constructed", "CW_MACROS_STOP ;", "spaces are not allowed"},
	{"constructed", "CW_MSG:0,TU,RA6LH,599, 004;", "CW_MSG: suffix cannot hold ','"},
	{"constructed", "CW_MSG:0,TU,RA6LH#,599;", "CW_MSG: callsign cannot hold '#'"},
	{"constructed", "CW_MSG:0, ,RA6LH,599;", "CW_MSG: prefix is empty"},
	{"constructed", "CW_MSG:0,TU,RA6LH;", "CW_MSG needs 4 values"},
};

// Receiver / transceiver numbers against the count the server reports
// (trx = the second argument; 0 or less = not known, no check).
struct trx_case { const char *src; const char *in; int trx; const char *want; };

static const trx_case trx_cases[] = {
	// CONSTRUCTED: counts and numbers exercise the rule only (no claim a server sends them)
	{"constructed", "AGC_GAIN:0,60;", 1, ""},
	{"constructed", "AGC_GAIN:1,60;", 1, "AGC_GAIN: receiver 1 is outside 0..0 (the server reports 1 receiver)"},
	{"constructed", "AGC_GAIN:1,60;", 2, ""},
	{"constructed", "AGC_GAIN:2,60;", 2, "AGC_GAIN: receiver 2 is outside 0..1 (the server reports 2 receivers)"},
	{"constructed", "AGC_GAIN:7,60;", 8, ""},
	{"constructed", "AGC_GAIN:8,60;", 8, "AGC_GAIN: receiver 8 is outside 0..7 (the server reports 8 receivers)"},
	{"constructed", "AGC_GAIN:5,60;", 0, ""},
	{"constructed", "AGC_GAIN:5,60;", -1, ""},
	{"constructed", "AGC_GAIN:-1,60;", 1, "AGC_GAIN: receiver must be a whole number, 0 or more"},
	{"constructed", "AGC_GAIN:1,500;", 1, "AGC_GAIN: receiver 1 is outside 0..0 (the server reports 1 receiver)"},
	{"constructed", "AGC_GAIN:1;", 1, "AGC_GAIN:1; is a read, not a set"},
	{"constructed", "AGC_MODE:1,fast;", 1, "AGC_MODE: receiver 1 is outside 0..0 (the server reports 1 receiver)"},
	{"constructed", "DRIVE:1,20;", 1, "DRIVE: transceiver 1 is outside 0..0 (the server reports 1 transceiver)"},
	{"constructed", "TUNE_DRIVE:2,30;", 2, "TUNE_DRIVE: transceiver 2 is outside 0..1 (the server reports 2 transceivers)"},
	{"constructed", "RX_FILTER_BAND:1,-2900,-70;", 1, "RX_FILTER_BAND: receiver 1 is outside 0..0 (the server reports 1 receiver)"},
	{"constructed", "VFO:1,0,14250000;", 1, "VFO: receiver 1 is outside 0..0 (the server reports 1 receiver)"},
	{"constructed", "VFO:0,1,7100000;", 1, ""},
	{"constructed", "MODULATION:1,NFM;", 1, "MODULATION: receiver 1 is outside 0..0 (the server reports 1 receiver)"},
	{"constructed", "VOLUME:-12;", 1, ""},
	{"constructed", "SPOT:RN6LHF,CW,7100000,16711680,ANY_TEXT;", 1, ""},
	{"constructed", "RX_NB_ENABLE:1,true;", 1, "RX_NB_ENABLE: receiver 1 is outside 0..0 (the server reports 1 receiver)"},
	{"constructed", "RX_VOLUME:1,0,-6;", 2, ""},
	{"constructed", "RX_VOLUME:2,0,-6;", 2, "RX_VOLUME: receiver 2 is outside 0..1 (the server reports 2 receivers)"},
	{"constructed", "SPLIT_ENABLE:1,true;", 1, "SPLIT_ENABLE: transceiver 1 is outside 0..0 (the server reports 1 transceiver)"},
	{"constructed", "XIT_OFFSET:1,-350;", 1, "XIT_OFFSET: transceiver 1 is outside 0..0 (the server reports 1 transceiver)"},
	{"constructed", "MUTE:true;", 1, ""},
	{"constructed", "CW_KEYER_SPEED:35;", 1, ""},
	{"constructed", "TRX:1,true;", 1, "TRX: transceiver 1 is outside 0..0 (the server reports 1 transceiver)"},
	{"constructed", "TRX:1,true,tci;", 2, ""},
	{"constructed", "TUNE:1,true;", 1, "TUNE: transceiver 1 is outside 0..0 (the server reports 1 transceiver)"},
	{"constructed", "KEYER:1,true,0;", 1, "KEYER: transceiver 1 is outside 0..0 (the server reports 1 transceiver)"},
	{"constructed", "CW_TERMINAL:1,true;", 1, "CW_TERMINAL: transceiver 1 is outside 0..0 (the server reports 1 transceiver)"},
	{"constructed", "CW_MACROS_STOP;", 1, ""},
	{"constructed", "CW_MACROS:1,TEST;", 1, "CW_MACROS: transceiver 1 is outside 0..0 (the server reports 1 transceiver)"},
	{"constructed", "CW_MACROS:1,TEST;", 2, ""},
	{"constructed", "CW_MSG:1,TU,RA6LH,599;", 1, "CW_MSG: transceiver 1 is outside 0..0 (the server reports 1 transceiver)"},
};

// tci_macro_frame_check(): the form only (RIGTCI_SEND_AS_WRITTEN=1 mode).
static const tcase frame_cases[] = {
	// SOURCED: spec CW_MACROS example (spec text line 2156): spaces pass the form check
	{"spec", "CW_MACROS:0,TU RA6LH 599;", ""},
	// CONSTRUCTED: form logic only (no claim these occur in the field)
	{"constructed", "", "empty command"},
	{"constructed", "VOLUME:-50", "missing final ;"},
	{"constructed", "VOLUME:-50;DRIVE:0,20;", "one command per tag"},
	{"constructed", "VOLUME:-50;;", "one command per tag"},
	{"constructed", "VOLUME:-10.5;", ""},
	{"constructed", "VOLUME;", ""},
	{"constructed", "AGC_GAIN:1,60;", ""},
	{"constructed", "TRX:0,true;", ""},
	{"constructed", ";", ""},
};

static bool report(const char *src, const char *col, const char *in, const char *want,
                   const std::string &got)
{
	const bool ok = (got == want);
	printf("%s  %-12s %-6s %-46s -> %s\n", ok ? "PASS" : "FAIL", src, col, in,
	       got.empty() ? "(accepted)" : got.c_str());
	if (!ok) printf("      wanted: %s\n", *want ? want : "(accepted)");
	return ok;
}

int main()
{
	int fails = 0, n = 0;
	for (const tcase &c : cases) {
		n++;
		if (!report(c.src, "", c.in, c.want, tci_macro_check(c.in))) fails++;
	}
	for (const trx_case &c : trx_cases) {
		n++;
		char t[16];
		snprintf(t, sizeof(t), "trx %d", c.trx);
		if (!report(c.src, t, c.in, c.want, tci_macro_check(c.in, c.trx))) fails++;
	}
	for (const tcase &c : frame_cases) {
		n++;
		if (!report(c.src, "frame", c.in, c.want, tci_macro_frame_check(c.in))) fails++;
	}
	printf("%d cases, %d failed\n", n, fails);
	return fails ? 1 : 0;
}
