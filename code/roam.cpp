// SPDX-License-Identifier: GPL-3.0-or-later
#include "always.h"

#include "roam.h"

#include "builtype.h"
#include "building.h"
#include "ccfile.h"
#include "ccini.h"
#include "cell.h"
#include "dbgprint.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "_map.h"
#include "mouse.h"
#include "scenario.h"
#include "session.h"
#include "unit.h"
#include "unittype.h"

#include <algorithm>
#include <array>
#include <vector>

namespace {
	constexpr int SafeRadius = 18 * CELL_LEPTON_W;
	constexpr int PursuitRange = 10 * CELL_LEPTON_W;
	constexpr int PatrolRadius = 21 * CELL_LEPTON_W;
	constexpr int PatrolInterval = 40;
	constexpr int ReplacementInterval = 1800;
	constexpr size_t MaxHostiles = 24;

	struct Sector {
		Cell Center;
		int Infantry;
		bool Vehicle;
		bool Mutants;
	};

	const std::array<Sector, 4> Sectors{{
		{Cell(62, 112), 2, false, false},
		{Cell(99, 96), 3, true, false},
		{Cell(123, 137), 4, false, true},
		{Cell(158, 123), 5, true, false},
	}};

	bool Is_Deployed(ObjectClass const * object)
	{
		return object->IsActive && !object->IsInLimbo && object->Strength > 0;
	}

	HouseClass * Patrol_House(Sector const & sector)
	{
		if (sector.Mutants) {
			return House_From_Name("Special");
		}
		return House_From_Name(PlayerPtr == House_From_Name("Nod") ? "GDI" : "Nod");
	}

	FootClass * Spawn_Mobile(HouseClass * house, Cell const & center, char const * name, bool vehicle)
	{
		if (!house || !Map.In_Radar(center)) {
			return nullptr;
		}

		ObjectClass * object = nullptr;
		if (vehicle) {
			UnitType const type = UnitTypeClass::From_Name(name);
			if (type != UNIT_NONE) {
				object = UnitTypes[type]->Create_One_Of(house);
			}
		} else {
			InfantryType const type = InfantryTypeClass::From_Name(name);
			if (type != INFANTRY_NONE) {
				object = InfantryTypes[type]->Create_One_Of(house);
			}
		}
		if (!object) {
			return nullptr;
		}

		for (int radius = 0; radius <= 9; ++radius) {
			for (int y = -radius; y <= radius; ++y) {
				for (int x = -radius; x <= radius; ++x) {
					if (std::max(std::abs(x), std::abs(y)) != radius) {
						continue;
					}
					Cell const cell(center.X + x, center.Y + y);
					if (!Map.In_Radar(cell) || object->Can_Enter_Cell(&Map[cell]) != MOVE_OK) {
						continue;
					}
					Coord coord(cell);
					coord.Z = Map.Get_Height_GL(coord);
					if (object->Unlimbo(coord, DIR_NE)) {
						object->Assign_Mission(MISSION_GUARD);
						return object->As_FootClass();
					}
				}
			}
		}

		delete object;
		return nullptr;
	}

	int Spawn_Squad(Cell const & at)
	{
		bool const nod = PlayerPtr == House_From_Name("Nod");
		int placed = Spawn_Mobile(PlayerPtr, at, nod ? "BGGY" : "MMCH", true) != nullptr;
		for (char const * name : {"E1", "E1", nod ? "E3" : "E2", "ENGINEER"}) {
			placed += Spawn_Mobile(PlayerPtr, at, name, false) != nullptr;
		}
		return placed;
	}

	void Spawn_Patrol(Sector const & sector, HouseClass * house)
	{
		for (int i = 0; i < sector.Infantry; ++i) {
			Spawn_Mobile(house, sector.Center, sector.Mutants ? "MUTANT" : "E1", false);
		}
		if (sector.Vehicle) {
			Spawn_Mobile(house, sector.Center, house == House_From_Name("Nod") ? "BGGY" : "SMECH", true);
		}
	}

	void Roam_Move(FootClass * unit, Cell const & target)
	{
		if (Map.In_Radar(target) && unit->Can_Enter_Cell(&Map[target]) == MOVE_OK &&
			Map.Get_Cell_Zone(target) == Map.Get_Cell_Zone(unit->Get_Coord().As_Cell())) {
			unit->Assign_Target(nullptr);
			unit->Assign_Mission(MISSION_MOVE);
			unit->Assign_Destination(&Map[target]);
		}
	}
}

bool Is_Roam_Scenario(char const * name)
{
	return stricmp(name, RoamNodScenario) == 0 || stricmp(name, RoamGdiScenario) == 0;
}

bool Read_Roam_Map(CCINIClass & scenario, char const * name)
{
	CCINIClass terrace;
	CCFileClass file("TERRACE.MAP");
	if (!terrace.Load(file, false) || terrace.Entry_Count("IsoMapPack5") == 0) {
		return false;
	}

	for (char const * section : {"Map", "Lighting", "Terrain", "IsoMapPack5", "OverlayPack", "OverlayDataPack"}) {
		for (int i = 0; i < terrace.Entry_Count(section); ++i) {
			char const * key = terrace.Get_Entry(section, i);
			char value[1024];
			terrace.Get_String(section, key, "", value, sizeof(value));
			scenario.Put_String(section, key, value);
		}
	}

	bool const nod = stricmp(name, RoamNodScenario) == 0;
	scenario.Put_String("Basic", "Name", nod ? "Roam Mode - Nod" : "Roam Mode - GDI");
	scenario.Put_String("Basic", "Player", nod ? "Nod" : "GDI");
	scenario.Put_Int("Basic", "NewINIFormat", 4);
	scenario.Put_Bool("Basic", "FreeRadar", true);
	scenario.Put_Bool("Basic", "IgnoreGlobalAITriggers", true);
	scenario.Put_Int("Waypoints", "98", terrace.Get_Int("Waypoints", "0", 118035));
	for (char const * house : {"GDI", "Nod", "Special", "Neutral"}) {
		char key[8];
		snprintf(key, sizeof(key), "%d", scenario.Entry_Count("Houses"));
		scenario.Put_String("Houses", key, house);
	}
	scenario.Put_String("Neutral", "Allies", "GDI,Nod,Special");
	scenario.Put_String("Special", "Allies", "Neutral");
	scenario.Put_Bool("CAHOSP", "Capturable", true);
	scenario.Put_Bool("CAHOSP", "Repairable", true);
	scenario.Put_Int("General", "EngineerCaptureLevel", 1);
	scenario.Put_String("Structures", "0", "Neutral,CAHOSP,256,54,107,0,None");
	scenario.Put_String("Structures", "1", "Neutral,CAARMR,176,131,133,0,None");
	scenario.Put_String("Structures", "2", nod
		? "GDI,GAPOWR,192,155,120,0,None"
		: "Nod,NAPOWR,192,155,120,0,None");
	return true;
}

void Populate_Roam_Map()
{
	int const scouts = Spawn_Squad(Scen->Get_Waypoint_Cell(WAYPT_HOME));
	DebugString("Roam: %d starting scouts deployed.\n", scouts);
	for (Sector const & sector : Sectors) {
		Spawn_Patrol(sector, Patrol_House(sector));
	}
}

void Update_Roam_Mode()
{
	if (Session.Type != GAME_NORMAL || Frame % PatrolInterval != 0 || !PlayerPtr ||
		!Is_Roam_Scenario(Scen->ScenarioName)) {
		return;
	}

	Cell const home = Scen->Get_Waypoint_Cell(WAYPT_HOME);
	Coord const home_coord(home);
	std::vector<FootClass *> scouts;
	std::vector<FootClass *> hostiles;
	auto gather = [&](FootClass * unit) {
		if (Is_Deployed(unit)) {
			if (unit->Owner() == PlayerPtr->Class->House) {
				scouts.push_back(unit);
			} else if (!PlayerPtr->Is_Ally(unit)) {
				hostiles.push_back(unit);
			}
		}
	};
	for (int i = 0; i < Units.Count(); ++i) {
		gather(Units[i]);
	}
	for (int i = 0; i < Infantry.Count(); ++i) {
		gather(Infantry[i]);
	}

	if (scouts.empty()) {
		Spawn_Squad(home);
		return;
	}

	bool const restock = Frame > 0 && Frame % ReplacementInterval == 0;
	if (restock && scouts.size() < 5) {
		StructType const hospital = BuildingTypeClass::From_Name("CAHOSP");
		for (int i = 0; i < Buildings.Count(); ++i) {
			BuildingClass * building = Buildings[i];
			if (Is_Deployed(building) && building->Owner() == PlayerPtr->Class->House &&
				hospital != STRUCT_NONE && building->Class_Of() == BuildingTypes[hospital]) {
				Spawn_Mobile(PlayerPtr, building->Get_Coord().As_Cell(), "E1", false);
				break;
			}
		}
	}

	for (Sector const & sector : Sectors) {
		HouseClass * house = Patrol_House(sector);
		if (!house) {
			continue;
		}
		Coord const center(sector.Center);
		bool contains_patrol = false;
		for (FootClass * unit : hostiles) {
			if (unit->Owner() != house->Class->House || unit->Distance(center) > PatrolRadius) {
				continue;
			}
			contains_patrol = true;
			FootClass * contact = nullptr;
			int nearest = PursuitRange;
			for (FootClass * scout : scouts) {
				int const distance = unit->Distance(scout);
				if (distance < nearest && scout->Distance(home_coord) > SafeRadius &&
					scout->Distance(center) < PatrolRadius) {
					nearest = distance;
					contact = scout;
				}
			}
			if (unit->Strength * 3 < unit->Class_Of()->MaxStrength || unit->Distance(home_coord) < SafeRadius) {
				Roam_Move(unit, sector.Center);
			} else if (contact) {
				unit->Assign_Target(contact);
				unit->Assign_Mission(MISSION_ATTACK);
			} else if (!unit->NavCom || unit->TarCom) {
				int const offset = (Frame / PatrolInterval + sector.Center.X) % 4;
				static constexpr int dx[] = {6, 0, -6, 0};
				static constexpr int dy[] = {0, 6, 0, -6};
				Roam_Move(unit, Cell(sector.Center.X + dx[offset], sector.Center.Y + dy[offset]));
			}
		}

		if (restock && !contains_patrol && hostiles.size() < MaxHostiles && std::none_of(scouts.begin(), scouts.end(), [&](FootClass * scout) {
			return scout->Distance(center) < PatrolRadius;
		})) {
			Spawn_Patrol(sector, house);
		}
	}
}
