/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * Book of Kane quotes. Self-contained so it can be merged into a later tree
 * by copying kane.cpp / kane.h / book-of-kane.txt and keeping the small hooks
 * in progress.cpp, logic.cpp, scenario.cpp and chaos.cpp.
 */
class KaneQuotesClass
{
	public:
		/// Loads quotes (file or built-in) and resets the skirmish timer.
		static void Init(void);

		/// In skirmish, posts a line from KANE shortly after start, then every few minutes.
		static void AI(void);

		/// Occasional line when a visceroid actually appears (rate-limited).
		static void Note_Visceroid(void);

		/// Picks the loading-screen tips for this load.
		static void Begin_Loading(void);

		/// One featured tip to print on the full-screen load picture.
		static char const * Featured_Loading_Tip(void);

		/// Tip for loading milestone slot 0..7, or NULL to keep the stock line.
		static char const * Loading_Message(int index);

		/// Draws the featured Book of Kane tip onto the load picture.
		static void Draw_Loading_Tip(void);
};
