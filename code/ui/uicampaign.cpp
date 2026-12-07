/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The campaign choice screen. Behavior traced out of Choose_Campaign and
// Campaign_Choice_Dialog_Proc in init.cpp, including the availability test that decided
// which campaigns were listed at all.
//
// What the extraction fixes in place: a row carries the campaign it stands for rather than
// its position, because the list skips a campaign the player cannot reach; the difficulty
// is written to the settings only on accept, which is where the dialog read the slider
// back; and the difficulty caption starts as the template's own, because the dialog set it
// only when the slider moved.
//
// docs/UI_DESIGN.md, "Screens", owns the contracts this keeps to.

#include "always.h"

#include "uicampaign.h"

#include "uirmlview.h"

#include "_rules.h"
#include "addon.h"
#include "campaign.h"
#include "ccfile.h"
#include "ccini.h"
#include <sstream>
#include <set>
#include <algorithm>
#include <cctype>
#include "data.h"
#include "dbgprint.h"
#include "campaign.hh"
#include "gamedlg.h"
#include "gamedirs.h"
#include "rawfile.h"
#include <filesystem>
#include "globals.h"
#include "goptions.h"
#include "init.h"
#include "language/language.h"
#include "vector.h"
#include "chaos.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Input.h>


// A base game campaign is offered only when no addon is running, and an addon's own
// campaign only when that particular addon is running. Moved here from init.cpp, where it
// existed for this screen alone.
static bool Campaign_Available(CampaignClass * campaign)
{
	if (Addon_Enabled(ADDON_ANY) == true) {
		if (campaign->RequiredAddon == ADDON_BASE_GAME) {
			return(false);
		}
		if (Addon_Enabled((AddonType)campaign->RequiredAddon)) {
			return(true);
		}
		return(false);
	}

	if (campaign->RequiredAddon == ADDON_BASE_GAME) {
		return(true);
	}

	return(false);
}


std::string MissionSelectScenario;

static constexpr char const * MissionProgressFile = "mission_progress.ini";
static constexpr char const * MissionDifficultyKeys[] = {"Easy", "Normal", "Hard"};


void Record_Mission_Victory(char const * scenario, DiffType difficulty)
{
	if (!scenario || !*scenario || difficulty < DIFF_EASY || difficulty > DIFF_HARD) {
		return;
	}

	auto const path = User_File_Write_Name(MissionProgressFile);
	RawFileClass file(path.c_str());
	INIClass progress;
	if (file.Is_Available() && !progress.Load(file)) {
		DebugString("Could not read mission progress.\n");
		return;
	}
	file.Close();

	std::string mission(scenario);
	auto const slash = mission.find_last_of("/\\");
	if (slash != std::string::npos) {
		mission.erase(0, slash + 1);
	}
	std::transform(mission.begin(), mission.end(), mission.begin(),
		[](unsigned char c) { return std::toupper(c); });

	auto const key = MissionDifficultyKeys[difficulty];

	/* V32: also note whether the win was with the campaign mods on ("<Diff>Mod") or plain
	   ("<Diff>Vanilla"), for the WON* marker. Records without these keys read as plain. */
	bool const modded = V32_Campaign_Modded();
	std::string const tag = std::string(key) + (modded ? "Mod" : "Vanilla");
	if (progress.Get_Bool(mission.c_str(), key, false) && progress.Get_Bool(mission.c_str(), tag.c_str(), false)) {
		return;
	}

	if (!progress.Put_Bool(mission.c_str(), key, true)) {
		return;
	}
	progress.Put_Bool(mission.c_str(), tag.c_str(), true);

	auto const pending = path + ".tmp";
	RawFileClass output(pending.c_str());
	int const written = progress.Save(output);
	output.Close();
	std::error_code error;
	if (written > 0) {
		std::filesystem::rename(pending, path, error);
	}
	if (written <= 0 || error) {
		DebugString("Could not save mission progress.\n");
	}
}



void UICampaignPresenterClass::Refresh(void)
{
	Campaigns.clear();
	Selected = -1;

	for (int index = 0; index < ::Campaigns.Count(); index++) {
		CampaignClass * const campaign = ::Campaigns[index];

		if (!Addon_Installed((AddonType)campaign->RequiredAddon)) {
			DebugString("\tSkipping Campaign [%d] - %s\n", index, campaign->Description);
			continue;
		}

		DebugString("\tAdding Campaign [%d] - %s\n", index, campaign->Description);

		EntryType entry;
		entry.Label = campaign->Description;
		entry.Campaign = index;
		Campaigns.push_back(entry);
	}

	// The dialog selected the first row it had listed.
	if (!Campaigns.empty()) {
		Selected = 0;
	}

	if (MissionMode) {
		Heading = "Mission Select";
		Read_Missions();
		Filter_Missions();
	}

	Difficulty = Options.Difficulty;
	if (Difficulty < 0) Difficulty = 0;
	if (Difficulty >= DIFFICULTY_STEPS) Difficulty = DIFFICULTY_STEPS - 1;

	// The template's own caption, which is what the dialog left showing until the slider
	// was moved.
	DifficultyLabel = Fetch_String(GameDifficultyNames[Difficulty]);

	Chaos_Options_Load();
	ChaosLevel = ChaosOptions.Campaign;
	KaneOn = ChaosOptions.Kane;
	Chaos_Labels();
}


void UICampaignPresenterClass::Chaos_Labels(void)
{
	ChaosLabel = std::string("Chaos: ") + Chaos_Campaign_Name(ChaosLevel);
	KaneLabel = KaneOn ? "Kane Quotes: On" : "Kane Quotes: Off";
	if (!ChaosOptions.Mods) {
		ChaosLabel += " (Mods Off)";
		KaneLabel += " (Mods Off)";
	}
}


/// <summary>
/// The maintenance the dialog driver ran on every pass of its own loop.
/// </summary>
void UICampaignPresenterClass::Service(void)
{
	Title_Screen_Restore();
}


int UICampaignPresenterClass::Chosen(void) const
{
	if (Choice != CHOICE_ACCEPT) {
		return(CAMPAIGN_NONE);
	}
	if (Selected < 0 || Selected >= (int)Campaigns.size()) {
		return(CAMPAIGN_NONE);
	}
	return(Campaigns[Selected].Campaign);
}


void UICampaignPresenterClass::Execute(UIIntent const & intent)
{
	if (MissionMode && intent.Action == "group") {
		if (intent.Value >= 0 && intent.Value < 4) {
			Group = intent.Value;
			Filter_Missions();
		}
		return;
	}
	if (intent.Action == UI_CAMPAIGN_SELECT) {
		if (intent.Value >= 0 && intent.Value < (int)Campaigns.size()) {
			Selected = intent.Value;
			if (MissionMode) Briefing = Campaigns[Selected].Briefing;
		}
		return;
	}

	if (intent.Action == UI_CAMPAIGN_DIFFICULTY) {
		if (intent.Value >= 0 && intent.Value < DIFFICULTY_STEPS) {
			Difficulty = intent.Value;
			DifficultyLabel = Fetch_String(GameDifficultyNames[Difficulty]);
		}
		return;
	}

	if (intent.Action == UI_CAMPAIGN_CHAOS) {
		ChaosLevel = (ChaosLevel + 1) % 4;
		Chaos_Labels();
		return;
	}

	if (intent.Action == UI_CAMPAIGN_KANE) {
		KaneOn = !KaneOn;
		Chaos_Labels();
		return;
	}

	UIResult result;

	if (intent.Action == UI_CAMPAIGN_ACCEPT) {
		if (Selected < 0 || Selected >= (int)Campaigns.size()) return;
		ChaosOptions.Campaign = ChaosLevel;
		ChaosOptions.Kane = KaneOn;
		Chaos_Options_Store();
		Save_Config_INI();
		if (MissionMode) MissionSelectScenario = Campaigns[Selected].Scenario;
		Options.Difficulty = Difficulty;
		Choice = CHOICE_ACCEPT;
		result.Outcome = UIResult::OUTCOME_ACCEPTED;

	} else if (intent.Action == UI_CAMPAIGN_CANCEL) {
		Choice = CHOICE_CANCEL;
		result.Outcome = UIResult::OUTCOME_CANCELLED;

	} else {
		return;
	}

	result.Value = Chosen();
	Result = result;
}


//---------------------------------------------------------------------------------------
// The RmlUi view.
//---------------------------------------------------------------------------------------

/// <summary>
/// The RmlUi half of the campaign choice screen.
/// </summary>
class CampaignViewClass : public UIRmlViewClass
{
	public:
		CampaignViewClass(UICampaignPresenterClass & presenter) :
			UIRmlViewClass(presenter, presenter.MissionMode ? "missionselect.rml" : "campaign.rml"),
			Screen(presenter)
		{
		}

		virtual void Bind(Rml::DataModelConstructor & model) override;
		virtual void Sync(void) override;

		// The track bar takes its position from the model as the document loads, and that
		// raises a change event of its own. Nothing is queued until this is set.
		void Settle(void) { Settled = true; }

	private:
		UICampaignPresenterClass & Screen;
		bool Settled = false;
};


void CampaignViewClass::Bind(Rml::DataModelConstructor & model)
{
	if (auto entry = model.RegisterStruct<UICampaignPresenterClass::EntryType>()) {
		entry.RegisterMember("label", &UICampaignPresenterClass::EntryType::Label);
		entry.RegisterMember("completed", &UICampaignPresenterClass::EntryType::Completed);
		entry.RegisterMember("hascompletion", &UICampaignPresenterClass::EntryType::HasCompletion);
		entry.RegisterMember("star", &UICampaignPresenterClass::EntryType::Star);
	}
	model.RegisterArray<std::vector<UICampaignPresenterClass::EntryType>>();

	model.Bind("heading", &Screen.Heading);
	model.Bind("progresssummary", &Screen.ProgressSummary);
	model.Bind("progresswidth", &Screen.ProgressWidth);
	model.Bind("briefing", &Screen.Briefing);
	model.Bind("group", &Screen.Group);
	model.BindEventCallback("group", [this](Rml::DataModelHandle, Rml::Event &, Rml::VariantList const & args) {
		if (!args.empty()) Screen.Queue(UIIntent{"group", "", args[0].Get<int>()});
	});
	model.Bind("campaigns", &Screen.Campaigns);
	model.Bind("selected", &Screen.Selected);
	model.Bind("difficulty", &Screen.Difficulty);
	model.Bind("difficultyname", &Screen.DifficultyLabel);
	model.Bind("chaosname", &Screen.ChaosLabel);
	model.Bind("kanename", &Screen.KaneLabel);

	model.BindEventCallback("pick",
		[this](Rml::DataModelHandle, Rml::Event &, Rml::VariantList const & arguments) {
			if (arguments.empty()) return;
			Screen.Queue(UIIntent{UI_CAMPAIGN_SELECT, "", (int)arguments[0].Get<float>()});
		});

	// The track bar is bound one way and a position the screen already holds raises no
	// intent, so setting it from the model cannot move a difficulty the player did not.
	// The dialog read its slider back at accept because a keyboard or page move raised no
	// thumb notification; RmlUi raises a change for every move, so there is nothing left to
	// read back.
	model.BindEventCallback("slide",
		[this](Rml::DataModelHandle, Rml::Event & event, Rml::VariantList const &) {
			if (!Settled) return;

			int const step = (int)(event.GetParameter<float>("value", 0.0f) + 0.5f);
			if (step == Screen.Difficulty) return;

			Screen.Queue(UIIntent{UI_CAMPAIGN_DIFFICULTY, "", step});
		});

	model.BindEventCallback("press",
		[this](Rml::DataModelHandle, Rml::Event &, Rml::VariantList const & arguments) {
			if (arguments.empty()) return;
			Screen.Queue(UIIntent{arguments[0].Get<Rml::String>(), "", 0});
		});

	// Escape cancels and Enter accepts, which is what IsDialogMessage delivered to a dialog
	// whose template names no default push button.
	model.BindEventCallback("key",
		[this](Rml::DataModelHandle, Rml::Event & event, Rml::VariantList const &) {
			int const key = event.GetParameter<int>("key_identifier", Rml::Input::KI_UNKNOWN);
			if (key == Rml::Input::KI_ESCAPE) {
				Screen.Queue(UIIntent{UI_CAMPAIGN_CANCEL, "", 0});
			} else if (key == Rml::Input::KI_RETURN || key == Rml::Input::KI_NUMPADENTER) {
				Screen.Queue(UIIntent{UI_CAMPAIGN_ACCEPT, "", 0});
			}
		});
}


void CampaignViewClass::Sync(void)
{
	if (!Model) return;

	Model.DirtyVariable("campaigns");
	Model.DirtyVariable("selected");
	Model.DirtyVariable("group");
	Model.DirtyVariable("progresssummary");
	Model.DirtyVariable("progresswidth");
	Model.DirtyVariable("briefing");
	Model.DirtyVariable("difficultyname");
	Model.DirtyVariable("chaosname");
	Model.DirtyVariable("kanename");
}


/// <summary>
/// Shows the campaign list and waits for the player to choose.
/// </summary>
UIResult UI_Campaign_Screen(UICampaignPresenterClass & presenter)
{
	CampaignViewClass view(presenter);

	if (!view.Prepare(true)) {
		UIResult result;
		result.Outcome = UIResult::OUTCOME_FAILED_TO_OPEN;
		return(result);
	}

	view.Settle();

	UIResult const result = UI_Run_Modal(presenter, view);
	view.Close();
	return(result);
}


void UICampaignPresenterClass::Read_Missions(void)
{
 AllMissions.clear();
 INIClass progress;
 auto const progress_path = User_File_Write_Name(MissionProgressFile);
 RawFileClass progress_file(progress_path.c_str());
 if (progress_file.Is_Available()) progress.Load(progress_file);
 progress_file.Close();
 std::set<std::string> seen;
 for (int addon = 0; addon < 2; ++addon) {
  if (!Addon_Installed((AddonType)addon)) continue;
  char filename[32];
  std::snprintf(filename, sizeof(filename), addon ? "MISSION1.INI" : "MISSION.INI");
  CCFileClass file(filename);
  if (!file.Is_Available()) continue;
  CCINIClass names;
  names.Load(file, false);
  file.Close();
  int size = file.Size();
  if (size <= 0 || size > 4 * 1024 * 1024) continue;
  std::string raw(size, '\0');
  if (!file.Open()) continue;
  raw.resize(file.Read(raw.data(), size));
  file.Close();
  std::istringstream lines(raw);
  std::string line;
  while (std::getline(lines, line)) {
   auto first = line.find_first_not_of(" \t\r");
   if (first == std::string::npos || line[first] != '[') continue;
   auto end = line.find(']', first);
   if (end == std::string::npos) continue;
   std::string name = line.substr(first + 1, end - first - 1);
   std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) {return std::toupper(c);});
   bool nod = name.rfind("NOD",0)==0 || name.rfind("FSNOD",0)==0;
   bool gdi = name.rfind("GDI",0)==0 || name.rfind("FSGDI",0)==0;
   if ((!nod && !gdi) || name.find(".MAP") == std::string::npos || !seen.insert(name).second) continue;
   if (!CCFileClass(name.c_str()).Is_Available()) continue;
   int group = addon * 2 + (nod ? 1 : 0);
   int campaign = -1;
   for (int i=0; i<::Campaigns.Count(); ++i) {
    std::string start = ::Campaigns[i]->ScenarioName;
    std::transform(start.begin(),start.end(),start.begin(),[](unsigned char c){return std::toupper(c);});
    bool is_nod = start.find("NOD") != std::string::npos;
    if (::Campaigns[i]->RequiredAddon == addon && is_nod == nod) {campaign=i;break;}
   }
   if (campaign < 0) continue;
   char title[256];
   char briefing[8192];
   names.Get_String(name.c_str(), "Name", name.c_str(), title, sizeof(title));
   char reference[256];
   names.Get_String(name.c_str(), "Briefing", "", reference, sizeof(reference));
   if (!reference[0] || !names.Get_TextBlock(reference, briefing, sizeof(briefing))) {
    std::snprintf(briefing, sizeof(briefing), "Select Play Mission to begin this scenario.");
   }
   EntryType entry;
   entry.Label = std::string(title) + "  [" + name + "]";
   bool any_plain = false;
   bool any_modded = false;
   for (auto const difficulty : MissionDifficultyKeys) {
    if (progress.Get_Bool(name.c_str(), difficulty, false)) {
     if (!entry.Completed.empty()) entry.Completed += " / ";
     entry.Completed += difficulty;
     /* V32: a win only ever made with mods on is starred; old records have no tag and are plain. */
     bool const mod = progress.Get_Bool(name.c_str(), (std::string(difficulty) + "Mod").c_str(), false);
     bool const plain = progress.Get_Bool(name.c_str(), (std::string(difficulty) + "Vanilla").c_str(), false);
     if (mod && !plain) {
      entry.Completed += "*";
      any_modded = true;
     } else {
      any_plain = true;
     }
    }
   }
   entry.HasCompletion = !entry.Completed.empty();
   entry.Star = (any_modded && !any_plain) ? "*" : "";
   entry.Scenario = name;
   entry.Briefing = briefing;
   std::replace(entry.Briefing.begin(),entry.Briefing.end(),'@','\n');
   entry.Campaign = campaign;
   entry.Group = group;
   AllMissions.push_back(entry);
  }
 }
 DebugString("Mission Select discovered %d available missions\n", (int)AllMissions.size());
}


void UICampaignPresenterClass::Filter_Missions(void)
{
	Campaigns.clear();
	for (auto const & entry : AllMissions) {
		if (entry.Group == Group) {
			Campaigns.push_back(entry);
		}
	}

	auto const completed = std::count_if(Campaigns.begin(), Campaigns.end(),
		[](EntryType const & entry) { return entry.HasCompletion; });
	auto const total = Campaigns.size();
	ProgressSummary = std::to_string(completed) + " / " + std::to_string(total) + " missions completed";
	ProgressWidth = std::to_string(total == 0 ? 0 : 100 * completed / total) + "%";

	Selected = Campaigns.empty() ? -1 : 0;
	Briefing = Selected < 0 ? "No missions found for this campaign in the installed game files." : Campaigns[0].Briefing;
}
