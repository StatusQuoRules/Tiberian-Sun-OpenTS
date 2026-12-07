/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "wavesurvival.h"

#include "aircraft.h"
#include "airctype.h"
#include "cell.h"
#include "ccrand.h"
#include "dbgprint.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "inline.h"
#include "infatype.h"
#include "map.h"
#include "goptions.h"
#include "_tactica.h"
#include "tactical.h"
#include "scenario.h"
#include "savestream.h"
#include "savemgr.h"
#include "session.h"
#include "unittype.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <deque>
#include <limits>
#include <optional>
#include <vector>

namespace {
	struct Entry {
		Cell Outside;
		Cell Inside;
		Dir256 Facing;
	};

	struct WaveBatch {
		std::uint64_t Number;
		std::uint64_t Remaining;
		int Edge;
	};

	struct RosterEntry {
		int FirstWave;
		RTTIType Kind;
		char const * Type;
	};

	constexpr RosterEntry GDI_ROSTER[] = {
		{1, RTTI_INFANTRY, "E1"},
		{1, RTTI_INFANTRY, "E2"},
		{2, RTTI_UNIT, "SMECH"},
		{3, RTTI_UNIT, "MMCH"},
		{4, RTTI_UNIT, "HVR"},
		{5, RTTI_UNIT, "SONIC"},
		{6, RTTI_AIRCRAFT, "ORCA"},
		{8, RTTI_UNIT, "HMEC"},
		{10, RTTI_AIRCRAFT, "ORCAB"},
	};

	constexpr RosterEntry NOD_ROSTER[] = {
		{1, RTTI_INFANTRY, "E1"},
		{2, RTTI_UNIT, "BGGY"},
		{2, RTTI_UNIT, "BIKE"},
		{3, RTTI_INFANTRY, "CYBORG"},
		{4, RTTI_UNIT, "ART2"},
		{5, RTTI_UNIT, "TTNK"},
		{6, RTTI_AIRCRAFT, "APACHE"},
		{8, RTTI_UNIT, "STNK"},
		{10, RTTI_AIRCRAFT, "SCRIN"},
	};

	std::optional<WaveSurvivalSettings> Settings;
	std::array<std::vector<Entry>, 4> Entries;
	std::deque<WaveBatch> Pending;
	std::uint64_t WaveNumber = 0;
	std::int64_t NextWaveFrame = 0;
	std::array<int, 2> WaveHouses{-1, -1};
	bool WaveReady = false;

	struct SkirmishPreferences {
		GameOptionsType Options;
		int TechLevel;
		int House;
		int Color;
		int PreferredColor;
		int Speed;
	};

	std::optional<SkirmishPreferences> PreviousSkirmish;

	void Announce(char const * text)
	{
		Session.Messages.Add_Message(nullptr, 0, text, 0,
			TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW), 620);
		DebugString("Wave Survival: %s\n", text);
	}

	void Gather_Entries()
	{
		Rect const bounds = Map.Local_Dimensions();
		constexpr Dir256 facing[] = {DIR_S, DIR_W, DIR_N, DIR_E};
		for (int edge = 0; edge < 4; ++edge) {
			auto & entries = Entries[edge];
			entries.clear();
			bool const horizontal = (edge % 2 == 0);
			int const count = horizontal ? bounds.Width : bounds.Height * 2;
			for (int position = 0; position < count; ++position) {
				for (int border = -4; border <= 4; ++border) {
					int const x = horizontal ? position : edge == 1 ? bounds.Width - border : border;
					int const y = horizontal ? edge == 0 ? border : bounds.Height * 2 - border : position;
					Cell const inside(Map.LocalRect_To_Cell_Point(Point2D(x, y + bounds.Y)));
					if (!Map.In_Radar(inside) || !Map.In_Local_Radar(inside, false)) continue;

					for (int direction = FACING_N; direction < FACING_COUNT; ++direction) {
						Cell const outside = Adjacent_Cell(inside, static_cast<FacingType>(direction));
						if (!Map.In_Radar(outside) || Map.In_Local_Radar(outside, false)) continue;

						Point2D point = Map.Cell_To_LocalRect_Point(Point2D(outside.X, outside.Y));
						point.Y -= bounds.Y;
						if ((edge == 0 && point.Y <= 1) ||
							(edge == 1 && point.X >= bounds.Width - 1) ||
							(edge == 2 && point.Y >= bounds.Height * 2 - 1) ||
							(edge == 3 && point.X <= 1)) {
							entries.push_back({outside, inside, facing[edge]});
						}
					}
					break;
				}
			}
		}
	}

	TechnoTypeClass const * Find_Type(RosterEntry const & entry)
	{
		switch (entry.Kind) {
			case RTTI_INFANTRY: {
				auto const id = InfantryTypeClass::From_Name(entry.Type);
				return id == INFANTRY_NONE ? nullptr : InfantryTypes[id];
			}

			case RTTI_UNIT: {
				auto const id = UnitTypeClass::From_Name(entry.Type);
				return id == UNIT_NONE ? nullptr : UnitTypes[id];
			}

			case RTTI_AIRCRAFT: {
				auto const id = AircraftTypeClass::From_Name(entry.Type);
				return id == AIRCRAFT_NONE ? nullptr : AircraftTypes[id];
			}

			default:
				return nullptr;
		}
	}

	bool Deploy_Attacker(WaveBatch const & wave)
	{
		int const seat = static_cast<int>(wave.Remaining % Wave_Enemy_House_Count());
		HouseClass * const house = Houses[WaveHouses[seat]];
		bool const nod = house->Class->HeapID == HouseTypeClass::From_Name("Nod");
		auto const & roster = nod ? NOD_ROSTER : GDI_ROSTER;

		int unlocked = 0;
		while (unlocked < std::size(roster) && wave.Number >= roster[unlocked].FirstWave) {
			++unlocked;
		}

		// Try the newest unlock first in its debut wave and reserve the remainder for a mix.
		int const first = wave.Remaining == Settings->Units_In_Wave(wave.Number) ?
			unlocked - 1 : Random_Pick(0, unlocked - 1);
		Cell const home = PlayerPtr->Center.As_Cell();

		for (int choice = 0; choice < unlocked; ++choice) {
			auto const & entry = roster[(first + choice) % unlocked];
			auto const * type = Find_Type(entry);
			if (type == nullptr) continue;

			bool const aircraft = entry.Kind == RTTI_AIRCRAFT;
			int const zone = aircraft ? -1 : Map.Get_Cell_Zone(home, type->MZone, true);
			for (int edge = 0; edge < 4; ++edge) {
				auto const & cells = Entries[(wave.Edge + edge) % 4];
				if (cells.empty()) continue;
				int const size = static_cast<int>(cells.size());
				int const start = Random_Pick(0, size - 1);

				for (int index = 0; index < size; ++index) {
					Entry const & lane = cells[(start + index) % size];
					if (!aircraft &&
						(!Map[lane.Outside].Is_Clear_To_Move(type->Speed, false, false) ||
						 !Map[lane.Inside].Is_Clear_To_Move(type->Speed, false, false, zone, type->MZone))) continue;

					++ScenarioInit;
					auto * attacker = static_cast<FootClass *>(type->Create_One_Of(house));
					if (attacker == nullptr) {
						--ScenarioInit;
						break;
					}
					if (aircraft) attacker->IsALoaner = true;
					bool const placed = attacker->Unlimbo(Map[lane.Outside].Cell_Coord(), lane.Facing);
					--ScenarioInit;

					if (placed) {
						attacker->Assign_Mission(MISSION_HUNT);
						attacker->Commence();
						if (!aircraft) attacker->Assign_Destination(&Map[lane.Inside]);
						return true;
					}
					delete attacker;
				}
			}
		}
		return false;
	}
}


void Start_Wave_Survival(WaveSurvivalSettings const & settings)
{
	Capture_Wave_Skirmish_Options();
	Settings = settings;
	WaveHouses.fill(-1);
	WaveReady = false;
}


bool End_Wave_Survival()
{
	bool const active = Settings.has_value();
	Settings.reset();
	Pending.clear();
	WaveReady = false;
	WaveHouses.fill(-1);
	if (PreviousSkirmish) {
		Session.Options = PreviousSkirmish->Options;
		BuildLevel = PreviousSkirmish->TechLevel;
		Session.House = PreviousSkirmish->House;
		Session.ColorIdx = PreviousSkirmish->Color;
		Session.PrefColor = PreviousSkirmish->PreferredColor;
		Options.GameSpeed = PreviousSkirmish->Speed;
		PreviousSkirmish.reset();
	}
	return active;
}


bool Is_Wave_Survival()
{
	return Settings.has_value();
}


bool Is_Wave_Enemy(HouseClass const * house)
{
	return Is_Wave_Survival() && std::find(WaveHouses.begin(), WaveHouses.end(), house->HeapID) != WaveHouses.end();
}


int Wave_Enemy_House_Count()
{
	return Settings->Faction == WaveFaction::MIXED ? 2 : 1;
}


void Set_Wave_House(int seat, HouseClass const * house)
{
	if (Is_Wave_Survival() && seat < Wave_Enemy_House_Count()) {
		WaveHouses[seat] = house->HeapID;
	}
}


Cell Find_Wave_Survival_Start(Cell const & fallback)
{
	Rect const bounds = Map.Local_Dimensions();
	Cell const center(Map.LocalRect_To_Cell_Point(Point2D(bounds.Width / 2, bounds.Y + bounds.Height)));
	Cell best = fallback;
	int best_score = std::numeric_limits<int>::max();
	int best_width = 0;

	// Each entry is the width of a level, buildable square ending at that cell.
	constexpr int desired_width = 12;
	std::array<int, MAP_CELL_W + 1> previous{};
	std::array<int, MAP_CELL_W + 1> current{};
	for (int y = 0; y < MAP_CELL_H; ++y) {
		current.fill(0);
		for (int x = 0; x < MAP_CELL_W; ++x) {
			Cell const cell(x, y);
			if (!Map.In_Radar(cell)) continue;
			CellClass const & tile = Map[cell];
			if (tile.Cell_Object() != nullptr || !tile.Is_Clear_To_Build()) continue;

			int width = 1;
			if (x > 0 && y > 0 && current[x] > 0 && previous[x + 1] > 0 && previous[x] > 0 &&
				tile.Height == Map[Cell(x - 1, y)].Height &&
				tile.Height == Map[Cell(x, y - 1)].Height &&
				tile.Height == Map[Cell(x - 1, y - 1)].Height) {
				width += std::min({current[x], previous[x + 1], previous[x]});
			}
			width = std::min(desired_width, width);
			current[x + 1] = width;

			if (width < 3) continue;
			Cell const candidate(x - width / 2, y - width / 2);
			int const distance = std::max(std::abs(center.X - candidate.X), std::abs(center.Y - candidate.Y));
			int const room_penalty = 18 * (desired_width - width) + 70 * std::max(0, 9 - width);
			int const score = distance + room_penalty;
			if (score < best_score) {
				best = candidate;
				best_score = score;
				best_width = width;
			}
		}
		previous.swap(current);
	}
	DebugString("Wave Survival: chose a %d x %d construction clearing for cell %d,%d.\n",
		best_width, best_width, best.X, best.Y);
	return best;
}


void Initialize_Wave_Survival()
{
	if (!Is_Wave_Survival()) return;

	Gather_Entries();
	WaveReady = true;
	Coord home = PlayerPtr->Center;
	home.Z = Map.Get_Height_GL(home);
	TacticalMap->Set_Tactical_Position(home);
	DebugString("Wave Survival: MCV starts near the map center at cell %d,%d; entry lanes %zu/%zu/%zu/%zu.\n",
		home.As_Cell().X, home.As_Cell().Y, Entries[0].size(), Entries[1].size(), Entries[2].size(), Entries[3].size());
	WaveNumber = 0;
	Pending.clear();
	NextWaveFrame = static_cast<std::int64_t>(Frame) + Settings->Preparation * TICKS_PER_SECOND;
	Announce("Prepare your base for Wave 1.");
}


void Wave_Survival_Status(char * buffer, int size)
{
	if (!WaveReady) {
		*buffer = '\0';
		return;
	}
	int const time = static_cast<int>((std::max<std::int64_t>(0, NextWaveFrame - Frame) +
		TICKS_PER_SECOND - 1) / TICKS_PER_SECOND);
	std::uint64_t remaining = 0;
	for (auto const & wave : Pending) remaining += wave.Remaining;
	for (int index = 0; index < Wave_Enemy_House_Count(); ++index) {
		HouseClass const * house = Houses[WaveHouses[index]];
		remaining += house->CurInfantry + house->CurUnits + house->CurAircraft;
	}
	if (WaveNumber == 0) {
		std::snprintf(buffer, size, "WAVE 1 IN %d:%02d", time / 60, time % 60);
	} else {
		std::snprintf(buffer, size, "WAVE %llu  |  NEXT %d:%02d  |  %llu LEFT",
			static_cast<unsigned long long>(WaveNumber), time / 60, time % 60,
			static_cast<unsigned long long>(remaining));
	}
}


void Serialize_Wave_Survival(SaveStreamClass & stream)
{
	stream.Set_Context("Wave Survival");
	if (stream.Is_Loading()) Settings.emplace();

	stream.Serialize(Settings->Faction);
	stream.Serialize(Settings->Preparation);
	stream.Serialize(Settings->Interval);
	stream.Serialize(Settings->StartingUnits);
	stream.Serialize(Settings->AdditionalUnits);
	stream.Serialize(Settings->Credits);
	stream.Serialize(Settings->EnemyBase);
	stream.Serialize(WaveNumber);
	stream.Serialize(NextWaveFrame);
	for (int & house : WaveHouses) stream.Serialize(house);

	int autosave_slot = SaveManager.Autosave.Survival_Slot();
	stream.Serialize(autosave_slot);
	if (stream.Is_Loading()) SaveManager.Autosave.Seed_Survival_Slot(autosave_slot);

	int count = static_cast<int>(Pending.size());
	stream.Serialize(count);
	if (stream.Is_Loading()) {
		if (!stream.Fits(count, sizeof(std::uint64_t) * 2 + sizeof(int))) return;
		if (Settings->Faction < WaveFaction::GDI || Settings->Faction > WaveFaction::MIXED ||
			Settings->Preparation < 0 || Settings->Preparation > 3600 ||
			Settings->Interval < 1 || Settings->Interval > 3600 ||
			Settings->StartingUnits < 1 || Settings->StartingUnits > 100 ||
			Settings->AdditionalUnits < 1 || Settings->AdditionalUnits > 100 ||
			Settings->Credits < 1 || Settings->Credits > 100000 ||
			NextWaveFrame < Frame || NextWaveFrame > Frame + 3600LL * TICKS_PER_SECOND) {
			stream.Fail();
			return;
		}
		for (int index = 0; index < Wave_Enemy_House_Count(); ++index) {
			int const id = WaveHouses[index];
			if (id < 1 || id >= Houses.Count() || (index > 0 && id == WaveHouses[0])) {
				stream.Fail();
				return;
			}
		}
		if (!stream.Reserve(Pending, count)) return;
	}
	for (auto & wave : Pending) {
		stream.Serialize(wave.Number);
		stream.Serialize(wave.Remaining);
		stream.Serialize(wave.Edge);
		if (wave.Number == 0 || wave.Number > WaveNumber || wave.Remaining == 0 ||
			wave.Remaining > Settings->Units_In_Wave(wave.Number) || wave.Edge < 0 || wave.Edge >= 4) {
			stream.Fail();
			return;
		}
	}
}


void Capture_Wave_Skirmish_Options()
{
	if (!PreviousSkirmish) {
		PreviousSkirmish = SkirmishPreferences{Session.Options, BuildLevel, Session.House,
			Session.ColorIdx, Session.PrefColor, Options.GameSpeed};
	}
}


void Resume_Wave_Survival()
{
	if (!Is_Wave_Survival()) return;
	Gather_Entries();
	WaveReady = true;
	DebugString("Wave Survival: resumed wave %llu with %lld ticks to the next wave.\n",
		static_cast<unsigned long long>(WaveNumber), static_cast<long long>(NextWaveFrame - Frame));
}


void Update_Wave_Survival()
{
	if (!WaveReady || PlayerPtr == nullptr || PlayerPtr->IsDefeated) return;

	if (Frame >= NextWaveFrame) {
		++WaveNumber;
		std::uint64_t const units = Settings->Units_In_Wave(WaveNumber);
		int const edge = Random_Pick(0, 3);
		Pending.push_back({WaveNumber, units, edge});
		NextWaveFrame += Settings->Interval * TICKS_PER_SECOND;

		char message[96];
		std::snprintf(message, sizeof(message), "Wave %llu incoming (%llu units).",
			static_cast<unsigned long long>(WaveNumber), static_cast<unsigned long long>(units));
		Announce(message);
	}

	if (Frame % 3 != 0 || Pending.empty()) return;

	// A blocked edge or a full object pool delays reinforcements until more space opens.
	WaveBatch & wave = Pending.front();
	for (int attempt = 0; attempt < 8 && wave.Remaining != 0; ++attempt) {
		if (!Deploy_Attacker(wave)) break;
		--wave.Remaining;
	}
	if (wave.Remaining == 0) {
		DebugString("Wave Survival: wave %llu entered the map border.\n",
			static_cast<unsigned long long>(wave.Number));
		Pending.pop_front();
	}
}
