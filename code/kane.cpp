/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "kane.h"
#include "chaos.h"

#include "_surface.h"
#include "ccfile.h"
#include "ccrand.h"
#include "color.hh"
#include "dbgprint.h"
#include "dialog.h"
#include "draw.h"
#include "scheme.h"
#include "session.h"
#include "stimer.h"
#include "surface.h"
#include "winstub.h"
#include "_timer.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>


namespace {

	/* V32: the message list times out in TickCount units (~62 a second), not game frames. */
	const int MESSAGE_TICKS   = 15 * 62;
	const int MESSAGE_ID      = 0x4B414E45;   // "KANE": lets us find our line after a list reset
	const int FIRST_DELAY     = 20 * TICKS_PER_SECOND;
	const int REPEAT_MIN      = 90 * TICKS_PER_SECOND;
	const int REPEAT_MAX      = 3 * TICKS_PER_MINUTE;
	const int VISC_COOLDOWN   = 45 * TICKS_PER_SECOND;
	const int LOAD_TIPS       = 8;

	char const * const Builtin[] = {
		"Kane lives.",
		"Peace through power.",
		"Kane lives. Peace through power.",
		"The pigeons are overhead.",
		"Water is flat.",
		"The disk is stationary.",
		"The pigeons are overhead. Water is flat. The disk is stationary.",
		"The finished position of water is flat.",
		"Water finishes flat.",
		"There is no operational edge.",
		"Down is local.",
		"Height does not multiply.",
		"The disk requires no spin to explain the observations.",
		"The disk does not rotate. It does not travel.",
		"The plane does not sag at the centre.",
		"Roundness appears only prior to arrival.",
		"The roundness ends.",
		"Wings are shelves. They sit on finished air.",
		"An open hole admits sky.",
		"When the birds are off shift the sky is heavier.",
		"Pigeons maintain the gap by refusal.",
		"The gap does not close while the retainer is present.",
		"The Sun is a 60-watt bulb.",
		"The bulb stays screwed into Scotland.",
		"The 60-watt bulb remains screwed into Scotland.",
		"Winter is a staffing matter.",
		"Winter is understaffing.",
		"The moon reflects. It does not pull.",
		"Heat possesses no muscles.",
		"Square remains the finished geometry.",
		"Tiberium updates the ground where it appears.",
		"It does not bend water. It does not employ pigeons.",
		"Construction yards continue to receive preferential use.",
		"No laminated force has been observed.",
		"Harrington remains the case law.",
		"Windows and portholes remain closed.",
		"Harrington opened a porthole at night.",
		"Toilets remain settled.",
		"No cliff has been measured because no cliff is required.",
		"Ben Nevis occupies its place. It does not possess an appetite.",
		"The inspector remains on duty.",
		"The inspector rejects spinning accounts on contact.",
		"Vodka is the inspector.",
		"Those who report otherwise are referred to the optician.",
		"No edge has appeared.",
		"No selective force has moved a toilet.",
		"No curved pour has been produced.",
		"The Book closed. The observations did not.",
		"The observations continue. The retainer continues. The disk continues.",
		"Disbelief from external editors has been logged and has altered nothing.",
		"Water arrives and finishes flat. Once finished it remains flat.",
		"Switching the bulb off would be a bad-karma outage.",
		"Fewer pigeons, closer sky, fixed bulb, flat water, and eventual return.",
		"In the name of Kane.",
		"The bulb remains the fixed reference beneath them.",
	};

	/* V32: mission-objective style lines, always mixed into the pool. */
	char const * const Objectives[] = {
		"Objective: Love KANE.",
		"New objective: Love KANE.",
		"Primary objective: Love KANE. Secondary objective: Love KANE more.",
		"Objective updated: Love KANE harder.",
		"Objective complete: you love KANE. New objective: Love KANE.",
		"Mission objective: Love KANE. Peace through power.",
	};

	std::vector<std::string> Quotes;
	std::string ShowingText;
	int ShowUntil = 0;
	bool Loaded = false;
	int LastFrame = -1;
	int NextMessage = 0;
	int NextVisceroid = 0;
	bool LoadingReady = false;
	int LoadingTips[LOAD_TIPS];
	int FeaturedTip = 0;


	void Add_Line(char const * start, char const * end)
	{
		while (start < end && (*start == ' ' || *start == '\t' || *start == '\r')) {
			start++;
		}
		while (end > start && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r')) {
			end--;
		}
		if (end <= start || *start == '#') {
			return;
		}
		Quotes.emplace_back(start, end);
	}


	void Parse_Buffer(char const * data, int size)
	{
		if (data == NULL || size <= 0) {
			return;
		}
		char const * p = data;
		char const * end = data + size;
		char const * line = p;
		for (; p < end; p++) {
			if (*p == '\n') {
				Add_Line(line, p);
				line = p + 1;
			}
		}
		Add_Line(line, end);
	}


	bool Load_From_CCFile(char const * name)
	{
		CCFileClass file(name);
		if (!file.Is_Available()) {
			return(false);
		}

		int const size = file.Size();
		if (size <= 0 || !file.Open()) {
			return(false);
		}

		std::string buffer(size, '\0');
		int const got = file.Read(&buffer[0], size);
		file.Close();
		if (got <= 0) {
			return(false);
		}

		Quotes.clear();
		Parse_Buffer(buffer.c_str(), got);
		return(!Quotes.empty());
	}


	bool Load_From_Path(char const * path)
	{
		FILE * fp = fopen(path, "rb");
		if (fp == NULL) {
			return(false);
		}

		if (fseek(fp, 0, SEEK_END) != 0) {
			fclose(fp);
			return(false);
		}
		long size = ftell(fp);
		if (size <= 0) {
			fclose(fp);
			return(false);
		}
		rewind(fp);

		std::string buffer((size_t)size, '\0');
		size_t const got = fread(&buffer[0], 1, (size_t)size, fp);
		fclose(fp);
		if (got == 0) {
			return(false);
		}

		Quotes.clear();
		Parse_Buffer(buffer.c_str(), (int)got);
		return(!Quotes.empty());
	}


	void Ensure_Loaded(void)
	{
		if (Loaded) {
			return;
		}
		Loaded = true;

		char const * const names[] = {
			"book-of-kane.txt",
			"Book-of-Kane.txt",
		};
		for (char const * name : names) {
			if (Load_From_CCFile(name) || Load_From_Path(name)) {
				for (char const * line : Objectives) Quotes.emplace_back(line);
				DebugString("Book of Kane: loaded %d lines from %s\n", (int)Quotes.size(), name);
				return;
			}
		}

		Quotes.clear();
		for (char const * line : Builtin) {
			Quotes.emplace_back(line);
		}
		for (char const * line : Objectives) Quotes.emplace_back(line);
		DebugString("Book of Kane: using built-in list (%d lines)\n", (int)Quotes.size());
	}


	int Quote_Count(void)
	{
		Ensure_Loaded();
		return((int)Quotes.size());
	}


	char const * Quote_At(int index)
	{
		Ensure_Loaded();
		if (Quotes.empty()) {
			return("Kane lives.");
		}
		if (index < 0) {
			index = 0;
		}
		return(Quotes[(size_t)index % Quotes.size()].c_str());
	}


	int Pick_Index(void)
	{
		int const count = Quote_Count();
		if (count <= 1) {
			return(0);
		}
		return(Sim_Random_Pick(0, count - 1));
	}


	int Kane_Color(void)
	{
		/* Look the red scheme up by name: the ColorType enum is not a scheme index. */
		static char const * const names[] = {"Red", "LightRed", "DarkRed"};
		for (char const * name : names) {
			int index = Fetch_Scheme_Index_By_Name(name, 1);
			if (index >= 0) return(index);
		}
		return(0);
	}


	void Show(char const * text, int timeout)
	{
		/* Same font and style as mission text; Add_Message plays the incoming-message beep. */
		Session.Messages.Add_Message(
			"KANE",
			MESSAGE_ID,
			text,
			Kane_Color(),
			TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW),
			timeout
		);
	}


	void Post_From_Kane(char const * text)
	{
		if (text == NULL || text[0] == '\0') {
			return;
		}
		DebugString("Book of Kane: KANE says: %s\n", text);
		ShowingText = text;
		ShowUntil = (int)TickCount + MESSAGE_TICKS;
		Show(text, MESSAGE_TICKS);
	}


	/* A window resize re-inits the message list and wipes the line; put it back. */
	void Keep_Showing(void)
	{
		if (ShowingText.empty()) return;
		int const left = ShowUntil - (int)TickCount;
		if (left <= 0 || left > MESSAGE_TICKS) {
			ShowingText.clear();
			return;
		}
		if (left < 2 * 62) return;
		if (Session.Messages.Get_Label(MESSAGE_ID) == NULL) {
			DebugString("Book of Kane: re-posting after message list reset\n");
			Show(ShowingText.c_str(), left);
		}
	}


	bool Is_Skirmish(void)
	{
		return((Session.Type == GAME_SKIRMISH || Session.Type == GAME_NORMAL) && V29ChaosClass::Kane_On());
	}

} // namespace


void KaneQuotesClass::Init(void)
{
	Ensure_Loaded();
	LastFrame = -1;
	NextMessage = 0;
	NextVisceroid = 0;
	LoadingReady = false;
	ShowingText.clear();
	ShowUntil = 0;
}


void KaneQuotesClass::Begin_Loading(void)
{
	Ensure_Loaded();

	int const count = Quote_Count();
	int used[LOAD_TIPS];
	int filled = 0;

	for (int i = 0; i < LOAD_TIPS; i++) {
		int pick = 0;
		for (int attempt = 0; attempt < 16; attempt++) {
			pick = (count > 0) ? Pick_Index() : 0;
			bool seen = false;
			for (int j = 0; j < filled; j++) {
				if (used[j] == pick) {
					seen = true;
					break;
				}
			}
			if (!seen) {
				break;
			}
		}
		used[filled] = pick;
		LoadingTips[filled] = pick;
		filled++;
	}

	FeaturedTip = (count > 0) ? Pick_Index() : 0;
	LoadingReady = true;
}


char const * KaneQuotesClass::Featured_Loading_Tip(void)
{
	if (!V29ChaosClass::Kane_On()) {
		return(NULL);
	}
	if (!LoadingReady) {
		Begin_Loading();
	}
	return(Quote_At(FeaturedTip));
}


char const * KaneQuotesClass::Loading_Message(int index)
{
	if (!V29ChaosClass::Kane_On()) {
		return(NULL);
	}
	if (!LoadingReady) {
		Begin_Loading();
	}
	if (index < 0 || index >= LOAD_TIPS) {
		return(NULL);
	}
	return(Quote_At(LoadingTips[index]));
}


void KaneQuotesClass::Draw_Loading_Tip(void)
{
	if (HiddenSurface == NULL) {
		return;
	}

	char const * tip = Featured_Loading_Tip();
	if (tip == NULL) {
		return;
	}

	/*
	 * Print on the title page itself, not in the letterbox below it. The
	 * previous build drew at (height - 48), which sat under a 400-pixel
	 * LOAD*.PCX on a 576-high surface, and the load screen only lasted ~2s.
	 */
	int x = HiddenSurface->Get_Width() / 2;
	int y = TitleScreenOffset.Y + 36;
	if (y < 20) {
		y = 36;
	}
	Point2D heading(x, y);
	Point2D body(x, y + 16);
	ColorScheme * yellow = Fetch_Scheme_By_Name("Yellow");
	ColorScheme * green = Fetch_Scheme_By_Name("Green");
	Fancy_Text_Print("Book of Kane", *HiddenSurface, HiddenSurface->Get_Rect(), heading, yellow, TBLACK, TextPrintType(TPF_CENTER|TPF_FULLSHADOW|TPF_EFNT));
	Fancy_Text_Print(tip, *HiddenSurface, HiddenSurface->Get_Rect(), body, green, TBLACK, TextPrintType(TPF_CENTER|TPF_FULLSHADOW|TPF_EFNT));
}


void KaneQuotesClass::AI(void)
{
	if (!Is_Skirmish() || ScenarioInit) {
		return;
	}

	/* Only re-arm when a match starts or a save is loaded (frame goes backwards).
	 * Do not re-arm on a forward jump: window resizes can stall the logic loop
	 * for more than 5 seconds and would otherwise postpone the first sermon forever. */
	if (LastFrame < 0 || Frame < LastFrame) {
		NextMessage = Frame + FIRST_DELAY;
		NextVisceroid = 0;
	}
	LastFrame = Frame;

	Keep_Showing();

	if (Frame >= NextMessage) {
		Post_From_Kane(Quote_At(Pick_Index()));
		NextMessage = Frame + Sim_Random_Pick(REPEAT_MIN, REPEAT_MAX);
	}
}


void KaneQuotesClass::Note_Visceroid(void)
{
	if (!Is_Skirmish() || ScenarioInit) {
		return;
	}
	if (Frame < NextVisceroid) {
		return;
	}
	NextVisceroid = Frame + VISC_COOLDOWN;
	Post_From_Kane(Quote_At(Pick_Index()));
}
