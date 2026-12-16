// ----------------------------------------------------------------------------
// cw.cxx  --  morse code modem
//
// Copyright (C) 2006-2010
//		Dave Freese, W1HKJ
//		   (C) Mauri Niininen, AG1LE
//
// This file is part of fldigi.  Adapted from code contained in gmfsk source code
// distribution.
//  gmfsk Copyright (C) 2001, 2002, 2003
//  Tomi Manninen (oh2bns@sral.fi)
//  Copyright (C) 2004
//  Lawrence Glaister (ve7it@shaw.ca)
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

#define CW_DEBUG 0

#include <config.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <string>
#include <stdio.h>
#include <iostream>
#include <fstream>
#include <cstdlib>

#include "timeops.h"
#ifdef __MINGW32__
#  include "compat.h"
#endif

#if !HAVE_CLOCK_GETTIME
#  ifdef __APPLE__
#    include <mach/mach_time.h>
#  endif
#endif

#include "digiscope.h"
#include "waterfall.h"
#include "fl_digi.h"
#include "fftfilt.h"
#include "serial.h"
#include "ptt.h"
#include "main.h"

#include "cw.h"
#include "misc.h"
#include "configuration.h"
#include "confdialog.h"
#include "status.h"
#include "debug.h"
#include "FTextRXTX.h"
#include "modem.h"

#include "qrunner.h"

#include "winkeyer.h"
#include "nanoIO.h"
#include "KYkeying.h"
#include "ICOMkeying.h"
#include "YAESUkeying.h"
#include "TCIkeying.h"
#include "tci_io.h"

#include "audio_alert.h"

#include "gpio_common.h"

#define FIR_DECIMATE    10 //16

void start_cwio_thread();
void stop_cwio_thread();

static double nano_d2d = 0;
static int nano_wpm = 0;
static bool first_time = true;
static double cw_freq = 1500;
static int FIR_FILTER_LEN = 512;

#if USE_LIBGPIOD

void start_gpio_thread();
void stop_gpio_thread();
static gpio_num_t cw_gpio_num = GPIO_COMMON_UNKNOWN;

#endif

const cw::SOM_TABLE cw::som_table[] = {
	/* Prosigns */
	{"-...-",	{1.0,  0.33,  0.33,  0.33, 1.0,   0, 0} },
	{".-.-",	{ 0.33, 1.0,  0.33, 1.0,   0,   0, 0} },
	{".-...",	{ 0.33, 1.0,  0.33,  0.33,  0.33,   0, 0} },
	{".-.-.",	{ 0.33, 1.0,  0.33, 1.0,  0.33,   0, 0} },
	{"...-.-",	{ 0.33,  0.33,  0.33, 1.0,  0.33, 1.0, 0} },
	{"-.--.",	{1.0,  0.33, 1.0, 1.0,  0.33,   0, 0} },
	{"..-.-",	{ 0.33,  0.33, 1.0,  0.33, 1.0,   0, 0} },
	{"....--",	{ 0.33,  0.33,  0.33,  0.33, 1.0, 1.0, 0} },
	{"...-.",	{ 0.33,  0.33,  0.33, 1.0,  0.33,   0, 0} },
	/* ASCII 7bit letters */
	{".-",		{ 0.33, 1.0,   0,   0,   0,   0, 0}	},
	{"-...",	{1.0,  0.33,  0.33,  0.33,   0,   0, 0}	},
	{"-.-.",	{1.0,  0.33, 1.0,  0.33,   0,   0, 0}	},
	{"-..",		{1.0,  0.33,  0.33,   0,   0,   0, 0} 	},
	{".",		{ 0.33,   0,   0,   0,   0,   0, 0}	},
	{"..-.",	{ 0.33,  0.33, 1.0,  0.33,   0,   0, 0}	},
	{"--.",		{1.0, 1.0,  0.33,   0,   0,   0, 0}	},
	{"....",	{ 0.33,  0.33,  0.33,  0.33,   0,   0, 0}	},
	{"..",		{ 0.33,  0.33,   0,   0,   0,   0, 0}	},
	{".---",	{ 0.33, 1.0, 1.0, 1.0,   0,   0, 0}	},
	{"-.-",		{1.0,  0.33, 1.0,   0,   0,   0, 0}	},
	{".-..",	{ 0.33, 1.0,  0.33,  0.33,   0,   0, 0}	},
	{"--",		{1.0, 1.0,   0,   0,   0,   0, 0}	},
	{"-.",		{1.0,  0.33,   0,   0,   0,   0, 0}	},
	{"---",		{1.0, 1.0, 1.0,   0,   0,   0, 0}	},
	{".--.",	{ 0.33, 1.0, 1.0,  0.33,   0,   0, 0}	},
	{"--.-",	{1.0, 1.0,  0.33, 1.0,   0,   0, 0}	},
	{".-.",		{ 0.33, 1.0,  0.33,   0,   0,   0, 0}	},
	{"...",		{ 0.33,  0.33,  0.33,   0,   0,   0, 0}	},
	{"-",		{1.0,   0,   0,   0,   0,   0, 0}	},
	{"..-",		{ 0.33,  0.33, 1.0,   0,   0,   0, 0}	},
	{"...-",	{ 0.33,  0.33,  0.33, 1.0,   0,   0, 0}	},
	{".--",		{ 0.33, 1.0, 1.0,   0,   0,   0, 0}	},
	{"-..-",	{1.0,  0.33,  0.33, 1.0,   0,   0, 0}	},
	{"-.--",	{1.0,  0.33, 1.0, 1.0,   0,   0, 0}	},
	{"--..",	{1.0, 1.0,  0.33,  0.33,   0,   0, 0}	},
	/* Numerals */
	{"-----",	{1.0, 1.0, 1.0, 1.0, 1.0,   0, 0}	},
	{".----",	{ 0.33, 1.0, 1.0, 1.0, 1.0,   0, 0}	},
	{"..---",	{ 0.33,  0.33, 1.0, 1.0, 1.0,   0, 0}	},
	{"...--",	{ 0.33,  0.33,  0.33, 1.0, 1.0,   0, 0}	},
	{"....-",	{ 0.33,  0.33,  0.33,  0.33, 1.0,   0, 0}	},
	{".....",	{ 0.33,  0.33,  0.33,  0.33,  0.33,   0, 0}	},
	{"-....",	{1.0,  0.33,  0.33,  0.33,  0.33,   0, 0}	},
	{"--...",	{1.0, 1.0,  0.33,  0.33,  0.33,   0, 0}	},
	{"---..",	{1.0, 1.0, 1.0,  0.33,  0.33,   0, 0}	},
	{"----.",	{1.0, 1.0, 1.0, 1.0,  0.33,   0, 0}	},
	/* Punctuation */
	{".-..-.",	{ 0.33, 1.0,  0.33,  0.33, 1.0,  0.33, 0}	},
	{".----.",	{ 0.33, 1.0, 1.0, 1.0, 1.0,  0.33, 0}	},
	{"...-..-",	{ 0.33,  0.33,  0.33, 1.0,  0.33,  0.33, 1.0}	},
	{"-.---.",	{1.0,  0.33, 1.0, 1.0,  0.33,   0, 0}	},
	{"-.--.-",	{1.0,  0.33, 1.0, 1.0,  0.33, 1.0, 0}	},
	{"--..--",	{1.0, 1.0,  0.33,  0.33, 1.0, 1.0, 0}	},
	{"-....-",	{1.0,  0.33,  0.33,  0.33,  0.33, 1.0, 0}	},
	{".-.-.-",	{ 0.33, 1.0,  0.33, 1.0,  0.33, 1.0, 0}	},
	{"-..-.",	{1.0,  0.33,  0.33, 1.0,  0.33,   0, 0}	},
	{"---...",	{1.0, 1.0, 1.0,  0.33,  0.33,  0.33, 0}	},
	{"-.-.-.",	{1.0,  0.33, 1.0,  0.33, 1.0,  0.33, 0}	},
	{"..--..",	{ 0.33,  0.33, 1.0, 1.0,  0.33,  0.33, 0}	},
	{"..--.-",	{ 0.33,  0.33, 1.0, 1.0,  0.33, 1.0, 0}	},
	{".--.-.",	{ 0.33, 1.0, 1.0,  0.33, 1.0,  0.33, 0}	},
	{"-.-.--",	{1.0,  0.33, 1.0,  0.33, 1.0, 1.0, 0}	},

	{".-.-",	{0.33, 1.0, 0.33, 1.0, 0, 0 , 0}  },	// A umlaut, A aelig
	{".--.-",	{0.33, 1.0, 1.0, 0.33, 1.0, 0, 0 }  },	// A ring
	{"-.-..",	{1.0, 0.33, 1.0, 0.33, 0.33, 0, 0} },	// C cedilla
	{".-..-",	{0.33, 1.0, 0.33, 0.33, 1.0, 0, 0} },	// E grave
	{"..-..",	{0.33, 0.33, 1.0, 0.33, 0.33, 0, 0} },	// E acute
	{"---.",	{1.0, 1.0, 1.0, 0.33, 0, 0, 0} },		// O acute, O umlat, O slash
	{"--.--",	{1.0, 1.0, 0.33, 1.0, 1.0, 0, 0} },		// N tilde
	{"..--",	{0.33, 0.33, 1.0, 1.0, 0, 0, 0} },		// U umlaut, U circ

	{"", {0.0}}
};

int cw::normalize(float *v, int n, int twodots)
{
	if( n == 0 ) return 0 ;

	float max = v[0];
	float min = v[0];
	int j;

	/* find max and min values */
	for (j=1; j<n; j++) {
		float vj = v[j];
		if (vj > max)	max = vj;
		else if (vj < min)	min = vj;
	}
	/* all values 0 - no need to normalize or decode */
	if (max == 0.0) return 0;

	/* scale values between  [0,1] -- if Max longer than 2 dots it was "dah" and should be 1.0, otherwise it was "dit" and should be 0.33 */
	float ratio = (max > twodots) ? 1.0 : 0.33 ;
	ratio /= max ;
	for (j=0; j<n; j++) v[j] *= ratio;
	return (1);
}


std::string cw::find_winner (float *inbuf, int twodots)
{
	float diffsf = 999999999999.0;

	if ( normalize (inbuf, WGT_SIZE, twodots) == 0) return " ";

	int winner = -1;
	for ( int n = 0; som_table[n].rpr.length(); n++) {
		 /* Compute the distance between codebook and input entry */
		float difference = 0.0;
	   	for (int i = 0; i < WGT_SIZE; i++) {
			float diff = (inbuf[i] - som_table[n].wgt[i]);
					difference += diff * diff;
					if (difference > diffsf) break;
	  		}

	 /* If distance is smaller than previous distances */
			if (difference < diffsf) {
	  			winner = n;
	  			diffsf = difference;
			}
	}

	std::string sc;
	if (!som_table[winner].rpr.empty()) {
		sc = morse->rx_lookup(som_table[winner].rpr);
		if (sc.empty()) 
			sc = (progdefaults.CW_noise == '*' ? "*" :
				  progdefaults.CW_noise == '_' ? "_" :
				  progdefaults.CW_noise == ' ' ? " " : "");
	} else
		sc = (progdefaults.CW_noise == '*' ? "*" :
			  progdefaults.CW_noise == '_' ? "_" :
			  progdefaults.CW_noise == ' ' ? " " : "");
	return sc;
}

static void tci_keyer_reset();	// TCI keyer, defined before cw::tx_process()

void cw::tx_init()
{
	phaseacc = 0;
	lastsym = 0;
	qskphase = 0;
	if (progdefaults.pretone) pretone();

	symbols = 0;
	acc_symbols = 0;
	ovhd_symbols = 0;

	maxval = 0.0;

	tci_keyer_reset();
}

void cw::rx_init()
{
	cw_receive_state = RS_IDLE;
	smpl_ctr = 0;
	cw_rr_current = 0;
	cw_ptr = 0;
	agc_peak = 0.0;
	set_scope_mode(Digiscope::SCOPE);

	update_Status();
	usedefaultWPM = false;
	scope_clear = true;

	viewcw.restart();
}

void cw::init()
{
	bool wfrev = wf->Reverse();
	bool wfsb = wf->USB();
	reverse = wfrev ^ !wfsb;

	trackingfilter->reset();
	two_dots = (long int)trackingfilter->run(2 * cw_send_dot_length);
	put_cwRcvWPM(cw_send_speed);

	memset(outbuf, 0, OUTBUFSIZE*sizeof(*outbuf));
	memset(qskbuf, 0, OUTBUFSIZE*sizeof(*qskbuf));

	morse->init();
	use_paren = progdefaults.CW_use_paren;
	prosigns = progdefaults.CW_prosigns;

	rx_init();

	stopflag = false;
	maxval = 0;

	if (use_nanoIO) set_nanoCW();

	reset_rx_filter();

}

cw::~cw() {
	if (cw_filter) delete cw_filter;
	if (bitfilter) delete bitfilter;
	if (trackingfilter) delete trackingfilter;
	stop_cwio_thread();
#if USE_LIBGPIOD
	stop_gpio_thread();
#endif
}

static int debug_count = 0;
static int filnbr = -1;

cw::cw() : modem()
{
	cap |= CAP_BW;

	mode = MODE_CW;
	freqlock = false;
	usedefaultWPM = false;

	risetime = progdefaults.CWrisetime;
	QSKshape = progdefaults.QSKshape;

	cw_ptr = 0;
	clrcount = CLRCOUNT;

	samplerate = CW_SAMPLERATE;
	fragmentsize = CWMaxSymLen;

	wpm = cw_speed  = progdefaults.CWspeed;
	bandwidth = progdefaults.CWbandwidth;

	cw_send_speed = cw_speed;
	cw_receive_speed = cw_speed;
	two_dots = 2 * KWPM / cw_speed;
	cw_noise_spike_threshold = two_dots / 4;
	cw_send_dot_length = KWPM / cw_send_speed;
	cw_send_dash_length = 3 * cw_send_dot_length;
	symbollen = (int)round(samplerate * 1.2 / progdefaults.CWspeed);  // transmit char rate
	fsymlen = (int)round(samplerate * 1.2 / progdefaults.CWfarnsworth); // transmit word rate

	rx_rep_buf.clear();

// block of variables that get updated each time speed changes
	pipesize = (22 * samplerate * 12) / (progdefaults.CWspeed * 160);
	if (pipesize < 0) pipesize = 512;
	if (pipesize > MAX_PIPE_SIZE) pipesize = MAX_PIPE_SIZE;

	cwTrack = true;
	phaseacc = 0.0;
	FFTphase = 0.0;
	FFTvalue = 0.0;
	pipeptr = 0;
	clrcount = 0;

	upper_threshold = progdefaults.CWupper;
	lower_threshold = progdefaults.CWlower;
	for (int i = 0; i < MAX_PIPE_SIZE; clearpipe[i++] = 0.0);

	agc_peak = 0.0;
	in_replay = 0;

	use_matched_filter = progdefaults.CWmfilt;

	if (progdefaults.StartAtSweetSpot) frequency = progdefaults.CWsweetspot;

	bandwidth = progdefaults.CWbandwidth;
	if (use_matched_filter)
		bandwidth = 2 * progdefaults.CWspeed;

	switch (progdefaults.CW_fillen) {
		case 0: FIR_FILTER_LEN = 128; break;
		case 1: FIR_FILTER_LEN = 256; break;
		case 2: default: FIR_FILTER_LEN = 512; break;
		case 3: FIR_FILTER_LEN = 1024; break;
	}
	filnbr = progdefaults.CW_fillen;

	cw_filter = new C_FIR_filter();
	cw_filter->init_bandpass(FIR_FILTER_LEN, FIR_DECIMATE, 1.0*(frequency - bandwidth/2)/samplerate, 1.0*(frequency + bandwidth/2)/samplerate);


	int bfv = (symbollen / FIR_DECIMATE ) / 3;
	if (bfv < 1) bfv = 1;

	bitfilter = new Cmovavg(bfv);

	trackingfilter = new Cmovavg(TRACKING_FILTER_SIZE);

	create_edges();

	nano_wpm = progdefaults.CWspeed;
	nano_d2d = progdefaults.CWdash2dot;

	sync_parameters();

	REQ(static_cast<void (waterfall::*)(int)>(&waterfall::Bandwidth), wf, (int)bandwidth);
	REQ(static_cast<int (Fl_Counter2::*)(double)>(&Fl_Counter2::value), cntCWbandwidth, (int)bandwidth);
	REQ(static_cast<int (Fl_Counter2::*)(double)>(&Fl_Counter2::value), cntcwsbandwidth, (int)bandwidth);


	update_Status();

	synchscope = 50;
	noise_floor = 1.0;
	sig_avg = 0.5;

	cal_wpm = 20;

	start_cwio_thread();

#if USE_LIBGPIOD
	cw_gpio_num = GPIO_COMMON_UNKNOWN;
#endif

}

void cw::reset_rx_filter()
{
	if (first_time ||
		(cw_freq != wf->Carrier()) ||
		(use_matched_filter != progdefaults.CWmfilt) ||
		filnbr != progdefaults.CW_fillen ||
		(progdefaults.CWmfilt && (cw_speed != progdefaults.CWspeed)) ||
		(bandwidth != progdefaults.CWbandwidth && !use_matched_filter)) {

		double sf = 0;

		cw_speed = progdefaults.CWspeed;

		if (first_time) {
			if (progdefaults.StartAtSweetSpot) sf = progdefaults.CWsweetspot;
			else if (progStatus.carrier != 0) sf = progStatus.carrier;
			else sf = wf->Carrier();
		} else
			sf = wf->Carrier();

		set_freq(cw_freq = sf);

		use_matched_filter = progdefaults.CWmfilt;

		bandwidth = progdefaults.CWbandwidth;
		if (use_matched_filter)
			bandwidth = 2 * progdefaults.CWspeed;

		filnbr = progdefaults.CW_fillen;
		switch (progdefaults.CW_fillen) {
			case 0: FIR_FILTER_LEN = 128; break;
			case 1: FIR_FILTER_LEN = 256; break;
			case 2: default: FIR_FILTER_LEN = 512; break;
			case 3: FIR_FILTER_LEN = 1024; break;
		}

		cw_filter->init_bandpass(FIR_FILTER_LEN, FIR_DECIMATE, 1.0*(frequency - bandwidth/2)/samplerate, 1.0*(frequency + bandwidth/2)/samplerate);

		FFTphase = 0;

		REQ(static_cast<void (waterfall::*)(int)>(&waterfall::Bandwidth), wf, (int)bandwidth);
		REQ(static_cast<int (Fl_Counter2::*)(double)>(&Fl_Counter2::value), cntCWbandwidth, (int)bandwidth);
		REQ(static_cast<int (Fl_Counter2::*)(double)>(&Fl_Counter2::value), cntcwsbandwidth, (int)bandwidth);

		pipesize = (22 * samplerate * 12) / (progdefaults.CWspeed * 160);
		if (pipesize < 0) pipesize = 512;
		if (pipesize > MAX_PIPE_SIZE) pipesize = MAX_PIPE_SIZE;

		two_dots = 2 * KWPM / cw_speed;
		cw_noise_spike_threshold = two_dots / 4;
		cw_send_dot_length = KWPM / cw_send_speed;
		cw_send_dash_length = 3 * cw_send_dot_length;

		symbollen = (int)round(samplerate * 1.2 / progdefaults.CWspeed);
		fsymlen = (int)round(samplerate * 1.2 / progdefaults.CWfarnsworth);

		int bfv = (symbollen / FIR_DECIMATE ) / 3;
		if (bfv < 1) bfv = 1;

		bitfilter->setLength(bfv);

if (CW_DEBUG)
{
	printf("\
Statitistics: %d\n\
   dot length:        %ld\n\
   dash length:       %ld\n\
   noise threshold:   %ld\n\
   symbollen:         %d\n\
   fsymlen:           %d\n\
   bit filter length: %d\n\
   frequency:         %f\n\
   bandwidth:         %f\n\
   matched:           %d\n\
   FIR filter length: %d\n",
		++debug_count,
		cw_send_dot_length,
		cw_send_dash_length,
		cw_noise_spike_threshold,
		symbollen,
		fsymlen,
		bfv,
		frequency,
		bandwidth,
		use_matched_filter,
		FIR_FILTER_LEN
	);
}

		phaseacc = 0.0;
		FFTphase = 0.0;
		FFTvalue = 0.0;
		pipeptr = 0;
		clrcount = 0;
		smpl_ctr = 0;

		rx_rep_buf.clear();

		siglevel = 0;

	}
	first_time = false;
}

// sync_parameters()
// Synchronize the dot, dash, end of element, end of character, and end
// of word timings and ranges to new values of Morse speed, or receive tolerance.

void cw::sync_transmit_parameters()
{
//	wpm = usedefaultWPM ? progdefaults.defCWspeed : progdefaults.CWspeed;
	fwpm = progdefaults.CWfarnsworth;

	cw_send_dot_length = KWPM / progdefaults.CWspeed;
	cw_send_dash_length = 3 * cw_send_dot_length;

	nusymbollen = (int)round(samplerate * 1.2 / progdefaults.CWspeed);
	nufsymlen = (int)round(samplerate * 1.2 / fwpm);

	if (symbollen != nusymbollen ||
		nufsymlen != fsymlen ||
		risetime  != progdefaults.CWrisetime ||
		QSKshape  != progdefaults.QSKshape) {
		risetime = progdefaults.CWrisetime;
		QSKshape = progdefaults.QSKshape;
		symbollen = nusymbollen;
		fsymlen = nufsymlen;
		create_edges();
	}
}

void cw::sync_parameters()
{
	sync_transmit_parameters();

	if (use_nanoIO) {
		if (nano_wpm != progdefaults.CWspeed) {
			nano_wpm = progdefaults.CWspeed;
			set_nanoWPM(progdefaults.CWspeed);
		}
		if (nano_d2d != progdefaults.CWdash2dot) {
			nano_d2d = progdefaults.CWdash2dot;
			set_nano_dash2dot(progdefaults.CWdash2dot);
		}
	}

// check if user changed the tracking or the cw default speed
	if ((cwTrack != progdefaults.CWtrack) ||
		(cw_send_speed != progdefaults.CWspeed)) {
		trackingfilter->reset();
		two_dots = 2 * cw_send_dot_length;
		put_cwRcvWPM(cw_send_speed);
	}
	cwTrack = progdefaults.CWtrack;
	cw_send_speed = progdefaults.CWspeed;

// Receive parameters:
	lowerwpm = cw_send_speed - progdefaults.CWrange;
	upperwpm = cw_send_speed + progdefaults.CWrange;
	if (lowerwpm < progdefaults.CWlowerlimit)
		lowerwpm = progdefaults.CWlowerlimit;
	if (upperwpm > progdefaults.CWupperlimit)
		upperwpm = progdefaults.CWupperlimit;
	cw_lower_limit = 2 * KWPM / upperwpm;
	cw_upper_limit = 2 * KWPM / lowerwpm;

	if (cwTrack)
		cw_receive_speed = KWPM / (two_dots / 2);
	else {
		cw_receive_speed = cw_send_speed;
		two_dots = 2 * cw_send_dot_length;
	}

	if (cw_receive_speed > 0)
		cw_receive_dot_length = KWPM / cw_receive_speed;
	else
		cw_receive_dot_length = KWPM / 5;

	cw_receive_dash_length = 3 * cw_receive_dot_length;

	cw_noise_spike_threshold = cw_receive_dot_length / 2;

}


//=======================================================================
// cw_update_tracking()
//=======================================================================

inline void cw::update_tracking(int dur_1, int dur_2)
{
static int min_dot = KWPM / 200;
static int max_dash = 3 * KWPM / 5;
	if ((dur_1 > dur_2) && (dur_1 > 4 * dur_2)) return;
	if ((dur_2 > dur_1) && (dur_2 > 4 * dur_1)) return;
	if (dur_1 < min_dot || dur_2 < min_dot) return;
	if (dur_2 > max_dash || dur_2 > max_dash) return;

	two_dots = trackingfilter->run((dur_1 + dur_2) / 2);

	sync_parameters();
}

void cw::update_Status()
{
	put_MODEstatus("CW %s Rx %d", usedefaultWPM ? "*" : " ", cw_receive_speed);
}

//=======================================================================
//update_syncscope()
//Routine called to update the display on the sync scope display.
//For CW this is an o scope pattern that shows the cw data streacwTrackm.
//=======================================================================
//

void cw::update_syncscope()
{
	if (pipesize < 0 || pipesize > MAX_PIPE_SIZE)
		return;

	for (int i = 0; i < pipesize; i++)
		scopedata[i] = 0.96*pipe[i]+0.02;

	set_scope_xaxis_1(siglevel);

	set_scope(scopedata, pipesize, true);
	scopedata.next(); // change buffers

	clrcount = CLRCOUNT;
	put_cwRcvWPM(cw_receive_speed);
	update_Status();
}

void cw::clear_syncscope()
{
	set_scope_xaxis_1(siglevel);

	set_scope(clearpipe, pipesize, false);
	clrcount = CLRCOUNT;
}

cmplx cw::mixer(cmplx in)
{
	cmplx z (cos(phaseacc), sin(phaseacc));
	z = z * in;

	phaseacc += TWOPI * frequency / samplerate;
	if (phaseacc > TWOPI) phaseacc -= TWOPI;

	return z;
}

/*
bool header = false;
bool keydown = false;
int  data_num = 0;
*/

void cw::decode_stream(double value)
{
	std::string sc;
	std::string somc;
	int attack = 0;
	int decay = 0;

	sc.clear();

	switch (progdefaults.cwrx_attack) {
		case 0: attack = 400; break;//100; break;
		case 1: default: attack = 200; break;//50; break;
		case 2: attack = 100;//25;
	}
	switch (progdefaults.cwrx_decay) {
		case 0: decay = 2000; break;//1000; break;
		case 1: default : decay = 1000; break;//500; break;
		case 2: decay = 500;//250;
	}

	sig_avg = decayavg(sig_avg, 0.5 * value, (value > sig_avg ? attack : decay ));

	if (value < sig_avg) {
		if (value < noise_floor)
			noise_floor = decayavg(noise_floor, value, attack);
		else 
			noise_floor = decayavg(noise_floor, value, decay);
	}
	if (value > sig_avg)  {
		if (value > agc_peak)
			agc_peak = decayavg(agc_peak, value, attack);
		else
			agc_peak = decayavg(agc_peak, value, decay); 
	}

	float norm_noise;
	float norm_sig;
	float norm_value;

	if (agc_peak) {
		norm_value = value / agc_peak;
		norm_noise = noise_floor / agc_peak;
		norm_sig = sig_avg / agc_peak;
	} 	else {
		norm_value = noise_floor;
		norm_noise = noise_floor;
		norm_sig = noise_floor;
	}
	siglevel = norm_sig;
	progdefaults.CWupper = 1.05 * norm_sig;
	progdefaults.CWlower = 0.95 * norm_sig;

	metric = 0.8 * metric;
	if ((noise_floor > 1e-4) && (noise_floor < sig_avg))
		metric += 0.2 * clamp(2.5 * (20*log10(norm_sig / norm_noise)) , 0, 100);

	pipe[pipeptr] = norm_value;
	if (++pipeptr == pipesize) pipeptr = 0;

	if (!progStatus.sqlonoff || metric > progStatus.sldrSquelchValue ) {
// Power detection using hysterisis detector
// upward trend means tone starting
		if ((norm_value > progdefaults.CWupper) && (cw_receive_state != RS_IN_TONE)) {
			handle_event(CW_KEYDOWN_EVENT, sc);
//			keydown = true;
		}
// downward trend means tone stopping
		else if ((norm_value < progdefaults.CWlower) && (cw_receive_state == RS_IN_TONE)) {
			handle_event(CW_KEYUP_EVENT, sc);
//			keydown = false;
		}
	}

/*
FILE *data;
if (!header) {
	data = fopen("data.txt", "w");
	fprintf(data,"N, Noise, Norm, Signal, Key\n");
	header = true;
	data_num = 0;
	fclose(data);
}
if (data_num >= 1024) {
	data = fopen("data.txt", "a");
	fprintf(data, "%d,%f,%f,%f,%d\n", data_num - 1024, norm_noise, norm_sig, norm_value, keydown);
	fclose(data);
}
++data_num;
*/

//	if (handle_event(CW_QUERY_EVENT, sc) == SC_VALID) {
	handle_event(CW_QUERY_EVENT, sc);
	if (!sc.empty()) {
		update_syncscope();
		synchscope = 100;
		if (progdefaults.CWuseSOMdecoding) {
			somc = find_winner(cw_buffer, two_dots);
			if (!somc.empty())
				for (size_t n = 0; n < somc.length(); n++)
					put_rx_char(
						somc[n],
						somc[0] == '<' ? FTextBase::CTRL : FTextBase::RECV);
			cw_ptr = 0;
			memset(cw_buffer, 0, sizeof(cw_buffer));
		} else {
			for (size_t n = 0; n < sc.length(); n++)
				put_rx_char(
					sc[n],
					sc[0] == '<' ? FTextBase::CTRL : FTextBase::RECV);
		}
	} else {
		if (--synchscope == 0) {
			synchscope = 25;
			update_syncscope();
		}
	}

}

void cw::rx_FFTprocess(const double *buf, int len)
{
	if (len <= 0) return;

	int n = 0;
	double fil_in = 0, fil_out = 0, bit_value = 0;

	for (int i = 0; i < len; i++) {
		fil_in = buf[i];
		n = cw_filter->Irun(fil_in, fil_out);
		smpl_ctr++;
		if (n) {
			bit_value = bitfilter->run(abs(fil_out));
			decode_stream(bit_value);
		}
	}
}

static bool cwprocessing = false;

int cw::rx_process(const double *buf, int len)
{
	if (use_paren != progdefaults.CW_use_paren ||
		prosigns != progdefaults.CW_prosigns) {
		use_paren = progdefaults.CW_use_paren;
		prosigns = progdefaults.CW_prosigns;
		morse->init();
	}

	if (first_time) return 0; // wait for initialization to complete

	if (cwprocessing)
		return 0;

	cwprocessing = true;

	reset_rx_filter();

	rx_FFTprocess(buf, len);

	if (!clrcount--) clear_syncscope();

	display_metric(metric);

	if ( (dlgViewer->visible() || progStatus.show_channels ) 
		&& !bHighSpeed && !bHistory )
		viewcw.rx_process(buf, len);

	cwprocessing = false;

	return 0;
}

// ----------------------------------------------------------------------

// Compare two timestamps, and return the difference between them in usecs.

inline int cw::usec_diff(unsigned int earlier, unsigned int later)
{
	return (earlier >= later) ? 0 : (later - earlier);
}


//=======================================================================
// handle_event()
//	high level cw decoder... gets called with keyup, keydown, reset and
//	query commands.
//   Keyup/down influences decoding logic.
//	Reset starts everything out fresh.
//	The query command returns SC_VALID and the character that has
//	been decoded (may be '*',' ' or [a-z,0-9] or a few others)
//	returns decoded chaacer string, or an empty string if decode
//	is not valid.
//=======================================================================

void cw::handle_event(int cw_event, std::string &sc)
{
	static int space_sent = true;	// for word space logic
	static int last_element = 0;	// length of last dot/dash
	int element_usec;		// Time difference in usecs

	sc.clear();

	switch (cw_event) {
// ---------
		case CW_RESET_EVENT:
			sync_parameters();
			cw_receive_state = RS_IDLE;
			cw_rr_current = 0;			// reset decoding pointer
			cw_ptr = 0;
			memset(cw_buffer, 0, sizeof(cw_buffer));
			smpl_ctr = 0;					// reset audio sample counter
			rx_rep_buf.clear();
if (CW_DEBUG) printf("RESET   ");
			return;

// ---------
		case CW_KEYDOWN_EVENT:
// A receive tone start can only happen while we
// are idle, or in the middle of a character.
			if (cw_receive_state == RS_IN_TONE)
				return;
// first tone in idle state reset audio sample counter
			if (cw_receive_state == RS_IDLE) {
				smpl_ctr = 0;
				rx_rep_buf.clear();
				cw_rr_current = 0;
				cw_ptr = 0;
			}
// save the timestamp
			cw_rr_start_timestamp = smpl_ctr;
// Set state to indicate we are inside a tone.
			old_cw_receive_state = cw_receive_state;
			cw_receive_state = RS_IN_TONE;
			return;

// ---------
		case CW_KEYUP_EVENT:
// The receive state is expected to be inside a tone.
			if (cw_receive_state != RS_IN_TONE)
				return;
// Save the current timestamp
			cw_rr_end_timestamp = smpl_ctr;
			element_usec = usec_diff(cw_rr_start_timestamp, cw_rr_end_timestamp);

// make sure our timing values are up to date
			sync_parameters();
// If the tone length is shorter than any noise cancelling
// threshold that has been set, then ignore this tone.
			if (element_usec
				&& (cw_noise_spike_threshold > 0)
				&& (element_usec < cw_noise_spike_threshold)) {
				cw_receive_state = RS_IDLE;
//if (CW_DEBUG) printf("NOISE(%d): %f / %f\n", cw_receive_state, 1.0*element_usec, 1.0*cw_noise_spike_threshold);
				return;
			}
// Set up to track speed on dot-dash or dash-dot pairs for this test to work, we need a dot dash pair or a
// dash dot pair to validate timing from and force the speed tracking in the right direction. This method
// is fundamentally different than the method in the unix cw project. Great ideas come from staring at the
// screen long enough!. Its kind of simple really ... when you have no idea how fast or slow the cw is...
// the only way to get a threshold is by having both code elements and setting the threshold between them
// knowing that one is supposed to be 3 times longer than the other. with straight key code... this gets
// quite variable, but with most faster cw sent with electronic keyers, this is one relationship that is
// quite reliable. Lawrence Glaister (ve7it@shaw.ca)
			if (last_element > 0) {
// check for dot dash sequence (current should be 3 x last)
				if ((element_usec > 2 * last_element) &&
					(element_usec < 4 * last_element)) {
					update_tracking(last_element, element_usec);
				}
// check for dash dot sequence (last should be 3 x current)
				if ((last_element > 2 * element_usec) &&
					(last_element < 4 * element_usec)) {
					update_tracking(element_usec, last_element);
				}
			}
			last_element = element_usec;
// ok... do we have a dit or a dah?
// a dot is anything shorter than 2 dot times
			if (element_usec <= two_dots) {
				rx_rep_buf += CW_DOT_REPRESENTATION;
//if (CW_DEBUG) printf("dot length: %d\n", last_element);
				cw_buffer[cw_ptr++] = (float)last_element;
			} else {
// a dash is anything longer than 2 dot times
//if (CW_DEBUG) printf("dash length: %d\n", last_element);
				rx_rep_buf += CW_DASH_REPRESENTATION;
				cw_buffer[cw_ptr++] = (float)last_element;
			}
// We just added a representation to the receive buffer.
// If it's full, then reset everything as it probably noise
			if (rx_rep_buf.length() > MAX_MORSE_ELEMENTS) {
				cw_receive_state = RS_IDLE;
				cw_rr_current = 0;	// reset decoding pointer
				cw_ptr = 0;
				smpl_ctr = 0;		// reset audio sample counter
				return;
			} else {
// zero terminate representation
//			rx_rep_buf.clear();
				cw_buffer[cw_ptr] = 0.0;
			}

// All is well.  Move to the more normal after-tone state.
			cw_receive_state = RS_AFTER_TONE;
			return;

// ---------
		case CW_QUERY_EVENT:
// this should be called quite often (faster than inter-character gap) It looks after timing
// key up intervals and determining when a character, a word space, or an error char '*' should be returned.
// SC_VALID is returned when there is a printable character. Nothing to do if we are in a tone
			if (cw_receive_state == RS_IN_TONE)
				return;
// compute length of silence so far
			sync_parameters();
			element_usec = usec_diff(cw_rr_end_timestamp, smpl_ctr);
// SHORT time since keyup... nothing to do yet
			if (element_usec < (2 * cw_receive_dot_length))
				return;
// MEDIUM time since keyup... check for character space
// one shot through this code via receive state logic
// FARNSWOTH MOD HERE -->
			if (element_usec >= (2 * cw_receive_dot_length) &&
				element_usec <= (4 * cw_receive_dot_length) &&
				cw_receive_state == RS_AFTER_TONE) {
// Look up the representation
//if (CW_DEBUG) printf("Decode buffer: %s [", rx_rep_buf.c_str());
				sc = morse->rx_lookup(rx_rep_buf);
				if (sc.empty()) {
// invalid decode... let user see error
					sc = (progdefaults.CW_noise == '*' ? "*" :
					progdefaults.CW_noise == '_' ? "_" :
					progdefaults.CW_noise == ' ' ? " " : "");
				}
				rx_rep_buf.clear();
				cw_receive_state = RS_IDLE;
				cw_rr_current = 0;	// reset decoding pointer
				space_sent = false;
				cw_ptr = 0;
//if (CW_DEBUG) printf("%s]\n", sc.c_str());
				return;;
			}
// LONG time since keyup... check for a word space
// FARNSWOTH MOD HERE -->
			if ((element_usec > (4 * cw_receive_dot_length)) && !space_sent) {
				sc = " ";
				space_sent = true;
//if (CW_DEBUG) printf("<SP>\n");
				return;;
			}
			return;

	}

	return;
}

//===========================================================================
// cw transmit routines
// Define the amplitude envelop for key down events (32 samples long)
// this is 1/2 cycle of a raised cosine
//===========================================================================

double keyshape[CWKNUM];
double QSKkeyshape[CWKNUM];

void cw::create_edges()
{
	for (int i = 0; i < CWKNUM; i++) keyshape[i] = 1.0;

	switch (QSKshape) {
		case 1: // blackman
			knum = (int)(risetime * CW_SAMPLERATE / 1000);
			if (knum >= symbollen) knum = symbollen;
			for (int i = 0; i < knum; i++)
				keyshape[i] = (0.42 - 0.50 * cos(M_PI * i/ knum) + 0.08 * cos(2 * M_PI * i / knum));
			break;
		case 0: // hanning
		default:
			knum = (int)(risetime * CW_SAMPLERATE / 1000);
			if (knum >= symbollen) knum = symbollen;
			for (int i = 0; i < knum; i++)
				keyshape[i] = 0.5 * (1.0 - cos (M_PI * i / knum));
	}

	for (int i = 0; i < CWKNUM; i++) QSKkeyshape[i] = 1.0;

	switch (QSKshape) {
		case 1: // blackman
			qnum = (int)(progdefaults.QSKrisetime * CW_SAMPLERATE / 1000);
			if (qnum >= symbollen) qnum = symbollen;
			for (int i = 0; i < qnum; i++)
				QSKkeyshape[i] = (0.42 - 0.50 * cos(M_PI * i/ qnum) + 0.08 * cos(2 * M_PI * i / qnum));
			break;
		case 0: // hanning
		default:
			qnum = (int)(progdefaults.QSKrisetime * CW_SAMPLERATE / 1000);
			if (qnum >= symbollen) qnum = symbollen;
			for (int i = 0; i < qnum; i++)
				QSKkeyshape[i] = 0.5 * (1.0 - cos (M_PI * i / qnum));
	}
}

inline double cw::nco(double freq)
{
	phaseacc += 2.0 * M_PI * freq / samplerate;
	if (phaseacc > TWOPI) phaseacc -= TWOPI;
	return sin(phaseacc);
}

inline double cw::qsknco()
{
	double amp;
	amp = sin(qskphase);
	qskphase += TWOPI * progdefaults.QSKfrequency / samplerate;
	if (qskphase > TWOPI) qskphase -= TWOPI;
	return amp;
}

//=====================================================================
// send_symbol()
// Sends a part of a morse character (one dot duration) of either
// sound at the correct freq or silence. Rise and fall time is controlled
// with a raised cosine shape.
//
// Left channel contains the shaped A2 CW waveform
// Right channel contains a square wave signal that is used
// to trigger a qsk switch.  Right channel has pre and post timings for
// proper switching of the qsk switch before and after the A2 element.
// If the Pre + Post timing exceeds the interelement spacing then the
// Pre and / or Post is only applied at the beginning and end of the
// character.
//=======================================================================

bool first_char = true;

enum {START, FIRST, MID, LAST, SPACE};

void cw::send_symbol(int bit, int len, int state)
{
	double qsk_amp = progdefaults.QSK ? progdefaults.QSKamp : 0.0;
	double xmt_freq = get_txfreq_woffset();

	if (CW_KEYLINE_isopen || 
		progdefaults.CW_KEYLINE_on_cat_port ||
		progdefaults.CW_KEYLINE_on_ptt_port)
		xmt_freq = progdefaults.CWsweetspot;

	sync_transmit_parameters();
	acc_symbols += len;

	memset(outbuf, 0, OUTBUFSIZE*sizeof(*outbuf));
	memset(qskbuf, 0, OUTBUFSIZE*sizeof(*qskbuf));

	if (bit == 1) { // keydown
		for (int n = 0; n < len; n++) {
			outbuf[n] = nco(xmt_freq);
			if (n < knum) outbuf[n] *= keyshape[n];
			if (len - n < knum) outbuf[n] *= keyshape[len - n];
			qskbuf[n] = qsk_amp * qsknco();
		}
	} else { // keyup
		for (int n = 0; n < len; n++) {
			outbuf[n] = 0;
			if (progdefaults.QSK) {
				qskbuf[n] = 0;
				if (state == START || state == FIRST) {
					qskbuf[n] = 0;
					if (n > len - kpre) {
						qskbuf[n] = qsk_amp * qsknco();
						if (n < len - kpre + qnum)
							qskbuf[n] *= QSKkeyshape[n - (len - kpre)];
					}
				} else if (state == MID) {
					qskbuf[n] = qsk_amp * qsknco();
					if (len > kpre + kpost) {
						if (n < kpost)
							qskbuf[n] *= QSKkeyshape[kpost - n];
						else if (n > len - kpre)
							qskbuf[n] *= QSKkeyshape[n - (len - kpre)];
						else qskbuf[n] = 0;
					}
				} else if (state == LAST) {
					qskbuf[n] = qsk_amp * qsknco();
					if (n > kpost - qnum)
						qskbuf[n] *= QSKkeyshape[kpost - n];
					if (n >= kpost) qskbuf[n] = 0;
				} else { // state == SPACE
					qskbuf[n] = 0;
				}
			}
		}
	}

	if (progdefaults.QSK)
		ModulateStereo(outbuf, qskbuf, len);
	else
		ModulateXmtr(outbuf, len);

}

//=====================================================================
// send_ch()
// sends a morse character and the space afterwards
//=======================================================================
void cw::send_ch(int ch)
{
	std::string code;

	float kfactor = CW_SAMPLERATE / 1000.0;
	float tc = 1200.0 / progdefaults.CWspeed;
	float ta = 0.0;
	float tch = 3 * tc, twd = 4 * tc;
	int   stdwpm = progdefaults.CWspeed;

	if (progdefaults.CWusefarnsworth && (stdwpm > progdefaults.CWfarnsworth)) {
		ta = 60000.0 / progdefaults.CWfarnsworth - 37200.0 / progdefaults.CWspeed;
		tch = 3 * ta / 19;
		twd = 4 * ta / 19;
		stdwpm = progdefaults.CWfarnsworth;
	}
	if (progdefaults.CWusewordsworth && (stdwpm > progdefaults.CWwordsworth)) {
		twd += (50.0 * 1200.0 / progdefaults.CWwordsworth - 50.0 * 1200.0 / stdwpm);
	}

	tc *= kfactor;
	tch *= kfactor;
	twd *= kfactor;

	sync_parameters();

	if (progdefaults.CWpre < progdefaults.QSKrisetime)
		kpre = progdefaults.QSKrisetime * kfactor;
	else
		kpre = progdefaults.CWpre * kfactor;

	if (progdefaults.CWpost < progdefaults.QSKrisetime)
		kpost = progdefaults.QSKrisetime * kfactor;
	else
		kpost = progdefaults.CWpost * kfactor;

	if ((ch == ' ') || (ch == '\n')) {
		while (twd > 0) {
			send_symbol(0, (twd < 4096 ? twd : 4096), SPACE);
			twd -= 4096;
		}
		put_echo_char(progdefaults.rx_lowercase ? tolower(ch) : ch);
		return;
	}

	code = morse->tx_lookup(ch);

	if (!code.length()) {
		return;
	}

	float w = (progdefaults.CWdash2dot + 1) / (progdefaults.CWdash2dot -1);
	float weight = progdefaults.CWweight;

	int elements = code.length();

	if (kpre)
		send_symbol(
			0,
			(first_char ? kpre :
				(kpre < 3 * tc - kpost) ? kpre : 
					3 * tc ),
			(first_char ? START : FIRST));

	for (int n = 0; n < elements; n++) {
		send_symbol(1, 
					(code[n] == '-' ? (w + 1) : (w - 1)) * (1 + weight) * symbollen,
					MID);
		send_symbol(0,
					((n < elements - 1) ? tc :
						(kpost + kpre < 3 * tc) ? tch - kpre:
							tch) * (1 - weight),
					(n < elements - 1 ? MID : LAST) );
	}

	if (ch != -1) {
		std::string prtstr = morse->tx_print();
		for (size_t n = 0; n < prtstr.length(); n++)
			put_echo_char(
				prtstr[n],
				prtstr[0] == '<' ? FTextBase::CTRL : FTextBase::XMIT);
	}
}

//=====================================================================
// cw_txprocess()
// Read characters from screen and send them out the sound card.
// This is called repeatedly from a thread during tx.
//=======================================================================
// TCI keyer (CW CAT keying "TCI"): the radio's keyer times the Morse. fldigi
// sends the text with CW_MACROS one word ahead of what the radio is keying
// and paces only its echo, by each character's Morse length at fldigi's WPM.
// Runs on the transmit thread only.
static struct {
	std::string pending;	// read from the transmit text, not sent yet
	std::string keyed;	// sent, not echoed yet: what the radio still has to key
	std::string gap;	// the word gap a send left out: echoed and waited for once keyed is empty
	bool etx;		// end of the over requested
	bool started;		// the over's first step has run
	bool bypass_reported;	// the "not used" line was shown this over
} tci_keyer;

static cMorse *tci_morse = 0;

// Text taken in per step at most. CW's QSK test mode never runs out of
// characters, and a run with no space never makes a word.
static const size_t TCI_KEYER_MAX_PENDING = 200;

static void tci_keyer_reset()
{
	tci_keyer.pending.clear();
	tci_keyer.keyed.clear();
	tci_keyer.gap.clear();
	tci_keyer.etx = false;
	tci_keyer.started = false;
	tci_keyer.bypass_reported = false;
}

static bool tci_keyer_in_use()
{
	return progdefaults.use_TCIkeying && !progdefaults.use_FLRIGkeying &&
	       !progStatus.WK_online && !use_nanoIO;
}

static bool tci_is_space(char c)
{
	return c == ' ' || c == '\n' || c == '\r' || c == '\t';
}

// Index of the first space after the last whole word in s, or 0 if no word
// has ended yet.
static size_t tci_last_word_end(const std::string &s)
{
	size_t end = 0;
	for (size_t i = 1; i < s.size(); i++)
		if (tci_is_space(s[i]) && !tci_is_space(s[i - 1]))
			end = i;
	return end;
}

// True when splitting s now would send a whole word and its gap.
static bool tci_word_ready(const std::string &s)
{
	return tci_cw_split(s, false).send.find_first_of(" \n\r\t") != std::string::npos;
}

static void tci_keyer_report(const std::string &msg)
{
	LOG(debug::ERROR_LEVEL, debug::LOG_RIGCONTROL, "%s", msg.c_str());
	put_status(msg.c_str(), 10.0);
	REQ(&FTextBase::addstr, ReceiveText, msg + "\n", FTextBase::CTRL);
}

bool tci_cw_keyer_active()
{
	return active_modem && active_modem->get_mode() == MODE_CW && tci_keyer_in_use();
}

static bool tci_keyer_keyed = false;		// trx thread only
static bool tci_keyer_audio_reported = false;

void tci_cw_keyer_keydown(bool tx)
{
	tci_keyer_keyed = tx && tci_cw_keyer_active();
	tci_keyer_audio_reported = false;
	if (tci_keyer_keyed)
		LOG(debug::INFO_LEVEL, debug::LOG_RIGCONTROL,
		    "TCI keyer: no TRX for this over, the server's keyer keys the radio");
}

bool tci_cw_keyer_over()
{
	return tci_keyer_keyed;
}

void tci_cw_keyer_audio_dropped()
{
	if (tci_keyer_audio_reported) return;
	tci_keyer_audio_reported = true;
	tci_keyer_report("TCI keyer: transmit audio not sent (pretone, RSID, CW ID): "
	                 "the TCI keyer sends text only");
}

// false = no TCI connection: nothing was sent. The line names the text and
// everything read after it, which the over then drops.
static bool tci_keyer_send(const std::string &text)
{
	if (text.empty()) return true;
	char head[32];
	snprintf(head, sizeof(head), "CW_MACROS:%d,", tci_receiver());
	std::string cmd = head + tci_cw_encode(text, progdefaults.CW_prosigns) + ";";
	if (!tci_send_checked(cmd)) {
		tci_keyer_report("TCI keyer: not connected to a TCI server, CW not sent: " +
		                 text + tci_keyer.pending);
		return false;
	}
	tci_keyer.keyed += text;
	return true;
}

// Sends what is ready. A word goes out with its gap once the next word has
// begun; if the radio is about to run out first, the word goes without the
// gap, and nothing more is sent until it is keyed and the gap has passed.
static bool tci_keyer_feed()
{
	std::string &p = tci_keyer.pending;
	if (!tci_keyer.gap.empty())
		return true;
	if (tci_keyer.etx) {
		std::string out = tci_cw_split(p, true).send;
		p.clear();
		return tci_keyer_send(out);
	}
	if (tci_word_ready(p)) {
		tci_cw_split_result r = tci_cw_split(p, false);
		p = r.keep;
		return tci_keyer_send(r.send);
	}
	if (tci_keyer.keyed.size() > 1)
		return true;
	size_t end = tci_last_word_end(p);
	if (end == 0) {
		if (p.size() < TCI_KEYER_MAX_PENDING)
			return true;
		tci_cw_split_result r = tci_cw_split(p, false);
		p = r.keep;
		return tci_keyer_send(r.send);
	}
	size_t rest = end;
	while (rest < p.size() && tci_is_space(p[rest]))
		rest++;
	std::string out = tci_cw_split(p.substr(0, end), true).send;
	tci_keyer.gap = p.substr(end, rest - end);
	p.erase(0, rest);
	return tci_keyer_send(out);
}

// fldigi's CW WPM as last agreed with the server (sent by fldigi or reported
// by the server); 0 = not yet. Any other fldigi WPM is the operator's change.
static std::atomic<int> tci_keyer_wpm(0);

// Sends the operator's WPM change, then reads the server's speed, which fldigi
// follows (tci_cw_keyer_speed_report). The first over only reads. TCI 2.1
// allows 1..60 WPM for CW_MACROS_SPEED.
static void tci_keyer_sync_speed(bool over_start)
{
	int wpm = static_cast<int>(lround(progdefaults.CWspeed));
	int agreed = tci_keyer_wpm.load();
	if (agreed == 0 || wpm == agreed) {
		if (agreed == 0)
			tci_keyer_wpm.store(wpm);
		if (over_start)
			tci_send_checked("CW_MACROS_SPEED;");
		return;
	}
	tci_keyer_wpm.store(wpm);
	if (wpm < 1 || wpm > 60) {
		char msg[96];
		snprintf(msg, sizeof(msg), "TCI keyer: %d WPM is outside TCI 2.1's 1-60, speed not sent", wpm);
		tci_keyer_report(msg);
		return;
	}
	char cmd[32];
	snprintf(cmd, sizeof(cmd), "CW_MACROS_SPEED:%d;", wpm);
	if (tci_send_checked(cmd))
		tci_send_checked("CW_MACROS_SPEED;");
}

// Main thread. CWspeed is set before the agreed value, so the keyer never
// sees the old WPM as a change and sends it back.
static void tci_keyer_apply_speed(void *arg)
{
	int wpm = static_cast<int>(reinterpret_cast<intptr_t>(arg));
	if (!tci_keyer_in_use())
		return;
	if (static_cast<int>(lround(progdefaults.CWspeed)) != wpm) {
		progdefaults.CWspeed = wpm;
		tci_keyer_wpm.store(wpm);
		set_CWwpm();
		sync_cw_parameters();
		char msg[64];
		snprintf(msg, sizeof(msg), "TCI keyer: CW speed %d WPM from the TCI server", wpm);
		LOG(debug::INFO_LEVEL, debug::LOG_RIGCONTROL, "%s", msg);
		put_status(msg, 5.0);
	} else
		tci_keyer_wpm.store(wpm);
}

void tci_cw_keyer_speed_report(int wpm)
{
	Fl::awake(tci_keyer_apply_speed, reinterpret_cast<void *>(static_cast<intptr_t>(wpm)));
}

// "TCI" is ticked but flrig, WinKeyer or nanoIO keying comes first in
// tx_process(): one line per over, so the radio's idle keyer is explained.
static void tci_keyer_bypassed()
{
	if (tci_keyer.bypass_reported)
		return;
	tci_keyer.bypass_reported = true;
	const char *other = progdefaults.use_FLRIGkeying ? "flrig DTR/RTS keying" :
	                    progStatus.WK_online ? "WinKeyer" : "nanoIO";
	tci_keyer_report(std::string("TCI keyer not used: ") + other + " is on and keys this over");
}

// Stops the radio's keyer while it still has text from this over: AetherSDR's
// CW_MACROS_STOP clears every client's CW text, so it is not sent otherwise.
static void tci_keyer_stop()
{
	if (tci_keyer.keyed.empty())
		return;
	if (tci_send_checked("CW_MACROS_STOP;"))
		LOG(debug::INFO_LEVEL, debug::LOG_RIGCONTROL, "TCI keyer: stopped, CW_MACROS_STOP sent");
	else
		tci_keyer_report("TCI keyer: not connected to a TCI server, CW_MACROS_STOP not sent");
}

void tci_cw_keyer_tx_end()
{
	if (!tci_keyer_keyed)
		return;
	tci_keyer_stop();
	tci_keyer_reset();
}

// Waits in 10 ms slices, so Esc or an abort reaches the radio at once.
static void tci_keyer_wait(int ms, const bool &stopflag)
{
	for (int t = 0; t < ms && !stopflag && trx_state == STATE_TX; t += 10)
		MilliSleep(ms - t < 10 ? ms - t : 10);
}

static double tci_keyer_unit_ms()
{
	return 1200.0 / (progdefaults.CWspeed > 5 ? progdefaults.CWspeed : 5);
}

// The word gap after a word sent without it. The radio keys about 0.19-0.25 s
// behind this echo (AetherSDR with a FLEX-8400, 2026-12-15). Text sent 7 units
// after the last element (3 in the letter's length, 4 here), and never sooner
// than 0.3 s, finds the radio stopped, so it pauses instead of joining words.
static void tci_keyer_echo_gap(const bool &stopflag)
{
	for (size_t i = 0; i < tci_keyer.gap.size(); i++)
		put_echo_char(static_cast<unsigned char>(tci_keyer.gap[i]));
	double unit = tci_keyer_unit_ms();
	double ms = 4 * unit > 300 - 3 * unit ? 4 * unit : 300 - 3 * unit;
	tci_keyer_wait(static_cast<int>(ms), stopflag);
	tci_keyer.gap.clear();
}

// Erases the last character of s: a whole UTF-8 sequence, or the CR LF that a
// typed newline reads as.
static void tci_erase_last(std::string &s)
{
	size_t i = s.size() - 1;
	while (i > 0 && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80)
		i--;
	if (s[i] == '\n' && i > 0 && s[i - 1] == '\r')
		i--;
	s.erase(i);
}

// Backspace takes back the last character fldigi read. That works while the
// character still waits here; once it is sent, the radio has it.
static void tci_keyer_backspace()
{
	if (!tci_keyer.pending.empty())
		tci_erase_last(tci_keyer.pending);
	else if (!tci_keyer.gap.empty())
		tci_erase_last(tci_keyer.gap);
	else
		tci_keyer_report("TCI keyer: Backspace too late, the radio already has that text");
}

// One step of a TCI-keyed over: take in text while the radio is on its last
// word, send what is ready, then echo one character and wait its Morse length.
static int tci_keyer_tx_process(bool &stopflag)
{
	if (stopflag) {
		stopflag = false;
		tci_keyer_stop();
		tci_keyer_reset();
		put_echo_char('\n');
		return -1;
	}

	tci_keyer_sync_speed(!tci_keyer.started);
	tci_keyer.started = true;

	while (!tci_keyer.etx &&
	       tci_keyer.keyed.find_first_of(" \n\r\t") == std::string::npos &&
	       tci_keyer.pending.size() < TCI_KEYER_MAX_PENDING &&
	       !tci_word_ready(tci_keyer.pending)) {
		int c = get_tx_char();
		if (c == GET_TX_CHAR_ETX)
			tci_keyer.etx = true;
		else if (c < 0)
			break;
		else if (c == '\b')
			tci_keyer_backspace();
		else if ((c < 0x20 && !tci_is_space(static_cast<char>(c))) || c == 0x7F) {
			char msg[64];
			snprintf(msg, sizeof(msg), "TCI keyer: control character 0x%02X not sent", c);
			tci_keyer_report(msg);
		} else
			tci_keyer.pending += static_cast<char>(c);
	}

	if (!tci_keyer_feed()) {
		tci_keyer_reset();
		put_echo_char('\n');
		return -1;
	}

	if (tci_keyer.keyed.empty()) {
		if (!tci_keyer.gap.empty()) {
			tci_keyer_echo_gap(stopflag);
			return 0;
		}
		if (tci_keyer.etx) {
			tci_keyer_reset();
			put_echo_char('\n');
			return -1;
		}
		Fl::awake();
		MilliSleep(50);
		return 0;
	}

	if (!tci_morse) tci_morse = new cMorse;
	char c = tci_keyer.keyed[0];
	tci_keyer.keyed.erase(0, 1);
	put_echo_char(static_cast<unsigned char>(c));
	int units = tci_morse->tx_length(tci_is_space(c) ? ' ' : toupper(static_cast<unsigned char>(c)));
	tci_keyer_wait(units > 0 ? static_cast<int>(units * tci_keyer_unit_ms()) : 0, stopflag);
	return 0;
}

int cw::tx_process()
{
	if (tci_keyer_in_use())
		return tci_keyer_tx_process(stopflag);
	if (progdefaults.use_TCIkeying)
		tci_keyer_bypassed();

	int c = get_tx_char();
	if (c == GET_TX_CHAR_NODATA) {
		if (stopflag) {
			stopflag = false;
			put_echo_char('\n');
			first_char = true;
			return -1;
		}
		Fl::awake();
		MilliSleep(50);
		return 0;
	}

	if (progdefaults.use_FLRIGkeying) {
		if (c == GET_TX_CHAR_ETX || stopflag) {
			stopflag = false;
			put_echo_char('\n');
			return -1;
		}
		flrig_cwio_send(c);
		put_echo_char(c);
		return 0;
	}

	if (progStatus.WK_online) {
		if (c == GET_TX_CHAR_ETX || stopflag) {
			stopflag = false;
			put_echo_char('\n');
			return -1;
		}
		if (WK_send_char(c)) {
			put_echo_char('\n');
			return -1; // WinKeyer problem
		}
		return 0;
	}

	if (use_nanoIO) {
		if (c == GET_TX_CHAR_ETX || stopflag) {
			stopflag = false;
			put_echo_char('\n');
			return -1;
		}
		nano_send_char(c);
		put_echo_char(c);
		return 0;
	}

	if (progdefaults.use_ELCTkeying || progdefaults.use_KNWDkeying) {
		if (c == GET_TX_CHAR_ETX || stopflag) {
			stopflag = false;
			put_echo_char('\n');
			return -1;
		}
		KYkeyer_send_char(c);
		put_echo_char(c);
		return 0;
	}

	if (progdefaults.use_ICOMkeying) {
		if (c == GET_TX_CHAR_ETX || stopflag) {
			stopflag = false;
			put_echo_char('\n');
			return -1;
		}
		ICOMkeyer_send_char(c);
		put_echo_char(c);
		return 0;
	}

	if (progdefaults.use_YAESUkeying) {
		if (c == GET_TX_CHAR_ETX || stopflag) {
			stopflag = false;
			put_echo_char('\n');
			return -1;
		}
		FTkeyer_send_char(c);
		put_echo_char(c);
		return 0;
	}

	if (c == GET_TX_CHAR_ETX || stopflag) {
		stopflag = false;
		put_echo_char('\n');
		first_char = true;
		return -1;
	}

	acc_symbols = 0;

	if (CW_KEYLINE_isopen ||
		progdefaults.CW_KEYLINE_on_cat_port ||
		progdefaults.CW_KEYLINE_on_ptt_port)
		send_CW(c);

#if USE_LIBGPIOD
	if (progdefaults.gpio_cw_line != -1)
		send_gpio_CW(c);
#endif
	send_ch(c);

	first_char = false;

	char_samples = acc_symbols;

	return 0;
}

void cw::incWPM()
{

	if (usedefaultWPM) return;
	if (progdefaults.CWspeed < progdefaults.CWupperlimit) {
		progdefaults.CWspeed++;
		sync_parameters();
		set_CWwpm();
		update_Status();
	}
}

void cw::decWPM()
{

	if (usedefaultWPM) return;
	if (progdefaults.CWspeed > progdefaults.CWlowerlimit) {
		progdefaults.CWspeed--;
		set_CWwpm();
		sync_parameters();
		update_Status();
	}
}

void cw::toggleWPM()
{
	usedefaultWPM = !usedefaultWPM;
	if (usedefaultWPM) {
		wpm = progdefaults.CWspeed;
		progdefaults.CWspeed = progdefaults.defCWspeed;
	} else {
		progdefaults.CWspeed = wpm;
	}
	sync_parameters();
	update_Status();
}

// ---------------------------------------------------------------------
// CW output on DTR/RTS signal lines
//----------------------------------------------------------------------

Cserial CW_KEYLINE_serial;
bool CW_KEYLINE_isopen = false;

int open_CW_KEYLINE()
{
	CW_KEYLINE_serial.Device(progdefaults.CW_KEYLINE_serial_port_name);
	CW_KEYLINE_serial.Baud(progdefaults.BaudRate(9));
	CW_KEYLINE_serial.RTS(false);
	CW_KEYLINE_serial.DTR(false);
	CW_KEYLINE_serial.RTSptt(false);
	CW_KEYLINE_serial.DTRptt(false);
	CW_KEYLINE_serial.RestoreTIO(true);
	CW_KEYLINE_serial.RTSCTS(false);
	CW_KEYLINE_serial.Stopbits(1);

	LOG_DEBUG("\n\
CW Keyline Serial port parameters:\n\
device	 : %s\n\
baudrate   : %d\n\
stopbits   : %d\n\
initial rts: %+d\n\
initial dtr: %+d\n\
restore tio: %c\n\
flowcontrol: %c\n",
		CW_KEYLINE_serial.Device().c_str(),
		CW_KEYLINE_serial.Baud(),
		CW_KEYLINE_serial.Stopbits(),
		(CW_KEYLINE_serial.RTS() ? +12 : -12),
		(CW_KEYLINE_serial.DTR() ? +12 : -12),
		(CW_KEYLINE_serial.RestoreTIO() ? 'T' : 'F'),
		(CW_KEYLINE_serial.RTSCTS() ? 'T' : 'F')
	);

	if (CW_KEYLINE_serial.OpenPort() == false) {
		LOG_ERROR("Cannot open serial port %s", CW_KEYLINE_serial.Device().c_str());
		CW_KEYLINE_isopen = false;
		return 0;
	}
	CW_KEYLINE_isopen = true;
	return 1;
}

void close_CW_KEYLINE()
{
	CW_KEYLINE_serial.ClosePort();
	CW_KEYLINE_isopen = false;
}

//----------------------------------------------------------------------
#include <queue>

static pthread_t       cwio_pthread;
static pthread_cond_t  cwio_cond;
static pthread_mutex_t cwio_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t fifo_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t        cwio_ptt_mutex = PTHREAD_MUTEX_INITIALIZER;

static bool cwio_thread_running   = false;
static bool cwio_terminate_flag   = false;
static bool cwio_calibrate_flag   = false;

//----------------------------------------------------------------------

static int cwio_ch;
static cMorse *cwio_morse = 0;
static std::queue<int> fifo;
static std::string cwio_prosigns;

//----------------------------------------------------------------------
// CW output using flrig cwio calls
//----------------------------------------------------------------------
static char lastcwiochar = 0;
void flrig_cwio_send(char c)
{
	if (cwio_morse == 0) {
		cwio_morse = new cMorse;
		cwio_morse->init();
	}
	std::string s = " ";
	s[0] = c;
	flrig_cwio_send_text(s);

	if (c == '[' || c == ']') {
		MilliSleep(50);
		return;
	}

	int tc = 1200 / progdefaults.CWspeed;
	if (progdefaults.CWusefarnsworth && (progdefaults.CWspeed > progdefaults.CWfarnsworth))
		tc = 1200 / progdefaults.CWfarnsworth;

	if (c == ' ') {
		if (lastcwiochar == ' ') {
			tc *= 7;
			if (progdefaults.CWusewordsworth && 
				((progdefaults.CWusefarnsworth ? progdefaults.CWfarnsworth : progdefaults.CWspeed) 
				  > progdefaults.CWwordsworth) )
				tc += (50.0 * 1200 / progdefaults.CWwordsworth - 50.0 * 1200 / 
				(progdefaults.CWusefarnsworth ? progdefaults.CWfarnsworth : progdefaults.CWspeed) );
		}
		else
		tc *= 5;
	} else
		tc *= (cwio_morse->tx_length(c));

	lastcwiochar = c;

	MilliSleep(tc > 100 ? (tc - 50) : tc);
}

//----------------------------------------------------------------------

void cwio_key(int on)
{
	if (CW_KEYLINE_isopen ||
		progdefaults.CW_KEYLINE_on_cat_port ||
		progdefaults.CW_KEYLINE_on_ptt_port) {
		Cserial *ser = &CW_KEYLINE_serial;
		if (progdefaults.CW_KEYLINE_on_cat_port)
			ser = &rigio;
		else if (progdefaults.CW_KEYLINE_on_ptt_port)
			ser = &push2talk->serPort;
		switch (progdefaults.CW_KEYLINE) {
			case 0: break;
			case 1: ser->SetRTS(on); break;
			case 2: ser->SetDTR(on); break;
		}
	}
}

void cwio_ptt(int on)
{
	if (CW_KEYLINE_isopen ||
		progdefaults.CW_KEYLINE_on_cat_port ||
		progdefaults.CW_KEYLINE_on_ptt_port) {
		Cserial *ser = &CW_KEYLINE_serial;
		if (progdefaults.CW_KEYLINE_on_cat_port)
			ser = &rigio;
		else if (progdefaults.CW_KEYLINE_on_ptt_port)
			ser = &push2talk->serPort;
		switch (progdefaults.PTT_KEYLINE) {
			case 0: break;
			case 1: ser->SetRTS(on); break;
			case 2: ser->SetDTR(on); break;
		}
	}
}

// return accurate time of day in secs

double cwio_now()
{
	static struct timespec tp;

#if HAVE_CLOCK_GETTIME
	clock_gettime(CLOCK_MONOTONIC, &tp); 
#elif defined(__WIN32__)
	DWORD msec = GetTickCount();
	return 1.0 * msec;
	tp.tv_sec = msec / 1000;
	tp.tv_nsec = (msec % 1000) * 1000000;
#elif defined(__APPLE__)
	static mach_timebase_info_data_t info = { 0, 0 };
	if (unlikely(info.denom == 0))
		mach_timebase_info(&info);
	uint64_t t = mach_absolute_time() * info.numer / info.denom;
	tp.tv_sec = t / 1000000000;
	tp.tv_nsec = t % 1000000000;
#endif
	return 1.0 * tp.tv_sec + tp.tv_nsec * 1e-9;

}

// set DTR/RTS to bit value for msecs duration

//#define CW_TTEST
#ifdef CW_TTEST
static FILE *cwio_test = 0;
#endif

void cwio_bit(int bit, double msecs)
{
//std::cout << bit << " : " << msecs << std::endl;
#ifdef CW_TTEST
	if (!cwio_test) cwio_test = fopen("cwio_test.txt", "a");
#endif
	static double secs;
	static struct timespec tv = { 0, 1000000L};
	static double end1 = 0;
	static double end2 = 0;
	static double t1 = 0;
#ifdef CW_TTEST
	static double t2 = 0;
#endif
	static double t3 = 0;
	static double t4 = 0;
	int loop1 = 0;
	int loop2 = 0;
	int n1 = msecs * 1e3;

	secs = msecs * 1e-3;

#ifdef __WIN32__
	timeBeginPeriod(1);
#endif

	t1 = cwio_now();

	end2 = t1 + secs - 0.00001;

	cwio_key(bit);

#ifdef CW_TTEST
	t2 = t3 = cwio_now();
#else
	t3 = cwio_now();
#endif
	end1 = end2 - 0.005;

	while (t3 < end1 && (++loop1 < n1)) {
		nano_sleep(&tv, NULL);
		t3 = cwio_now();
	}

	t4 = t3;
	while (t4 <= end2) {
		loop2++;
		t4 = cwio_now();
	}

#ifdef __WIN32__
	timeEndPeriod(1);
#endif

#ifdef CW_TTEST
	if (cwio_test)
		fprintf(cwio_test, "%d, %d, %d, %6f, %6f, %6f, %6f, %6f, %6f, %6f\n",
			bit, loop1, loop2,
			secs * 1e3,
			(t2 - t1)*1e3,
			(t3 - t1)*1e3,
			(t3 - end1) * 1e3,
			(t4 - t1)*1e3,
			(t4 - end2) * 1e3,
			(t4 - t1 - secs)*1e3);
#endif
}

void send_cwio(int c)
{
	if (c == GET_TX_CHAR_NODATA || c == 0x0d) {
		return;
	}

	float tc = 1200.0 / progdefaults.CWspeed;
	if (tc <= 0) tc = 1;
	float ta = 0.0;
	float tch = 3 * tc, twd = 4 * tc;
	int   stdwpm = progdefaults.CWspeed;

	if (progdefaults.CWusefarnsworth && (stdwpm > progdefaults.CWfarnsworth)) {
		ta = 60000.0 / progdefaults.CWfarnsworth - 37200.0 / progdefaults.CWspeed;
		tch = 3 * ta / 19;
		twd = 4 * ta / 19;
		stdwpm = progdefaults.CWfarnsworth;
	}
	if (progdefaults.CWusewordsworth && (stdwpm > progdefaults.CWwordsworth)) {
		twd += (50.0 * 1200.0 / progdefaults.CWwordsworth - 50.0 * 1200.0 / stdwpm);
	}

	if (c == 0x0a) c = ' ';

	if (c == ' ') {
		cwio_bit(0, twd);
		return;
	}

	std::string code;
	code = cwio_morse->tx_lookup(c);
	if (!code.length()) {
		return;
	}

	double xcvr_corr = progdefaults.CWkeycomp;
	if (xcvr_corr < -tc / 2) xcvr_corr = - tc / 2;
	else if (xcvr_corr > tc / 2) xcvr_corr = tc / 2;

	guard_lock lk(&cwio_ptt_mutex);

	double weight = progdefaults.CWweight;

	for (size_t n = 0; n < code.length(); n++) {
		if (code[n] == '.') {
			cwio_bit(1, tc * (1 + weight) + xcvr_corr);
		} else {
			cwio_bit(1, 3*tc * (1 + weight) + xcvr_corr);
		}
		if (n < code.length() -1) {
			cwio_bit(0, tc * (1 - weight) - xcvr_corr);
		} else {
			cwio_bit(0, tch - tc * weight - xcvr_corr);
		}
	}

}

unsigned long start_time = 0L;
unsigned long end_time = 0L;
int testwpm = 20;

void cwio_calibrate_finished(void *)
{
	double ratio = 60000.0 / (end_time - start_time);
	btn_cw_dtr_calibrate->value(0);

	static char result[100];
	snprintf(result, sizeof(result), "Time: %0.4f secs, %%error: %0.2f",
		(end_time - start_time) / 1000.0,
		100.0 * (1-ratio));
	LOG_INFO("\n%s\n", result);
	cwio_test_result->value(result);
	cwio_test_result->redraw();
}

void cwio_calibrate()
{
	std::string paris = "PARIS "; 
	bool farnsworth = progdefaults.CWusefarnsworth;
	bool wordsworth = progdefaults.CWusewordsworth;
	progdefaults.CWusefarnsworth = false;
	progdefaults.CWusewordsworth = false;

	guard_lock lk(&fifo_mutex);

	start_time = zmsec();
	for (int i = 0; i < progdefaults.CWspeed; i++)
		for (size_t n = 0; n < paris.length(); n++)
			send_cwio(paris[n]);
	end_time = zmsec();

	progdefaults.CWusefarnsworth = farnsworth;
	progdefaults.CWusewordsworth = wordsworth;

	Fl::awake(cwio_calibrate_finished);
}

static void * cwio_loop(void *args)
{
	SET_THREAD_ID(CWIO_TID);

	cwio_thread_running   = true;
	cwio_terminate_flag   = false;

	while(1) {
		pthread_mutex_lock(&cwio_mutex);
		pthread_cond_wait(&cwio_cond, &cwio_mutex);
		pthread_mutex_unlock(&cwio_mutex);

		if (cwio_terminate_flag)
			break;
		if (cwio_calibrate_flag) {
			cwio_calibrate();
			cwio_calibrate_flag = false;
		}
		while (!fifo.empty()) {
			{
				guard_lock lk(&fifo_mutex);
				cwio_ch = fifo.front();
				fifo.pop();
			}
			send_cwio(cwio_ch);
		}
	}
	return (void *)0;
}

void calibrate_cwio()
{
	if (!cwio_thread_running)
		start_cwio_thread();

	if (cwio_morse == 0) {
		cwio_morse = new cMorse;
		cwio_morse->init();
	}

	cwio_calibrate_flag = true;
	pthread_cond_signal(&cwio_cond);
}

void stop_cwio_thread(void)
{
	if(!cwio_thread_running) return;

	cwio_terminate_flag = true;
	pthread_cond_signal(&cwio_cond);

	MilliSleep(10);

	pthread_join(cwio_pthread, NULL);

	pthread_mutex_destroy(&cwio_mutex);
	pthread_cond_destroy(&cwio_cond);

	memset((void *) &cwio_pthread, 0, sizeof(cwio_pthread));
	memset((void *) &cwio_mutex,   0, sizeof(cwio_mutex));

	cwio_thread_running   = false;
	cwio_terminate_flag   = false;

	delete cwio_morse;
	cwio_morse = 0;
}

void start_cwio_thread(void)
{
	if (cwio_thread_running) return;

	memset((void *) &cwio_pthread, 0, sizeof(cwio_pthread));
	memset((void *) &cwio_mutex,   0, sizeof(cwio_mutex));
	memset((void *) &cwio_cond,    0, sizeof(cwio_cond));

	if(pthread_cond_init(&cwio_cond, NULL)) {
		LOG_ERROR("Alert thread create fail (pthread_cond_init)");
		return;
	}

	if(pthread_mutex_init(&cwio_mutex, NULL)) {
		LOG_ERROR("AUDIO_ALERT thread create fail (pthread_mutex_init)");
		return;
	}

	if (pthread_create(&cwio_pthread, NULL, cwio_loop, NULL) < 0) {
		pthread_mutex_destroy(&cwio_mutex);
		LOG_ERROR("AUDIO_ALERT thread create fail (pthread_create)");
	}

	LOG_DEBUG("started audio cwio thread");

	MilliSleep(10); // Give the CPU time to set 'cwio_thread_running'
}

void cw::send_CW(int c)
{
	if (!cwio_thread_running)
		start_cwio_thread();

	if (cwio_morse == 0) {
		cwio_morse = new cMorse;
		cwio_morse->init();
	}

	if (cwio_prosigns != progdefaults.CW_prosigns) {
		cwio_prosigns = progdefaults.CW_prosigns;
		cwio_morse->init();
	}

	guard_lock lk(&fifo_mutex);
	fifo.push(c);

	pthread_cond_signal(&cwio_cond);

}

unsigned long CAT_start_time = 0L;
unsigned long CAT_end_time = 0L;

void CAT_keying_calibrate_finished(void *)
{
	out_CATkeying_compensation->value(progdefaults.CATkeying_compensation / 1000.0);
	char info[1000];
	snprintf(info, sizeof(info),
		"Speed test: %.0f wpm : %0.2f secs",
		progdefaults.CWspeed,
		progdefaults.CATkeying_compensation / 1000.0);
	LOG_DEBUG("\n%s", info);
}

static pthread_t       CW_keying_pthread;
bool   CW_CAT_thread_running = false;

void *do_CAT_keying_calibrate(void *args)
{
	CW_CAT_thread_running = true;

LOG_DEBUG("%s", "CAT keying calibrate thread running");

	bool tempcwTrack = active_modem->get_cwTrack();
	progdefaults.CWtrack = false;
	active_modem->set_cwTrack(false);
LOG_DEBUG("1");
	progdefaults.CWspeed = cntCW_WPM->value();
	active_modem->calWPM(progdefaults.CWspeed);
	sldrCWxmtWPM->value(progdefaults.CWspeed);
	cntr_nanoCW_WPM->value(progdefaults.CWspeed);
LOG_DEBUG("2");
	bool farnsworth = progdefaults.CWusefarnsworth;
	progdefaults.CWusefarnsworth = false;
	progdefaults.CATkeying_compensation = 0;
LOG_DEBUG("3");
	if (progStatus.WK_online) {
		WK_set_wpm();
		WK_reset_timing();
	} else if (progdefaults.use_KNWDkeying || progdefaults.use_ELCTkeying)
		set_KYkeyer();
	else if (progdefaults.use_ICOMkeying)
		set_ICOMkeyer();
	else if (progdefaults.use_YAESUkeying)
		set_FTkeyer();
LOG_DEBUG("4");
	std::string paris = "PARIS "; 

	CAT_start_time = zmsec();
LOG_DEBUG("5");
	for (int i = 0; i < progdefaults.CWspeed; i++) {
LOG_DEBUG("6");
		for (size_t n = 0; n < paris.length(); n++) {
LOG_DEBUG("7");
			if (progdefaults.use_KNWDkeying || progdefaults.use_ELCTkeying)
				KYkeyer_send_char(paris[n]);
			else if (progdefaults.use_ICOMkeying)
				ICOMkeyer_send_char(paris[n]);
			else if (progdefaults.use_YAESUkeying)
				FTkeyer_send_char(paris[n]);
			else if (progStatus.WK_online) {
				WK_send_char(paris[n]);
			}
			Fl::awake();
		}
	}
	CAT_end_time = zmsec();

	progdefaults.CATkeying_compensation = (CAT_end_time - CAT_start_time - 60000);

	if (progStatus.WK_online)
		WK_set_comp();

	progdefaults.CWusefarnsworth = farnsworth;

	Fl::awake(CAT_keying_calibrate_finished);
	CW_CAT_thread_running = false;

	progdefaults.CWtrack = tempcwTrack;
	active_modem->set_cwTrack(tempcwTrack);

LOG_DEBUG("%s", "exiting calibration thread");

	return NULL;
}

void CAT_keying_calibrate()
{
	if (CW_CAT_thread_running) return;
	if (progdefaults.use_TCIkeying && !progStatus.WK_online) {
		tci_keyer_report("TCI keyer: nothing to calibrate, the radio times the Morse");
		return;
	}

	if (pthread_create(&CW_keying_pthread, NULL, do_CAT_keying_calibrate, NULL) < 0) {
		LOG_ERROR("CW CAT calibration thread create failed");
		return;
	}

	LOG_DEBUG("started CW CAT calibration thread");

	MilliSleep(10);
	
}

void CAT_keying_test_finished(void *)
{
	int comp = (CAT_end_time - CAT_start_time - 60000);
	out_CATkeying_test_result->value(comp / 1000.0);
}

void *do_CAT_keying_test(void *args)
{
	CW_CAT_thread_running = true;

	bool tempcwTrack = active_modem->get_cwTrack();
	progdefaults.CWtrack = false;
	active_modem->set_cwTrack(false);

	progdefaults.CWspeed = cntCW_WPM->value();
	sldrCWxmtWPM->value(progdefaults.CWspeed);
	cntr_nanoCW_WPM->value(progdefaults.CWspeed);

	progdefaults.CW_cal_speed = progdefaults.CWspeed;

	bool farnsworth = progdefaults.CWusefarnsworth;
	progdefaults.CWusefarnsworth = false;

	if (progStatus.WK_online) {
		WK_set_wpm();
	} else if (progdefaults.use_KNWDkeying || progdefaults.use_ELCTkeying)
		set_KYkeyer();
	else if (progdefaults.use_ICOMkeying)
		set_ICOMkeyer();
	else if (progdefaults.use_YAESUkeying)
		set_FTkeyer();

	std::string paris = "PARIS "; 

	CAT_start_time = zmsec();
	for (int i = 0; i < progdefaults.CW_cal_speed; i++) {
		for (size_t n = 0; n < paris.length(); n++) {
			if (progStatus.WK_online) {
				WK_send_char(paris[n]);
			}
			if (progdefaults.use_KNWDkeying || progdefaults.use_ELCTkeying)
				KYkeyer_send_char(paris[n]);
			else if (progdefaults.use_ICOMkeying)
				ICOMkeyer_send_char(paris[n]);
			else if (progdefaults.use_YAESUkeying)
				FTkeyer_send_char(paris[n]);
			Fl::awake();
		}
	}
	CAT_end_time = zmsec();

	progdefaults.CWusefarnsworth = farnsworth;

	Fl::awake(CAT_keying_test_finished);
	CW_CAT_thread_running = false;

	progdefaults.CWtrack = tempcwTrack;
	active_modem->set_cwTrack(tempcwTrack);

	return NULL;
}

void CAT_keying_test()
{
	if (CW_CAT_thread_running) return;
	if (progdefaults.use_TCIkeying && !progStatus.WK_online) {
		tci_keyer_report("TCI keyer: nothing to test, the radio times the Morse");
		return;
	}

	if (pthread_create(&CW_keying_pthread, NULL, do_CAT_keying_test, NULL) < 0) {
		LOG_ERROR("CW CAT calibration thread create failed");
		return;
	}

	LOG_DEBUG("started CW CAT calibration thread");

	MilliSleep(10);

}

//----------------------------------------------------------------------
// CW output on GPIO pin
//----------------------------------------------------------------------

#if USE_LIBGPIOD

#include <queue>
#include <fcntl.h>

static pthread_t		CW_gpio_pthread;
static pthread_cond_t	CW_gpio_cond;
static pthread_mutex_t	CW_gpio_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t	GPIO_fifo_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t	CW_gpio_ptt_mutex = PTHREAD_MUTEX_INITIALIZER;

static bool				CW_gpio_thread_running   = false;
static bool				CW_gpio_terminate_flag   = false;

static cMorse			*gpio_morse = 0;

static void set_gpio_pin(bool key)
{
	int ret;

	ret = gpio_common_set(cw_gpio_num, key);

	if (ret < 0) {
		LOG_ERROR("Error setting GPIO");
	}

}

//----------------------------------------------------------------------

static double CW_gpio_now()
{
	static struct timespec tp;

#if HAVE_CLOCK_GETTIME
	clock_gettime(CLOCK_MONOTONIC, &tp); 
#elif defined(__WIN32__)
	DWORD msec = GetTickCount();
	return 1.0 * msec;
	tp.tv_sec = msec / 1000;
	tp.tv_nsec = (msec % 1000) * 1000000;
#elif defined(__APPLE__)
	static mach_timebase_info_data_t info = { 0, 0 };
	if (unlikely(info.denom == 0))
		mach_timebase_info(&info);
	uint64_t t = mach_absolute_time() * info.numer / info.denom;
	tp.tv_sec = t / 1000000000;
	tp.tv_nsec = t % 1000000000;
#endif
	return 1.0 * tp.tv_sec + tp.tv_nsec * 1e-9;

}

static void CW_gpio_bit(int bit, double msecs)
{
	static double secs;
	static struct timespec tv = { 0, 1000000L};
	static double end1 = 0;
	static double end2 = 0;
	static double t1 = 0;
#ifdef CW_gpio_TTEST
	static double t2 = 0;
#endif
	static double t3 = 0;
	static double t4 = 0;
	int loop1 = 0;
	int loop2 = 0;
	int n1 = msecs * 1e3;

	secs = msecs * 1e-3;

#ifdef __WIN32__
	timeBeginPeriod(1);
#endif

	t1 = CW_gpio_now();

	end2 = t1 + secs - 0.00001;

	set_gpio_pin(bit);

#ifdef CW_gpio_TTEST
	t2 = t3 = CW_gpio_now();
#else
	t3 = CW_gpio_now();
#endif
	end1 = end2 - 0.005;

	while (t3 < end1 && (++loop1 < n1)) {
		nano_sleep(&tv, NULL);
		t3 = CW_gpio_now();
	}

	t4 = t3;
	while (t4 <= end2) {
		loop2++;
		t4 = CW_gpio_now();
	}

#ifdef __WIN32__
	timeEndPeriod(1);
#endif

}

static void send_gpio(int c)
{
	if (c == GET_TX_CHAR_NODATA || c == 0x0d) {
		return;
	}

	float tc = 1200.0 / progdefaults.CWspeed;
	if (tc <= 0) tc = 1;
	float ta = 0.0;
	float tch = 3 * tc, twd = 4 * tc;
	int   stdwpm = progdefaults.CWspeed;

	if (progdefaults.CWusefarnsworth && (stdwpm > progdefaults.CWfarnsworth)) {
		ta = 60000.0 / progdefaults.CWfarnsworth - 37200.0 / progdefaults.CWspeed;
		tch = 3 * ta / 19;
		twd = 4 * ta / 19;
		stdwpm = progdefaults.CWfarnsworth;
	}
	if (progdefaults.CWusewordsworth && (stdwpm > progdefaults.CWwordsworth)) {
		twd += (50.0 * 1200.0 / progdefaults.CWwordsworth - 50.0 * 1200.0 / stdwpm);
	}

	if (c == 0x0a) c = ' ';

	if (c == ' ') {
		CW_gpio_bit(0, twd);
		return;
	}

	std::string code;
	code = gpio_morse->tx_lookup(c);
	if (!code.length()) {
		return;
	}

	guard_lock lk(&CW_gpio_ptt_mutex);

	double weight = progdefaults.CWweight;

	for (size_t n = 0; n < code.length(); n++) {
		if (code[n] == '.') {
			CW_gpio_bit(1, tc * (1 + weight));
		} else {
			CW_gpio_bit(1, 3*tc * (1 + weight));
		}
		if (n < code.length() -1) {
			CW_gpio_bit(0, tc * (1 - weight));
		} else {
			CW_gpio_bit(0, tch - tc * weight);
		}
	}
}

static void * CW_gpio_loop(void *args)
{
//	SET_THREAD_ID(CW_gpio_TID);

	CW_gpio_thread_running   = true;
	CW_gpio_terminate_flag   = false;
	int CW_gpio_ch;

	while(1) {
		pthread_mutex_lock(&CW_gpio_mutex);
		pthread_cond_wait(&CW_gpio_cond, &CW_gpio_mutex);
		pthread_mutex_unlock(&CW_gpio_mutex);

		if (CW_gpio_terminate_flag)
			break;
		while (!fifo.empty()) {
			{
				guard_lock lk(&GPIO_fifo_mutex);
				CW_gpio_ch = fifo.front();
				fifo.pop();
			}
			send_gpio(CW_gpio_ch);
		}
	}
	return (void *)0;
}

void stop_gpio_thread(void)
{
	if(!CW_gpio_thread_running) return;

	CW_gpio_terminate_flag = true;
	pthread_cond_signal(&CW_gpio_cond);

	MilliSleep(10);

	pthread_join(CW_gpio_pthread, NULL);

	pthread_mutex_destroy(&CW_gpio_mutex);
	pthread_cond_destroy(&CW_gpio_cond);

	memset((void *) &CW_gpio_pthread, 0, sizeof(CW_gpio_pthread));
	memset((void *) &CW_gpio_mutex,   0, sizeof(CW_gpio_mutex));

	delete gpio_morse;

	CW_gpio_thread_running   = false;
	CW_gpio_terminate_flag   = false;

	if (cw_gpio_num != GPIO_COMMON_UNKNOWN)
		gpio_common_close(cw_gpio_num);
	cw_gpio_num = GPIO_COMMON_UNKNOWN;

}

void start_gpio_thread(void)
{
	if (CW_gpio_thread_running) return;

	memset((void *) &CW_gpio_pthread, 0, sizeof(CW_gpio_pthread));
	memset((void *) &CW_gpio_mutex,   0, sizeof(CW_gpio_mutex));
	memset((void *) &CW_gpio_cond,    0, sizeof(CW_gpio_cond));

	if(pthread_cond_init(&CW_gpio_cond, NULL)) {
		LOG_ERROR("GPIO thread create fail (pthread_cond_init)");
		return;
	}

	if(pthread_mutex_init(&CW_gpio_mutex, NULL)) {
		LOG_ERROR("GPIO thread create fail (pthread_mutex_init)");
		return;
	}

	if (pthread_create(&CW_gpio_pthread, NULL, CW_gpio_loop, NULL) < 0) {
		pthread_mutex_destroy(&CW_gpio_mutex);
		LOG_ERROR("GPIO thread create fail (pthread_create)");
	}

	int time_out = 100;
	while (!CW_gpio_thread_running) {
		MilliSleep(10);
		if (--time_out == 0) {
			LOG_ERROR("Could not start CW GPIO thread");
			return;
		}
	}

	if (gpio_morse == 0) {
		gpio_morse = new cMorse;
		gpio_morse->init();
	}

	LOG_INFO("Started CW GPIO thread");

}

void cw::send_gpio_CW(int c)
{
	if (!progdefaults.enable_gpio_cw || (progdefaults.gpio_cw_line == -1)) return;

	if (!CW_gpio_thread_running) {
		LOG_INFO("Opening GPIO for CW keying");
		cw_gpio_num = gpio_common_open_line(progdefaults.gpio_cw_device.c_str(), progdefaults.gpio_cw_line, false);
		start_gpio_thread();
	}
	guard_lock lk(&GPIO_fifo_mutex);
	fifo.push(c);

	pthread_cond_signal(&CW_gpio_cond);

}

#endif
