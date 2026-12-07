/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The campaign choice screen's behavior, with no toolkit in it. A row carries the campaign
// it stands for rather than its position, because the list skips a campaign the player
// cannot reach and a row number then means nothing on its own.
//
// docs/UI_DESIGN.md, "Screens", owns the contract.

#pragma once

#include "uiscreen.h"
#include "diff.hh"

#include <string>
#include <vector>


inline constexpr char const * UI_CAMPAIGN_SELECT = "select";        // Value: row
inline constexpr char const * UI_CAMPAIGN_DIFFICULTY = "difficulty";  // Value: slider step
inline constexpr char const * UI_CAMPAIGN_ACCEPT = "accept";
inline constexpr char const * UI_CAMPAIGN_CANCEL = "cancel";
inline constexpr char const * UI_CAMPAIGN_CHAOS = "chaos";         // cycles Off / Kanesanity / Kanesanity+ / Insane KANE
inline constexpr char const * UI_CAMPAIGN_KANE = "kane";           // V32: Kane Quotes on/off, independent of chaos


class UICampaignPresenterClass : public UIPresenterClass
{
	public:
		// The three positions the difficulty track bar was given.
		enum { DIFFICULTY_STEPS = 3 };

		struct EntryType
		{
			std::string Label;
			int Campaign = 0;
			std::string Scenario;
			std::string Briefing;
			std::string Completed;
			bool HasCompletion = false;
			std::string Star;           // V32: "*" when only ever won with the campaign mods on
			int Group = 0;
		};

		enum ChoiceType {
			CHOICE_NONE,
			CHOICE_ACCEPT,
			CHOICE_CANCEL,
		};

		virtual void Execute(UIIntent const & intent) override;
		virtual void Refresh(void) override;
		virtual void Service(void) override;

		// The campaign the player settled on, or the none campaign when they backed out.
		int Chosen(void) const;

		/*
		**	The view-model. Plain values, and the only thing a view reads.
		*/
		std::vector<EntryType> Campaigns;
		int Selected = -1;
		bool MissionMode = false;
		int Group = 0;
		std::string Heading = "Select Campaign";
		std::string ProgressSummary;
		std::string ProgressWidth = "0%";
		std::string Briefing;
		std::vector<EntryType> AllMissions;
		void Read_Missions(void);
		void Filter_Missions(void);

		int Difficulty = 0;

		// What the difficulty caption reads. The dialog left the template's own caption
		// showing until the slider was moved, so that caption is where this starts.
		std::string DifficultyLabel;

		// V31 KANESANE: chaos level for story missions, 0 Off, 1 Kanesanity, 2 Kanesanity+.
		int ChaosLevel = 1;
		std::string ChaosLabel;
		bool KaneOn = true;
		std::string KaneLabel;
		void Chaos_Labels(void);

		ChoiceType Choice = CHOICE_NONE;
};


// Shows the screen through its RmlUi view. FAILED_TO_OPEN leaves nothing shown and the
// caller falls through to the legacy dialog.
UIResult UI_Campaign_Screen(UICampaignPresenterClass & presenter);

extern std::string MissionSelectScenario;

void Record_Mission_Victory(char const * scenario, DiffType difficulty);
